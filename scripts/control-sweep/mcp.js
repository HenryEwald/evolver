// Minimal stdio JSON-RPC client for bin/evolver-mcp.exe (newline framing, as
// in gui/tests/testmode_tester.py). Every call has a timeout; a closed relay
// rejects all pending calls with code "closed".
'use strict';
const { spawn } = require('child_process');
const readline = require('readline');

class McpError extends Error {
  constructor(code, message) { super(message); this.code = code; }
}

// Error results carry their JSON object as a text item after the summary
// (servers before the change sent it as structuredContent).
function errorData(raw) {
  if (!raw || !raw.isError) return null;
  for (const c of (raw.content || []).slice(1)) {
    if (c.type !== 'text') continue;
    try {
      const value = JSON.parse(c.text);
      if (value && typeof value === 'object' && !Array.isArray(value)) return value;
    } catch { /* plain text */ }
  }
  return null;
}

class McpClient {
  constructor(exe, args, env) {
    this.exe = exe;
    this.args = args;
    this.env = env || process.env;
    this.nextId = 1;
    this.pending = new Map();
    this.closed = false;
    this.stderr = [];
  }

  start() {
    this.child = spawn(this.exe, this.args, { stdio: ['pipe', 'pipe', 'pipe'], env: this.env, windowsHide: true });
    this.child.stdin.on('error', () => {});
    this.child.stderr.on('data', (d) => {
      this.stderr.push(String(d));
      if (this.stderr.length > 50) this.stderr.shift();
    });
    readline.createInterface({ input: this.child.stdout }).on('line', (line) => this.onLine(line));
    this.child.on('exit', (code) => this.onClose(`relay exited with code ${code}`));
    this.child.on('error', (err) => this.onClose(`relay failed: ${err.message}`));
  }

  onLine(line) {
    let msg;
    try { msg = JSON.parse(line); } catch { return; }
    if (msg.id === undefined || !this.pending.has(msg.id)) return;
    const entry = this.pending.get(msg.id);
    this.pending.delete(msg.id);
    clearTimeout(entry.timer);
    if (msg.error) entry.reject(new McpError('rpc', msg.error.message || JSON.stringify(msg.error)));
    else entry.resolve(msg.result);
  }

  onClose(reason) {
    if (this.closed) return;
    this.closed = true;
    this.closeReason = reason;
    for (const entry of this.pending.values()) {
      clearTimeout(entry.timer);
      entry.reject(new McpError('closed', reason));
    }
    this.pending.clear();
  }

  request(method, params, timeoutMs) {
    if (this.closed) return Promise.reject(new McpError('closed', this.closeReason || 'relay closed'));
    const id = this.nextId++;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(id);
        reject(new McpError('timeout', `${method} exceeded ${timeoutMs} ms`));
      }, timeoutMs || 30000);
      this.pending.set(id, { resolve, reject, timer });
      this.child.stdin.write(JSON.stringify({ jsonrpc: '2.0', id, method, params }) + '\n');
    });
  }

  notify(method, params) {
    if (!this.closed) this.child.stdin.write(JSON.stringify({ jsonrpc: '2.0', method, params }) + '\n');
  }

  async initialize(clientName) {
    const result = await this.request('initialize', {
      protocolVersion: '2025-11-25', capabilities: {},
      clientInfo: { name: clientName, version: '1' },
    }, 30000);
    this.notify('notifications/initialized', {});
    return result;
  }

  // Returns {ok, structured, text, raw}. Tool errors are results, not throws.
  async call(name, args, timeoutMs) {
    const raw = await this.request('tools/call', { name, arguments: args || {} }, timeoutMs);
    const text = (raw.content || []).filter((c) => c.type === 'text').map((c) => c.text).join('\n');
    return { ok: !raw.isError, structured: raw.structuredContent || errorData(raw), text, raw };
  }

  stop() {
    try { this.child.stdin.end(); } catch { /* already closed */ }
    setTimeout(() => { try { this.child.kill(); } catch { /* gone */ } }, 2000).unref();
  }
}

module.exports = { McpClient, McpError, errorData };
