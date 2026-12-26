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
    lastErr = '';
  } catch (e) {
    C = null;
    lastErr = String(e && (e.message || e));
    phone.log('catalog: ' + lastErr);
  }
  render();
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
        if (r.seq === seq) { toast(r.text, 5000); away = /^Put the phone away/.test(r.text); gone = act === 'sell' && /^Selling/.test(r.text); break; }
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
};
const WALL_OF = new Set(['Framed Pictures', 'Paintings', 'Photo Frames', 'Posters', 'Books & Magazines', 'Neon Signs', 'Rugs', 'Door & Bath Mats']);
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
const TURNS = { hire: 'fire', fire: 'hire', rent: 'unrent', unrent: 'rent', party: 'partyend', partyend: 'party', livein: 'liveout', liveout: 'livein', along: 'home', home: 'along', restock: 'cancelrun',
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
function loanBtn(kind, act, x, id) {  // a fifth now, the rest a day at a time
  if (!x.down || (eco().loans || []).length >= 3) return '';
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
    ['Hard', 'Less income, higher costs and bills.']];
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
    b += loans.map((l) => `<div class="sec">${esc(l.name)}</div><div class="line">${money(l.left)} left · ${money(l.daily)} a day · ${days(l.days)}</div>` +
      btn('Pay it off · ' + money(l.left), `confirm2(this, () => ask('eco','payoff',${arg(l)},'Paying it off'), 'Press again to pay')`, 'sv-outline') + extra(l)).join('');
    b += `<div class="note">${!e.canLoan ? 'New loans are switched off in economy.ini.' : loans.length >= 3 ? 'Three loans is the most you can have.' :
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
      ? `<div class="note">You're living on what you earn. ${e.aside > 0 ? money(e.aside) + ' is put aside for you' : 'You had nothing to put aside'}${C.savings > 0 ? ', and your savings wait too' : ''}. Ending it brings all of it back; the economy and needs stay as they are.</div>` +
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
function hero(photo, title, plain, cls = '') {
  const other = plain && plain !== photo ? `if (!this.dataset.p) { this.dataset.p = 1; this.src = '${esc(plain)}'; } else this.remove()` : 'this.remove()';
  const c = /\)$/.test(title || '') ? dye(title) : '';
  return `<div class="hero ${cls}"${c ? ` style="background:${c}"` : ''}>${photo ? `<img src="${esc(photo)}" onerror="${other}">` : ''}<span>${c ? '' : esc((title || '?')[0])}</span></div>`;
}

