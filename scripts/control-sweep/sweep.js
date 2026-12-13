#!/usr/bin/env node
// Control sweep driver. The code owns the loop, every MCP call and the
// bookkeeping; a local model only judges controls the server did not
// classify. See README.md and planning/agent/local-model-driver-loop-prompt.md.
//
// Exit codes: 0 finished (all controls or budget), 3 the GUI died or hung and
// the launcher should restart it and rerun with --resume, 1 driver error.
'use strict';
const fs = require('fs');
const path = require('path');
const { McpClient, McpError } = require('./mcp');
const { RECORDED, mapServerFindings, mapCaptureFindings, actError, LAYOUT_CHECKS, documentedNoop } = require('./classify');
const { pickSetValue, pickSelectValue, flatText } = require('./values');
const { judge, stubJudge, visionLayout } = require('./judge');
const st = require('./state');
const { writeReport } = require('./report');

const REPO = path.resolve(__dirname, '..', '..');
const DISMISS = ['cancel', 'close', 'dismiss', 'no', 'done'];

function parseArgs(argv) {
  const o = {
    model: 'devstral-64k', judge: 'ollama', workspaces: ['evolve'], maxMinutes: 60, resume: false,
    actTimeout: 30000, callTimeout: 20000, vision: false, limit: 0, datafile: '', only: [], depth: 1,
    menus: true, uncatalogued: true, revealed: true,
    mcp: path.join(REPO, 'bin', 'evolver-mcp.exe'),
    profile: process.env.EVOLVER_TEST_PROFILE || '', pid: process.env.EVOLVER_GUI_PID || '', out: '',
  };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    const next = () => argv[++i];
    if (a === '--model') o.model = next();
    else if (a === '--judge') o.judge = next();
    else if (a === '--workspaces') o.workspaces = next().split(',').map((s) => s.trim()).filter(Boolean);
    else if (a === '--max-minutes') o.maxMinutes = Number(next());
    else if (a === '--resume') o.resume = true;
    else if (a === '--profile') o.profile = next();
    else if (a === '--gui-pid') o.pid = next();
    else if (a === '--out') o.out = next();
    else if (a === '--mcp') o.mcp = next();
    else if (a === '--act-timeout') o.actTimeout = Number(next()) * 1000;
    else if (a === '--vision') o.vision = true;
    else if (a === '--limit') o.limit = Number(next());
    else if (a === '--only') o.only = next().split(',');
    else if (a === '--datafile') o.datafile = next();
    else if (a === '--depth') o.depth = Number(next());
    else if (a === '--no-menus') o.menus = false;
    else if (a === '--no-uncatalogued') o.uncatalogued = false;
    else if (a === '--no-revealed') o.revealed = false;
    else throw new Error(`unknown argument ${a}`);
  }
  if (!o.profile || !o.pid) throw new Error('--profile and --gui-pid (or EVOLVER_TEST_PROFILE and EVOLVER_GUI_PID) are required');
  if (!['ollama', 'stub'].includes(o.judge)) throw new Error('--judge takes ollama or stub');
  return o;
}

const log = (...a) => console.log(new Date().toISOString().slice(11, 19), ...a);
const safeId = (id) => id.replace(/[^A-Za-z0-9._-]+/g, '_').slice(0, 120);
const writeJson = (file, value) => fs.writeFileSync(file, JSON.stringify(value, null, 1));
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const PENDING = Symbol('pending');

function guiAlive(pid) {
  try { process.kill(Number(pid), 0); return true; } catch { return false; }
}

function stamp() {
  return new Date().toISOString().replace(/[-:]/g, '').replace(/\..*/, '').replace('T', '-');
}

class Sweep {
  constructor(o) {
    this.o = o;
    this.workspaceDir = path.join(o.profile, 'workspace');
    const config = JSON.parse(fs.readFileSync(path.join(__dirname, 'controls.json'), 'utf8'));
    this.skips = config.skip;
    this.menuSkips = config.menu_skip || [];
    this.hints = config.hints || {};
    this.procStart = Date.now();
  }

  async open() {
    let dir = this.o.out;
    if (!dir && this.o.resume) dir = st.latestPack(this.workspaceDir);
    if (!dir) dir = path.join(this.workspaceDir, `sweep-${stamp()}`);
    this.dir = dir;
    fs.mkdirSync(path.join(dir, 'controls'), { recursive: true });
    this.state = (this.o.resume && st.loadState(dir)) || st.newState(this.o);
    if (this.state.status === 'done') {
      log(`sweep in ${dir} already finished (${this.state.status})`);
      return false;
    }
    // A run cut short by --limit or the budget resumes with the new limits.
    this.state.status = 'running';
    this.state.max_minutes = this.o.maxMinutes;
    this.state.gui_starts += 1;
    this.state.run_starts = (this.state.run_starts || []).concat([{ at: new Date().toISOString(), pid: this.o.pid }]);
    this.card = `control-sweep-${path.basename(dir).slice(6)}`;
    this.save();
    const env = { ...process.env };
    this.client = new McpClient(this.o.mcp, ['--mode', 'attach', '--attach', String(this.o.pid), '--client', 'control-sweep', '--profile', 'lean'], env);
    this.client.start();
    const init = await this.client.initialize('control-sweep');
    this.instructions = init.instructions || '';
    if (!/Test mode/.test(this.instructions)) throw new Error('the attached GUI is not in test mode; refusing to sweep');
    this.state.unattended = /Unattended test input/.test(this.instructions);
    if (!this.state.unattended) throw new Error('the attached GUI is not unattended (--test-unattended); refusing real input');
    await this.call('tool_describe', { tools: ['ui_snapshot', 'ui_describe', 'ui_act', 'ui_inventory', 'ui_capture'] });
    return true;
  }

  save() {
    st.saveState(this.dir, this.state);
  }

  // Every MCP call goes through here; transport failures become McpError.
  async call(name, args, timeout) {
    return this.client.call(name, args, timeout || this.o.callTimeout);
  }

  async tryCall(name, args, timeout) {
    try { return await this.call(name, args, timeout); } catch (err) {
      if (err instanceof McpError && err.code !== 'rpc') throw err;
      return { ok: false, text: err.message, structured: null };
    }
  }

  logAction(entry) {
    this.state.action_log.push({ t: new Date().toISOString(), ...entry });
    if (this.state.action_log.length > 2000) this.state.action_log.shift();
  }

  async act(request, timeout) {
    const req = { input: 'real', ...request };
    const result = await this.call('ui_act', req, timeout || this.o.actTimeout);
    this.logAction({ tool: 'ui_act', args: req, ok: result.ok && !actError(result), error: actError(result) });
    return result;
  }

  async inventory() {
    const rows = [];
    for (let offset = 0; offset < 2000; offset += 200) {
      const r = await this.tryCall('ui_inventory', { limit: 200, offset });
      const page = (r.structured && r.structured.controls) || [];
      rows.push(...page);
      if (page.length < 200 || rows.length >= ((r.structured && r.structured.total) || 0)) break;
    }
    return rows;
  }

