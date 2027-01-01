import { cleanSlabs } from './slabs.js'
import * as T from 'three'
import { OrbitControls } from 'three/addons/controls/OrbitControls.js'
import { OBJLoader } from 'three/addons/loaders/OBJLoader.js'
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js'
import { RoundedBoxGeometry } from 'three/addons/geometries/RoundedBoxGeometry.js'
import catalog from 'room-catalog'
import demo from '../Villa-Corsa.txt'
const $ = (id) => document.getElementById(id),
  PIECES = new Map(),
  LOTS = { lot10: 5, lot16: 8, lot24: 12 }
const rows = catalog
  .trim()
  .split('\n')
  .map((l) => {
    let [m, d, k, n, price, b] = l.split('|'),
      o = { m, d, k, n, price: +price, b: b.split(',').map(Number) }
    PIECES.set(m, o)
    return o
  })
let D,
  sel = -1,
  top = false,
  page = 0,
  filter = [],
  history = [],
  future = [],
  changed = false,
  toast,
  drag = null
const msg = (t) => {
  clearTimeout(toast)
  $('msg').textContent = t
  toast = setTimeout(() => ($('msg').textContent = ''), 3700)
}
const dims = (o) => o.b.slice(3).map((x, i) => Math.max(0.005, x - o.b[i]) * (o.size || 1)),
  mid = (p) => {
    let [x, y, z] = p.at,
      [u, v] = [0, 1].map((i) => ((p.b[i] + p.b[i + 3]) * p.size) / 2)
    return [
      x + u * Math.cos(p.h) - v * Math.sin(p.h),
      y + u * Math.sin(p.h) + v * Math.cos(p.h),
      z + p.b[2] * p.size,
    ]
  }
