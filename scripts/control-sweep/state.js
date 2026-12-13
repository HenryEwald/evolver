// Checkpoint and resume. sweep-state.json is rewritten after every control,
// so a rerun with --resume never repeats a control that already has a result.
'use strict';
const fs = require('fs');
const path = require('path');

const STATE_FILE = 'sweep-state.json';

function newState(options) {
  return {
    format: 1,
    status: 'running', // running | restart | done | budget
    started: new Date().toISOString(),
    model: options.model,
    judge: options.judge,
    workspaces: options.workspaces,
    max_minutes: options.maxMinutes,
    elapsed_ms: 0,
    gui_starts: 0,
    controls: {}, // key -> result record
    order: [], // keys in visit order
    workspaces_reached: {},
    layout_seen: {}, // kind|object_path -> issue id or null
    pending_incidents: [],
    incidents: [],
    issues: [],
    action_log: [],
  };
}

function controlKey(workspace, id) {
  return `${workspace}:${id}`;
}

function loadState(dir) {
  const file = path.join(dir, STATE_FILE);
  if (!fs.existsSync(file)) return null;
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function saveState(dir, state) {
  const file = path.join(dir, STATE_FILE);
  const tmp = file + '.tmp';
  fs.writeFileSync(tmp, JSON.stringify(state, null, 1));
  fs.renameSync(tmp, file);
}

// A control is done once it has any result, including skipped, crash or hang.
function isJudged(state, key) {
  return Object.prototype.hasOwnProperty.call(state.controls, key);
}

function markControl(state, key, record) {
  if (!isJudged(state, key)) state.order.push(key);
  state.controls[key] = record;
}

// The newest sweep-* folder under the profile workspace, for --resume.
function latestPack(workspaceDir) {
  if (!fs.existsSync(workspaceDir)) return null;
  const packs = fs.readdirSync(workspaceDir)
    .filter((n) => n.startsWith('sweep-') && fs.existsSync(path.join(workspaceDir, n, STATE_FILE)))
    .sort();
  return packs.length ? path.join(workspaceDir, packs[packs.length - 1]) : null;
}

function overBudget(state, sinceMs) {
  return state.elapsed_ms + (Date.now() - sinceMs) > state.max_minutes * 60000;
}

module.exports = { STATE_FILE, newState, controlKey, loadState, saveState, isJudged, markControl, latestPack, overBudget };