  async snapshot() {
    const r = await this.tryCall('ui_snapshot', {});
    return (r.structured && r.ok) ? r.structured : { controls: [], workspace: null, error: r.text };
  }

  // Engine reads are evidence, not liveness checks: state_get and history_get
  // can block while a Design command dialog is open even though the GUI
  // answers UI calls. A timeout here is noted once per tool and the sweep goes
  // on; only a UI call timing out counts as a hang.
  async softEngineCall(name, args) {
    try {
      const r = await this.call(name, args, 5000);
      return r.ok ? r.structured : { error: r.text };
    } catch (err) {
      if (!(err instanceof McpError) || err.code !== 'timeout') throw err;
      const control = this.current ? this.current.ctrl.id : '(workspace entry)';
      const seen = (this.state.tool_timeouts = this.state.tool_timeouts || []);
      seen.push({ tool: name, control, at: new Date().toISOString() });
      if (seen.filter((t) => t.tool === name).length === 1 && this.current) {
        const { ws, request } = this.current;
        this.pendingToolIssues = (this.pendingToolIssues || []).concat([{ name, control, ws, request }]);
      }
      return { error: `${name} timed out after 5000 ms` };
    }
  }

  async engineState() {
    return this.softEngineCall('state_get', { session: 'gui', fields: ['counts', 'energy', 'revision'] });
  }

  async history() {
    return this.softEngineCall('history_get', { session: 'gui', last: 5 });
  }

  async recordToolTimeouts() {
    for (const t of this.pendingToolIssues || []) {
      const rec = await this.record(t.name, 'hang', `${t.name} on session gui did not answer within 5000 ms after the sweep operated ${t.control}; ui_snapshot and ui_inventory still answered.`,
        `${t.name} answers promptly or returns busy (gui/mcp/AGENTS.md: tools return within 20 seconds).`,
        this.reproSteps(t.ws, t.request, [`Call ${t.name} with session "gui".`]), null, `${t.name} timed out after 5000 ms`);
      this.state.tool_timeouts.find((x) => x.tool === t.name && x.control === t.control).issue = rec.id;
    }
    this.pendingToolIssues = [];
  }

  async capture(target, checks, dest) {
    const r = await this.tryCall('ui_capture', { target, checks });
    if (!r.ok || !r.structured || !r.structured.path) return { error: r.text, findings: [] };
    try { fs.copyFileSync(r.structured.path, dest); } catch (err) { return { error: err.message, findings: r.structured.findings || [] }; }
    return { path: dest, source: r.structured.path, findings: r.structured.findings || [] };
  }

  skipReason(id, entry) {
    const text = `${(entry && entry.title) || ''} ${(entry && entry.what) || ''}`;
    for (const s of this.skips) {
      if (s.id && s.id === id) return s.reason;
      if (s.pattern && new RegExp(s.pattern).test(id)) return s.reason;
      if (s.text && new RegExp(s.text, 'i').test(text)) return s.reason;
    }
    return null;
  }

  async goTo(workspace) {
    const r = await this.act({ action: 'go_to_workspace', target: workspace });
    const snap = await this.snapshot();
    return { ok: snap.workspace === workspace, act: r.structured || { error: r.text }, workspace: snap.workspace, snap };
  }

  // Presses Cancel/Close/... on widgets that appeared since `baseRows`.
  // Returns the steps it took. Used for modals, popups and file pickers.
  async dismissNew(basePaths, steps, ws) {
    const label = (r) => String(r.text || '').replace(/&/g, '').trim().toLowerCase();
    const failed = new Set();
    for (let round = 0; round < 4; round++) {
      const rows = await this.inventory();
      const fresh = rows.filter((r) => !basePaths.has(r.object_path));
      const topLevel = fresh.filter((r) => !r.object_path.startsWith('/QMainWindow[0]/'));
      const candidates = [];
      for (const word of DISMISS) candidates.push(...fresh.filter((r) => /Button/.test(r.class) && r.enabled && label(r) === word));
      candidates.push(...topLevel.filter((r) => /Button/.test(r.class) && r.enabled && label(r) === 'ok'));
      const pick = candidates.find((r) => !failed.has(r.object_path));
      if (round === 0 && !ws && fresh.length) {
        steps.push(`New widgets while the call was held: ${fresh.slice(0, 8).map((r) => `${r.class} "${String(r.text || '').slice(0, 40)}" ${r.object_path.split('/').slice(-2).join('/')}`).join('; ')}`);
      }
      if (!pick) {
        // Nothing pressable left. A dismiss button that could not be pressed
        // (covered or off screen) gets one more chance: leave the workspace
        // and come back, which closes embedded command dialogs.
        if (failed.size && ws && round < 3) {
          const other = ws === 'evolve' ? 'design' : 'evolve';
          await this.act({ action: 'go_to_workspace', target: other }, 15000);
          await this.act({ action: 'go_to_workspace', target: ws }, 15000);
          steps.push(`Dismiss buttons failed; switched to ${other} and back to ${ws}`);
          failed.clear();
          ws = null; // only once
          continue;
        }
        return { remaining: topLevel.length, embedded: fresh.length - topLevel.length };
      }
      const r = await this.act({ action: 'trigger', object_path: pick.object_path }, 15000);
      const error = actError(r);
      steps.push(`Press "${pick.text}" at ${pick.object_path} (${error || 'ok'}${r.structured && r.structured.covered_by !== undefined ? `, covered_by "${r.structured.covered_by}"` : ''})`);
      if (error) failed.add(pick.object_path);
      if (error === 'covered' && this.current && !(`covered|${pick.object_path}` in this.state.layout_seen)) {
        // A dismiss button the user cannot press is a finding of its own.
        const target = pick.catalog_id || pick.object_path;
        const rec = await this.record(target, 'covered', `ui_act real trigger on "${pick.text}" at ${pick.object_path} returned error "covered" (covered_by "${(r.structured && r.structured.covered_by) || ''}") after ${this.current.ctrl.id} opened it`,
          'The dialog\'s dismiss button can be pressed (doc/agent/testing.md, covered).',
          this.reproSteps(this.current.ws, this.current.request, [`Press "${pick.text}" (ui_act trigger object_path ${pick.object_path}, input real).`]), null, 'covered');
        this.state.layout_seen[`covered|${pick.object_path}`] = rec.id;
        (this.state.window_findings = this.state.window_findings || []).push({ workspace: this.current.ws, target, observed: rec.observed, issue: rec.id });
      }
    }
    return { remaining: -1 };
  }