function move(p, x, y, z) {
  let a = mid(p)
  p.at = p.at.map((t, i) => t + [x, y, z][i] - a[i])
}
function piece(o, x, y, z, h = 0, size = 1) {
  let p = { m: o.m, n: o.n, b: o.b, at: [0, 0, 0], known: true, h, size, tail: ['0', String(size)] }
  move(p, x, y, z)
  return p
}
let us = true
try {
  us = localStorage.getItem('corsa-units') !== 'metric'
} catch {}
function lengthText(m, precision = 1) {
  if (!us) return +m.toFixed(4) + ' m'
  let f = 10 ** precision,
    i = Math.round((Math.abs(m) / 0.0254) * f),
    feet = Math.floor(i / (12 * f)),
    inch = (i % (12 * f)) / f
  return (m < 0 && i ? '-' : '') + (feet ? feet + '′ ' : '') + inch + '″'
}
function parseUS(value) {
  let t = value
    .trim()
    .toLowerCase()
    .replace(/[′’]/g, "'")
    .replace(/[″”]/g, '"')
    .replace(/feet|foot|ft/g, "'")
    .replace(/inches|inch|in/g, '"')
    .replace(/−/g, '-')
  let match = t.match(/^([+-]?)\s*(\d+(?:\.\d*)?|\.\d+)\s*(?:(')\s*(?:(\d+(?:\.\d*)?|\.\d+)\s*"?)?|("))?$/)
  if (!match) return NaN
  return (match[1] === '-' ? -1 : 1) * (+match[2] * (match[5] ? 1 : 12) + Number(match[4] || 0)) * 0.0254
}
function displayUnits() {
  $('units').value = us ? 'us' : 'metric'
  for (let id of ['width', 'depth', 'lot', 'snap'])
    for (let o of $(id).options) {
      let m = id === 'lot' ? LOTS[o.value] * 2 : +o.value
      o.textContent = m ? lengthText(m) : 'Free'
    }
  for (let j = 0; j < 3; j++) {
    let v = $('v' + j)
    v.parentNode.firstChild.nodeValue = ['X', 'Y', 'Base Z'][j] + (us ? ' (ft/in)' : ' (m)')
    v.type = us ? 'text' : 'number'
    v.title = us ? 'Enter 6′ 2″, 74″ or decimal feet' : 'Meters'
  }
  $('roomInfo').textContent =
    lengthText(3) + ' stucco walls, tiled floor and a ' + lengthText(2) + ' entry. Centered on the view.'
  $('unitHint').textContent = us
    ? 'Grid 1 ft · Enter 6′ 2″, 74″ or decimal feet.'
    : 'Grid 1 m · Enter coordinates in meters.'
  $('spacing').textContent = lengthText(3.1)
}
$('units').onchange = () => {
  us = $('units').value === 'us'
  try {
    localStorage.setItem('corsa-units', $('units').value)
  } catch {}
  displayUnits()
  rebuild()
}

// Design records, footprint and support checks adapted from Vice Living Room Viewer.
function parseDesign(text) {
  const d = { name: 'Design', plan: '', head: [], rest: [], pieces: [] }
  for (const l of text.replace(/^\uFEFF/, '').split(/\r?\n/)) {
    if (l.startsWith('piece|')) {
      const f = l.split('|'),
        p = PIECES.get(f[1])
      d.pieces.push({
        m: f[1],
        n: f[2],
        at: f.slice(3, 6).map(Number),
        h: +f[6] || 0,
        tail: f.slice(7),
        size: f[8] ? +f[8] || 1 : 1,
        b: p ? p.b : [-0.3, -0.3, 0, 0.3, 0.3, 0.6],
        known: !!p,
      })
      continue
    }
    const e = [l.split('=')[0], l.slice(l.indexOf('=') + 1)]
    if (e[0].trim() === 'plan') d.plan = (e[1] || '').trim()
    else if (e[0].trim() === 'name') d.name = (e[1] || '').trim()
    if (l.trim()) (l.includes('|') ? d.rest : d.head).push(l)
  }
  return d
}
// where a lot's house has its floor: the game levels the house by the ground under it
function footing(pieces = D.pieces) {
  if (!LOTS[D.plan]) return []
  const c = pieces
    .filter((p) => ['Floors', 'Walls', 'Cabins & Huts'].includes((PIECES.get(p.m) || {}).k))
    .flatMap(corners)
  if (!c.length) return [] // (as footprint() in homes.cpp)
  const e = (f, i) => f(...c.map((q) => q[i])).toFixed(2)
  const computed = [e(Math.min, 0), e(Math.min, 1), e(Math.max, 0), e(Math.max, 1)]
  // A rounded heading can shift a footprint by a centimeter on reload.
  // Keep the terrain sampling grid stable within that rounding tolerance.
  const previous = D.head.find((l) => /^floor\s*=/.test(l))
  if (previous) {
    const values = previous.split('=')[1].split(',').map(Number)
    if (values.length === 4 && values.every((v, i) => Math.abs(v - computed[i]) <= 0.010001))
      return [previous]
  }
  return ['floor = ' + computed.join(',')]
}
const designText = (pieces = D.pieces) =>
  [
    ...D.head.filter((l) => !(LOTS[D.plan] && /^floor\s*=/.test(l))),
    ...footing(pieces),
    ...pieces.map((p) =>
      [
        'piece',
        p.m,
        p.n,
        ...p.at.map((x) => x.toFixed(3)),
        p.h.toFixed(4),
        ...(p.tail.length ? p.tail : ['0']),
      ].join('|'),
    ),
    ...D.rest,
  ].join('\n') + '\n'
const corners = (p) => {
  const c = Math.cos(p.h),
    s = Math.sin(p.h),
    k = p.size || 1
  return [
    [0, 1],
    [3, 1],
    [3, 4],
    [0, 4],
  ].map(([u, v]) => [p.at[0] + (p.b[u] * c - p.b[v] * s) * k, p.at[1] + (p.b[u] * s + p.b[v] * c) * k])
}
const photos = new Map(),
  models = new Map(),
  shapes = new Map(),
  thumbs = new Map(),
  materials = new Map()
const white = 0xe6e1d6,
  wood = 0xae7852,
  metal = 0x303d46,
  blue = 0x84bec9,
  dark = 0x253039,
  fabric = 0x96aba9
function mat(c) {
  if (!materials.has(c))
    materials.set(
      c,
      new T.MeshStandardMaterial({
        color: c,
        roughness: 0.72,
        transparent: c === blue,
        opacity: c === blue ? 0.34 : 1,
        depthWrite: c !== blue,
        side: T.DoubleSide,
      }),
    )
  return materials.get(c)
}
const cube = new T.BoxGeometry(),
  ball = new T.SphereGeometry(0.5, 14, 10),
  tube = new T.CylinderGeometry(0.46, 0.5, 1, 18),
  soft = new RoundedBoxGeometry(1, 1, 1, 2, 0.105)
function shape(o) {
  if (models.has(o.m)) return models.get(o.m)
  if (shapes.has(o.m)) return shapes.get(o.m)
  const g = new T.Group(),
    n = o.n.toLowerCase(),
    d = o.d,
    k = o.k,
    [w, l, h] = dims({ ...o, size: 1 })
  function b(x, y, z, a, e, f, c = white, geo = cube) {
    let m = new T.Mesh(geo, mat(c))
    m.position.set(x, y, z)
    m.scale.set(a, e, f)
    g.add(m)
    return m
  }
  function legs(y = 0.42) {
    for (let x of [-0.42, 0.42]) for (let z of [-0.4, 0.4]) b(x, y / 2, z, 0.065, y, 0.08, metal)
  }
  let tone = /black|charcoal/.test(n)
    ? 0x536068
    : /brown|wood/.test(n)
      ? wood
      : /white|cream/.test(n)
        ? white
        : fabric
  g.userData.kind = 'Shape'
  if (o.m === 'prefab_sqr_concretewall_wall_08') {
    b(0, 0.93, 0, 1, 0.14, 1, 0xc2bfba)
    for (let zz of [-0.46, 0, 0.46]) b(0, 0.43, zz, 1, 0.86, 0.08, 0xbdbab5)
  } else if (/doorframe|doorway/.test(n)) {
    for (let s of [-1, 1]) b(0.48 * s, 0.5, 0, 0.04, 1, 1, wood)
    b(0, 0.98, 0, 0.92, 0.04, 1, wood)
  } else if (/wall with.*window/.test(n)) {
    let count = n.includes('three') ? 3 : n.includes('five') ? 5 : n.includes('two') ? 2 : 1
    b(0, 0.15, 0, 1, 0.3, 1)
    b(0, 0.925, 0, 1, 0.15, 1)
    for (let j = 0; j < count; j++) {
      let x = (j + 0.5) / count - 0.5
      for (let s of [-1, 1]) b(x + (s * 0.41) / count, 0.575, 0, 0.18 / count, 0.55, 1)
      b(x, 0.575, 0, 0.64 / count, 0.55, 0.2, blue)
      b(x, 0.575, 0, 0.02 / count, 0.55, 0.3, metal)
    }
  } else if (/glass|window/.test(n) && d === 'Building') {
    b(0, 0.5, 0, 1, 1, 0.65, blue)
    for (let s of [-1, 1]) {
      b(0.49 * s, 0.5, 0, 0.02, 1, 1, metal)
      b(0, 0.5 + 0.49 * s, 0, 1, 0.02, 1, metal)
    }
  } else if (/stairs/.test(n)) {
    for (let i = 0; i < 15; i++) {
      let x = (i + 0.5) / 15 - 0.5,
        y = ((i + 1) / 15) * 0.73
      b(x, y - 0.02, 0, 0.07, 0.04, 1, metal)
      if (i % 2 === 0) for (let s of [-1, 1]) b(x, y + 0.13, 0.47 * s, 0.014, 0.26, 0.045, metal)
    }
    for (let s of [-1, 1]) b(0, 0.63, 0.47 * s, 1.2, 0.02, 0.05, metal).rotation.z = 0.63
  } else if (k === 'Slats') {
    for (let j = 0; j < 15; j++) b((j - 7) / 15, 0.5, 0, 0.044, 1, 1, wood)
  } else if (d === 'Building' && /Walls|Panels|Floors|Columns|Doors/.test(k))
    b(
      0,
      0.5,
      0,
      1,
      1,
      1,
      k === 'Floors' ? 0x857e76 : /wood|door/.test(n) ? wood : white,
      /column/i.test(n) ? tube : cube,
    )
  else if (/pool table$|pool table 2$/.test(n)) {
    legs(0.85)
    b(0, 0.82, 0, 1, 0.27, 1, wood)
    b(0, 0.96, 0, 0.88, 0.04, 0.93, 0x267968)
    for (let x of [-0.43, 0.43]) for (let z of [-0.45, 0, 0.45]) b(x, 0.98, z, 0.07, 0.04, 0.04, dark, tube)
  } else if (k === 'Beds' || /double bed|king size bed/.test(n)) {
    b(0, 0.2, 0, 1, 0.34, 1, wood)
    b(0, 0.49, 0, 0.99, 0.26, 0.98, white, soft)
    b(0, 0.5, -0.46, 1, 1, 0.08, tone, soft)
    b(0, 0.64, 0.17, 1, 0.15, 0.66, 0x729299, soft)
    for (let s of [-1, 1]) b(s * 0.228, 0.71, -0.28, 0.41, 0.16, 0.23, white, soft)
  } else if (/lounger/.test(n)) {
    legs(0.27)
    b(0, 0.32, 0.1, 1, 0.15, 0.8, tone, soft)
    b(0, 0.66, -0.3, 1, 0.78, 0.14, tone, soft).rotation.x = -0.48
  } else if (d === 'Sofas' || /sofa|armchair/.test(n)) {
    legs(0.2)
    b(0, 0.27, 0, 1, 0.33, 1, tone, soft)
    for (let s of [-1, 1]) b(0.445 * s, 0.47, 0, 0.11, 0.55, 1, tone, soft)
    let jmax = w > 2 ? 3 : w > 1.3 ? 2 : 1
    for (let j = 0; j < jmax; j++) {
      let x = 0.77 * ((j + 0.5) / jmax - 0.5)
      b(x, 0.7, -0.35, 0.76 / jmax, 0.6, 0.28, tone, soft)
      b(x, 0.45, 0.12, 0.76 / jmax, 0.19, 0.75, tone, soft)
    }
  } else if (d === 'Chairs' || /stool/.test(n)) {
    let high = /stool/.test(n) ? 0.88 : 0.47
    legs(high)
    b(0, high, 0, 1, 0.12, 1, tone, soft)
    if (high < 0.8) b(0, 0.73, -0.41, 1, 0.54, 0.15, tone, soft)
  } else if (d === 'Tables' || /desk|side table/.test(n)) {
    legs(0.85)
    b(0, 0.92, 0, 1, 0.16, 1, /black/.test(n) ? metal : wood)
  } else if (/laptop/.test(n)) {
    b(0, 0.04, 0, 1, 0.08, 1, metal)
    b(0, 0.53, -0.45, 1, 0.94, 0.065, dark)
  } else if (/tv\b|monitor/.test(n)) {
    b(0, 0.5, 0, 1, 1, 0.9, dark)
    b(0, 0.5, 0.47, 0.96, 0.93, 0.06, 0x36546a)
  } else if (/tree|plant|vase/.test(n) && d === 'Pets & Plants') {
    b(0, 0.165, 0, 0.46, 0.33, 0.46, white, tube)
    b(0, 0.53, 0, 0.07, 0.6, 0.07, wood, tube)
    for (let i = 0; i < 9; i++)
      b(
        0.28 * Math.sin(i * 4),
        0.56 + i * 0.03,
        0.28 * Math.cos(i * 4),
        0.43,
        0.38,
        0.43,
        [0x578362, 0x75a477, 0x386650][i % 3],
        ball,
      )
  } else if (/lamp|chandelier|pendant/.test(n)) {
    let up = /ceiling|pendant|chandelier/.test(n)
    b(0, 0.5, 0, 0.06, 1, 0.06, metal, tube)
    b(0, up ? 0.18 : 0.82, 0, 1, 0.36, 1, 0xffdfa3, tube)
    b(0, up ? 0.98 : 0.02, 0, 0.68, 0.04, 0.68, metal, tube)
  } else if (/fire pit|bathtub|sink|toilet/.test(n)) {
    b(0, 0.42, 0, 1, 0.84, 1, /fire/.test(n) ? metal : white, soft)
    b(0, 0.84, 0, 0.82, 0.04, 0.78, /fire/.test(n) ? 0xfe9658 : 0x99c4cb, soft)
    b(0, 0.91, -0.43, 0.4, 0.18, 0.1, metal)
  } else if (/wardrobe|cabinet|fridge|counter|stove|dresser/.test(n)) {
    b(0, 0.47, 0, 1, 0.94, 0.91, /fridge|stove/.test(n) ? metal : wood)
    b(0, 0.97, 0, 1, 0.06, 1, white)
    for (let s of [-1, 1]) {
      b(s * 0.25, 0.48, 0.46, 0.48, 0.87, 0.04, tone)
      b(s * 0.08, 0.6, 0.49, 0.035, 0.13, 0.02, metal)
    }
  } else if (d === 'Wall Art') {
    b(0, 0.5, 0, 1, 1, 1, wood)
    b(0, 0.5, 0.49, 0.9, 0.91, 0.02, 0x809e9e)
  } else if (/sculpture/.test(n)) {
    b(0, 0.07, 0, 1, 0.14, 1, metal)
    b(0, 0.56, 0, 1, 0.88, 1, tone, new T.TorusGeometry(0.35, 0.085, 12, 32))
  } else {
    b(0, 0.5, 0, 1, 1, 1, 0x998ba7)
    g.userData.kind = 'Bounds'
  }
  if (d === 'Building' && l > w * 1.4 && /wall with.*window|doorway/.test(n)) {
    const body = new T.Group()
    body.add(...g.children.slice())
    body.rotation.y = Math.PI / 2
    g.add(body)
  }
  shapes.set(o.m, g)
  return g
}
function light(s) {
  s.add(new T.HemisphereLight(0xffffff, 0xe6dcd0, 1.72))
  let l = new T.DirectionalLight(0xfff4e4, 2.15)
  l.position.set(6, 14, 8)
  s.add(l)
}
const canvas = $('c'),
  rend = new T.WebGLRenderer({ canvas, antialias: true, alpha: true }),
  scene = new T.Scene(),
  cam = new T.PerspectiveCamera(42, 1, 0.03, 300),
  ctl = new OrbitControls(cam, canvas),
  root = new T.Group(),
  line = new T.Box3Helper(new T.Box3(), 0x70ffb3)
light(scene)
let sun = scene.children[1]
sun.castShadow = true
Object.assign(sun.shadow.camera, { left: -18, right: 18, top: 18, bottom: -18, near: 0.1, far: 70 })
sun.position.multiplyScalar(2)
sun.shadow.mapSize.set(2048, 2048)
sun.shadow.normalBias = 0.025
sun.shadow.bias = -0.00015
rend.shadowMap.enabled = true
rend.shadowMap.type = T.PCFShadowMap
scene.add(root, line)
ctl.maxPolarAngle = 1.555
ctl.minDistance = 1
ctl.maxDistance = 85
rend.setPixelRatio(Math.min(devicePixelRatio, 1.6))
let grid,
  land,
  dirty = true
function draw() {
  dirty = true
}
ctl.addEventListener('change', draw)
new ResizeObserver(() => {
  let { clientWidth: w, clientHeight: h } = $('view')
  rend.setSize(w, h)
  cam.aspect = w / h
  cam.updateProjectionMatrix()
  draw()
}).observe($('view'))
function loop() {
  requestAnimationFrame(loop)
  if (dirty) {
    rend.render(scene, cam)
    markEnds()
    dirty = false
  }
}
loop()
// Measure the main deck by footprint so a recessed filler cannot set the entire story height.
function deckBottom(items) {
  const areas = new Map()
  for (const p of items)
    if (darkSlab(p)) {
      const z = Math.round(mid(p)[2] * 1000) / 1000
      const [w, l] = dims(p)
      areas.set(z, (areas.get(z) || 0) + w * l)
    }
  return [...areas].sort((a, b) => b[1] - a[1])[0]?.[0]
}
let bases = [0, 3.1, 6.2]
const levelBase = (n) => bases[n] ?? n * 3.1
function storyAt(z, levels = bases) {
  if (z < Math.min(3.1, levels[1]) - 0.025) return 0
  if (z < Math.min(6.2, levels[2]) - 0.025) return 1
  return Math.max(2, Math.floor((z + 0.025) / 3.1))
}
const lvl = () => +$('level').value,
  base = () => levelBase(Math.max(0, lvl())),
  story = (p, levels = bases) => {
    // Recessed posts and parapets can start below the deck. Use a point
    // inside their body for level membership, without changing coordinates.
    const inset = wall(p) || kind(p) === 'Columns' || isDoor(p) ? Math.min(0.6, dims(p)[2] / 2) : 0
    return storyAt(mid(p)[2] + inset, levels)
  },
  active = () => D.pieces[sel],
  slab = (p) => PIECES.get(p.m)?.k === 'Floors'
function fit(focus = false, side = 0) {
  let p = focus && active(),
    [x, y, z] = p ? mid(p) : [0, 0, lvl() < 0 ? 2 : base() + 0.9],
    d = (p ? Math.max(2, ...dims(p)) * 2.3 : LOTS[D.plan] * (top ? 3.55 : 3.25)) * Math.max(1, 1 / cam.aspect)
  ctl.target.set(x, z, -y)
  cam.position
    .copy(ctl.target)
    .addScaledVector(
      top
        ? new T.Vector3(0, 1, 0.0001)
        : (side ? new T.Vector3(0, 0.59, side) : new T.Vector3(0.4, 0.79, 0.92)).normalize(),
      d,
    )
  ctl.maxPolarAngle = top ? 0.0001 : 1.555
  ctl.enableRotate = !top
  ctl.screenSpacePanning = top
  ctl.mouseButtons.LEFT = top ? T.MOUSE.PAN : T.MOUSE.ROTATE
  ctl.update()
  $('orbit').className = top ? '' : 'hot'
  $('plan').className = top ? 'hot' : ''
  draw()
}
const slabLines = new T.Group()
scene.add(slabLines)
const tilePlane = new T.PlaneGeometry(1, 1)
tilePlane.rotateX(-Math.PI / 2)
const paintGrid = new T.ShaderMaterial({
  transparent: true,
  depthWrite: false,
  polygonOffset: true,
  polygonOffsetFactor: -1,
  polygonOffsetUnits: -2,
  uniforms: { major: { value: 0.3048 }, minor: { value: 0.0762 } },
  vertexShader: `varying vec2 loc;
 void main(){
 vec4 world=modelMatrix*vec4(position,1.);
 loc=world.xz;
 gl_Position=projectionMatrix*viewMatrix*world;
 }`,
  fragmentShader: `varying vec2 loc;
 uniform float major,minor;
 float lines(float stepSize, float width){
 vec2 pos=loc/stepSize;
 vec2 px=max(fwidth(pos),vec2(.00001));
 vec2 dist=abs(fract(pos+.5)-.5)/px;
 vec2 ink=(1.-smoothstep(vec2(width-.48),vec2(width+.48),dist))*(1.-smoothstep(vec2(.075),vec2(.18),px));
 return max(ink.x,ink.y);
 }
 void main(){
 float a=lines(major,.64);
 float b=lines(max(.001,minor),.51)*step(.001,minor);
 float opacity=max(a*.52,b*.31);
 gl_FragColor=vec4(mix(vec3(.79,.89,.94),vec3(.62,1.,.87),a),opacity);
 }`,
})
function refreshGrid() {
  const k = Number($('snap').value),
    unit = us ? 0.3048 : 1
  const main =
    k === 0 || Math.abs(unit / k - Math.round(unit / k)) < 0.0001
      ? unit
      : k * Math.max(1, Math.round(unit / k))
  paintGrid.uniforms.major.value = main
  paintGrid.uniforms.minor.value = k
  slabLines.visible = $('slabGrid').checked
  $('gridLegend').textContent =
    'Major lines ' +
    lengthText(main, 2) +
    (k && Math.abs(main - k) > 0.0001 ? ' · Zoom in for ' + lengthText(k, 2) : '')
  draw()
}
function syncTile(a, g) {
  g.position.set(a.position.x, a.position.y + a.scale.y + 0.001, a.position.z)
  g.rotation.y = a.rotation.y
  g.scale.set(a.scale.x, 1, a.scale.z)
  g.visible = a.visible
}
const tileMap = new WeakMap()
function addGridTile(a, p) {
  if (!/^prop_am_code_block_(1x1|5x5)$/.test(p.m)) return
  const g = new T.Mesh(tilePlane, paintGrid)
  tileMap.set(a, g)
  syncTile(a, g)
  slabLines.add(g)
}
try {
  $('slabGrid').checked = localStorage.getItem('corsa-slab-grid') !== 'off'
} catch {}
$('slabGrid').onchange = () => {
  refreshGrid()
  try {
    localStorage.setItem('corsa-slab-grid', slabLines.visible ? 'on' : 'off')
  } catch {}
}
$('snap').onchange = refreshGrid

const doorMarks = new T.Group(),
  doorMap = new WeakMap()
scene.add(doorMarks)
const inkDoor = (color) =>
  new T.MeshBasicMaterial({ color, side: T.DoubleSide, toneMapped: false, depthWrite: false })
const arrowInk = inkDoor(0x71ffde),
  edgeInk = inkDoor(0x103c42),
  pivotInk = inkDoor(0xffb444)
const arrowPath = new T.Shape()
arrowPath.moveTo(-0.065, 0)
for (let [x, y] of [
  [0.065, 0],
  [0.065, 0.42],
  [0.215, 0.42],
  [0, 0.73],
  [-0.215, 0.42],
  [-0.065, 0.42],
  [-0.065, 0],
])
  arrowPath.lineTo(x, y)
const arrowGeo = new T.ShapeGeometry(arrowPath).rotateX(Math.PI / 2)
const pivotGeo = new T.CircleGeometry(1, 28).rotateX(-Math.PI / 2)
const arcGeo = new T.RingGeometry(0.968, 1, 64, 1, -1.5, 3).rotateX(-Math.PI / 2)
const stemGeo = new T.PlaneGeometry(1, 0.022).rotateX(-Math.PI / 2)
function isDoor(p) {
  return p && PIECES.get(p.m)?.k === 'Doors'
}
function doorName(angle) {
  const deg = ((((angle * 180) / Math.PI) % 360) + 360) % 360
  return ['Front', 'Front right', 'Right', 'Back right', 'Back', 'Back left', 'Left', 'Front left'][
    Math.round(deg / 45) % 8
  ]
}
function doorInfo(p) {
  $('doorPanel').hidden = !isDoor(p)
  if (!isDoor(p)) return
  const a = mid(p),
    x = (p.b[0] + p.b[3]) / 2
  const hinge = Math.abs(x) < 0.05 ? 'Center' : x > 0 ? 'Left' : 'Right'
  $('doorSide').textContent = 'Faces ' + doorName(p.h).toLowerCase() + ' · ' + hinge.toLowerCase() + ' pivot'
  $('doorPlan').setAttribute('transform', 'rotate(' + (-p.h * 180) / Math.PI + ' 55 55)')
  $('doorPin').setAttribute('cx', 55 - (68 * x) / (p.b[3] - p.b[0]))
}
function newDoorMark(obj, p) {
  if (!isDoor(p)) return
  const g = new T.Group(),
    arcs = new T.Group()
  function part(geo, mat, order) {
    let mesh = new T.Mesh(geo, mat)
    mesh.renderOrder = order
    g.add(mesh)
    return mesh
  }
  const border = part(arrowGeo, edgeInk, 4),
    arrow = part(arrowGeo, arrowInk, 5),
    pinEdge = part(pivotGeo, edgeInk, 6),
    pin = part(pivotGeo, pivotInk, 7)
  g.add(arcs)
  arcs.renderOrder = 3
  const ring = new T.Mesh(arcGeo, pivotInk)
  arcs.add(ring)
  for (let s of [-1, 1]) {
    let m = new T.Mesh(stemGeo, pivotInk)
    m.rotation.y = 1.5 * s
    m.position.set(0.5 * Math.cos(1.5), 0, -s * 0.5 * Math.sin(1.5))
    arcs.add(m)
  }
  doorMarks.add(g)
  doorMap.set(obj, { g, arcs, border, arrow, pinEdge, pin })
  syncDoor(obj, p)
}
function syncDoor(obj, p) {
  let m = doorMap.get(obj)
  if (!m) return
  let { g, arcs, border, arrow, pinEdge, pin } = m,
    [w, l, h] = dims(p),
    [x, y, z] = mid(p)
  g.visible = obj.visible
  g.position.set(x, z + h + 0.105, -y)
  g.rotation.y = p.h
  let scale = Math.min(1.35, Math.max(0.57, w * 0.93)),
    offset = l / 2 + 0.045
  border.position.set(0, 0.001, offset - 0.025 * scale)
  border.scale.setScalar(scale * 1.12)
  arrow.position.set(0, 0.006, offset)
  arrow.scale.setScalar(scale)
  let px = (-(p.b[0] + p.b[3]) * p.size) / 2,
    pz = ((p.b[1] + p.b[4]) * p.size) / 2
  pinEdge.position.set(px, 0.009, pz)
  pinEdge.scale.setScalar(scale * 0.138)
  pin.position.set(px, 0.012, pz)
  pin.scale.setScalar(scale * 0.102)
  arcs.position.set(px, 0, pz)
  arcs.rotation.y = Math.atan2(pz, -px)
  arcs.scale.setScalar(Math.max(Math.hypot(px + w / 2, pz), Math.hypot(px - w / 2, pz)))
  arcs.visible = p === active() || obj === ghost
}
const lampGuide = new T.Group(),
  lampInk = inkDoor(0xffcf62),
  lampEdge = inkDoor(0x412403)
lampGuide.visible = false
scene.add(lampGuide)
for (const [mat, scale, order] of [
  [lampEdge, 1.15, 20],
  [lampInk, 1, 21],
]) {
  const arrow = new T.Mesh(arrowGeo, mat)
  mat.depthTest = false
  arrow.renderOrder = order
  arrow.scale.setScalar(scale)
  arrow.position.z = scale > 1 ? -0.045 : 0
  lampGuide.add(arrow)
}
const isLamp = (p) => p && PIECES.get(p.m)?.d === 'Lighting'
function lampAngle(p) {
  if (kind(p) !== 'Wall Lamps') return p.h
  // The center relative to the mount gives the outward axis of a sconce.
  const dx = p.b[0] + p.b[3],
    dy = p.b[1] + p.b[4]
  if (Math.max(Math.abs(dx), Math.abs(dy)) < 0.025) return p.h
  return p.h + (Math.abs(dx) > Math.abs(dy) ? (Math.sign(dx) * Math.PI) / 2 : dy > 0 ? Math.PI : 0)
}
function pointLamp(p, obj) {
  lampGuide.visible = !!(isLamp(p) && obj?.visible && $('lampToggle').checked)
  if (!lampGuide.visible) return
  const [x, y, z] = mid(p),
    [w, d, h] = dims(p),
    angle = lampAngle(p)
  const offset = (Math.abs(Math.sin(angle - p.h)) * w + Math.abs(Math.cos(angle - p.h)) * d) / 2 + 0.04
  lampGuide.position.set(x + Math.sin(angle) * offset, z + h + 0.055, -y + Math.cos(angle) * offset)
  lampGuide.rotation.y = angle
  lampGuide.scale.setScalar(
    Math.min(1.25, Math.max(0.35, cam.position.distanceTo(lampGuide.position) * 0.033)),
  )
}
function lampInfo() {
  const p = active()
  pointLamp(p, root.children[sel])
  $('lampPanel').hidden = !isLamp(p)
  if (!isLamp(p)) return
  const a = lampAngle(p)
  $('lampCompass').setAttribute('transform', 'rotate(' + (-a * 180) / Math.PI + ' 24 24)')
  $('lampDirection').textContent =
    doorName(a) + ' · ' + (((Math.round((a * 180) / Math.PI) % 360) + 360) % 360) + '°'
  $('lampNote').textContent =
    kind(p) === 'Wall Lamps'
      ? 'Estimated outward direction from wall mount'
      : 'Fixture heading relative to lot front'
}
try {
  $('lampToggle').checked = localStorage.getItem('corsa-lamp-guide') !== 'hide'
} catch {}
$('lampToggle').onchange = () => {
  lampInfo()
  draw()
  try {
    localStorage.setItem('corsa-lamp-guide', $('lampToggle').checked ? 'show' : 'hide')
  } catch {}
}
$('lampFlip').onclick = () => {
  if (isLamp(active())) turn(180)
}

function selectedDoor() {
  lampInfo()
  doorInfo(active())
  root.children.forEach((a, i) => {
    let mark = doorMap.get(a)
    if (mark) mark.arcs.visible = i === sel
  })
}
function showDoorMarks() {
  doorMarks.visible = $('doorToggle').checked
  draw()
  try {
    localStorage.setItem('corsa-door-marks', doorMarks.visible ? 'show' : 'hide')
  } catch {}
}
try {
  $('doorToggle').checked = localStorage.getItem('corsa-door-marks') !== 'hide'
} catch {}
doorMarks.visible = $('doorToggle').checked
$('doorToggle').onchange = showDoorMarks
$('doorFlip').onclick = () => {
  if (isDoor(active())) turn(180)
}

function pose(a, p) {
  let [x, y, z] = mid(p),
    [w, l, h] = dims(p)
  a.position.set(x, z, -y)
  a.rotation.y = p.h
  a.scale.set(w, h, l)
  a.visible = lvl() < 0 || story(p) <= lvl()
  if (tileMap.has(a)) syncTile(a, tileMap.get(a))
  if (doorMap.has(a)) syncDoor(a, p)
  if (p === active()) pointLamp(p, a)
}
function outline() {
  line.visible = !!active() && root.children[sel]?.visible
  if (line.visible) line.box.setFromObject(root.children[sel]).expandByScalar(0.018)
  draw()
}
function rebuild() {
  const slabs = D.pieces.filter(darkSlab)
  bases = [0, 3.1, 6.2].map((z) => deckBottom(slabs.filter((p) => Math.abs(mid(p)[2] - z) <= 1.1)) ?? z)
  doorMarks.clear()
  refreshGrid()
  slabLines.clear()
  root.clear()
  for (let p of D.pieces) {
    let a = shape(PIECES.get(p.m) || p).clone()
    pose(a, p)
    a.traverse((m) => {
      if (m.isMesh) {
        m.castShadow = !m.material.transparent
        m.receiveShadow = true
      }
    })
    root.add(a)
    addGridTile(a, p)
    newDoorMark(a, p)
  }
  let L = LOTS[D.plan]
  if (grid) {
    scene.remove(grid, land)
    grid.geometry.dispose()
    grid.material.dispose()
    land.geometry.dispose()
  }
  let step = us ? 0.3048 : 1,
    N = 2 * Math.floor(L / step)
  grid = new T.GridHelper(N * step, N, 0x749891, 0x526764)
  grid.position.y = 0.003
  land = new T.Mesh(new T.BoxGeometry(2 * L, 0.12, 2 * L), mat(0x435956))
  land.receiveShadow = true
  land.position.y = -0.061
  scene.add(grid, land)
  $('items').replaceChildren(...D.pieces.map((p, i) => new Option(i + 1 + '  ' + p.n, i)))
  $('stats').innerHTML =
    '<b>' +
    D.pieces.length +
    '</b> pcs · ~$' +
    D.pieces.reduce((s, p) => s + (PIECES.get(p.m)?.price || 0), 0).toLocaleString('en-US')
  let R = { plan: D.plan }
  function lotFaults(p) {
    const half = LOTS[R.plan],
      z = (o) => [o.at[2] + o.b[2] * (o.size || 1), o.at[2] + o.b[5] * (o.size || 1)],
      [a0, a1] = z(p),
      A = corners(p),
      g = 0.12
    if (A.some(([x, y]) => Math.max(Math.abs(x), Math.abs(y)) > half + 0.02))
      return 'over the edge of the lot'
    if (a0 < g) return ''
    for (const q of D.pieces)
      if (q !== p) {
        const [b0, b1] = z(q)
        if (Math.min(a1, b1) - Math.max(a0, b0) < -g) continue
        const B = corners(q)
        let apart = false
        for (const h of [p.h, p.h + Math.PI / 2, q.h, q.h + Math.PI / 2]) {
          const c = Math.cos(h),
            s = Math.sin(h),
            f = (P) => {
              const d = P.map(([x, y]) => x * c + y * s)
              return [Math.min(...d), Math.max(...d)]
            },
            [x0, x1] = f(A),
            [y0, y1] = f(B)
          if (Math.min(x1, y1) - Math.max(x0, y0) < -g) apart = true
        }
        if (!apart) return ''
      }
    return 'floating: nothing under it'
  }
  let issues = $('issues')
  issues.replaceChildren()
  const floors = D.pieces.filter(slab),
    seen = new Map()
  $('levels').textContent =
    'Floor pieces by base height · ' +
    ['Ground', 'Upper', 'Roof+']
      .map((name, n) => name + ' ' + floors.filter((p) => Math.min(2, story(p)) === n).length)
      .join(' · ')
  copySummary()
  const upperCount = D.pieces.filter((p) => story(p) === 1).length
  $('removeUpper').disabled = !upperCount
  $('removeHint').textContent = upperCount
    ? upperCount + ' pieces on Upper by base height. Ctrl+Z restores them.'
    : 'No pieces on Upper.'
  $('raised').disabled = !footing().length
  exportPlan()
  D.pieces.forEach((p, i) => {
    if (!slab(p)) return
    const [x, y, z] = mid(p),
      key = [p.m, p.size, Math.round(p.h * 10000)].join('|')
    const group = seen.get(key) || [],
      tol = Math.min(
        0.15,
        ...dims(p)
          .slice(0, 2)
          .map((v) => v * 0.1),
      )
    const match = group.find((q) => Math.abs(z - q.z) < 0.002 && Math.hypot(x - q.x, y - q.y) < tol)
    group.push({ x, y, z, i })
    seen.set(key, group)
    if (match) {
      const b = document.createElement('button')
      b.textContent = 'Floor ' + (i + 1) + ' overlaps ' + (match.i + 1) + ' · select copy'
      b.onclick = () => {
        select(i)
        fit(true)
      }
      issues.append(b)
    }
  })
  let errors = 0
  D.pieces.forEach((p, i) => {
    let fault = !p.known ? 'Unknown model' : lotFaults(p)
    if (!fault) return
    if (++errors > 15) return
    let el = document.createElement('button')
    el.textContent = i + 1 + ' · ' + fault
    el.onclick = () => {
      select(i)
      fit(true)
    }
    issues.append(el)
  })
  let label = document.createElement('p')
  label.textContent =
    issues.childElementCount > errors
      ? 'Check overlapping floors'
      : errors
        ? errors + ' placement warnings'
        : '✓ Bounds and support checked'
  if (errors) label.className = 'warning'
  issues.prepend(label)
  if (D.pieces.length > 300) issues.prepend('Over 300 pieces. Some may disappear at distance.')
  let ids = [...new Set(D.pieces.map((p) => p.m))]
  $('coverage').textContent =
    ids.filter((m) => models.has(m)).length + ' of ' + ids.length + ' unique scene models linked'
  syncScene()
  select(sel)
}
const tr = new T.WebGLRenderer({ alpha: true, antialias: true, preserveDrawingBuffer: true }),
  ts = new T.Scene(),
  tc = new T.OrthographicCamera(-1, 1, 1, -1, 0.01, 150)
tr.setSize(208, 154)
light(ts)
function thumb(o) {
  if (photos.has(o.m)) return photos.get(o.m)
  if (!thumbs.has(o.m)) {
    let a = shape(o).clone(),
      [w, l, h] = dims(o)
    a.scale.set(w, h, l)
    a.position.y = -h / 2
    ts.add(a)
    let r = Math.hypot(w, l, h) * 0.51
    tc.zoom = 1 / r
    tc.position
      .set(0.63, 0.55, 1)
      .normalize()
      .multiplyScalar(r * 2 + 1)
    tc.lookAt(0, 0, 0)
    tc.updateProjectionMatrix()
    tr.render(ts, tc)
    thumbs.set(o.m, tr.domElement.toDataURL())
    ts.remove(a)
  }
  return thumbs.get(o.m)
}
function pic(o) {
  let img = new Image()
  img.src = thumb(o)
  img.alt = o.n
  return img
}
const featuredIds = [
  'td_resi_wall_windows_b_1f',
  'mint_bk04_penthouse_sliding_door_01',
  'prop_am_code_block_5x5',
  'mint_doorframe_2m_02a',
  'prop_am_bed_king_02a',
  'prop_am_sofa_11a_3s',
  'prop_am_table_dining_08a',
  'prop_am_pool_table_01a',
  'prop_am_chair_wicker_01b',
  'mint_bk04_tree_01',
  'prop_am_light_chandelier_01a',
  'prop_am_tv_11a',
]
const featured = featuredIds.map((id) => PIECES.get(id)).filter(Boolean)
const libraryOrder = [...featured, ...rows.filter((o) => !featuredIds.includes(o.m))]
function list(reset = true) {
  if (reset) page = 0
  let q = $('q').value.toLowerCase(),
    d = $('cat').value
  filter =
    !q && !d
      ? libraryOrder
      : rows.filter((o) => (!d || d === o.d) && [o.n, o.k, o.m].join(' ').toLowerCase().includes(q))
  $('cards').replaceChildren()
  $('count').textContent = filter.length + ' results · ' + photos.size + ' photos linked'
  $('prev').disabled = !page
  $('next').disabled = (page + 1) * 12 >= filter.length
  for (let o of filter.slice(page * 12, page * 12 + 12)) {
    let a = document.createElement('button'),
      b = document.createElement('b'),
      s = document.createElement('small')
    b.textContent = o.n
    s.textContent = '$' + o.price + ' · ' + (photos.has(o.m) ? 'Photo' : shape(o).userData.kind)
    a.append(pic(o), b, s)
    a.title =
      o.n +
      ' • ' +
      dims(o)
        .map((x) => lengthText(x))
        .join(' × ') +
      ' • ' +
      o.m
    a.onclick = () => add(o)
    a.draggable = true
    a.ondragstart = (e) => {
      dropID = o.m
      e.dataTransfer.setData('text/plain', o.m)
    }
    a.ondragend = clearGhost
    $('cards').append(a)
  }
}
function select(i) {
  sel = D.pieces[i] ? i : -1
  for (let b of $('strip').children) b.classList.toggle('current', b.dataset.model === active()?.m)
  $('items').selectedIndex = sel
  let p = active()
  $('elev').hidden = !p
  $('props').hidden = !p
  $('asset').replaceChildren()
  $('title').textContent = p ? p.n : 'Select a piece'
  $('focus').disabled = !p
  selectedDoor()
  outline()
  if (!p) return
  let o = PIECES.get(p.m) || p,
    s = document.createElement('small')
  s.textContent =
    o.m +
    ' · ' +
    shape(o).userData.kind +
    ' in 3D · ' +
    swapDims(p)
      .map((x) => lengthText(x))
      .join(' × ')
  $('asset').append(pic(o), s)
  if (repeatable(p)) {
    let tip = document.createElement('p')
    tip.style.color = '#a0f4ce'
    tip.textContent = 'Shift-drag to repeat. Drag sideways from an end to turn a corner.'
    $('asset').append(tip)
  }
  sizeUI(p)
  ;[...mid(p), (p.h * 180) / Math.PI, p.size].forEach(
    (x, j) => ($('v' + j).value = us && j < 3 ? lengthText(x, 2) : +x.toFixed(4)),
  )
}
function remember() {
  history.push(JSON.stringify([D, lvl()]))
  if (history.length > 50) history.shift()
  future = []
  changed = true
}
function restore(from, to) {
  if (!from.length) return
  to.push(JSON.stringify([D, lvl()]))
  let [prev, lev] = JSON.parse(from.pop())
  $('level').value = lev
  load(prev, false)
  changed = true
}
function load(d, reset = true) {
  D = d
  sel = -1
  $('lot').value = D.plan
  syncTitles()
  if (reset) {
    $('replaceDeck').checked = false
    history = []
    future = []
    changed = false
    $('level').value = -1
    top = false
  }
  rebuild()
  if (reset) fit()
}
function read(s, file) {
  let d = parseDesign(s)
  d.filename = stem(file || d.name)
  d.custom = file && d.name !== d.filename && !/^(New villa|Design)$/i.test(d.name) ? menuTitle(d.name) : ''
  setTitle(d, d.custom || d.filename)
  if (
    !Object.hasOwn(LOTS, d.plan) ||
    d.pieces.some(
      (p) =>
        p.at.length !== 3 ||
        !p.at.every(Number.isFinite) ||
        !Number.isFinite(p.h) ||
        p.size <= 0 ||
        !isFinite(p.size),
    )
  )
    return msg('Choose a valid Vice Living empty-lot design.')
  if (!changed || confirm('Replace the current design? Export first to keep your edits.')) load(d)
}
function snap(x) {
  let k = +$('snap').value
  return k ? Math.round(x / k) * k : x
}
function atCenter() {
  return [snap(ctl.target.x), snap(-ctl.target.z)]
}
const kind = (p) => PIECES.get(p.m)?.k || ''
const wall = (p) => ['Walls', 'Windows & Glass', 'Panels', 'Doorframes', 'Slats'].includes(kind(p))
function axes(h) {
  let c = Math.cos(h),
    s = Math.sin(h)
  return [
    [c, s],
    [-s, c],
  ]
}
const dp = (v, w) => v[0] * w[0] + v[1] * w[1]
function height(x, y, level = base(), skip = null) {
  let z = level
  for (let p of D.pieces)
    if (p !== skip && slab(p)) {
      let [a, b, c] = mid(p)
      if (Math.abs(c - level) > 0.6) continue
      let [w, l, h] = dims(p),
        [u, v] = axes(p.h),
        d = [x - a, y - b]
      if (Math.abs(dp(d, u)) <= w / 2 + 0.002 && Math.abs(dp(d, v)) <= l / 2 + 0.002) z = Math.max(z, c + h)
    }
  return z
}
const darkSlab = (p) => p.m === 'prop_am_code_block_5x5' || p.m === 'prop_am_code_block_1x1'
function align(p, x, y, z, free = false, prior = null, placing = false) {
  if (free) return { x, y, z, h: p.h, label: 'Free move' }
  let result = { x: snap(x), y: snap(y), z, h: p.h, label: +$('snap').value ? 'Grid' : 'Free move' },
    best = Infinity
  if (!$('magnet').checked) return result
  const r = +$('reach').value,
    pm = dims(p),
    pa = axes(p.h),
    L = LOTS[D.plan],
    isSlab = slab(p)
  function candidate(q, X, Y, label, score, h = p.h, Z = z) {
    if (score >= best) return
    const c = Math.abs(Math.cos(h)),
      s = Math.abs(Math.sin(h))
    if (
      Math.abs(X) + (c * pm[0] + s * pm[1]) / 2 > L + 0.002 ||
      Math.abs(Y) + (s * pm[0] + c * pm[1]) / 2 > L + 0.002
    )
      return
    best = score
    result = { x: X, y: Y, z: Z, h, label, q }
  }
  for (let q of D.pieces) {
    if (p === q) continue
    let [a, b, c] = mid(q),
      qm = dims(q),
      sticky = q === prior,
      R = r * (sticky ? 1.45 : 1),
      bonus = sticky ? r * 0.2 : 0
    if (slab(q) !== isSlab) {
      if (!isSlab && wall(p) && Math.abs(c + qm[2] - z) < 0.16) {
        let qa = axes(q.h),
          long = pm[0] >= pm[1] ? 0 : 1,
          delta = [x - a, y - b]
        for (let k = 0; k < 2; k++) {
          let u = qa[k],
            v = qa[1 - k]
          if (Math.abs(dp(v, pa[long])) < 0.99999) continue
          let dx = dp(delta, u),
            dy = dp(delta, v),
            edge = qm[k] / 2,
            off = Math.sign(dx || 1) * (edge - pm[1 - long] / 2) - dx
          if (Math.abs(off) > R || Math.abs(dy) > qm[1 - k] / 2 + R) continue
          let diff = (qm[1 - k] - pm[long]) / 2,
            shift = [0, diff, -diff].map((t) => t - dy).sort((x, y) => Math.abs(x) - Math.abs(y))[0]
          if (Math.abs(shift) > R) shift = 0
          candidate(
            q,
            x + u[0] * off + v[0] * shift,
            y + u[1] * off + v[1] * shift,
            'Floor edge',
            Math.abs(off) + 0.08 - bonus,
            p.h,
            c + qm[2],
          )
        }
      }
      continue
    }
    if (darkSlab(p) && darkSlab(q)) {
      // Match bases within this storey, including manually elevated decks.
      if (Math.abs(c - z) > 0.22 || story(q) !== storyAt(z)) continue
      const qa = axes(q.h),
        delta = [x - a, y - b],
        quarter = Math.PI / 2
      const h = q.h + Math.round((p.h - q.h) / quarter) * quarter
      if (!placing && Math.abs(h - p.h) > 0.001) continue
      const half = qm[0] / 2,
        ph = pm[0] / 2,
        edge = half + ph
      const reach = R * Math.max(1, Math.min(3, Math.min(half, ph) * 1.2))
      for (let k = 0; k < 2; k++) {
        const u = qa[k],
          v = qa[1 - k],
          dx = dp(delta, u),
          dy = dp(delta, v)
        const off = Math.sign(dx || 1) * edge - dx
        // A palette drop can aim at the seam or at the new slab's center.
        const seam =
          placing &&
          Math.abs(Math.abs(dx) - half) <= Math.min(reach, half * 0.35) &&
          Math.abs(dy) <= half + 0.001
        if (Math.abs(off) > reach && !seam) continue
        if (Math.abs(dy) > edge + reach) continue
        const shifts = [0, half - ph, ph - half, edge, -edge]
          .map((t) => t - dy)
          .sort((a, b) => Math.abs(a) - Math.abs(b))
        const joint = Math.abs(shifts[0]) <= reach,
          shift = joint ? shifts[0] : 0
        if (!joint && Math.abs(dy) >= edge) continue
        const score =
          Math.abs(off) + Math.abs(c - z) + 0.15 * Math.abs(shift) - (joint ? reach * 0.6 : 0) - bonus
        candidate(
          q,
          x + u[0] * off + v[0] * shift,
          y + u[1] * off + v[1] * shift,
          joint ? 'Slab corner / center' : 'Slab edge',
          score,
          h,
          c,
        )
      }
      continue
    }
    if (Math.min(z + pm[2], c + qm[2]) - Math.max(z, c) < 0.003) continue
    if (isSlab && Math.abs(c - z) > 0.04) continue
    let delta = [x - a, y - b],
      qa = axes(q.h)
    if (kind(p) === 'Doors' && kind(q) === 'Doorframes' && Math.abs(c - z) < 0.3) {
      let h = q.h + (Math.cos(p.h - q.h) < 0 ? Math.PI : 0)
      let offset = qm[0] > pm[0] * 1.7 ? (Math.sign(dp(delta, qa[0]) || 1) * pm[0]) / 2 : 0
      let X = a + offset * qa[0][0],
        Y = b + offset * qa[0][1],
        dist = Math.hypot(x - X, y - Y)
      if (dist < Math.max(0.45, R * 2)) candidate(q, X, Y, 'Doorframe', -3 + dist, h, c)
      continue
    }
    if (linear(p) && linear(q) && Math.abs(c - z) < 0.12) {
      let u = pa[pm[0] >= pm[1] ? 0 : 1],
        v = qa[qm[0] >= qm[1] ? 0 : 1]
      for (let i of [-1, 1])
        for (let j of [-1, 1]) {
          let A = (Math.max(pm[0], pm[1]) / 2) * i,
            B = (Math.max(qm[0], qm[1]) / 2) * j
          let X = a + B * v[0] - A * u[0],
            Y = b + B * v[1] - A * u[1],
            dist = Math.hypot(x - X, y - Y)
          if (dist < R * 1.3)
            candidate(q, X, Y, wall(p) ? 'Wall joint' : 'End joint', dist - R * 1.5 - bonus, p.h, c)
        }
    }
    for (let k = 0; k < 2; k++) {
      let u = qa[k],
        v = qa[1 - k],
        dx = dp(delta, u),
        dy = dp(delta, v)
      let radius = (n) => (Math.abs(dp(n, pa[0])) * pm[0] + Math.abs(dp(n, pa[1])) * pm[1]) / 2
      let edge = qm[k] / 2 + radius(u),
        off = Math.sign(dx || 1) * edge - dx
      if (Math.abs(off) > R) continue
      let half = qm[1 - k] / 2,
        ph = radius(v)
      if (Math.abs(dy) > half + ph + 0.001) continue
      let choices = [0, half - ph, ph - half],
        shift = choices.map((t) => t - dy).sort((a, b) => Math.abs(a) - Math.abs(b))[0]
      let corner = Math.abs(shift) <= R
      if (!corner) shift = 0
      let X = x + u[0] * off + v[0] * shift,
        Y = y + u[1] * off + v[1] * shift
      candidate(
        q,
        X,
        Y,
        corner ? 'Edge + alignment' : 'Flush edge',
        Math.abs(off) + (corner ? 0.2 * Math.abs(shift) - R * 0.5 : 0) - bonus,
      )
    }
  }
  return result
}
const guide = new T.Box3Helper(new T.Box3(), 0xffcd79)
guide.visible = false
scene.add(guide)
function showGuide(o) {
  guide.visible = false
  if (o?.q) {
    let obj = root.children[D.pieces.indexOf(o.q)]
    if (obj?.visible) {
      guide.box.setFromObject(obj).expandByScalar(0.014)
      guide.visible = true
    }
  }
  $('feedback').textContent = o ? o.label + (o.q ? ' · ' + o.q.n : '') : ''
  draw()
}
function applyPosition(p, t) {
  p.h = t.h
  move(p, t.x, t.y, t.z)
}
function add(o, pos, free = false) {
  let [x, y] = pos || [ctl.target.x, -ctl.target.z],
    p = piece(o, x, y, base()),
    z = pos?.[2] ?? (slab(p) ? base() : height(x, y))
  let t = align(p, x, y, z, free, null, !!pos)
  if (!slab(p) && !t.q && Math.abs(z - base()) < 0.001) t.z = height(t.x, t.y)
  applyPosition(p, t)
  remember()
  sel = D.pieces.push(p) - 1
  rebuild()
  if (t.q) msg(t.label + ' · ' + t.q.n)
}
function update(fn) {
  let p = active()
  if (!p) return
  remember()
  fn(p)
  rebuild()
}
function minScale(p) {
  return PIECES.get(p.m)?.d === 'Building' ? 0.2 : 0.5
}
function setScale(p, factor) {
  const a = mid(p)
  p.size = +Math.min(2, Math.max(minScale(p), factor)).toFixed(6)
  p.tail[0] ||= '0'
  p.tail[1] = String(p.size)
  move(p, ...a)
}
const sizeBars = [$('widthBar'), $('heightBar')]
function syncBars(p) {
  let a = swapDims(p)
  sizeBars.forEach((bar, i) => {
    bar.min = minScale(p)
    bar.value = p.size
    bar.setAttribute('aria-valuetext', lengthText(a[i ? 2 : 0], 2))
  })
}
let resizing = null
function resetBarPreview() {
  if (!resizing) return
  resizing = null
  if (active()) {
    pose(root.children[sel], active())
    select(sel)
  }
}
for (let bar of sizeBars) {
  bar.oninput = () => {
    let p = active()
    if (!p) return
    let preview = structuredClone(p)
    setScale(preview, +bar.value)
    resizing = p
    pose(root.children[sel], preview)
    outline()
    sizeUI(preview)
    $('v4').value = preview.size
    $('sizeResult').textContent = 'Linked · ' + Math.round(preview.size * 100) + '% · Release to apply'
    $('asset').querySelector('small').textContent =
      preview.m +
      ' · ' +
      swapDims(preview)
        .map((x) => lengthText(x))
        .join(' × ')
  }
  bar.onchange = () => {
    if (!resizing || resizing !== active()) return
    let factor = +bar.value
    if (Math.abs(active().size - factor) < 1e-7) return resetBarPreview()
    resizing = null
    update((p) => setScale(p, factor))
  }
  bar.onpointercancel = resetBarPreview
  bar.onblur = resetBarPreview
  bar.onpointerup = () => {
    if (resizing) bar.onchange()
  }
  bar.onkeydown = (e) => {
    if (e.key === 'Escape') {
      e.stopPropagation()
      resetBarPreview()
    }
    if (['PageUp', 'PageDown'].includes(e.key)) e.stopPropagation()
  }
}

function sizeUI(p) {
  syncBars(p)
  const [w, d, h] = swapDims(p)
  $('newWidth').value = us ? lengthText(w, 2) : +w.toFixed(4)
  $('newHeight').value = us ? lengthText(h, 2) : +h.toFixed(4)
  $('v4').min = minScale(p)
  $('v4').max = 2
  $('sizeResult').textContent = 'Linked proportions · ' + minScale(p) + '× to 2×'
  $('resizeApply').disabled = true
  $('extend').hidden = !(wall(p) || /window|glass panel/i.test(p.n) || slab(p))
  $('elevValue').textContent = lengthText(mid(p)[2], 2)
  $('zStep').options[0].textContent = us ? '¼ in' : '1 cm'
  $('zStep').options[1].textContent = us ? '1 in' : '5 cm'
  $('zStep').options[2].textContent = us ? '6 in' : '10 cm'
  $('zStep').options[3].textContent = us ? '1 ft' : '50 cm'
}
function proposedSize(index) {
  let p = active(),
    field = $(index ? 'newHeight' : 'newWidth'),
    value = field.value.trim(),
    n = us ? parseUS(value) : Number(value)
  let orig = swapDims({ ...p, size: 1 }),
    s = n / orig[index],
    valid = Number.isFinite(s) && s >= minScale(p) - 0.0002 && s <= 2.0002
  $('resizeApply').disabled = !valid
  if (!valid) {
    $('sizeResult').textContent =
      'Enter ' + lengthText(orig[index] * minScale(p), 2) + ' to ' + lengthText(orig[index] * 2, 2)
    return
  }
  s = Math.min(2, Math.max(minScale(p), s))
  let other = index ? 0 : 2,
    formatted = (v) => (us ? lengthText(v, 2) : +v.toFixed(4))
  $(index ? 'newWidth' : 'newHeight').value = formatted(orig[other] * s)
  $('sizeResult').textContent = 'All dimensions scale together · ' + s.toFixed(3) + '×'
  syncBars({ ...p, size: s })
  $('resizeApply').dataset.factor = s
}
$('newWidth').oninput = () => proposedSize(0)
$('newHeight').oninput = () => proposedSize(2)
$('resizeApply').onclick = () => update((p) => setScale(p, +$('resizeApply').dataset.factor))
for (let id of ['newWidth', 'newHeight'])
  $(id).onkeydown = (e) => {
    if (e.key === 'Enter') $('resizeApply').click()
  }
function extendSide(sign) {
  let p = active()
  if (!p) return
  let q = structuredClone(p),
    [w, d] = dims(p),
    axis = d > w ? 1 : 0,
    dir = axes(p.h)[axis],
    dist = sign * Math.max(w, d)
  q.at[0] += dist * dir[0]
  q.at[1] += dist * dir[1]
  if (corners(q).some(([x, y]) => Math.max(Math.abs(x), Math.abs(y)) > LOTS[D.plan] + 0.002))
    return msg('The next panel would extend beyond the lot.')
  let [x, y, z] = mid(q)
  if (
    D.pieces.some((t) => {
      let [a, b, c] = mid(t)
      return Math.hypot(x - a, y - b, z - c) < 0.005
    })
  )
    return msg('A piece already occupies that position.')
  remember()
  sel = D.pieces.push(q) - 1
  rebuild()
  msg('Added a matching panel at the same height')
}
$('extendL').onclick = () => extendSide(-1)
$('extendR').onclick = () => extendSide(1)
function increment() {
  return (us ? [0.00635, 0.0254, 0.1524, 0.3048] : [0.01, 0.05, 0.1, 0.5])[$('zStep').selectedIndex]
}
function showRaised(p) {
  if (lvl() >= 0 && story(p) > lvl()) $('level').value = story(p) <= 2 ? story(p) : -1
}
function lift(sign, fine = false) {
  const p = active()
  if (!p || drag) return
  update((o) => {
    o.at[2] += sign * (fine ? (us ? 0.00635 : 0.01) : increment())
    showRaised(o)
  })
  msg('Base height · ' + lengthText(mid(p)[2], 2))
}
$('lift').onclick = () => lift(1)
$('lower').onclick = () => lift(-1)
$('floorDrop').onclick = () =>
  update((p) => {
    let [x, y] = mid(p),
      level = lvl() < 0 ? levelBase(story(p)) : base()
    move(p, x, y, slab(p) ? level : height(x, y, level, p))
  })
function moveCamera(s) {
  let delta = s * (us ? 0.3048 : 0.3)
  cam.position.y += delta
  ctl.target.y += delta
  ctl.update()
  draw()
}
$('camUp').onclick = () => moveCamera(1)
$('camDown').onclick = () => moveCamera(-1)
function wheelLift(e) {
  if (!active() || !e.shiftKey || !e.deltaY || drag) return
  e.preventDefault()
  e.stopImmediatePropagation()
  lift(-Math.sign(e.deltaY), e.altKey)
}
canvas.addEventListener('wheel', wheelLift, { capture: true, passive: false })

function turn(deg) {
  update((p) => {
    let a = mid(p)
    p.h += (deg * Math.PI) / 180
    move(p, ...a)
  })
}
function linear(p) {
  return (
    wall(p) ||
    ['Doors', 'Fences', 'Gates', 'Railings', 'Dividers', 'Curtains & Blinds'].includes(kind(p)) ||
    PIECES.get(p.m)?.d === 'Wall Art'
  )
}
function copyTarget(p) {
  const [x, y, z] = mid(p),
    uv = axes(p.h),
    size = dims(p),
    limit = LOTS[D.plan]
  const floor = darkSlab(p),
    line = linear(p),
    first = (line || Math.min(...size.slice(0, 2)) < 0.025) && size[1] > size[0] ? 1 : 0
  const dirs = line ? [first] : [first, 1 - first]
  const gap = $('magnet').checked || floor ? 0 : 0.1
  const occupied = []
  for (const t of D.pieces) {
    if (t === p) continue
    if (floor) {
      if (!slab(t) || story(t) !== story(p)) continue
      occupied.push({ ...wallBody(t), z: 0, h: 1 })
    } else {
      if (darkSlab(t)) continue
      if (
        t.m !== p.m &&
        ['Rugs', 'Door & Bath Mats'].includes(kind(t)) &&
        !['Rugs', 'Door & Bath Mats'].includes(kind(p))
      )
        continue
      if (line && !linear(t)) continue
      occupied.push(wallBody(t))
    }
  }
  for (const axis of dirs)
    for (const sign of [1, -1]) {
      const q = structuredClone(p),
        step = (size[axis] + gap) * sign
      move(q, x + uv[axis][0] * step, y + uv[axis][1] * step, z)
      if (corners(q).some(([a, b]) => Math.max(Math.abs(a), Math.abs(b)) > limit + 0.001)) continue
      const box = wallBody(q)
      if (floor) {
        box.z = 0
        box.h = 1
      }
      if (occupied.some((t) => crosses(box, t, 0.001))) continue
      return q
    }
}
function copy() {
  const p = active()
  if (!p || drag) return
  const q = copyTarget(p)
  if (!q)
    return msg(
      linear(p)
        ? 'No room at either end. Select the last piece in the row.'
        : 'No open edge. Select a piece with room beside it.',
    )
  remember()
  sel = D.pieces.push(q) - 1
  rebuild()
}
function del() {
  update(() => {
    D.pieces.splice(sel, 1)
    sel = -1
  })
}
;['X (m)', 'Y (m)', 'Base Z (m)', 'Heading °', 'Scale ×'].forEach((n, j) => {
  let l = document.createElement('label')
  l.textContent = n
  let v = document.createElement('input')
  v.type = 'number'
  v.id = 'v' + j
  v.step = j === 3 ? 15 : 0.05
  v.onchange = () =>
    update((p) => {
      let a = mid(p),
        x = us && j < 3 ? parseUS(v.value) : v.valueAsNumber
      if (!Number.isFinite(x)) {
        msg(us && j < 3 ? 'Use 6′ 2″, 74″ or decimal feet' : 'Enter a number')
        return
      }
      if (j < 3) a[j] = x
      else if (j === 3) p.h = (x * Math.PI) / 180
      else {
        setScale(p, x)
      }
      move(p, ...a)
      if (j === 2) showRaised(p)
    })
  l.append(v)
  $('fields').append(l)
})
const ray = new T.Raycaster()
function hit(e) {
  let r = canvas.getBoundingClientRect()
  ray.setFromCamera(
    new T.Vector2(((e.clientX - r.left) / r.width) * 2 - 1, 1 - ((e.clientY - r.top) / r.height) * 2),
    cam,
  )
  let hits = ray.intersectObjects(
    root.children.filter((a) => a.visible),
    true,
  )
  for (let h of hits) {
    let a = h.object
    while (a.parent !== root) a = a.parent
    let i = root.children.indexOf(a)
    if (e.altKey && slab(D.pieces[i]) && i !== sel) continue
    return { i, point: h.point }
  }
  return { i: -1 }
}
function plane(z) {
  return ray.ray.intersectPlane(new T.Plane(new T.Vector3(0, 1, 0), -z), new T.Vector3())
}
const runGroup = new T.Group(),
  runMat = new T.MeshBasicMaterial({
    color: 0x66f7be,
    transparent: true,
    opacity: 0.62,
    depthWrite: false,
    side: T.DoubleSide,
  })
scene.add(runGroup)
function repeatable(p) {
  return p && wall(p) && structural(p)
}
function wallBody(p) {
  const [x, y, z] = mid(p),
    [w, d, h] = swapDims(p)
  return { x, y, z, w, d, h, uv: axes(p.h + axisOf(p)) }
}
function crosses(a, b, tolerance = 0.012) {
  if (Math.min(a.z + a.h, b.z + b.h) - Math.max(a.z, b.z) < Math.min(0.01, tolerance)) return false
  let delta = [b.x - a.x, b.y - a.y]
  for (let n of [...a.uv, ...b.uv]) {
    let extent = (o) => (o.w * Math.abs(dp(n, o.uv[0])) + o.d * Math.abs(dp(n, o.uv[1]))) / 2
    if (Math.abs(dp(delta, n)) >= extent(a) + extent(b) - tolerance) return false
  }
  return true
}
function beginRun(d, p) {
  clearTimeout(toast)
  $('msg').textContent = ''
  d.run = true
  d.original = p
  d.queue = []
  d.body = wallBody(p)
  d.existing = D.pieces.filter((q) => q !== p && repeatable(q)).map(wallBody)
  const { x, y, uv } = d.body
  d.grab = dp([d.point.x - x, -d.point.z - y], uv[0])
  d.end = d.grab < 0 ? -1 : 1
  showGuide({ label: 'Drag along the wall or turn 90° · Esc cancels' })
}
function previewRun(e, d) {
  const rect = canvas.getBoundingClientRect()
  ray.setFromCamera(
    new T.Vector2(
      ((e.clientX - rect.left) / rect.width) * 2 - 1,
      1 - ((e.clientY - rect.top) / rect.height) * 2,
    ),
    cam,
  )
  const point = plane(d.point.y)
  if (!point) {
    runGroup.clear()
    d.queue = []
    showGuide({ label: 'Point at the lot' })
    return
  }
  const {
    x,
    y,
    z,
    w,
    d: thick,
    uv: [along, across],
  } = d.body
  const diff = [point.x - d.point.x, d.point.z - point.z],
    dx = dp(diff, along),
    dy = dp(diff, across)
  const corner = Math.abs(dy) > Math.abs(dx) * (d.turning ? 0.84 : 1.12)
  d.turning = corner
  const sign = (corner ? dy : dx) < 0 ? -1 : 1
  const end = corner ? d.end : sign
  const count = Math.round(Math.abs(corner ? dy : dx) / w)
  const key = [corner, sign, end, count].join(',')
  if (d.previewKey === key) return
  d.previewKey = key
  d.queue = []
  runGroup.clear()
  let stop = ''
  for (let j = 1; j <= count; j++) {
    let q = structuredClone(d.original)
    let a = corner ? (end * (w - thick)) / 2 : sign * j * w,
      b = corner ? sign * ((j - 0.5) * w + thick / 2) : 0
    if (corner) q.h += (end * sign * Math.PI) / 2
    move(q, x + along[0] * a + across[0] * b, y + along[1] * a + across[1] * b, z)
    if (corners(q).some(([X, Y]) => Math.max(Math.abs(X), Math.abs(Y)) > LOTS[D.plan] + 0.001)) {
      stop = 'Lot boundary'
      break
    }
    let body = wallBody(q)
    if (d.existing.some((o) => crosses(body, o))) {
      stop = 'Wall in the way'
      break
    }
    d.queue.push(q)
    let mesh = shape(PIECES.get(q.m) || q).clone()
    mesh.traverse((m) => {
      if (m.isMesh) m.material = runMat
    })
    pose(mesh, q)
    runGroup.add(mesh)
  }
  const n = d.queue.length
  showGuide({
    label:
      (corner ? '90° corner' : 'Straight') +
      ' · +' +
      n +
      ' wall' +
      (n === 1 ? '' : 's') +
      ' · ' +
      lengthText(n * w) +
      (stop ? ' · ' + stop : ' · Esc cancels'),
  })
}
function endRun(cancel = false) {
  if (!drag?.run) return
  const batch = drag.queue
  drag = null
  ctl.enabled = true
  runGroup.clear()
  showGuide(null)
  if (!cancel && batch.length) {
    remember()
    for (const p of batch) D.pieces.push(p)
    sel = D.pieces.length - 1
    rebuild()
    msg('Added ' + batch.length + ' wall' + (batch.length === 1 ? '' : 's') + ' · Ctrl+Z to undo')
  }
}
window.addEventListener('blur', () => endRun(true))
canvas.addEventListener('lostpointercapture', () => endRun(true))

canvas.addEventListener(
  'pointerdown',
  (e) => {
    if (e.button !== 0 || drag?.run) return
    let { i, point } = hit(e)
    let go = i >= 0 && (i === sel || e.shiftKey || e.altKey) && (!slab(D.pieces[i]) || !$('lock').checked)
    drag = { i, x: e.clientX, y: e.clientY, point, go, vertical: e.altKey && go }
    if (go) {
      ctl.enabled = false
      canvas.setPointerCapture(e.pointerId)
      drag.start = mid(D.pieces[i])
      drag.startH = D.pieces[i].h
      drag.level = levelBase(story(D.pieces[i]))
      drag.grounded =
        Math.abs(drag.start[2] - height(drag.start[0], drag.start[1], drag.level, D.pieces[i])) < 0.025
      select(i)
      if (e.shiftKey && !e.altKey && repeatable(D.pieces[i])) beginRun(drag, D.pieces[i])
    }
  },
  true,
)
canvas.addEventListener('pointermove', (e) => {
  if (!drag) return
  let d = drag
  if (!d.moved && Math.hypot(e.clientX - d.x, e.clientY - d.y) < 4) return
  if (d.run) {
    d.moved = true
    previewRun(e, d)
    return
  }
  if (!d.moved && d.go) remember()
  d.moved = true
  if (!d.go) return
  if (d.vertical) {
    let p = active(),
      step = increment(),
      dy =
        ((d.y - e.clientY) * cam.position.distanceTo(d.point) * 2 * Math.tan((cam.fov * Math.PI) / 360)) /
        canvas.clientHeight
    let z = d.start[2] + (e.ctrlKey ? dy : Math.round(dy / step) * step)
    move(p, d.start[0], d.start[1], z)
    pose(root.children[sel], p)
    root.children[sel].visible = true
    outline()
    $('elevValue').textContent = lengthText(z, 2)
    $('v2').value = us ? lengthText(z, 2) : +z.toFixed(4)
    showGuide({ label: 'Base height · ' + lengthText(z, 2) })
    return
  }
  let r = canvas.getBoundingClientRect()
  ray.setFromCamera(
    new T.Vector2(((e.clientX - r.left) / r.width) * 2 - 1, 1 - ((e.clientY - r.top) / r.height) * 2),
    cam,
  )
  let v = plane(d.point.y)
  if (!v) return
  let p = active()
  p.h = d.startH
  let t = align(
    p,
    d.start[0] + v.x - d.point.x,
    d.start[1] - v.z + d.point.z,
    d.start[2],
    e.ctrlKey || e.metaKey,
    d.last,
  )
  if (!slab(p) && d.grounded && t.label !== 'Doorframe') t.z = height(t.x, t.y, d.level, p)
  d.last = t.q
  applyPosition(p, t)
  pose(root.children[sel], p)
  outline()
  showGuide(t)
})
function finish(e) {
  if (!drag) return
  if (drag.run) {
    if (e.type === 'pointerup' && drag.moved) previewRun(e, drag)
    endRun(e.type !== 'pointerup')
    return
  }
  ctl.enabled = true
  showGuide(null)
  if (!drag.moved) select(drag.i)
  else if (drag.go) {
    if (drag.vertical) showRaised(active())
    rebuild()
  }
  drag = null
}
canvas.onpointerup = canvas.onpointercancel = finish
let ghost = null,
  dropID = ''
function clearGhost() {
  if (ghost) {
    scene.remove(ghost)
    if (doorMap.has(ghost)) doorMarks.remove(doorMap.get(ghost).g)
  }
  ghost = null
  dropID = ''
  lampInfo()
  showGuide(null)
}
function dropPosition(o, e) {
  let { point, i } = hit(e),
    q = D.pieces[i],
    lev = base(),
    building = o.d === 'Building'
  if (q && lvl() < 0) lev = levelBase(story(q))
  const same = q && (lvl() < 0 || story(q) === lvl())
  if (same && slab(q)) lev = mid(q)[2]
  let supported = same && !building && ['Tables', 'Storage'].includes(PIECES.get(q.m)?.d) && dims(o)[2] < 1.4
  let v = supported ? point : plane(lev)
  if (!v) return null
  let x = v.x,
    y = -v.z,
    z = kind(o) === 'Floors' ? lev : supported ? mid(q)[2] + dims(q)[2] : height(x, y, lev)
  return [x, y, z]
}
canvas.ondragover = (e) => {
  e.preventDefault()
  let o = PIECES.get(dropID)
  if (!o) return
  let pos = dropPosition(o, e)
  if (!pos) return
  let p = piece(o, ...pos),
    t = align(p, ...pos, e.ctrlKey || e.metaKey, null, true)
  applyPosition(p, t)
  if (!ghost) {
    ghost = shape(o).clone()
    scene.add(ghost)
    newDoorMark(ghost, p)
  }
  pose(ghost, p)
  ghost.visible = true
  if (doorMap.has(ghost)) syncDoor(ghost, p)
  pointLamp(p, ghost)
  if (isLamp(p)) t.label += ' · ' + doorName(lampAngle(p))
  showGuide(t)
}
canvas.ondragleave = () => {
  if (ghost) {
    ghost.visible = false
    if (doorMap.has(ghost)) doorMap.get(ghost).g.visible = false
  }
  lampInfo()
  showGuide(null)
}
canvas.ondrop = (e) => {
  e.preventDefault()
  let o = PIECES.get(e.dataTransfer.getData('text/plain') || dropID)
  clearGhost()
  if (!o) return
  let pos = dropPosition(o, e)
  if (pos) add(o, pos, e.ctrlKey || e.metaKey)
}
function room() {
  let w = +$('width').value,
    l = +$('depth').value,
    [x, y] = atCenter(),
    z = base(),
    L = LOTS[D.plan]
  if (Math.abs(x) + w / 2 + 0.1 > L || Math.abs(y) + l / 2 + 0.1 > L)
    return msg('Room exceeds the lot. Pan toward the center or reduce its size.')
  if (
    ![
      'prop_am_code_block_5x5',
      'prop_am_code_block_1x1',
      'td_resi_wall_windows_b_1f',
      'td_resi_wall_windows_a_0f',
      'prop_am_bk04_wood_04a',
      'mint_doorframe_2m_02a',
      'mint_wall_slats_01f',
      'prop_am_tilable_wood_01a',
      'prop_am_tilable_wood_02a',
    ].every((id) => PIECES.has(id))
  )
    return msg('This catalog lacks parts for the room template.')
  remember()
  let start = D.pieces.length
  const put = (i, a, b, c, r = 0, s = 1) => D.pieces.push(piece(PIECES.get(i), x + a, y + b, z + c, r, s))
  let W = w - (w % 5),
    H = l - (l % 5)
  for (let i = 0; i < W; i += 5)
    for (let j = 0; j < H; j += 5) put('prop_am_code_block_5x5', i - w / 2 + 2.5, j - l / 2 + 2.5, 0)
  for (let i = 0; i < w; i++)
    for (let j = 0; j < l; j++)
      if (i >= W || j >= H) put('prop_am_code_block_1x1', i - w / 2 + 0.5, j - l / 2 + 0.5, 0)
  for (let i = 0; i < w; i += 3) {
    let a = i - w / 2 + 1.5
    put('td_resi_wall_windows_b_1f', a, l / 2, 0.1, Math.PI)
    if (Math.abs(a) > 0.1) put('td_resi_wall_windows_a_0f', a, -l / 2, 0.1)
    else {
      for (let s of [-1, 1]) put('prop_am_bk04_wood_04a', 1.25 * s, -l / 2, 0.1, Math.PI / 2)
      put('mint_doorframe_2m_02a', 0, -l / 2, 0.1)
      put('mint_wall_slats_01f', 0, -l / 2, 2.36)
      put('prop_am_tilable_wood_01a', 0, -l / 2, 2.86, Math.PI / 2, 0.666)
      put('prop_am_tilable_wood_02a', 0, -l / 2, 3.026, Math.PI / 2, 0.666)
    }
  }
  for (let j = 0; j < l; j += 3)
    for (let s of [-1, 1])
      put('td_resi_wall_windows_b_1f', (s * w) / 2, j - l / 2 + 1.5, 0.1, (s * Math.PI) / 2)
  sel = -1
  rebuild()
  msg('Room added · ' + (D.pieces.length - start) + ' pieces')
}
function removeUpper() {
  const upper = D.pieces.filter((p) => story(p) === 1)
  if (!upper.length) return
  const lower = $('lowerRoof').checked
  const roof = lower ? D.pieces.filter((p) => story(p) >= 2) : []
  remember()
  D.pieces = D.pieces.filter((p) => story(p) !== 1)
  for (const p of roof) p.at[2] -= 3.1
  sel = -1
  $('level').value = -1
  $('lowerRoof').checked = false
  rebuild()
  msg(
    'Removed ' +
      upper.length +
      ' upper pieces' +
      (roof.length ? ' · Lowered ' + roof.length + ' roof pieces' : '') +
      ' · Ctrl+Z to undo',
  )
}
function supportTop(source) {
  const supports = source.filter((p) => (wall(p) || isDoor(p)) && dims(p)[2] >= 2)
  if (supports.length)
    return Math.round(Math.max(...supports.map((p) => mid(p)[2] + dims(p)[2])) * 1000) / 1000
}
function prepareDeck(items) {
  return $('cleanSlabs').checked ? cleanSlabs(items, PIECES).pieces : items
}
function shiftPiece(p, rise, plane) {
  // Level small slab seams while retaining intentionally stepped platforms.
  const offset = darkSlab(p) && plane != null ? mid(p)[2] - plane : 0
  p.at[2] += rise - (Math.abs(offset) <= 0.01 ? offset : 0)
}
function alignDeck(n) {
  const previous = D.pieces.filter((p) => story(p) === n - 1)
  const target = D.pieces.filter((p) => story(p) === n)
  const top = supportTop(previous)
  const items = prepareDeck(target)
  const bottom = deckBottom(items)
  if (top == null || bottom == null) return msg('Need dark slabs and full-height walls or doors below.')
  const delta = top - bottom
  if (Math.abs(delta) < 0.0005) return msg('Main slabs already sit on the wall tops.')
  if (Math.abs(top - n * 3.1) > 1.1) return msg('Wall top outside this level. Check wall heights.')
  const name = n === 1 ? 'Upper' : 'Roof'
  if (
    !confirm(
      'Move all ' +
        name +
        ' pieces ' +
        (delta > 0 ? 'up ' : 'down ') +
        lengthText(Math.abs(delta), 3) +
        '? Other levels stay in place.' +
        ($('cleanSlabs').checked ? ' Slab cleanup applies to this level.' : ''),
    )
  )
    return
  remember()
  D.pieces = D.pieces.filter((p) => story(p) !== n)
  for (const p of items) shiftPiece(p, delta, bottom)
  D.pieces.push(...items)
  sel = -1
  $('level').value = n
  rebuild()
  msg(name + ' aligned · Ctrl+Z to undo')
}
function copyPlan(n) {
  const source = D.pieces.filter((p) => story(p) === n)
  const mode = $('copyMode').value
  let items = source.filter(
    (p) =>
      mode === 'exact' ||
      mode === 'all' ||
      (mode === 'tiles' ? darkSlab(p) : PIECES.get(p.m)?.d === 'Building'),
  )
  if ($('fitWalls').checked) {
    const top = supportTop(source)
    if (top != null && items.some(darkSlab)) {
      if (Math.abs(top - (n + 1) * 3.1) > 1.1)
        return { items: [], rise: 0, error: 'Wall top outside destination level' }
      if (mode !== 'exact') items = prepareDeck(items)
      const plane = deckBottom(items)
      return { items, rise: top - plane, plane }
    }
  }
  return { items, rise: 3.1 }
}
function copySummary() {
  $('replaceLabel').style.display = $('copyMode').value === 'exact' ? 'none' : ''
  const plans = [copyPlan(0), copyPlan(1)]
  $('clone').disabled = !plans[0].items.length
  $('toRoof').disabled = !plans[1].items.length
  $('copyNote').textContent = plans
    .map(
      ({ items, rise, error }, n) =>
        error ||
        (n ? 'Upper' : 'Ground') +
          ' · ' +
          items.length +
          ' pieces' +
          (items.length ? ' up ' + lengthText(rise, 2) : ''),
    )
    .join(' / ')
}
$('copyMode').onchange = $('fitWalls').onchange = copySummary
function cloneFloor(n) {
  const { items, rise, plane } = copyPlan(n)
  const levels = [...bases]
  const bottom = deckBottom(items)
  if (bottom != null) levels[n + 1] = bottom + rise
  const dest = n ? 'Roof' : 'Upper'
  const existing = D.pieces.filter((p) => story(p) === n + 1)
  if ($('copyMode').value === 'exact') {
    if (!items.length) return
    if (D.pieces.length - existing.length + items.length + D.rest.length > 3500)
      return msg('Copy exceeds the 3,500 piece limit.')
    const copies = structuredClone(items)
    for (const p of copies) p.at[2] += rise
    const warning = existing.length
      ? 'Replace ALL ' +
        existing.length +
        ' pieces on ' +
        dest +
        ' (including furniture) with ' +
        copies.length +
        ' copies?'
      : 'Copy ' + copies.length + ' pieces to ' + dest + '?'
    const roof = n === 0 && D.pieces.some((p) => story(p) >= 2)
    if (
      (existing.length || roof) &&
      !confirm(
        warning +
          (roof ? ' The roof stays in place. Check its height after copying.' : '') +
          ' Ctrl+Z undoes this copy.',
      )
    )
      return
    remember()
    const remove = new Set(existing)
    D.pieces = D.pieces.filter((p) => !remove.has(p))
    D.pieces.push(...copies)
    $('level').value = n + 1
    sel = -1
    rebuild()
    msg('Copied all ' + copies.length + ' pieces to ' + dest + ' · Ctrl+Z to undo')
    return
  }
  const replaced = new Set($('replaceDeck').checked && items.some(darkSlab) ? existing.filter(darkSlab) : [])
  const keep = existing.filter((p) => !replaced.has(p))
  const decks = keep.filter(darkSlab).map((p) => ({ ...wallBody(p), z: 0, h: 1 }))
  const queue = []
  const key = (p) => [p.m, ...p.at.map((v) => v.toFixed(3)), p.h.toFixed(4), p.size].join('|')
  const seen = new Set(keep.map(key))
  for (const p of items) {
    const q = structuredClone(p)
    shiftPiece(q, rise, plane)
    if (story(q, levels) !== n + 1 || seen.has(key(q))) continue
    if (darkSlab(q)) {
      const box = { ...wallBody(q), z: 0, h: 1 }
      if (decks.some((t) => crosses(box, t, 0.002))) continue
      decks.push(box)
    }
    seen.add(key(q))
    queue.push(q)
  }
  const skipped = items.length - queue.length
  if (!queue.length) return msg('No new pieces. ' + dest + ' already covers these positions.')
  const warning =
    (replaced.size ? ' Replace ' + replaced.size + ' existing dark slabs.' : ' Existing pieces will stay.') +
    (skipped
      ? ' Skip ' +
        skipped +
        ' conflicting or out-of-level pieces. Overlapping slabs are skipped whole, which can leave gaps.'
      : '')
  const roof = D.pieces.filter((p) => darkSlab(p) && story(p) === 2)
  const roofConflict =
    n === 0 &&
    roof.length &&
    queue.some((p) => wall(p) && mid(p)[2] + dims(p)[2] > Math.min(...roof.map((r) => mid(r)[2])) + 0.01)
  const note = roofConflict
    ? ' Some copied walls extend above the current roof base. The roof will not move.'
    : ''
  if (
    (existing.length || skipped || roofConflict) &&
    !confirm('Add ' + queue.length + ' pieces to ' + dest + '?' + warning + note)
  )
    return
  remember()
  D.pieces = D.pieces.filter((p) => !replaced.has(p))
  $('replaceDeck').checked = false
  D.pieces.push(...queue)
  $('level').value = n + 1
  sel = -1
  rebuild()
  msg('Added ' + queue.length + ' pieces to ' + dest + ' · Ctrl+Z to undo')
}
const byID = new Map(rows.map((o) => [o.m.toLowerCase(), o]))
async function parseModels(records) {
  const valid = []
  for (let record of records) {
    let o = PIECES.get(record.id)
    if (!o) continue
    let f = record.blob
    try {
      let a
      if (/\.obj$/i.test(record.name)) {
        a = new OBJLoader().parse(await f.text())
        a.traverse((m) => {
          if (m.isMesh) m.material = mat(white)
        })
      } else {
        let manager = new T.LoadingManager()
        manager.setURLModifier((u) => {
          if (!/^(blob:|data:)/.test(u)) throw Error('External files unsupported')
          return u
        })
        a = (await new GLTFLoader(manager).parseAsync(await f.arrayBuffer(), '')).scene
      }
      let bounds = new T.Box3().setFromObject(a),
        v = bounds.getSize(new T.Vector3()),
        c = bounds.getCenter(new T.Vector3())
      if (bounds.isEmpty()) continue
      let g = new T.Group(),
        inner = new T.Group()
      inner.add(a)
      inner.position.set(-c.x, -bounds.min.y, -c.z)
      let norm = new T.Group()
      norm.add(inner)
      norm.scale.set(1 / (v.x || 1), 1 / (v.y || 1), 1 / (v.z || 1))
      g.add(norm)
      g.userData.kind = 'Model'
      models.set(o.m, g)
      thumbs.delete(o.m)
      valid.push(record)
    } catch (err) {
      console.warn(err)
    }
  }
  return valid
}
let db,
  unsaved = new Set()
const note = (s) => ($('cacheNote').textContent = s)
function busy(on) {
  for (const id of ['photos', 'models', 'modelDir', 'forget', 'forgetModels']) $(id).disabled = on
}
function status() {
  $('photos').textContent = photos.size ? 'Change furniture photos' : '+ Link furniture photos'
  $('forget').hidden = !photos.size
  $('forgetModels').hidden = !models.size
  $('linked').textContent = models.size ? models.size + ' local models' : 'Uses built-in preview shapes'
  note(
    unsaved.size
      ? 'Some changes are session only. Check browser storage.'
      : !db
        ? 'Browser storage unavailable. Session only.'
        : photos.size || models.size
          ? 'Saved in this browser · Auto-load on'
          : 'Matched files are saved in this browser.',
  )
  busy(false)
}
function openCache() {
  return new Promise((ok, fail) => {
    let req = indexedDB.open('CorsaStudio-Furniture', 1)
    req.onupgradeneeded = () => {
      for (let key of ['photos', 'models']) req.result.createObjectStore(key, { keyPath: 'id' })
    }
    req.onsuccess = () => {
      db = req.result
      db.onversionchange = () => db.close()
      ok()
    }
    req.onerror = () => fail(req.error)
  })
}
function access(key, method, records = []) {
  return new Promise((ok, fail) => {
    let tx = db.transaction(key, method === 'read' ? 'readonly' : 'readwrite'),
      store = tx.objectStore(key),
      request
    tx.oncomplete = () => ok(request?.result)
    tx.onabort = () => fail(tx.error)
    try {
      if (method === 'read') request = store.getAll()
      else {
        if (method === 'replace') store.clear()
        for (let o of records) store.put(o)
      }
    } catch (err) {
      tx.abort()
      fail(err)
    }
  })
}
let hoverJob = 0,
  hoverId = ''
function hidePeek() {
  cancelAnimationFrame(hoverJob)
  hoverJob = 0
  hoverId = ''
  $('peek').hidden = true
}
function syncScene() {
  hidePeek()
  let groups = new Map(),
    matched = 0
  D.pieces.forEach((p, i) => {
    if (!photos.has(p.m)) return
    matched++
    if (!groups.has(p.m)) groups.set(p.m, [])
    groups.get(p.m).push(i)
  })
  $('inHome').hidden = !photos.size
  $('matches').textContent = matched + ' of ' + D.pieces.length + ' pieces have photos'
  let strip = $('strip'),
    offset = strip.scrollTop
  strip.replaceChildren()
  let ordered = [...groups].sort(
    ([a], [b]) => Number(PIECES.get(a)?.d === 'Building') - Number(PIECES.get(b)?.d === 'Building'),
  )
  for (let [id, indices] of ordered) {
    let btn = document.createElement('button'),
      o = PIECES.get(id),
      img = pic(o),
      qty = document.createElement('span')
    btn.title = o.n + ' · ' + indices.length + ' placed'
    btn.dataset.model = id
    qty.textContent = '×' + indices.length
    btn.append(img)
    if (indices.length > 1) btn.append(qty)
    btn.onclick = () => {
      let i = indices[(indices.indexOf(sel) + 1) % indices.length]
      if (!root.children[i].visible) {
        $('level').value = -1
        rebuild()
      }
      select(i)
    }
    strip.append(btn)
  }
  strip.scrollTop = offset
}
canvas.addEventListener('pointermove', (e) => {
  if (!photos.size || e.buttons || drag || !$('previews').checked) return hidePeek()
  cancelAnimationFrame(hoverJob)
  hoverJob = requestAnimationFrame(() => {
    if (drag) return hidePeek()
    const p = D.pieces[hit(e).i],
      card = $('peek')
    if (!p || !photos.has(p.m) || slab(p)) return hidePeek()
    if (hoverId !== p.m) {
      hoverId = p.m
      let b = document.createElement('b')
      b.textContent = p.n
      card.replaceChildren(pic(p), b)
    }
    card.hidden = false
    let r = canvas.getBoundingClientRect(),
      x = e.clientX - r.left,
      y = e.clientY - r.top
    card.style.left =
      Math.max(4, x + card.offsetWidth + 20 > r.width ? x - card.offsetWidth - 14 : x + 16) + 'px'
    card.style.top = Math.max(4, Math.min(y + 16, r.height - card.offsetHeight - 5)) + 'px'
  })
})
for (let ev of ['pointerdown', 'pointerleave', 'wheel']) canvas.addEventListener(ev, hidePeek)
ctl.addEventListener('change', hidePeek)

function showPhotos(entries) {
  for (let u of photos.values()) URL.revokeObjectURL(u)
  photos.clear()
  for (let { id, blob } of entries) if (PIECES.has(id)) photos.set(id, URL.createObjectURL(blob))
  list(false)
  rebuild()
}
async function restoreFurniture() {
  busy(true)
  note('Loading saved furniture…')
  try {
    await openCache()
    let [imgs, files] = await Promise.all([access('photos', 'read'), access('models', 'read')])
    if (imgs.length) showPhotos(imgs)
    if (files.length) {
      note('Loading ' + files.length + ' models…')
      const valid = await parseModels(files)
      if (valid.length !== files.length) msg('Some saved models could not be loaded.')
      list(false)
      rebuild()
    }
  } catch (err) {
    console.warn(err)
    if (db) unsaved.add('read')
  } finally {
    status()
  }
}
async function linkFiles(input, key) {
  const entries = new Map(),
    images = key === 'photos'
  for (let f of input.files) {
    if (!(images ? /\.(jpg|jpeg|png|webp)$/i : /\.(obj|glb)$/i).test(f.name) || !f.size) continue
    let o = byID.get(f.name.replace(/\.[^.]+$/, '').toLowerCase())
    if (o && !(entries.has(o.m) && /\.obj$/i.test(f.name)))
      entries.set(o.m, { id: o.m, name: f.name, blob: f.slice(0, f.size, f.type) })
  }
  input.value = ''
  if (!entries.size) return msg('No matching files. Your current library is unchanged.')
  busy(true)
  note('Loading ' + entries.size + ' files…')
  try {
    let records = [...entries.values()]
    if (images) showPhotos(records)
    else {
      records = await parseModels(records)
      list(false)
      rebuild()
    }
    if (!records.length) return msg('No readable models found.')
    note('Saving ' + records.length + ' files locally…')
    if (db) {
      await access(key, images ? 'replace' : 'append', records)
      if (images) unsaved.delete(key)
    }
    msg(records.length + ' ' + key + ' linked')
  } catch (err) {
    console.warn(err)
    unsaved.add(key)
    msg('Could not save all files. Check local storage space.')
  } finally {
    status()
  }
}
async function forget(key) {
  if (!confirm('Remove ' + key + ' from this browser? Original files and designs stay unchanged.')) return
  busy(true)
  try {
    if (db) await access(key, 'replace')
    if (key === 'photos') showPhotos([])
    else {
      models.clear()
      thumbs.clear()
      list(false)
      rebuild()
    }
    unsaved.delete(key)
  } catch {
    msg('Unable to remove saved files. Please check browser storage.')
  } finally {
    status()
  }
}
$('folder').onchange = (e) => linkFiles(e.target, 'photos')
$('modelDir').onclick = () => $('modelFiles').click()
$('modelFiles').onchange = (e) => linkFiles(e.target, 'models')
$('missing').onclick = () => {
  let ids = [...new Set(D.pieces.map((p) => p.m))].filter((m) => !models.has(m)).sort()
  if (!ids.length) return msg('All placed models are linked.')
  let a = document.createElement('a')
  a.href = URL.createObjectURL(
    new Blob([ids.map((m) => m + '.glb').join('\n') + '\n'], { type: 'text/plain' }),
  )
  a.download = 'Missing-models.txt'
  a.click()
  setTimeout(() => URL.revokeObjectURL(a.href), 3000)
}
$('mesh').onchange = (e) => linkFiles(e.target, 'models')
$('forget').onclick = () => forget('photos')
$('forgetModels').onclick = () => forget('models')
function stem(raw) {
  let name = raw
    .trim()
    .replace(/\.txt$/i, '')
    .replace(/[\\/:*?"<>|\x00-\x1f]/g, ' ')
    .trim()
  let out = '',
    enc = new TextEncoder()
  for (const ch of name) {
    if (enc.encode(out + ch).length > 40) break
    out += ch
  }
  return out.trim() || 'New villa'
}
function setTitle(d, name) {
  d.name = name
  const key = (l) => /^\s*name\s*=/.test(l),
    pos = d.head.findIndex(key)
  d.head = d.head.filter((l) => !key(l))
  d.head.splice(pos < 0 ? d.head.length : pos, 0, 'name = ' + name)
}
function menuTitle(raw) {
  let out = '',
    enc = new TextEncoder()
  for (const c of raw.replace(/[|<>"\\\x00-\x1f]/g, '').trim()) {
    if (enc.encode(out + c).length > 40) break
    out += c
  }
  return out.trim()
}
function syncTitles() {
  $('name').value = D.filename
  $('gameTitle').value = D.custom
  countTitle()
}
function countTitle() {
  const raw = $('gameTitle').value,
    clean = menuTitle(raw)
  $('limit').textContent =
    raw.trim() !== clean ? 'Check name' : clean ? new TextEncoder().encode(clean).length + '/40' : 'Auto'
}
function commitTitles() {
  const filename = stem($('name').value),
    custom = menuTitle($('gameTitle').value)
  if (filename !== D.filename || custom !== D.custom) {
    remember()
    D.filename = filename
    D.custom = custom
    setTitle(D, custom || filename)
  }
  if (custom !== $('gameTitle').value.trim())
    msg('Adjusted the menu name to fit Vice Living’s 40-byte limit and supported characters.')
  syncTitles()
}
$('gameTitle').oninput = countTitle
for (const el of [$('name'), $('gameTitle')]) {
  el.onchange = commitTitles
  el.onkeydown = (e) => {
    if (e.key === 'Enter') el.blur()
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') {
      e.preventDefault()
      e.stopPropagation()
      el.blur()
      save()
    }
  }
}
$('lot').onchange = () => {
  remember()
  D.plan = $('lot').value
  D.head = D.head.filter((l) => !/^\s*plan\s*=/.test(l))
  D.head.push('plan = ' + D.plan)
  rebuild()
  fit()
}
$('level').onchange = () => {
  sel = -1
  rebuild()
  fit()
}
$('items').onchange = () => {
  let j = $('items').selectedIndex
  if (j >= 0 && !root.children[j].visible) {
    $('level').value = -1
    rebuild()
  }
  select(j)
}
$('file').onchange = async (e) => {
  let f = e.target.files[0]
  if (f) read(await f.text(), f.name)
  e.target.value = ''
}
function downloadDesign(body, name) {
  const a = document.createElement('a')
  a.href = URL.createObjectURL(new Blob([body], { type: 'text/plain' }))
  a.download = name.replace(/[\\/:*?"<>|]/g, '') + '.txt'
  a.click()
  setTimeout(() => URL.revokeObjectURL(a.href), 3000)
}
function exportPlan() {
  const enabled = $('cleanSlabs').checked
  const plan = enabled ? cleanSlabs(D.pieces, PIECES, 3500 - D.rest.length) : { pieces: D.pieces }
  const notes = [plan.pieces.length + ' pieces on export']
  if (enabled) {
    notes.push(plan.removed + ' redundant slabs removed', plan.converted + ' oversized slabs split')
    if (plan.custom) notes.push(plan.custom + ' custom sizes retained for exact fit')
    if (plan.limited) notes.push(plan.limited + ' conversions skipped at the file limit')
  } else notes.push('Original slabs retained')
  $('cleanInfo').textContent = notes.join(' · ')
  return plan
}
$('cleanSlabs').onchange = () => {
  exportPlan()
  copySummary()
}
async function saveAs(body, suggested, copy = false) {
  const source = D,
    original = designText(),
    custom = D.custom
  let name = stem(suggested),
    handle
  if (typeof window.showSaveFilePicker === 'function') {
    try {
      handle = await window.showSaveFilePicker({
        suggestedName: name + '.txt',
        types: [{ description: 'Vice Living design', accept: { 'text/plain': ['.txt'] } }],
        excludeAcceptAllOption: true,
      })
      name = stem(handle.name)
      if (handle.name.slice(0, -4) !== name || !/[.]txt$/i.test(handle.name))
        return msg('Use a .txt filename up to 40 UTF-8 bytes before the extension.')
    } catch (e) {
      if (e.name === 'AbortError') return
    }
  }
  if (!handle) {
    const answer = prompt(
      'Save as (.txt) · Leave the in-game name blank in the editor to use this filename.',
      name,
    )
    if (answer === null) return
    name = stem(answer)
  }
  const title = custom || name,
    header = 'name = ' + title
  body = /^\s*name\s*=/m.test(body)
    ? body.replace(/^[ \t]*name[ \t]*=.*$/m, () => header)
    : header + '\n' + body
  try {
    if (handle) {
      const w = await handle.createWritable()
      await w.write(body)
      await w.close()
    } else downloadDesign(body, name)
  } catch (e) {
    return msg('Could not save the file. Try a writable folder.')
  }
  if (!copy && source === D && original === designText()) {
    D.filename = name
    setTitle(D, title)
    syncTitles()
    changed = false
  }
  msg((copy ? 'Raised copy · ' : 'Vice Living · ') + title)
}
function save() {
  commitTitles()
  return saveAs(designText(exportPlan().pieces), D.filename)
}
$('raised').onclick = () => {
  const { pieces } = exportPlan()
  const rect = footing(pieces)[0]
  if (!rect) return msg('Add a floor or wall on an empty lot first.')
  const [a, b, c, d] = rect.split('=')[1].split(',').map(Number)
  if (!(a > -20 && b > -20 && c < 20 && d < 20 && a < c && b < d))
    return msg('Check the lot bounds before raising the house.')
  const cm = +$('rise').value,
    name = D.filename.slice(0, 30) + ' +' + cm + 'cm'
  const body = designText(pieces)
    .split('\n')
    .map((line) => {
      if (/^\s*name\s*=/.test(line)) return 'name = ' + name
      if (!/^(piece|house)\|/.test(line)) return line
      const f = line.split('|'),
        x = +f[3],
        y = +f[4]
      if (x > a - 0.6 && x < c + 0.6 && y > b - 0.6 && y < d + 0.6) f[5] = (+f[5] + cm / 100).toFixed(3)
      return f.join('|')
    })
    .join('\n')
  saveAs(body, name, true)
}
function blank() {
  read('# Vice Living home design\nname = New villa\nplan = ' + D.plan + '\nclear = 0')
}
function markEnds() {
  if (!D) return
  let h = canvas.clientHeight,
    w = canvas.clientWidth,
    L = LOTS[D.plan]
  for (let side of [1, -1]) {
    let el = $(side === 1 ? 'frontTag' : 'backTag'),
      v = new T.Vector3(0, 0.04, side * L).project(cam)
    let x = ((v.x + 1) * w) / 2,
      y = ((1 - v.y) * h) / 2
    el.hidden = v.z > 1 || v.z < -1 || x < 0 || x > w || y < 0 || y > h
    el.style.left = Math.min(w - 64, Math.max(64, x)) + 'px'
    el.style.top = Math.min(h - 67, Math.max(77, y)) + 'px'
  }
}
let actions = {
  front: () => {
    top = false
    fit(false, 1)
  },
  back: () => {
    top = false
    fit(false, -1)
  },
  new: blank,
  open: () => $('file').click(),
  save,
  photos: () => $('folder').click(),
  models: () => $('mesh').click(),
  prev: () => {
    page--
    list(false)
  },
  next: () => {
    page++
    list(false)
  },
  undo: () => restore(history, future),
  redo: () => restore(future, history),
  plan: () => {
    top = true
    fit()
  },
  orbit: () => {
    top = false
    fit()
  },
  fit: () => fit(),
  focus: () => fit(true),
  copy,
  turn: () => turn(90),
  del,
  room,
  clone: () => cloneFloor(0),
  toRoof: () => cloneFloor(1),
  alignUpper: () => alignDeck(1),
  alignRoof: () => alignDeck(2),
  removeUpper,
  guide: () => ($('help').hidden = false),
  close: () => ($('help').hidden = true),
  demo: () => {
    $('help').hidden = true
    read(demo)
  },
}
for (let [k, f] of Object.entries(actions)) $(k).onclick = f
window.addEventListener('keydown', (e) => {
  if (swapDialog.open || !$('help').hidden) return
  let k = e.key.toLowerCase()
  if (resizing) {
    e.preventDefault()
    if (k === 'escape') resetBarPreview()
    return
  }
  if (drag?.run) {
    if (k === 'escape') {
      e.preventDefault()
      endRun(true)
    }
    return
  }
  if (e.target.tagName === 'INPUT' && !['checkbox', 'range'].includes(e.target.type)) return
  if (!e.ctrlKey && !e.metaKey && !e.altKey) {
    if (k === 'l') {
      e.preventDefault()
      if (!e.repeat) $('lampToggle').click()
      return
    }
    if (k === 'd') {
      e.preventDefault()
      if (!e.repeat) $('doorToggle').click()
      return
    }
    if (k === 'g') {
      e.preventDefault()
      if (!e.repeat) $('slabGrid').click()
      return
    }
    if ((k === 'pageup' || k === 'pagedown') && active()) {
      e.preventDefault()
      lift(k === 'pageup' ? 1 : -1, e.shiftKey)
      return
    }
    if (k === 'r' || k === 'f') {
      e.preventDefault()
      moveCamera(k === 'r' ? 1 : -1)
      return
    }
  }
  if (e.target.tagName === 'SELECT' && !e.ctrlKey) return
  let fn = e.ctrlKey
    ? { z: actions.undo, y: actions.redo, d: copy, s: save }[k]
    : { q: () => turn(15), e: () => turn(-15), delete: del, escape: () => select(-1) }[k]
  if (fn) {
    e.preventDefault()
    fn()
  }
})
window.onbeforeunload = (e) => {
  if (changed) {
    e.preventDefault()
    e.returnValue = ''
  }
}
$('cat').add(new Option('All departments', ''))
for (let d of [...new Set(rows.map((o) => o.d))].sort()) $('cat').add(new Option(d, d))
$('cat').onchange = $('q').oninput = () => list()
for (let n of [3, 9, 15]) $('width').add(new Option(n + ' m wide', n))
for (let n of [3, 6, 9, 12]) $('depth').add(new Option(n + ' m deep', n))
$('width').value = 9
$('depth').value = 6
$('snap').value = us ? '.0762' : '.05'
displayUnits()
read(demo)
list()

restoreFurniture()

let swapTarget,
  swapChoice,
  swapPage = 0,
  swapPool = []
const swapDialog = $('swapDialog')
function structural(p) {
  return (
    (wall(p) ||
      kind(p) === 'Doors' ||
      (PIECES.get(p.m)?.d === 'Building' && /^(Sliding )?Window$/.test(p.n))) &&
    Math.max(...dims(p).slice(0, 2)) > 1.4 * Math.min(...dims(p).slice(0, 2))
  )
}
function axisOf(p) {
  let [w, d] = dims(p)
  return structural(p) && d > w ? Math.PI / 2 : 0
}
function swapDims(p) {
  let [x, y, z] = dims(p)
  return axisOf(p) ? [y, x, z] : [x, y, z]
}
function swapPiece(o) {
  const p = swapTarget,
    along = structural(p) && structural(o)
  const rot = along ? axisOf(p) - axisOf(o) : 0
  const [x, y, z] = mid(p),
    q = piece(o, x, y, z, p.h + rot, p.size)
  q.tail = p.tail.slice()
  if (q.tail.length < 2) q.tail = [q.tail[0] || '0', String(q.size)]
  const [u, v] = axes(p.h + axisOf(p))
  let before = swapDims(p),
    after = swapDims(q)
  if (!along && axisOf(q) !== axisOf(p)) after = [after[1], after[0], after[2]]
  let dx = ((before[0] - after[0]) * Number($('swapEnd').value)) / 2,
    dy = ((before[1] - after[1]) * Number($('swapFace').value)) / 2
  move(q, x + dx * u[0] + dy * v[0], y + dx * u[1] + dy * v[1], z)
  return q
}
function swapPreview() {
  const p = swapTarget,
    q = swapChoice,
    cv = $('swapPlan')
  $('swapPosition').hidden = !q
  if (!q) return
  const ctx = cv.getContext('2d'),
    a = mid(p),
    [u, v] = axes(p.h + axisOf(p))
  const poly = (t) =>
    corners(t).map(([x, y]) => {
      let pt = [x - a[0], y - a[1]]
      return [dp(pt, u), -dp(pt, v)]
    })
  const before = poly(p),
    after = poly(q),
    points = before.concat(after)
  const scale = Math.min(
    285 / Math.max(0.001, ...points.map((t) => Math.abs(t[0]))),
    52 / Math.max(0.001, ...points.map((t) => Math.abs(t[1]))),
  )
  ctx.clearRect(0, 0, 680, 130)
  ctx.save()
  ctx.translate(340, 65)
  function drawPoly(pts, col, dash) {
    ctx.beginPath()
    pts.forEach(([x, y], i) => ctx[i ? 'lineTo' : 'moveTo'](x * scale, y * scale))
    ctx.closePath()
    ctx.fillStyle = col + '32'
    ctx.fill()
    ctx.strokeStyle = col
    ctx.lineWidth = 3
    ctx.setLineDash(dash)
    ctx.stroke()
  }
  drawPoly(after, '#9ef1cc', [])
  drawPoly(before, '#ffbe71', [8, 5])
  ctx.fillStyle = '#edf5f6'
  ctx.font = 'bold 21px system-ui'
  ctx.textAlign = 'center'
  ctx.fillText('A', -318, 7)
  ctx.fillText('B', 318, 7)
  ctx.restore()
  $('aligned').textContent =
    Math.abs(q.h - p.h) > 0.01 ? '90° correction · Same wall direction' : 'Same direction'
}
$('swapEnd').onchange = $('swapFace').onchange = () => {
  if (swapChoice) previewSwap(PIECES.get(swapChoice.m))
}
function swapDetails(id, p) {
  let node = $(id)
  node.replaceChildren()
  if (!p) {
    node.textContent = 'Pick a replacement below'
    return
  }
  let title = document.createElement('b'),
    size = document.createElement('small')
  title.textContent = p.n
  size.textContent = swapDims(p)
    .map((v) => lengthText(v))
    .join(' × ')
  node.append(pic(PIECES.get(p.m) || p), title, size)
}
function previewSwap(o) {
  swapChoice = o ? swapPiece(o) : null
  swapDetails('swapNext', swapChoice)
  swapPreview()
  let label = $('swapWarning')
  $('applySwap').disabled = !swapChoice
  label.className = ''
  label.textContent = 'Keeps the center and base height. Walls follow the existing wall line.'
  if (o) {
    let delta = swapDims(swapChoice).map((v, i) => v - swapDims(swapTarget)[i])
    let notes = delta
      .map((v, i) =>
        Math.abs(v) < 0.0001
          ? ''
          : ['Width', 'Depth', 'Height'][i] + ' ' + (v < 0 ? '−' : '+') + lengthText(Math.abs(v), 2),
      )
      .filter(Boolean)
    if (notes.length) {
      label.className = 'warning'
      label.textContent = notes.join(' · ') + '. Check for gaps or overlaps.'
    } else label.textContent = 'Matching dimensions. Base height and scale stay unchanged.'
    if (corners(swapChoice).some(([x, y]) => Math.max(Math.abs(x), Math.abs(y)) > LOTS[D.plan] + 0.02)) {
      label.textContent += ' Extends past the lot boundary.'
      label.className = 'warning'
    }
  }
  for (let btn of $('swapCards').children)
    btn.setAttribute('aria-pressed', String(btn.dataset.model === o?.m))
}
function showSwaps(reset = true) {
  if (reset) swapPage = 0
  let terms = $('swapQuery').value.trim().toLowerCase().split(/\s+/),
    scope = $('swapScope').value,
    old = PIECES.get(swapTarget.m)
  let candidates = swapPool.filter(
    (o) =>
      (scope === 'all' || (scope === 'kind' ? o.k === old?.k : o.d === old?.d)) &&
      terms.every((t) => [o.n, o.m, o.k, o.d].join(' ').toLowerCase().includes(t)),
  )
  $('swapCount').textContent = candidates.length
    ? swapPage * 8 + 1 + '–' + Math.min(candidates.length, (swapPage + 1) * 8) + ' of ' + candidates.length
    : 'No matches. Try All objects.'
  $('swapPrev').disabled = !swapPage
  $('swapMore').disabled = (swapPage + 1) * 8 >= candidates.length
  let cards = $('swapCards')
  cards.replaceChildren()
  for (let o of candidates.slice(8 * swapPage, 8 * swapPage + 8)) {
    let btn = document.createElement('button'),
      b = document.createElement('b'),
      info = document.createElement('small')
    btn.dataset.model = o.m
    btn.title = o.m
    b.textContent = o.n
    info.textContent =
      '$' +
      o.price +
      ' · ' +
      swapDims(swapPiece(o))
        .map((v) => lengthText(v))
        .join(' × ')
    btn.append(pic(o), b, info)
    btn.onclick = () => previewSwap(o)
    cards.append(btn)
  }
  previewSwap(null)
}
$('replace').onclick = () => {
  if (!active()) return
  swapTarget = active()
  $('swapEnd').value = '0'
  $('swapFace').value = '0'
  let old = PIECES.get(swapTarget.m),
    size = swapDims(swapTarget)
  swapPool = rows
    .filter((o) => o.m !== swapTarget.m)
    .map((o) => {
      let diff = swapDims(o).map((x, i) => Math.abs(x * swapTarget.size - size[i]))
      return { o, score: diff[0] + diff[1] + diff[2] + (wall(swapTarget) ? 3 * (diff[0] + diff[2]) : 0) }
    })
    .sort((a, b) => a.score - b.score)
    .map((t) => t.o)
  $('swapScope').options[0].textContent = old?.k || 'Same type'
  $('swapScope').options[1].textContent = old?.d || 'Department'
  $('swapScope').value = old && swapPool.some((o) => o.k === old.k) ? 'kind' : old ? 'dept' : 'all'
  $('swapQuery').value = ''
  swapDetails('swapOld', swapTarget)
  showSwaps()
  swapDialog.showModal()
  $('swapQuery').focus()
}
$('swapQuery').oninput = $('swapScope').onchange = () => showSwaps()
$('swapPrev').onclick = () => {
  swapPage--
  showSwaps(false)
}
$('swapMore').onclick = () => {
  swapPage++
  showSwaps(false)
}
$('cancelSwap').onclick = () => swapDialog.close()
$('applySwap').onclick = () => {
  if (!swapChoice || active() !== swapTarget) return
  swapDialog.close()
  remember()
  D.pieces[sel] = swapChoice
  rebuild()
  msg('Replaced with ' + swapChoice.n + ' · Ctrl+Z to undo')
}
