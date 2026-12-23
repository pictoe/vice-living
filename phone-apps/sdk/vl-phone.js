// Vice Living's page kit (vl-phone.js), a fork of phone-kit 0.3.0's page SDK (dazacode/phone-kit, MIT OR Apache-2.0).
// Vice Living's phone host puts this into every page of its apps before the page's own scripts run.
// Changed from phone-kit's: B leaves the app on the page it opened on, for each app on its own (phone-kit remembered one
// first page for every app, so B in a second app went back into the first one's page: issue #1); the buttons come from
// the runtime only, keyboard keys included (vice_living_phone.luau reads them), so nothing counts twice.
//
//   phone.call(fn, ...args)  -> Promise: runs a game function the runtime offers (see docs)
//   phone.on(name, fn)       -> listens to an event the game sends ("open", "pad", or a mod's own)
//   phone.emit(name, value)  -> sends an event to Luau scripts (as `phone_kit.app` events)
//   phone.close()            -> leaves the app, back to the phone's home screen
//   phone.raw = true         -> the page handles the pad itself: no focus moves, A/B do nothing
//                               by themselves; listen with phone.on('pad', (button, repeat) => ...)
//
// The d-pad moves between focusable things (links, buttons, inputs, [data-focus]), A presses,
// B goes back (out of a text field, then back in history, then out of the app). The keyboard
// types into the focused text field.

// The game takes the page's colours as linear light, so they came out pale on the phone (issue #13). true: the page is
// put into linear light before it is drawn, and looks as it does in a browser. false: as before. Only in the phone host.
const VL_LINEAR = true;