  // ui_act that survives a Qt file picker leaving the call pending: a second
  // request on the same connection cancels the picker (doc/agent/testing.md).
  // A popup menu (collapsed ribbon group, Notices) holds the call the same
  // way and has no dismiss button; switching the workspace away and back
  // closes it.
  // Builds since the popup change reply at once with effect.opened when the
  // press opens a QMenu or modal window; the driver then closes it with
  // ui_act dismiss. Older builds hold the call, and the pending path below
  // still applies. Returns {act, held, opened, dialogFields}.
  async actWithRecovery(request, basePaths, recovery, ws, onOpened) {
    const pending = this.act(request);
    const wait = (ms) => Promise.race([pending, sleep(ms).then(() => PENDING)]);
    const first = await wait(6000);
    if (first !== PENDING) {
      const opened = first.structured && first.structured.effect && first.structured.effect.opened;
      if (!opened) return { act: first, held: false, opened: null };
      recovery.push(`ui_act replied with effect.opened: ${opened.kind} ${opened.class} at ${opened.object_path}`);
      const extra = onOpened ? await onOpened(opened) : null;
      await this.dismissOpened(basePaths, recovery);
      return { act: first, held: false, opened, extra };
    }
    recovery.push('ui_act still pending after 6 s; dismissing new windows with a second request');
    await this.dismissNew(basePaths, recovery, null);
    if ((await wait(3000)) !== PENDING) return { act: await pending, held: true, opened: null };
    const other = ws === 'evolve' ? 'design' : 'evolve';
    recovery.push(`ui_act still pending; switching to ${other} and back to ${ws} to close a popup`);
    await this.act({ action: 'go_to_workspace', target: other }, 15000);
    await this.act({ action: 'go_to_workspace', target: ws }, 15000);
    return { act: await pending, held: true, opened: null };
  }

  // Closes open popups and modals with ui_act dismiss (Escape), then presses
  // a dismiss button on anything that refused Escape.
  async dismissOpened(basePaths, steps) {
    for (let i = 0; i < 4; i++) {
      const r = await this.act({ action: 'dismiss' }, 15000);
      const error = actError(r);
      if (error === 'nothing_to_dismiss') return;
      const shown = (r.structured && r.structured.dismissed) || {};
      steps.push(`Dismiss ${shown.kind || 'window'} ${shown.class || ''} ${shown.object_path || ''} with Escape (${error || 'ok'})`.replace(/\s+/g, ' '));
      if (error) { await this.dismissNew(basePaths, steps, null); return; }
    }
  }

  buildEvidence(ws, ctrl, entry, request, act, diff) {
    const lines = [];
    lines.push(`CONTROL: ${ctrl.id} "${ctrl.label}" act=${entry.act} workspace=${ws}`);
    if (entry.short) lines.push(`DOCUMENTED SHORT: ${entry.short}`);
    if (entry.what) lines.push(`DOCUMENTED WHAT: ${entry.what.slice(0, 500)}`);
    if (entry.how) lines.push(`DOCUMENTED HOW: ${entry.how.slice(0, 500)}`);
    // The catalog's effects name what the control changes in the model,
    // files or design; "none" still allows panels, menus and dialogs.
    if (entry.effects) lines.push(`DOCUMENTED DATA EFFECTS (model, file, design or history it changes; none still allows UI changes): ${[].concat(entry.effects).join(', ')}`);
    // Plain key=value text, not JSON: a model quoting JSON tended to drop the
    // backslashes before inner quotes, and the quote check is exact.
    lines.push(`ACTION: ${flatText(request)}`);
    lines.push(`RESULT: ${flatText(act.structured || { error: act.text })}`);
    lines.push(`WORKSPACE: ${diff.workspace_before} -> ${diff.workspace_after}`);
    lines.push(`ENGINE STATE: ${diff.state_summary}`);
    if (diff.history_new.length) lines.push(`NEW HISTORY: ${diff.history_new.slice(0, 3).map((h) => flatText(h).slice(0, 200)).join(' | ')}`);
    if (diff.added.length) lines.push(`CONTROLS ADDED: ${diff.added.slice(0, 12).join('; ')}`);
    if (diff.removed.length) lines.push(`CONTROLS REMOVED: ${diff.removed.slice(0, 12).join('; ')}`);
    if (diff.changed.length) lines.push(`CONTROLS CHANGED: ${diff.changed.slice(0, 12).join('; ')}`);
    if (diff.new_widgets.length) lines.push(`NEW WIDGETS: ${diff.new_widgets.slice(0, 12).join('; ')}`);
    if (!diff.added.length && !diff.removed.length && !diff.changed.length && !diff.new_widgets.length) lines.push('CONTROLS: no visible change');
    return lines.join('\n');
  }

  diff(beforeSnap, afterSnap, beforeState, afterState, beforeInv, afterInv, beforeHist, afterHist) {
    const map = (s) => new Map((s.controls || []).map((c) => [c.id, c]));
    const a = map(beforeSnap), b = map(afterSnap);
    const added = [], removed = [], changed = [];
    for (const [id, c] of b) if (!a.has(id)) added.push(`${id} "${c.label}"`);
    for (const [id, c] of a) if (!b.has(id)) removed.push(`${id} "${c.label}"`);
    for (const [id, c] of b) {
      const p = a.get(id);
      if (!p) continue;
      if (JSON.stringify(p.value) !== JSON.stringify(c.value)) changed.push(`${id} value ${JSON.stringify(p.value)} -> ${JSON.stringify(c.value)}`);
      if (p.enabled !== c.enabled) changed.push(`${id} enabled ${p.enabled} -> ${c.enabled}`);
    }
    const basePaths = new Set(beforeInv.map((r) => r.object_path));
    const new_widgets = afterInv.filter((r) => !basePaths.has(r.object_path)).map((r) => `${r.class} "${String(r.text || '').slice(0, 40)}" ${r.object_path.split('/').slice(-2).join('/')}`);
    const s = (x) => x && !x.error ? `revision ${x.revision} energy ${x.energy} facets ${x.counts && x.counts.facets}` : `unavailable (${x && x.error})`;
    const state_summary = JSON.stringify(beforeState) === JSON.stringify(afterState) ? `unchanged (${s(afterState)})` : `${s(beforeState)} -> ${s(afterState)}`;
    const hist = (h) => (h && (h.history || h.entries)) || [];
    const seen = new Set(hist(beforeHist).map((e) => JSON.stringify(e)));
    const history_new = hist(afterHist).filter((e) => !seen.has(JSON.stringify(e)));
    return { workspace_before: beforeSnap.workspace, workspace_after: afterSnap.workspace, state_summary, history_new, added, removed, changed, new_widgets };
  }

  // openers: ui_act requests that reveal the control (a panel selector, a
  // menu), in order. They come from the driver's own log, never model text.
  reproSteps(ws, request, extra, openers) {
    const steps = [`Start evolver-gui in test mode with --test-unattended${this.o.datafile ? ` and --model ${this.o.datafile}` : ''}.`,
      `Open the ${ws} workspace (ui_act go_to_workspace ${ws}, input real).`];
    for (const o of openers || []) {
      steps.push(`Open ${o.label ? `"${o.label}" ` : ''}${o.object_path || o.target}: ui_act ${o.action}${o.value !== undefined ? ` value ${JSON.stringify(o.value)}` : ''}, input real.`);
    }
    const what = request.object_path || request.target;
    steps.push(`Operate ${what}: ui_act ${request.action}${request.value !== undefined ? ` value ${JSON.stringify(request.value)}` : ''}, input real.`);
    return steps.concat(extra || []);
  }

