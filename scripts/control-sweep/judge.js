// One-shot Ollama judge. The model answers one narrow question per control;
// the driver validates the answer and never lets the model choose actions.
'use strict';
const fs = require('fs');
const { KINDS, JUDGE_SCHEMA, validateAnswer } = require('./classify');

const OLLAMA = process.env.OLLAMA_HOST ? `http://${process.env.OLLAMA_HOST.replace(/^https?:\/\//, '')}` : 'http://localhost:11434';
const MAX_EVIDENCE = 4500; // characters, about 1200 tokens, so the prompt stays near 1500

const SYSTEM = [
  'You check one control of a desktop application after a test driver pressed it.',
  'Compare the documented behavior with what happened. Use only the evidence given.',
  'Answer with one JSON object: verdict, kind, observation, quote.',
  'verdict: ok (the effect matches the documentation), no_effect (nothing observable changed),',
  'broken (an error, or an effect the documentation contradicts), unclear (the evidence cannot decide).',
  'kind: null for ok and unclear, otherwise one finding kind from the list.',
  'observation: one sentence about what happened.',
  'quote: copy an exact substring of the EVIDENCE block that supports the verdict, character for character.',
  'Quote a short run of plain words from one line; leave out quotation marks and backslashes.',
  'Compare against DOCUMENTED WHAT and HOW. DOCUMENTED DATA EFFECTS none means the model and files do not change; showing UI is still expected.',
  'A file picker or dialog that the driver closed without choosing anything is ok when the documentation says the control opens it.',
  'Opening a dialog, panel, menu or tab, printing to the console, or changing a value counts as an effect.',
  'OPENED means the control opened a popup menu or modal window, which counts as an effect; the driver then closed it with Escape.',
  'HELD means the control opened a popup menu or modal window that the driver then closed; the NEW WIDGETS in RECOVERY lines show what opened.',
  'If the documentation says the control needs a selection, input or model that is missing, and the evidence shows that reason, answer ok.',
].join('\n');

function kindLines() {
  return Object.entries(KINDS).map(([k, v]) => `- ${k}: ${v}`).join('\n');
}

function buildPrompt(evidenceText) {
  const evidence = evidenceText.length > MAX_EVIDENCE ? evidenceText.slice(0, MAX_EVIDENCE) + '\n[trimmed]' : evidenceText;
  return { evidence, user: `Finding kinds:\n${kindLines()}\n\nEVIDENCE\n${evidence}\nEND EVIDENCE` };
}

async function ollamaChat(model, messages, options) {
  const body = {
    model, messages, stream: false, format: JUDGE_SCHEMA, think: false,
    options: { temperature: 0, num_ctx: 16384, ...(options || {}) },
  };
  let response = await fetch(`${OLLAMA}/api/chat`, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body) });
  if (!response.ok) {
    const text = await response.text();
    if (/think/i.test(text)) { // model without a thinking switch
      delete body.think;
      response = await fetch(`${OLLAMA}/api/chat`, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body) });
      if (!response.ok) throw new Error(`ollama ${response.status}: ${await response.text()}`);
    } else throw new Error(`ollama ${response.status}: ${text}`);
  }
  const json = await response.json();
  return { content: (json.message && json.message.content) || '', eval_count: json.eval_count, total_duration: json.total_duration };
}

// Returns {verdict, kind, observation, quote, attempts:[...], valid}.
async function judge(model, evidenceText, act, stub) {
  const { evidence, user } = buildPrompt(evidenceText);
  const messages = [{ role: 'system', content: SYSTEM }, { role: 'user', content: user }];
  const attempts = [];
  for (let i = 0; i < 2; i++) {
    let reply;
    try {
      reply = stub ? { content: stub(evidence, act) } : await ollamaChat(model, messages);
    } catch (err) {
      attempts.push({ error: err.message });
      break;
    }
    const check = validateAnswer(reply.content, evidence, act);
    attempts.push({ raw: reply.content, eval_count: reply.eval_count, total_duration: reply.total_duration, validation: check.ok ? 'ok' : check.reason });
    if (check.ok) return { ...check.answer, valid: true, attempts, prompt: { system: SYSTEM, user } };
    messages.push({ role: 'assistant', content: reply.content });
    messages.push({ role: 'user', content: `Rejected: ${check.reason}. Answer again. The quote must be copied exactly from the EVIDENCE block.` });
  }
  return { verdict: 'unclear', kind: null, observation: 'The model answer failed validation twice.', quote: '', valid: false, attempts, prompt: { system: SYSTEM, user } };
}

// Stub judge for dry runs: deterministic, quotes the first evidence line.
function stubJudge(evidence, act) {
  const first = evidence.split('\n').find((l) => l.startsWith('RESULT:')) || evidence.split('\n')[0];
  const error = act && act.structured && act.structured.error;
  return JSON.stringify({
    verdict: error ? 'unclear' : 'ok', kind: null,
    observation: error ? 'Stub judge: the action returned an error.' : 'Stub judge: the action returned an effect.',
    quote: first,
  });
}

// Optional vision pass for layout only. The model's opinion is unverified.
async function visionLayout(model, pngPath, label) {
  const image = fs.readFileSync(pngPath).toString('base64');
  const body = {
    model, stream: false, think: false,
    options: { temperature: 0, num_ctx: 16384 },
    format: { type: 'object', properties: { layout_problem: { type: 'boolean' }, description: { type: 'string' } }, required: ['layout_problem', 'description'] },
    messages: [{ role: 'user', content: `This is a capture of a desktop window after pressing "${label}". Is any text clipped, overlapping or unreadable? Answer in JSON.`, images: [image] }],
  };
  const response = await fetch(`${OLLAMA}/api/chat`, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body) });
  if (!response.ok) return { error: `ollama ${response.status}: ${await response.text()}` };
  const json = await response.json();
  return { raw: json.message && json.message.content, confidence: 'unverified' };
}

module.exports = { judge, stubJudge, visionLayout, buildPrompt, SYSTEM };
