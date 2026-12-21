/* Firmware from our GitHub repository: a pre-release is "testing", a release is "stable", each carrying FW-NEW.bin and
 * manifest.json (version, size, SHA-256, model, variant). The repository is public (6 Dec 2026), so the list and the
 * files need no token; a token is only for a private copy (fine-grained, this one repository, Contents read-only),
 * pasted once, kept in this computer's local storage, shown by its last 4 characters only, never logged and sent
 * nowhere but api.github.com. When GitHub refuses (its limit, no network) the message says why and offers the
 * firmware built into the app.
 * Downloads go through the native app's fetchAny when it has one (no cross-origin limits there), else fetch; a browser
 * that blocks the file server gets a plain message and the release's link. Nothing here writes to GitHub. */
(function (root) {
  const REPO = 'picocryptfan/openpmr', API = 'https://api.github.com';
  const TOKEN_KEY = 'pmr.github.token';
  const BIN = 'FW-NEW.bin', MANIFEST = 'manifest.json';
  const HOW = 'A token is needed only if the repository is private. Then make a fine-grained token on GitHub (Settings, ' +
    'Developer settings, Fine-grained tokens) for the one repository ' + REPO + ', with Contents read-only and nothing ' +
    'else, and paste it here.';
  const BUILT = ' You can use the firmware built into this app instead.';

  // the token, in the given storage (localStorage on the page); a storage that is off keeps nothing
  function tokenStore(storage) {
    const get = () => { try { return (storage && storage.getItem(TOKEN_KEY)) || ''; } catch (e) { return ''; } };
    return {
      get,
      set(t) {
        const v = String(t || '').trim();
        if (!/^[A-Za-z0-9_]{20,255}$/.test(v)) throw new Error('That doesn\'t look like a GitHub token. ' + HOW);
        try { storage.setItem(TOKEN_KEY, v); } catch (e) { throw new Error('This browser\'s storage is off, so the token can\'t be kept.'); }
      },
      forget() { try { storage.removeItem(TOKEN_KEY); } catch (e) { /* storage off: nothing kept */ } },
      masked() { const t = get(); return t ? '…' + t.slice(-4) : ''; },
    };
  }

  // fetchAny from the native app (web/native.js) when it is there, else the page's fetch
  function pickFetch(w) {
    const n = w && (w.PmrNative || w.pmrNative);
    if (n && typeof n.fetchAny === 'function') return { fetch: (u, o) => n.fetchAny(u, o), native: true };
    return { fetch: (u, o) => w.fetch(u, o), native: false };
  }

  class GitHubError extends Error {
    constructor(msg, o = {}) { super(msg); this.status = o.status || 0; this.blocked = !!o.blocked; this.link = o.link || null; }
  }
  // GitHub's answer when it isn't 2xx: its hourly limit (60 an hour per address without a token), a token it refuses,
  // or anything else; each in plain words, offering the built-in firmware where nothing else will do
  function refused(status, what, token, headers) {
    const h = k => { try { return headers && headers.get ? headers.get(k) : null; } catch (e) { return null; } };
    if (status === 429 || (status === 403 && h('x-ratelimit-remaining') === '0')) {
      const at = Number(h('x-ratelimit-reset'));
      const when = at > 0 ? 'after ' + new Date(at * 1000).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' }) : 'in an hour';
      return new GitHubError('GitHub is turning this computer away for now: its hourly limit' + (token ? '' : ' (60 looks without a token)') +
        ' is used up. Try again ' + when + '.' + BUILT, { status });
    }
    if (!token) return new GitHubError(status === 404 ? 'GitHub can\'t find ' + REPO + ' (it answered 404).' + BUILT
      : 'GitHub didn\'t give ' + what + ' (it answered ' + status + '). Try again later.' + BUILT, { status });
    if (status === 401) return new GitHubError('GitHub refused the token: it is wrong, expired or was revoked. ' + HOW, { status });
    if (status === 403 || status === 404) return new GitHubError('The token can\'t read ' + REPO + ' (GitHub answered ' + status +
      '). It needs this repository and Contents read-only. ' + HOW, { status });
    return new GitHubError('GitHub didn\'t give ' + what + ' (it answered ' + status + '). Try again later.' + BUILT, { status });
  }

  // one call to GitHub; only ever to api.github.com, with the token when one is set; a fetch that throws is a block or
  // no network (the list has no link: api.github.com lets pages read it, so there it is the network)
  async function call(fx, token, path, accept, what, link) {
    const url = API + path;
    if (!url.startsWith(API + '/repos/' + REPO + '/')) throw new GitHubError('Refused: not this repository\'s address.');
    let r;
    try {
      const headers = { Accept: accept, 'X-GitHub-Api-Version': '2022-11-28' };
      if (token) headers.Authorization = 'Bearer ' + token;
      r = await fx.fetch(url, { headers, redirect: 'follow', cache: 'no-store' });
    } catch (e) {
      if (!link) throw new GitHubError('GitHub didn\'t answer for ' + what + ': check the internet connection and try again.' + BUILT);
      throw new GitHubError(fx.native ? 'The download of ' + what + ' didn\'t go: check the internet connection and try again.' :
        'This browser blocked the download of ' + what + ' (GitHub\'s file server doesn\'t let pages fetch from it). ' +
        'Download it yourself from the link and use "Use another file".', { blocked: !fx.native, link });
    }
    if (!r.ok) throw refused(r.status, what, token, r.headers);
    return r;
  }

  // the newest pre-release (testing) and the newest release (stable) that carry both files; drafts never
  function channels(list) {
    const out = { testing: null, stable: null };
    const rels = (Array.isArray(list) ? list : []).filter(r => r && !r.draft && typeof r.tag_name === 'string')
      .map(r => {
        const assets = Array.isArray(r.assets) ? r.assets : [];
        const bin = assets.find(a => a && a.name === BIN), man = assets.find(a => a && a.name === MANIFEST);
        return bin && man && Number.isInteger(bin.id) && Number.isInteger(man.id) ? {
          channel: r.prerelease ? 'testing' : 'stable', tag: r.tag_name, name: r.name || r.tag_name,
          time: Date.parse(r.published_at || r.created_at) || 0, link: r.html_url || 'https://github.com/' + REPO + '/releases',
          bin: { id: bin.id, size: bin.size }, manifest: { id: man.id } } : null;
      }).filter(Boolean).sort((a, b) => b.time - a.time);
    for (const r of rels) if (!out[r.channel]) out[r.channel] = r;
    return out;
  }

  async function listReleases(fx, token) {
    const r = await call(fx, token, '/repos/' + REPO + '/releases?per_page=30', 'application/vnd.github+json', 'the list of releases');
    return channels(await r.json());
  }

  // The link's model and variant are u8 ids (UPDATE_BEGIN); a manifest's names ("PMR-171", "default") aren't, and a name
  // sent as is became 0, which the radio refuses as another model. Until a table maps names to ids, only an integer id
  // goes through; a name is sent as not stated (0xFF), which the radio takes and says it can't check (6 Dec 2026).
  const linkId = v => (Number.isInteger(v) && v >= 0 && v < 0xFF ? v : undefined);

  // the size, SHA-256 and model the manifest gives, then fwimage.js's image checks; ok only when all pass
  async function checkRelease(D, sha256, m, bytes, rel) {
    const what = 'The ' + rel.channel + ' firmware ' + rel.tag;
    if (!m || typeof m.version !== 'string' || !m.version || !Number.isInteger(m.size) || m.size <= 0 ||
        typeof m.sha256 !== 'string' || !/^[0-9a-f]{64}$/.test(m.sha256))
      return { ok: false, errs: [what + ' has an incomplete description (manifest.json), so it isn\'t offered.'] };
    const errs = [];
    if (!bytes || bytes.length !== m.size) errs.push(what + ' came as ' + (bytes ? bytes.length : 0) + ' bytes, not the ' + m.size +
      ' its description gives: the download is cut short or the wrong file.');
    else if (await sha256(bytes) !== m.sha256) errs.push(what + ' is damaged: its checksum doesn\'t match its description.');
    let c = null;
    if (!errs.length) { c = D.checkImage(bytes); errs.push(...c.errs.map(e => what + ' can\'t be written: ' + e + '.')); }
    const ok = !errs.length && !!c && c.ok;
    const label = (typeof m.name === 'string' && m.name ? m.name : 'OpenPMR') + ' ' + m.version + ' (' + rel.channel + ')';
    return { ok, errs, label, img: ok ? c.padded : null, info: c ? c.info : null, channel: rel.channel, tag: rel.tag,
      model: linkId(m.model), variant: linkId(m.variant), version: m.version };
  }

  // the manifest and the image by the API's octet-stream way, then the checks
  async function download(fx, token, rel, D, sha256) {
    const path = id => '/repos/' + REPO + '/releases/assets/' + id;
    const mr = await call(fx, token, path(rel.manifest.id), 'application/octet-stream', MANIFEST + ' of ' + rel.tag, rel.link);
    let m;
    try { m = JSON.parse(new TextDecoder().decode(new Uint8Array(await mr.arrayBuffer()))); } catch (e) { m = null; }
    if (!m) return { ok: false, errs: ['The ' + rel.channel + ' firmware ' + rel.tag + '\'s description (manifest.json) isn\'t readable.'] };
    const br = await call(fx, token, path(rel.bin.id), 'application/octet-stream', BIN + ' of ' + rel.tag, rel.link);
    return checkRelease(D, sha256, m, new Uint8Array(await br.arrayBuffer()), rel);
  }

  // the first step's list: built in, GitHub's testing and stable (newest first), kept backups (newest first), another
  // file. Each: { key, kind, label, ready (checked and writable), why }. kept: records with time, name, bytes.
  function choices(o) {
    const list = [];
    const b = o.builtIn;
    list.push({ key: 'builtin', kind: 'builtin', label: b && b.ok ? b.label + ', built into this app' : 'The firmware built into this app',
      ready: !!(b && b.ok), why: b && b.ok ? '' : (o.builtInWhy || 'No firmware came with this copy of the app.') });
    const gh = ['testing', 'stable'].map(c => o.gh && o.gh[c] ? { c, rel: o.gh[c], got: (o.got || {})[c] } : null).filter(Boolean)
      .sort((x, y) => y.rel.time - x.rel.time);
    for (const g of gh) list.push({ key: g.c, kind: 'github', channel: g.c, link: g.rel.link,
      label: (g.got && g.got.ok ? g.got.label : g.rel.name + ' (' + g.c + ')') + ', from GitHub',
      ready: !!(g.got && g.got.ok), why: g.got && !g.got.ok ? g.got.errs.join(' ') : g.got ? '' : 'Not downloaded yet.' });
    for (const r of (o.kept || []).slice().sort((x, y) => y.time - x.time))
      list.push({ key: 'kept:' + r.id, kind: 'kept', id: r.id, label: 'Your backup ' + r.name, ready: true, why: '' });
    list.push({ key: 'file', kind: 'file', label: 'Use another file', ready: false, why: '' });
    return list;
  }
  // the newest stable when it is downloaded and checked, else the built-in one; testing only when the user picks it
  function defaultChoice(list) {
    const s = list.find(c => c.key === 'stable' && c.ready);
    if (s) return s.key;
    const b = list.find(c => c.key === 'builtin' && c.ready);
    return b ? b.key : null;
  }

  const api = { REPO, API, TOKEN_KEY, HOW, BUILT, tokenStore, pickFetch, GitHubError, channels, listReleases, checkRelease, download,
    choices, defaultChoice };
  root.PmrFwLib = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
