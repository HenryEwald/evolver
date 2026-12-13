// Unit tests for the parts that need no GUI: answer validation, resume and
// finding-kind mapping. Run: node --test scripts/control-sweep/test
'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { validateAnswer, mapServerFindings, evidenceHasError } = require('../classify');
const st = require('../state');
const { countResults } = require('../report');
const { errorData } = require('../mcp');

const okAct = { ok: true, text: 'trigger x', structured: { action: 'trigger', effect: { signals: ['clicked'], controls_changed: true } } };
const errAct = { ok: false, text: 'x cannot be used now: no model', structured: { error: 'x cannot be used now: no model' } };
const evidence = 'CONTROL: evolve.step "Step"\nRESULT: {"action":"trigger","effect":{"signals":["clicked"]}}';

test('validator accepts a well-formed answer whose quote is in the evidence', () => {
  const r = validateAnswer(JSON.stringify({ verdict: 'ok', kind: null, observation: 'Clicked.', quote: '"signals":["clicked"]' }), evidence, okAct);
  assert.ok(r.ok, r.reason);
});

test('validator rejects a quote that is not an exact substring', () => {
  const r = validateAnswer({ verdict: 'broken', kind: 'broken', observation: 'Failed.', quote: 'engine crashed' }, evidence, okAct);
  assert.strictEqual(r.ok, false);
  assert.match(r.reason, /substring/);
});

test('validator accepts evidence fields quoted in another order, each verbatim', () => {
  const flat = 'RESULT: action=trigger; effect.controls_changed=true; effect.history_changed=true; pointer=false';
  const reordered = { verdict: 'ok', kind: null, observation: 'Ran.', quote: 'effect.history_changed=true; effect.controls_changed=true' };
  assert.ok(validateAnswer(reordered, flat, okAct).ok);
  const invented = { ...reordered, quote: 'effect.history_changed=true; effect.windows_changed=true' };
  assert.strictEqual(validateAnswer(invented, flat, okAct).ok, false);
});

test('validator rejects a quote that differs only in case or spacing', () => {
  const r = validateAnswer({ verdict: 'ok', kind: null, observation: 'x', quote: 'control: evolve.step' }, evidence, okAct);
  assert.strictEqual(r.ok, false);
});

test('validator rejects ok beside an error string', () => {
  const ev = 'RESULT: {"error":"x cannot be used now: no model"}';
  const r = validateAnswer({ verdict: 'ok', kind: null, observation: 'Fine.', quote: 'cannot be used now' }, ev, errAct);
  assert.strictEqual(r.ok, false);
  assert.match(r.reason, /error/);
});

test('validator rejects ok when the structured result mentions failed', () => {
  const act = { ok: true, text: '', structured: { effect: { message: 'Export failed' } } };
  assert.ok(evidenceHasError(act));
  const r = validateAnswer({ verdict: 'ok', kind: null, observation: 'x', quote: 'RESULT' }, 'RESULT: x', act);
  assert.strictEqual(r.ok, false);
});

test('validator rejects bad JSON, bad verdict, bad kind and missing fields', () => {
  assert.strictEqual(validateAnswer('not json', evidence, okAct).ok, false);
  assert.strictEqual(validateAnswer({ verdict: 'fine', kind: null, observation: 'x', quote: 'RESULT' }, evidence, okAct).ok, false);
  assert.strictEqual(validateAnswer({ verdict: 'broken', kind: 'explode', observation: 'x', quote: 'RESULT' }, evidence, okAct).ok, false);
  assert.strictEqual(validateAnswer({ verdict: 'ok', observation: 'x', quote: 'RESULT' }, evidence, okAct).ok, false);
  assert.strictEqual(validateAnswer({ verdict: 'ok', kind: null, observation: '', quote: 'RESULT' }, evidence, okAct).ok, false);
});

test('validator fills a missing kind for broken and clears it for ok', () => {
  assert.strictEqual(validateAnswer({ verdict: 'broken', kind: null, observation: 'x', quote: 'RESULT' }, evidence, okAct).answer.kind, 'broken');
  assert.strictEqual(validateAnswer({ verdict: 'no_effect', kind: null, observation: 'x', quote: 'RESULT' }, evidence, okAct).answer.kind, 'no_effect');
  assert.strictEqual(validateAnswer({ verdict: 'ok', kind: 'layout', observation: 'x', quote: 'RESULT' }, evidence, okAct).answer.kind, null);
});

