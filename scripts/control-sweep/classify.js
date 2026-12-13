// Deterministic classification and model-answer validation. No I/O here, so
// test/classify.test.js covers it without a GUI or Ollama.
'use strict';

// Finding kinds from doc/agent/testing.md, one line each for the judge prompt.
const KINDS = {
  broken: 'A documented operation errors or returns the wrong result',
  unusable: 'A user cannot complete the documented steps',
  'wrong-doc': 'The guide and the shipped control disagree',
  covered: "Hit testing finds another widget at the control's target",
  small_target: 'A visible control falls below the input target threshold',
  no_effect: 'A user action has no observable effect',
  uncatalogued: 'An exposed interactive control lacks a help entry',
  layout: 'Clipped text, overlap, off-window or zero-size controls, or low contrast',
  crash: 'The GUI exits abnormally',
  hang: 'The GUI stops responding',
};

const VERDICTS = ['ok', 'no_effect', 'broken', 'unclear'];

// Kinds that go to issue_record. ok and unclear stay in the evidence pack.
const RECORDED = new Set(['broken', 'unusable', 'wrong-doc', 'no_effect', 'layout', 'covered', 'small_target', 'crash', 'hang']);

// ui_capture layout check kinds (gui/assist ui_capture) all map to layout.
const LAYOUT_CHECKS = new Set(['clipped_text', 'overlap', 'off_window', 'zero_size', 'contrast', 'low_contrast']);

// ui_act errors that describe the environment, not the control.
const BLOCKS = ['window_not_active', 'window_minimized', 'target_not_visible', 'window_blocked'];

const JUDGE_SCHEMA = {
  type: 'object',
  properties: {
    verdict: { type: 'string', enum: VERDICTS },
    kind: { type: ['string', 'null'], enum: [...Object.keys(KINDS), null] },
    observation: { type: 'string' },
    quote: { type: 'string' },
  },
  required: ['verdict', 'kind', 'observation', 'quote'],
};

function actError(act) {
  if (!act) return null;
  if (act.structured && typeof act.structured.error === 'string') return act.structured.error;
  if (!act.ok) return act.text || 'tool error';
  return null;
}

function actWarnings(act) {
  const s = (act && act.structured) || {};
  const out = [];
  for (const w of [].concat(s.warning || [], s.warnings || [])) if (typeof w === 'string') out.push(w);
  return out;
}

// Server findings first (prompt step 3). Returns {verdict, kind, observation}
// when the server already classified the control, otherwise null.
// With held=true the call stayed pending behind a popup or modal that the
// driver closed, so the server measured its effect after the close and its
// no_effect warning does not describe the control.
// noop (from documentedNoop) turns a no_effect warning into ok for a label or
// spacer, or hands it to the judge when the control documents an empty-stack
// no-op.
function mapServerFindings(act, captureFindings, held, noop) {
  const error = actError(act);
  const s = (act && act.structured) || {};
  if (error) {
    if (error === 'covered' || /^covered\b/.test(error)) {
      const by = s.covered_by ? ` by ${typeof s.covered_by === 'string' ? s.covered_by : JSON.stringify(s.covered_by)}` : '';
      return { verdict: 'flagged', kind: 'covered', observation: `ui_act returned error "covered"${by}` };
    }
    if (error === 'target_outside_window') {
      const where = s.point ? ` at point ${[].concat(s.point).join(',')} with window ${[].concat(s.window_rect || []).join(',')}` : '';
      return { verdict: 'flagged', kind: 'layout', observation: `ui_act returned error "target_outside_window"${where}` };
    }
    if (BLOCKS.some((b) => error.includes(b))) {
      return { verdict: 'blocked', kind: null, observation: `ui_act returned error "${error}"` };
    }
    return null; // other errors go to the judge, which may not call them ok
  }
  const warnings = actWarnings(act);
  if (warnings.includes('small_target')) {
    return { verdict: 'flagged', kind: 'small_target', observation: 'ui_act returned warning "small_target"' };
  }
  const opened = s.effect && s.effect.opened;
  if (warnings.includes('no_effect') && !held && !opened) {
    if (noop && noop.ok) return { verdict: 'ok', kind: null, observation: `ui_act returned warning "no_effect"; ${noop.ok}` };
    if (!(noop && noop.judge)) return { verdict: 'flagged', kind: 'no_effect', observation: 'ui_act returned warning "no_effect"' };
  }
  const layout = mapCaptureFindings(captureFindings);
  return layout.length ? { verdict: 'flagged', ...layout[0] } : null;
}

