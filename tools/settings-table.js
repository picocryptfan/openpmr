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

function generate(src, hdr) {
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
  const groups = [], out = [];
  for (const f of rows) {
    if (f.length !== 15) throw new Error('settings-table: a row of ' + f.length + ' fields: ' + f.flat().join(' ').slice(0, 80));
    const n = i => number(f[i].join(' '), defs);
    const [key, group, kind, flags, models, mul, lo, hi, step] = [0, 1, 2, 3, 4, 5, 6, 7, 8].map(n);
    if (!(models & PMR171)) continue;
    const label = text(f[9]), unit = text(f[10]), zero = text(f[11]), help = text(f[14]) || '';
    const optName = f[12].join(' '), om = optName.match(/^(\w+)(?: \+ (\d+))?$/), choices = optName === 'NULL' ? null : om && opts[om[1]] ? opts[om[1]].slice(Number(om[2] || 0)) : undefined;   // a list, or one from its n-th choice on
    if (choices === undefined) throw new Error('settings-table: no choices named ' + optName);
    const gid = 0xD000 + group + 1;
    if (!groups.includes(gid)) groups.push(gid);
    out.push([key >= 0x1000 ? key : 0x4000 + key, gid, KIND[kind], 1 | (flags & 1 ? 2 : 0) | (flags & 2 ? 4 : 0), label, lo, hi, step, mul, unit, zero, choices, help, flags & 8 ? 1 : 0]);
  }
  const gnames = [...src.matchAll(/^\s*\{\s*"([^"]*)",\s*"[^"]*"\s*\},/gm)].map(m => m[1]);
  const lines = groups.map(g => '    [' + g + ', ' + JSON.stringify(gnames[g - 0xD001]) + '],');
  return '/* SPDX-License-Identifier: GPL-3.0-or-later\n * Made by tools/settings-table.js from firmware/settings/settings.c: do not edit. The settings table as the\n' +
    ' * PMR-171 lists it on the link. groups: [id, name]; rows: [id, group id, kind, MENU_ITEM flags, label, lo, hi, step,\n' +
    ' * mul, unit, zero text, choices or null, help, rev (1: shown as hi - stored)]. */\n(function (root) {\n  const api = {\n  groups: [\n' + lines.join('\n') +
    '\n  ],\n  rows: [\n' + out.map(r => '    ' + JSON.stringify(r) + ',').join('\n') + '\n  ],\n  };\n' +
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