test('mapping: covered error becomes covered with the covering widget', () => {
  const m = mapServerFindings({ ok: false, text: 'covered', structured: { error: 'covered', covered_by: '/QMainWindow[0]/overlay' } }, []);
  assert.deepStrictEqual([m.verdict, m.kind], ['flagged', 'covered']);
  assert.match(m.observation, /overlay/);
});

test('mapping: small_target and no_effect warnings', () => {
  assert.strictEqual(mapServerFindings({ ok: true, structured: { warning: 'small_target' } }, []).kind, 'small_target');
  assert.strictEqual(mapServerFindings({ ok: true, structured: { warning: 'no_effect' } }, []).kind, 'no_effect');
  assert.strictEqual(mapServerFindings({ ok: true, structured: { warnings: ['no_effect'] } }, []).kind, 'no_effect');
});

test('mapping: no_effect after a held popup goes to the judge', () => {
  assert.strictEqual(mapServerFindings({ ok: true, structured: { warning: 'no_effect' } }, [], true), null);
  assert.strictEqual(mapServerFindings({ ok: true, structured: { warning: 'small_target' } }, [], true).kind, 'small_target');
});

test('mapping: window_not_active is a block, not a finding', () => {
  const m = mapServerFindings({ ok: false, structured: { error: 'window_not_active' } }, []);
  assert.strictEqual(m.verdict, 'blocked');
  assert.strictEqual(m.kind, null);
});

test('mapping: capture layout checks become layout; other errors go to the judge', () => {
  const m = mapServerFindings(okAct, [{ kind: 'clipped_text', object_path: '/a/b', required: 70, available: 61 }]);
  assert.strictEqual(m.kind, 'layout');
  assert.match(m.observation, /needs 70, has 61/);
  assert.strictEqual(mapServerFindings(okAct, []), null);
  assert.strictEqual(mapServerFindings(errAct, []), null);
});

test('resume: state round-trips and judged controls are not repeated', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'sweep-test-'));
  const ws = path.join(dir, 'workspace');
  const pack = path.join(ws, 'sweep-20261211-000000');
  fs.mkdirSync(pack, { recursive: true });
  const s = st.newState({ model: 'm', judge: 'stub', workspaces: ['evolve'], maxMinutes: 5 });
  const k1 = st.controlKey('evolve', 'evolve.step');
  st.markControl(s, k1, { workspace: 'evolve', id: 'evolve.step', verdict: 'ok' });
  st.markControl(s, k1, { workspace: 'evolve', id: 'evolve.step', verdict: 'broken', kind: 'broken' });
  st.markControl(s, st.controlKey('evolve', 'evolve.stop'), { workspace: 'evolve', id: 'evolve.stop', verdict: 'skipped', reason: 'disabled: x' });
  st.saveState(pack, s);
  assert.strictEqual(st.latestPack(ws), pack);
  const back = st.loadState(pack);
  assert.ok(st.isJudged(back, k1));
  assert.ok(!st.isJudged(back, st.controlKey('evolve', 'evolve.refine')));
  assert.deepStrictEqual(back.order, [k1, 'evolve:evolve.stop']);
  const c = countResults(back);
  assert.deepStrictEqual([c.visited, c.flagged, c.skipped, c.skipReasons.disabled], [1, 1, 1, 1]);
  fs.rmSync(dir, { recursive: true, force: true });
});

test('resume: budget counts time from earlier runs', () => {
  const s = st.newState({ model: 'm', judge: 'stub', workspaces: ['evolve'], maxMinutes: 1 });
  s.elapsed_ms = 59000;
  assert.strictEqual(st.overBudget(s, Date.now()), false);
  assert.strictEqual(st.overBudget(s, Date.now() - 2000), true);
});

test('mcp: error details come from the JSON text item', () => {
  const raw = { isError: true, content: [{ type: 'text', text: 'Covered' }, { type: 'text', text: '{"error":"covered","covered_by":"x"}' }] };
  assert.deepStrictEqual(errorData(raw), { error: 'covered', covered_by: 'x' });
  assert.strictEqual(errorData({ isError: true, content: [{ type: 'text', text: 'plain' }, { type: 'text', text: 'not json' }] }), null);
  assert.strictEqual(errorData({ isError: false, content: [] }), null);
});