// Controls whose no_effect warning is expected. Returns {skip} to skip before
// acting, {ok} when no_effect is the documented behaviour, {judge} when it is
// documented only for some states (an empty Undo or Back stack), or null.
const STACK = /(^|[._])(undo|redo|back|forward|navBack|navForward)(Action|Button)?(_\d+)?$/i;
function documentedNoop(ctrl, entry) {
  const id = (ctrl && ctrl.id) || '';
  if (/^workspace\./.test(id) && (ctrl.value === true || ctrl.value === 'true')) return { skip: 'already the active workspace (no_effect expected)' };
  const text = `${(entry && entry.title) || ''} ${(entry && entry.what) || ''} ${(entry && entry.how) || ''}`;
  if (/(Label|Spacer)(_\d+)?$/.test(id) || /\b(spacer|display only|read-only label|shows? (the )?count)\b/i.test(text)) {
    return { ok: 'the catalog documents a label or spacer, which has no action' };
  }
  if (STACK.test(id) || /^(undo|redo|back|forward)\b/i.test((entry && entry.title) || '')) {
    return { judge: 'Undo, Redo, Back and Forward do nothing when their stack is empty; the server warning alone does not decide.' };
  }
  return null;
}

// ui_capture layout checks as layout findings, one per check. The sweep
// records these beside the action's own classification.
function mapCaptureFindings(findings) {
  return (findings || []).filter((f) => LAYOUT_CHECKS.has(f.kind)).map((f) => {
    const detail = f.required ? ` (needs ${f.required}, has ${f.available})` : f.other ? ` with ${f.other}` : '';
    return { kind: 'layout', check: f.kind, object_path: f.object_path, observation: `ui_capture check ${f.kind} at ${f.object_path}${detail}` };
  });
}

// True when the evidence carries an error string, so verdict ok is refused.
function evidenceHasError(act) {
  if (actError(act)) return true;
  const text = JSON.stringify((act && act.structured) || {}) + ' ' + ((act && act.text) || '');
  return /\b(error|failed|exception)\b/i.test(text);
}

// Validates one parsed or raw model answer against the evidence it was given.
// Returns {ok, answer, reason}.
// Evidence lines are key=value fields joined by "; ". Models often quote
// several fields in another order, so each "; " part must be an exact
// substring on its own; nothing paraphrased passes.
function quoteFound(quote, evidenceText) {
  if (evidenceText.includes(quote)) return true;
  const parts = quote.split(';').map((p) => p.trim()).filter(Boolean);
  return parts.length > 1 && parts.every((p) => evidenceText.includes(p));
}

function validateAnswer(raw, evidenceText, act) {
  let answer = raw;
  if (typeof raw === 'string') {
    try { answer = JSON.parse(raw); } catch { return { ok: false, reason: 'reply is not JSON' }; }
  }
  if (!answer || typeof answer !== 'object' || Array.isArray(answer)) return { ok: false, reason: 'reply is not an object' };
  for (const key of JUDGE_SCHEMA.required) if (!(key in answer)) return { ok: false, reason: `missing ${key}` };
  if (!VERDICTS.includes(answer.verdict)) return { ok: false, reason: `bad verdict ${answer.verdict}` };
  if (answer.kind !== null && !(answer.kind in KINDS)) return { ok: false, reason: `bad kind ${answer.kind}` };
  if (typeof answer.observation !== 'string' || !answer.observation.trim()) return { ok: false, reason: 'empty observation' };
  if (typeof answer.quote !== 'string' || !answer.quote.trim()) return { ok: false, reason: 'empty quote' };
  if (!quoteFound(answer.quote, evidenceText)) return { ok: false, reason: 'quote is not an exact substring of the evidence' };
  if (answer.verdict === 'ok' && evidenceHasError(act)) return { ok: false, reason: 'verdict ok beside an error in the evidence' };
  const fixed = { ...answer };
  if (fixed.verdict === 'ok' || fixed.verdict === 'unclear') fixed.kind = null;
  else if (fixed.kind === null) fixed.kind = fixed.verdict === 'no_effect' ? 'no_effect' : 'broken';
  return { ok: true, answer: fixed };
}

module.exports = { KINDS, VERDICTS, RECORDED, JUDGE_SCHEMA, LAYOUT_CHECKS, actError, actWarnings, mapServerFindings, mapCaptureFindings, evidenceHasError, validateAnswer, documentedNoop };
