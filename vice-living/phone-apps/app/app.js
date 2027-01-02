// Vice Living's apps for the game's own phone (Vice Living's own phone host, v1.16). One script for the seven apps; APP
// (index.html, from apps.json and the page's ?app=) says which.
// Vice Living writes {game}/mods/ViceLiving/phone/catalog.json; a purchase is a line appended to requests.txt, which Vice Living
// carries out in the game the way its menus do, and answers in results.json.
const $ = (s) => document.querySelector(s);
const money = (n) => '$' + Math.round(Number(n)).toLocaleString('en-US');
const esc = (s) => String(s ?? '').replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
let C = null;           // the catalogue
let catText = '';       // its text as last read: a change of any kind redraws (2026-12-18: only a change of length did,
                        // so a new BuckMe balance with as many digits never showed until the app was opened again)
let busy = false;
let lastErr = '';

// Files (v1.16): Vice Living's own phone host reads and appends to the files in Vice Living's phone folder itself
// (catalog, results, furniture, clothes, pets, modshop; requests to append to). No phone-kit, no copies, no other way round.
async function readData(name) {
  const t = await phone.call('file.read', name);
  if (t == null) throw new Error(name + '.json is not there yet');
  return t;
}
async function sendRequest(line) {
  await phone.call('file.append', 'requests', line + '\n');
}

async function load() {
  try {
    catText = await readData('catalog');
    C = JSON.parse(catText);
    langSet(C.lang);
    LANG.own = new Set([...(C.designs || []).filter((x) => !x.r).map((x) => x.n), ...(C.pets || []).map((x) => x.n), ...(C.cars || []).filter((x) => x.name !== x.model).map((x) => x.name)]
      .filter((n) => n && !PET_IDEAS.includes(n) && !CAR_IDEAS.includes(n) && !DESIGN_IDEAS.includes(n) && n !== 'How it was before'));  // names you typed stay as you typed them
    lastErr = '';
  } catch (e) {
    C = null;
    lastErr = String(e && (e.message || e));
    phone.log('catalog: ' + lastErr);
    askWhy();
  }
  render();
}
// No list yet: the phone's script knows whether ViceLiving.asi runs, from which folder, and what to do about it (issue #42).
let WHY = null, whyAt = 0;
function askWhy() {
  if (Date.now() - whyAt < 4000) return;
  whyAt = Date.now();
  phone.call('why').then((w) => { WHY = w; if (!C) render(); }).catch(() => {});
}

// Asks, and goes back a page; while the last request is still under way it stays here and says so (it went back as if it had been done).
function askBack(what, act, id, label) {
  if (busy) return toast('One moment: the last thing is still being done');
  ask(what, act, id, label);
  history.back();
}
async function ask(what, act, id, label) {
  if (busy) return;
  busy = true;
  const seq = shopSeq = Math.max(Date.now(), shopSeq + 1);  // one count for every request: Vice Living drops a number it has seen
  // A trip (Look Inside, Go Home, Go Outside, Go There) waits in Vice Living until the phone is put away, so the app goes
  // back to the home screen for it without waiting for the answer: file reads can lag on a page with a big photo.
  const trip = (what === 'homes' && (act === 'look' || act === 'enter' || act === 'go')) || ((what === 'biz' || what === 'garages' || what === 'garage') && act === 'go');
  let away = false, gone = false;
  toast(label + '…');
  try {
    await sendRequest(`${seq}|${what}|${act}|${id}`);
    if (trip) { busy = false; phone.close(); return; }
    for (let k = 0; k < 30; k++) {
      await new Promise((r) => setTimeout(r, 200));
      try {
        const r = JSON.parse(await readData('results'));
        if (r.seq === seq) { toast(r.text, 5000); away = /^Put the phone away/.test(r.text); gone = (act === 'sell' || act === 'take') && /^Selling/.test(r.text); break; }
      } catch (e) {}
    }
  } catch (e) {
    toast('Vice Living didn\'t answer: is ViceLiving.asi running? (README: If the apps don\'t work)');
  }
  busy = false;
  // Look Inside / Go There wait until the phone is put away (a teleport with it in your hand leaves it stuck on screen,
  // issue #2): back to the phone's home screen, where B (R) puts it away and the trip starts.
  if (away) { phone.close(); return; }
  // A sale takes the thing off its list: back to the list (2026-12-19). A car's page is its place in the garage list, so
  // staying showed "Gone", or with more cars the next one, its Sell button under the cursor.
  if (gone && location.hash) history.back();
  setTimeout(load, 3000);
  follow(seq);
}
// What came of it ("Bought Primo: it's out on the road") is there a little later than the answer ("Buying Primo")
function follow(seq) {
  let n = 0;
  const t = setInterval(async () => {
    if (shopSeq !== seq || ++n > 30) { clearInterval(t); return; }
    try {
      const r = JSON.parse(await readData('results'));
      if (r.seq !== seq || !r.more || shopSeq !== seq) return;
      clearInterval(t);
      if (r.more !== r.text) toast(r.more, 7000);
      load();
    } catch (e) {}
  }, 500);
}

// Rearrange House starts once the phone is put away: back to the phone's home screen, where B (R) puts it away.
// furniture.json, written once when the game starts: every piece of the shop (v1.21: a file of its own, not in the catalogue)
let FURN = null;
async function loadFurniture() {
  try { FURN = JSON.parse(await readData('furniture')).map((x) => ({ id: x.i, name: x.n, cat: x.c, kind: x.k, design: x.d, price: x.p })); }
  catch (e) { FURN = []; phone.log('furniture: ' + e); }
  render();
}
// The picture on a department's or kind's tile, picked by eye; the others show the middle piece of their list.
const FRONTS = {
  'Sun Loungers': 'prop_am_lounger_bed_01a', 'Salon & Special Seats': 'prop_am_chair_barber_01a', 'Patio Tables': 'prop_am_table_picnic_02a',
  'Tubs & Showers': 'prop_am_bathtub_nm16_apt1b_01a', 'Wall Lamps': 'prop_am_light_sconce_shade_01a', 'Floor Lamps': 'prop_am_light_floor_arc_01a',
  'Ceiling Lights': 'prop_am_light_chandelier_semiflush_01a', 'Curtains & Blinds': 'prop_am_curtain_ky35_hse_01b',
  'Garden Ornaments': 'prop_am_garden_ornament_flamingo_01a', 'Computers & Phones': 'prop_am_laptop_02a', 'Fans & Heating': 'prop_am_fan_stand_01a',
  Sculptures: 'prop_am_statue_lion_01a', Ornaments: 'prop_am_lucky_cat_01a', Party: 'prop_am_balloon_cluster_01a', 'For Pets': 'prop_am_dog_bed_01a',
  'Neon Signs': 'prop_am_sign_neon_fish_01a', 'Racks & Stands': 'mint_garage_shelf_01a', 'Stoves & Hoods': 'prop_am_cooker_01a',
  Tables: 'prop_am_table_15a', Bedroom: 'prop_am_bed_king_02a', Kitchen: 'prop_am_cooker_01a', Bathroom: 'prop_am_bathtub_nm16_apt1b_01a',
  Lighting: 'prop_am_light_floor_arc_01a', 'Wall Art': 'mint_painting_low_02a', Decor: 'prop_am_statue_lion_01a', Electronics: 'prop_am_tv_03b',
  'Gym & Games': 'prop_am_desktop_arcade_01a', 'Pets & Plants': 'prop_am_dog_bed_01a', 'Garage & Shop': 'prop_am_tool_drawer_01e',
  Appliances: 'prop_am_vacuum_01a', Chairs: 'prop_am_chair_wicker_09a',
  Treasures: 'prop_am_excon_gold_funeralmask_01a', 'From the Sea': 'prop_am_excon_spyglass_01a', Curiosities: 'prop_am_excon_mask_wrestling_01a',
  Horror: 'prop_am_excon_skeleton_01a', Graves: 'prop_am_headstone_01a', 'Haunted House': 'prop_am_excon_skeleton_01a', Asylum: 'prop_am_gurney_01a', Aliens: 'prop_am_ld_ufo_crystal_ball_01a',
  Holidays: 'prop_am_excon_snowman_01a', 'Roadside Giants': 'prop_am_excon_giant_peachsign_01a',
};
const SPOOKY = /halloween_|skull|candle_voodoo|pumpkin_0|card_tarot|mug_alien/;  // sold elsewhere, and at home in the Horror department too (v1.28)
const MINE = 'Your Pictures', minePhoto = (id) => `/mine/${id}.jpg?${T0}`, T0 = Date.now();  // (v1.28) your own pictures on the wall; made anew each time the game starts
const WALL_OF = new Set(['Framed Pictures', 'Paintings', 'Photo Frames', 'Posters', 'Books & Magazines', 'Neon Signs', 'Rugs', 'Door & Bath Mats']);
// Your own pictures (v1.28): a folder on the PC. Every picture in it gets a frame of the shop, from the next start of the game on
function minePage(m, all, where) {
  const l = m.list.map((x) => ({ x, f: all.find((y) => y.id === x[0]) })).filter((y) => y.f), out = m.list.filter((x) => x[4] === 1).length;
  page(MINE, (l.length ? tiles(l.map(({ x, f }) => tile({ href: '#item/' + x[0], photo: minePhoto(x[0]), title: x[1], price: money(f.price), line: `${x[2].toFixed(1)} x ${x[3].toFixed(1)} m` })), 'fit') : '') +
    (m.wait ? `<div class="note"><b>${m.wait} more picture${m.wait === 1 ? '' : 's'} in the folder.</b> ${l.length + m.wait > m.slots ? `There are ${m.slots} frames.` : 'Start the game again to hang them.'}</div>` : '') +
    ((m.bad || []).length ? `<div class="note"><b>${esc(m.bad.slice(0, 3).join(', '))}</b> can't be read as a picture. Save it as JPG or PNG.</div>` : '') +
    (out ? '<div class="note">The game didn\'t take them this time. Start it again; if that doesn\'t help, this runner can\'t do it.</div>' : '') +
    btn('Open the Folder', `ask('homes','picfolder','x','Opening it')`, l.length ? 'sv-outline' : '') +
    `<div class="note">Put any pictures (JPG or PNG) in the folder ViceLiving\\my-pictures on your PC, up to ${m.slots}, and start the game again. Each gets a canvas, a frame or a small stand of its own shape, and hangs here to buy. Only you see them: nothing is sent anywhere.</div>` +
    '<div class="note">They take the place of paintings the game has too: where one of those hangs, yours does.</div>', where);
}
async function seeInRoom(id) {
  await ask('homes', 'seefurn', id, 'One moment');
  phone.close();
}
async function tryOn(id) {  // the fitting room: on you, before you pay
  await ask('clothes', 'try', id, 'One moment');
  phone.close();
}
async function tryLook(ids) {
  for (let k = 0; busy && k < 40; k++) await new Promise((r) => setTimeout(r, 150));  // (the first look round is still under way)
  await ask('clothes', 'trylook', ids, 'One moment');
  phone.close();
}
const asBought = (x) => !x.k && !x.m;  // "How it was before" of a home nobody had changed yet
const designPhoto = (x) => APP.photos + enc(x.f.slice(1)) + '.jpg';  // (a ready-made one's file starts with *)
const design = (f) => (C.designs || []).find((x) => x.f === f);  // by its file: the list changes when one is saved or renamed
function useDesign(el, f) {  // (v1.23)
  const x = design(f);
  if (x) confirm2(el, () => ask('homes', 'design', 'use:' + x.f, 'Furnishing it'), x.cost ? 'Press again to buy · ' + money(x.cost) : 'Press again: furnish it like this');
}
// ---- Homes from other players (1.25): a list, pictures and design files in the mod's own GitHub folder. Loaded when the player
// presses the button and at no other time; nothing is sent. A home you take becomes a design file of your own.
const SHARED_AT = 'https://raw.githubusercontent.com/pictoe/vice-living/main/shared-homes/';
let SHARED = null, sharedState = '';
const sharedPhoto = (x) => SHARED_AT + x.f + '.jpg';
async function loadShared() {
  if (sharedState === 'loading') return;
  sharedState = 'loading'; render();
  try {
    const r = await fetch(SHARED_AT + 'list.json', { cache: 'no-cache', signal: AbortSignal.timeout(15000) });
    if (!r.ok) throw new Error('answer ' + r.status);
    const l = await r.json();
    SHARED = (Array.isArray(l) ? l : []).filter((x) => x && /^[a-z0-9-]{1,60}$/.test(x.f) && typeof x.n === 'string' && typeof x.plan === 'string').slice(0, 2000);
    SHARED.forEach((x) => { x.n = x.n.slice(0, 40); x.by = String(x.by || '').slice(0, 40); LANG.own.add(x.n); });
    sharedState = '';
  } catch (e) { sharedState = 'failed'; phone.log('shared homes: ' + (e && e.message || e)); }
  render();
}
async function takeShared(f) {
  const x = (SHARED || []).find((y) => y.f === f);
  if (!x || busy) return;
  busy = true; toast('Getting it…');
  try {
    const r = await fetch(SHARED_AT + x.f + '.txt', { signal: AbortSignal.timeout(15000) });
    if (!r.ok) throw new Error('answer ' + r.status);
    const file = await phone.call('file.design', x.n + (x.by ? ' by ' + x.by : ''), await r.text());
    for (let k = 0; k < 40 && !design(file); k++) { await new Promise((z) => setTimeout(z, 300)); try { C = JSON.parse(await readData('catalog')); } catch (e) { /* being written just now */ } }  // the game reads the folder every few seconds
    busy = false;
    if (design(file)) { toast('It\'s one of your designs now'); history.replaceState(null, '', '#design/' + enc(file)); return render(); }
    toast('It\'s in your designs folder');
  } catch (e) { toast('That didn\'t work: try again in a moment', 4000); phone.log('shared home ' + f + ': ' + (e && e.message || e)); }
  busy = false;
}
function renameDesign(f) { const k = enc(f); PET_DRAFT['design:' + k] = ''; go('#designname/' + k); }
async function startRearrange() {
  await ask('homes', 'rearrange', 'x', 'Starting');
  phone.close();
}

let toastTimer = 0;
function toast(t, ms) {
  const el = $('#toast');
  el.textContent = t;
  el.classList.add('on');
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => el.classList.remove('on'), ms || 3500);
}

// B on an app's first page leaves the app (issue #1). phone-kit's own B goes back in history until the page it saw first,
// but it remembers that page once for every app (sessionStorage is shared), so after switching apps B on the second app's
// first page went back into the first app's page, a dead one: the phone stayed blank until the game was restarted.
window.addEventListener('phone-back', (e) => {
  if ((!location.hash || location.hash === '#') && !document.querySelector('dialog[open]')) { e.preventDefault(); phone.close(); }
});