  async record(target, kind, observed, expected, steps, capture, errorText, tried) {
    const args = { target, kind, observed, expected, repro_steps: steps, card: this.card, triage: 'unconfirmed' };
    if (capture) args.capture = capture;
    if (errorText) args.error_text = errorText;
    if (tried) args.tried = tried;
    const r = await this.tryCall('issue_record', args);
    const id = r.structured && (r.structured.id || r.structured.entry);
    const rec = { target, kind, observed, id: id || null, error: r.ok ? null : r.text };
    this.state.issues.push(rec);
    return rec;
  }

  async recordPendingIncidents() {
    for (const inc of this.state.pending_incidents) {
      const crashDirs = fs.existsSync(path.join(this.o.profile, 'crash'))
        ? fs.readdirSync(path.join(this.o.profile, 'crash')).filter((n) => fs.statSync(path.join(this.o.profile, 'crash', n)).mtimeMs >= Date.parse(inc.at) - 60000)
        : [];
      inc.crash_folders = crashDirs.map((n) => path.join(this.o.profile, 'crash', n));
      const observed = `${inc.kind === 'crash' ? 'The GUI process ended or the MCP relay closed' : 'A call exceeded its timeout'} while the sweep operated ${inc.control} (${inc.detail}). Last completed control: ${inc.last_completed || 'none'}. Crash folder: ${inc.crash_folders.join(', ') || 'none'}.`;
      const rec = await this.record(inc.control, inc.kind, observed, 'The GUI stays alive and responsive while a control is operated.', inc.steps, inc.capture, inc.detail, JSON.stringify(inc.request));
      inc.issue = rec.id;
      this.state.incidents.push(inc);
    }
    this.state.pending_incidents = [];
    this.save();
  }

  async enterWorkspace(ws) {
    const reached = await this.goTo(ws);
    const info = { reached: reached.ok, workspace: reached.workspace, at: new Date().toISOString() };
    this.state.workspaces_reached[ws] = info;
    if (!reached.ok) { info.error = JSON.stringify(reached.act); this.save(); return null; }
    const wsDir = path.join(this.dir, `workspace-${ws}`);
    fs.mkdirSync(wsDir, { recursive: true });
    const inv = await this.inventory();
    const uncatalogued = inv.filter((r) => !r.catalog_id);
    writeJson(path.join(wsDir, 'inventory.json'), inv);
    info.inventory = inv.length;
    info.uncatalogued = uncatalogued.length;
    const cap = await this.capture('window', true, path.join(wsDir, 'window.png'));
    info.window_findings = cap.findings.length;
    for (const f of cap.findings.filter((x) => LAYOUT_CHECKS.has(x.kind))) {
      const key = `${f.kind}|${f.object_path}`;
      if (key in this.state.layout_seen) continue;
      const row = inv.find((r) => r.object_path === f.object_path);
      const target = (row && row.catalog_id) || f.object_path;
      const detail = f.required ? ` (needs ${f.required}, has ${f.available})` : f.other ? ` with ${f.other}` : '';
      const observed = `ui_capture window check ${f.kind} at ${f.object_path}${detail} in the ${ws} workspace`;
      const rec = await this.record(target, 'layout', observed, 'Controls fit their window without clipping or overlap (doc/agent/testing.md, layout).',
        [`Start evolver-gui in test mode with --test-unattended${this.o.datafile ? ` and --model ${this.o.datafile}` : ''}.`, `Open the ${ws} workspace.`, 'Capture the window with ui_capture checks true.'], cap.path);
      this.state.layout_seen[key] = rec.id;
      (this.state.window_findings = this.state.window_findings || []).push({ workspace: ws, target, observed, issue: rec.id, capture: path.relative(this.dir, cap.path || '') });
    }
    this.save();
    return reached.snap;
  }