function render() {
  if (!C) {
    page(APP.title, '<div class="empty">Waiting for Vice Living…<br><br>Vice Living writes this app\'s list a few seconds after the game starts.' +
      '<br><br>If this stays, ViceLiving.asi isn\'t running: see "If the apps don\'t work" in Vice Living\'s README.<br><br><small>' + esc(lastErr) + '</small></div>');
    return;
  }
  const h = decodeURIComponent(location.hash.slice(1)).split('/');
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
const goHomes = (homes) => homes.filter((x) => x.owned && !x.rented && x.name !== C.inHome);
function homeCard(x) {
  return card({ href: '#home/' + x.id, photo: APP.photos + x.id + '.jpg', title: x.name,
    price: x.owned ? (x.rented ? 'Yours · Rented, ' + money(x.rent) + ' a day' : 'Yours') : money(x.price), line: `${x.kind}, ${x.rooms} room${x.rooms === 1 ? '' : 's'}, ${x.m2} m² · ${x.area}` });
}
function bizCard(x) {
  return card({ href: '#place/' + x.id, photo: APP.photos + x.id + '.jpg', title: x.name,
    price: x.owned ? 'Yours · ' + money(x.income) + ' a day' + (x.shift ? ' · On shift' : x.run ? ' · Run under way' : x.boost ? ' · Restocked' : '') : money(x.price), line: `${x.cat} · ${x.area}` });
}
function garageCard(x) {
  return card({ href: '#gar/' + x.id, photo: APP.photos + x.id + '.jpg', title: x.name,
    price: x.owned ? `Yours · ${x.cars.length} of ${x.spaces}` : x.home ? 'With the home' : money(x.price), line: `Garage, ${x.spaces} space${x.spaces === 1 ? '' : 's'} · ${x.area}` });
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
        : x.cars.length ? '<div class="note">Take your cars out before selling it.</div>'
          : btn('Sell for ' + money(x.sells), `confirm2(this, () => ask('garages','sell',${id},'Selling'))`, 'sv-destructive')) +
        '<div class="note">Drive up to its door and press E / D-pad right to park. On foot at the door, E takes a car out; hold E for the next one.</div>';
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
        '<div class="note">Cars you park in it are kept with their paint and parts, out of the world, till you take them out.</div>';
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
const VIEWS = {
  realestate(h) {
    const homes = C.homes || [];
    if (h[0] === 'motel' || h[0] === 'motels') return motelsView(h);
    if (['garages', 'gar', 'mygar', 'garea'].includes(h[0])) return garagesView(h);
    if (h[0] === 'books') return booksView(h);
    if (h[0] === 'home') {
      const x = homes.find((y) => y.id === h[1]);
      if (!x) return page('Gone', '<div class="empty">This home is not in the list any more.</div>');
      const id = JSON.stringify(x.id).replace(/"/g, '&quot;'), n = esc(x.name).replace(/'/g, '');
      let b = hero(APP.photos + x.id + '.jpg', x.name) +
        `<div class="facts"><div><b>${x.rooms}</b> room${x.rooms === 1 ? '' : 's'}</div><div><b>${x.m2}</b> m²</div><div><b>${esc(x.kind)}</b></div></div>
         <div class="line">${esc(x.area)}, ${esc(x.region)}</div>`;
      const gar = (C.garages || []).filter((g) => g.home === x.id);
      if (gar.length) b += gar.map((g) => `<a class="line" href="#gar/${encodeURIComponent(g.id)}">With a ${g.spaces}-car garage${g.owned && g.cars.length ? ` · ${g.cars.length} parked` : ''} ›</a>`).join('');
      if (x.owned) {
        b += `<div class="price">Yours${x.repair < 100 ? ` · ${x.repair}% repaired` : ''}${x.rented ? ' · Rented out' : ''}</div>` + market(x.area) + owesLine('home', x) +
          (eco().mode && !x.story && x.repair >= 100 ? `<div class="line">${x.extra ? `Furnished: ${money(x.extra)} a day more rent` : 'Furniture you put in it raises the rent'}</div>` : '');
        if (x.gas) b += '<div class="note"><b>Full of poison gas:</b> this is the game\'s Fumigation House, and it was a mistake to sell it. Sell it and you get back all you paid.</div>';
        if (x.rented) {  // renting out (v1.13): tenants live there, so no going in
          b += (x.empty ? `<div class="note">Empty: no tenants for ${days(x.empty)} yet. A lower rent finds them sooner.</div>`
                        : `<div class="note">Tenants pay ${money(x.rent)} every in-game day, at midnight.</div>`) +
            btn('Go Outside', `ask('homes','go',${id},'Going outside')`) +
            (x.asks ? [0, 1, 2].filter((k) => k !== x.ask).map((k) => btn(`Ask ${['low', 'normal', 'high'][k]} rent · ${money(x.asks[k])} a day${[' · they stay longest', '', ' · they leave sooner'][k]}`, `ask('homes','ask${k}',${id},'Setting the rent')`, 'sv-outline')).join('') : '') +
            btn('Stop renting it out', `confirm2(this, () => ask('homes','unrent',${id},'Asking the tenants to leave'), 'Press again: the tenants move out')`, 'sv-outline');
        } else {
          if (x.bills) b += `<div class="line">Bills: ${money(x.bills)} a day</div>`;
          b += (C.inHome === x.name ? '' : btn('Go Home', `ask('homes','enter',${id},'Going home')`)) + btn('Go Outside', `ask('homes','go',${id},'Going outside')`, C.inHome === x.name ? '' : 'sv-outline');
          if (!x.story && x.repair >= 100) b += C.partyAt === x.id ? btn('Send everyone home', `ask('homes','partyend',${id},'Calling it a night')`, 'sv-outline')
            : C.partyEnding === x.id ? '<div class="note">Everyone\'s on their way out</div>'
            : btn('Throw a party · $250', `confirm2(this, () => ask('homes','party',${id},'Calling your friends'), 'Press again to pay')`, 'sv-outline');
          if (!x.story && x.repair >= 100) b += C.liveAt === x.id
            ? `<div class="line">${esc(C.liveName)} lives here${C.liveNow ? ` · ${esc(C.liveNow)}` : ''}</div>` +
              btn('Meet Up at Home', `ask('homes','meetup',${id},'Texting ${esc(C.liveName)}')`, 'sv-outline') +
              btn(`Ask ${esc(C.liveName)} to move out`, `confirm2(this, () => ask('homes','liveout',${id},'Packing up'), 'Press again: they move out')`, 'sv-outline')
            : btn(`Ask ${esc(C.liveName || 'your partner')} to move in`, `ask('homes','livein',${id},'Asking them')`, 'sv-outline');
          if (!x.story) b += btn('Rent it out · ' + money(x.rent) + ' a day', `confirm2(this, () => ask('homes','rent',${id},'Finding tenants'), 'Press again: no going in while rented')`, 'sv-outline');
        }
        b += btn('Sell for ' + money(x.sells || 0), `confirm2(this, () => ask('homes','sell',${id},'Selling'))`, 'sv-destructive');
      } else {
        b += `<div class="price">${money(x.price)}</div>` + market(x.area) + (x.bare ? '<div class="note">Unfurnished: a building site inside, with no bed, seat or kitchen. Bring your own from Furniture.</div>' : '') + (x.bills ? `<div class="line">Bills: ${money(x.bills)} a day · Rents for ${money(x.rent)}</div>` : '') +
          btn('Buy · ' + money(x.price), `confirm2(this, () => ask('homes','buy',${id},'Buying'), 'Press again to buy')`) +
          loanBtn('homes', 'loan', x, id) +
          (x.fixer ? btn('Buy as a fixer-upper · ' + money(x.fixer), `confirm2(this, () => ask('homes','fixer',${id},'Buying'), 'Press again to buy')`, 'sv-outline') : '') +
          btn('Look Inside', `ask('homes','look',${id},'Going inside')`, 'sv-outline') +
          btn('Go There', `ask('homes','go',${id},'Going there')`, 'sv-outline') +
          btn(x.map ? 'Take Off the Map' : 'Show on the Map', `ask('homes','map',${id},'Marking')`, 'sv-outline');
      }
      return page(x.name, b, bank());
    }
    if (h[0] === 'warp') return page('Go Home', goHomes(homes).map((x) => btn(x.name, `ask('homes','enter',${attrId(x.id)},'Going home')`, 'sv-outline')).join('') +
      '<div class="note">Put the phone away, and you\'re there.</div>', '');
    if (h[0] === 'mine') return page('My Homes', homes.filter((x) => x.owned).map(homeCard).join('') || none('Homes you buy are listed here: go in, repair, furnish, rent out or sell.'), bank());
    if (h[0] === 'area') {
      const list = homes.filter((x) => !x.owned && (h[1] === '*' || x.region === h[1])).sort((a, b) => a.price - b.price);
      return page(h[1] === '*' ? 'All Listings' : h[1], list.map(homeCard).join(''), `${list.length} for sale, cheapest first`);
    }
    const mine = homes.filter((x) => x.owned).length;
    const reg = groups(homes.filter((x) => !x.owned), 'region');
    const go = goHomes(homes);
    let b = row('#mine', 'My Homes', mine) + (go.length > 1 ? row('#warp', 'Go Home', go.length) : go.length ? btn('Go Home', `ask('homes','enter',${attrId(go[0].id)},'Going home')`, 'sv-outline') : '') +
      row('#area/*', 'All Listings', homes.length - mine) +
      row('#garages', 'Garages', (C.garages || []).filter((g) => !g.owned && !g.home).length) +
      ((C.motels || []).length ? row('#motels', 'Motels', C.motels.some((x) => x.till) ? 'Staying' : C.motels.length) : '') + booksRow() +
      '<div class="note">Cars, Furniture, Businesses, Rearrange House, Boutique and Pets have their own apps. Not on the home screen? Press Down past its last row, or open Next Page.</div>';
    b += '<div class="sec">By Area</div>' + [...reg].map(([k, v]) => row('#area/' + encodeURIComponent(k), k, v.length)).join('');
    b += btn(C.saleMap ? 'Take Homes For Sale Off the Map' : 'Show All Homes For Sale on the Map', `ask('homes','salemap','','Marking')`, 'sv-outline') +
      btn(C.fixers ? 'No Fixer-Uppers, Please' : 'Offer Fixer-Uppers Too', `ask('homes','fixers','','Changing the listings')`, 'sv-outline') +
      (mine || (C.motels || []).some((x) => x.till) ? btn(`Alarm Clock: ${String(C.wake || 7).padStart(2, '0')}:00`, `ask('homes','alarm','','Setting the alarm')`, 'sv-outline') : '') +
      btn(C.needs ? 'Turn Needs Off' : 'Turn Needs On', `ask('homes','needs','','Changing')`, 'sv-outline') +
      (C.needs ? `<div class="note">Food, sleep, hygiene and fun run down with the clock. Your homes fill them up, and shifts pay 10% more while you feel great.${C.feel ? ' ' + esc(C.feel) + '.' : ''}</div>` : '');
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
        btn('Buy · ' + money(x.price), `confirm2(this, () => ask('garage','buy','${x.id}','Buying'), 'Press again to buy')`) +
        `<div class="note">${{ Boats: 'Delivered onto open water near you (or, with none near, to a marina) and kept with its paint and parts.',
          Helicopters: 'Delivered to open ground under open sky near you (or, with none near, to an airfield\'s helipad).',
          Planes: 'Delivered where it can taxi out: open level ground near you, or, with none near, an airfield.' }[x.cat] ||
          'Delivered beside you and kept in your garage, with its paint and parts.'}</div>`, bank());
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
    if (h[0] === 'mycar') {
      const x = mine[Number(h[1])];
      if (!x) return page('Gone', '<div class="empty">This car was removed.</div>');
      if (x.wrecked)  // insurance (v1.9): a wreck comes back only through a claim
        return page(x.name, hero(photo(x.key), x.name) + `<div class="line">${esc(x.model)}</div><div class="price">Wrecked</div>` +
          btn('Claim Insurance · ' + money(x.claim), `confirm2(this, () => ask('garage','claim','${x.i}:${x.key}','Claiming'), 'Press again to claim')`) +
          '<div class="note">Delivered beside you, repaired, with its paint and parts. The claim is 5% of its price, $500 at least.</div>', bank());
      const kept = x.in ? (C.garages || []).find((g) => g.id === x.in) : null;
      const car = `${x.i}:${x.key}`;
      return page(x.name, hero(photo(x.key), x.name) + (x.model === x.name ? '' : `<div class="line">${esc(x.model)}</div>`) + `<div class="price">${esc(x.where)}</div>` +
        (x.near ? btn('Mod Shop', `openShop('${car}')`) : '') +
        (x.tune && (x.near || x.in) ? row('#tune/' + x.i, 'Workshop', x.tune.some((v) => v) ? 'Tuned' : 'Engine, brakes, tires, body') : '') +
        (kept ? btn('Go to ' + kept.name, `ask('garages','go',${JSON.stringify(kept.id).replace(/"/g, '&quot;')},'Going there')`) : '') +
        (x.far ? btn('Go There', `ask('garage','go','${car}','Going there')`, x.near || kept ? 'sv-outline' : '') : '') +
        btn('Bring It Here', `ask('garage','bring','${car}','Bringing it')`, kept || x.near || x.far ? 'sv-outline' : '') +
        btn('Name It', `PET_DRAFT['car:${car}']=undefined;location.hash='#name/' + encodeURIComponent('${car}')`, 'sv-outline') +
        (!x.papers && x.papersFee > 0 ? btn('Get Papers · ' + money(x.papersFee), `confirm2(this, () => ask('garage','papers','${car}','Getting papers'), 'Press again to pay')`, 'sv-outline') : '') +
        btn('Sell · ' + money(x.sells), `confirm2(this, () => ask('garage','sell','${x.i}:${x.key}','Selling'), 'Press again to sell')`, 'sv-outline') +
        `<div class="note">${x.near ? '' : 'Get in it or stand beside it for its Mod Shop. '}${x.kind === 1 ? 'Bring It Here puts it on open water near you. ' : ''}` +
        `${x.papers === 2 ? 'Registered with the state, so it has papers. It sells for 10% of its price, $100,000 at most.' : x.papers ? 'Sells for 60% of what you paid, or a little more if you got it cheap.' : 'Taken off the street, no papers: it counts as stolen, and sells for 10% of its price, $100,000 at most.' + (x.papersFee > 0 ? ' Papers make it legally yours.' : '')}</div>`, bank());
    }
    if (h[0] === 'cat') {
      const list = dealer.filter((x) => x.cat === h[1]).sort((a, b) => a.price - b.price);
      return page(h[1], list.map((x) => card({ href: '#car/' + x.id, photo: photo(x.id), title: x.name, price: money(x.price), line: x.cat })).join(''), `${list.length} models`);
    }
    if (h[0] === 'garage')
      return page('My Garage', mine.map((x) => card({ href: '#mycar/' + x.i, photo: photo(x.key), title: x.name, price: x.where, line: x.model === x.name ? '' : x.model })).join('') ||
        none('Cars you buy are listed here, wherever you left them. One press brings one to you.', 'See the Dealer'), bank());
    const cats = groups(dealer, 'cat');
    page('Cars', row('#garage', 'My Garage', mine.length) + '<div class="sec">Dealer</div>' +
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
    const where = C.inHome ? `Shopping for ${C.inHome}` : 'Go inside one of your homes to buy';
    const pic = (x) => APP.photos + x.id + '.jpg';
    const enc = encodeURIComponent;
    // one tile a design: its first colour's picture, what it costs, how many colours
    const designs = (list) => [...groups(list, 'design').values()];
    const name = (v) => v.length > 1 ? v[0].name.replace(/, [^,]*$/, '') || v[0].name : v[0].name;
    if (h[0] === 'item') {
      const x = all.find((y) => y.id === h[1]);
      if (!x) return page('Gone', '');
      const same = all.filter((y) => y.design === x.design && y.kind === x.kind);
      let b = hero(pic(x), x.name) + `<div class="line">${esc(x.kind)}</div><div class="price">${money(x.price)}</div>`;
      b += C.inHome
        ? btn('See It in the Room', `seeInRoom('${x.id}')`) + btn('Buy · ' + money(x.price), `confirm2(this, () => ask('homes','furn','${x.id}','Buying'), 'Press again to buy')`, 'sv-outline')
        : '<div class="note">Go inside one of your homes first: there you can see it in the room before you buy.</div>';
      if (same.length > 1) b += `<div class="sec">${same.length} looks</div>` + swatches(same, x, (y) => 'item/' + y.id, (y) => y.name);
      if (C.inHome) b += '<div class="note">See it where it would stand first, and buy it there. Bought here, it goes into storage: <b>Rearrange House</b> puts it in its place.</div>';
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
    const front = (v, k) => v.find((x) => x.id === FRONTS[k]) || v[Math.floor(v.length / 2)];
    if (h[0] === 'cat') {
      const kinds = groups(all.filter((x) => x.cat === h[1]), 'kind');
      return page(h[1], tiles([...kinds].map(([k, v]) => tile({ href: `#kind/${enc(h[1])}/${enc(k)}`, photo: pic(front(v, k)), title: k, line: `${designs(v).length} design${designs(v).length === 1 ? '' : 's'}` }))), where);
    }
    const cats = groups(all, 'cat');
    page('Furniture', tiles([...cats].map(([k, v]) => tile({ href: '#cat/' + enc(k), photo: pic(front(v, k)), title: k, line: `${v.length} pieces` }))), `${all.length.toLocaleString('en-US')} pieces · ${where}`);
  },

  // ---- Rearrange House: starts the free camera (the game does the rest) ----
  rearrange(h) {
    if (!C.inHome) return page('Rearrange House', '<div class="empty">Go inside one of your homes first.</div>');
    const st = C.storage || [];
    page('Rearrange House',
      btn('Start Rearranging', `startRearrange()`) +
      `<div class="note">The phone goes back to its home screen: put it away (B, or R on a keyboard). You get a free camera over the house: move, turn and put away anything in it, the house's own furniture too, and place what you bought.</div>` +
      `<div class="sec">In Storage · ${st.length}</div>` +
      (st.map((x) => `<div class="row"><span class="grow">${esc(x.name)}</span><span class="r">${x.house ? "The house's" : 'Bought'}</span></div>`).join('') ||
        '<div class="empty">Nothing in storage. Furniture you buy waits here.</div>') +
      `<div class="sec">Controls</div><div class="note">` +
      'Fly: left stick (WASD). Up / down: RT / LT (Space / Q). Look: right stick (mouse).<br>' +
      'A (Enter, click): pick up, then put down. LB / RB (Z / X): turn it.<br>' +
      'X (Delete): put it in storage. Y (Tab): storage. B (Esc): put it back, or finish.</div>', C.inHome);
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
        `<div class="price">${x.owned ? 'Yours' : money(x.price)}</div><div class="note">Makes about ${money(x.income)} an in-game day, at midnight, into BuckMe${eco().mode ? ', after its running costs. Weekends and luck move it' : ''}.</div>` + market(x.area);
      if (x.owned) {
        if (x.costs) b += `<div class="line">Takes ${money(x.takes)} · costs ${money(x.costs)} a day</div>`;
        b += owesLine('biz', x);
        // more to do (v1.13): upgrades, restock runs
        b += `<div class="line">Level ${x.lvl || 0} of 3${x.boost ? ` · Restocked, ${x.boost} day${x.boost === 1 ? '' : 's'} left` : ''}</div>`;
        // v1.17: rating and delivery shifts (worked at the business's door, not here)
        const rep = x.rep == null ? 30 : x.rep, pct = rep - 30;
        b += `<div class="line">Rating ${'★'.repeat(Math.floor(rep / 10))}${rep % 10 >= 5 ? '½' : ''} ${(rep / 10).toFixed(1)} of 5 · income ${pct >= 0 ? '+' : ''}${pct}%</div>`;
        const pr = x.prices == null ? 1 : x.prices;
        b += `<div class="line">Prices: ${['Low', 'Normal', 'High'][pr]}${pr === 0 ? ' · 15% less, customers like it (+0.1 star a day)' : pr === 2 ? ' · 20% more, customers grumble (-0.1 star a day)' : ''}</div>`;
        if (x.shift) b += `<div class="note">Delivery shift: ${esc(x.shift)}. Follow the marker on the map.</div>`;
        else b += `<div class="note">Work a delivery shift: hold E (D-pad right on a pad) at one of its doors. Orders on time raise its rating, and its income with it.</div>`;
        if (x.run) b += `<div class="note">Restock run: ${esc(x.run)}. Follow the pink van on the map.</div>`;
        b += btn('Go There', `ask('biz','go',${id},'Going there')`);
        if (x.run) b += btn('Cancel the run', `confirm2(this, () => ask('biz','cancelrun',${id},'Cancelling'), 'Press again to cancel')`, 'sv-outline');
        else if (!x.boost && !x.mgr) b += btn('Restock run · +50% for 3 days', `ask('biz','restock',${id},'Starting')`, 'sv-outline');
        b += [0, 1, 2].filter((k) => k !== pr).map((k) => btn(`Set prices ${['low', 'normal', 'high'][k]}`, `ask('biz','price${k}',${id},'Setting prices')`, 'sv-outline')).join('');
        b += x.mgr ? `<div class="line">Manager: keeps it stocked, ${x.wage ? `paid ${money(x.wage)} a day` : 'takes 25% of its income'}</div>` + btn('Let the manager go', `confirm2(this, () => ask('biz','fire',${id},'Letting go'), 'Press again to let go')`, 'sv-outline')
                   : btn('Hire a manager · keeps it stocked · ' + (x.wage ? money(x.wage) + ' a day' : '25%'), `confirm2(this, () => ask('biz','hire',${id},'Hiring'), 'Press again to hire')`, 'sv-outline');
        if (x.up) b += btn('Upgrade · ' + money(x.up) + ' · +20%', `confirm2(this, () => ask('biz','upgrade',${id},'Upgrading'), 'Press again to upgrade')`, 'sv-outline');
        b += btn('Sell for ' + money(x.sells || 0), `confirm2(this, () => ask('biz','sell',${id},'Selling'))`, 'sv-destructive');
      } else {
        b += btn('Buy · ' + money(x.price), `confirm2(this, () => ask('biz','buy',${id},'Buying'), 'Press again to buy')`) + loanBtn('biz', 'loan', x, id) + btn('Go There', `ask('biz','go',${id},'Going there')`, 'sv-outline') +
          btn(x.map ? 'Take Off the Map' : 'Show on the Map', `ask('biz','map',${id},'Marking')`, 'sv-outline');
      }
      return page(x.name, b, bank());
    }
    if (h[0] === 'mine') return page('My Businesses', all.filter((x) => x.owned).map(bizCard).join('') || none('Places you buy are listed here: prices, upgrades, a manager, deliveries.'), `${money(C.bizIncome || 0)} a day`);
    if (h[0] === 'cat') {
      const list = all.filter((x) => !x.owned && x.cat === h[1]).sort((a, b) => a.price - b.price);
      return page(h[1], list.map(bizCard).join(''), `${list.length} for sale`);
    }
    const cats = groups(all.filter((x) => !x.owned), 'cat');
    page('Businesses', row('#mine', 'My Businesses', all.filter((x) => x.owned).length) + booksRow() + `<div class="sec">For Sale</div>` +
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
      (same.length > 1 ? `<div class="sec">${same.length} colors${worn.length && mine ? ` \u00b7 ${worn.length} yours` : ''}</div>` + swatches(same, x, (y) => 'piece/' + y.i, (y) => y.col || y.n) : '') +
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
  page('Boutique', (who ? row('#near', 'Get the Look', 'People near you') : '') + (own.length ? '<div class="sec">Originals</div>' + own.map(([w, n]) => row('#own/' + w, LEAD[w] + "'s Originals", n)).join('') : '') + (outfits('M').length + outfits('F').length ? '<div class="sec">Outfits</div>' + order.map((w) => row('#looks/' + w, LEAD[w] + "'s Outfits", outfits(w).length)).join('') : '') +
    (own.length || seen.length ? '<div class="sec">The Whole Wardrobe</div>' : '') +
    order.map((w) => row('#who/' + w, LEAD[w] + "'s Clothes", CL.filter((x) => !x.o && x.w === w).length)).join('') +
    (done.length ? '<div class="sec">Salon &amp; Tattoos</div>' + done.map(([w, n]) => row('#salon/' + w, LEAD[w] + "'s Salon", n)).join('') : '') +
    (seen.length ? '<div class="sec">Street Style</div>' + seen.map(([w, n]) => row('#street/' + w, LEAD[w] + "'s Street Style", n)).join('') : '') +
    '<div class="note">Every piece of the game\'s wardrobe, the ones no store sells too. Bought pieces go straight into the wardrobe of the lead you play.</div>', playing + ' · ' + bank());
};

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
  history.back();  // to the page it was opened from: a step forward made Back come here again
}
// The page a name is made on, for a pet or a car (v1.22)
function namePage(key, ideas, note) {
  const letters = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'.split('');
  return page('Name', `<div class="hero-name" id="pet-name" style="font-size:28px;font-weight:700;text-align:center;margin:8px 0 4px">${esc(PET_DRAFT[key] || '—')}</div>` +
    `<input id="pet-type" maxlength="16" value="${esc(PET_DRAFT[key] || '')}" placeholder="Type a name (keyboard)" style="width:100%;font-size:18px;padding:8px;margin-bottom:8px" oninput="petSet('${key}', this.value)">` +
    '<div style="display:grid;grid-template-columns:repeat(7,1fr);gap:4px">' +
    letters.map((c) => `<button class="sv-outline" style="padding:8px 0;font-size:18px" onclick="petKey('${key}','${c}')">${c}</button>`).join('') +
    `<button class="sv-outline" style="padding:8px 0;font-size:14px" onclick="petKey('${key}','_')">Space</button>` +
    `<button class="sv-outline" style="padding:8px 0;font-size:14px;grid-column:span 2" onclick="petKey('${key}','<')">⌫ Delete</button></div>` +
    btn('Done', `petDone('${key}')`) +
    '<div class="sec">Or pick one</div>' + ideas.map((n) => btn(n, `petSet('${key}','${n}');petDone('${key}')`, 'sv-outline')).join('') +
    `<div class="note">${note}</div>`);
}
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
  if (el.dataset.armed) { if (Date.now() - Number(el.dataset.armed) >= 300) fn(); return; }
  const was = el.textContent;
  el.dataset.armed = String(Date.now());
  // What comes after the button's first "·" (the price) stays; a button without one says only the new text.
  const price = was.replace(/^Sell for /, '· ').split('· ').slice(1).join('· ');
  el.textContent = (text || 'Press again to sell') + (price ? ' · ' + price : '');
  setTimeout(() => { delete el.dataset.armed; el.textContent = was; }, 6000);
}

load();
// A change in the game (money, a car moved) draws the page again: the highlight stays where it was, on a link by where it
// goes, on a button by its place on the page (buttons have no href: it used to jump to the first one).
setInterval(() => {
  if (busy) return;
  readData('catalog').then((t) => {
    if (C && t === catText) return;
    C = JSON.parse(t); catText = t;
    const a = document.activeElement, f = a && a.getAttribute && a.getAttribute('href'), act = a && a.getAttribute && a.getAttribute('onclick');
    const all = () => [...document.querySelectorAll('#app a, #app button')];
    const on = a ? all().includes(a) : false, y = window.scrollY;
    render();
    // The same button when it's still there. Otherwise the page's first one: after buying a home, the button in the old
    // one's place was "Rent it out" (v1.21).
    const e = f ? document.querySelector(`#app [href="${f}"]`) : on ? sameButton(act) || all()[0] : null;
    // The page kit moves its highlight to [autofocus] once it sees its old element gone (its MutationObserver): e.focus()
    // alone doesn't reach it.
    if (e) { document.querySelectorAll('#app [autofocus]').forEach((x) => x.removeAttribute('autofocus')); e.setAttribute('autofocus', 'keep'); }
    window.scrollTo(0, y);
  }).catch(() => {});
}, 6000);