// ---- views: the hash is the place in the app, so B (history back) goes back a page ----
function go(h) { location.hash = h; }
const enc = (s) => encodeURIComponent(s).replace(/'/g, '%27');
window.addEventListener('hashchange', render);

function card(o) {
  // o: {href, photo, title, price, line, badge}
  return `<a class="card" href="${o.href}">
    <div class="ph">${o.photo ? `<img loading="lazy" src="${esc(o.photo)}" onerror="this.remove()">` : ''}<span>${esc((o.title || '?')[0])}</span></div>
    <div class="tx"><div class="t">${esc(o.title)}</div>${o.price ? `<div class="p">${esc(o.price)}</div>` : ''}<div class="l">${esc(o.line || '')}</div></div>
    ${o.badge ? `<span class="bd">${esc(o.badge)}</span>` : ''}</a>`;
}
// A color by its name, behind a picture that isn't there (v1.22): some pieces have none, and ten tiles with the same letter say nothing.
// Neon Pink isn't here: the game gives that name to pieces of any color.
const DYES = { black: '#17171a', white: '#f2f2f0', gray: '#8b8b8e', 'light gray': '#c4c4c6', 'ash gray': '#a3a4a2', 'deep gray': '#3f4043', 'dark gray': '#3f4043', silver: '#c0c2c6', 'dark slate': '#36434b',
  cream: '#efe6cf', 'light beige': '#e0d3b8', sandstone: '#c9ae86', tan: '#c39b6b', camel: '#b98a50', brown: '#6b4629', taupe: '#8a7a6a', 'warm taupe': '#9b8570', 'dark taupe': '#574b41', gold: '#c9a13c',
  mustard: '#c99a1f', yellow: '#f0cd35', 'golden yellow': '#f2b92c', apricot: '#f4b184', orange: '#ee7f27', 'neon orange': '#ff6a1a', coral: '#f3715f', red: '#cc2b2b', 'blood red': '#a11219', 'dark red': '#7d1219',
  burgundy: '#611428', pink: '#f09ab8', 'hot pink': '#ec3d8f', lilac: '#bba0d8', purple: '#6c3f9c', navy: '#1b2547', 'dark blue': '#1f3568', blue: '#2f62c0', 'dusty blue': '#6985a8', 'light blue': '#a3c7e8', 'pale blue': '#b7d3e6',
  aqua: '#3fc3c9', teal: '#1f7f82', 'bright teal': '#14a9a6', 'dark teal': '#114e52', mint: '#a7e0c4', 'light green': '#9fd08a', green: '#3c8f45', 'emerald green': '#12805a', 'forest green': '#22532f', 'deep green': '#173f2a',
  'dark green': '#173f2a', olive: '#6c6d35', 'dark olive': '#444726', 'gray olive': '#7c7d64', 'light sage': '#bcc9ac', 'sage gray': '#94a08a' };
const dye = (name) => DYES[String(name || '').replace(/^.*\(|\)$/g, '').replace(/ #\d+$/, '').toLowerCase()] || '';
// A tile (v1.21): the picture first, then a name and a line. Two across, or three for things you know by their picture.
function tile(o) {
  return `<a class="tile${o.on ? ' on' : ''}" href="${o.href}"${o.act ? ` onclick="${o.act}"` : ''}><div class="ph"${o.dye ? ` style="background:${o.dye}"` : ''}>${o.photo ? `<img loading="lazy" src="${esc(o.photo)}" onerror="this.remove()">` : ''}<span>${o.dye ? '' : esc(o.mark || (o.title || '?')[0])}</span></div>` +
    (o.title && !o.bare ? `<div class="t">${esc(o.title)}</div>` : '') + (o.line ? `<div class="l">${o.price ? `<b>${esc(o.price)}</b> ` : ''}${esc(o.line)}</div>` : o.price ? `<div class="l"><b>${esc(o.price)}</b></div>` : '') + '</a>';
}
// A piece's colours, on its page: choosing one shows that piece in this page's place (Back still goes to the list). The one on
// show is marked, and keeps the highlight after a choice; opened from a list, the page starts on its main button.
let picked = '';
const swatches = (list, on, id, label) => tiles(list.map((y, k) => tile({ dye: dye(label(y)), mark: k + 1, href: '#' + id(y), act: `event.preventDefault(); picked = '#${id(y)}'; location.replace(picked)`, photo: y.i ? pic1(y) : APP.photos + y.id + '.jpg', title: label(y), bare: true, on: y === on })), 'swatches');
const tiles = (list, cls = '') => `<div class="tiles ${cls}">${list.join('')}</div>`;
// A list of yours with nothing in it: what comes here, and the way to it
const none = (text, go) => `<div class="empty">${text}</div>` + btn(go || 'See What\'s for Sale', 'history.back()');
function row(href, title, right) {
  return `<a class="row" href="${href}"><span class="grow">${esc(title)}</span><span class="r">${esc(right ?? '')}</span><span class="chev">›</span></a>`;
}
function btn(label, onclick, cls = '') {
  return `<button class="sv-button sv-block ${cls}" onclick="${onclick}">${esc(label)}</button>`;
}
// B back to a list puts the highlight on the item you opened from it, not on the list's first item (2026-12-18): the item
// highlighted last on each page is kept, and marked autofocus when the page is drawn again (the SDK focuses that).
const lastFocus = {};
// A button that only changes a setting draws the page again: the highlight stays on it (2026-12-23). For this visit to the
// page only, so opening a page again never starts on its Sell button.
let lastBtn = null;
// Some buttons turn into their opposite once pressed (Hire a manager / Let the manager go) or give way to their neighbour
// (Set prices high / Set prices normal): the highlight goes to that one, not to the top of the page (v1.21).
const TURNS = { hire: 'fire', fire: 'hire', rent: 'unrent', unrent: 'rent', party: 'partyend', partyend: 'party', livein: 'liveout', liveout: 'livein', along: 'home', home: 'along', restock: 'cancelrun', date: 'calloff', calloff: 'date', yes: 'calloff',
  cancelrun: 'restock', hpusual: 'hpup', svusual: 'svup', price0: 'price\\d', price1: 'price\\d', price2: 'price\\d', ask0: 'ask\\d', ask1: 'ask\\d', ask2: 'ask\\d' };
function sameButton(act) {
  const all = [...document.querySelectorAll('#app button[onclick]')], same = all.find((e) => e.getAttribute('onclick') === act);
  const m = same ? null : /ask\('(\w+)','(\w+)'/.exec(act || '');
  if (!m || !TURNS[m[2]]) return same || null;
  const re = new RegExp(`ask\\('${m[1]}','${TURNS[m[2]]}'`);
  return all.find((e) => re.test(e.getAttribute('onclick'))) || null;
}
phone.on('focus', (el) => {
  const get = (a) => el && el.getAttribute && el.getAttribute(a);
  const h = get('href');
  if (h) lastFocus[location.hash] = h;
  lastBtn = !h && get('onclick') ? { hash: location.hash, act: get('onclick') } : null;
});
function page(title, body, sub) {
  const press = lastBtn && lastBtn.hash === location.hash ? lastBtn.act : '';
  $('#app').innerHTML = `<header class="hd"><h1>${esc(title)}</h1>${sub ? `<div class="sub">${esc(sub)}</div>` : ''}</header>${body}`;
  const want = lastFocus[location.hash];
  const same = press ? sameButton(press) : null;
  const back = same || !want ? same : [...document.querySelectorAll('#app [href]')].find((e) => e.getAttribute('href') === want);
  const sw = picked === location.hash ? $('#app .swatches .on') : !back && $('#app .swatches') ? $('#app .sv-button') : null;
  picked = '';
  const at = sw || back;
  if (at) at.setAttribute('autofocus', '');
  const first = at || $('#app a, #app button');
  if (first) first.focus({ preventScroll: true });
  window.scrollTo(0, 0);
  if (at) at.scrollIntoView({ block: at === back ? 'center' : 'nearest' });
}
function bank() {
  if (!C || !(C.bank >= 0)) return '';
  return (C.cash >= 0 ? 'Cash ' + money(C.cash) + ' \u00b7 ' : '') + 'BuckMe ' + money(C.bank) + (C.leonida >= 0 ? ' \u00b7 Bank ' + money(C.leonida) : '') +  // Leonida Account, when it's in
    (C.savings > 0 ? ' \u00b7 Savings ' + money(C.savings) : '');
}
function groups(list, key) {
  const m = new Map();
  for (const x of list) { const k = x[key] || 'Other'; if (!m.has(k)) m.set(k, []); m.get(k).push(x); }
  return m;
}
// ---- the economy (v1.19): what an area's prices do, loans, the books ----
const eco = () => C.eco || { mode: 0, loans: [], books: [], market: {}, overdue: 0 };
const signed = (n) => (n < 0 ? '-' : '+') + money(Math.abs(n));
const days = (n) => `${n} day${n === 1 ? '' : 's'}`;
function market(area) {  // "Prices here: 8% above usual, up 2% this week"
  const m = (eco().market || {})[area];
  if (!m) return '';
  const off = m[0] - 100, wk = m[1];
  return `<div class="line">Prices in ${esc(area)}: ${off === 0 ? 'as usual' : `${Math.abs(off)}% ${off > 0 ? 'above' : 'below'} usual`}` +
    `${wk ? `, ${wk > 0 ? 'up' : 'down'} ${Math.abs(wk)}% in a week` : ''}</div>`;
}
let EMPTY = false;  // (v1.25) Real Estate shows homes without their furniture: what you chose last, till the phone is started again
function loanBtn(kind, act, x, id) {  // a fifth now, the rest a day at a time
  if (!x.down || (eco().loans || []).filter((l) => !resting(l.id)).length >= 3) return '';
  return btn(`Buy with a loan · ${money(x.down)} now · ${money(x.daily)} a day`, `confirm2(this, () => ask('${kind}','${act}',${id},'Buying with a loan'), 'Press again to borrow')`, 'sv-outline');
}
function owesLine(kind, x) {
  const l = (eco().loans || []).find((y) => y.kind === kind && y.id === x.id);
  return l ? `<a class="line" href="#books/loans">Loan: ${money(l.left)} left · ${money(l.daily)} a day ›</a>` : '';
}
function booksRow() {
  const e = eco(), last = (e.books || [])[e.books.length - 1];
  return row('#books', 'Books and Loans', e.overdue > 0 ? money(e.overdue) + ' overdue' : last ? signed(net(last)) + ' last night' : '');
}
const net = (b) => b[1] - b[2] + b[3] - b[4] - b[5] - b[6];  // [day, takings, costs, rent, bills, loans, fees]
// Books and Loans: a short menu, one page for each part (one long page was mostly text with its buttons at the end).
function booksView(h) {
  const e = eco(), books = [...(e.books || [])].reverse(), loans = e.loans || [];
  const areas = Object.entries(e.market || {}).sort((x, y) => y[1][1] - x[1][1] || y[1][0] - x[1][0]);
  const MODES = [['Relaxed', 'Fixed prices, no bills and no running costs.'], ['Normal', 'Prices move, homes have bills, businesses cost money to run.'],
    ['Hard', 'Less income, higher costs and bills, and needs you can\'t ignore.']];
  const pct = (v) => `${v[0]}%${v[1] ? ` ${v[1] > 0 ? '▲' : '▼'} ${Math.abs(v[1])}%` : ''}`;
  let b = '';
  if (h[1] === 'nights') {
    if (!books.length) return page('Last Night', '<div class="empty">Nothing yet. The books close at midnight, once you own a home or a business.</div>');
    const t = books[0], part = [['Business takings', t[1]], ['Running costs', -t[2]], ['Rent from tenants', t[3]], ['Bills on your homes', -t[4]], ['Loan payments', -t[5]], ['Repairs and trouble', -t[6]]];
    b += `<div class="price${net(t) < 0 ? ' owed' : ''}">${signed(net(t))}</div>` + part.filter((p) => p[1]).map((p) => `<div class="line sum"><span>${p[0]}</span><b>${signed(p[1])}</b></div>`).join('');
    const week = books.slice(0, 7);  // how the last nights add up
    if (week.length > 1) b += `<div class="line sum"><span>Last ${days(week.length)} together</span><b>${signed(week.reduce((n, d) => n + net(d), 0))}</b></div>`;
    if (books.length > 1) b += '<div class="sec">Days Before</div>' + books.slice(1, 8).map((d, i) => `<div class="line sum"><span>${i ? days(i + 1) + ' before' : 'The night before'}</span><b>${signed(net(d))}</b></div>`).join('');
    return page('Last Night', b);
  }
  if (h[1] === 'savings') return page('Savings', `<div class="price">${money(C.savings || 0)}</div>` +
    `<div class="note">What BuckMe can't hold waits here. Homes and businesses can be paid from it too.</div>` +
    (C.savings > 0 ? btn('Move to your account', `ask('eco','withdraw','','Moving it')`) : ''), bank());
  if (h[1] === 'loans') {
    const arg = (l, more) => JSON.stringify(l.kind + '/' + l.id + (more ? '/' + more : '')).replace(/"/g, '&quot;');
    // Paying extra keeps the days and lowers each day's payment.
    const extra = (l) => [10000, 50000, 250000].filter((n) => n < l.left).slice(-2).map((n) =>
      btn('Pay extra \u00b7 ' + money(n), `confirm2(this, () => ask('eco','payextra',${arg(l, n)},'Paying extra'), 'Press again to pay')`, 'sv-outline')).join('');
    b += loans.map((l) => `<div class="sec">${esc(l.name)}</div><div class="line">${money(l.left)} left · ${money(l.daily)} a day · ${days(l.days)}${resting(l.id) ? ' · rests during your career' : ''}</div>` +
      btn('Pay it off · ' + money(l.left), `confirm2(this, () => ask('eco','payoff',${arg(l)},'Paying it off'), 'Press again to pay')`, 'sv-outline') + extra(l)).join('');
    b += `<div class="note">${!e.canLoan ? 'New loans are switched off in economy.ini.' : loans.filter((l) => !resting(l.id)).length >= 3 ? 'Three loans is the most you can have.' :
      'Homes and businesses can be bought with a fifth down: "Buy with a loan" is on their page. Three loans at most.'}</div>`;
    return page('Loans', b, bank());
  }
  const re = APP.id === 'realestate', forSale = ((re ? C.homes : C.biz) || []).filter((x) => !x.owned);
  if (h[1] === 'prices') {  // only the areas with something to buy, with how many
    const n = {};
    for (const x of forSale) n[x.area] = (n[x.area] || 0) + 1;
    return page('Prices by Area', '<div class="note">100% is the usual price. The arrow is the change in a week.</div>' +
      areas.filter(([k]) => n[k]).map(([k, v]) => row('#books/area/' + encodeURIComponent(k), `${k} (${n[k]})`, pct(v))).join(''));
  }
  if (h[1] === 'area') {
    const area = h.slice(2).join('/'), list = forSale.filter((x) => x.area === area);
    return page(area, market(area) + (list.map(re ? homeCard : bizCard).join('') || `<div class="empty">No ${re ? 'homes' : 'businesses'} for sale here.</div>`));
  }
  if (h[1] === 'mode') return page('Economy', `<div class="price">${MODES[e.mode][0]}</div><div class="line">${MODES[e.mode][1]}</div><div class="sec">Change it</div>` +
    [0, 1, 2].filter((k) => k !== e.mode).map((k) => `<div class="note">${MODES[k][1]}</div>` +
      btn('Switch to ' + MODES[k][0], `confirm2(this, () => ask('eco','mode${k}','','Changing the economy'), 'Press again to switch')`, 'sv-outline')).join('') +
    '<div class="sec">Fresh Start</div>' + (e.fresh
      ? `<div class="note">You're living on what you earn. ${e.aside > 0 ? money(e.aside) + ' is put aside for you' : 'You had nothing to put aside'}${C.waits > 0 ? ', and your savings wait too' : ''}. Ending it brings all of it back, and the economy and needs are as you had them.</div>` +
        btn(e.aside > 0 ? 'Take My Money Back' : 'End the Fresh Start', `confirm2(this, () => ask('eco','freshend','','Getting it'), 'Press again to end it')`, 'sv-outline')
      : `<div class="note">Start over with $500, a hard economy and needs on. The rest of your cash and BuckMe is put aside, and you can take it back any time. Until then your savings${C.leonida >= 0 ? ' and your bank account' : ''} can't be spent in these apps. What you own stays yours.</div>` +
        btn('Start Fresh', `confirm2(this, () => ask('eco','fresh','','Putting your money aside'), 'Press again to start')`, 'sv-outline')));
  // What homes cost and sell for (v1.21): ten at a time, or back to the usual.
  if (h[1] === 'homeprices') {
    const set = (name, v, usual, lo, hi, k, text) => `<div class="sec">${name}</div><div class="price">${v}%</div><div class="line">${text}</div>` +
      (v < hi ? btn('10% more', `ask('eco','${k}up','','Setting it')`, 'sv-outline') : '') + (v > lo ? btn('10% less', `ask('eco','${k}down','','Setting it')`, 'sv-outline') : '') +
      (v !== usual ? btn(`Back to the usual ${usual}%`, `ask('eco','${k}usual','','Setting it')`, 'sv-outline') : '');
    return page('House Prices', set('Homes cost', e.homePrices, 100, 10, 500, 'hp', 'Of the usual price, for homes you buy from now on. Homes you own keep the price they were bought at.') +
      set('You sell for', e.homeSale, 80, 0, 100, 'sv', 'Of a home\'s price today, back in your pocket.'));
  }
  if (e.overdue > 0) b += `<div class="price owed">${money(e.overdue)} overdue</div><div class="note">It grows 5% a day for a week. It comes off your next day's income by itself.</div>` +
    btn('Pay ' + money(e.overdue) + ' now', `confirm2(this, () => ask('eco','paybills','','Paying'), 'Press again to pay')`);
  b += row('#books/nights', 'Last Night', books.length ? signed(net(books[0])) : 'Nothing yet') +
    row('#books/loans', 'Loans', loans.length ? money(loans.reduce((n, l) => n + l.left, 0)) + ' left' : 'None');
  if (C.savings > 0) b += row('#books/savings', 'Savings', money(C.savings));
  if (areas.length) b += row('#books/prices', 'Prices by Area', '');
  if (APP.id === 'realestate' && e.homePrices) b += row('#books/homeprices', 'House Prices', e.homePrices + '%');
  b += row('#books/mode', 'Economy', MODES[e.mode][0]);
  return page('Books and Loans', b, bank());
}
// (v1.27) How a home looks inside: the game's own furnishings of its layout, each a finished home, and the floors, walls, kitchens and curtains
// among them to choose by themselves.
function insideView(h, x) {
  const w = x && x.owned && !x.rented && x.wear, l = w && (C.interiors || {})[w.of];
  if (!l) return page('Gone', '');
  const id = attrId(x.id), at = encodeURIComponent(x.id), pic = (k) => '/looks/' + k + '.jpg';
  const cost = (k) => (k[0] === w.nat || w.had.includes(',' + k[0] + ',') ? 0 : w.lp) + w.more;  // (paid once: yours in this home; the one it came with: free)
  const worn = w.more ? '' : w.look || w.nat;
  if (h[0] === 'looks') return page('New Look',
    '<div class="note">A designer does the whole home over: furniture, pictures, floors and walls, all in one style. Your own furniture waits in storage, and how it stood is kept under Home Designs.</div>' +
    tiles(l.l.map((k) => tile({ href: `#homelook/${at}/${k[0]}`, photo: pic(k[0]), title: k[1], price: k[0] === worn ? 'Chosen' : cost(k) ? money(cost(k)) : 'Yours', line: '' }))) +
    (w.look ? btn('Back to How It Came · Free', `confirm2(this, () => ask('homes','look:',${id},'Putting it back'), 'Press again: your furniture goes to storage')`, 'sv-outline') : ''), x.name);
  if (h[0] === 'homelook') {
    const k = l.l.find((y) => y[0] === h[2]);
    if (!k) return page('Gone', '');
    return page(k[1], hero(pic(k[0]), k[1]) + `<div class="hero more"><img src="${esc(pic(k[0] + '-2'))}" onerror="this.parentNode.remove()"></div>` + (k[0] === worn && !Object.keys(w.parts).length ? '<div class="price">Your home looks like this</div>' :
      `<div class="price">${cost(k) ? money(cost(k)) : 'Yours'}</div>` + btn(cost(k) ? 'Do It · ' + money(cost(k)) : 'Put It Back On', `confirm2(this, () => ask('homes','look:${k[0]}',${id},'Calling the designer'), 'Press again: your furniture goes to storage')`)) +
      '<div class="note">All of it is there when you walk in. The look stays until you choose another one, and coming back to it later is free.</div><div class="note">Some furnishings can only be changed in an empty house: then it\'s done when you\'ve been out for a minute.</div>', x.name);
  }
  const names = [...new Set(l.p.map((p) => p[0]))];
  if (h[0] === 'parts') return page('Floors and Walls', names.map((g) => {
    const on = l.p.find((p) => p[0] === g && p[1] === w.parts[g]);
    return row(`#part/${at}/${encodeURIComponent(g)}`, g, on ? on[2] : 'As it came');
  }).join('') + `<div class="note">${money(w.pp)} for each change. Your furniture stays where it is.</div>`, x.name);
  const g = h[2], now = w.parts[g], fee = (p) => (p[1] === '0' || w.had.includes(`,${g}:${p[1]},`) ? 0 : w.pp), none = (p) => (p[1] === '0' ? 'Free' : 'Yours');
  if (h[0] === 'partone') {
    const p = l.p.find((y) => y[0] === g && y[1] === h[3]);
    if (!p) return page('Gone', '');
    return page(p[2], (p[1] === '0' ? '' : hero(pic(p[1]), p[2])) + (p[1] === now ? '<div class="price">You have this one</div>' :
      `<div class="price">${fee(p) ? money(fee(p)) : none(p)}</div>` + btn(fee(p) ? 'Do It · ' + money(fee(p)) : p[1] === '0' ? 'Take It Out' : 'Put It Back On', `confirm2(this, () => ask('homes','part:${g}:${p[1]}',${id},'Changing it'), 'Press again to change it')`)), x.name);
  }
  return page(g, tiles(l.p.filter((p) => p[0] === g).map((p) => tile({ href: `#partone/${at}/${encodeURIComponent(g)}/${p[1]}`, photo: p[1] === '0' ? '' : pic(p[1]), title: p[2], price: p[1] === now ? 'Chosen' : fee(p) ? money(fee(p)) : none(p), line: '' }))) +
    (now !== undefined ? btn('As It Came · Free', `ask('homes','part:${g}:',${id},'Putting it back')`, 'sv-outline') : ''), x.name);
}
function hero(photo, title, plain, cls = '') {
  const other = plain && plain !== photo ? `if (!this.dataset.p) { this.dataset.p = 1; this.src = '${esc(plain)}'; } else this.remove()` : 'this.remove()';
  const c = /\)$/.test(title || '') ? dye(title) : '';
  return `<div class="hero ${cls}"${c ? ` style="background:${c}"` : ''}>${photo ? `<img src="${esc(photo)}" onerror="${other}">` : ''}<span>${c ? '' : esc((title || '?')[0])}</span></div>`;
}

function render() {
  if (!C) {
    const w = WHY || {};
    page(APP.title, '<div class="empty">Waiting for Vice Living…<br><br>Vice Living writes this app\'s list a few seconds after the game starts.<br><br>' +
      (w.asi === false && w.advice ? esc(w.advice)
        : w.asi ? 'Vice Living is running. If this stays, it can\'t save in its own folder: move the game out of Program Files, or allow it in your antivirus.'
        : 'If this stays, ViceLiving.asi isn\'t running: see "If the apps don\'t work" in Vice Living\'s README.') +
      '<br><br><small>' + esc(lastErr) + (w.data ? '<br>' + esc(w.data).replace(/\\/g, '\\<wbr>') : '') + '</small></div>');
    return;
  }
  const h = location.hash.slice(1).split('/').map(decodeURIComponent);  // (each part by itself: an add-on's design has a / in its name)
  VIEWS[APP.id](h);
}

// ---- Mod Shop (v1.16): the Cars app's pages for one vehicle of yours. Vice Living writes modshop.json when it opens; a
// highlighted part goes on the vehicle to see ("try"; on foot you're turned to face it), Enter twice buys it, leaving the kind's page takes off what wasn't
// bought ("untry"), leaving the shop closes it (the camera goes back). The phone put away closes it in the game too.
let SHOP = null, shopSeq = 0, tryTimer = 0;
let shopAt = '';  // the part row highlighted on a kind's page: kept through any redraw (a bank refresh, a purchase)
let shopNoTry = '';  // after Take It Off the highlight lands on the first part: that landing doesn't put it on
const KIND_WORDS = ['', 'boat', 'helicopter', 'plane'];
function shopSay(act, id) {  // no answer waited for
  shopSeq = Math.max(Date.now(), shopSeq + 1);
  sendRequest(`${shopSeq}|shop|${act}|${id ?? 'x'}`).catch(() => {});
}
async function loadShop() {
  try { SHOP = JSON.parse(await readData('modshop')); } catch (e) { SHOP = null; }
}
async function waitAnswer(seq) {
  for (let k = 0; k < 30; k++) {
    await new Promise((r) => setTimeout(r, 200));
    try { const r = JSON.parse(await readData('results')); if (r.seq === seq) return r.text; } catch (e) {}
  }
  return '';
}
async function openShop(id) {
  if (busy) return;
  busy = true;
  toast('Opening the Mod Shop…');
  const seq = shopSeq = Math.max(Date.now(), shopSeq + 1);
  let text = '';
  try { await sendRequest(`${seq}|shop|open|${id}`); text = await waitAnswer(seq); } catch (e) {}
  busy = false;
  if (!/^Mod Shop/.test(text)) { toast(text || 'Vice Living didn\'t answer: is ViceLiving.asi in the mods folder?'); return; }
  await loadShop();
  if (!SHOP || SHOP.car !== id) { toast('The Mod Shop\'s list didn\'t come: try again'); return; }
  go('#shop');
}
// Bought or taken off: the list again once Vice Living has written it (its seq goes up), the highlight where it was.
// Redrawn when the shop's answer is in; the highlight stays on the part (by id: document.activeElement is not always the
// row the d-pad is on), else the row it was on.
async function shopRefresh(was, part) {
  for (let k = 0; k < 40; k++) {
    await new Promise((r) => setTimeout(r, 250));
    let s = null;
    try { s = JSON.parse(await readData('modshop')); } catch (e) {}
    if (s && s.seq !== was) {
      SHOP = s;
      const a = document.activeElement, at = a ? [...document.querySelectorAll('#app a, #app button')].indexOf(a) : -1, y = window.scrollY;
      render();
      const e = (part && document.querySelector(`#app [data-part="${part}"]`)) || (at >= 0 ? [...document.querySelectorAll('#app a, #app button')][at] : null);
      if (e) { document.querySelectorAll('#app [autofocus]').forEach((x) => x.removeAttribute('autofocus')); e.setAttribute('autofocus', 'keep'); }
      window.scrollTo(0, y);
      return;
    }
  }
}
function shopBuy(el, id) {
  const k = SHOP && SHOP.kinds[Number(el.dataset.kind)];
  if (!k) return;
  const p = k.parts.find((x) => x[0] === id);
  if (p && p[2]) { toast('On it now'); return; }
  confirm2(el, () => { const was = SHOP.seq; ask('shop', 'buy', id, 'Buying').then(() => shopRefresh(was, id)); }, 'Press again to buy · ' + money(k.price));
}
function shopOff(el, i) {
  confirm2(el, () => { const was = SHOP.seq; ask('shop', 'off', String(i), 'Taking it off').then(() => { shopNoTry = (SHOP.kinds[i].parts[0] || [])[0] || ''; shopAt = shopNoTry; shopRefresh(was, shopNoTry); }); }, 'Press again to take it off');
}
// A part highlighted a moment goes on the vehicle (not on every row scrolled past).
phone.on('focus', (el) => {
  const id = el && el.dataset && el.dataset.part;
  clearTimeout(tryTimer);
  if (location.hash.startsWith('#shopk/')) shopAt = id || '';
  if (id && id === shopNoTry) { shopNoTry = ''; return; }
  shopNoTry = '';
  if (id && SHOP) tryTimer = setTimeout(() => shopSay('try', id), 180);
});
function shopView(h) {
  if (!SHOP) return page('Mod Shop', '<div class="empty">Open it from your vehicle\'s page in My Garage.</div>');
  const kinds = SHOP.kinds || [];
  if (h[0] === 'shopk') {
    const i = Number(h[1]), k = kinds[i];
    if (!k) return page('Gone', '<div class="empty">Not on this vehicle.</div>');
    let b = `<div class="line">${esc(k.g)} · ${money(k.price)} each</div>`;
    if (k.on && k.off) b += btn('Take It Off · free', `shopOff(this, ${i})`, 'sv-outline');
    b += k.parts.map((p) => `<button class="row part" data-part="${p[0]}" data-kind="${i}"${p[0] === shopAt ? ' autofocus' : ''} onclick="shopBuy(this, '${p[0]}')"><span class="grow">${esc(p[1])}</span><span class="r">${p[2] ? 'On' : ''}</span></button>`).join('');
    b += '<div class="note">Highlight one to see it on the vehicle. Press twice to buy it. Back takes off what you didn\'t buy.</div>';
    return page(k.k, b, SHOP.name + ' · ' + bank());
  }
  if (h[0] === 'shopg') {
    const list = kinds.map((k, i) => [k, i]).filter(([k]) => k.g === h[1]);
    return page(h[1], list.map(([k, i]) => row('#shopk/' + i, k.k, k.on || '')).join(''), SHOP.name);
  }
  const grp = groups(kinds, 'g');
  page('Mod Shop', [...grp].map(([g, v]) => row('#shopg/' + encodeURIComponent(g), g, v.length)).join('') +
    '<div class="note">Stand a few steps from it to see the changes (in it, you see them from your seat). Prices go by what the vehicle is worth; what you buy stays on it.</div>', SHOP.name + ' · ' + bank());
}
// Into a kind's page: the vehicle as bought. Out of it: what wasn't bought comes off. Out of the
// shop: it closes.
let lastHash = location.hash;
window.addEventListener('hashchange', () => {
  const was = decodeURIComponent(lastHash.slice(1)).split('/'), now = decodeURIComponent(location.hash.slice(1)).split('/');
  lastHash = location.hash;
  if (APP.id !== 'cars') return;
  const inShop = (x) => x[0] === 'shop' || x[0] === 'shopg' || x[0] === 'shopk';
  clearTimeout(tryTimer);
  if (now[0] === 'shopk' && !(was[0] === 'shopk' && was[1] === now[1])) { shopAt = ''; shopSay('kind', now[1]); }
  else if (was[0] === 'shopk' && inShop(now)) shopSay('untry');
  else if (inShop(was) && !inShop(now)) shopSay('close');
});

// ---- Real Estate ----
const attrId = (id) => JSON.stringify(id).replace(/"/g, '&quot;');
// Homes you can go to at once: yours, not rented out, not the one you're in (v1.21, Go Home on the first page)
// Staff (v1.23): the people at one of your places, and who's looking for work there today. Since v1.30 each of your own has a page: what they're
// like, how they feel, and what you can do for them.
const stars = (n) => '★'.repeat(n) + '☆'.repeat(5 - n);
const workerArg = (x, name) => JSON.stringify(x.id + ':' + name).replace(/&/g, '&amp;').replace(/"/g, '&quot;');
function workerView(x, name) {
  const w = x && x.owned && (x.staff || []).find((y) => y[0] === name);
  if (!w) return page('Gone', '<div class="empty">They don\'t work here any more.</div>');
  const arg = workerArg(x, name), go = (act, label, doing, sure, cls = 'sv-outline') => btn(label, sure ? `confirm2(this, () => askBack('biz','${act}',${arg},'${doing}'), '${sure}')` : `ask('biz','${act}',${arg},'${doing}')`, cls);
  const first = esc(name.split(' ')[0]), raise = Math.max(10, Math.round(w[3] / w[10]) * 10);
  let b = `<div class="line">${esc(w[1])} · <span aria-label="skill ${w[2]} of 5">${stars(w[2])}</span> · ${money(w[3])} a day</div><div class="note">${esc(w[5])}.</div>`;
  if (w[9]) b += `<div class="price owed">Caught at the till</div><div class="note">It was ${first}, more than once. Some learn from a second chance. Some don't.</div>` +
    btn('Give a Second Chance', `ask('biz','forgive',${arg},'Talking')`) + go('dismiss', 'Let Them Go', 'Letting go', 'Press again to let go');
  else if (w[8]) b += said('Asks for a raise', `“Boss, I've got good at this. Could we talk about my pay?” ${w[8] === 1 ? 'They want an answer today.' : `They want an answer within ${w[8]} days.`}`) +
    btn(`Give the Raise · ${money(raise)} more a day`, `ask('biz','raise',${arg},'Talking')`) + btn('Not Now', `ask('biz','noraise',${arg},'Talking')`, 'sv-outline');
  b += bar('Mood', esc(w[6]), w[7] / 100, w[7] < 25 ? 'low' : '') + `<div class="note">${esc(w[4][0].toUpperCase() + w[4].slice(1))}.</div>`;
  if (w[12]) b += go('bonus', `Pay a Bonus · ${money(w[12])}`, 'Paying a bonus', 'Press again to pay');
  if (w[11]) b += go('train', `Send on a Course · ${money(w[11])}`, 'Booking a course', 'Press again to pay') + '<div class="note">A course is worth three days of practice.</div>';
  if (w[2] >= 4 && !x.mgr && !w[9]) b += go('promote', 'Make Them the Manager' + (x.wageo ? ` · ${money(x.wageo)} a day` : ''), 'Talking', 'Press again: they run the place') +
    '<div class="note">One of your own costs less than a manager from outside, and makes room for somebody new.</div>';
  if (!w[9]) b += go('dismiss', 'Let Them Go', 'Letting go', 'Press again to let go', 'sv-destructive');
  return page(name, b, x.name);
}
function staffView(x) {
  if (!x || !x.owned) return page('Gone', '');
  const one = (w) => `<div class="line"><b>${esc(w[0])}</b> · ${esc(w[1])} · <span aria-label="skill ${w[2]} of 5">${stars(w[2])}</span></div><div class="note">${esc(w[4][0].toUpperCase() + w[4].slice(1))}. ${esc(w[5])}.</div>` +
    btn(`Hire · ${money(w[3])} a day`, `confirm2(this, () => ask('biz','employ',${workerArg(x, w[0])},'Hire'), 'Press again to hire')`);
  const free = x.spots - x.staff.length;
  let b = `<div class="note">Makes about ${money(x.income)} a day after wages.</div>`;
  b += `<div class="sec">Works Here</div>` + (x.mgrn ? `<div class="line"><b>${esc(x.mgrn)}</b> · Manager</div>` : '') +
    (x.staff.map((w) => row(`#worker/${encodeURIComponent(x.id)}/${encodeURIComponent(w[0])}`, w[0], w[9] ? 'Caught at the till' : w[8] ? 'Asks for a raise' : w[6])).join('') || (x.mgrn ? '' : `<div class="note">Nobody yet.</div>`));
  if (x.staff.length) b += `<div class="note">Drop by: they stand by the door while it's open, security day and night. A word with you does them good.</div>`;
  b += `<div class="sec">Looking for Work Today</div>`;
  b += free > 0 ? x.jobs.map(one).join('')
                : `<div class="note">${(x.lvl || 0) < 3 ? 'There\'s no work for more people. An upgrade makes room for one.' : 'There\'s no work for more people.'}</div>`;
  return page('Staff', b + '<div class="note">People get better at the job every six days. They leave after three days without pay, and when they don\'t like it any more.</div>', `${x.name} · ${x.staff.length} of ${x.spots}`);
}
// Your name around town (v1.30): every area that knows you, how well it likes and fears you, and what comes of it.
const nameOf = (area) => (C.names || []).find((x) => x.a === area);
const nameLine = (area) => { const n = nameOf(area); return n && (n.l >= 10 || n.f >= 10) ? row('#name/' + encodeURIComponent(area), 'Your Name Here', n.l >= n.f ? n.lw : n.fw) : ''; };
const nameRow = () => row('#names', 'Your Name Around Town', (C.names || []).filter((x) => x.l >= 30 || x.f >= 30).length || '');
function namesView(h) {
  if (h[0] === 'name') {
    const a = h.slice(1).join('/'), n = nameOf(a) || { a, l: 0, f: 0, lw: 'Nobody knows you', fw: 'No trouble', last: [] };
    const own = [...(C.biz || []), ...(C.homes || [])].filter((x) => x.owned && x.area === a), gains = [];
    if (n.t) gains.push(`Your places here make ${n.t}% more`);
    if (n.c) gains.push(`Homes and businesses here cost you ${n.c}% less`);
    if (n.q) gains.push(`${n.q}% of break-ins and troublemakers stay away`);
    if (n.p) gains.push(`Shops here pay you ${n.p}% more for protection`);
    if (n.tip > 0) gains.push(`Customers here tip ${n.tip}% more`);
    if (n.tip < 0) gains.push(`Customers here pay ${-n.tip}% less: they're afraid of you`);
    return page(a, bar('Liked', n.lw, n.l / 100) + bar('Feared', n.fw, n.f / 100, 'low') +
      (gains.length ? '<div class="sec">What It\'s Worth</div>' + gains.map((g) => `<div class="line">${g}</div>`).join('') : '') +
      (n.last.length ? '<div class="sec">What They Remember</div>' + n.last.map(([t, l, f]) => `<div class="line sum"><span>${esc(t)}</span><b>${[l ? (l > 0 ? '+' : '') + l + ' liked' : '', f ? (f > 0 ? '+' : '') + f + ' feared' : ''].filter(Boolean).join(', ')}</b></div>`).join('') : '') +
      (own.length ? '<div class="sec">Yours Here</div>' + own.map((x) => `<div class="line">${esc(x.name)}</div>`).join('') : '') + market(a));
  }
  const all = [...(C.names || [])].sort((x, y) => Math.max(y.l, y.f) - Math.max(x.l, x.f)), known = all.filter((x) => x.l >= 10 || x.f >= 10), few = all.filter((x) => x.l < 10 && x.f < 10);
  const line = (x) => row('#name/' + encodeURIComponent(x.a), x.a, x.l >= x.f ? x.lw : x.fw);
  return page('Your Name Around Town', (known.length ? known.map(line).join('') : '<div class="line">Nobody knows you yet.</div>') +
    (few.length ? '<div class="sec">Hardly Know You</div>' + few.map(line).join('') : '') +
    '<div class="sec">How It Works</div><div class="note">Orders on time, a good shift at the counter, full shelves, work for the neighbors and a home of your own: people like you for it. Your places there make more, and what you buy there costs less.</div>' +
    '<div class="note">Hideouts, protection and goods: people fear you for it. Fewer dare to break in and shops pay more, but customers keep their tips. People forget, a little every night.</div>', `${known.length} area${known.length === 1 ? '' : 's'}`);
}
// A back room (v1.30), on the page of a bar, restaurant or club of yours
function backPart(x, id) {
  const k = x.back;
  if (!k) return '';
  const risk = k.risk ? `The police walk in on ${k.risk} nights out of 100. Fewer with security at the door, and when your heat is low.` : 'The police don\'t care tonight. That changes when your heat goes up.';
  if (!k.on) return '<div class="sec">A Back Room</div><div class="note">Cards after hours, behind the storeroom. About ' + money(k.night) + ' of dirty money a night, and a little heat with it. When it\'s hot, the police may walk in and close the place for two days.</div>' +
    btn('Open a Back Room · ' + money(k.cost), `confirm2(this, () => ask('back','open',${id},'Building it'), 'Press again to pay')`, 'sv-outline');
  return '<div class="sec">The Back Room</div>' + (k.last ? `<div class="line">Last night: ${k.last < 0 ? 'the police came' : money(k.last)} · ${money(k.made)} in all</div>` : '') +
    `<div class="note">${risk}</div>` + row('#cards/' + encodeURIComponent(x.id), 'Sit Down and Play', '8 PM to 5 AM') +
    btn('Close the Back Room', `confirm2(this, () => ask('back','close',${id},'Closing it'), 'Press again to close it')`, 'sv-outline');
}
// Word gets around (v1.31): what somebody from an area that knows you has told you, on the first page of the app it belongs to
function wordCard(...kinds) {
  const w = C.word;
  if (!w || !kinds.includes(w.kind)) return '';
  if (w.kind === 'pay') return said('Unknown Number', `Stay away from ${w.area} tonight, and there's ${money(w.pay)} in it for you. Yes or no?`) +
    btn('Take the Money', `ask('word','pay','x','Answering')`) + btn('Say No', `ask('word','no','x','Answering')`, 'sv-outline') +
    '<div class="note">Take it, and they fear you a little more there. Say no, and they think better of you.</div>';
  return said(`${w.who}, ${w.area}`, w.kind === 'home' ? `You didn't hear it from me: ${w.name} goes up for sale tomorrow.` : `The owner of ${w.name} has had enough. Talk to them before midnight.`) +
    row((w.kind === 'home' ? '#home/' : '#place/') + encodeURIComponent(w.id), w.name, `${w.pct}% less`);
}
const wordLine = (id) => C.word && C.word.id === id ? `<div class="line"><b>${C.word.pct}% less for you, till midnight.</b></div><div class="note">${esc(C.word.who)} told you first. What you get this way sells for no more than you paid.</div>` : '';
// A home of yours on the open market (v1.31, market.cpp): your price, who wants it and what they'd pay
const ASKS = ['Low', 'Fair', 'High'], ASKED = ['Somebody asks nearly every day.', 'Somebody asks every other day or so.', 'It can take a week, and they will try to bargain.'];
const forSalePart = (x) => x.market ? row('#market/' + encodeURIComponent(x.id), x.market.on ? 'For Sale' : 'Find a Buyer Yourself', x.market.who ? 'An offer' : x.market.on ? money(x.market.asks[x.market.on - 1]) : 'Up to ' + money(x.market.asks[1])) : '';
const offerCards = () => (C.offers || []).map((id) => (C.homes || []).find((h) => h.id === id)).filter((h) => h && h.market && h.market.who).map((h) =>
  said(h.market.who.n, `I like ${h.name}. I could pay ${money(h.market.who.offer)}.`) + row('#market/' + encodeURIComponent(h.id), h.name, 'Answer')).join('');
function marketView(x) {
  const m = x && x.owned && x.market;
  if (!m) return page('Gone', '<div class="empty">Not for sale.</div>');
  const id = attrId(x.id), w = m.who;
  let b = '';
  if (w) {
    b += said(`${w.n}, ${w.job}`, w.seen ? 'I saw it, and I want it.' : 'I like what I see in the photos.') + `<div class="price">${money(w.offer)}</div>` +
      `<div class="line sum"><span>Selling at once</span><b>${money(x.sells)}</b></div><div class="line sum"><span>What counts for them</span><b>${esc(w.want)}</b></div>` +
      `<div class="note">${w.seen ? '' : !w.visit ? 'They know it from the photos, and don\'t need to see it. ' : C.inHome === x.name ? 'Stay home: between 9 AM and 9 PM they knock at the front door. ' : 'Be home between 9 AM and 9 PM, and they come to see it. The more they like it, the more they pay. '}${w.last ? 'They wait till midnight.' : 'They wait till tomorrow night.'}</div>` +
      btn('Accept · ' + money(w.offer), `confirm2(this, () => ask('market','take',${id},'Selling'), 'Press again: the home is sold')`) +
      (w.more ? '' : btn('Ask for More', `confirm2(this, () => ask('market','more',${id},'Asking'), 'Press again: they may walk away')`, 'sv-outline')) +
      (w.seen || !w.visit || C.inHome === x.name ? '' : btn('Go Home', `ask('homes','enter',${id},'Going home')`, 'sv-outline')) +
      btn('Say No', `confirm2(this, () => ask('market','no',${id},'Answering'), 'Press again to say no')`, 'sv-outline');
  } else if (m.on) b += `<div class="price">${money(m.asks[m.on - 1])}</div><div class="line">${m.days ? `For sale for ${days(m.days)}` : 'For sale since today'}</div><div class="note">${ASKED[m.on - 1]} They write between 10 AM and 7 PM.</div>`;
  else b += '<div class="note">Selling at once is quick. Find a buyer yourself and you get more, also for your furniture. Somebody writes, comes to see it, and you show them around.</div>';
  b += `<div class="sec">Your Price</div>` + ASKS.map((n, k) => btn(`${n} · ${money(m.asks[k])}${m.on === k + 1 ? ' · Now' : ''}`, `ask('market','list',${attrId(x.id + ':' + (k + 1))},'Putting it up')`, m.on === k + 1 ? '' : 'sv-outline')).join('') +
    (m.on ? btn('Take It off the Market', `ask('market','off',${id},'Taking it off')`, 'sv-outline') : '<div class="note">You can live in it until somebody buys it. Tidy up first, and a few nice pieces help.</div>');
  return page('For Sale', b, x.name);
}
// The auction house (v1.31, auction.cpp). What's next comes with the catalogue; the bidding itself by the card table's file, twice a second.
let auTimer = 0;
const auWhen = (a) => a.open ? 'Now' : a.in <= 0 ? 'Today, 6 PM' : a.in === 1 ? 'Tomorrow, 6 PM' : `In ${days(a.in)}`;
const auRow = () => C.auctionWon ? row('#auction', 'Auction House', 'Waiting for You') : C.auction ? row('#auction', 'Auction House', auWhen(C.auction)) : '';
async function auAct(act, price) {
  if (busy) return;
  busy = true;
  const seq = shopSeq = Math.max(Date.now(), shopSeq + 1);
  let text = '';
  try {
    await sendRequest(`${seq}|auction|${act}|${price || 'x'}`);
    for (let k = 0; k < 30 && !text; k++) {
      await new Promise((r) => setTimeout(r, 110));
      try { const r = JSON.parse(await readData('results')); if (r.seq === seq) text = r.text; } catch (e) { /* being written just now */ }
    }
    await ctLoad();
  } catch (e) { text = 'Vice Living didn\'t answer'; }
  busy = false;
  if (!/^You (bid|take)/.test(text)) toast(text || 'One moment', 4000);
  if (location.hash === '#auction') auView();
}
async function auOpen() {
  if (!CT) page('Auction House', '');
  await ctLoad();
  if (location.hash !== '#auction') return;
  auView();
  clearInterval(auTimer);
  auTimer = setInterval(async () => {
    if (location.hash !== '#auction') return clearInterval(auTimer);
    if (busy) return;
    const was = CT ? CT.seq : 0;
    await ctLoad();
    if (CT && CT.seq !== was && !busy && location.hash === '#auction') auView();
  }, 500);
}
function auView() {
  const t = CT && CT.auction, a = C.auction, y = C.auctionWon;
  const due = y ? `<div class="sec">Waiting for You</div><div class="line sum"><span>${esc(y.name)}</span><b>${money(y.price)}</b></div>` + btn('Pay and Take It', `auAct('pay')`) + '<div class="note">You won it, and it waits two days for your money. A car needs a street beside you.</div>' : '';
  const pic = (x) => hero(`/${{ car: 'cars', home: 'homes', biz: 'biz' }[x.kind]}/${x.id}.jpg`, x.name);
  if (t && (t.live || (t.over && !(a && a.open && a.id !== t.id)))) {
    let b = pic(t) + `<div class="price">${money(t.price)}</div><div class="line sum"><span>${t.lead === 'you' ? 'Your bid' : t.lead ? esc(t.lead) : 'Nobody yet'}</span><b>${t.live ? ['', 'Going once', 'Going twice'][t.calls] || '' : t.over === 'won' ? 'Yours' : 'Over'}</b></div>`;
    if (t.live) b += btn('Bid · ' + money(t.next), `auAct('bid',${t.next})`) + btn('Show Them · ' + money(t.jump), `auAct('jump',${t.jump})`, 'sv-outline');
    b += t.said.map((s) => `<div class="line">${esc(s)}</div>`).join('') + `<div class="line sum"><span>Worth about</span><b>${money(t.value)}</b></div>` +
      t.others.map(([n, on]) => `<div class="line sum"><span>${esc(n)}</span><b>${on ? 'In' : 'Out'}</b></div>`).join('');
    if (t.live) b += '<div class="note">Three steps at once cost more, and somebody may lose heart.</div>' + btn('Leave the Room', `auAct('leave')`, 'sv-outline');
    else b += `<div class="note">${t.over === 'won' ? 'A message says when it\'s yours. Sold again, it brings no more than you paid.' : 'The next one comes in a few days.'}</div>`;
    return page('Auction House', b + (t.live ? '' : due), t.name);
  }
  if (!a) return page('Auction House', due + '<div class="note">Nothing goes under the hammer just now. Every few days there is something: a message tells you the day before.</div>');
  const p = a.kind === 'biz' ? (C.biz || []).find((x) => x.id === a.id) : null;
  page('Auction House', due + pic(a) + `<div class="price">${auWhen(a)}</div>` + (p ? `<div class="line">${esc(p.cat)}, ${esc(p.area)}</div>` : '') +
    `<div class="line sum"><span>Worth about</span><b>${money(a.value)}</b></div>` + (a.kind === 'home' ? row('#home/' + encodeURIComponent(a.id), 'See the Home', '') : '') +
    (a.open ? btn('Take a Seat', `auAct('go')`) : '') +
    '<div class="note">The doors are open from 6 PM to 11 PM. Bidding starts at about half of what it\'s worth, against three others. When nobody bids any more, it\'s sold. Without you, it goes to one of them.</div>' +
    (a.won ? `<div class="line sum"><span>Won so far</span><b>${a.won}</b></div>` : ''), a.name);
}
// Tonight's program (v1.31), on the page of a bar, restaurant or club of yours
const EVES = {
  quiet: 'Cheap, and the people who come behave. Good for the rating.',
  happy: 'Half the price, twice the people. Some of them will have had too many.',
  dj: 'The floor is what they come for. It wants a place people know.',
  live: 'The most expensive night, and the one they talk about. At a place with a name.',
};
const EVE_NAMES = { quiet: 'A Quiet Evening', happy: 'Happy Hour', dj: 'DJ Night', live: 'Live Music' };
const fullWord = (n) => n >= 85 ? 'A line outside' : n >= 60 ? 'A full house' : n >= 35 ? 'Half full' : n >= 20 ? 'A few people' : 'Hardly anybody';
const evePart = (x) => x.eve ? row('#eve/' + encodeURIComponent(x.id), 'Tonight', x.eve.on ? x.eve.name : x.eve.other ? '' : 'Plan something') : '';
function eveView(x) {
  const e = x && x.owned && x.eve;
  if (!e) return page('Gone', '<div class="empty">Nothing to plan here.</div>');
  const id = attrId(x.id);
  let b = '';
  if (e.on) {
    b += `<div class="price">${esc(e.name)}</div>` + bar(e.on === 1 ? 'Expected' : 'Tonight', fullWord(e.full), e.full / 100, e.full < 35 ? 'low' : '');
    if (e.lost) b += `<div class="line sum"><span>Spoilt by troublemakers</span><b>-${e.lost}%</b></div>`;
    if (e.out) b += `<div class="line sum"><span>Shown the door</span><b>${e.out}</b></div>`;
    if (e.door) b += '<div class="note">Nobody stands at the door yet. Go there, stand outside beside it and press E: you say who comes in.</div>';
    b += `<div class="note">${e.on === 1 ? 'It begins at 8 PM and goes on till 2 AM.' : 'It goes on till 2 AM.'} Be there, and it makes more. If it has a room you can walk into, your guests are in it: say hello, and show whoever had too many the door.</div>` +
      btn('Go There', `ask('biz','go',${id},'Going there')`) +
      btn(e.on === 1 ? 'Call It Off' : 'End It Now', `confirm2(this, () => ask('eve','end',${id},'Ending it'), '${e.on === 1 ? 'Press again: half the money comes back' : 'Press again: everybody goes home'}')`, 'sv-outline');
  } else if (e.other) b += `<div class="line">Tonight you're busy at ${esc(e.other)}.</div><div class="note">One place a night.</div>`;
  else b += e.list.map(([k, name, cost, full, made]) => `<div class="sec">${esc(name)}</div>` + bar('Expected', fullWord(full), full / 100, full < 35 ? 'low' : '') +
      `<div class="line sum"><span>Makes about</span><b>${money(made)}</b></div><div class="note">${EVES[k]}</div>` +
      btn('Book It · ' + money(cost), `confirm2(this, () => ask('eve','book',${attrId(x.id + ':' + k)},'Booking'), 'Press again to pay')`, 'sv-outline')).join('') +
    '<div class="note">Book before 10 PM. More people come when the place has stars, when the area likes you, and on a weekend. Fewer when they had the same thing the night before.</div>';
  if (e.last) b += `<div class="sec">Last Time</div><div class="line sum"><span>${esc(e.last[0])}, ${fullWord(e.last[1]).toLowerCase()}</span><b>${e.last[2] < 0 ? '-' + money(-e.last[2]) : '+' + money(e.last[2])}</b></div>`;
  b += '<div class="sec">Every Friday and Saturday</div>' + Object.keys(EVES).map((k) => btn(EVE_NAMES[k] + (e.weekly === k ? ' · Now' : ''), `ask('eve','weekly',${attrId(x.id + ':' + k)},'Planning')`, e.weekly === k ? '' : 'sv-outline')).join('') +
    `<div class="note">${e.weekly ? 'Booked and paid at noon, by itself. Press it again to stop.' : 'The same program both nights, booked and paid at noon by itself. One place at a time.'}</div>`;
  return page('Tonight', b, x.name);
}
const goHomes = (homes) => homes.filter((x) => x.owned && !x.rented && x.name !== C.inHome);
const rvOf = (car) => car.key === C.rvKey && !car.in ? (C.homes || []).find((h) => h.rv && h.name === car.name) : null;
const homePhoto = (x) => x.rv ? '/cars/' + x.rv + '.jpg' : APP.photos + (x.lot ? 'lot' : x.id) + '.jpg';  // (the motorhome: the Journey itself)
// (v1.27) A home in numbers. Bedrooms and bathrooms where they're counted (src/homes.cpp), else its rooms.
const facts = (x) => {
  const n = (k, one, more) => `<div><b>${k}</b> ${k === 1 ? one : more}</div>`;
  return `<div class="facts${x.beds ? ' four' : ''}">` + (x.beds ? n(x.beds, 'bedroom', 'bedrooms') + n(x.baths, 'bathroom', 'bathrooms') : n(x.rooms, 'room', 'rooms')) +
    `<div><b>${x.m2}</b> m²</div><div><b>${esc(x.kind)}</b></div></div>`;
};
function homeCard(x) {
  return card({ href: '#home/' + x.id, photo: homePhoto(x), title: x.name,
    price: x.owned ? (resting(x.id) ? 'Yours · Rests during your career' : x.rented ? 'Yours · Rented, ' + money(x.rent) + ' a day' : 'Yours') : money(x.price), line: x.lot ? `Lot, ${x.lot} × ${x.lot} m · ${x.area}` : x.beds ? `${x.kind}, ${x.beds} bedroom${x.beds === 1 ? '' : 's'}, ${x.m2} m² · ${x.area}` : `${x.kind}, ${x.rooms} room${x.rooms === 1 ? '' : 's'}, ${x.m2} m² · ${x.area}` });
}
function bizCard(x) {
  return card({ href: '#place/' + x.id, photo: APP.photos + x.id + '.jpg', title: x.name,
    price: x.rests ? 'Yours · Rests during your career' : x.shut ? `Yours · Closed by the police, ${x.shut} day${x.shut === 1 ? '' : 's'}` : x.owned ? 'Yours · ' + money(x.income) + ' a day' + (x.shift ? ' · On shift' : x.run ? ' · Run under way' : x.boost ? ` · Stock ${x.stock}%` : ' · Out of stock') : money(x.price) + (x.crane ? ' · Crane\'s' : ''), line: `${x.cat} · ${x.area}` });
}
function garageCard(x) {
  return card({ href: '#gar/' + x.id, photo: APP.photos + x.id + '.jpg', title: x.name,
    price: x.owned ? (resting(x.id) ? 'Yours · Rests during your career' : `Yours · ${x.cars.length} of ${x.spaces}`) : x.home ? 'With the home' : money(x.price), line: `Garage, ${x.spaces} space${x.spaces === 1 ? '' : 's'} · ${x.area}` });
}
// Garages (2026-12-17): the house garages nothing in the game uses. Bought here; used at their door (E / D-pad right).
function garagesView(h) {
  const all = C.garages || [];
  if (h[0] === 'gar') {
    const x = all.find((y) => y.id === h[1]);
    if (!x) return page('Gone', '<div class="empty">This garage is not in the list any more.</div>');
    const id = JSON.stringify(x.id).replace(/"/g, '&quot;');
    let b = hero(APP.photos + x.id + '.jpg', x.name) +
      `<div class="facts"><div><b>${x.spaces}</b> space${x.spaces === 1 ? '' : 's'}</div><div><b>Garage</b></div></div>
       <div class="line">${esc(x.area)}, ${esc(x.region)}</div>`;
    if (x.owned) {
      b += `<div class="price">Yours · ${x.cars.length} of ${x.spaces} used</div>` +
        (x.cars.length ? '<div class="sec">Kept Here</div>' + x.cars.map((c) => `<div class="line">${esc(c)}</div>`).join('') : '') +
        btn('Go There', `ask('garages','go',${id},'Going there')`) +
        (x.home ? `<div class="note">It goes with ${esc(x.with)}: it's sold with the home, and any cars in it come back to your car list.</div>`
        : resting(x.id) ? RESTS : x.cars.length ? '<div class="note">Take your cars out before selling it.</div>'
          : btn('Sell for ' + money(x.sells), `confirm2(this, () => ask('garages','sell',${id},'Selling'))`, 'sv-destructive')) +
        btn(x.junk ? 'Make Room for Cars' : 'Bring Back the Old Things', `ask('garages','junk',${id},'Working')`, 'sv-outline') +
        `<div class="note">${x.junk ? "The last owner's things are in the way: your cars wait in the list, not in the garage." : "The last owner's things are out of the way of your cars."}</div>` +
        '<div class="note">Drive in and get out, or press E / D-pad right at its door, and your car stays there. Get in and drive off when you need it, or take it out at the door; hold E for the next one.</div>';
    } else if (x.home) {
      b += `<div class="price">Comes with ${esc(x.with)}</div>` +
        btn('See the Home', `location.hash = '#home/' + ${JSON.stringify(x.home).replace(/"/g, '&quot;')}`) +
        btn('Go There', `ask('garages','go',${id},'Going there')`, 'sv-outline') +
        '<div class="note">Built on that home\'s lot: it\'s yours when the home is.</div>';
    } else {
      b += `<div class="price">${money(x.price)}</div>` +
        btn('Buy · ' + money(x.price), `confirm2(this, () => ask('garages','buy',${id},'Buying'), 'Press again to buy')`) +
        btn('Go There', `ask('garages','go',${id},'Going there')`, 'sv-outline') +
        btn(x.map ? 'Take Off the Map' : 'Show on the Map', `ask('garages','map',${id},'Marking')`, 'sv-outline') +
        '<div class="note">Cars you leave in it are kept with their paint and parts, and stand there when you come back.</div>';
    }
    return page(x.name, b, bank());
  }
  if (h[0] === 'mygar') return page('My Garages', all.filter((x) => x.owned).map(garageCard).join('') || none('A garage keeps your cars safe between drives. Yours are listed here.'), bank());
  if (h[0] === 'garea') {
    const list = all.filter((x) => !x.owned && !x.home && (h[1] === '*' || x.region === h[1])).sort((a, b) => a.price - b.price);
    return page(h[1] === '*' ? 'All Garages' : h[1], list.map(garageCard).join(''), `${list.length} for sale, cheapest first`);
  }
  const mine = all.filter((x) => x.owned).length, sale = all.filter((x) => !x.owned && !x.home);
  const reg = groups(sale, 'region');
  page('Garages', row('#mygar', 'My Garages', mine) + row('#garea/*', 'All Garages', sale.length) +
    '<div class="sec">By Area</div>' + [...reg].map(([k, v]) => row('#garea/' + encodeURIComponent(k), k, v.length)).join(''), bank());
}
// Motels (v1.21): rooms by the night or the week. Checked in at the room's own door; here to find one, stay on or leave early.
function motelCard(x) {
  return card({ href: '#motel/' + x.id, photo: APP.photos + x.id + '.jpg', title: x.name, price: x.till ? 'Yours ' + x.till : money(x.night) + ' a night', line: `Motel room, ${x.m2} m² · ${x.area}` });
}
function motelsView(h) {
  const all = [...(C.motels || [])].sort((a, b) => !!b.till - !!a.till || a.night - b.night);
  if (h[0] !== 'motel') return page('Motels', all.map(motelCard).join('') || '<div class="empty">No motel rooms.</div>', bank());
  const x = all.find((y) => y.id === h[1]);
  if (!x) return page('Gone', '<div class="empty">This room is not in the list any more.</div>');
  const id = JSON.stringify(x.id).replace(/"/g, '&quot;');
  let b = hero(APP.photos + x.id + '.jpg', x.name) + `<div class="line">${esc(x.area)}, ${esc(x.region)}</div>`;
  if (x.till) b += `<div class="price">Yours ${esc(x.till)}</div>` + btn('Go There', `ask('homes','go',${id},'Going there')`) +
    btn('One more night · ' + money(x.night), `confirm2(this, () => ask('homes','more',${id},'Paying the front desk'), 'Press again to pay')`, 'sv-outline') +
    btn('Check out', `confirm2(this, () => ask('homes','checkout',${id},'Checking out'), 'Press again: no money back')`, 'sv-destructive');
  else b += `<div class="price">${money(x.night)} a night</div><div class="line">${money(x.week)} a week</div>` +
    '<div class="note">Check in at the room\'s door. Checkout is at 11:00.</div>' + btn('Go There', `ask('homes','go',${id},'Going there')`);
  return page(x.name, b + btn(x.map ? 'Take Off the Map' : 'Show on the Map', `ask('homes','map',${id},'Marking')`, 'sv-outline'), bank());
}
// (v1.25) A camp of your own: the gear once, then a tent, a fire and two chairs on any open ground
// Empty lots (v1.26): the open land you stand at, bought in one of three sizes and built on with Rearrange House
let LOT = 1;
function landView() {
  const l = C.land, z = l.sizes[LOT], mine = (C.homes || []).filter((x) => x.lot && x.owned);
  let b = hero(APP.photos + 'lot.jpg', 'Empty Lots') + `<div class="price">${money(z[2])}</div>` + (l.area ? `<div class="line">${esc(l.area)}, where you stand</div>` + market(l.area) : '');
  if (l.have >= l.most) b += `<div class="note">You have ${l.have} lots already: sell one first.</div>`;
  else b += btn(`Size: ${z[0]}, ${z[1]} × ${z[1]} m`, 'LOT=(LOT+1)%3;render()', 'sv-outline') +
    btn('Show Me Where', `ask('homes','land','show:${LOT}','Looking at the land')`) +
    btn('Buy · ' + money(z[2]), `confirm2(this, () => ask('homes','land','buy:${LOT}:${z[2]}','Buying'), 'Press again to buy')`) +
    '<div class="note">Stand at the edge of open, level land and look at it. Four cones mark the lot. No roads, no water, nobody\'s house.</div>';
  if (mine.length) b += '<div class="sec">Yours</div>' + mine.map(homeCard).join('');
  return page('Empty Lots', b + '<div class="sec">Building on It</div><div class="note">Walls, floors, doorframes, fences and cabins are in the Furniture app, under <b>Building</b>. They go into storage, and Rearrange House puts them up: walls click together, and pieces go up and down for a roof. For a whole house at once, look under Home Designs there. Put a bed on it, and you can sleep and wake up there.</div>', bank());
}
function lotPage(x) {
  const id = JSON.stringify(x.id).replace(/"/g, '&quot;'), here = C.inHome === x.name;
  return page(x.name, hero(homePhoto(x), x.name) +
    `<div class="facts"><div><b>${x.lot} × ${x.lot}</b> m</div><div><b>${x.m2}</b> m²</div><div><b>Lot</b></div></div><div class="line">${esc(x.area)}, ${esc(x.region)}</div>` +
    '<div class="price">Yours</div>' + market(x.area) + (x.bills ? `<div class="line">Bills: ${money(x.bills)} a day</div>` : '') +
    (here ? '<div class="note">You\'re on it. Rearrange House builds on it: put up a whole house at once under Home Designs, or buy walls and floors in the Furniture app and build your own.</div>' : btn('Go There', `ask('homes','enter',${id},'Going there')`)) +
    forSalePart(x) +
    btn('Sell for ' + money(x.sells || 0), `confirm2(this, () => ask('homes','sell',${id},'Selling'))`, 'sv-destructive') +
    '<div class="note">Everything you built on it is sold with it, for half of what it cost. To keep something, put it in storage and place it in another home.</div>', bank());
}
// Who wants to rent a home of yours, and who does (v1.26)
const whoLine = (t) => `<div class="line"><b>${esc(t.n)}</b>, ${t.age} · ${esc(t.job)}</div>`;
const whoSays = (t) => `<div class="note">The last landlord: “${esc(t.says)}”</div>`;
function wantIt(x, id) {
  const asked = x.asks ? x.asks[x.ask] : x.rent;
  return '<div class="sec">They\'d Like to Live Here</div>' + x.apps.map((t, k) => whoLine(t) + whoSays(t) +
    btn(`Choose ${esc(t.n.split(' ')[0])} · ${money(Math.floor(asked * t.offer / 1000) * 10)} a day`, `confirm2(this, () => ask('homes','tenant:${k}',${id},'Handing over the keys'), 'Press again: they move in')`, 'sv-outline')).join('') +
    btn('Ask Around Again', `ask('homes','rent',${id},'Asking around')`, 'sv-outline');
}
function livesThere(x, id) {
  const t = x.ten;
  const w = t.want;  // (v1.30) what they ask you for
  return whoLine(t) + `<div class="line">Mood: ${esc(t.feels)}</div>` + (t.lease ? `<div class="line">Long lease: ${days(t.lease)} to go</div>` : '') + (t.half ? `<div class="line">Half the rent for ${days(t.half)}</div>` : '') +
    (w ? said(w[1], `“${w[0]}”`) + btn('Say Yes', `ask('homes','wantyes',${id},'Answering')`) + `<div class="note">${esc(w[2])}.</div>` + btn('Say No', `ask('homes','wantno',${id},'Answering')`, 'sv-outline') + `<div class="note">${esc(w[3])}. They wait ${days(w[4])} for an answer.</div>` : '') + (t.broke
    ? `<div class="note"><b>${esc(t.broke)}</b><br>Every night it stays broken costs you their patience.</div>` +
      btn('Go and Fix It Yourself', `ask('homes','enter',${id},'Going there')`) + btn('Send Somebody · ' + money(t.cost), `confirm2(this, () => ask('homes','send',${id},'Sending somebody'), 'Press again to pay')`, 'sv-outline')
    : '');
}
function campView() {
  const c = C.camp;
  let b = hero(APP.photos + 'camp.jpg', 'Camping');
  if (!c.gear) b += `<div class="price">${money(c.price)}</div>` + btn('Buy the Gear · ' + money(c.price), `confirm2(this, () => ask('homes','camp','buy','Buying'), 'Press again to buy')`) +
    '<div class="note">A tent, a fire bowl, two chairs, a cooler and a lantern. Yours for good.</div>';
  else if (c.up) b += `<div class="price">${c.near ? 'Near ' + esc(c.near) : 'Standing'}</div>` + btn('Pack It Up', `ask('homes','camp','pack','Packing up')`, 'sv-outline') +
    '<div class="note">It stays where it is until you pack it up, and it\'s on your map.</div>';
  else b += '<div class="price">Ready to Go</div>' + btn('Set Up Camp Here', `ask('homes','camp','up','Setting up camp')`) +
    '<div class="note">Stand on open, level ground, away from roads and houses, and look at where you want it.</div>';
  return page('Camping', b + '<div class="sec">At the Camp</div><div class="note">Sleep in the tent till morning. Light the fire and cook on it. Get a drink from the cooler. Sit down by the fire. A boat of yours with room on deck is good for a night too.</div>', bank());
}
// Add-ons (v1.26): folders in ViceLiving\\addons, each with a switch. What couldn't be read is said in plain words.
const ADD_HAS = { pieces: ['piece of furniture', 'pieces of furniture'], clothes: ['piece of clothing', 'pieces of clothing'], outfits: ['outfit', 'outfits'], designs: ['home design', 'home designs'],
  places: ['business', 'businesses'], cars: ['car', 'cars'] };
const addHas = (x) => x.has.filter((k) => ADD_HAS[k[0]] && k[1] > 0).map((k) => k[1] + ' ' + ADD_HAS[k[0]][k[1] === 1 ? 0 : 1]);
const ADD_IDEAS = ['My Finds', 'Street Finds', 'Beach Stuff', 'Neon Nights', 'Swamp Life', 'Old Money'], ADD_KINDS = ['Shops', 'Restaurants & Bars', 'Services', 'Clubs & Venues', 'Hotels & Motels', 'Gas Stations'];
const LOOK_IDEAS = ['Night Out', 'Beach Day', 'Work', 'Lazy Sunday', 'Date Night', 'Low Profile'], PLACE_IDEAS = ['Corner Shop', 'Night Owl', 'Sunset Bar', 'Lucky Star', 'Big Sal', 'The Dock'];
let MAKING = '';  // the add-on that's being made

// ---- Search and favorites (v1.28), in every app that sells something ----
// Favorites are kept by the phone itself, for all your saves: a list of what you like, nothing the game needs.
const FAVS = (() => { try { const l = JSON.parse(localStorage.getItem('vl-favorites') || '[]'); return new Set(Array.isArray(l) ? l.filter((x) => typeof x === 'string').slice(0, 600) : []); } catch (e) { return new Set(); } })();
const favLabel = (key) => (FAVS.has(key) ? '\u2665 In Your Favorites' : '\u2661 Add to Favorites');
const heart = (key) => btn(favLabel(key), `favor(${attrId(key)}, this)`, 'sv-outline');
function favor(key, el) {
  if (FAVS.has(key)) FAVS.delete(key); else FAVS.add(key);
  try { localStorage.setItem('vl-favorites', JSON.stringify([...FAVS])); } catch (e) { /* for this time then */ }
  el.textContent = favLabel(key);
  toast(FAVS.has(key) ? 'In your favorites' : 'Out of your favorites');
}
const favsOf = (kind, list, id) => list.filter((x) => FAVS.has(kind + ':' + id(x)));
const findRows = (kind, n) => row('#find', 'Search', '') + (n ? row('#favs', 'Favorites', n) : '');
const FIND = {};  // what was typed last, per app
const plain = (s) => String(s).toLowerCase().normalize('NFD').replace(/[\u0300-\u036f]/g, '');
// HAY(x): the words a thing is found by. The names in your language count too.
function found(list, hay, text) {
  const words = plain(text).split(/[^\p{L}\p{N}]+/u).filter(Boolean);
  if (!words.length) return [];
  return list.map((x) => {
    const own = hay(x), t = plain(own.concat(LANG.code ? own.map((s) => langText(String(s))) : []).join(' ')), first = plain(own[0]);
    return words.every((w) => t.includes(w)) ? [first.startsWith(words[0]) ? 0 : words.every((w) => first.includes(w)) ? 1 : 2, x] : null;
  }).filter(Boolean).sort((a, b) => a[0] - b[0]).map((x) => x[1]);
}
let findNow = null;
function findPage(kind, hint, show, sub) {  // SHOW(text): [how many, what it looks like]
  findNow = (t) => {
    FIND[kind] = t.slice(0, 24);
    const [n, html] = show(FIND[kind]);
    if ($('#find-type').value !== FIND[kind]) $('#find-type').value = FIND[kind];
    $('#find-out').innerHTML = !FIND[kind].trim() ? `<div class="note">${hint}</div>` : `<div class="sec">${n === 1 ? '1 found' : n + ' found'}</div>` + (html || '<div class="empty">Nothing by that name. Try a shorter word.</div>');
  };
  page('Search', '<input id="find-type" maxlength="24" placeholder="Type here (keyboard)" style="width:100%;font-size:18px;padding:8px;margin-bottom:8px" oninput="findNow(this.value)">' +
    '<div class="keys">' + 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'.split('').map((c) => `<button class="sv-outline" style="padding:8px 0;font-size:18px" onclick="findNow(FIND['${kind}'] + '${c.toLowerCase()}')">${c}</button>`).join('') +
    `<button class="sv-outline" style="padding:8px 0;font-size:14px" onclick="findNow(FIND['${kind}'] + ' ')">Space</button>` +
    `<button class="sv-outline" style="padding:8px 0;font-size:14px" onclick="findNow(FIND['${kind}'].slice(0, -1))">\u232b</button></div><div id="find-out"></div>`, sub);
  findNow(FIND[kind] || '');
}
// What you like, on one page, with what all of it costs
const favPage = (n, html, sum, sub) => page('Favorites', n ? (sum > 0 ? `<div class="price">${money(sum)} for all of them</div>` : '') + html : none('What you mark with a heart is listed here.'), sub);

// What the mod may change around you (v1.28): config.ini, from the phone
function serverView() {
  const K = C.config, by = (x) => K.locked ? `<div class="line sum"><b>${esc(x[1])}</b><span>${x[3] ? 'On' : 'Off'}</span></div>` : btn(`${x[1]}: ${x[3] ? 'On' : 'Off'}`, `ask('config','${x[0]}','x','Changing')`, 'sv-outline');
  return page('Playing on a Server', (K.locked ? '<div class="note">These are set by the server you play on.</div>' : btn('Server Mode: ' + (K.server ? 'On' : 'Off'), "ask('config','server_mode','x','Changing')")) +
    '<div class="note">Server Mode leaves the world around you alone: the clock, the police, the people on the street. Each has a switch of its own, and Server Mode remembers its own set.</div>' +
    '<div class="sec">' + (K.server ? 'On a Server' : 'On Your Own') + '</div>' + K.list.map((x) => by(x) + `<div class="note">${esc(x[2])}</div>`).join('') +
    '<div class="note">All of this is in config.ini in the ViceLiving folder too, with an explanation above every line.</div>');
}
// Whole parts of the mod, for when another mod does one of them (v1.30)
function partsView() {
  const K = C.config, on = (x) => (x[3] ? 'On' : 'Off') + (x[3] === x[4] ? '' : ' From the Next Start');
  return page('Parts of the Mod', '<div class="note">For when another mod does one of these. Switched off, it is gone from the next start of the game: no prompts, nothing on the map, no app. What you own of it is kept and comes back with it.</div>' +
    K.parts.map((x) => (K.locked ? `<div class="line sum"><b>${esc(x[1])}</b><span>${on(x)}</span></div>` : btn(`${x[1]}: ${on(x)}`, `ask('config','${x[0]}','x','Changing')`, 'sv-outline')) + `<div class="note">${esc(x[2])}</div>`).join(''));
}
// Who draws these pages (v1.30): the phone program beside the game, or the game itself (link\\pages.cpp)
const DRAWS = { auto: 'Automatic', yes: 'Always the Game', no: 'Always the Phone Program', small: 'Always the Game' };
function drawsView() {
  return page("The Phone's Pages", `<div class="price">${window.vlSimple ? 'Drawn by the Game' : 'Drawn by the Phone Program'}</div>` +
    (C.config.locked ? '' : btn('Who Draws Them: ' + DRAWS[C.config.simple], `ask('config','simple','x','Changing')`)) +
    '<div class="note">It counts from the next app you open.</div><div class="note">The game can draw them without a program beside it. That takes less memory, and it is quicker on many PCs. Homes other players shared can only be fetched by the phone program.</div>' +
    '<div class="note">Automatic: the phone program, and the game where that can\'t run or is slow.</div>' +
    (C.config.slow && C.config.simple === 'auto' ? (C.config.slow === 2 ? '<div class="note">It couldn\'t show them on this PC, so the game draws them now.</div>' : '<div class="note">It was slow on this PC, so the game draws them now.</div>') : ''));
}
// Real Estate's switches, on a page of their own (v1.27; they had grown to ten rows under the towns)
function settingsView(homes) {
  const sec = (name, rows) => rows ? `<div class="sec">${name}</div>` + rows : '';
  const flip = (label, act, doing) => btn(label, `ask('homes','${act}','','${doing || 'Changing'}')`, 'sv-outline');
  const lives = homes.some((x) => x.owned) || (C.motels || []).some((x) => x.till), P = C.prompts;
  page('Settings',
    (C.langs ? row('#language', 'Language', C.lang ? 'Language / English' : C.langRow || 'English') : flip('Language: ' + (C.langRow || 'English'), 'lang')) +
    (C.bring ? row('#bring', 'Bring My Things Over', bringWhat()) : '') +
    (C.config ? row('#server', 'Playing on a Server', C.config.server ? 'Server Mode on' : 'No') : '') +
    (C.config && C.config.parts ? row('#modparts', 'Parts of the Mod', C.config.parts.some((x) => !x[3]) ? C.config.parts.filter((x) => !x[3]).length + ' off' : 'All on') : '') +
    (C.config && C.config.simple ? row('#draws', "The Phone's Pages", window.vlSimple ? 'Drawn by the Game' : '') : '') +
    (C.config && C.config.mouse !== undefined && !C.config.locked ? btn(C.config.mouse ? 'Mouse in the Apps: On' : 'Mouse in the Apps: Off', `ask('config','mouse','x','Changing')`, 'sv-outline') +
      `<div class="note">${window.vlSimple ? 'It counts from the next app you open.' : "For when the game draws the pages: see The Phone's Pages."}</div>` : '') +
    (C.world && C.world.can ? row('#world', 'This Save', C.world.own ? 'Has its own homes' : 'Shares its homes') : '') +
    sec('Button Prompts', P ? flip('Button Prompts: ' + ['Like the Game', 'Like the Game, With Names', 'In a Bar'][P.style], 'prompts') +
      (P.style < 2 ? flip('Prompts Fade Away: ' + (P.fade ? 'On' : 'Off'), 'promptfade') +
        '<div class="note">E, or D-pad right: the first thing on offer. R, or X: the second. Holding E still does the second, too.</div>' : '') : '') +
    sec('At Home', (lives ? flip(`Alarm Clock: ${String(C.wake || 7).padStart(2, '0')}:00`, 'alarm', 'Setting the alarm') +
      flip('Sleep In: ' + (C.sleepIn || 'What You Have On'), 'sleepwear', 'Choosing what to sleep in') : '') +
      flip(C.knocks === false ? 'Visits From Neighbors: Off' : 'Visits From Neighbors: On', 'neighbours') +
      flip(C.voices === false ? 'Voices at Home: Off' : 'Voices at Home: On', 'voices') +
      (C.us !== null && C.us !== undefined ? flip(C.us ? 'Feelings: On' : 'Feelings: Off', 'feelings') : '') +
      flip(C.seats === false ? 'Sit Down Away From Home: Off' : 'Sit Down Away From Home: On', 'worldseats')) +
    (C.sky && C.sky.on ? sec('Outside', flip('Storms, Showers and Fog: ' + ['Never', 'Now and Then', 'Often'][C.sky.often], 'weather') + '<div class="note">Rain keeps buyers off your corner, and covers the noise you make in other people\'s houses.</div>') : '') +
    sec('Homes For Sale', flip(C.saleMap ? 'Take Homes For Sale Off the Map' : 'Show All Homes For Sale on the Map', 'salemap', 'Marking') +
      flip(C.fixers ? 'No Fixer-Uppers, Please' : 'Offer Fixer-Uppers Too', 'fixers', 'Changing the listings')), 'Real Estate');
}
// ---- a new game folder that has nothing yet, and a copy from the old one (v1.28, issue #49) ----
function bringWhat() {
  const b = C.bring, of = (n, one, many) => n ? n === 1 ? '1 ' + one : n + ' ' + many : '';
  return [of(b.homes, 'home', 'homes'), of(b.cars, 'car', 'cars'), of(b.places, 'business', 'businesses')].filter(Boolean).join(' \u00b7 ');
}
function bringView() {
  if (!C.bring) return page('Bring My Things Over', '<div class="card">Everything is here already.</div>', 'Real Estate');
  page('Bring My Things Over', `<div class="card">You own nothing in this game folder yet, and there\u2019s a copy of what you had.</div><div class="price">${esc(bringWhat())}</div>` + `<div class="note">From the folder ${esc(C.bring.from)}, copied on ${esc(C.bring.day)}.</div>` +
    btn('Bring It All Over', `confirm2(this, () => ask('homes','bring','','Bringing it over'), 'Press again: takes a few seconds')`) +
    '<div class="note">Homes, cars, businesses, furniture, clothes and settings. The copy stays where it is.</div>', 'Real Estate');
}
// ---- one save's own homes, cars and businesses (v1.27, issue #47) ----
function worldView() {
  const w = C.world, press = (arg, text, label) => btn(label, `confirm2(this, () => ask('world','${arg.split(':')[0]}','${arg.split(':')[1] || ''}','${text}'), 'Press again to change it')`, 'sv-outline');
  if (w.own) return page('This Save', '<div class="card">This save has homes, cars, businesses and clothes of its own. Your other saves don\u2019t see them.</div>' +
    press('shared', 'Changing', 'Share With My Other Saves') +
    '<div class="note">This save then has what your other saves have. What it owns now is kept, and you can come back to it here. Save your game afterwards, or it stays as it was.</div>', 'Real Estate');
  page('This Save', '<div class="card">All your saves share the same homes, cars, businesses and clothes. This one can have its own.</div>' +
    (w.back ? press('own:back', 'Changing', 'Back to What This Save Had') : '') +
    press('own:new', 'Changing', 'Start With Nothing') + press('own:copy', 'Changing', 'Start With a Copy of Everything') +
    '<div class="note">Your money is in the save already. Your other saves keep what they have. Save your game afterwards, or it stays as it was.</div>', 'Real Estate');
}
// (v1.27) Each language by its own name, one tap; and once, the one of your Windows' region, when Windows itself is in English (#48).
const speak = (code, label, cls) => { const go = `ask('homes','lang','${code}','${label.replace(/['"\\<>&]/g, '')}')`; return btn(label, code === 'en' || code === 'auto' ? go : `confirm2(this, () => ${go}, '${label.replace(/['"\\<>&]/g, '')} / Press again')`, cls); };  // (1.28, issue 50: a stray key had made it Arabic)
function languageView() {
  const on = (c) => C.langIs === c;
  page('Language', [['auto', 'Automatic'], ['en', 'English'], ...C.langs].map(([c, name]) => speak(c, name, on(c) ? '' : 'sv-outline')).join('') +
    '<div class="note">Automatic is the language of your Windows.</div>', C.langRow || '');
}
function langOffer() {
  const x = C.langAsk && (C.langs || []).find((l) => l[0] === C.langAsk);
  return x ? speak(x[0], x[1], '') + speak('en', 'Stay in English', 'sv-outline') : '';
}
function addonsView(h) {
  const all = C.addons || [];
  if (h[1] === '+') return namePage('addon:', ADD_IDEAS, 'You can change its name, your name and what it\'s about later in its file addon.txt.');
  if (h[1] && h[2]) {  // #addons/FOLDER/design|outfit|place[/KIND]
    const f = h[1], x = all.find((y) => y.f === f), at = '#addons/' + enc(f) + '/place/';
    if (!x) return page('Gone', '<div class="empty">This add-on is not in the folder any more.</div>');
    if (h[2] === 'place' && !h[3]) return page('What Is It?', ADD_KINDS.map((k) => row(at + enc(k), k)).join('') + '<div class="note">It goes on sale where you stand: outside, in front of its door.</div>');
    return namePage('add:' + [h[2], enc(f), enc(h[3] || '')].join(':'), h[2] === 'design' ? DESIGN_IDEAS : h[2] === 'outfit' ? LOOK_IDEAS : PLACE_IDEAS, '');
  }
  if (h[1]) {
    const x = all.find((y) => y.f === h[1]);
    if (x) MAKING = '';
    if (!x && MAKING === h[1]) return page(MAKING, '<div class="empty">Making it…</div>');
    if (!x) return page('Gone', '<div class="empty">This add-on is not in the folder any more.</div>');
    const has = addHas(x), zip = /\.zip$/i.test(x.f);
    return page(x.n, `<div class="price">${zip ? 'Not Ready' : x.on ? 'Switched On' : 'Switched Off'}</div>` + (x.by ? `<div class="line">by ${esc(x.by)}</div>` : '') + (x.v ? `<div class="line">Version ${esc(x.v)}</div>` : '') +
      (x.t ? `<div class="note">${esc(x.t)}</div>` : '') +
      (!zip && x.on !== x.now && !(x.on && x.bad.length) ? `<div class="note"><b>${x.on ? 'It comes in the next time you start the game.' : 'It\'s off the next time you start the game.'}</b></div>` : '') +
      (has.length ? '<div class="sec">What It Adds</div>' + has.map((t) => `<div class="line">${esc(t)}</div>`).join('') : '') +
      (x.mine && x.now ? '<div class="sec">Put Something In</div>' + btn('Pick Things in the World', `ask('addons','pick',${attrId(x.f)},'Getting ready')`) +
        (C.inHome ? row('#addons/' + enc(x.f) + '/design', 'This Home, As It Is') : '') + row('#addons/' + enc(x.f) + '/outfit', 'What You Wear') + row('#addons/' + enc(x.f) + '/place', 'A Business Where You Stand') +
        `<div class="note">To share it, zip its folder: ViceLiving, addons, ${esc(x.f)}.</div>` : '') +
      (x.bad.length ? '<div class="sec">Left Out</div>' + x.bad.map((t) => `<div class="note">${esc(t)}</div>`).join('') : '') +
      (zip ? '' : btn(x.on ? 'Switch Off' : 'Switch On', `ask('addons','switch',${attrId(x.f)},'Changing')`, 'sv-outline')) +
      (zip ? '' : '<div class="note">What you bought from an add-on stays yours without it: furniture where it stands, and your businesses go on earning.</div>'));
  }
  return page('Add-ons', (all.map((x) => row('#addons/' + enc(x.f), x.n, /\.zip$/i.test(x.f) ? 'Not Ready' : x.bad.length && !x.now ? 'Look at It' : x.on ? 'Switched On' : 'Switched Off')).join('') || '<div class="empty">None yet</div>') +
    '<div class="sec">Getting One</div><div class="note">Put its folder into the "addons" folder of ViceLiving, next to your mods, and start the game again. An add-on is lists and pictures, never a program.</div>' +
    '<div class="sec">Making One</div>' + row('#addons/+', 'Make an Add-on') + '<div class="note">Here: things you find in the world, home designs, outfits and businesses. Clothes with your own pictures and cars too: MAKE-YOUR-OWN-ADDON.md in the download shows how.</div>', all.length ? `${all.filter((x) => x.now).length} in this game` : '');
}
const VIEWS = {
  realestate(h) {
    const homes = C.homes || [];
    if (h[0] === 'addons') return addonsView(h);
    if (h[0] === 'motel' || h[0] === 'motels') return motelsView(h);
    if (h[0] === 'camp' && C.camp) return campView();
    if (h[0] === 'lots' && C.land) return landView();
    if (['garages', 'gar', 'mygar', 'garea'].includes(h[0])) return garagesView(h);
    if (h[0] === 'name' || h[0] === 'names') return namesView(h);
    if (h[0] === 'books') return booksView(h);
    if (h[0] === 'world' && C.world) return worldView();
    if (h[0] === 'bring') return bringView();
    if (h[0] === 'homeplan') {  // (v1.26) drawn from the home's rooms as they are in the game (tools/room-viewer)
      const x = homes.find((y) => y.id === h[1]);
      if (x && x.plan) return page('Floor Plan', `<img class="plan" src="${APP.photos}plan-${esc(x.plan)}.png" onerror="this.remove()">` +
        facts(x) +
        '<div class="note">The rooms as they really are, with the furniture that comes with them. The green arrow is the front door, orange lines are doors, blue is water. The top floor is drawn first.</div>', x.name);
    }
    if (h[0] === 'us') return usView();
    if (h[0] === 'cards') return cardsOpen(h[1]);
    if (h[0] === 'homeland') {  // (v1.28) its land from straight above
      const x = homes.find((y) => y.id === h[1]);
      if (x && x.above) return page('The Land', `<img class="plan" src="${APP.photos}${esc(x.id)}-above.jpg" onerror="this.remove()">` + facts(x) +
        `<div class="note">The front door is at the bottom. Once it's yours, Rearrange House works out here as well, up to ${x.above} m from the walls.</div>`, x.name);
    }
    if (['looks', 'homelook', 'parts', 'part', 'partone'].includes(h[0])) return insideView(h, homes.find((y) => y.id === h[1]));
    if (h[0] === 'home') {
      const x = homes.find((y) => y.id === h[1]);
      if (!x) return page('Gone', '<div class="empty">This home is not in the list any more.</div>');
      if (x.lot) return lotPage(x);
      const id = JSON.stringify(x.id).replace(/"/g, '&quot;'), n = esc(x.name).replace(/'/g, '');
      let b = hero(homePhoto(x), x.name) +
        facts(x) +
        `<div class="line">${esc(x.area)}${x.rv ? '' : ', ' + esc(x.region)}</div>`;
      if (x.plan) b += `<a class="line" href="#homeplan/${encodeURIComponent(x.id)}">Floor plan ›</a>`;
      if (x.above) b += `<a class="line" href="#homeland/${encodeURIComponent(x.id)}">The land from above ›</a>`;
      const gar = (C.garages || []).filter((g) => g.home === x.id);
      if (gar.length) b += gar.map((g) => `<a class="line" href="#gar/${encodeURIComponent(g.id)}">With a ${g.spaces}-car garage${g.owned && g.cars.length ? ` · ${g.cars.length} parked` : ''} ›</a>`).join('');
      if (x.owned && resting(x.id)) {
        b += '<div class="price">Yours</div>' + RESTS + (x.rented ? '' : (C.inHome === x.name ? '' : btn('Go Home', `ask('homes','enter',${id},'Going home')`)) + btn('Go Outside', `ask('homes','go',${id},'Going outside')`, C.inHome === x.name ? '' : 'sv-outline'));
      } else if (x.owned) {
        b += `<div class="price">Yours${x.repair < 100 ? ` · ${x.repair}% repaired` : ''}${x.rented ? ' · Rented out' : ''}</div>` + (x.rv ? '<div class="note">Park it, get out and go in at its side door. What you put in it comes along.</div>' : market(x.area) + nameLine(x.area)) + owesLine('home', x) +
          (eco().mode && !x.story && !x.rv && x.repair >= 100 ? `<div class="line">${x.extra ? `Furnished: ${money(x.extra)} a day more rent` : 'Furniture you put in it raises the rent'}</div>` : '');
        if (x.gas) b += '<div class="note"><b>Full of poison gas:</b> this is the game\'s Fumigation House, and it was a mistake to sell it. Sell it and you get back all you paid.</div>';
        if (x.rented) {  // renting out (v1.13): tenants live there, so no going in
          b += (x.empty ? `<div class="note">Empty: no tenants for ${days(x.empty)} yet. A lower rent finds them sooner.</div>`
                        : (x.ten ? livesThere(x, id) : '') + `<div class="note">Tenants pay ${money(x.rent)} every in-game day, at midnight.</div>`) + (x.apps ? wantIt(x, id) : '') +
            btn('Go Outside', `ask('homes','go',${id},'Going outside')`) +
            (x.asks ? [0, 1, 2].filter((k) => k !== x.ask).map((k) => btn(`Ask ${['low', 'normal', 'high'][k]} rent · ${money(x.ten ? Math.floor(x.asks[k] * x.ten.offer / 1000) * 10 : x.asks[k])} a day${[' · they stay longest', '', ' · they leave sooner'][k]}`, `ask('homes','ask${k}',${id},'Setting the rent')`, 'sv-outline')).join('') : '') +
            btn('Stop renting it out', `confirm2(this, () => ask('homes','unrent',${id},'Asking the tenants to leave'), 'Press again: the tenants move out')`, 'sv-outline');
        } else {
          if (x.bills) b += `<div class="line">Bills: ${money(x.bills)} a day</div>`;
          b += (C.inHome === x.name ? '' : btn('Go Home', `ask('homes','enter',${id},'Going home')`)) + btn(x.rv && C.inHome !== x.name ? 'Go to It' : 'Go Outside', `ask('homes','go',${id},'Going outside')`, C.inHome === x.name ? '' : 'sv-outline');
          if (!x.story && !x.rv && x.repair >= 100) b += C.partyAt === x.id ? btn('Send everyone home', `ask('homes','partyend',${id},'Calling it a night')`, 'sv-outline')
            : C.partyEnding === x.id ? '<div class="note">Everyone\'s on their way out</div>'
            : btn('Throw a party · $250', `confirm2(this, () => ask('homes','party',${id},'Calling your friends'), 'Press again to pay')`, 'sv-outline');
          if (!x.story && !x.rv && x.repair >= 100) b += row('#cards/' + encodeURIComponent(x.id), 'Card Night', '');
          if (!x.story && x.repair >= 100) b += C.liveAt === x.id
            ? `<div class="line">${esc(C.liveName)} lives here${C.liveNow ? ` · ${esc(C.liveNow)}` : ''}</div>` + (C.us ? row('#us', `You and ${C.liveName}`, C.us.date ? C.us.date.state === 'asked' ? 'A question for you' : 'Plans' : C.us.word) : '') +
              btn('Meet Up at Home', `ask('homes','meetup',${id},'Texting ${esc(C.liveName)}')`, 'sv-outline') +
              btn(`Ask ${esc(C.liveName)} to move out`, `confirm2(this, () => ask('homes','liveout',${id},'Packing up'), 'Press again: they move out')`, 'sv-outline')
            : btn(`Ask ${esc(C.liveName || 'your partner')} to move in`, `ask('homes','livein',${id},'Asking them')`, 'sv-outline');
          if (x.apps) b += wantIt(x, id);
          if (!x.story && !x.rv && eco().mode && eco().choose) b += x.apps ? '' : btn('Rent it out · ' + money(x.rent) + ' a day', `ask('homes','rent',${id},'Asking around')`, 'sv-outline');
          else if (!x.story && !x.rv) b += btn('Rent it out · ' + money(x.rent) + ' a day', `confirm2(this, () => ask('homes','rent',${id},'Finding tenants'), 'Press again: no going in while rented')`, 'sv-outline');
        }
        if (x.wear && !x.rented) {  // (v1.27) another look for the whole home, or only its floors and walls
          const l = (C.interiors || {})[x.wear.of] || { l: [], p: [] }, on = l.l.find((k) => k[0] === x.wear.look);
          if (l.l.length) b += row('#looks/' + encodeURIComponent(x.id), 'New Look', on ? on[1] : l.l.length);
          if (l.p.length) b += row('#parts/' + encodeURIComponent(x.id), 'Floors and Walls', Object.keys(x.wear.parts).length || '');
        }
        if (x.unf && !x.rented) b += btn('Buy Its Old Furniture Back · ' + money(x.unf), `confirm2(this, () => ask('homes','refurnish',${id},'Bringing it back'), 'Press again to buy')`, 'sv-outline');  // v1.25
        if (x.odd) b += btn(x.odd === 3 ? 'Let Them Come Back' : 'Call a Priest', `ask('homes','priest',${id},'Calling')`, 'sv-outline') + `<div class="note">${x.odd === 3 ? 'It\'s quiet at night.' : 'Whatever it is, it comes between ten at night and five in the morning. A priest makes it stop.'}</div>`;  // (v1.28) haunt.cpp
        b += x.rv ? '<div class="note">It\'s yours as long as you have it: sell it in Cars, under My Garage. Your things wait for the next one.</div>' : forSalePart(x) + btn('Sell for ' + money(x.sells || 0), `confirm2(this, () => ask('homes','sell',${id},'Selling'))`, 'sv-destructive');
      } else {
        const e = EMPTY ? x.e : null, act = (a) => a + (e ? 'empty' : '');  // (v1.25) with the last owner's furniture, or without
        b += `<div class="price">${money(e ? e[0] : x.price)}</div>` + (x.odd ? '<div class="note">Sold as seen. No questions, please. The last four owners moved out at night.</div>' : market(x.area) + nameLine(x.area)) + (e ? '<div class="note">The last owner takes the furniture along: 10% less, and rooms to fill your way. Kitchen, bathroom and lights stay.</div>' : '') + (x.bare ? '<div class="note">Unfurnished: a building site inside, with no bed, seat or kitchen. Bring your own from Furniture.</div>' : '') + (x.bills ? `<div class="line">Bills: ${money(x.bills)} a day · Rents for ${money(e ? e[4] : x.rent)}</div>` : '') +
          wordLine(x.id) + btn((e ? 'Buy Empty · ' : 'Buy · ') + money(e ? e[0] : x.price), `confirm2(this, () => ask('homes','${act('buy')}',${id},'Buying'), 'Press again to buy')`) +
          (x.e ? btn(e ? 'Furniture: None, 10% Less' : 'Furniture: Included', 'EMPTY=!EMPTY;render()', 'sv-outline') : '') +
          (x.odd ? '' : loanBtn('homes', act('loan'), e ? { ...x, down: e[1], daily: e[2] } : x, id)) +
          (x.fixer ? btn('Buy as a fixer-upper · ' + money(e ? e[3] : x.fixer), `confirm2(this, () => ask('homes','${act('fixer')}',${id},'Buying'), 'Press again to buy')`, 'sv-outline') : '') +
          btn('Look Inside', `ask('homes','look',${id},'Going inside')`, 'sv-outline') +
          btn('Go There', `ask('homes','go',${id},'Going there')`, 'sv-outline') +
          btn(x.map ? 'Take Off the Map' : 'Show on the Map', `ask('homes','map',${id},'Marking')`, 'sv-outline');
      }
      if (!x.owned && !x.story) b += heart('home:' + x.id);
      return page(x.name, b, bank());
    }
    if (h[0] === 'warp') return page('Go Home', goHomes(homes).map((x) => btn(x.name, `ask('homes','enter',${attrId(x.id)},'Going home')`, 'sv-outline')).join('') +
      '<div class="note">Put the phone away, and you\'re there.</div>', '');
    if (h[0] === 'auction') return auOpen();
    if (h[0] === 'market') return marketView(homes.find((x) => x.id === h[1]));
    if (h[0] === 'you') return youView();
    if (h[0] === 'find') return findPage('home', 'A name, a town or a region: "trailer", "keys", "mansion".', (t) => { const l = found(homes.filter((x) => !x.lot), (x) => [x.name, x.area, x.region], t); return [l.length, l.slice(0, 40).map(homeCard).join('')]; }, bank());
    if (h[0] === 'favs') { const l = favsOf('home', homes, (x) => x.id); return favPage(l.length, l.map(homeCard).join(''), l.reduce((s, x) => s + (x.owned ? 0 : x.price), 0), bank()); }
    if (h[0] === 'settings') return settingsView(homes);
    if (h[0] === 'server' && C.config) return serverView();
    if (h[0] === 'draws' && C.config && C.config.simple) return drawsView();
    if (h[0] === 'modparts' && C.config && C.config.parts) return partsView();
    if (h[0] === 'language' && C.langs) return languageView();
    if (h[0] === 'mine') return page('My Homes', homes.filter((x) => x.owned).map(homeCard).join('') || none('Homes you buy are listed here: go in, repair, furnish, rent out or sell.'), bank());
    if (h[0] === 'area') {
      const list = homes.filter((x) => !x.owned && (h[1] === '*' || x.region === h[1])).sort((a, b) => a.price - b.price);
      return page(h[1] === '*' ? 'All Listings' : h[1], list.map(homeCard).join(''), `${list.length} for sale, cheapest first`);
    }
    const mine = homes.filter((x) => x.owned).length;
    const reg = groups(homes.filter((x) => !x.owned), 'region');
    const go = goHomes(homes);
    let b = langOffer() + offerCards() + wordCard('home') + (C.bring ? row('#bring', 'Bring My Things Over', bringWhat()) : '') + row('#mine', 'My Homes', mine) + row('#you', 'Needs and Skills', !C.needs ? 'Off' : (C.feel || '').split('. ')[0]) + (go.length > 1 ? row('#warp', 'Go Home', go.length) : go.length ? btn('Go Home', `ask('homes','enter',${attrId(go[0].id)},'Going home')`, 'sv-outline') : '') +
      findRows('home', favsOf('home', homes, (x) => x.id).length) + row('#area/*', 'All Listings', homes.length - mine) +
      row('#garages', 'Garages', (C.garages || []).filter((g) => !g.owned && !g.home).length) + auRow() +
      ((C.motels || []).length ? row('#motels', 'Motels', C.motels.some((x) => x.till) ? 'Staying' : C.motels.length) : '') +
      (C.land ? row('#lots', 'Empty Lots', C.land.have ? `${C.land.have} of ${C.land.most}` : 'New') : '') +
      (C.camp ? row('#camp', 'Camping', C.camp.up ? 'Your camp stands' : C.camp.gear ? 'Ready to go' : '') : '') + booksRow() +
      (C.addons ? row('#addons', 'Add-ons', C.addons.length ? C.addons.filter((x) => x.now).length + ' on' : 'New') : '') +
      '<div class="note">Cars, Furniture, Businesses, Rearrange House, Boutique, Pets, Career and Underworld have their own apps. Not on the home screen? Press Down past its last row, or open Next Page.</div>';
    b += '<div class="sec">By Area</div>' + [...reg].map(([k, v]) => row('#area/' + encodeURIComponent(k), k, v.length)).join('');
    b += row('#settings', 'Settings', C.lang ? 'Settings / Language' : C.langRow || '');  // (1.28: the way back stays in English)
    page('Real Estate', b, bank());
  },

  // ---- Cars ----
  cars(h) {
    const dealer = C.dealer || [], mine = C.cars || [];
    const photo = (key) => APP.photos + key + '.jpg';
    if (h[0] === 'shop' || h[0] === 'shopg' || h[0] === 'shopk') return shopView(h);
    if (h[0] === 'car') {
      const x = dealer.find((y) => y.id === h[1]);
      if (!x) return page('Gone', '<div class="empty">Not sold any more.</div>');
      return page(x.name, hero(photo(x.id), x.name) + `<div class="line">${esc(x.cat)}</div><div class="price">${money(x.price)}</div>` +
        (x.id === C.rvKey ? '<div class="note"><b>A home too:</b> a bed, two benches and room for your own things. Park it anywhere and go in at its side door.</div>' : '') +
        btn('Buy · ' + money(x.price), `confirm2(this, () => ask('garage','buy','${x.id}','Buying'), 'Press again to buy')`) + heart('car:' + x.id) +
        `<div class="note">${{ Boats: 'Delivered onto open water near you (or, with none near, to a marina) and kept with its paint and parts.',
          Helicopters: 'Delivered to open ground under open sky near you (or, with none near, to an airfield\'s helipad).',
          Planes: 'Delivered where it can taxi out: open level ground near you, or, with none near, an airfield.' }[x.cat] ||
          'Delivered beside you and kept in your garage, with its paint and parts.'}</div>`, bank());
    }
    const broken = (list) => list.map((f) => `<div class="line"><b>${esc(f[1])}</b> · ${money(f[2])}</div><div class="note">${esc(f[3])}</div>`).join('');
    if (h[0] === 'projects')  // project cars (v1.23): three worn ones a day, to fix up and sell on
      return page('Project Cars', `<div class="note">Worn cars, sold cheap. Fix everything that's broken and one sells for more than it cost you. Do the work yourself beside the car and you only pay for parts. Three new ones every day.</div>` +
        ((C.projects || []).map((x) => card({ href: '#project/' + x.id, photo: photo(x.id), title: x.name, price: money(x.ask), line: 'Broken: ' + x.broken.map((f) => f[1].toLowerCase()).join(', ') })).join('') ||
          '<div class="empty">All sold today. New ones come in at midnight.</div>'), bank());
    if (h[0] === 'project') {
      const x = (C.projects || []).find((y) => y.id === h[1]);
      if (!x) return page('Gone', '<div class="empty">Somebody else bought that one. New ones come in at midnight.</div>');
      const work = x.broken.reduce((s, f) => s + f[2], 0);
      return page(x.name, hero(photo(x.id), x.name) + `<div class="line">${esc(x.cat)} · a project car</div><div class="price">${money(x.ask)}</div>` +
        `<div class="sec">Broken · ${money(work)} to fix</div>` + broken(x.broken) +
        `<div class="line">Fixed up it sells for about <b>${money(x.flip)}</b>: ${money(x.flip - x.ask - work)} for you</div>` +
        btn('Buy · ' + money(x.ask), `confirm2(this, () => ask('garage','project','${x.id}','Buying'), 'Press again to buy')`) +
        `<div class="note">Delivered near you as it is. Have it fixed on its page in My Garage, beside the car or with it in a garage of yours.</div>`, bank());
    }
    if (h[0] === 'fix') {
      const x = mine[Number(h[1])];
      if (!x || !x.broken) return page('Gone', '<div class="empty">This car was removed.</div>');
      const ok = x.near || x.in, left = x.broken.reduce((s, f) => s + f[2], 0);
      return page('Repairs', `<div class="price">${esc(x.name)}</div>` + (x.broken.length ? '' : `<div class="line">As good as new. It sells for ${money(x.flip)}.</div>`) +
        x.broken.map((f) => `<div class="sec">${esc(f[1])}</div><div class="line">${esc(f[3])}</div>` +
          (ok ? btn(`Fix · ${money(f[2])}`, `confirm2(this, () => ask('garage','mend','${x.i}:${x.key}:${f[0]}','Working on it'), 'Press again to pay')`, 'sv-outline') : `<div class="line">${money(f[2])}</div>`)).join('') +
        (x.broken.length ? `<div class="note">Or do it yourself for the parts, 60% of these prices: stand at the hood, a wheel or a door and press E (D-pad right).</div><div class="note">${ok ? '' : 'To have work done, stand beside the car or keep it in a garage of yours. '}${money(left)} for all of it. Then it sells for ${money(x.flip)}.</div>` : ''), bank());
    }
    if (h[0] === 'tune') {  // the workshop (v1.21): engine, brakes, tires, body
      const x = mine[Number(h[1])];
      if (!x || !x.tune) return page('Gone', '<div class="empty">This car was removed.</div>');
      const ok = x.near || x.in;
      return page('Workshop', `<div class="price">${esc(x.name)}</div>` + (C.tunes || []).map((t, k) => {
        const now = x.tune[k], next = t.steps[now];
        return `<div class="sec">${esc(t.name)}${t.steps.length > 1 ? ` · ${now} of ${t.steps.length}` : now ? ' · Fitted' : ''}</div>` + (now ? `<div class="line">${esc(t.steps[now - 1][1])}</div>` : '') +
          (next && ok ? btn(`${esc(next[1])} · ${money(next[0])}`, `confirm2(this, () => ask('garage','tune','${x.i}:${x.key}:${t.id}','Working on it'), 'Press again to pay')`, 'sv-outline') : next ? `<div class="line">Next: ${esc(next[1])}, ${money(next[0])}</div>` : '');
      }).join('') + (ok ? '' : '<div class="note">To have work done, stand beside the car or keep it in a garage of yours.</div>'), bank());
    }
    if (h[0] === 'name') {  // name/<place:model> (v1.22)
      const id = h[1], key = 'car:' + id, x = mine.find((y) => `${y.i}:${y.key}` === id);
      if (!x) return page('Gone', '<div class="empty">This car was removed.</div>');
      if (PET_DRAFT[key] === undefined) PET_DRAFT[key] = x.name === x.model ? '' : petClean(x.name);
      return namePage(key, CAR_IDEAS, 'Leave it empty for the name of its model.');
    }
    const mineView = (x) => page(x.name, hero(photo(x.key), x.name) + `<div class="price">Rented Out</div><div class="line sum"><span>${esc(x.lent.who)}</span><b>${x.lent.left ? `${days(x.lent.left)} more` : 'Back today'}</b></div><div class="line sum"><span>You get</span><b>${money(x.lent.pay)}</b></div>` +
      (x.lent.late ? '<div class="note">It comes a day late. They pay for that day, and half of it on top.</div>' : '<div class="note">It comes back in the morning, to where it was.</div>') +
      btn('Call It Back', `confirm2(this, () => ask('garage','callback','${x.i}:${x.key}','Calling'), 'Press again: nobody pays then')`, 'sv-outline'));
    if (h[0] === 'rent') {  // a car of yours, for somebody else (v1.31)
      const x = mine[Number(h[1])], [stars, n, sum] = C.renting || [35, 0, 0];
      if (!x || (!x.rent && !x.lent)) return page('Gone', '<div class="empty">This car was removed.</div>');
      if (x.lent) return mineView(x);
      return page('Rent It Out', `<div class="price">${esc(x.name)}</div>` + [1, 3, 7].map((d, k) => btn(`${d === 7 ? 'A week' : days(d)} · ${money(x.rent[k])}`, `confirm2(this, () => ask('garage','lend','${x.i}:${x.key}:${d}','Finding somebody'), 'Press again: away for ${d === 7 ? 'a week' : days(d)}')`, k ? 'sv-outline' : '')).join('') +
        `<div class="note">Somebody picks it up when you aren't around, and brings it back to where it is now. You get the money then. It may come back dirty, with a dent, or a day late. The longer it's away, the more can happen.</div>` +
        `<div class="line sum"><span>What renters think of you</span><b>${'★'.repeat(Math.round(stars / 10))}${'☆'.repeat(5 - Math.round(stars / 10))}</b></div>` +
        `<div class="note">${x.bent ? 'It has a dent: that costs you money and stars. Straighten it out first, beside it at a place of yours.' : x.shines ? 'Freshly washed: they pay 10% more, and like you for it.' : 'Wash it first, beside it at a place of yours: they pay 10% more, and like you for it.'}</div>` +
        (n ? `<div class="line sum"><span>${n === 1 ? 'Rented out once' : `Rented out ${n} times`}</span><b>${money(sum)}</b></div>` : ''), bank());
    }
    if (h[0] === 'mycar') {
      const x = mine[Number(h[1])];
      if (!x) return page('Gone', '<div class="empty">This car was removed.</div>');
      if (x.lent) return mineView(x);
      if (x.wrecked)  // insurance (v1.9): a wreck comes back only through a claim
        return page(x.name, hero(photo(x.key), x.name) + `<div class="line">${esc(x.model)}</div><div class="price">Wrecked</div>` +
          btn('Claim Insurance · ' + money(x.claim), `confirm2(this, () => ask('garage','claim','${x.i}:${x.key}','Claiming'), 'Press again to claim')`) +
          '<div class="note">Delivered beside you, repaired, with its paint and parts. The claim is 5% of its price, $500 at least.</div>', bank());
      const kept = x.in ? (C.garages || []).find((g) => g.id === x.in) : null;
      const car = `${x.i}:${x.key}`;
      return page(x.name, hero(photo(x.key), x.name) + (x.model === x.name ? '' : `<div class="line">${esc(x.model)}</div>`) + `<div class="price">${esc(x.where)}</div>` +
        (x.flip ? row('#fix/' + x.i, 'Repairs', x.broken.length ? `${x.broken.length} to do` : 'All done') : '') +
        (rvOf(x) ? btn('Go Inside', `ask('homes','enter',${JSON.stringify(rvOf(x).id).replace(/"/g, '&quot;')},'Going inside')`) : '') +
        (x.near ? btn('Mod Shop', `openShop('${car}')`, rvOf(x) ? 'sv-outline' : '') : '') +
        (x.tune && (x.near || x.in) ? row('#tune/' + x.i, 'Workshop', x.tune.some((v) => v) ? 'Tuned' : 'Engine, brakes, tires, body') : '') +
        (kept ? btn('Go to ' + kept.name, `ask('garages','go',${JSON.stringify(kept.id).replace(/"/g, '&quot;')},'Going there')`) : '') +
        (x.far ? btn('Go There', `ask('garage','go','${car}','Going there')`, x.near || kept ? 'sv-outline' : '') : '') +
        btn('Bring It Here', `ask('garage','bring','${car}','Bringing it')`, kept || x.near || x.far ? 'sv-outline' : '') +
        (x.rent && !x.rests ? row('#rent/' + x.i, 'Rent It Out', `${money(x.rent[0])} a day`) : '') +
        btn('Name It', `PET_DRAFT['car:${car}']=undefined;location.hash='#name/' + encodeURIComponent('${car}')`, 'sv-outline') +
        (!x.papers && x.papersFee > 0 ? btn('Get Papers · ' + money(x.papersFee), `confirm2(this, () => ask('garage','papers','${car}','Getting papers'), 'Press again to pay')`, 'sv-outline') : '') +
        (x.rests ? RESTS : btn('Sell · ' + money(x.sells), `confirm2(this, () => ask('garage','sell','${x.i}:${x.key}','Selling'), 'Press again to sell')`, 'sv-outline')) +
        `<div class="note">${x.near ? '' : 'Get in it or stand beside it for its Mod Shop. '}${x.kind === 1 ? 'Bring It Here puts it on open water near you. ' : ''}` +
        `${x.flip ? (x.broken.length ? `A project car: fix what's broken and it sells for ${money(x.flip)}.` : 'All fixed up, and worth its money.') : x.papers === 2 ? 'Registered with the state, so it has papers. It sells for 10% of its price, $100,000 at most.' : x.papers ? 'Sells for 60% of what you paid, or a little more if you got it cheap.' : 'Taken off the street, no papers: it counts as stolen, and sells for 10% of its price, $100,000 at most.' + (x.papersFee > 0 ? ' Papers make it legally yours.' : '')}</div>`, bank());
    }
    if (h[0] === 'find' || h[0] === 'favs') {
      const show = (l) => l.map((x) => card({ href: '#car/' + x.id, photo: photo(x.id), title: x.name, price: money(x.price), line: x.cat })).join('');
      if (h[0] === 'favs') { const l = favsOf('car', dealer, (x) => x.id); return favPage(l.length, show(l), l.reduce((s, x) => s + x.price, 0), bank()); }
      return findPage('car', 'A maker, a model or a kind: "sports", "boat", "pickup".', (t) => { const l = found(dealer, (x) => [x.name, x.cat], t); return [l.length, show(l.slice(0, 40))]; }, bank());
    }
    if (h[0] === 'cat') {
      const list = dealer.filter((x) => x.cat === h[1]).sort((a, b) => a.price - b.price);
      return page(h[1], list.map((x) => card({ href: '#car/' + x.id, photo: photo(x.id), title: x.name, price: money(x.price), line: x.cat })).join(''), `${list.length} models`);
    }
    if (h[0] === 'garage')
      return page('My Garage', mine.map((x) => card({ href: '#mycar/' + x.i, photo: photo(x.key), title: x.name, price: x.where, line: x.model === x.name ? '' : x.model })).join('') ||
        none('Cars you buy are listed here, wherever you left them. One press brings one to you.', 'See the Dealer'), bank());
    const cats = groups(dealer, 'cat');
    page('Cars', row('#garage', 'My Garage', mine.length) + (C.projects ? row('#projects', 'Project Cars', C.projects.length ? `${C.projects.length} today` : 'Sold out') : '') + '<div class="sec">Dealer</div>' + findRows('car', favsOf('car', dealer, (x) => x.id).length) +
      [...cats].map(([k, v]) => row('#cat/' + encodeURIComponent(k), k, v.length)).join(''), bank());
  },

  // ---- Furniture ----
  furniture(h) {
    // What a piece is for once it's placed (the mod's own rules: homes.cpp isBedModel, seatWord, wardrobeWord)
    const furnUse = (x) => {
      const m = (x.id + ' ' + x.name).toLowerCase();
      if (x.id.includes('_bed_') && !x.id.includes('dog_bed') && !x.id.includes('crib')) return 'A bed: sleep in it till morning, or take a nap by day (E / D-pad right).';
      if (!/wardrobe|drawers_unit|cabinet_drawers|dresser|closet|armoire|drawer_/.test(x.id) || /tool_drawer|rob_drawers|rub_drawers|plastic/.test(x.id)) {
        if (x.cat === 'Chairs' || x.cat === 'Sofas' || (/sofa|chair|stool|bench|couch|seat|settee|lounger/.test(m) && !/wheelchair|chairlift|highchair|massage/.test(m)))
          return 'A seat: sit on it (E / D-pad right).';
        return '';
      }
      return 'A wardrobe: change into your saved outfits at it, or hold to save what you wear (E / D-pad right).';
    };
    if (!FURN) { page('Furniture', '<div class="empty">Opening the showroom…</div>'); loadFurniture(); return; }
    const all = FURN;
    const at = C.inHome || C.onLand, where = at ? `Shopping for ${at}` : 'Go inside one of your homes to buy';
    const mine = C.mine || { slots: 0, wait: 0, list: [] };
    const pic = (x) => x.cat === MINE ? minePhoto(x.id) : APP.photos + x.id + '.jpg';
    const enc = encodeURIComponent;
    if (h[0] === 'mine') return minePage(mine, all, where);
    // one tile a design: its first colour's picture, what it costs, how many colours
    const designs = (list) => [...groups(list, 'design').values()];
    const name = (v) => v.length > 1 ? v[0].name.replace(/, [^,]*$/, '') || v[0].name : v[0].name;
    if (h[0] === 'item') {
      const x = all.find((y) => y.id === h[1]);
      if (!x) return page('Gone', '');
      const same = all.filter((y) => y.design === x.design && y.kind === x.kind);
      const own = mine.list.find((y) => y[0] === x.id);
      let b = hero(pic(x), x.name, '', own ? 'fit' : '') + `<div class="line">${own ? `Your own picture, ${own[2].toFixed(1)} x ${own[3].toFixed(1)} m` : esc(x.kind)}</div><div class="price">${money(x.price)}</div>`;
      b += at
        ? btn(C.inHome ? 'See It in the Room' : 'See It Out Here', `seeInRoom('${x.id}')`) + btn('Buy · ' + money(x.price), `confirm2(this, () => ask('homes','furn','${x.id}','Buying'), 'Press again to buy')`, 'sv-outline')
        : '<div class="note">Go inside one of your homes, or onto its land: there you can see it before you buy.</div>';
      b += heart('furn:' + x.id);
      if (same.length > 1) b += `<div class="sec">${same.length} looks</div>` + swatches(same, x, (y) => 'item/' + y.id, (y) => y.name);
      if (at) b += '<div class="note">See it where it would stand first, and buy it there. Bought here, it goes into storage: <b>Rearrange House</b> puts it in its place.</div>';
      if (own) b += btn('Another Frame', `ask('homes','picframe','${x.id}','Looking for one')`, 'sv-outline') + '<div class="note">A frame of about the same shape, from the next start of the game on.</div>';
      const use = furnUse(x);
      if (use) b += '<div class="note">' + use + '</div>';
      page(x.name, b, where);
      return;
    }
    if (h[0] === 'kind') {
      const list = designs(all.filter((x) => x.cat === h[1] && x.kind === h[2]));
      const wall = WALL_OF.has(h[2]);  // pictures, posters, books: known by how they look, three across
      return page(h[2], tiles(list.map((v) => tile({ href: '#item/' + v[0].id, photo: pic(v[0]), title: wall ? '' : name(v), price: money(v[0].price), line: v.length > 1 ? `${v.length} looks` : '' })), wall ? 'three' : ''),
        `${list.length} design${list.length === 1 ? '' : 's'} · ${where}`);
    }
    if (h[0] === 'find' || h[0] === 'favs') {
      const show = (l) => tiles(l.slice(0, 60).map((v) => tile({ href: '#item/' + v[0].id, photo: pic(v[0]), title: name(v), price: money(v[0].price), line: v.length > 1 ? `${v.length} looks` : v[0].kind })));
      if (h[0] === 'favs') { const l = favsOf('furn', all, (x) => x.id); return favPage(l.length, show(l.map((x) => [x])), l.reduce((s, x) => s + x.price, 0), where); }
      return findPage('furn', 'A piece, a color or a kind: "white sofa", "neon", "skull".', (t) => { const l = designs(found(all, (x) => [x.name, x.kind, x.cat], t)); return [l.length, show(l)]; }, where);
    }
    const front = (v, k) => v.find((x) => x.id === FRONTS[k]) || v[Math.floor(v.length / 2)];
    if (h[0] === 'cat') {
      const kinds = groups(all.filter((x) => x.cat === h[1]), 'kind'), more = h[1] === 'Horror' ? designs(all.filter((x) => x.cat !== 'Horror' && SPOOKY.test(x.id))) : [];
      return page(h[1], tiles([...kinds].map(([k, v]) => tile({ href: `#kind/${enc(h[1])}/${enc(k)}`, photo: pic(front(v, k)), title: k, line: `${designs(v).length} design${designs(v).length === 1 ? '' : 's'}` }))) +
        (more.length ? '<div class="sec">Goes With It</div>' + tiles(more.map((v) => tile({ href: '#item/' + v[0].id, photo: pic(v[0]), title: name(v), price: money(v[0].price), line: v.length > 1 ? `${v.length} looks` : v[0].cat }))) : ''), where);
    }
    const cats = groups(all.filter((x) => x.cat !== MINE), 'cat');
    page('Furniture', findRows('furn', favsOf('furn', all, (x) => x.id).length) + (mine.slots ? row('#mine', MINE, mine.list.length || '') : '') + tiles([...cats].map(([k, v]) => tile({ href: '#cat/' + enc(k), photo: pic(front(v, k)), title: k, line: `${v.length} pieces` }))), `${all.length.toLocaleString('en-US')} pieces · ${where}`);
  },

  // ---- Rearrange House: starts the free camera (the game does the rest) ----
  rearrange(h) {
    const at = C.inHome || C.onLand;
    if (!at) return page('Rearrange House', '<div class="empty">Go inside one of your homes, or onto its land.</div>');
    if (!C.inHome) h = [];  // (designs are for the rooms)
    const st = C.storage || [], ds = C.designs || [], ready = ds.filter((x) => x.r), own = ds.filter((x) => !x.r);  // r: comes with the mod
    if (h[0] === 'designs')  // (v1.23) a home's furniture as a file: keep it, share it, use it in a home with the same floor plan
      return page('Home Designs', btn('Save This Home\'s Design', `ask('homes','design','save','Saving')`) +
        '<div class="note">Everything of yours in this home and where it stands, in one file. It fits any home with this floor plan, in your game and in other people\'s.</div>' +
        (ready.length ? `<div class="sec">Ready-Made · ${ready.length}</div>` + tiles(ready.map((x) => tile({ href: '#design/' + enc(x.f), photo: designPhoto(x), title: x.n, price: x.cost ? money(x.cost) : 'Free', line: x.k + ' pieces' }))) : '') +
        row('#shared', 'Homes from Players', '') +
        btn('Empty This Home', `confirm2(this, () => ask('homes','design','empty','Clearing it out'), 'Press again: it all goes to storage')`, 'sv-outline') +
        '<div class="note">All the furniture into storage, the house\'s own too. "How it was before" brings it back.</div>' +
        `<div class="sec">For This Floor Plan · ${own.length}</div>` +
        (own.map((x) => row('#design/' + enc(x.f), x.n, x.cost ? money(x.cost) : asBought(x) ? 'As you bought it' : x.k + ' pieces')).join('') || '<div class="empty">None yet. Save yours, or get one from somebody else.</div>') +
        (C.designsElse ? `<div class="note">${C.designsElse} more for other floor plans: they show up in a home they fit.</div>` : '') +
        '<div class="sec">Share It</div><div class="note">The files are in ViceLiving\\designs in the mod\'s folder. Send one to a friend, or put theirs there: it\'s on this page a moment later.</div>', C.inHome);
    if (h[0] === 'shared') {
      const fits = (SHARED || []).filter((x) => x.plan === C.designsPlan), more = (SHARED || []).length - fits.length;
      if (!SHARED) return page('Homes from Players', btn(sharedState === 'loading' ? 'One Moment…' : 'Show Them', 'loadShared()') +
        (sharedState === 'failed' ? (window.vlSimple ? '<div class="note">The phone program fetches them, and the game draws these pages now: see Settings, The Phone\'s Pages.</div>' : '<div class="note">The list didn\'t come. Is this PC online?</div>') : '') +
        '<div class="note">Homes that other players furnished and shared. The list and the pictures come from this mod\'s page on GitHub, only when you press the button. Nothing is sent.</div>', C.inHome);
      return page('Homes from Players', (fits.length ? tiles(fits.map((x) => tile({ href: '#sharedhome/' + x.f, photo: sharedPhoto(x), title: x.n, line: x.by ? 'by ' + x.by : '' }))) : '<div class="empty">None for this floor plan yet. Yours could be the first.</div>') +
        (more ? `<div class="note">${more} more for other floor plans: they show up in a home they fit.</div>` : '') +
        '<div class="sec">Share Yours</div><div class="note">Save this home\'s design, then open an issue on github.com/pictoe/vice-living with the file from ViceLiving\\designs and a picture. It gets looked over and put on this page.</div>', C.inHome);
    }
    if (h[0] === 'sharedhome') {
      const x = (SHARED || []).find((y) => y.f === h[1]);
      if (!x) return page('Gone', '');
      return page(x.n, hero(sharedPhoto(x), x.n) + (x.by ? `<div class="line">by ${esc(x.by)}</div>` : '') + btn('Get This Home', `takeShared(${attrId(x.f)})`) +
        '<div class="note">It goes to your own designs. There you see what it costs before you furnish anything.</div>', C.inHome);
    }
    if (h[0] === 'design' || h[0] === 'designname') {
      const x = design(h[1]);
      if (!x) return page('Gone', '');
      if (h[0] === 'designname') return namePage('design:' + enc(x.f), DESIGN_IDEAS, '');
      return page(x.n, (x.r ? hero(designPhoto(x), x.n) : '') + `<div class="price">${x.cost ? money(x.cost) : 'Free'}</div>` +
        `<div class="line">${asBought(x) ? 'As you bought it' : x.k + ' piece' + (x.k === 1 ? '' : 's')}${x.have ? ` · ${x.have} you have` : ''}${x.buy ? ` · ${x.buy} to buy` : ''}</div>` +
        (x.look !== undefined ? `<div class="line">${x.look === 'own' ? 'The home goes back to how it came' : x.look ? 'With the look: ' + esc(x.look) : 'With other floors and walls'}${x.fee ? ' · ' + money(x.fee) : ''}</div>` : '') +
        (x.m ? `<div class="line">${x.m} of the house's own things moved</div>` : '') +
        (x.miss ? `<div class="note">${x.miss === 1 ? 'One isn\'t in the shop: it\'s left out.' : `${x.miss} aren't in the shop: they're left out.`}</div>` : '') +
        btn('Furnish It Like This', `useDesign(this,${attrId(x.f)})`) +
        '<div class="note">Your own furniture goes to storage first, and how it looks now is kept as "How it was before".</div>' +
        (x.r ? '' : btn('Rename', `renameDesign(${attrId(x.f)})`, 'sv-outline')) +
        (x.list.length ? '<div class="sec">What\'s in It</div>' + x.list.map((l) => `<div class="row"><span class="grow">${esc(l[0])}</span><span class="r">${l[1] > 1 ? '× ' + l[1] : ''}</span></div>`).join('') : ''), C.inHome);
    }
    page('Rearrange House',
      btn('Start Rearranging', `startRearrange()`) +
      `<div class="note">The phone goes back to its home screen: put it away (B, or R on a keyboard). You get a free camera over the house and its land: move, turn and put away anything there, the house's own furniture too, and place what you bought.</div>` +
      (C.inHome ? row('#designs', 'Home Designs', ds.length || '') : '') +
      `<div class="sec">In Storage · ${st.length}</div>` +
      (st.map((x) => `<div class="row"><span class="grow">${esc(x.name)}</span><span class="r">${x.house ? "The house's" : 'Bought'}</span></div>`).join('') ||
        '<div class="empty">Nothing in storage. Furniture you buy waits here.</div>') +
      `<div class="sec">Controls</div><div class="note">` +
      'Fly: left stick (WASD). Up / down: RT / LT (Space / Q). Look: right stick (mouse).<br>' +
      'A (Enter, click): pick up, then put down. LB / RB (Z / X): turn it.<br>' +
      'With a piece in hand, D-pad up / down (Up / Down): larger or smaller.<br>' +
      'X (Delete): put it in storage. Y (Tab): storage. B (Esc): put it back, or finish.</div>', at);
  },

  // ---- Businesses ----
  biz(h) {
    const all = C.biz || [];
    if (h[0] === 'books') return booksView(h);
    if (h[0] === 'place') {
      const x = all.find((y) => y.id === h[1]);
      if (!x) return page('Gone', '');
      const id = JSON.stringify(x.id).replace(/"/g, '&quot;');
      let b = hero(APP.photos + x.id + '.jpg', x.name) + `<div class="line">${esc(x.cat)} · ${esc(x.area)}</div>` +
        `<div class="price">${x.owned ? 'Yours' : money(x.price)}</div><div class="note">Makes about ${money(x.income)} an in-game day, at midnight, into BuckMe${eco().mode ? ', after its running costs. Weekends and luck move it' : ''}.</div>` + market(x.area) + (x.owned ? '' : nameLine(x.area));
      if (x.owned && x.rests) b += RESTS;
      else if (x.owned) {
        if (x.shut) b += said('Closed by the police', `Nobody buys anything here for ${x.shut === 1 ? 'one more day' : x.shut + ' more days'}, and the bills go on. A lawyer keeps this from happening (Underworld app).`);
        if (x.trouble) b += `<div class="price owed">Trouble!</div><div class="note">Somebody is making trouble here. Get there before the time is up and tell them to leave (E or D-pad right beside them).</div>`;
        b += evePart(x);  // v1.31: up here, where it's seen
        if (x.costs) b += `<div class="line">Takes ${money(x.takes)} · costs ${money(x.costs)} a day</div>`;
        if (x.chain) b += `<div class="line">Your ${x.chain[0]} ${esc(x.cat)} buy together: running costs ${x.chain[1]}% lower</div>`;
        b += owesLine('biz', x);
        // more to do (v1.13): upgrades, restock runs
        b += `<div class="line">Level ${x.lvl || 0} of 3</div>`;
        b += `<div class="stock${x.stock < 25 ? ' low' : ''}"><div class="line sum"><span>Stock</span><span>${x.boost ? `${x.stock}% · ${x.boost === 1 ? 'Till midnight' : x.boost + ' days left'}` : 'Empty: full shelves sell 50% more'}</span></div><i><b style="width:${x.stock || 0}%"></b></i></div>`;  // v1.23
        // v1.17: rating and delivery shifts (worked at the business's door, not here)
        const rep = x.rep == null ? 30 : x.rep, pct = rep - 30;
        b += `<div class="line">Rating ${'★'.repeat(Math.floor(rep / 10))}${rep % 10 >= 5 ? '½' : ''} ${(rep / 10).toFixed(1)} of 5 · income ${pct >= 0 ? '+' : ''}${pct}%</div>`;
        const pr = x.prices == null ? 1 : x.prices;
        b += `<div class="line">Prices: ${['Low', 'Normal', 'High'][pr]}${pr === 0 ? ' · 15% less, customers like it (+0.1 star a day)' : pr === 2 ? ' · 20% more, customers grumble (-0.1 star a day)' : ''}</div>`;
        if (x.shift) b += `<div class="note">Delivery shift: ${esc(x.shift)}. Follow the marker on the map.</div>`;
        else b += `<div class="note">Work a delivery shift from here, or hold E (D-pad right on a pad) at its door, or in front of it when it has none. Orders on time raise its rating, and its income with it.</div>`;
        if (x.run) b += `<div class="note">Restock run: ${esc(x.run)}. Follow the pink van on the map.</div>`;
        b += btn('Go There', `ask('biz','go',${id},'Going there')`);
        if (!x.run) b += x.shift ? btn('End the Shift', `confirm2(this, () => ask('biz','shift',${id},'Ending it'), 'Press again to end it')`, 'sv-outline')
                                 : btn('Work a Delivery Shift', `ask('biz','shift',${id},'Starting')`, 'sv-outline');  // v1.25 (#37)
        if (x.run) b += btn('Cancel the run', `confirm2(this, () => ask('biz','cancelrun',${id},'Cancelling'), 'Press again to cancel')`, 'sv-outline');
        else if (!x.boost && !x.mgr) b += btn(`Restock run · +50% for ${x.rdays || 3} days`, `ask('biz','restock',${id},'Starting')`, 'sv-outline');
        b += [0, 1, 2].filter((k) => k !== pr).map((k) => btn(`Set prices ${['low', 'normal', 'high'][k]}`, `ask('biz','price${k}',${id},'Setting prices')`, 'sv-outline')).join('');
        b += x.mgr ? `<div class="line">${x.mgrn ? esc(x.mgrn) + ' runs it: keeps it stocked,' : 'Manager: keeps it stocked,'} ${x.wage ? `paid ${money(x.wage)} a day` : 'takes 25% of its income'}</div>` + btn('Let the manager go', `confirm2(this, () => ask('biz','fire',${id},'Letting go'), 'Press again to let go')`, 'sv-outline')
                   : btn('Hire a manager · keeps it stocked · ' + (x.wage ? money(x.wage) + ' a day' : '25%'), `confirm2(this, () => ask('biz','hire',${id},'Hiring'), 'Press again to hire')`, 'sv-outline');
        if (x.spots) b += row('#staff/' + encodeURIComponent(x.id), 'Staff', x.staff.some((w) => w[9]) ? 'Caught at the till' : x.staff.some((w) => w[8]) ? 'Somebody asks for a raise' : `${x.staff.length} of ${x.spots}`);  // v1.23
        if (x.till || (x.regs || []).some((r) => r[1])) b += '<div class="sec">Your Regulars</div>' + (x.regs.some((r) => r[1]) ? x.regs.filter((r) => r[1]).map((r) => `<div class="line sum"><span><b>${esc(r[0])}</b><br><small>${r[2] ? 'Always ' + esc(r[2]) : 'Always has the same thing. Remember it?'}</small></span><b>${['', 'New', 'Comes back', 'Friend of the house'][r[1]]}</b></div>`).join('') : '') +
          '<div class="note">There\'s a till in here: stand behind it and press E to work the counter. Quick hands get tips, and some people come back every day.</div>';
        b += nameLine(x.area) + backPart(x, id);
        if (x.up) b += btn('Upgrade · ' + money(x.up) + ' · +20%', `confirm2(this, () => ask('biz','upgrade',${id},'Upgrading'), 'Press again to upgrade')`, 'sv-outline');
        b += btn('Sell for ' + money(x.sells || 0), `confirm2(this, () => ask('biz','sell',${id},'Selling'))`, 'sv-destructive');
      } else {
        if (x.till) b += '<div class="note">It has a counter you can work yourself.</div>';
        if (x.crane) b += `<div class="note">Crane's place: ${x.crane}% of what it's worth. Send Crane's people away from its door and it gets cheaper.</div>`;
        b += wordLine(x.id) + btn('Buy · ' + money(x.price), `confirm2(this, () => ask('biz','buy',${id},'Buying'), 'Press again to buy')`) + loanBtn('biz', 'loan', x, id) + btn('Go There', `ask('biz','go',${id},'Going there')`, 'sv-outline') +
          btn(x.map ? 'Take Off the Map' : 'Show on the Map', `ask('biz','map',${id},'Marking')`, 'sv-outline');
      }
      return page(x.name, b, bank());
    }
    if (h[0] === 'eve') return eveView(all.find((y) => y.id === h[1]));
    if (h[0] === 'staff') return staffView(all.find((y) => y.id === h[1]));
    if (h[0] === 'worker') return workerView(all.find((y) => y.id === h[1]), h.slice(2).join('/'));
    if (h[0] === 'name' || h[0] === 'names') return namesView(h);
    if (h[0] === 'cards') return cardsOpen(h[1]);
    if (h[0] === 'mine') return page('My Businesses', all.filter((x) => x.owned).map(bizCard).join('') || none('Places you buy are listed here: prices, upgrades, a manager, deliveries.'), `${money(C.bizIncome || 0)} a day`);
    if (h[0] === 'cat') {
      const list = all.filter((x) => !x.owned && x.cat === h[1]).sort((a, b) => a.price - b.price);
      return page(h[1], list.map(bizCard).join(''), `${list.length} for sale`);
    }
    const cats = groups(all.filter((x) => !x.owned), 'cat');
    page('Businesses', wordCard('biz', 'pay') + row('#mine', 'My Businesses', all.filter((x) => x.owned).length) + booksRow() + nameRow() + `<div class="sec">For Sale</div>` +
      [...cats].map(([k, v]) => row('#cat/' + encodeURIComponent(k), k, v.length)).join(''), `Income ${money(C.bizIncome || 0)} a day · ${bank()}`);
  },
};

// ---- Boutique: the game's whole wardrobe catalogue, the pieces no store sells too, into the wardrobe of the lead you play ----
let CL = null;  // clothes.json, read once: [{i item, n name, c category, w 'M' or 'F', p price}]
async function loadClothes() {
  try { CL = JSON.parse(await readData('clothes')); } catch (e) { CL = []; phone.log('clothes: ' + e); }
  // "Bucket Hat (Black Woven)": the piece, and its colour (v1.21: one tile a piece, its colours on its page)
  const his = new Set(CL.filter((x) => x.o === 3 && x.w === 'M').map((x) => x.i));
  for (const x of CL) { const m = /^(.*\S)\s*\(([^()]*)\)$/.exec(x.n); x.b = m ? m[1] : x.n; x.col = m ? m[2] : ''; if (x.w === 'F' && x.o === 3 && his.has(x.i)) x.f = 1; if (x.w === 'F' && x.c === 'Brow & Beard Color') x.c = 'Brow Color'; }
  render();
}
// A piece's picture. Hair colors and the like are for both under one id: Lucia's have her own, ID-f.jpg
const pic1 = (x) => APP.photos + (x.f ? x.i + '-f' : x.i) + '.jpg';
const LEAD = { M: 'Jason', F: 'Lucia' };
const RACKS = ['T-Shirts & Tops', 'Shirts', 'Dresses', 'Jackets & Coats', 'Hoodies', 'Sweatshirts', 'Vests & Gilets', 'Sports Tops', 'Pants', 'Shorts', 'Skirts', 'Leggings', 'Shoes', 'Socks', 'Swimsuits', 'Bras & Bikini Tops',
  'Bikini Bottoms & Leggings', 'Leggings & Briefs', 'Unitards & Suits', 'Hats & Caps', 'Glasses', 'Watches', 'Necklaces & Chains', 'Earrings & Piercings', 'Bracelets', 'Rings', 'Grills', 'Gloves', 'Headphones & Earbuds', 'Masks', 'Helmets', 'Body Armor',
  'Hairstyles', 'Hair Color', 'Facial Hair', 'Brow & Beard Color', 'Brow Color', 'Makeup', 'Brow Gel', 'Nails', 'Tattoos', 'Chest Hair'];
// A whole look: its pieces, on you at once or bought at once
let lookedAt = 0;
const LOOK_FRONT = ['Dresses', 'Jackets & Coats', 'Hoodies', 'Sweatshirts', 'Shirts', 'T-Shirts & Tops', 'Vests & Gilets', 'Unitards & Suits', 'Swimsuits'];
function lookPage(ids, line, same = '', title = 'Their Look', photo = '') {
  const who = C.clothesWho || '', it = ids.map((id) => CL.find((y) => y.i === id && y.w === who)).filter(Boolean);
  const got = (x) => (C.clothesMine || []).includes(x.i), rest = it.filter((x) => !got(x)), sum = rest.reduce((s, x) => s + x.p, 0), all = it.map((x) => x.i).join(',');
  return page(title, (photo ? hero(photo, title, '', 'whole') : '') + `<div class="line">${esc(line)}</div><div class="price">${rest.length ? money(sum) : 'All of it is yours'}</div>` +
    (it.length ? btn('Try It All On', `tryLook('${all}')`) + (rest.length ? btn(`Buy ${rest.length === it.length ? 'It All' : `the Other ${rest.length}`} \u00b7 ${money(sum)}`, `confirm2(this, () => ask('clothes','buylook','${all}','Buying'), 'Press again to buy')`, 'sv-outline')
      : btn('Put It All On', `ask('clothes','wearlook','${all}','Changing')`)) : '') +
    tiles(it.map((x) => tile({ href: '#piece/' + x.i, photo: pic1(x), title: x.b, price: got(x) ? 'Yours' : money(x.p), line: same ? ({ 2: 'The same one', 1: 'Much like it' }[same[ids.indexOf(x.i)]] || 'In another color') : x.col }))), bank());
}
VIEWS.boutique = function (h) {
  if (!CL) { page('Boutique', '<div class="empty">Opening the racks…</div>'); loadClothes(); return; }
  const who = C.clothesWho || '';
  const playing = who ? `Shopping as ${LEAD[who]}` : 'Play as Jason or Lucia to buy';
  if (h[0] === 'piece') {
    const x = CL.find((y) => y.i === h[1] && y.w === who) || CL.find((y) => y.i === h[1]);  // (a haircut can be for both: two lines)
    if (!x) return page('Gone', '');
    const mine = x.w === who;
    const salon = x.o === 3;  // hair, make-up, nails, tattoos (v1.22)
    const street = x.o === 2;  // the game's own, worn only by its people (v1.22): Vice Living keeps it like a pack's piece
    if (x.o === 1) {  // from a clothes pack: Vice Living keeps it, so it's put on and taken off here
      const got = (C.clothesMine || []).includes(x.i), on = (C.clothesOn || []).includes(x.i);
      return page(x.n, hero(APP.photos + x.i + '.jpg', x.n) + `<div class="line">${esc(x.c)} · for ${LEAD[x.w]}</div>` +
        (got ? `<div class="price">${on ? 'Wearing it' : 'Yours'}</div>` : `<div class="price">${money(x.p)}</div>`) + (x.d ? `<div class="line">${esc(x.d)}</div>` : '') +
        (!mine ? `<div class="note">This is ${LEAD[x.w]}'s. Play as ${LEAD[x.w]} to ${got ? 'wear' : 'buy'} it.</div>`
          : !got ? btn('Try It On', `tryOn('${x.i}')`) + btn('Buy · ' + money(x.p), `confirm2(this, () => ask('clothes','buy','${x.i}','Buying'), 'Press again to buy')`, 'sv-outline')
          : on ? btn('Take Off', `ask('clothes','takeoff','${x.i}','Changing')`, 'sv-outline') : btn('Put On', `ask('clothes','wear','${x.i}','Changing')`)) +
        '<div class="note">An original: no store has it, and nothing in the game was changed for it. It stays on when you load or switch.</div>', bank());
    }
    const same = CL.filter((y) => y.o === x.o && y.w === x.w && y.c === x.c && y.b === x.b);
    const got = (C.clothesMine || []).includes(x.i), worn = same.filter((y) => (C.clothesMine || []).includes(y.i));
    page(x.b, hero(pic1(x), x.n) + `<div class="line">${x.col ? `<b>${esc(x.col)}</b> \u00b7 ` : ''}${esc(x.c)} \u00b7 for ${LEAD[x.w]}</div><div class="price">${mine && (C.clothesOn || []).includes(x.i) ? 'Wearing it' : got ? 'Yours' : money(x.p)}</div>` +
      (!mine ? `<div class="note">This is ${LEAD[x.w]}'s. Play as ${LEAD[x.w]} to buy it.</div>`
        : got && (street || (salon && ['Tattoos', 'Nails', 'Brow Gel', 'Chest Hair'].includes(x.c))) && (C.clothesOn || []).includes(x.i) ? btn('Take Off', `ask('clothes','takeoff','${x.i}','Changing')`, 'sv-outline')
        : got ? btn(salon ? 'Have It Done Again' : 'Put On', `ask('clothes','wear','${x.i}','Changing')`)
        : btn('Try It On', `tryOn('${x.i}')`) + btn((salon ? 'Have It Done \u00b7 ' : 'Buy \u00b7 ') + money(x.p), `confirm2(this, () => ask('clothes','buy','${x.i}','Buying'), 'Press again to buy')`, 'sv-outline')) +
      heart('wear:' + x.w + x.i) + (same.length > 1 ? `<div class="sec">${same.length} colors${worn.length && mine ? ` \u00b7 ${worn.length} yours` : ''}</div>` + swatches(same, x, (y) => 'piece/' + y.i, (y) => y.col || y.n) : '') +
      (x.h ? '<div class="note">No picture of this one: it\'s small, or it sits where clothes or an arm cover it.</div>' : '') +
      (salon ? `<div class="note">Try It On shows it on you before you pay. Paid once, it's yours: ${x.c === 'Tattoos' ? 'it stays on when you load or switch, and you can take it off and have it back for free' : 'it stays on when you load or switch. Have another one done over it, and come back to this one for free'}.</div>` :
      street ? '<div class="note">Seen on the people of Leonida: no store has it. Try It On puts it on you before you pay. Bought, it stays yours: put it on and take it off here.</div>' :
      '<div class="note">Try It On puts it on you before you pay; your own clothes go back on when you leave. Bought, it goes into the wardrobe: put it on here, at a wardrobe at home or in a clothes store.</div>'), bank());
    return;
  }
  // Get the Look (v1.22): what the people around you wear
  if (h[0] === 'near') {
    const L = C.looks || {}, near = who && L.who === who ? L.near || [] : [];
    if (h[1] === undefined) {
      if (!lookedAt || Date.now() - lookedAt > 45000) { lookedAt = Date.now(); setTimeout(() => ask('clothes', 'looks', 'x', 'Looking round'), 50); }
      return page('Get the Look', (near.length ? tiles(near.map((p, i) => {
        const it = p.p.map((id) => CL.find((y) => y.i === id && y.w === who)).filter(Boolean), top = it.find((x) => LOOK_FRONT.includes(x.c)) || it[0];
        return top ? tile({ href: '#near/' + i, photo: APP.photos + top.i + '.jpg', title: p.f ? `${p.n}, in front of you` : `${p.n}, ${p.d} m away`, price: money(it.reduce((s, x) => s + x.p, 0)), line: `${it.length} piece${it.length === 1 ? '' : 's'}` }) : '';
      })) : `<div class="empty">${who ? 'Nobody near you wears anything the Boutique has. Go where people are and look again.' : 'Play as Jason or Lucia first.'}</div>`) +
        btn('Look Again', `ask('clothes','looks','x','Looking round')`, near.length ? 'sv-outline' : '') +
        '<div class="note">Stand near somebody whose clothes you like. The Boutique finds what they have on, or the nearest it has to it.</div>', playing);
    }
    const p = near[+h[1]];
    if (!p) return page('Gone', '<div class="empty">They\'ve walked off. Look again from the last page.</div>');
    return lookPage(p.p, `${p.n}${p.t > p.p.length ? ` \u00b7 ${p.p.length} of the ${p.t} things they have on` : ''}`, p.s);
  }
  // Outfits (v1.22): whole looks, ready to try on
  const outfits = (w) => CL.filter((x) => x.o === 4 && x.w === w), costs = (x) => x.l.reduce((s, id) => s + ((C.clothesMine || []).includes(id) && x.w === who ? 0 : (CL.find((y) => y.i === id && y.w === x.w) || { p: 0 }).p), 0);
  if (h[0] === 'looks') {
    const tilesOf = (v) => tiles(v.map((x) => { const p = costs(x); return tile({ href: '#look/' + x.i, photo: APP.photos + x.i + '.jpg', title: x.n, price: p ? money(p) : 'Yours', line: `${x.l.length} pieces` }); }), 'tall');
    return page(LEAD[h[1]] + "'s Outfits", [...groups(outfits(h[1]), 'c')].map(([k, v]) => `<div class="sec">${esc(k)}</div>` + tilesOf(v)).join('') + '<div class="note">Whole outfits the people of Leonida wear. Try one on, then buy all of it or only the pieces you like.</div>', playing);
  }
  if (h[0] === 'look') {
    const x = CL.find((y) => y.o === 4 && y.i === h[1]);
    if (!x) return page('Gone', '');
    if (x.w !== who) return page(x.n, hero(APP.photos + x.i + '.jpg', x.n, '', 'whole') + `<div class="line">${esc(x.c)} \u00b7 for ${LEAD[x.w]}</div><div class="price">${money(costs(x))}</div><div class="note">This is ${LEAD[x.w]}'s. Play as ${LEAD[x.w]} to buy it.</div>`, bank());
    return lookPage(x.l, `${x.c} \u00b7 ${x.l.length} pieces`, '', x.n, APP.photos + x.i + '.jpg');
  }
  if (h[0] === 'find' || h[0] === 'favs') {
    const w = who || 'M', mine = CL.filter((x) => x.w === w && x.o !== 4 && x.n);
    const show = (l) => tiles(l.slice(0, 60).map((v) => { const one = v.find((y) => !y.h) || v[0]; return tile({ href: '#piece/' + one.i, photo: pic1(one), title: one.b || one.n, price: money(one.p), line: v.length > 1 ? `${v.length} colors` : one.col || one.c }); }));
    if (h[0] === 'favs') { const l = favsOf('wear', mine, (x) => x.w + x.i), got = (x) => (C.clothesMine || []).includes(x.i); return favPage(l.length, show(l.map((x) => [x])), l.reduce((s, x) => s + (got(x) ? 0 : x.p), 0), playing); }
    return findPage('wear', 'A piece, a color or a kind: "black hoodie", "jeans", "gold".', (t) => { const l = [...groups(found(mine, (x) => [x.b || x.n, x.col || '', x.c], t).map((x) => ({ ...x, key: x.o + x.c + (x.b || x.n) })), 'key').values()]; return [l.length, show(l)]; }, playing);
  }
  if (h[0] === 'cat' || h[0] === 'scat' || h[0] === 'salcat') {
    const list = [...groups(CL.filter((x) => x.w === h[1] && x.c === h[2] && (h[0] === 'salcat' ? x.o === 3 : h[0] === 'scat' ? x.o === 2 : !x.o)), 'b')].sort((a, b) => a[0].localeCompare(b[0]));
    return page(h[2], tiles(list.map(([b, v]) => { const one = v.find((y) => !y.h) || v[0]; return tile({ href: '#piece/' + one.i, photo: pic1(one), title: b, price: money(one.p), line: v.length > 1 ? `${v.length} colors` : '' }); })),
      `${LEAD[h[1]]} · ${list.length} piece${list.length === 1 ? '' : 's'} · ${bank()}`);
  }
  if (h[0] === 'own') {
    const tag = (x) => (C.clothesOn || []).includes(x.i) ? 'Wearing it' : (C.clothesMine || []).includes(x.i) ? 'Yours' : money(x.p);
    const list = CL.filter((x) => x.o === 1 && x.w === h[1]);
    return page('Originals', tiles(list.map((x) => tile({ href: '#piece/' + x.i, photo: APP.photos + x.i + '.jpg', title: x.n, price: tag(x) }))), `${LEAD[h[1]]} · ${bank()}`);
  }
  if (h[0] === 'who' || h[0] === 'street' || h[0] === 'salon') {
    const street = h[0] === 'street', salon = h[0] === 'salon';
    const cats = groups(CL.filter((x) => x.w === h[1] && (salon ? x.o === 3 : street ? x.o === 2 : !x.o)), 'c'), at = (k) => (RACKS.indexOf(k) + 1) || 99;
    return page(LEAD[h[1]] + (salon ? "'s Salon" : street ? "'s Street Style" : "'s Clothes"), tiles([...cats].sort((a, b) => at(a[0]) - at(b[0]) || a[0].localeCompare(b[0])).map(([k, v]) =>
      tile({ href: (salon ? '#salcat/' : street ? '#scat/' : '#cat/') + h[1] + '/' + encodeURIComponent(k), photo: pic1(v.slice(Math.floor(v.length / 2)).find((y) => !y.h) || v[0]), title: k, line: v.length === 1 ? '1 piece' : `${v.length} pieces` }))), playing);
  }
  const order = who === 'F' ? ['F', 'M'] : ['M', 'F'];
  const own = order.map((w) => [w, CL.filter((x) => x.o === 1 && x.w === w).length]).filter(([, n]) => n);
  const seen = order.map((w) => [w, CL.filter((x) => x.o === 2 && x.w === w).length]).filter(([, n]) => n);
  const done = order.map((w) => [w, CL.filter((x) => x.o === 3 && x.w === w).length]).filter(([, n]) => n);
  page('Boutique', findRows('wear', favsOf('wear', CL.filter((x) => x.w === (who || 'M')), (x) => x.w + x.i).length) + (who ? row('#near', 'Get the Look', 'People near you') : '') + (own.length ? '<div class="sec">Originals</div>' + own.map(([w, n]) => row('#own/' + w, LEAD[w] + "'s Originals", n)).join('') : '') + (outfits('M').length + outfits('F').length ? '<div class="sec">Outfits</div>' + order.map((w) => row('#looks/' + w, LEAD[w] + "'s Outfits", outfits(w).length)).join('') : '') +
    (own.length || seen.length ? '<div class="sec">The Whole Wardrobe</div>' : '') +
    order.map((w) => row('#who/' + w, LEAD[w] + "'s Clothes", CL.filter((x) => !x.o && x.w === w).length)).join('') +
    (done.length ? '<div class="sec">Salon &amp; Tattoos</div>' + done.map(([w, n]) => row('#salon/' + w, LEAD[w] + "'s Salon", n)).join('') : '') +
    (seen.length ? '<div class="sec">Street Style</div>' + seen.map(([w, n]) => row('#street/' + w, LEAD[w] + "'s Street Style", n)).join('') : '') +
    '<div class="note">Every piece of the game\'s wardrobe, the ones no store sells too. Bought pieces go straight into the wardrobe of the lead you play.</div>', playing + ' · ' + bank());
};

// ---- Career (v1.24): from $500 to the whole city, a chapter at a time ----
// Started from nothing (v1.24): what you had before rests until the career ends
const resting = (id) => !!C.career && (C.career.rests || []).includes(id);
const RESTS = '<div class="note">It rests during your career: no income, no costs, and it isn\'t for sale. End the career and it\'s as it was.</div>';
const goalNow = (g) => (g.s === 2 ? 'Skipped' : g.s === 1 ? 'Done' : g.of <= 1 ? 'To do' : g.m ? `${money(g.n)} of ${money(g.of)}` : `${g.n} of ${g.of}`);
const steps = (at, of) => `<div class="steps" aria-label="chapter ${Math.min(at, of)} of ${of}">${[...Array(of).keys()].map((k) => `<i class="${k + 1 < at ? 'done' : k + 1 === at ? 'now' : ''}"></i>`).join('')}</div>`;
const said = (who, text) => `<div class="said"><b>${esc(who)}</b><p>${esc(text)}</p></div>`;
// Card Night (v1.29): cards.json is the table as it stands; every press is one request, and the guests have played when the answer comes.
let CT = null, ctHome = '', ctTimer = 0;
const ctAway = new Set();  // the cards of yours you want to change
const ctLoad = async () => { try { CT = JSON.parse(await readData('cards')); } catch (e) { /* being written just now */ } };
async function ctAct(act, arg = '') {
  if (busy) return;
  busy = true;
  const was = CT ? CT.seq : 0, seq = shopSeq = Math.max(Date.now(), shopSeq + 1);
  let text = '';
  try {
    await sendRequest(`${seq}|cards|${act}|${arg}`);
    for (let k = 0; k < 30 && !text; k++) {
      await new Promise((r) => setTimeout(r, 110));
      try { const r = JSON.parse(await readData('results')); if (r.seq === seq) text = r.text; } catch (e) { /* the same */ }
    }
    await ctLoad();
  } catch (e) { text = 'Vice Living didn\'t answer'; }
  busy = false;
  ctAway.clear();
  if (!CT || CT.seq === was || act === 'open' || act === 'openback' || act === 'leave') toast(text || 'One moment', 4000);
  if (location.hash.startsWith('#cards')) cardsView();
}
function ctFlip(k) { ctAway.has(k) ? ctAway.delete(k) : ctAway.add(k); cardsView(); }
const ctChange = () => ctAct('change', String([...ctAway].reduce((m, k) => m | 1 << k, 0)));
async function cardsOpen(home) {
  ctHome = home;
  if (!CT) { page('Card Night', ''); }
  await ctLoad();
  if (!location.hash.startsWith('#cards')) return;
  cardsView();
  clearInterval(ctTimer);
  ctTimer = setInterval(async () => {  // friends come in one after the other
    if (!location.hash.startsWith('#cards')) return clearInterval(ctTimer);
    if (busy || ctAway.size) return;
    const was = CT ? CT.seq : 0;
    await ctLoad();
    if (CT && CT.seq !== was && !busy && location.hash.startsWith('#cards')) cardsView();
  }, 1500);
}
const ctCard = (c) => `<span class="pc ${'dh'.includes(c[1]) ? 'red' : ''}"><b>${c[0] === 'T' ? '10' : c[0]}</b><i>${{ c: '\u2663', d: '\u2666', h: '\u2665', s: '\u2660' }[c[1]]}\ufe0e</i></span>`;
const ctBack = '<span class="pc back"></span>';
function cardsView() {
  const t = CT, home = (C.homes || []).find((x) => x.id === ctHome), place = (C.biz || []).find((x) => x.id === ctHome);
  if ((!t || !t.on) && place) return page('The Back Room', `<div class="note">Five Card Draw with people who do this every night. They play better than your friends, and for more. Once a night, from 8 PM to 5 AM, and you have to be there.</div><div class="sec">What Everybody Brings</div>` +
    ((t && t.bstakes) || [1000, 2500, 5000]).map((v, k) => btn(money(v), `confirm2(this, () => ctAct('openback', '${ctHome}:${k}'), 'Press again to pay')`, k ? 'sv-outline' : '')).join('') + '<div class="note">Walk away from the place, and you\'re out of the game with what you have.</div>', place.name);
  if (!t || !t.on) return page('Card Night', '<div class="note">A few friends come over and sit down with you for Five Card Draw. Everybody brings the same, and what\'s yours at the end goes back with you. Once a day.</div>' +
    (home && C.inHome === home.name ? '<div class="sec">What Everybody Brings</div>' + ((t && t.stakes) || [100, 500, 2000]).map((v, k) => btn(money(v), `confirm2(this, () => ctAct('open', '${ctHome}:${k}'), 'Press again to pay')`, k ? 'sv-outline' : '')).join('') +
      '<div class="note">They sit where your chairs or a sofa are. Leave the house, and the night is over.</div>' : '<div class="note">Go home first: they come to where you are.</div>'), home ? home.name : 'Real Estate');
  const you = t.seats[0] || { cards: [], chips: 0 }, others = t.seats.slice(1), turn = t.yours, live = t.phase === 'first' || t.phase === 'draw' || t.phase === 'second';
  let b = others.map((x) => `<div class="seat ${x.in || t.phase === 'idle' ? '' : 'gone'} ${t.phase === 'done' && x.won ? 'won' : ''}"><div><b>${esc(x.n)}</b>${x.dealer ? '<u>Deals</u>' : ''}<small>${esc(x.did || '')}</small></div>` +
    `<div class="pcs">${x.cards.length ? x.cards.map(ctCard).join('') : x.in && live ? ctBack.repeat(5) : ''}</div><em>${money(x.chips)}</em></div>`).join('') || '<div class="note">They\'re on their way.</div>';
  if (t.phase !== 'idle') b += `<div class="pot"><span>Pot</span><b>${money(t.pot)}</b></div>`;
  if (t.said) b += `<div class="line"><b>${esc(t.said)}</b></div>`;
  if (you.cards.length) {
    b += t.phase === 'draw' && turn ? `<div class="pcs yours">${you.cards.map((c, k) => `<button class="pcb ${ctAway.has(k) ? 'away' : ''}" onclick="ctFlip(${k})">${ctCard(c)}</button>`).join('')}</div>`
      : `<div class="pcs yours ${you.in ? '' : 'gone'}">${you.cards.map(ctCard).join('')}</div>`;
    b += `<div class="line sum"><span>${esc(you.hand)}</span><b>${money(you.chips)}</b></div>`;
  } else b += `<div class="line sum"><span>Your chips</span><b>${money(you.chips)}</b></div>`;
  if (t.phase === 'draw' && turn) b += '<div class="note">Pick the cards you want to change.</div>' + btn(ctAway.size ? `Change ${ctAway.size === 1 ? '1 card' : ctAway.size + ' cards'}` : 'Keep Them All', 'ctChange()');
  else if (turn) b += btn(t.call ? `Call · ${money(t.call)}` : 'Check', `ctAct('call')`) + (t.canRaise ? btn(`${t.call ? 'Raise' : 'Bet'} · ${money(t.call + t.bet)}`, `ctAct('raise')`, 'sv-outline') : '') + (t.call ? btn('Fold', `ctAct('fold')`, 'sv-outline') : '');
  else if (you.chips <= 0) b += btn(`Bring ${money(t.stake)} More`, `confirm2(this, () => ctAct('again'), 'Press again to pay')`);
  else if (others.length) b += btn(t.phase === 'idle' ? 'Deal' : 'Next Hand', `ctAct('deal')`);
  b += btn('Call It a Night', `confirm2(this, () => ctAct('leave'), '${live && you.in ? 'Press again: this hand is lost' : t.back ? 'Press again to get up' : 'Press again: everybody goes home'}')`, 'sv-outline');
  page(t.back ? 'The Back Room' : 'Card Night', b, `Five Card Draw · ${money(t.stake)} each`);
}
// The two of you (v1.29): how it's going, what moved it lately, the evening you've planned, and presents.
function usView() {
  const u = C.us, name = C.liveName;
  if (!u) return page('You Two', u === false ? '<div class="note">Feelings are off. Turn them on in Settings, under At Home.</div>' : '<div class="note">Nobody lives with you yet. Ask them on the page of a home of yours.</div>', 'Real Estate');
  const go = (act, id, doing, label, cls) => btn(label, `ask('us','${act}','${id}','${doing}')`, cls), d = u.date;
  let b = bar('How it\'s going', u.word, u.now / 100, u.level < 2 ? 'low' : '') + `<div class="note">${['They keep out of your way. A present, a meal or an evening together helps.', 'It has been better between you two.', 'You two get along.', 'They\'re glad you\'re around, and bring something home for you now and then.', 'It doesn\'t get better than this.'][u.level]}</div>`;
  if (d) {
    const what = d.kind === 'out' ? `A night out at ${d.place}` : 'Dinner at home';
    b += `<div class="sec">${d.state === 'asked' ? `${esc(name)} asks` : d.today ? 'Tonight' : 'Tomorrow'}</div>` + `<div class="line"><b>${esc(what)}</b></div><div class="note">Any time from 18:00 to 23:00.</div>`;
    b += d.state === 'asked' ? go('yes', '', 'Answering', 'I\'ll Be There') + go('no', '', 'Answering', 'Not Tonight', 'sv-outline')
      : (d.steps || []).map(([t, done]) => `<div class="line"><b>${done ? '✓' : '○'}</b> ${esc(t)}</div>`).join('') + btn('Call It Off', `confirm2(this, () => ask('us','calloff','','Calling it off'), 'Press again: no evening together')`, 'sv-outline');
  } else b += '<div class="sec">An Evening Together</div>' + go('date', 'in', 'Asking', 'Dinner at Home') + (u.out ? go('date', 'out', 'Asking', 'A Night Out at a Place of Yours') : '<div class="note">Own a restaurant, a bar or a club, and you can take them there too.</div>');
  b += '<div class="sec">A Present</div>' + (u.gave ? '<div class="note">One present a day is plenty.</div>'
    : (u.gifts || []).map(([n, price], k) => btn(`${n} · ${money(price)}`, `confirm2(this, () => ask('us','gift','${k}','Sending it'), 'Press again to pay')`, 'sv-outline')).join(''));
  if ((u.moments || []).length) b += '<div class="sec">Lately</div>' + u.moments.map(([t, by]) => `<div class="line sum"><span>${esc(t)}</span><b>${by > 0 ? '▲' : '▼'}</b></div>`).join('');
  page('You Two', b, `You and ${name}`);
}
// How you're doing and what you've learned (v1.26): the needs, the skills with what each is worth, and the switch for both.
function youView() {
  const m = C.me || {}, sw = btn(C.needs ? 'Turn Needs and Skills Off' : 'Turn Needs and Skills On', `ask('homes','needs','','Changing')`, 'sv-outline');
  if (!C.needs) return page('Needs and Skills', '<div class="note">Food, sleep, hygiene and fun run down with the clock, and your homes fill them up. What you do often, you get better at.</div>' + sw);
  if (!m.who) return page('Needs and Skills', none('Only Jason and Lucia have these: play as one of them.') + sw);
  const need = (m.needs || []).map(([n, v]) => bar(n, v + '%', v / 100, v <= 20 ? 'low' : '')).join('');
  const skill = (m.skills || []).map(([n, l, p, worth, how]) => bar(n, l >= 5 ? 'Level 5, the best there is' : l ? 'Level ' + l : 'Just starting', p / 100) + `<div class="note">${esc(worth || how)}</div>`).join('');
  return page('Needs and Skills', `<div class="sec">${m.who}'s Needs</div>` + need + '<div class="note">They run down with the clock and your homes fill them up. Shifts pay 10% more while you feel great.</div>' + (C.needsHard ? ((C.needsCost || []).length ? C.needsCost : ['Hard mode: a need that is nearly empty costs you something until you see to it.']).map((t) => `<div class="note">${esc(t)}</div>`).join('') : '') +
    `<div class="sec">${m.who}'s Skills</div>` + skill + '<div class="note">You learn by doing, a little every day.</div>' + sw, (C.feel || '').split('. ')[0]);
}
const bar = (name, right, part, cls) => `<div class="stock ${cls || ''}"><div class="line sum"><span>${name}</span><b>${right}</b></div><i><b style="width:${Math.max(0, Math.min(100, Math.round(part * 100)))}%"></b></i></div>`;
function workView(k) {  // a shift for somebody else
  if (k.shift) return page('Your Shift', said('Now', k.shift) + '<div class="note">It\'s marked on the map. Three orders make a shift.</div>' +
    btn('Stop working', `confirm2(this, () => ask('career','quit','x','Stopping'), 'Press again to stop')`, 'sv-outline'));
  return page('Find Work', '<div class="note">They need somebody for deliveries today: three orders in your own car, and a tip when you\'re quick.</div>' +
    ((k.work || []).map((w) => `<div class="sec">${esc(w[2])}</div><div class="line"><b>${esc(w[1])}</b> · about ${money(w[3])} an order</div>` + btn('Work here', `ask('career','work',${attrId(w[0])},'Asking')`)).join('') ||
      '<div class="empty">Nobody near you needs help today.</div>') + btn('Look around here', `ask('career','jobs','x','Looking')`, 'sv-outline'), bank());
}
// ---- What now? (v1.28): what needs you today, and what you could do next: [title, what about it, the app it's in] ----
function nowLists() {
  const homes = (C.homes || []).filter((x) => x.owned && !resting(x.id)), biz = (C.biz || []).filter((x) => x.owned && !resting(x.id)), e = eco(), k = C.crime || {}, d = C.deal || {}, b = C.burg || {};
  const have = (C.cash || 0) + (C.bank || 0), mine = (k.places || []).filter((x) => x.own), need = [], next = [], N = (t, l, app) => need.push([t, l, app]), X = (t, l, app) => next.push([t, l, app]);
  const cheapest = (l, p) => l.filter((x) => p(x) > 0).sort((x, y) => p(x) - p(y))[0];
  if (C.word) N(C.word.kind === 'pay' ? 'Somebody offers you money' : `${C.word.name}: ${C.word.pct}% less`, C.word.kind === 'pay' ? `To stay away from ${C.word.area} tonight.` : 'For you, and only till midnight.', C.word.kind === 'home' ? 'Real Estate' : C.word.kind === 'biz' ? 'Businesses' : 'Underworld');
  for (const x of mine) if (x.raid) N(`Raid on ${x.name}`, `In about ${x.raid} minute${x.raid === 1 ? '' : 's'}. Get the goods out first.`, 'Underworld');
  for (const x of mine) if (x.back) N(`They want ${x.name} back`, 'The old crew is on its way. Be there, or pay.', 'Underworld');
  if (e.overdue > 0) N(`${money(e.overdue)} overdue`, 'It grows 5% a day. Pay it under Books and Loans.', 'Real Estate');
  for (const [n, v] of (C.needs && C.me && C.me.needs) || []) if (v < 25) N(`${n}: ${v}%`, { Food: 'Eat something: at your fridge or stove, or in any restaurant.', Sleep: 'Go to bed, at home or in a motel.', Hygiene: 'Take a shower at home.', Fun: 'Watch TV, play something, or throw a party.' }[n] || 'Look after it at home.', 'Home');
  for (const x of biz) if (x.shut) N(`${x.name} is closed`, `The police shut it for ${x.shut} day${x.shut === 1 ? '' : 's'} more. A lawyer keeps that from happening.`, 'Underworld');
  for (const x of biz) if (!x.shut && x.stock !== undefined && x.stock < 25) N(`${x.name} runs out`, `Stock is at ${x.stock}%. Bring some, or send for it.`, 'Businesses');
  for (const x of biz) for (const w of x.staff || []) {  // (v1.30)
    if (w[9]) N(`${w[0]} took from the till`, `At ${x.name}. Let them go, or give them a second chance.`, 'Businesses');
    else if (w[8]) N(`${w[0]} asks for a raise`, `At ${x.name}. Answer on the Staff page.`, 'Businesses');
    else if (w[7] < 25) N(`${w[0]} is about to quit`, `At ${x.name}. A bonus helps, and so does a word in person.`, 'Businesses');
  }
  for (const x of homes) if (x.ten && x.ten.want) N(`${x.ten.n} has a question`, `About ${x.name}: ${x.ten.want[1]}.`, 'Real Estate');
  if ((k.heat || 0) >= 60) N(`Heat: ${k.heat} of 100`, 'Stay quiet for a few days, or pay somebody to look away.', 'Underworld');
  const ready = mine.filter((x) => x.stock > 0 && x.full && x.stock >= x.full);
  if (ready.length) N(`${ready[0].name} is full`, `${money(ready[0].stock)} of goods wait for a buyer.`, 'Underworld');
  if (b.loot > 0) N('Things to sell', `A fence pays ${money(b.loot)} for what you took.`, 'Underworld');
  if (d.dirty >= 1000) N(`${money(d.dirty)} of dirty money`, 'Wash it through your businesses: an arrest takes a part of it.', 'Underworld');
  const plan = C.us && C.us.date;
  if (plan && plan.state === 'asked') N(`${C.liveName} asks you something`, `${plan.kind === 'out' ? `A night out at ${plan.place}` : 'Dinner at home'} tonight? Answer on your home's page.`, 'Real Estate');
  if (plan && plan.state === 'yes' && plan.today) N(`${C.liveName} expects you tonight`, plan.kind === 'out' ? `Take them out to ${plan.place}, from 18:00 to 23:00.` : 'Dinner at home, from 18:00 to 23:00.', 'Real Estate');
  for (const x of homes) if (x.repair < 100) { N(`${x.name} needs work`, `${x.repair}% done. Every repair adds to what it's worth.`, 'Real Estate'); break; }
  const c = C.career || {}, goal = c.on && (c.goals || []).find((g) => !g.s && !(g.n >= g.of));
  if (goal) X(goal.t, `Chapter ${c.ch}: ${goal.h}`, 'Career');
  if (!homes.length) { const h = cheapest((C.homes || []).filter((x) => !x.owned && !x.lot && !x.rv), (x) => x.price); if (h) X('A home of your own', `${h.name}: ${money(h.price)}${h.down ? `, or ${money(h.down)} down` : ''}. A motel room does for now.`, 'Real Estate'); }
  if (!(C.cars || []).length) { const p = cheapest(C.projects || [], (x) => x.ask); X('Something to drive', p ? `One to fix up: ${p.name}, ${money(p.ask)}. Fixed, it sells for about ${money(p.flip)}.` : 'Have one brought to your door.', 'Cars'); }
  const shop = (C.biz || []).filter((x) => !x.owned && x.price <= Math.max(have, 1) && x.income > 0).sort((x, y) => y.income / y.price - x.income / x.price)[0];
  if (shop) X(biz.length ? 'One more business' : 'Your first business', `${shop.name} in ${shop.area}: ${money(shop.price)}, about ${money(shop.income)} a day.`, 'Businesses');
  else if (!biz.length) { const s = cheapest((C.biz || []).filter((x) => !x.owned), (x) => x.price); if (s) X('Save for a business', `The cheapest is ${s.name}: ${money(s.price)}, about ${money(s.income)} a day.`, 'Businesses'); }
  if (d.on && d.people && d.step <= 5 && d.goal) X(`Dealing: ${d.name}`, `${d.n} of ${d.goal} ${d.what}.`, 'Underworld');
  if (homes.length && !C.liveAt) X(`Move in with ${C.liveName || 'your partner'}`, 'You two live together, talk, and meet up at home.', 'Real Estate');
  if (homes.length && !(C.pets || []).length) X('A pet for the house', 'Dogs, cats and stranger ones. Pick a coat and a name.', 'Pets');
  if (homes.length && C.mine && C.mine.slots && !C.mine.list.length) X('Your own pictures on the wall', 'Put photos of yours in a folder on your PC, and hang them in the game.', 'Furniture');
  if (homes.length && !(C.designs || []).length) X('Make the place yours', 'Move, swap and buy furniture with a free camera, or start with a ready-made design.', 'Rearrange House');
  if (!c.on && !c.nothing) X('A career', 'Eight chapters, from $500 to the whole city. Every one pays.', 'Career');
  if (b.on && b.people && !b.loot) X('A house at night', 'Other people\'s houses are quiet from 9 PM to 5 AM.', 'Underworld');
  return [need, next];
}
function nowPage() {
  const [need, next] = nowLists(), line = (x) => `<a class="card now" href="#now"><div class="grow"><div class="t"><b>${esc(x[0])}</b><span>${esc(x[2])}</span></div><div class="l">${esc(x[1])}</div></div></a>`;
  page('What Now?', (need.length ? '<div class="sec">Needs You</div>' + need.slice(0, 6).map(line).join('') : '<div class="line">Nothing needs you today.</div>') +
    '<div class="sec">You Could</div>' + next.slice(0, 7).map(line).join(''), bank());
}
VIEWS.career = function (h) {
  const k = C.career || {};
  if (h[0] === 'now') return nowPage();
  if (h[0] === 'name' || h[0] === 'names') return namesView(h);
  if (!k.on) {
    const own = (C.homes || []).some((x) => x.owned) || (C.biz || []).some((x) => x.owned);
    return page('Career', row('#now', 'What Now?', nowLists()[0].length ? nowLists()[0].length + ' need you' : '') + nameRow() + steps(0, k.of || 8) + '<div class="price">From $500 to the whole city</div>' +
      '<div class="line">Eight chapters: a motel room, a wreck to fix, a home, a business, and somebody who wants yours. Every chapter pays. You can stop any time and keep all of it.</div>' +
      '<div class="sec">Start with what you have</div><div class="note">Your money, homes and businesses stay as they are, and what you own already counts.</div>' +
      btn('Start My Career', `ask('career','start','have','Starting')`, own ? '' : 'sv-outline') +
      '<div class="sec">Start from nothing</div><div class="note">$500 and your clothes. Your money is put aside and what you own rests: it earns nothing, costs nothing and can\'t be sold. All of it comes back when you end the career.</div>' +
      btn('Start From Nothing', `confirm2(this, () => ask('career','start','nothing','Putting your money aside'), 'Press again to start')`, own ? 'sv-outline' : ''), bank());
  }
  const goals = k.goals || [], crane = k.crane || [];
  if (h[0] === 'work') return workView(k);
  if (h[0] === 'goal') {
    const g = goals.find((x) => x.id === h[1]);
    if (!g) return page('Done', '<div class="empty">That chapter is over.</div>');
    return page(g.t, `<div class="price">${goalNow(g)}</div>` + (g.of > 1 && !g.s ? bar('So far', Math.round(100 * g.n / g.of) + '%', g.n / g.of) : '') + `<div class="line">${esc(g.h)}</div>` +
      (g.id === 'work' && !g.s ? row('#work', 'Find Work', k.shift ? 'On a shift' : '') : '') +
      (!g.s ? btn('Skip this goal', `confirm2(this, () => askBack('career','skip',${attrId(g.id)},'Skipping'), 'Press again: its share of the pay is gone')`, 'sv-outline') : ''), `Chapter ${k.ch}`);
  }
  if (h[0] === 'crane') {
    return page('Crane', '<div class="note">Crane\'s places cost more than they\'re worth as long as Crane\'s people stand at the door. Send them away: the price drops each time, once a day per place. They\'re marked on the map, and for sale in the Businesses app.</div>' +
      crane.map((c) => { const x = (C.biz || []).find((y) => y.id === c[0]) || {}; return `<div class="sec">${esc(x.area || '')}</div>` +
        (c[2] ? `<div class="line"><b>${esc(x.name || '')}</b> · ${c[2] === 1 ? 'yours now' : 'gone'}</div>` : `<div class="line sum"><b>${esc(x.name || '')}</b><span>${money(x.price || 0)}</span></div><div class="note">${c[1]}% of its price · ${c[3] ? 'three of Crane\'s people at the door' : 'nobody at the door today'}</div>`); }).join(''),
      `${crane.filter((c) => c[2]).length} of ${crane.length} taken`);
  }
  if (h[0] === 'story') {
    return page('The Story So Far', (k.story || []).map((s, i) => `<div class="line sum"><span>${i + 1}. ${i + 1 > k.ch ? '…' : esc(s[0])}</span><b>${i + 1 < k.ch ? (s[2] ? 'Day ' + s[2] : 'Done') : i + 1 === k.ch ? 'Now' : ''}</b></div>`).join('') +
      '<div class="sec">Stop the career</div><div class="note">' + (k.fresh ? 'The money you put aside comes back, and what you owned before works again. ' : '') + 'You keep everything you got.</div>' +
      btn('End My Career', `confirm2(this, () => askBack('career','stop','x','Ending it'), 'Press again to end it')`, 'sv-destructive'));
  }
  const over = k.ch > k.of;
  return page(over ? 'The Whole City' : k.title, row('#now', 'What Now?', nowLists()[0].length ? nowLists()[0].length + ' need you' : '') + steps(k.ch, k.of) + said('Marisol', k.say || '') +
    (over ? '' : `<div class="sec">To do · pays ${money(k.pay)}</div>` + goals.map((g) => `<a class="row goal${g.s ? ' done' : ''}" href="#goal/${g.id}"><span class="tick">${g.s === 1 ? '✓' : ''}</span><span class="grow">${esc(g.t)}</span><span class="r">${g.s || g.of > 1 ? goalNow(g) : ''}</span><span class="chev">›</span></a>`).join('')) +
    '<div class="sec">More</div>' + row('#work', 'Find Work', k.shift ? 'On a shift' : '') + nameRow() +
    (crane.length ? row('#crane', 'Crane', crane.some((c) => !c[2]) ? `${crane.filter((c) => !c[2]).length} places left` : 'Gone') : '') +
    row('#story', 'The Story So Far', ''), (over ? '' : `Chapter ${k.ch} of ${k.of} · `) + money(Math.max(0, C.cash || 0) + Math.max(0, C.bank || 0) + Math.max(0, C.leonida || 0)));
};

// ---- Underworld (v1.24): hideouts, cars to order, protection ----
VIEWS.crime = function (h) {
  const k = C.crime || {}, all = k.places || [], mine = all.filter((x) => x.own), shops = k.shops || [], late = shops.filter((x) => x[4]);
  const hideRow = (x) => row('#hide/' + x.id, x.name, x.back ? 'They want it back' : x.raid ? 'Raid coming' : x.own ? (x.stock ? money(x.stock) + ' ready' : 'Yours') : x.area);
  if (h[0] === 'hide') {
    const x = all.find((y) => y.id === h[1]);
    if (!x) return page('Gone', '');
    const id = attrId(x.id);
    let b = `<div class="line">${esc(x.kind)} · ${esc(x.area)}${x.crew === 'Independent' ? '' : ' · ' + esc(x.crew)}</div>`;
    if (x.own) {
      if (x.back) b += said(x.crew + ' want it back', 'Their people stand there, and nothing is made. Go there and send them away. After three nights the goods are gone.');
      if (x.raid) b += said('The police are coming', `In about ${x.raid} minute${x.raid === 1 ? '' : 's'}. Be there first, take the goods out, and lose them.`);
      b += bar('Product', `${money(x.stock)} of ${money(x.full)}`, x.stock / x.full, x.stock >= x.full ? 'low' : '') +
        `<div class="note">It makes ${money(x.day)} a day, and four days' worth fits in it.</div>`;
      b += k.run ? said('The goods', k.run) + btn('Throw the goods away', `confirm2(this, () => ask('crime','stoprun','x','Stopping'), 'Press again: the goods are lost')`, 'sv-outline')
        : x.back || x.raid ? '' : x.stock ? btn('Take it to a buyer · ' + money(x.stock), `ask('crime','sell',${id},'Finding a buyer')`) + btn('Send somebody · ' + money(x.stock * 0.6), `ask('crime','send',${id},'Sending somebody')`, 'sv-outline') : '';
      b += btn(x.map ? 'Take It Off the Map' : 'Show on the Map', `ask('crime','map',${id},'Marking it')`, 'sv-outline') +
        btn('Give it up · ' + money(x.setup / 2), `confirm2(this, () => askBack('crime','drop',${id},'Giving it up'), 'Press again to give it up')`, 'sv-destructive');
    } else {
      b += `<div class="price">${money(x.setup)} to run it</div><div class="line">Makes ${money(x.day)} a day</div><div class="note">${esc(x.about)}</div>` +
        (x.clear ? '<div class="note">Nobody is left there today. It\'s yours if you pay for it before midnight, while you\'re there.</div>'
          : '<div class="note">Go there and clear out the people who run it, then take it over: in the middle of the place, or from this page. Bring something to shoot with.</div>') +
        btn(x.map ? 'Take It Off the Map' : 'Show on the Map', `ask('crime','map',${id},'Marking it')`, x.clear ? 'sv-outline' : '') +
        (x.clear ? btn('Take It Over · ' + money(x.setup), `confirm2(this, () => ask('crime','take',${id},'Looking around'), 'Press again to pay')`) : '');
    }
    return page(x.name, b, bank());
  }
  if (h[0] === 'crew') {
    const list = all.filter((x) => x.crew === h[1]);
    return page(h[1], list.map(hideRow).join(''), `${list.length} hideouts`);
  }
  if (h[0] === 'hideouts') {
    return page('Hideouts', (mine.length ? '<div class="sec">Yours</div>' + mine.map(hideRow).join('') : '<div class="note">Every gang in Leonida has places where the money is made. Clear one out and it can make money for you.</div>') +
      '<div class="sec">Who runs the rest</div>' + [...groups(all, 'crew')].map(([c, v]) => row('#crew/' + encodeURIComponent(c), c, `${v.filter((x) => x.own).length} of ${v.length}`)).join(''), bank());
  }
  if (h[0] === 'cars') {
    return page('Car Orders', '<div class="note">Three cars that somebody wants today. Take one off the street, anywhere, and leave it at the garage on the map. No dents: a battered one brings half.</div>' +
      (k.car ? said('The car', k.car) : '') +
      ((k.orders || []).map((o) => `<div class="line sum"><span><b>${esc(o[0])}</b>${o[1] ? '<br><small>Seen in ' + esc(o[1]) + '</small>' : ''}</span><b>${o[3] === 1 ? 'Sold' : o[3] === 2 ? 'On its way' : money(o[2])}</b></div>`).join('') ||
        '<div class="empty">Nobody has asked for a car yet. Drive around for a while: buyers want what they see on the street.</div>') +
      '<div class="note">New ones come every day at midnight.</div>', bank());
  }
  if (h[0] === 'shops') {
    return page('Protection', (shops.length ? '<div class="sec">They pay you</div>' + shops.map((s) => `<div class="line sum"><b>${esc(s[1])}</b><span>${s[4] ? 'Hasn\'t paid' : money(s[3]) + ' a night'}</span></div><div class="note">${esc(s[2])}</div>` +
        (s[4] ? btn(k.visit === s[0] ? 'They\'re waiting: it\'s on the map' : 'Pay them a visit', `ask('crime','late',${attrId(s[0])},'Marking it')`) : btn('Leave them alone', `confirm2(this, () => ask('crime','leave',${attrId(s[0])},'Letting them go'), 'Press again to let them go')`, 'sv-outline'))).join('')
      : '<div class="note">A shop pays you every night, and nobody else bothers it. You talk to the owner yourself, at the door. A gun on show helps, and some still say no.</div>') +
      (shops.length < (k.most || 6) ? '<div class="sec">Shops near you</div>' + (k.near || []).map((s) => `<div class="line sum"><b>${esc(s[1])}</b><span>${money(s[3])} a night</span></div>` +
        btn(k.visit === s[0] ? 'On the map: go there' : 'Offer protection', `ask('crime','offer',${attrId(s[0])},'Marking it')`, 'sv-outline')).join('') + btn('Look around here', `ask('crime','look','x','Looking')`) : ''),
      `${shops.length} of ${k.most || 6} · ${money(k.night || 0)} a night`);
  }
  if (h[0] === 'deal') return h[1] === 'corners' ? cornersPage() : h[1] === 'corner' ? cornerPage(+h[2]) : dealPage(k);
  if (h[0] === 'dirty') return dirtyPage(k);
  if (h[0] === 'burg') return burgPage(h[1]);
  if (h[0] === 'clean') return cleanPage(h[1]);
  const D = C.deal || {};
  const heat = k.heat || 0, open = (k.orders || []).filter((o) => o[3] !== 1).length, ready = mine.reduce((n, x) => n + x.stock, 0);
  return page('Underworld', bar('Heat', heat < 20 ? 'Quiet' : heat < 50 ? 'They ask questions' : heat < 80 ? 'They watch you' : 'They\'re coming', heat / 100, heat < 20 ? '' : heat < 50 ? 'low' : 'hot') +
    wordCard('pay') + (k.run ? said('The goods', k.run) : '') + (k.car ? said('The car', k.car) : '') +
    mine.filter((x) => x.raid || x.back).map((x) => row('#hide/' + x.id, x.name, x.raid ? `Raid in ${x.raid} min` : 'They want it back')).join('') +
    (D.on ? row('#deal', 'Dealing', (D.own || []).some((o) => o[5]) ? 'Trouble at a corner' : D.corner ? 'On your corner' : D.meet ? 'On the map' : D.name || 'At the top') : '') + (D.dirtyOn ? row('#dirty', 'Dirty Money', money(D.dirty || 0)) : '') +
    (C.burg && C.burg.on ? row('#burg', 'Burglary', C.burg.job ? 'On the map' : C.burg.loot ? money(C.burg.loot) + ' to sell' : '') : '') +
    (C.clean && C.clean.on ? row('#clean', 'Clean-Up', C.clean.in ? `${C.clean.done} of ${C.clean.all} done` : C.clean.job ? 'On the map' : C.clean.today ? 'Tomorrow again' : '') : '') +
    row('#hideouts', 'Hideouts', mine.length ? (ready ? money(ready) + ' ready' : `${mine.length} yours`) : 'None yet') +
    row('#cars', 'Car Orders', open ? `${open} open` : (k.orders || []).length ? 'All sold' : '') +
    row('#shops', 'Protection', late.length ? `${late.length} hasn\'t paid` : shops.length ? money(k.night) + ' a night' : 'None yet') +
    (heat >= 20 ? '<div class="sec">The police</div><div class="note">They can raid a hideout of yours at midnight. Every quiet day helps.</div>' + btn('Make it go away · ' + money(k.bribe), `confirm2(this, () => ask('crime','bribe','x','Making a call'), 'Press again to pay')`, 'sv-outline')
      : '<div class="note">Everything here is against the law. The more you do, the hotter it gets.</div>') +
    (k.lawyer ? btn(k.lawyer[0] ? 'Let Your Lawyer Go' : `Keep a Lawyer \u00b7 ${money(k.lawyer[1])} a night`, `confirm2(this, () => ask('crime','lawyer','x','Making a call'), '${k.lawyer[0] ? 'Press again to let them go' : 'Press again to hire'}')`, 'sv-outline') +
      `<div class="note">${k.lawyer[0] ? `Your lawyer gets ${money(k.lawyer[1])} every midnight.` : 'An arrest costs you bail, your bags and some dirty money.'} With a lawyer it's half the bail, and they can't close a business of yours.</div>` : ''), bank());
};

// ---- The dealer career (v1.28): from a corner to the top ----
function dealPage() {
  const D = C.deal || {}, G = D.goods || [], have = G.reduce((n, g) => n + g[2], 0), busy = D.corner || D.meet;
  let b = D.goal ? bar(D.name, `${D.n} of ${D.goal} ${D.what}`, D.n / D.goal, '') : '';
  if (D.corner) b += said('Your corner in ' + D.corner, `${D.sold} sold, ${money(D.made)} made. Put the phone away: people come to you.`) + btn('Call It a Day', "ask('deal','stop','x','Leaving')", 'sv-outline');
  else if (/^The fence/.test(D.meet)) b += said('Your haul', D.meet + '. It\'s on the map.') + '<div class="note">Sell that first.</div>';
  else if (D.meet) b += said(D.run ? 'Your run' : 'Your order', D.meet + '. It\'s on the map.') + btn(D.run ? 'Call Off the Run' : 'Call Off the Order', `confirm2(this, () => ask('deal','stop','x','Calling it off'), 'Press again to call it off')`, 'sv-outline');
  else {
    b += btn('Work This Corner', "ask('deal','corner','x','Looking around')", have ? '' : 'sv-outline') +
      '<div class="note">Stand on a busy street. People come over with an offer: take it, or ask for more and see. Somebody who pays far too much and asks a lot may be a cop.</div>';
    if (D.step >= 2) b += btn('Take a Delivery Run', "ask('deal','run','x','Making a call')", 'sv-outline') + `<div class="note">A package and ${D.stops} stops against the clock. Late pays half.</div>`;
    if (D.step >= 4) b += '<div class="sec">A Big Sale</div>' + btn(`Pack a Bag \u00b7 ${money(D.big[0])}`, `confirm2(this, () => ask('deal','big','buy','Packing the bag'), 'Press again to pay ${money(D.big[0])}')`, 'sv-outline') +
      (D.big[2] ? btn(`From Your Hideout \u00b7 they pay ${money(D.big[3])}`, "ask('deal','big','own','Packing the bag')", 'sv-outline') : '') +
      `<div class="note">After dark only, 20:00 to 5:00. Three of them wait with ${money(D.big[1])} for a packed bag. Now and then it's an ambush: bring a gun.</div>`;
    if (D.step >= 5) b += '<div class="sec">A Shipment</div>' + (D.ship[1] ? `<div class="line">The next one comes in ${D.ship[1]} day${D.ship[1] === 1 ? '' : 's'}</div>` : !D.ship[0] ? `<div class="line">${D.own.length ? 'Your corners are full' : 'You have no corners to fill'}</div>` : btn(`Order a Shipment \u00b7 ${money(D.ship[0])}`, `confirm2(this, () => ask('deal','ship','x','Making a call'), 'Press again to pay ${money(D.ship[0])}')`, 'sv-outline')) +
      '<div class="note">Fetch it, and every corner of yours is full again. The police may hear of it.</div>';
  }
  if (D.step >= 3) b += '<div class="sec">Your People</div>' + row('#deal/corners', 'Your Corners', `${D.own.length} of ${D.most}` + (D.own.some((o) => o[5]) ? ' \u00b7 trouble' : D.own.some((o) => !o[2]) ? ' \u00b7 need bags' : ''));
  b += '<div class="sec">Your Pockets</div>' + G.map((g) => `<div class="line sum"><span><b>${esc(g[1])}</b><br><small>${g[5] ? `Sells for about ${money(g[4])}` : 'Nobody sells you that yet'}</small></span><b>${g[2]}</b></div>` +
    (g[5] && !busy && have + 10 <= D.pocket ? btn(`Order 10 \u00b7 ${money(g[3] * 10)}`, `ask('deal','order','${g[0]}:10','Making a call')`, 'sv-outline') : '')).join('') +
    `<div class="note">You can carry ${D.pocket} bags. You pay when you pick them up, with dirty money first.</div>`;
  return page('Dealing', b, D.dirtyOn ? `Dirty ${money(D.dirty || 0)} \u00b7 ` + bank() : bank());
}
// Burglary (v1.28): list = [id, name, area, kind, metres away]
function burgPage(id) {
  const B = C.burg || {}, D = C.deal || {}, L = B.list || [], fence = /^The fence/.test(D.meet || ''), job = L.find((x) => x[0] === B.job), one = L.find((x) => x[0] === id);
  const away = (m) => m < 950 ? `${Math.max(1, Math.round(m / 50)) * 50} m away` : `${(m / 1000).toFixed(1)} km away`, face = (x) => `/homes/${x[0]}.jpg`;
  const foot = D.dirtyOn ? `Dirty ${money(D.dirty || 0)} \u00b7 ` + bank() : bank();
  if (one && one !== job)
    return page(one[1], hero(face(one), one[1]) + `<div class="price">${esc(one[3])}</div><div class="line">${one[1].includes(one[2]) ? '' : esc(one[2]) + ' \u00b7 '}${away(one[4])}</div>` +
      (B.in ? '<div class="note">Get out of the other one first.</div>' : btn('Pick This House', `ask('burg','go',${attrId(one[0])},'Marking it')`)) +
      `<div class="note">${B.dark ? 'It\'s dark enough now.' : 'Be there between 9 PM and 5 AM.'} Bigger houses have more in them, and more in the safe.</div>`, foot);
  let b = '';
  if (B.loot) b += said('Your haul', fence ? `${money(B.loot)} for you. ${D.meet}: it's on the map.` : `A fence pays ${money(B.loot)} for what you have.`) + (fence ? '' : btn('Call a Fence', "ask('burg','sell','x','Making a call')"));
  if (job) b += hero(face(job), job[1]) + said(job[1], B.in ? 'You\'re in it. Take what fits in the bag and get out.' : B.dark ? 'It\'s on the map, and it\'s dark enough: force the lock at the front door.' : 'It\'s on the map. Be at the front door between 9 PM and 5 AM.') +
    (B.in ? '' : btn('Leave It', "ask('burg','stop','x','Leaving it')", 'sv-outline'));
  const rest = L.filter((x) => x !== job);
  if (rest.length) b += (job ? '<div class="sec">Others</div>' : '') + rest.map((x) => card({ href: '#burg/' + x[0], photo: face(x), title: x[1], price: x[3], line: x[1].includes(x[2]) ? away(x[4]) : `${x[2]} \u00b7 ${away(x[4])}` })).join('');
  if (!B.in) b += btn(L.length ? 'Look for Others' : 'Look for Houses Near You', "ask('burg','find','x','Looking around')", L.length ? 'sv-outline' : '');
  return page('Burglary', b + `<div class="note">After 9 PM you force the lock and take what lies about: TVs, laptops, what's in the drawers, the safe. The bag holds ${B.room}. Running makes noise, and ${B.people ? 'somebody may be asleep' : 'the neighbors listen'}.</div>` +
    `<div class="note">Money you find is yours at once. For the rest a fence pays ${B.share}% of what it's worth. A house you've been in is no use for ${B.days} days.</div>`, foot);
}
// Clean-Up (v1.29): list = [id, name, area, kind, metres away, what it pays]
function cleanPage(id) {
  const B = C.clean || {}, D = C.deal || {}, L = B.list || [], job = L.find((x) => x[0] === B.job), one = L.find((x) => x[0] === id);
  const away = (m) => m < 950 ? `${Math.max(1, Math.round(m / 50)) * 50} m away` : `${(m / 1000).toFixed(1)} km away`, face = (x) => `/homes/${x[0]}.jpg`;
  const foot = D.dirtyOn ? `Dirty ${money(D.dirty || 0)} \u00b7 ` + bank() : bank();
  if (one && one !== job)
    return page(one[1], hero(face(one), one[1]) + `<div class="price">${money(one[5])}</div><div class="line">${one[1].includes(one[2]) ? '' : esc(one[2]) + ' \u00b7 '}${away(one[4])}</div>` +
      (B.in ? '<div class="note">Finish the other one first.</div>' : B.today ? '<div class="note">You did one today. Two in a day, and people would talk.</div>' : btn('Take the Job', `ask('clean','go',${attrId(one[0])},'Marking it')`)) +
      '<div class="note">The front door is open. The clock runs once you\'re inside.</div>', foot);
  let b = bar('Renata trusts you', ['She doesn\'t know you', 'She remembers your name', 'She calls you first', 'She tells her friends', 'She never checks', 'Like family'][B.trust || 0], (B.trust || 0) / (B.most || 5), '');
  if (job) b += hero(face(job), job[1]) + said(job[1], B.in ? `You're in it: ${B.done} of ${B.all} done. Bags out by the front door.` : 'It\'s on the map. Go in by the front door.') +
    (B.in ? '' : btn('Leave It', "ask('clean','stop','x','Leaving it')", 'sv-outline'));
  const rest = L.filter((x) => x !== job);
  if (rest.length) b += (job ? '<div class="sec">Others</div>' : '') + rest.map((x) => card({ href: '#clean/' + x[0], photo: face(x), title: x[1], price: money(x[5]), line: x[1].includes(x[2]) ? away(x[4]) : `${x[2]} \u00b7 ${away(x[4])}` })).join('');
  if (!B.in) b += btn(L.length ? 'Ask for Others' : 'Ask Renata for Work', "ask('clean','find','x','Making a call')", L.length ? 'sv-outline' : '');
  return page('Clean-Up', b + '<div class="note">Somebody had a night nobody should hear about, and the owner is on the way home. Sweep up, pick up, take the bags out, and be gone before the car pulls up.</div>' +
    '<div class="note">Everything spotless pays in full, half of it hardly anything. Now and then something worth money lies in between: that\'s up to you. One house a day.</div>', foot);
}
// Corners of your own (v1.28): own = [number, area, bags, sold last night, made last night, a gang leans on it]
function cornersPage() {
  const D = C.deal || {}, O = D.own || [];
  let b = O.map((o) => row('#deal/corner/' + o[0], o[1], o[5] ? 'A gang wants it' : o[2] ? `${o[2]} bags` : 'Needs bags')).join('') || '<div class="note">Nobody works for you yet.</div>';
  if (O.length < D.most) b += btn(`Put Somebody Here \u00b7 ${money(D.hire)}`, `confirm2(this, () => ask('deal','hire','x','Making a call'), 'Press again to pay ${money(D.hire)}')`) +
    '<div class="note">Stand where they should sell. They get the bags in your pockets, sell every night and keep a third.</div>';
  return page('Your Corners', b + `<div class="note">You can look after ${D.most} corners.</div>`, D.dirtyOn ? `Dirty ${money(D.dirty || 0)} \u00b7 ` + bank() : bank());
}
function cornerPage(i) {
  const D = C.deal || {}, o = (D.own || []).find((x) => x[0] === i);
  if (!o) return cornersPage();
  return page(o[1], (o[5] ? said('A gang wants this corner', 'Nothing gets sold until somebody talks to them, and after three nights it\'s theirs. Go there: tell them to leave, or pay them.') : '') +
    `<div class="line sum"><span>Bags left</span><b>${o[2]} of ${D.pocket}</b></div><div class="line sum"><span>Sold last night</span><b>${o[3]}</b></div><div class="line sum"><span>Your share</span><b>${money(o[4])}</b></div>` +
    btn('Show on the Map', `ask('deal','map','${i}','One moment')`) +
    (o[2] + 10 <= D.pocket ? btn(`Send 10 Bags of ${esc(D.sendWhat)} \u00b7 ${money(D.send)}`, `confirm2(this, () => ask('deal','supply','${i}','Making a call'), 'Press again to pay')`, 'sv-outline') : '') +
    '<div class="note">Bags you bring yourself cost less: order them, then stand beside your seller.</div>' +
    btn('Give Up This Corner', `confirm2(this, () => askBack('deal','letgo','${i}','Making a call'), 'Press again to give it up')`, 'sv-outline'), D.dirtyOn ? `Dirty ${money(D.dirty || 0)}` : bank());
}
function dirtyPage() {
  const D = C.deal || {}, n = D.dirty || 0;
  return page('Dirty Money', `<div class="price">${money(n)}</div><div class="note">What crime brings in is dirty first. It buys what the Underworld sells: bags, hideouts, a favor at the station. For the rest it has to be clean.</div>` +
    '<div class="sec">Through Your Businesses</div>' + (D.places ? `<div class="line">${D.places === 1 ? 'Your business hides' : `Your ${D.places} businesses hide`} up to ${money(D.cap)} a night</div>` + btn('How Much: ' + ['Careful', 'Twice as Much', 'All They Can'][D.push || 0], "ask('deal','push','x','Changing')", 'sv-outline') +
      '<div class="note">Free, every midnight. The more you push through, the more Heat.</div>' : '<div class="note">Buy a business and it cleans some every midnight, for free.</div>') +
    '<div class="sec">Right Now</div>' + (n > 0 ? [...new Set([1000, 5000].filter((v) => v < n))].map((v) => btn(`Clean ${money(v)} \u00b7 you get ${money(v * (100 - D.fee) / 100)}`, `confirm2(this, () => ask('deal','wash','${v}','Making a call'), 'Press again to clean it')`, 'sv-outline')).join('') +
      btn(`Clean All of It \u00b7 you get ${money(Math.floor(n * (100 - D.fee) / 100))}`, `confirm2(this, () => ask('deal','wash','all','Making a call'), 'Press again to clean it all')`, 'sv-outline') : '<div class="note">Nothing to clean.</div>') +
    `<div class="note">Somebody does it at once and keeps ${D.fee}%.</div>`, bank());
}

// ---- Pets (2026-12-20): animals for your homes, shared by Jason and Lucia ----
let PL = null;  // pets.json, read once: [{m model, n name, c category, p price, f fights}]
async function loadPets() {
  try { PL = JSON.parse(await readData('pets')); } catch (e) { PL = []; phone.log('pets: ' + e); }
  render();
}
const PET_CATS = ['Dogs', 'Cats', 'Birds', 'Small Pets', 'Reptiles', 'Farm'];
// Naming (asked 2026-12-20): before buying, or any time after. The name page has a text box (a keyboard types into it once
// it's pressed) and a letter grid for the D-pad / controller, plus ready names to pick from.
let PET_DRAFT = {};  // 'buy:<model>' or 'pet:<i>' -> the name being made
const PET_IDEAS = ['Max', 'Luna', 'Rocky', 'Bella', 'Duke', 'Daisy', 'Bruno', 'Coco', 'Zeus', 'Roxy', 'Tank', 'Lola', 'Biscuit', 'Peanut', 'Mango', 'Kiwi', 'Buddy', 'Scout', 'Pepper', 'Mochi', 'Ziggy', 'Clover', 'Sunny', 'Pickles'];
const petClean = (v) => String(v || '').replace(/[^A-Za-z0-9 '\-]/g, '').replace(/ {2,}/g, ' ').replace(/^ /, '').slice(0, 16);
function petSet(key, v) { PET_DRAFT[key] = petClean(v); const n = document.getElementById('pet-name'); if (n) n.textContent = PET_DRAFT[key] || '—'; const t = document.getElementById('pet-type'); if (t && t.value !== PET_DRAFT[key]) t.value = PET_DRAFT[key]; }
function petKey(key, ch) {
  const v = PET_DRAFT[key] || '';
  if (ch === '<') return petSet(key, v.slice(0, -1));
  if (ch === '_') return petSet(key, v + ' ');
  // the first letter, and the first after a space, in capitals
  petSet(key, v + (v === '' || v.endsWith(' ') ? ch.toUpperCase() : ch.toLowerCase()));
}
function petDone(key) {
  const name = (PET_DRAFT[key] || '').trim();
  if (key.startsWith('car:')) return askBack('garage', 'rename', key.slice(4) + ':' + name, name ? 'Naming it ' + name : 'Back to its own name');
  if (key.startsWith('pet:')) return askBack('pets', 'rename', key.slice(4) + ':' + name, name ? 'Naming ' + name : 'Picking a name');
  if (key === 'addon:') {  // on to its own page: what to put in it is there
    if (!name) return history.back();
    if (busy) return toast('One moment: the last thing is still being done');
    PET_DRAFT[key] = '', MAKING = name;
    const at = '#addons/' + enc(name);  // it couldn't be made (the answer says why): back to the list
    ask('addons', 'make', name, 'Making ' + name).then(() => setTimeout(() => { if (MAKING === name) { MAKING = ''; if (location.hash === at) history.back(); } }, 4000));
    return location.replace(at);
  }
  if (key.startsWith('add:')) {
    const [, what, f, kind] = key.split(':');
    if (!name) return history.back();
    ask('addons', what, decodeURIComponent(f) + '|' + name + '|' + decodeURIComponent(kind), 'Adding ' + name);
    return history.go(kind ? -2 : -1);
  }
  if (key.startsWith('design:')) {
    const x = design(decodeURIComponent(key.slice(7)));
    if (!x || !name) return history.back();
    if (x.f.endsWith(' (before)') && !busy) { ask('homes', 'design', 'name:' + x.f + ':' + name, 'Naming it ' + name); return history.go(-2); }  // it gets a file of its own: back to the list
    return askBack('homes', 'design', 'name:' + x.f + ':' + name, 'Naming it ' + name);
  }
  history.back();  // to the page it was opened from: a step forward made Back come here again
}
// The page a name is made on, for a pet or a car (v1.22)
function namePage(key, ideas, note) {
  const letters = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'.split('');
  return page('Name', `<div class="hero-name" id="pet-name" style="font-size:28px;font-weight:700;text-align:center;margin:8px 0 4px">${esc(PET_DRAFT[key] || '—')}</div>` +
    `<input id="pet-type" maxlength="16" value="${esc(PET_DRAFT[key] || '')}" placeholder="Type a name (keyboard)" style="width:100%;font-size:18px;padding:8px;margin-bottom:8px" oninput="petSet('${key}', this.value)">` +
    '<div class="keys">' +
    letters.map((c) => `<button class="sv-outline" style="padding:8px 0;font-size:18px" onclick="petKey('${key}','${c}')">${c}</button>`).join('') +
    `<button class="sv-outline" style="padding:8px 0;font-size:14px" onclick="petKey('${key}','_')">Space</button>` +
    `<button class="sv-outline" style="padding:8px 0;font-size:14px;grid-column:span 2" onclick="petKey('${key}','<')">⌫ Delete</button></div>` +
    btn('Done', `petDone('${key}')`) +
    '<div class="sec">Or pick one</div>' + ideas.map((n) => btn(n, `petSet('${key}','${n}');petDone('${key}')`, 'sv-outline')).join('') +
    `<div class="note">${note}</div>`);
}
const DESIGN_IDEAS = ['Beach House', 'Party Pad', 'Cozy', 'Minimal', 'Neon', 'Family Home', 'Bachelor Pad', 'Vice Classic'];
const CAR_IDEAS = ['Daily', 'Weekend', 'Getaway', 'Beach Car', 'Track Toy', 'Showpiece', 'Old Faithful', 'Spare', 'Road Trip', 'Sunday', 'Work', 'Night Rider'];
VIEWS.pets = function (h) {
  if (!PL) { page('Pets', '<div class="empty">Opening the pet shop…</div>'); loadPets(); return; }
  const mine = C.pets || [];
  const photo = (m) => APP.photos + m + '.jpg';
  if (h[0] === 'name') {  // name/<buy|pet>/<model|i>
    const key = h[1] + ':' + h[2];
    if (PET_DRAFT[key] === undefined) PET_DRAFT[key] = h[1] === 'pet' ? ((mine.find((y) => String(y.i) === h[2]) || {}).n || '') : '';
    return namePage(key, PET_IDEAS, 'Leave it empty and a name is picked for you.');
  }
  // Coats (v1.21): each kind's own looks, as pictures. A photo that isn't there falls back to its number.
  const coats = (m, n, on, href) => tiles([...Array(n).keys()].map((k) => tile({ href: href(k), act: `event.preventDefault(); picked = '${href(k)}'; location.replace(picked)`,
    photo: photo(m + '.' + k), title: 'Coat ' + (k + 1), mark: String(k + 1), bare: true, on: k === on })), 'swatches');
  if (h[0] === 'groom') {  // groom/<i>/<coat>
    const x = mine.find((y) => String(y.i) === h[1]), k = x && PL.find((y) => y.m === x.m);
    if (!k) return page('Gone', '');
    const on = h[2] === undefined ? Math.max(0, x.o) : Number(h[2]);
    return page('Groomer', hero(photo(x.m + '.' + on), x.n, photo(x.m)) + `<div class="price">Coat ${on + 1}</div>` +
      (on === x.o ? '<div class="note">What ' + esc(x.n) + ' has now.</div>' : btn('Get this coat · $120', `confirm2(this, () => ask('pets','coat','${x.i}:${on}','Off to the groomer'), 'Press again to pay')`)) +
      `<div class="sec">${k.o} coats</div>` + coats(x.m, k.o, on, (c) => `#groom/${x.i}/${c}`), bank());
  }
  if (h[0] === 'move') {  // move/<i>: any home of yours
    const x = mine.find((y) => String(y.i) === h[1]);
    if (!x) return page('Gone', '');
    return page('Move ' + x.n, (C.petHomes || []).filter((y) => y[1] !== x.h).map((y) => btn(y[1], `askBack('pets','moveto','${x.i}:${esc(y[0])}','Moving')`, 'sv-outline')).join('') ||
      '<div class="empty">You have no other home a pet can live in.</div>', x.h ? 'Lives at ' + x.h : '');
  }
  if (h[0] === 'pet') {
    const x = mine.find((y) => String(y.i) === h[1]);
    if (!x) return page('Gone', '');
    const kind = PL.find((y) => y.m === x.m) || {};
    let b = hero(photo(kind.o > 1 && x.o >= 0 ? x.m + '.' + x.o : x.m), x.n, photo(x.m)) + `<div class="line">${esc(x.k)}</div>` +
      `<div class="price">${x.a ? 'With you' : 'At ' + esc(x.h)}</div>` +
      (x.f ? '<div class="note">Joins your fights. It can\'t get hurt.</div>' : '');
    b += x.a ? (x.h ? btn('Send ' + x.n + ' home', `ask('pets','home','${x.i}','Sending home')`) : '<div class="note">No home yet: buy one and ' + esc(x.n) + ' lives there.</div>')
             : btn('Bring ' + x.n + ' to me', `ask('pets','along','${x.i}','Calling')`);
    if (C.inHome && C.inHome !== x.h) b += btn('Live in ' + C.inHome, `ask('pets','movehere','${x.i}','Moving')`, 'sv-outline');
    if (kind.o > 1) b += row('#groom/' + x.i, 'Coat', x.o >= 0 ? `${x.o + 1} of ${kind.o}` : kind.o + ' to choose from');
    if ((C.petHomes || []).some((y) => y[1] !== x.h)) b += row('#move/' + x.i, 'Move to Another Home', '');
    b += btn('Rename ' + x.n, `PET_DRAFT['pet:${x.i}']=undefined;location.hash='#name/pet/${x.i}'`, 'sv-outline');
    b += btn('Give away', `confirm2(this, () => ask('pets','rehome','${x.i}','Giving away'), 'Press again to give away')`, 'sv-destructive');
    b += '<div class="note">Near your pet, E / D-pad right pets it. Hold to send it home, or to take it with you (three at a time).</div>';
    return page(x.n, b, bank());
  }
  if (h[0] === 'mine') {
    return page('My Pets', mine.map((x) => card({ href: '#pet/' + x.i, photo: photo(x.m), title: x.n, price: x.a ? 'With you' : 'At ' + x.h, line: x.k })).join('') ||
      none('Your pets are listed here: name them, send them home or bring them along.', 'See the Pet Shop'), `${mine.length} pet${mine.length === 1 ? '' : 's'}`);
  }
  if (h[0] === 'kind') {
    const x = PL.find((y) => y.m === h[1]);
    if (!x) return page('Gone', '');
    const named = PET_DRAFT['buy:' + x.m] || '', coat = x.o > 1 ? Number(h[2] || 0) : '';
    return page(x.n, hero(photo(x.o > 1 ? x.m + '.' + coat : x.m), x.n, photo(x.m)) + `<div class="line">${esc(x.c)}</div><div class="price">${money(x.p)}</div>` +
      btn(named ? 'Name: ' + named : 'Choose a name', `location.hash='#name/buy/${x.m}'`, 'sv-outline') +
      btn('Buy · ' + money(x.p), `confirm2(this, () => { ask('pets','buy','${x.m}:' + (PET_DRAFT['buy:${x.m}'] || '') + ':${coat}','Buying'); PET_DRAFT['buy:${x.m}'] = ''; }, 'Press again to buy')`) +
      (x.o > 1 ? `<div class="sec">${x.o} coats</div>` + coats(x.m, x.o, coat, (c) => `#kind/${x.m}/${c}`) : '') +
      `<div class="note">${x.f ? 'Joins your fights on your side. ' : ''}It can't get hurt, and it never runs off. ` +
      (C.inHome ? `It lives at ${esc(C.inHome)}, and comes with you now.` : 'It comes with you now, and lives in your first home.') + '</div>', bank());
  }
  if (h[0] === 'cat') {
    const list = PL.filter((x) => x.c === h[1]).sort((a, b) => a.p - b.p || a.n.localeCompare(b.n));
    return page(h[1], list.map((x) => card({ href: '#kind/' + x.m, photo: photo(x.m), title: x.n, price: money(x.p), line: x.f ? 'Joins your fights' : '' })).join(''), `${list.length} for sale · ${bank()}`);
  }
  const cats = groups(PL, 'c');
  page('Pets', row('#mine', 'My Pets', mine.length) + '<div class="sec">Pet Shop</div>' +
    PET_CATS.filter((k) => cats.has(k)).map((k) => row('#cat/' + encodeURIComponent(k), k, cats.get(k).length)).join('') +
    '<div class="note">Pets belong to Jason and Lucia both. One lives in a home of yours, or follows you, rides in your car, and never gets hurt.</div>', bank());
};

// Selling: press twice.
// Buying and selling take two presses: a detail page opens with its first button chosen, so one press too many
// would otherwise spend real BuckMe money.
// After 4 s unpressed the button goes back to what it said, where it is: the whole page used to be drawn again, which
// moved the highlight off it to the page's first button (2026-12-18).
function confirm2(el, fn, text) {
  // The second press has to be a press of its own: not a bounce, nor one press told twice.
  if (el.dataset.armed) { if (Date.now() - Number(el.dataset.armed) >= 300) { delete el.dataset.armed; el.textContent = el.dataset.was; fn(); } return; }  // (once: a third press starts over)
  const was = el.textContent;
  const mine = el.dataset.armed = String(Date.now());
  el.dataset.was = was;
  // What comes after the button's first "·" (the price) stays; a button without one says only the new text.
  const price = was.replace(/^Sell for /, '· ').split('· ').slice(1).join('· ') || (was.match(/\$[\d.,]*\d/) || [''])[0];  // ("Für $1,200 verkaufen")
  el.textContent = (text || 'Press again to sell') + (price ? ' · ' + price : '');
  setTimeout(() => { if (el.dataset.armed === mine) { delete el.dataset.armed; el.textContent = was; } }, 6000);
}

let undrawn = false;
load();
// A change in the game (money, a car moved) draws the page again: the highlight stays where it was, on a link by where it
// goes, on a button by its place on the page (buttons have no href: it used to jump to the first one).
setInterval(() => {
  if (busy) return;
  if (!C) return load();  // the first one also sets the language
  readData('catalog').then((t) => {
    if (C && t === catText && !undrawn) return;
    C = JSON.parse(t); catText = t;
    // Somebody is typing (a search, a name): drawing the page again would take the keyboard out of the field. Once they're done.
    if (undrawn = !!document.querySelector('#app input[data-pk-editing="1"]')) return;
    const a = document.activeElement, f = a && a.getAttribute && a.getAttribute('href'), act = a && a.getAttribute && a.getAttribute('onclick');
    const all = () => [...document.querySelectorAll('#app a, #app button')];
    const on = a ? all().includes(a) : false, y = window.scrollY;
    const alike = () => f ? all().filter((x) => x.getAttribute('href') === f) : [], nth = alike().indexOf(a);  // (What Now?: every card goes to the same page)
    render();
    // The same button when it's still there. Otherwise the page's first one: after buying a home, the button in the old
    // one's place was "Rent it out" (v1.21).
    const e = f ? alike()[nth] || alike()[0] : on ? sameButton(act) || all()[0] : null;
    // The page kit moves its highlight to [autofocus] once it sees its old element gone (its MutationObserver): e.focus()
    // alone doesn't reach it.
    if (e) { document.querySelectorAll('#app [autofocus]').forEach((x) => x.removeAttribute('autofocus')); e.setAttribute('autofocus', 'keep'); }
    window.scrollTo(0, y);
  }).catch(() => {});
}, 6000);
