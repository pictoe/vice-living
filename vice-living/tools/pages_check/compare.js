// compare.js PHONE_FOLDER OUT_FOLDER [app]: walks through every app's pages in Node (app.js as it is, in a make-believe browser), writes the list of them,
// lets pages_check.exe make the same pages with the simple phone's engine, and says where the two differ. node tools\pages_check\compare.js ...
const fs = require('fs'), path = require('path'), vm = require('vm'), cp = require('child_process');
const [dir, out, only] = process.argv.slice(2), exe = path.join(__dirname, '..', '..', 'build', 'pages', 'pages_check.exe');
const NOW = 1767225600000, read = (f) => { try { return fs.readFileSync(path.join(dir, f), 'utf8').replace(/^\ufeff/, ''); } catch (e) { return null; } };
const FILES = { catalog: 'catalog.json', results: 'results.json', furniture: 'furniture.json', clothes: 'clothes.json', pets: 'pets.json', modshop: 'modshop.json', cards: 'cards.json' };
const list = [], pages = new Map();
(async () => {
  for (const a of JSON.parse(read('app/apps.json'))) {
    if (only && a.id !== only) continue;
    let html = '', hash = '';
    const on = {}, el = () => ({ classList: { add() {}, remove() {} }, setAttribute() {}, focus() {}, scrollIntoView() {} });
    const main = Object.defineProperty(el(), 'innerHTML', { set(v) { html = v; } });
    const ctx = { console, setTimeout: (f, ms) => (ms ? 0 : setTimeout(f, 0)), clearTimeout() {}, setInterval: () => 0, clearInterval() {}, encodeURIComponent, decodeURIComponent,
      document: { querySelector: (s) => s === '#app' ? main : s === '#toast' ? el() : null, querySelectorAll: () => [], getElementById: () => null, documentElement: {}, body: {} },
      location: { get hash() { return hash; }, set hash(v) { hash = v; }, replace() {} }, history: { back() {}, go() {}, replaceState() {} }, localStorage: { getItem: () => null, setItem() {} },
      phone: { call: async (f, n) => (f === 'file.read' ? read(FILES[n]) : null), on() {}, log: (x) => console.log('  log:', x), close() {} },
      MutationObserver: function () { this.observe = this.disconnect = () => {}; }, AbortSignal: { timeout: () => null }, fetch: async () => { throw new Error('no'); },
      XMLHttpRequest: function () { this.open = (m, u) => { this.u = u; }; this.send = () => { const t = read('app/' + this.u); this.status = t === null ? 404 : 200; this.responseText = t || ''; }; },
      APP: { id: a.id, title: a.label, theme: a.theme, photos: '/' + (a.photos || 'none') + '/' } };
    ctx.window = { addEventListener: (n, f) => (on[n] = on[n] || []).push(f), scrollTo() {}, scrollY: 0, vlSimple: true };
    vm.createContext(ctx);
    vm.runInContext(`Date = { now: () => ${NOW} };`, ctx);
    vm.runInContext(read('app/lang.js'), ctx);
    vm.runInContext(read('app/app.js'), ctx);
    const settle = async () => { for (let k = 0; k < 6; k++) await new Promise((r) => setImmediate(r)); };
    await settle();
    const seen = new Set(), kinds = {}, todo = [''];
    while (todo.length && seen.size < 420) {
      const h = todo.shift(), kind = h.replace(/^#/, '').split('/')[0];
      if (seen.has(h) || (kinds[kind] = (kinds[kind] || 0) + 1) > 30) continue;
      seen.add(h);
      hash = h;
      html = '';
      for (const f of on.hashchange) try { f({}); } catch (e) { console.log('  Node itself: ' + a.id + ' ' + h + ': ' + e.message); }
      await settle();
      list.push(a.id + ' ' + h), pages.set(a.id + ' ' + h, html);
      const next = [...html.matchAll(/href="(#[^"]*)"/g)].map((m) => m[1].replace(/&quot;/g, '"').replace(/&amp;/g, '&'));
      next.sort((x, y) => (kinds[x.slice(1).split('/')[0]] || 0) - (kinds[y.slice(1).split('/')[0]] || 0));  // kinds not seen yet come first
      todo.unshift(...next.filter((x, i) => i < 3)), todo.push(...next.filter((x, i) => i >= 3));
    }
  }
  fs.mkdirSync(out, { recursive: true });
  const f = (n) => path.join(out, n);
  fs.writeFileSync(f('list.txt'), list.join('\n') + '\n');
  const t = Date.now(), r = cp.spawnSync(exe, [dir, f('list.txt'), f('ours.txt')], { encoding: 'utf8' });
  console.log(`${list.length} pages, ours took ${Date.now() - t} ms, exit ${r.status}`);
  if (r.stderr) console.log(r.stderr.split('\n').slice(0, 20).join('\n'));
  let bad = 0;
  const parts = fs.readFileSync(f('ours.txt'), 'utf8').split(/^=== /m).slice(1), ours = new Map(parts.map((p) => [p.slice(0, p.indexOf('\n')), p.slice(p.indexOf('\n') + 1).replace(/\n$/, '')]));
  for (const [k, v] of pages) {
    const w = ours.get(k.trimEnd()) ?? ours.get(k);
    if (w === v) continue;
    if (++bad > 12) continue;
    let i = 0;
    while (w && i < v.length && v[i] === w[i]) i++;
    console.log(`DIFFERENT ${k}\n   node: ${JSON.stringify(v.slice(Math.max(0, i - 50), i + 110))}\n   ours: ${w === undefined ? 'nothing' : JSON.stringify(w.slice(Math.max(0, i - 50), i + 110))}`);
  }
  console.log(bad ? bad + ' pages differ' : 'all pages the same');
  process.exit(bad ? 1 : 0);
})();
