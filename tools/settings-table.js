#!/usr/bin/env node
/* SPDX-License-Identifier: GPL-3.0-or-later
 * app-settings-rows: writes web/settings-table.js, the settings table as the radio lists it on the link, from
 * firmware/settings/settings.c, so the demo shows every group and row the radio has. The web tests run it with
 * --check (web/test/settings-table.test.js) and fail when the file is out of date; `node tools/settings-table.js`
 * writes it again. Ids, kinds and flags as firmware/menuwalk/menuwalk.c gives them (mw_row_id, mw_row_kind,
 * mw_row_flags, mw_all_next): groups 0xD000 + group + 1, rows 0x4000 + store id or 0x1000 + n, PMR-171 rows only. */
'use strict';
const fs = require('node:fs'), path = require('node:path');
const ROOT = path.resolve(__dirname, '..');
const SRC = path.join(ROOT, 'firmware/settings/settings.c'), HDR = path.join(ROOT, 'firmware/settings/settings.h');
const OUT = path.join(ROOT, 'web/settings-table.js');
const PMR171 = 1;   // ST_M_PMR171
const KIND = [1, 2, 3, 6, 5, 4];   // enum st_kind (LIST, NUM, ONOFF, TEXT, ACTION, INFO) to MENU_ITEM kinds