  // openers: requests that reveal this control (from revealed()), replayed
  // in its repro steps.
  async doControl(ws, ctrl, entry, key, openers) {
    const rec = { workspace: ws, id: ctrl.id, label: ctrl.label, act: entry ? entry.act : '', started: new Date().toISOString() };
    if (openers && openers.length) rec.openers = openers;
    const reason = entry ? this.skipReason(ctrl.id, entry) : 'no help catalog entry';
    const hint = this.hints[ctrl.id] || {};
    let value;
    if (entry && entry.act === 'set') value = pickSetValue(entry, ctrl.value, hint);
    if (entry && entry.act === 'select') value = pickSelectValue(entry, ctrl.value, hint);
    const noop = entry ? documentedNoop(ctrl, entry) : null;
    const skip = reason || (!ctrl.enabled && `disabled: ${ctrl.disabled_reason || 'no reason given'}`)
      || (!entry.act && 'no act binding (container or display only)')
      || (noop && noop.skip)
      || (entry.act === 'set' && value === undefined && `set needs a value hint (current ${JSON.stringify(ctrl.value)}, no usable documented range)`)
      || (entry.act === 'select' && value === undefined && 'select needs an item hint in controls.json or a documented item list');
    if (skip) {
      st.markControl(this.state, key, { ...rec, verdict: 'skipped', reason: skip });
      this.save();
      return;
    }
    const dir = path.join(this.dir, 'controls', safeId(`${ws}.${ctrl.id}`));
    fs.mkdirSync(dir, { recursive: true });
    rec.evidence = path.relative(this.dir, dir).replace(/\\/g, '/');
    writeJson(path.join(dir, 'describe.json'), entry);
    const request = { action: entry.act, target: ctrl.id, input: 'real' };
    if (value !== undefined) request.value = value;
    rec.request = request;
    this.current = { key, ws, ctrl, request, openers, steps: this.reproSteps(ws, request, [], openers) };

    const beforeSnap = await this.snapshot();
    const beforeState = await this.engineState();
    const beforeHist = await this.history();
    const beforeInv = await this.inventory();
    const before = await this.capture('window', false, path.join(dir, 'before.png'));
    const control = await this.capture(ctrl.id, true, path.join(dir, 'control.png'));
    const basePaths = new Set(beforeInv.map((r) => r.object_path));
    const recovery = [];
    const t0 = Date.now();
    const onOpened = this.o.depth >= 2 ? (opened) => this.sweepDialog(ws, ctrl, request, opened, dir, openers) : null;
    const outcome = await this.actWithRecovery(request, basePaths, recovery, ws, onOpened);
    const act = outcome.act;
    rec.act_ms = Date.now() - t0;
    if (outcome.opened) rec.opened = outcome.opened;
    if (outcome.extra) rec.dialog_fields = outcome.extra;
    writeJson(path.join(dir, 'act.json'), { request, response: act.raw, recovery, opened: outcome.opened || null });
    await sleep(300); // let queued repaints and engine replies land
    const afterSnap = await this.snapshot();
    const afterState = await this.engineState();
    const afterHist = await this.history();
    const afterInv = await this.inventory();
    const after = await this.capture('window', false, path.join(dir, 'after.png'));
    const diff = this.diff(beforeSnap, afterSnap, beforeState, afterState, beforeInv, afterInv, beforeHist, afterHist);
    writeJson(path.join(dir, 'diff.json'), { ...diff, before_state: beforeState, after_state: afterState, control_findings: control.findings });
    // Controls this one revealed (a panel, dock or drawer) are swept later
    // with this request replayed first.
    const beforeIds = new Set((beforeSnap.controls || []).map((c) => c.id));
    for (const c of afterSnap.controls || []) {
      if (!beforeIds.has(c.id)) this.noteRevealed(ws, c, [...(openers || []), { ...request, label: ctrl.label }]);
    }

    const held = outcome.held;
    const server = mapServerFindings(act, [], held, noop);
    rec.layout = mapCaptureFindings(control.findings);
    let evidence = this.buildEvidence(ws, ctrl, entry, request, act, diff);
    if (noop && noop.judge) evidence += `\nDOCUMENTED NO-OP: ${noop.judge}`;
    if (outcome.opened) evidence += `\nOPENED: ${outcome.opened.kind} ${outcome.opened.class} at ${outcome.opened.object_path}; the driver closed it.\n${recovery.map((r) => `RECOVERY: ${r}`).join('\n')}`;
    if (held) evidence += `\nHELD: the ui_act call stayed pending until the driver closed what the control opened.\n${recovery.map((r) => `RECOVERY: ${r}`).join('\n')}`;
    if (server) {
      Object.assign(rec, { verdict: server.verdict, kind: server.kind, observation: server.observation, source: 'server' });
      writeJson(path.join(dir, 'judge.json'), { source: 'server', classification: server, evidence });
    } else {
      const stub = this.o.judge === 'stub' ? stubJudge : null;
      const j0 = Date.now();
      const answer = await judge(this.o.model, evidence, act, stub);
      rec.judge_ms = Date.now() - j0;
      Object.assign(rec, { verdict: answer.verdict, kind: answer.kind, observation: answer.observation, quote: answer.quote, source: this.o.judge, judge_valid: answer.valid, judge_attempts: answer.attempts.length, judge_rejections: answer.attempts.filter((x) => x.validation && x.validation !== 'ok').length });
      writeJson(path.join(dir, 'judge.json'), { source: this.o.judge, model: this.o.model, evidence, ...answer });
      if (this.o.vision && this.o.judge === 'ollama' && after.path) {
        rec.vision = await visionLayout(this.o.model, after.path, ctrl.label);
        writeJson(path.join(dir, 'vision.json'), rec.vision);
      }
    }

    // Return to a known state before recording, so a failure does not poison
    // the next control.
    const restore = [...recovery];
    const dismissed = await this.dismissNew(basePaths, restore, ws);
    if (entry.act === 'toggle') {
      const r = await this.act({ action: 'toggle', target: ctrl.id, value: ctrl.value === true || ctrl.value === 'true' });
      restore.push(`Toggle back (${actError(r) || 'ok'})`);
    } else if ((entry.act === 'set' || entry.act === 'select') && ctrl.value !== undefined && ctrl.value !== null) {
      const r = await this.act({ action: entry.act, target: ctrl.id, value: String(ctrl.value) });
      restore.push(`${entry.act === 'set' ? 'Set' : 'Select'} back to ${JSON.stringify(ctrl.value)} (${actError(r) || 'ok'})`);
    }
    const now = await this.snapshot();
    if (now.workspace !== ws) {
      const back = await this.goTo(ws);
      restore.push(`Return to ${ws} (${back.ok ? 'ok' : 'failed'})`);
    }
    rec.restore = restore;
    if (dismissed.remaining > 0 || dismissed.embedded > 0) rec.restore_incomplete = `${dismissed.remaining} new top-level and ${dismissed.embedded} new embedded widgets remain`;

    if (rec.kind && RECORDED.has(rec.kind) && rec.verdict !== 'ok' && rec.verdict !== 'unclear') {
      const expected = `ui_describe ${ctrl.id}: ${(entry.what || entry.short || '').slice(0, 300)}`;
      const issue = await this.record(ctrl.id, rec.kind, rec.observation, expected, this.reproSteps(ws, request, [], openers), path.join(dir, 'after.png'), actError(act), JSON.stringify(request));
      rec.issue = issue.id;
    }
    // Layout checks on the control's own capture: one entry per check and
    // path for the whole sweep, whatever the action's verdict.
    for (const f of rec.layout) {
      const lkey = `${f.check}|${f.object_path}`;
      if (lkey in this.state.layout_seen) { f.issue = this.state.layout_seen[lkey]; continue; }
      const issue = await this.record(ctrl.id, 'layout', f.observation, 'Controls show their text and fit their window (doc/agent/testing.md, layout).',
        [this.reproSteps(ws, request)[0], `Open the ${ws} workspace.`, `Capture ${ctrl.id} with ui_capture checks true.`], path.join(dir, 'control.png'));
      this.state.layout_seen[lkey] = issue.id;
      f.issue = issue.id;
    }
    await this.recordToolTimeouts();
    rec.finished = new Date().toISOString();
    st.markControl(this.state, key, rec);
    this.state.last_completed = key;
    this.current = null;
    this.save();
  }

  async sweepWorkspace(ws) {
    const snap = await this.enterWorkspace(ws);
    if (!snap) { log(`workspace ${ws} not reached`); return true; }
    let controls = snap.controls || [];
    if (this.o.only.length) controls = controls.filter((c) => this.o.only.includes(c.id));
    const keyOf = (c) => st.controlKey(c.id.startsWith(`${ws}.`) ? ws : 'global', c.id);
    const todo = controls.filter((c) => !st.isJudged(this.state, keyOf(c)));
    const limited = this.o.limit ? todo.slice(0, Math.max(0, this.o.limit - controls.filter((c) => st.isJudged(this.state, keyOf(c))).length)) : todo;
    if (limited.length < todo.length) this.limitedRun = true;
    log(`${ws}: ${controls.length} controls, ${controls.length - todo.length} already judged, ${limited.length} to visit`);
    const entries = {};
    for (let i = 0; i < limited.length; i += 50) {
      const r = await this.tryCall('ui_describe', { ids: limited.slice(i, i + 50).map((c) => c.id) });
      for (const e of (r.structured && r.structured.entries) || []) entries[e.id] = e;
    }
    for (const ctrl of limited) {
      if (st.overBudget(this.state, this.procStart)) return false;
      const key = keyOf(ctrl);
      if (st.isJudged(this.state, key)) continue; // a global control seen earlier in this run
      // Re-read the control: an earlier one may have changed it.
      const fresh = ((await this.snapshot()).controls || []).find((c) => c.id === ctrl.id);
      if (!fresh) {
        st.markControl(this.state, key, { workspace: ws, id: ctrl.id, label: ctrl.label, verdict: 'skipped', reason: 'no longer visible when its turn came' });
        this.save();
        continue;
      }
      log(`${key}`);
      await this.doControl(ws, fresh, entries[ctrl.id], key);
    }
    if (this.o.only.length) return true;
    if (this.o.revealed && !(await this.sweepRevealed(ws, keyOf))) return false;
    if (this.o.menus && !(await this.sweepMenus(ws))) return false;
    if (this.o.uncatalogued && !(await this.sweepUncatalogued(ws))) return false;
    return true;
  }