const { documentedNoop } = require('../classify');
const { parseRange, pickSetValue, pickSelectValue, flatText } = require('../values');

test('values: catalog ranges parse', () => {
  assert.deepStrictEqual(parseRange('greater than 0'), { min: 0, minOpen: true });
  assert.deepStrictEqual(parseRange('1 to 100000000'), { min: 1, max: 100000000 });
  assert.deepStrictEqual(parseRange('strictly between 0 and 90'), { min: 0, max: 90, minOpen: true, maxOpen: true });
  assert.deepStrictEqual(parseRange('Wetted or Outer'), { items: ['Wetted', 'Outer'] });
  assert.deepStrictEqual(parseRange('xy, yz or zx'), { items: ['xy', 'yz', 'zx'] });
  assert.strictEqual(parseRange(''), null);
});

test('values: set picks an in-range value that differs; hints win', () => {
  const entry = (range) => ({ inputs: [{ name: 'value', range }] });
  assert.strictEqual(pickSetValue(entry('greater than 0'), '3', {}), '4');
  assert.strictEqual(pickSetValue(entry('1 to 3'), '3', {}), '2');
  assert.strictEqual(pickSetValue(entry('strictly between 0 and 90'), '89', {}), '88');
  assert.strictEqual(pickSetValue(entry('greater than 0'), '0.5', {}), '1');
  assert.strictEqual(pickSetValue(entry('Wetted or Outer'), 'Wetted', {}), 'Outer');
  assert.strictEqual(pickSetValue(entry('greater than 0'), 'cube', {}), undefined);
  assert.strictEqual(pickSetValue(entry('greater than 0'), '3', { value: '9' }), '9');
  assert.strictEqual(pickSetValue({}, '7', {}), '8');
});

test('values: select picks another documented item', () => {
  const entry = { inputs: [{ name: 'value', range: 'Plane, Cylinder or Sphere' }] };
  assert.strictEqual(pickSelectValue(entry, 'Plane', {}), 'Cylinder');
  assert.strictEqual(pickSelectValue({ inputs: [] }, 'x', {}), undefined);
  assert.strictEqual(pickSelectValue(entry, 'Plane', { value: 'Sphere' }), 'Sphere');
});

test('values: flatText keeps quotes literal', () => {
  const text = flatText({ error: 'covered', covered_by: 'say "hi"', effect: { signals: ['clicked'], opened: { kind: 'popup' } } });
  assert.strictEqual(text, 'error=covered; covered_by=say "hi"; effect.signals=[clicked]; effect.opened.kind=popup');
  assert.ok(!text.includes(String.fromCharCode(92)));
});

test('classify: documented no-ops', () => {
  assert.ok(documentedNoop({ id: 'workspace.evolve', value: true }, {}).skip);
  assert.strictEqual(documentedNoop({ id: 'workspace.design', value: false }, {}), null);
  assert.ok(documentedNoop({ id: 'evolve.runCountLabel' }, {}).ok);
  assert.ok(documentedNoop({ id: 'global.workspaceToolbarSpacer' }, {}).ok);
  assert.ok(documentedNoop({ id: 'design.undo' }, { title: 'Undo' }).judge);
  const noEffect = { ok: true, structured: { warning: 'no_effect', warnings: ['no_effect'] } };
  assert.strictEqual(mapServerFindings(noEffect, [], false, { ok: 'label' }).verdict, 'ok');
  assert.strictEqual(mapServerFindings(noEffect, [], false, { judge: 'stack' }), null);
  assert.strictEqual(mapServerFindings(noEffect, [], false, null).kind, 'no_effect');
});

test('classify: opened windows and outside-window targets', () => {
  const opened = { ok: true, structured: { warning: 'no_effect', warnings: ['no_effect'], effect: { opened: { kind: 'popup' } } } };
  assert.strictEqual(mapServerFindings(opened, [], false, null), null);
  const outside = { ok: false, text: 'x', structured: { error: 'target_outside_window', point: [1, 2], window_rect: [0, 0, 10, 10] } };
  const m = mapServerFindings(outside, [], false, null);
  assert.strictEqual(m.kind, 'layout');
  assert.ok(m.observation.includes('target_outside_window'));
});
