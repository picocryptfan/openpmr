#!/usr/bin/env node
/* SPDX-License-Identifier: GPL-3.0-or-later
 * The settings a radio writes into a backup, worded by that version's own firmware/settings/settings.c: each list,
 * number and on/off row a PMR-171 lists, with the text it sends for a stored value. The web tests read an honest file
 * from it (web/test/settings-files.test.js): this checkout's, compiled as the tests run, and the releases', kept in
 * web/test/fixtures/settings-words.json. `node tools/settings-words.js <tag>...` writes that file again from the tags
 * named (needs cc and the tags). No radio is read and no real radio's file is used.
 * A row is [id, "Group / Label", [[stored value, text], ...]]: every value of a short row, some of a long one. */
'use strict';
const fs = require('node:fs'), os = require('node:os'), path = require('node:path'), cp = require('node:child_process');
const ROOT = path.resolve(__dirname, '..'), OUT = path.join(ROOT, 'web/test/fixtures/settings-words.json');
const DIRS = ['firmware/settings', 'firmware/uikeys', 'firmware/keys'];

// The weak functions of settings.c that the radio's glue replaces (pmr171_uiapps_glue.c): the board's step tops, and
// the text of the rows in watts (0.1 W stored; "Power in watts" words its 0 by itself) and of the Satellite row with no
// sets. An older settings.c that lacks one of them never calls it.
const MAIN = `
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"
static int top;
int32_t st_step_top(void) { return top; }
int32_t st_point_step_top(void) { return top; }
void st_row_text(unsigned row, int32_t v, char *buf, size_t n)
{
    const char *l = st_table[row].label;
    if (n) buf[0] = 0;
    if (!strcmp(l, "Point watts") || (!strcmp(l, "Power in watts") && v > 0)) snprintf(buf, n, "%d.%d W", (int)(v / 10), (int)(v % 10));
    if (!strcmp(l, "Satellite")) snprintf(buf, n, "No sets (the app)");
}
int main(int argc, char **argv)
{
    top = argc > 1 ? atoi(argv[1]) : 0;
    for (unsigned r = 0; r < ST_ROWS; r++) {
        const st_entry_t *e = &st_table[r];
        if (!(e->models & ST_M_PMR171) || !(e->kind == ST_NUM || e->kind == ST_LIST || e->kind == ST_ONOFF)) continue;
        const long lo = e->lo, hi = e->hi, span = hi - lo;
        for (long v = lo; v <= hi; v++) {
            if (span > 80 && v > lo + 2 && v < hi - 2 && (v - lo) % (span / 6)) continue;
            char t[128];
            st_text(r, (int32_t)v, t, sizeof t);
            if (e->kind == ST_LIST && !strcmp(t, "-")) continue;   /* freedv-out: a kept number no radio can store */
            printf("%u\\t%s / %s\\t%ld\\t%s\\n", (unsigned)(e->key >= ST_KEY_NONE ? e->key : 0x4000 + e->key), st_groups[e->group].name, e->label, v, t);
        }
    }
    return 0;
}
`;

// The rows of the firmware under dir, on a board whose top step is top (0: not known); null with no C compiler.
function words(dir, top) {
  if (cp.spawnSync('cc', ['--version'], { stdio: 'ignore' }).error) return null;
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'settings-words-'));
  try {
    fs.writeFileSync(path.join(tmp, 'main.c'), MAIN);
    cp.execFileSync('cc', ['-w', ...DIRS.map(d => '-I' + path.join(dir, d)), path.join(tmp, 'main.c'), path.join(dir, DIRS[0], 'settings.c'), '-o', path.join(tmp, 'words')]);
    const rows = new Map();
    for (const l of cp.execFileSync(path.join(tmp, 'words'), [String(top || 0)], { encoding: 'utf8', maxBuffer: 1e8 }).trimEnd().split('\n')) {
      const [id, label, v, text] = l.split('\t');
      if (!rows.has(id)) rows.set(id, [Number(id), label, []]);
      rows.get(id)[2].push([Number(v), text]);
    }
    return [...rows.values()];
  } finally { fs.rmSync(tmp, { recursive: true }); }
}
const here = top => words(ROOT, top);
function ofTag(tag) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'settings-tag-'));
  try {
    cp.execFileSync('tar', ['-x', '-C', tmp], { input: cp.execFileSync('git', ['-C', ROOT, 'archive', tag, '--', ...DIRS], { maxBuffer: 1e9 }) });
    return words(tmp, 0);
  } finally { fs.rmSync(tmp, { recursive: true }); }
}
module.exports = { here, OUT };
if (require.main === module) {
  const tags = process.argv.slice(2), rows = new Map();   // a row that is the same in several versions is kept once
  if (!tags.length) { console.error('settings-words: name the release tags'); process.exit(1); }
  tags.forEach((tag, n) => { for (const r of ofTag(tag)) { const k = JSON.stringify(r); if (!rows.has(k)) rows.set(k, []); rows.get(k).push(n); } });
  fs.mkdirSync(path.dirname(OUT), { recursive: true });
  fs.writeFileSync(OUT, '{"made_by": "node tools/settings-words.js ' + tags.join(' ') + '",\n"versions": ' + JSON.stringify(tags) + ',\n"rows": [\n' +
    [...rows].map(([k, at]) => '[' + JSON.stringify(at) + ',' + k.slice(1)).join(',\n') + '\n]}\n');
  console.log('settings-words: ' + rows.size + ' rows of ' + tags.length + ' versions');
}