  // ---- Controls outside the workspace's first snapshot (handoff B2) ----

  noteRevealed(ws, ctrl, openers) {
    if (openers.length > 2) return; // two levels of panels at most
    const seen = (this.revealed = this.revealed || {});
    const map = (seen[ws] = seen[ws] || new Map());
    if (!map.has(ctrl.id)) map.set(ctrl.id, { ctrl, openers });
  }

  // Replays a control's openers until it is visible; returns the fresh
  // snapshot row or null.
  // The openers were recorded from one GUI state and replay in another, so a
  // workspace button becomes go_to_workspace and a toggle asks for on. A
  // trigger that flips a panel (collapse) can still close it: one more pass
  // flips it back.
  async reveal(ctrlId, openers) {
    const find = async () => ((await this.snapshot()).controls || []).find((c) => c.id === ctrlId) || null;
    let row = await find();
    if (row) return row;
    const replay = openers.map(({ label, ...request }) => {
      const ws = /^workspace\.(evolve|design|editor)$/.exec(request.target || '');
      if (ws) return { action: 'go_to_workspace', target: ws[1] };
      if (request.action === 'toggle' && request.value === undefined) return { ...request, value: true };
      return request;
    });
    for (let pass = 0; pass < 2 && !row; pass++) {
      for (const request of replay) {
        if (pass && request.action !== 'trigger') continue;
        const r = await this.act(request, 15000);
        if (actError(r)) return null;
      }
      row = await find();
    }
    return row;
  }

  // Controls that appeared after another control ran (panels, docks,
  // drawers). The repro steps open them the same way.
  async sweepRevealed(ws, keyOf) {
    const done = new Set();
    let visited = 0;
    for (let pass = 0; pass < 3; pass++) {
      const queue = [...((this.revealed && this.revealed[ws]) || new Map()).values()].filter((x) => !done.has(x.ctrl.id));
      if (!queue.length) break;
      const entries = {};
      for (let i = 0; i < queue.length; i += 50) {
        const r = await this.tryCall('ui_describe', { ids: queue.slice(i, i + 50).map((x) => x.ctrl.id) });
        for (const e of (r.structured && r.structured.entries) || []) entries[e.id] = e;
      }
      for (const { ctrl, openers } of queue) {
        done.add(ctrl.id);
        if (st.overBudget(this.state, this.procStart)) return false;
        const key = keyOf(ctrl);
        if (st.isJudged(this.state, key)) continue;
        if (this.o.limit && visited >= this.o.limit) { this.limitedRun = true; continue; }
        visited++;
        const fresh = await this.reveal(ctrl.id, openers);
        if (!fresh) {
          st.markControl(this.state, key, { workspace: ws, id: ctrl.id, label: ctrl.label, verdict: 'skipped', reason: 'not visible after replaying its opener', openers });
          this.save();
          continue;
        }
        log(`${key} (revealed by ${openers.map((o) => o.target || o.object_path).join(' > ')})`);
        await this.doControl(ws, fresh, entries[ctrl.id], key, openers);
      }
    }
    return true;
  }

  menuSkipReason(text, catalogId) {
    if (catalogId) {
      const reason = this.skipReason(catalogId, { title: text, what: '' });
      if (reason) return reason;
    }
    for (const s of this.menuSkips || []) if (new RegExp(s.menu, 'i').test(text)) return s.reason;
    return this.skipReason('', { title: text, what: '' });
  }

  // Menu-bar menus: open each, list its enabled actions, then trigger each
  // action through its object_path with the menu opened first.
  async sweepMenus(ws) {
    const clean = (t) => String(t || '').replace(/&/g, '').replace(/\.\.\.$|…$/, '').trim();
    const inv = await this.inventory();
    const tops = inv.filter((r) => r.class === 'QAction' && /\/QMenuBar\[\d+\]\/@QAction\[\d+\]$/.test(r.object_path) && r.enabled && clean(r.text));
    let visited = 0;
    for (const top of tops) {
      const opener = { action: 'trigger', object_path: top.object_path, label: clean(top.text) };
      const r = await this.act({ action: 'trigger', object_path: top.object_path }, 15000);
      const opened = r.structured && r.structured.effect && r.structured.effect.opened;
      if (!opened) {
        (this.state.menu_notes = this.state.menu_notes || []).push({ workspace: ws, menu: clean(top.text), note: `no popup opened (${actError(r) || 'no effect.opened'})` });
        await this.dismissOpened(new Set(), []);
        continue;
      }
      const rows = (await this.inventory()).filter((x) => x.class === 'QAction' && x.object_path.startsWith(`${opened.object_path}/`) && clean(x.text));
      await this.dismissOpened(new Set(), []);
      const entries = {};
      const ids = rows.map((x) => x.catalog_id).filter(Boolean);
      if (ids.length) {
        const d = await this.tryCall('ui_describe', { ids: [...new Set(ids)].slice(0, 50) });
        for (const e of (d.structured && d.structured.entries) || []) entries[e.id] = e;
      }
      for (const row of rows) {
        const label = `${clean(top.text)} > ${clean(row.text)}`;
        const key = st.controlKey('menu', label);
        if (st.isJudged(this.state, key)) continue;
        if (st.overBudget(this.state, this.procStart)) return false;
        const reason = !row.enabled ? 'disabled menu action'
          : row.submenu ? 'opens a submenu (no action of its own)' : this.menuSkipReason(clean(row.text), row.catalog_id);
        if (reason) {
          st.markControl(this.state, key, { workspace: ws, id: label, label: clean(row.text), phase: 'menu', verdict: 'skipped', reason });
          this.save();
          continue;
        }
        if (this.o.limit && visited >= this.o.limit) { this.limitedRun = true; continue; }
        visited++;
        log(`${key}`);
        await this.doPath(ws, { phase: 'menu', id: label, label: clean(row.text), catalog_id: row.catalog_id, entry: entries[row.catalog_id],
          request: { action: 'trigger', object_path: row.object_path }, openers: [opener] }, key);
      }
    }
    return true;
  }

  // Interactive widgets without a help entry: recorded once per workspace
  // with ui_inventory record_missing, then pressed through object_path and
  // classified by server findings only (there is no documentation to judge).
  async sweepUncatalogued(ws) {
    const flag = (this.state.missing_recorded = this.state.missing_recorded || {});
    if (!flag[ws]) {
      const r = await this.tryCall('ui_inventory', { limit: 1, record_missing: true });
      flag[ws] = { ok: r.ok, recorded: r.structured && (r.structured.recorded || r.structured.issues || r.structured.missing_recorded) || null, text: r.ok ? null : r.text };
      this.save();
    }
    const inv = await this.inventory();
    const rows = inv.filter((r) => !r.catalog_id && /^(QToolButton|QPushButton|QCheckBox|QRadioButton)$/.test(r.class)
      && !/qt_dockwidget|QMainWindowTabBar|QScrollBar|qt_toolbar_ext_button|QMenuBar|@QAction|\/QMenu/.test(r.object_path));
    let visited = 0;
    for (const row of rows) {
      const label = String(row.text || '').replace(/&/g, '').trim() || row.object_path.split('/').pop();
      const key = st.controlKey(ws, `uncatalogued:${row.object_path}`);
      if (st.isJudged(this.state, key)) continue;
      if (st.overBudget(this.state, this.procStart)) return false;
      const reason = !row.enabled ? 'disabled' : this.menuSkipReason(label, null);
      if (reason) {
        st.markControl(this.state, key, { workspace: ws, id: row.object_path, label, phase: 'uncatalogued', verdict: 'skipped', reason });
        this.save();
        continue;
      }
      if (this.o.limit && visited >= this.o.limit) { this.limitedRun = true; continue; }
      visited++;
      log(`${key}`);
      await this.doPath(ws, { phase: 'uncatalogued', id: row.object_path, label, request: { action: 'trigger', object_path: row.object_path }, openers: [] }, key);
    }
    return true;
  }

