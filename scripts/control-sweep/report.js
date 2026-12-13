// Evidence pack writer: index.md, unclear.md and run.json from the sweep state.
'use strict';
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');

const FLAGGED = new Set(['flagged', 'broken', 'no_effect', 'crash', 'hang']);
const RANK = { crash: 0, hang: 1, broken: 2, flagged: 3, no_effect: 4, unclear: 5, blocked: 6, ok: 7, skipped: 8 };

function cell(text) {
  return String(text == null ? '' : text).replace(/\|/g, '\\|').replace(/\r?\n/g, ' ').slice(0, 220);
}

function countResults(state) {
  const c = { visited: 0, skipped: 0, ok: 0, flagged: 0, unclear: 0, blocked: 0, judge_calls: 0, judge_rejected: 0, judge_failed: 0, layout_controls: 0, skipReasons: {} };
  for (const key of state.order) {
    const r = state.controls[key];
    if (r.verdict === 'skipped') {
      c.skipped++;
      const reason = r.reason.startsWith('disabled:') ? 'disabled' : r.reason;
      c.skipReasons[reason] = (c.skipReasons[reason] || 0) + 1;
      continue;
    }
    c.visited++;
    if (r.verdict === 'ok') c.ok++;
    else if (r.verdict === 'unclear') c.unclear++;
    else if (r.verdict === 'blocked') c.blocked++;
    else if (FLAGGED.has(r.verdict)) c.flagged++;
    if ((r.layout || []).length) c.layout_controls++;
    if (r.judge_attempts) {
      c.judge_calls += r.judge_attempts;
      c.judge_rejected += r.judge_rejections || 0;
      if (!r.judge_valid) c.judge_failed++;
    }
  }
  return c;
}

function buildHash(o) {
  const gui = path.join(path.dirname(o.mcp), 'evolver-gui.exe');
  try { return crypto.createHash('sha256').update(fs.readFileSync(gui)).digest('hex'); } catch { return null; }
}

function writeReport(dir, state, o) {
  const counts = countResults(state);
  const rows = state.order.map((k) => ({ key: k, ...state.controls[k] }))
    .sort((a, b) => (RANK[a.verdict] ?? 9) - (RANK[b.verdict] ?? 9));
  const link = (r, f) => (r.evidence ? `[${f}](${r.evidence}/${f})` : '');
  const lines = [
    `# Control sweep ${path.basename(dir)}`,
    '',
    `Status: ${state.status}. Model: ${state.model} (judge ${state.judge}). Visited ${counts.visited}, skipped ${counts.skipped}, ok ${counts.ok}, flagged ${counts.flagged}, unclear ${counts.unclear}, blocked ${counts.blocked}. Controls with layout checks ${counts.layout_controls}.`,
    `Judge calls ${counts.judge_calls}, rejected answers ${counts.judge_rejected}, controls left unclear by validation ${counts.judge_failed}. GUI starts ${state.gui_starts}.`,
    '',
    'All findings are unconfirmed. Reproduce each one before merging it into planning/gui/fix-ledger.md.',
    '',
    '| Workspace | Control | Verdict | Kind | Observation | Issue | Layout | Evidence |',
    '| --- | --- | --- | --- | --- | --- | --- | --- |',
  ];
  for (const r of rows) {
    const obs = r.verdict === 'skipped' ? r.reason : r.observation;
    const ev = r.evidence ? [link(r, 'act.json'), link(r, 'diff.json'), link(r, 'judge.json'), link(r, 'before.png'), link(r, 'after.png')].join(' ') : '';
    lines.push(`| ${cell(r.workspace)} | ${cell(r.id)} | ${cell(r.verdict)} | ${cell(r.kind || '')} | ${cell(obs)} | ${cell(r.issue || '')} | ${cell((r.layout || []).map((f) => `${f.check} ${f.issue || ''}`).join(', '))} | ${ev} |`);
  }
  if ((state.window_findings || []).length) {
    lines.push('', '## Window layout checks', '', '| Workspace | Target | Observation | Issue |', '| --- | --- | --- | --- |');
    for (const f of state.window_findings) lines.push(`| ${cell(f.workspace)} | ${cell(f.target)} | ${cell(f.observed)} | ${cell(f.issue || '')} |`);
  }
  lines.push('', '## Workspaces', '');
  for (const [ws, info] of Object.entries(state.workspaces_reached)) {
    lines.push(`- ${ws}: ${info.reached ? 'reached' : `not reached (${info.error || info.workspace})`}; inventory ${info.inventory ?? '?'} rows, ${info.uncatalogued ?? '?'} uncatalogued (see workspace-${ws}/inventory.json; not swept)`);
  }
  if (state.incidents.length || state.pending_incidents.length) {
    lines.push('', '## Crashes and hangs', '');
    for (const i of state.incidents.concat(state.pending_incidents)) {
      lines.push(`- ${i.kind} at ${i.at} during ${i.control}: ${i.detail}. Last completed: ${i.last_completed || 'none'}. Issue: ${i.issue || 'pending'}. Crash folders: ${(i.crash_folders || []).join(', ') || 'none'}.`);
    }
  }
  if ((state.tool_timeouts || []).length) {
    lines.push('', '## Engine read timeouts', '', 'state_get or history_get did not answer within 5 s; the UI tools still answered, so the sweep went on.', '');
    for (const t of state.tool_timeouts) lines.push(`- ${t.tool} after ${t.control} at ${t.at}${t.issue ? ` (issue ${t.issue})` : ''}`);
  }
  lines.push('', '## Skipped', '');
  for (const [reason, n] of Object.entries(counts.skipReasons)) lines.push(`- ${n} x ${reason}`);
  fs.writeFileSync(path.join(dir, 'index.md'), lines.join('\n') + '\n');

  const unclear = rows.filter((r) => r.verdict === 'unclear');
  const u = [`# Unclear controls (${unclear.length})`, '', 'The judge could not classify these. Review the evidence by hand.', ''];
  for (const r of unclear) {
    u.push(`## ${r.workspace} ${r.id} "${r.label}"`, '', `- Request: \`${JSON.stringify(r.request)}\``, `- Observation: ${r.observation}`,
      `- Judge: ${r.judge_valid === false ? 'answers failed validation' : 'answered unclear'} (${r.judge_attempts || 0} attempts)`, `- Evidence: ${r.evidence || 'none'}`, '');
  }
  fs.writeFileSync(path.join(dir, 'unclear.md'), u.join('\n'));

  const run = {
    build_hash: buildHash(o), model: state.model, judge: state.judge, flags: o,
    started: state.started, finished: state.finished || null, elapsed_ms: state.elapsed_ms, status: state.status,
    gui_starts: state.gui_starts, run_starts: state.run_starts, unattended: state.unattended,
    workspaces_reached: state.workspaces_reached, counts, incidents: state.incidents, issues: state.issues,
    skipped: rows.filter((r) => r.verdict === 'skipped').map((r) => ({ workspace: r.workspace, id: r.id, reason: r.reason })),
    session_summary: state.session_summary || null,
  };
  fs.writeFileSync(path.join(dir, 'run.json'), JSON.stringify(run, null, 1));
  return counts;
}

module.exports = { writeReport, countResults };