function tokens(src) {   // C tokens, comments and preprocessor lines left out
  const out = [], re = /\/\*[\s\S]*?\*\/|\/\/[^\n]*|^[ \t]*#[^\n]*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|[A-Za-z_]\w*|0[xX][0-9a-fA-F]+[uUlL]*|\d+[uUlL]*|\S/gm;
  let m;
  while ((m = re.exec(src))) {
    const t = m[0];
    if (t.startsWith('/*') || t.startsWith('//')) continue;
    if (/^[ \t]*#/.test(t)) { out.push({ pp: t.trim() }); continue; }
    out.push(t);
  }
  return out;
}
const str = t => JSON.parse(t.replace(/\\x([0-9a-fA-F]{2})/g, '\\u00$1'));
function defines(src, into) {
  for (const m of src.matchAll(/^#define\s+(\w+)\s+([^\n/]*)/gm)) into[m[1]] = m[2].trim();
  const k = src.match(/enum\s+st_kind\s*\{([^}]*)\}/);
  if (k) k[1].split(',').forEach((n, i) => { into[n.split('=')[0].trim()] = String(i); });
  return into;
}
function number(expr, defs, seen) {   // a constant expression of numbers, macros and + - | ( )
  const t = expr.replace(/\b([A-Za-z_]\w*)\b/g, n => {
    if (!(n in defs)) throw new Error('settings-table: unknown name ' + n + ' in ' + expr);
    if ((seen || []).includes(n)) throw new Error('settings-table: loop at ' + n);
    return '(' + number(defs[n], defs, (seen || []).concat(n)) + ')';
  }).replace(/(\d)[uUlL]+\b/g, '$1');
  if (!/^[\d\sxXa-fA-F+\-|()*]*$/.test(t)) throw new Error('settings-table: not a constant: ' + expr);
  return Number(Function('"use strict"; return (' + t + ');')());
}

function rowIndex(hdr) {   // enum st_row: each ST_R_ name to its row of st_table
  const m = hdr.replace(/\/\*[\s\S]*?\*\//g, '').replace(/\/\/[^\n]*/g, '').match(/enum\s+st_row\s*\{([^}]*)\}/);
  if (!m) throw new Error('settings-table: no enum st_row in settings.h');
  const at = {};
  let n = 0;
  for (const part of m[1].split(',')) {
    const [name, val] = part.split('=').map(x => x.trim());
    if (!name) continue;
    if (val !== undefined) n = Number(val);
    at[name] = n++;
  }
  return at;
}
// fix-344-5: the rows whose range is live on the radio (it moves with the mode or the board): each `row == ST_R_X` in
// settings.c's row_lo and row_hi. st_lo and st_hi must be those two and nothing else, and any other use of the row or
// of the entry in them throws, so a live range this tool can't read fails the table's --check, never goes unmarked.
function liveNames(tk) {
  const body = (fn, ret) => {
    const k = tk.findIndex((t, j) => t === fn && tk[j - 1] === 'int32_t' && tk[j + 1] === '(');
    if (k < 0) throw new Error('settings-table: no ' + fn + ' in settings.c to read the live ranges from');
    const close = tk.indexOf(')', k), params = [];
    for (let j = k + 2; j <= close; j++) if (tk[j] === ',' || tk[j] === ')') params.push(tk[j - 1]);
    let j = tk.indexOf('{', close) + 1;
    const from = j;
    for (let d = 1; d; j++) d += tk[j] === '{' ? 1 : tk[j] === '}' ? -1 : 0;
    return { params, tk: tk.slice(from, j - 1), ret };
  };
  for (const [fn, inner] of [['st_lo', 'row_lo'], ['st_hi', 'row_hi']]) {
    const b = body(fn);
    if (b.tk.join(' ') !== 'return row < ST_ROWS ? ' + inner + ' ( row , & st_table [ row ] ) : 0 ;') throw new Error('settings-table: ' + fn + ' is not only ' + inner + ': mark its live range here');
  }
  const names = [];
  for (const fn of ['row_lo', 'row_hi']) {
    const { params: [row, ent], tk: b } = body(fn), bad = j => { throw new Error('settings-table: ' + fn + ' reads a live range this tool can\'t mark: ' + b.slice(Math.max(0, j - 3), j + 5).join(' ')); };
    for (let j = 0; j < b.length; j++) {
      if (b[j] === row) {
        if (b[j + 1] === '=' && b[j + 2] === '=' && /^ST_R_\w+$/.test(b[j + 3])) names.push(b[j + 3]);
        else if (b[j - 1] === '=' && b[j - 2] === '=' && /^ST_R_\w+$/.test(b[j - 3])) names.push(b[j - 3]);
        else bad(j);
      } else if (b[j] === ent && !(b[j + 1] === '-' && b[j + 2] === '>' && (b[j + 3] === 'lo' || b[j + 3] === 'hi'))) bad(j);
    }
  }
  return names;
}

// bias-offset: a row between #ifdef PMR171_DEV_... and #endif is in a test image alone, never in the table
const released = s => s.replace(/^#ifdef PMR171_DEV_\w+[^\n]*\n[\s\S]*?^#endif[^\n]*\n/gm, '');
function generate(src, hdr) {
  src = released(src); hdr = released(hdr);
  const defs = defines(src, defines(hdr, {})), tk = tokens(src), opts = {};
  for (let i = 0; i < tk.length; i++) {   // static const st_opt_t NAME[] ST_BANK2 = { "..", .. };
    if (tk[i] !== 'st_opt_t' || tk[i + 2] !== '[') continue;
    const name = tk[i + 1], list = [];
    let j = tk.indexOf('{', i) + 1;
    for (; tk[j] !== '}'; j++) if (typeof tk[j] === 'string' && tk[j][0] === '"') list.push(str(tk[j]));
    while (list.length && list[list.length - 1] === '') list.pop();   // a list ends with ""
    opts[name] = list;
  }
  let at = tk.indexOf('st_table');
  at = tk.indexOf('{', at) + 1;
  const rows = [];
  for (let depth = 0, field = [], fields = null; at < tk.length; at++) {
    const t = tk[at];
    if (typeof t === 'object') throw new Error('settings-table: a preprocessor line inside the table: ' + t.pp);
    if (depth === 0 && t === '}') break;
    if (depth === 0 && t === ',') continue;
    if (t === '{') { depth++; if (depth === 1) { fields = []; field = []; continue; } }
    if (t === '}') { depth--; if (depth === 0) { if (field.length) fields.push(field); rows.push(fields); continue; } }
    if (t === '(') depth++;
    if (t === ')') depth--;
    if (depth === 1 && t === ',') { fields.push(field); field = []; } else field.push(t);
  }
  const text = f => f.every(t => t[0] === '"') ? f.map(str).join('') : f.join(' ') === 'NULL' ? null : (() => { throw new Error('settings-table: not a string: ' + f.join(' ')); })();
  const groups = [], out = [], idOf = [], hioff = [], glue = [], tenths = [], stored = [], rowAt = rowIndex(hdr);
  if (rowAt.ST_ROWS !== rows.length) throw new Error('settings-table: enum st_row has ' + rowAt.ST_ROWS + ' rows, st_table ' + rows.length);
  for (const [ri, f] of rows.entries()) {
    if (f.length !== 15) throw new Error('settings-table: a row of ' + f.length + ' fields: ' + f.flat().join(' ').slice(0, 80));
    const n = i => number(f[i].join(' '), defs);
    const [key, group, kind, flags, models, mul, lo, hi, step] = [0, 1, 2, 3, 4, 5, 6, 7, 8].map(n);
    if (!(models & PMR171)) continue;
    const label = text(f[9]), unit = text(f[10]), zero = text(f[11]), help = text(f[14]) || '';
    const optName = f[12].join(' '), om = optName.match(/^(\w+)(?: \+ (\d+))?$/), choices = optName === 'NULL' ? null : om && opts[om[1]] ? opts[om[1]].slice(Number(om[2] || 0)) : undefined;   // a list, or one from its n-th choice on
    if (choices === undefined) throw new Error('settings-table: no choices named ' + optName);
    const gid = 0xD000 + group + 1;
    if (!groups.includes(gid)) groups.push(gid);
    idOf[ri] = key >= 0x1000 ? key : 0x4000 + key;
    if (flags & 16) hioff.push(idOf[ri]);   // ST_F_HIOFF
    if (flags & 4) stored.push(idOf[ri]);   // ST_F_STORED: nothing acts on it yet, drawn with " *" on the radio
    if (flags & 32) (/ watts$/.test(label) ? tenths : glue).push(idOf[ri]);   // ST_F_GLUE: st_row_text, pmr171_uiapps_glue.c
    out.push([key >= 0x1000 ? key : 0x4000 + key, gid, KIND[kind], 1 | (flags & 1 ? 2 : 0) | (flags & 2 ? 4 : 0), label, lo, hi, step, mul, unit, zero, choices, help, flags & 8 ? 1 : 0]);
  }
  const live = [...new Set(liveNames(tk).map(n => { if (!(n in rowAt)) throw new Error('settings-table: no row ' + n); return idOf[rowAt[n]]; }))].filter(x => x !== undefined);
  const gnames = [...src.matchAll(/^\s*\{\s*"([^"]*)",\s*"[^"]*"\s*\},/gm)].map(m => m[1]);
  const lines = groups.map(g => '    [' + g + ', ' + JSON.stringify(gnames[g - 0xD001]) + '],');
  return '/* SPDX-License-Identifier: GPL-3.0-or-later\n * Made by tools/settings-table.js from firmware/settings/settings.c: do not edit. The settings table as the\n' +
    ' * PMR-171 lists it on the link. groups: [id, name]; rows: [id, group id, kind, MENU_ITEM flags, label, lo, hi, step,\n' +
    ' * mul, unit, zero text, choices or null, help, rev (1: shown as hi - stored)]. live: the rows whose range moves with the\n' +
    ' * mode or the board (settings.c row_lo, row_hi), read again when the mode or the step tops change. hioff: number rows whose top shows the zero text too; tenths:\n * rows stored in 0.1 W and shown as "12.3 W"; glue: rows whose text the radio may make up as it goes; stored: rows nothing acts on yet. */\n(function (root) {\n  const api = {\n  groups: [\n' + lines.join('\n') +
    '\n  ],\n  rows: [\n' + out.map(r => '    ' + JSON.stringify(r) + ',').join('\n') + '\n  ],\n  live: ' + JSON.stringify(live) + ',\n  hioff: ' + JSON.stringify(hioff) + ',\n  tenths: ' + JSON.stringify(tenths) + ',\n  glue: ' + JSON.stringify(glue) + ',\n  stored: ' + JSON.stringify(stored) + ',\n  };\n' +
    '  root.OprotoSettingsTable = api;\n  if (typeof module !== \'undefined\' && module.exports) module.exports = api;\n})(typeof window !== \'undefined\' ? window : globalThis);\n';
}
// A checkout with CRLF line endings (Windows, core.autocrlf) reads the same as one with LF (#77 round 4).
const lf = s => s.replace(/\r\n/g, '\n');
const build = () => generate(lf(fs.readFileSync(SRC, 'utf8')), lf(fs.readFileSync(HDR, 'utf8')));
const upToDate = (text, want) => lf(text) === (want === undefined ? build() : want);
module.exports = { generate, build, upToDate, OUT };
if (require.main === module) {
  const want = build();
  if (process.argv.includes('--check')) {
    const ok = fs.existsSync(OUT) && upToDate(fs.readFileSync(OUT, 'utf8'), want);
    console.log(ok ? 'settings-table: up to date' : 'settings-table: web/settings-table.js is out of date; run node tools/settings-table.js');
    process.exit(ok ? 0 : 1);
  }
  fs.writeFileSync(OUT, want);
  console.log('settings-table: wrote ' + path.relative(ROOT, OUT));
}