  // One object_path action (menu action or uncatalogued widget). Catalogued
  // menu actions go to the judge; the rest use server findings only.
  async doPath(ws, item, key) {
    const rec = { workspace: ws, id: item.id, label: item.label, act: 'trigger', phase: item.phase, object_path: item.request.object_path, started: new Date().toISOString() };
    if (item.catalog_id) rec.catalog_id = item.catalog_id;
    if (item.openers.length) rec.openers = item.openers;
    const dir = path.join(this.dir, 'controls', safeId(`${ws}.${item.phase}.${item.id}`));
    fs.mkdirSync(dir, { recursive: true });
    rec.evidence = path.relative(this.dir, dir).replace(/\\/g, '/');
    const request = { ...item.request, input: 'real' };
    rec.request = request;
    this.current = { key, ws, ctrl: { id: item.id, label: item.label }, request, openers: item.openers, steps: this.reproSteps(ws, request, [], item.openers) };
    const restore = [];
    const finishSkip = async (reason) => {
      await this.dismissOpened(new Set(), restore);
      const now = await this.snapshot();
      if (now.workspace !== ws) await this.goTo(ws);
      st.markControl(this.state, key, { ...rec, verdict: 'skipped', reason, restore });
      this.current = null;
      this.save();
    };
    const beforeSnap = await this.snapshot();
    const beforeState = await this.engineState();
    const beforeHist = await this.history();
    for (const o of item.openers) {
      const { label, ...openRequest } = o;
      const r = await this.act(openRequest, 15000);
      if (actError(r)) { await finishSkip(`opener ${label || openRequest.object_path} failed: ${actError(r)}`); return; }
    }
    const beforeInv = await this.inventory();
    if (!beforeInv.some((r) => r.object_path === request.object_path)) { await finishSkip('not visible after its openers'); return; }
    await this.capture('window', false, path.join(dir, 'before.png'));
    const basePaths = new Set(beforeInv.map((r) => r.object_path));
    const recovery = [];
    const t0 = Date.now();
    const outcome = await this.actWithRecovery(request, basePaths, recovery, ws);
    const act = outcome.act;
    rec.act_ms = Date.now() - t0;
    if (outcome.opened) rec.opened = outcome.opened;
    writeJson(path.join(dir, 'act.json'), { request, openers: item.openers, response: act.raw, recovery, opened: outcome.opened || null });
    await sleep(300);
    const afterSnap = await this.snapshot();
    const afterState = await this.engineState();
    const afterHist = await this.history();
    const afterInv = await this.inventory();
    const after = await this.capture('window', false, path.join(dir, 'after.png'));
    const diff = this.diff(beforeSnap, afterSnap, beforeState, afterState, beforeInv, afterInv, beforeHist, afterHist);
    writeJson(path.join(dir, 'diff.json'), { ...diff, before_state: beforeState, after_state: afterState });
    const server = mapServerFindings(act, [], outcome.held, null);
    const entry = item.entry;
    if (server) {
      Object.assign(rec, { verdict: server.verdict, kind: server.kind, observation: server.observation, source: 'server' });
      writeJson(path.join(dir, 'judge.json'), { source: 'server', classification: server });
    } else if (entry && entry.act) {
      let evidence = this.buildEvidence(ws, { id: item.catalog_id, label: item.label }, entry, request, act, diff);
      if (outcome.opened) evidence += `\nOPENED: ${outcome.opened.kind} ${outcome.opened.class} at ${outcome.opened.object_path}; the driver closed it.\n${recovery.map((r) => `RECOVERY: ${r}`).join('\n')}`;
      if (outcome.held) evidence += `\nHELD: the ui_act call stayed pending until the driver closed what the control opened.\n${recovery.map((r) => `RECOVERY: ${r}`).join('\n')}`;
      const answer = await judge(this.o.model, evidence, act, this.o.judge === 'stub' ? stubJudge : null);
      Object.assign(rec, { verdict: answer.verdict, kind: answer.kind, observation: answer.observation, quote: answer.quote, source: this.o.judge, judge_valid: answer.valid, judge_attempts: answer.attempts.length, judge_rejections: answer.attempts.filter((x) => x.validation && x.validation !== 'ok').length });
      writeJson(path.join(dir, 'judge.json'), { source: this.o.judge, model: this.o.model, evidence, ...answer });
    } else {
      Object.assign(rec, { verdict: 'ok', kind: null, source: 'server-only', observation: `no server finding${outcome.opened ? `; opened ${outcome.opened.kind} ${outcome.opened.class}` : ''}; no catalog entry to judge against` });
    }
    restore.push(...recovery);
    await this.dismissOpened(basePaths, restore);
    const dismissed = await this.dismissNew(basePaths, restore, ws);
    const now = await this.snapshot();
    if (now.workspace !== ws) {
      const back = await this.goTo(ws);
      restore.push(`Return to ${ws} (${back.ok ? 'ok' : 'failed'})`);
    }
    rec.restore = restore;
    if (dismissed.remaining > 0 || dismissed.embedded > 0) rec.restore_incomplete = `${dismissed.remaining} new top-level and ${dismissed.embedded} new embedded widgets remain`;
    if (rec.kind && RECORDED.has(rec.kind) && rec.verdict !== 'ok' && rec.verdict !== 'unclear') {
      const expected = entry ? `ui_describe ${item.catalog_id}: ${(entry.what || entry.short || '').slice(0, 300)}` : 'The control has a visible effect (doc/agent/testing.md, no_effect).';
      const issue = await this.record(item.catalog_id || item.request.object_path, rec.kind, rec.observation, expected,
        this.reproSteps(ws, request, [], item.openers), after.path || null, actError(act), JSON.stringify(request));
      rec.issue = issue.id;
    }
    await this.recordToolTimeouts();
    rec.finished = new Date().toISOString();
    st.markControl(this.state, key, rec);
    this.state.last_completed = key;
    this.current = null;
    this.save();
  }