(() => {
  if (window.phone) return;
  const wv = window.chrome && window.chrome.webview;
  const post = (m) => { if (wv) wv.postMessage(m); };
  const pending = new Map();
  const listeners = new Map();
  let nextId = 1;

  const fire = (name, value, extra) => {
    for (const fn of listeners.get(name) || []) {
      try { fn(value, extra); } catch (e) { post({ t: 'log', m: `listener ${name}: ${e}` }); }
    }
  };

  const phone = {
    call(fn, ...args) {
      const id = nextId++;
      post({ t: 'call', id, fn: String(fn), args });
      return new Promise((resolve, reject) => {
        pending.set(id, { resolve, reject });
        setTimeout(() => {
          if (pending.delete(id)) reject(new Error(`${fn}: no answer from the game`));
        }, 5000);
      });
    },
    on(name, fn) {
      if (!listeners.has(name)) listeners.set(name, []);
      listeners.get(name).push(fn);
      return () => listeners.set(name, listeners.get(name).filter((f) => f !== fn));
    },
    emit(name, value) { post({ t: 'emit', name: String(name), v: value === undefined ? null : value }); },
    close() { post({ t: 'exit' }); },
    log(m) { post({ t: 'log', m: String(m) }); },
  };
  Object.defineProperty(window, 'phone', { value: Object.freeze(phone) });
  window.addEventListener('error', (e) => post({ t: 'log', m: `error: ${e.message} (${e.filename}:${e.lineno})` }));

  // ---- focus navigation ----------------------------------------------------------------
  const FOCUSABLE = 'a[href],button:not([disabled]),input:not([disabled]):not([type=hidden]),select:not([disabled]),textarea:not([disabled]),summary,[data-focus],[tabindex]:not([tabindex="-1"])';
  const TEXT_TYPES = ['text', 'search', 'email', 'url', 'tel', 'password', 'number', ''];
  const isText = (el) => el && (el.tagName === 'TEXTAREA' || (el.tagName === 'INPUT' && TEXT_TYPES.includes((el.getAttribute('type') || '').toLowerCase())));
  const isRange = (el) => el && el.tagName === 'INPUT' && el.type === 'range';
  const isSelect = (el) => el && el.tagName === 'SELECT';
  // An open dialog keeps focus inside it, like a modal does with a mouse.
  const scope = () => [...document.querySelectorAll('dialog[open]')].pop() || document;
  let current = null;
  const ENTRY = location.href; // the page this app opened on: B there leaves the app

  const visible = (el) => {
    const r = el.getBoundingClientRect();
    return r.width > 0 && r.height > 0 && getComputedStyle(el).visibility !== 'hidden';
  };
  const all = () => [...scope().querySelectorAll(FOCUSABLE)].filter(visible);
  const typing = () => isText(current) && current.dataset.pkEditing === '1';

  // keep: the highlight only, the page stays where it is.
  function focus(el, keep) {
    if (current) current.classList.remove('pk-focus');
    current = el || null;
    if (!current) return;
    current.classList.add('pk-focus');
    current.focus({ preventScroll: true });
    if (!keep) current.scrollIntoView({ block: 'nearest', inline: 'nearest' });
    fire('focus', current);
  }

  function firstFocus() {
    if (current && scope().contains(current) && visible(current)) return;
    // A page opens at its top, even when its first button is far down. autofocus="keep" leaves the page where it is.
    const a = scope().querySelector('[autofocus]');
    focus(a || all()[0], !a || a.getAttribute('autofocus') === 'keep');
  }

  // Left and right change a slider or a select instead of moving focus.
  function adjust(dir) {
    const el = current;
    const step = dir === 'right' ? 1 : -1;
    if (isRange(el)) {
      if (step > 0) el.stepUp(); else el.stepDown();
    } else if (isSelect(el)) {
      const i = Math.max(0, Math.min(el.options.length - 1, el.selectedIndex + step));
      if (i === el.selectedIndex) return true;
      el.selectedIndex = i;
    } else return false;
    el.dispatchEvent(new Event('input', { bubbles: true }));
    el.dispatchEvent(new Event('change', { bubbles: true }));
    return true;
  }

  // Nearest focusable in a direction: along the axis, with the sideways offset counted double.
  function move(dir) {
    const items = all();
    if (!current || !scope().contains(current)) return focus(items[0]);
    if ((dir === 'left' || dir === 'right') && adjust(dir)) return;
    const a = current.getBoundingClientRect();
    const ax = a.left + a.width / 2, ay = a.top + a.height / 2;
    let best = null, bestScore = Infinity;
    for (const el of items) {
      if (el === current) continue;
      const b = el.getBoundingClientRect();
      const bx = b.left + b.width / 2, by = b.top + b.height / 2;
      const dx = bx - ax, dy = by - ay;
      let along, side;
      if (dir === 'up') { along = -dy; side = dx; }
      else if (dir === 'down') { along = dy; side = dx; }
      else if (dir === 'left') { along = -dx; side = dy; }
      else { along = dx; side = dy; }
      if (along <= 1) continue;
      const score = along + Math.abs(side) * 2;
      if (score < bestScore) { bestScore = score; best = el; }
    }
    if (dir === 'up' || dir === 'down') {
      const h = window.innerHeight, down = dir === 'down';
      const beyond = (r) => (down ? r.top - h : -r.bottom);
      if (beyond(a) >= 0) best = current;  // scrolled away from it: back to it first
      // What's between here and a far item is there to be read: half a screen at a time.
      if (!best || beyond(best.getBoundingClientRect()) > h * 0.6) {
        const y = window.scrollY, by = best ? h / 2 : 120;
        window.scrollBy({ top: down ? by : -by, behavior: 'instant' });
        if (!best || window.scrollY !== y) return;
      }
    }
    if (best) focus(best);
  }

  function press() {
    if (!current) return firstFocus();
    const r = current.getBoundingClientRect();
    if (r.bottom <= 0 || r.top >= window.innerHeight) return focus(current);  // never press what can't be seen
    if (isSelect(current)) {
      // A select's own list is a separate window the capture can't see: A steps through the options.
      current.selectedIndex = (current.selectedIndex + 1) % Math.max(1, current.options.length);
      current.dispatchEvent(new Event('change', { bubbles: true }));
      return;
    }
    if (isText(current)) {
      current.dataset.pkEditing = current.dataset.pkEditing === '1' ? '' : '1';
      current.classList.toggle('pk-editing', current.dataset.pkEditing === '1');
      return;
    }
    current.click();
  }

  function back() {
    if (typing()) {
      current.dataset.pkEditing = '';
      current.classList.remove('pk-editing');
      return;
    }
    const ev = new CustomEvent('phone-back', { cancelable: true });
    if (!window.dispatchEvent(ev)) return; // the page handled it
    const open = [...document.querySelectorAll('dialog[open]')].pop();
    if (open) {
      open.close();
      if (current && !document.contains(current)) current = null;
      firstFocus();
      return;
    }
    if (history.length > 1 && location.href !== ENTRY) history.back();
    else phone.close();
  }

  function key(vk, ch) {
    if (!typing()) {
      // Keyboard players: arrows move, Enter presses, Backspace or Esc goes back.
      const dirs = { 37: 'left', 38: 'up', 39: 'right', 40: 'down' };
      if (phone.raw) {
        const b = dirs[vk] || (vk === 13 ? 'a' : vk === 8 || vk === 27 ? 'b' : null);
        if (b) fire('pad', b, false);
        return;
      }
      if (dirs[vk]) move(dirs[vk]);
      else if (vk === 13) press();
      else if (vk === 8 || vk === 27) back();
      return;
    }
    const el = current;
    if (vk === 8) el.value = el.value.slice(0, -1);
    else if (vk === 13) { el.dataset.pkEditing = ''; el.classList.remove('pk-editing'); el.dispatchEvent(new Event('change', { bubbles: true })); return; }
    else if (vk === 27) { el.dataset.pkEditing = ''; el.classList.remove('pk-editing'); return; }
    else if (ch) el.value += ch;
    else return;
    el.dispatchEvent(new Event('input', { bubbles: true }));
  }

  if (wv) {
    wv.addEventListener('message', (e) => {
      const m = e.data || {};
      if (m.t === 'pad') {
        const b = m.b;
        if (!phone.raw) {
          if (b === 'up' || b === 'down' || b === 'left' || b === 'right') move(b);
          else if (b === 'a') press();
          else if (b === 'b') back();
        }
        fire('pad', b, !!m.r);
      } else if (m.t === 'key') {
        key(m.vk, m.ch);
      } else if (m.t === 'reply') {
        const p = pending.get(m.id);
        if (!p) return;
        pending.delete(m.id);
        if (m.ok) p.resolve(m.v);
        else p.reject(new Error(m.v || 'failed'));
      } else if (m.t === 'event') {
        fire(m.name, m.v);
      }
    });
  }

  // ---- colours for the game's screen -----------------------------------------------------
  // A filter on the whole page: every colour and photo goes through one table (sRGB to linear). The
  // filter has to be there before the first paint, so it goes in as soon as there is an <html>.
  function linear() {
    const root = document.documentElement;
    if (!root) return false;
    const table = Array.from({ length: 256 }, (_, i) => {
      const c = i / 255;
      return (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4).toFixed(5);
    }).join(' ');
    const ns = 'http://www.w3.org/2000/svg';
    const svg = document.createElementNS(ns, 'svg');
    svg.setAttribute('style', 'position:absolute;width:0;height:0');
    svg.setAttribute('aria-hidden', 'true');
    const filter = svg.appendChild(document.createElementNS(ns, 'filter'));
    filter.id = 'vl-linear';
    filter.setAttribute('color-interpolation-filters', 'sRGB');
    const all = filter.appendChild(document.createElementNS(ns, 'feComponentTransfer'));
    for (const c of ['R', 'G', 'B']) {
      const f = all.appendChild(document.createElementNS(ns, 'feFunc' + c));
      f.setAttribute('type', 'table');
      f.setAttribute('tableValues', table);
    }
    root.append(svg);
    root.classList.add('vl-linear');
    root.style.filter = 'url(#vl-linear)';
    return true;
  }
  if (VL_LINEAR && location.host === 'app.vice-living' && !linear()) {
    const wait = new MutationObserver(() => { if (linear()) wait.disconnect(); });
    wait.observe(document, { childList: true });
  }

  // ---- base look -----------------------------------------------------------------------
  function addStyle() {
    if (document.getElementById('pk-style')) return;
    const link = document.createElement('link');
    link.id = 'pk-style';
    link.rel = 'stylesheet';
    link.href = 'https://app.vice-living/sdk/vl-phone.css';
    (document.head || document.documentElement).prepend(link);
  }

  document.addEventListener('DOMContentLoaded', () => { addStyle(); firstFocus(); });
  new MutationObserver(() => { if (!current || !scope().contains(current) || !visible(current)) firstFocus(); })
    .observe(document, { childList: true, subtree: true, attributes: true, attributeFilter: ['open', 'hidden'] });
})();
