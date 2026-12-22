/* The notice that new firmware of ours is out (the owner, 22 Dec 2026). When the app connects to a radio, at most once a
 * day it asks GitHub for our releases through fwlib.js's list (the same one call, only api.github.com, the same token
 * rules) and keeps the answer, so a reconnect the same day asks nothing. It compares the newest release on the channel
 * the user watches (stable, or testing, which also counts a newer stable) with the release name the radio gives in
 * HELLO_ACK (protocol 1.3). A radio that gives none is compared with the name this app last wrote to a radio, and the
 * line says so; with no such name the radio's version is unknown and nothing shows (review of #286: else the line came
 * back on every connect). Nothing shows when GitHub can't be reached or refuses: a background check raises no error. Each release
 * can be hidden; a newer one shows again. The setting (on by default) and the channel are kept in local storage.
 * The logic only: the page's part is fwnotice-ui.js. */
(function (root) {
  const KEYS = { on: 'pmr.fwnotice.on', channel: 'pmr.fwnotice.channel', asked: 'pmr.fwnotice.asked',
    seen: 'pmr.fwnotice.seen', hidden: 'pmr.fwnotice.hidden', wrote: 'pmr.fwnotice.wrote' };
  const DAY = 24 * 3600 * 1000, HIDDEN_MAX = 20;
  const RELEASES = 'https://github.com/picocryptfan/openpmr/releases';
  // the link the notice opens: the release's own page only when it is on https://github.com/ (review of #286)
  const safeLink = l => (typeof l === 'string' && l.startsWith('https://github.com/') ? l : RELEASES);

  const get = (s, k) => { try { return s ? s.getItem(k) : null; } catch (e) { return null; } };
  const put = (s, k, v) => { try { if (s) { if (v === null) s.removeItem(k); else s.setItem(k, v); } } catch (e) { /* storage off */ } };
  const json = (s, k) => { try { return JSON.parse(get(s, k) || 'null'); } catch (e) { return null; } };

  // A release name: 1.0, 1.0-beta1, 1.0-beta1-test.12, with or without the tag's leading v. A "-test.N" build is a
  // build for testers ahead of the name before it (docs/release-checklist.md 1.2), so it sorts below that name.
  // Anything else (a "dev-" build) has no order: null.
  function parse(name) {
    const m = /^v?(\d+(?:\.\d+)*)(?:-([a-z]+)(\d*))?(?:-test\.(\d+))?$/i.exec(String(name || '').trim());
    if (!m) return null;
    return { nums: m[1].split('.').map(Number), pre: m[2] ? m[2].toLowerCase() : null, preN: m[3] ? Number(m[3]) : 0,
      test: m[4] !== undefined ? Number(m[4]) : null };
  }
  // 1 when a is newer, -1 when older, 0 the same, null when either has no order
  function compare(a, b) {
    const x = parse(a), y = parse(b);
    if (!x || !y) return null;
    for (let i = 0; i < Math.max(x.nums.length, y.nums.length); i++) {
      const d = (x.nums[i] || 0) - (y.nums[i] || 0);
      if (d) return Math.sign(d);
    }
    if (x.pre !== y.pre) return !x.pre ? 1 : !y.pre ? -1 : x.pre < y.pre ? -1 : 1;
    if (x.preN !== y.preN) return Math.sign(x.preN - y.preN);
    if (x.test !== y.test) return x.test === null ? 1 : y.test === null ? -1 : Math.sign(x.test - y.test);
    return 0;
  }
  const bare = tag => String(tag || '').replace(/^v(?=\d)/, '');

  function isOn(s) { return get(s, KEYS.on) !== '0'; }
  function setOn(s, on) { put(s, KEYS.on, on ? null : '0'); }
  function channel(s) { return get(s, KEYS.channel) === 'testing' ? 'testing' : 'stable'; }
  function setChannel(s, c) { put(s, KEYS.channel, c === 'testing' ? 'testing' : null); }
  function hide(s, tag) {
    const list = (json(s, KEYS.hidden) || []).filter(t => t !== tag);
    list.push(tag);
    put(s, KEYS.hidden, JSON.stringify(list.slice(-HIDDEN_MAX)));
  }
  // the name of what this app wrote last (the radio's own answer after a cable update, else the file's); none clears it
  function wrote(s, name, now) {
    put(s, KEYS.wrote, name ? JSON.stringify({ name: String(name), time: now || 0 }) : null);
  }

  // the release to tell of: stable's newest; on testing the newer of testing's and stable's
  function pick(seen, ch) {
    if (!seen) return null;
    if (ch !== 'testing') return seen.stable || null;
    const t = seen.testing, st = seen.stable;
    if (!t || !st) return t || st || null;
    const c = compare(t.tag, st.tag);
    return c === null ? (t.time >= st.time ? t : st) : c >= 0 ? t : st;
  }

  // the line for a release, or null when there is nothing to tell
  function line(rel, ch, radio, last, hidden) {
    if (!rel || (hidden || []).includes(rel.tag)) return null;
    const v = bare(rel.tag), out = 'OpenPMR ' + v + ' (' + (rel.channel || ch) + ') is out; ';
    const vs = (other, says) => {
      const c = compare(v, other);
      if (c === 0 || (c === null && bare(other) === v) || (c !== null && c < 0)) return null;
      return out + says;
    };
    if (radio) return vs(radio, /^dev-/.test(radio) ? 'this radio runs a development build (' + radio + ').' : 'this radio has ' + radio + '.');
    if (last && last.name) return vs(last.name, 'this radio doesn\'t say which version it runs; this app last wrote ' + last.name + ' to a radio.');
    return null;   // the radio's version is unknown: nothing to compare with
  }

  const brief = r => (r ? { tag: r.tag, name: r.name, link: r.link, time: r.time, channel: r.channel } : null);

  // On connecting: o = { storage, fx, token, now, release (HELLO_ACK's, or empty), list (fwlib's listReleases) }.
  // Resolves to { tag, text, link } or null. GitHub is asked when the last answer is a day old or more (or the clock
  // went back); an answer, a refusal included, counts as the day's ask; no network doesn't.
  async function check(o) {
    const s = o.storage;
    if (!isOn(s)) return null;
    const asked = Number(get(s, KEYS.asked)) || 0;
    let seen = json(s, KEYS.seen);
    if (!(o.now >= asked && o.now - asked < DAY)) {
      try {
        const ch = await o.list(o.fx, o.token);
        seen = { testing: brief(ch && ch.testing), stable: brief(ch && ch.stable) };
        put(s, KEYS.seen, JSON.stringify(seen));
        put(s, KEYS.asked, String(o.now));
      } catch (e) {
        if (e && e.status) put(s, KEYS.asked, String(o.now));
        return null;
      }
    }
    if (!seen) return null;
    const ch = channel(s), rel = pick(seen, ch);
    const text = line(rel, ch, o.release ? String(o.release) : '', json(s, KEYS.wrote), json(s, KEYS.hidden));
    return text ? { tag: rel.tag, text, link: safeLink(rel.link) } : null;
  }

  const api = { KEYS, DAY, RELEASES, safeLink, parse, compare, isOn, setOn, channel, setChannel, hide, wrote, pick, line, check };
  root.PmrFwNotice = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