  // --depth 2: before a modal opened by a control closes, operate its
  // catalogued toggle, set and select fields once and put each back.
  // Triggers (OK, Apply, Save) are left alone so nothing is committed.
  async sweepDialog(ws, ctrl, request, opened, dir, openers) {
    if (opened.kind !== 'modal') return null;
    const rows = (await this.inventory()).filter((r) => r.object_path.startsWith(`${opened.object_path}/`) && r.catalog_id && r.enabled);
    if (!rows.length) return [];
    const entries = {};
    const d = await this.tryCall('ui_describe', { ids: [...new Set(rows.map((r) => r.catalog_id))].slice(0, 50) });
    for (const e of (d.structured && d.structured.entries) || []) entries[e.id] = e;
    const out = [];
    for (const row of rows) {
      const entry = entries[row.catalog_id];
      if (!entry || !['toggle', 'set', 'select'].includes(entry.act) || this.skipReason(row.catalog_id, entry)) continue;
      const hint = this.hints[row.catalog_id] || {};
      const value = entry.act === 'set' ? pickSetValue(entry, row.text, hint) : entry.act === 'select' ? pickSelectValue(entry, row.text, hint) : undefined;
      if (entry.act !== 'toggle' && value === undefined) { out.push({ id: row.catalog_id, skipped: 'no value' }); continue; }
      const fieldRequest = { action: entry.act, object_path: row.object_path };
      if (value !== undefined) fieldRequest.value = value;
      const r = await this.act(fieldRequest, 15000);
      const server = mapServerFindings(r, [], false, documentedNoop({ id: row.catalog_id }, entry));
      const field = { id: row.catalog_id, request: fieldRequest, error: actError(r), warnings: (r.structured && r.structured.warnings) || [], verdict: server ? server.verdict : 'ok', kind: server ? server.kind : null };
      if (entry.act === 'toggle' && !actError(r)) await this.act({ action: 'toggle', object_path: row.object_path }, 15000);
      else if (value !== undefined && !actError(r) && row.text !== undefined) await this.act({ action: entry.act, object_path: row.object_path, value: String(row.text) }, 15000);
      if (server && server.kind && RECORDED.has(server.kind) && server.verdict !== 'ok') {
        const issue = await this.record(row.catalog_id, server.kind, `${server.observation} on dialog field ${row.object_path} opened by ${ctrl.id}`,
          `ui_describe ${row.catalog_id}: ${(entry.what || entry.short || '').slice(0, 300)}`,
          this.reproSteps(ws, request, [`Operate ${row.object_path} in the dialog: ui_act ${entry.act}${value !== undefined ? ` value ${JSON.stringify(value)}` : ''}, input real.`], openers),
          null, field.error, JSON.stringify(fieldRequest));
        field.issue = issue.id;
      }
      out.push(field);
    }
    writeJson(path.join(dir, 'dialog-fields.json'), out);
    return out;
  }

  async finish(status) {
    this.state.status = status;
    this.state.elapsed_ms += Date.now() - this.procStart;
    this.procStart = Date.now();
    this.state.finished = new Date().toISOString();
    this.save();
    const counts = writeReport(this.dir, this.state, this.o);
    this.copyLedger();
    if (status === 'done' || status === 'budget' || status === 'limit') {
      const ids = this.state.issues.map((i) => i.id).filter(Boolean);
      const done = [
        `Control sweep ${path.basename(this.dir)} (${status}): ${counts.visited} controls visited, ${counts.skipped} skipped, ${counts.ok} ok, ${counts.flagged} flagged, ${counts.unclear} unclear, ${counts.blocked} blocked.`,
        `Workspaces reached: ${Object.entries(this.state.workspaces_reached).map(([w, i]) => `${w} ${i.reached ? 'yes' : 'no'}`).join(', ')}.`,
        `GUI starts: ${this.state.gui_starts}; incidents: ${this.state.incidents.length}.`,
        `Skipped reasons: ${Object.entries(counts.skipReasons).map(([r, n]) => `${n} x ${r}`).join('; ').slice(0, 450)}`,
      ];
      const r = await this.tryCall('session_summary', { done, notes: `Issue IDs: ${ids.join(', ') || 'none'}. Evidence pack: ${this.dir}` });
      this.state.session_summary = { ok: r.ok, text: r.text.slice(0, 2000) };
      this.save();
      writeReport(this.dir, this.state, this.o);
    }
    return counts;
  }

  copyLedger() {
    const src = path.join(this.o.profile, 'ledger');
    const dst = path.join(this.dir, 'ledger');
    if (!fs.existsSync(src)) return;
    fs.mkdirSync(dst, { recursive: true });
    const since = Date.parse(this.state.started) - 1000;
    for (const n of fs.readdirSync(src)) {
      const f = path.join(src, n);
      if (n.endsWith('.md') && fs.statSync(f).mtimeMs >= since) fs.copyFileSync(f, path.join(dst, n));
    }
  }
}

async function main() {
  const o = parseArgs(process.argv.slice(2));
  const sweep = new Sweep(o);
  try {
    if (!(await sweep.open())) return 0;
    log(`evidence pack ${sweep.dir}`);
    if (sweep.state.pending_incidents.length) await sweep.recordPendingIncidents();
    let complete = true;
    for (const ws of o.workspaces) {
      if (!(await sweep.sweepWorkspace(ws))) { complete = false; break; }
    }
    // Leave the GUI in the first workspace.
    await sweep.tryCall('ui_act', { action: 'go_to_workspace', target: o.workspaces[0], input: 'real' });
    const counts = await sweep.finish(!complete ? 'budget' : sweep.limitedRun ? 'limit' : 'done');
    log(`finished: ${JSON.stringify({ ...counts, skipReasons: undefined })}`);
    console.log(`EVIDENCE_PACK=${sweep.dir}`);
    sweep.client.stop();
    return 0;
  } catch (err) {
    if (err instanceof McpError && (err.code === 'closed' || err.code === 'timeout') && sweep.state) {
      const alive = guiAlive(o.pid);
      const kind = err.code === 'closed' && !alive ? 'crash' : (alive ? 'hang' : 'crash');
      const cur = sweep.current;
      const inc = {
        kind, at: new Date().toISOString(), detail: err.message, gui_alive: alive, pid: o.pid,
        control: cur ? cur.ctrl.id : '(between controls)', request: cur ? cur.request : null,
        steps: cur ? cur.steps : ['Start evolver-gui in test mode.', 'Run the control sweep.'],
        last_completed: sweep.state.last_completed || null,
      };
      sweep.state.pending_incidents.push(inc);
      if (cur) st.markControl(sweep.state, cur.key, { workspace: cur.ws, id: cur.ctrl.id, label: cur.ctrl.label, verdict: kind, kind, observation: `${err.message}; GUI ${alive ? 'still running' : 'gone'}`, request: cur.request });
      log(`${kind} during ${inc.control}: ${err.message}`);
      await sweep.finish('restart');
      console.log(`EVIDENCE_PACK=${sweep.dir}`);
      try { sweep.client.stop(); } catch { /* closed */ }
      return 3;
    }
    console.error(err.stack || String(err));
    if (sweep.state) { try { sweep.state.last_error = String(err.stack || err); sweep.save(); } catch { /* ignore */ } }
    return 1;
  }
}

if (require.main === module) main().then((code) => { process.exitCode = code; setTimeout(() => process.exit(code), 3000).unref(); });

module.exports = { parseArgs, Sweep };
