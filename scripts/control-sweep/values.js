// Value choice for set and select acts, and plain-text rendering of results
// for the judge. No I/O, so test/sweep.test.js covers it.
'use strict';

const NUMBER = /^-?\d+(\.\d+)?(e[-+]?\d+)?$/i;

// Parses a catalog input range ("greater than 0", "1 to 100", "0 or more",
// "strictly between 0 and 90", "Wetted or Outer", "xy, yz or zx").
// Returns {min, max, minOpen, maxOpen} for numbers, {items} for a list, or null.
function parseRange(text) {
  if (typeof text !== 'string' || !text.trim()) return null;
  const t = text.trim();
  let m;
  if ((m = /^greater than (-?[\d.e+-]+)$/i.exec(t))) return { min: Number(m[1]), minOpen: true };
  if ((m = /^less than (-?[\d.e+-]+)$/i.exec(t))) return { max: Number(m[1]), maxOpen: true };
  if ((m = /^(-?[\d.e+-]+) or more$/i.exec(t))) return { min: Number(m[1]) };
  if ((m = /^(-?[\d.e+-]+) or less$/i.exec(t))) return { max: Number(m[1]) };
  if ((m = /^(-?[\d.e+-]+) to (-?[\d.e+-]+)$/i.exec(t))) return { min: Number(m[1]), max: Number(m[2]) };
  if ((m = /^strictly between (-?[\d.e+-]+) and (-?[\d.e+-]+)$/i.exec(t))) return { min: Number(m[1]), max: Number(m[2]), minOpen: true, maxOpen: true };
  if (/\d/.test(t) && !/[,]| or /.test(t)) return null;
  const items = t.split(/,\s*|\s+or\s+/).map((s) => s.trim()).filter(Boolean);
  return items.length > 1 ? { items } : null;
}

function inRange(v, r) {
  if (!Number.isFinite(v)) return false;
  if (r.min !== undefined && (r.minOpen ? v <= r.min : v < r.min)) return false;
  if (r.max !== undefined && (r.maxOpen ? v >= r.max : v > r.max)) return false;
  return true;
}

// The input that carries the control's value: the one named value, else the
// only input, else the last one with a range.
function valueInput(entry) {
  const inputs = (entry && entry.inputs) || [];
  return inputs.find((i) => i.name === 'value') || (inputs.length === 1 ? inputs[0] : null)
    || [...inputs].reverse().find((i) => i.range) || null;
}

// A value for a set act that differs from the current one and lies in the
// documented range. Hints win. Returns undefined when nothing fits.
function pickSetValue(entry, current, hint) {
  if (hint && hint.value !== undefined) return hint.value;
  const input = valueInput(entry);
  const range = parseRange(input && input.range);
  const cur = String(current === undefined || current === null ? '' : current).trim();
  if (range && range.items) return range.items.find((i) => i.toLowerCase() !== cur.toLowerCase());
  if (!NUMBER.test(cur)) return undefined;
  const n = Number(cur);
  const integer = /^-?\d+$/.test(cur);
  const r = range || {};
  const candidates = integer ? [n + 1, n - 1, n * 2, (r.min || 0) + 1] : [n * 2, n / 2, n + 1, n === 0 ? 1 : -n];
  if (r.min !== undefined && r.max !== undefined) candidates.push(integer ? Math.round((r.min + r.max) / 2) : (r.min + r.max) / 2);
  const pick = candidates.find((v) => v !== n && inRange(v, r));
  return pick === undefined ? undefined : String(pick);
}

// An item for a select act other than the current one: a hint, else the
// documented range's list.
function pickSelectValue(entry, current, hint) {
  if (hint && hint.value !== undefined) return hint.value;
  const input = valueInput(entry);
  const range = parseRange(input && input.range);
  if (!range || !range.items) return undefined;
  const cur = String(current === undefined || current === null ? '' : current).trim().toLowerCase();
  return range.items.find((i) => i.toLowerCase() !== cur);
}

// key=value text without JSON escaping, so a model can quote a fragment
// character for character. Nested keys join with dots; arrays with commas.
function flatText(value, prefix) {
  const out = [];
  const walk = (v, key) => {
    if (v === null || v === undefined) { if (key) out.push(`${key}=null`); return; }
    if (Array.isArray(v)) {
      if (v.every((x) => x === null || typeof x !== 'object')) { out.push(`${key}=[${v.join(', ')}]`); return; }
      v.forEach((x, i) => walk(x, `${key}[${i}]`));
      return;
    }
    if (typeof v === 'object') {
      const keys = Object.keys(v);
      if (!keys.length) { if (key) out.push(`${key}={}`); return; }
      for (const k of keys) walk(v[k], key ? `${key}.${k}` : k);
      return;
    }
    out.push(key ? `${key}=${v}` : String(v));
  };
  walk(value, prefix || '');
  return out.join('; ');
}

module.exports = { parseRange, pickSetValue, pickSelectValue, flatText, valueInput };
