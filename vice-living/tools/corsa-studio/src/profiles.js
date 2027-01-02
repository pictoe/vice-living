import { structure } from './structures.js'
import { furnishing } from './furnishings.js'
import { railing } from './railings.js'
import { decor } from './decor.js'
import { kitchen } from './kitchen.js'
import { bathroom } from './bathroom.js'
import { small } from './small.js'
import { fixtures } from './fixtures.js'
import { parts } from './parts.js'
import * as T from 'three'
import profiles from './profiles.json'

// Each reference stores its sampled foreground, eight material colors and
// run-length encoded region IDs. Zero marks open space, including holes.
const geometryCache = new Map()
const painted = new T.MeshStandardMaterial({ vertexColors: true, side: T.DoubleSide, roughness: 0.73 })
const plain = new T.MeshStandardMaterial({ color: 0x97a9ab, side: T.DoubleSide })
function decode([w, h, packed]) {
  const raw = atob(packed),
    values = new Uint8Array(w * h),
    colors = [null]
  for (let i = 0; i < 24; i += 3)
    colors.push(
      new T.Color(
        raw.charCodeAt(i) / 255,
        raw.charCodeAt(i + 1) / 255,
        raw.charCodeAt(i + 2) / 255,
      ).convertSRGBToLinear(),
    )
  let offset = 0
  for (let i = 24; i < raw.length; i++) {
    const code = raw.charCodeAt(i),
      len = 1 + (code >> 4)
    values.fill(code & 15, offset, offset + len)
    offset += len
  }
  const cell = (x, y) => (x < 0 || y < 0 || x >= w || y >= h ? 0 : values[y * w + x])
  const lines = []
  for (let y = 0; y < h; y++) {
    const row = values.slice(y * w, (y + 1) * w)
    const filled = row.filter(Boolean)
    const color = filled.length ? filled[Math.floor(filled.length / 2)] : 1
    lines.push({
      width: filled.length ? row.findLastIndex(Boolean) - row.findIndex(Boolean) + 1 : 0,
      fill: filled.length,
      color,
    })
  }
  return { w, h, cell, colors, lines }
}
// Revolve bottle and jar outlines, retaining changes in neck width and label color.
function vessel({ lines, colors, h }) {
  const points = [new T.Vector2(0, 0)],
    tints = [colors[lines[h - 1].color]]
  for (let j = h - 1; j >= 0; j--) {
    const row = lines[j],
      radius = (2 * row.width + (lines[j - 1]?.width ?? row.width) + (lines[j + 1]?.width ?? row.width)) / 8
    points.push(new T.Vector2(Math.max(0.5, radius), h - j - 0.5))
    tints.push(colors[row.color])
  }
  points.push(new T.Vector2(0, h))
  tints.push(colors[lines[0].color])
  const geometry = new T.LatheGeometry(points, 18),
    rgb = []
  for (let i = 0; i < geometry.attributes.position.count; i++) rgb.push(...tints[i % points.length].toArray())
  geometry.setAttribute('color', new T.Float32BufferAttribute(rgb, 3))
  return geometry
}
// Build a closed relief mesh from occupied cells. Shared vertices follow
// the contour and the thickness falls off toward its edges.
function relief({ w, h, cell, colors }, flat, thin) {
  const pos = [],
    rgb = [],
    indices = [],
    vertices = new Map()
  // Chamfer distance to the silhouette keeps thin details narrow.
  const stride = w + 2,
    dist = new Float32Array(stride * (h + 2))
  for (let y = 1; y <= h; y++)
    for (let x = 1; x <= w; x++) {
      const i = y * stride + x
      if (cell(x - 1, y - 1))
        dist[i] = Math.min(
          dist[i - 1] + 1,
          dist[i - stride] + 1,
          dist[i - stride - 1] + 1.414,
          dist[i - stride + 1] + 1.414,
        )
    }
  let max = 1
  for (let y = h; y > 0; y--)
    for (let x = w; x > 0; x--) {
      const i = y * stride + x
      dist[i] = Math.min(
        dist[i],
        dist[i + 1] + 1,
        dist[i + stride] + 1,
        dist[i + stride + 1] + 1.414,
        dist[i + stride - 1] + 1.414,
      )
      max = Math.max(max, dist[i])
    }
  function vertex(x, y, side) {
    const key = (y * (w + 1) + x) * 2 + (side > 0 ? 1 : 0)
    if (vertices.has(key)) return vertices.get(key)
    let u = 0,
      v = 0,
      n = 0
    const color = new T.Color(0, 0, 0)
    for (const a of [-1, 0])
      for (const b of [-1, 0]) {
        const value = cell(x + a, y + b)
        if (value) {
          u += a + 0.5
          v += b + 0.5
          color.add(colors[value])
          n++
        }
      }
    const i = y * stride + x
    const thickness = (dist[i] + dist[i + 1] + dist[i + stride] + dist[i + stride + 1]) / (4 * max)
    const z = side * (thin || flat ? 1 : 0.045 + 0.955 * Math.min(1, 1.28 * thickness) ** 0.74)
    const X = x + (0.73 * u) / n,
      Y = y + (0.73 * v) / n
    if (flat) pos.push(X, z, Y)
    else pos.push(X, -Y, z)
    rgb.push(...color.multiplyScalar(1 / n).toArray())
    const index = pos.length / 3 - 1
    vertices.set(key, index)
    return index
  }
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      if (!cell(x, y)) continue
      const ring = (s) => [vertex(x, y, s), vertex(x, y + 1, s), vertex(x + 1, y + 1, s), vertex(x + 1, y, s)]
      const a = ring(1),
        b = ring(-1)
      indices.push(a[0], a[1], a[2], a[0], a[2], a[3], b[0], b[2], b[1], b[0], b[3], b[2])
      const neighbors = [cell(x - 1, y), cell(x, y + 1), cell(x + 1, y), cell(x, y - 1)]
      for (let i = 0; i < 4; i++)
        if (!neighbors[i]) {
          const j = (i + 1) % 4
          indices.push(a[i], b[i], b[j], a[i], b[j], a[j])
        }
    }
  const g = new T.BufferGeometry()
  g.setAttribute('position', new T.Float32BufferAttribute(pos, 3))
  g.setAttribute('color', new T.Float32BufferAttribute(rgb, 3))
  g.setIndex(indices)
  g.computeVertexNormals()
  return g
}
export function photoShape(o, b, soft, tube, ball, tone, trim, w, l, h, showColors, allowOutline = false) {
  const ref = profiles[o.m]
  if (railing(o, b, w, l, h)) return true
  if (decor(o, b, soft, ball, tone, trim)) return true
  if (
    ['Kitchen', 'Bar & Pantry', 'Appliances'].includes(o.d) &&
    kitchen(o, b, soft, ball, tone, trim, w, l, h)
  )
    return true
  if (o.d === 'Bathroom' && bathroom(o, b, soft, ball, tone, trim, w, l, h)) return true
  if (fixtures(o, b, soft, tube, ball, tone, trim, w, l, h)) return true
  if (o.m.startsWith('prop_am_light_fan_')) {
    const count = /07a|08a/.test(o.m) ? 3 : /03a|04a|05a/.test(o.m) ? 5 : 4
    b(0, 0.708, 0, 0.023, 0.584, 0.023, trim, tube)
    b(0, 0.445, 0, 0.187, 0.31, 0.187, 0x352e29, tube)
    b(0, 0.159, 0, 0.137, 0.317, 0.137, 0xffefd5, ball)
    for (let j = 0; j < count; j++) {
      const a = (j * 2 * Math.PI) / count
      b(0.281 * Math.sin(a), 0.403, 0.281 * Math.cos(a), 0.11, 0.054, 0.439, tone, soft).rotation.set(
        0,
        a,
        0.115,
        'YXZ',
      )
    }
    return true
  }
  if (!ref) return false
  if (parts(o, b, soft, tube, ball, tone, trim, w, l, h)) return true
  const k = o.k,
    id = o.m
  const black = 0x272b30,
    silver = 0xb0afac,
    white = 0xede8dd
  const sides = [-1, 1]
  if (/cup_mug|kettle_01a/.test(id)) {
    const kettle = id.includes('kettle'),
      body = kettle ? silver : tone
    b(-0.125, 0.5, 0, 0.75, 1, 1, body, tube)
    b(-0.125, 0.999, 0, 0.63, 0.012, 0.84, kettle ? black : trim, tube)
    if (!kettle) b(-0.125, 1.006, 0, 0.564, 0.014, 0.77, 0x453b32, tube)
    const handle = kettle ? black : body
    b(0.466, 0.553, 0, 0.077, 0.578, 0.117, handle, soft)
    for (const s of sides) b(0.33, 0.55 + 0.256 * s, 0, 0.294, 0.089, 0.123, handle, soft)
    if (kettle) b(-0.13, 0.528, 0.47, 0.083, 0.539, 0.044, 0x424e56, soft)
    return true
  }
  if (/_(dumbbell|barbell)_/.test(id) && !id.includes('pad')) {
    const small = id.includes('dumbbell')
    b(0, 0.5, 0, small ? 0.66 : 1, small ? 0.208 : 0.076, small ? 0.212 : 0.076, silver, tube).rotation.z =
      Math.PI / 2
    for (const s of sides) {
      const x = s * (small ? 0.342 : 0.398)
      b(x, 0.5, 0, 1, small ? 0.319 : 0.061, 1, black, tube).rotation.z = Math.PI / 2
      b(x + s * (small ? 0.163 : 0.033), 0.5, 0, 0.536, 0.012, 0.536, tone, tube).rotation.z = Math.PI / 2
    }
    return true
  }
  if (id.includes('birdcage')) {
    const round = id.endsWith('02a')
    b(0, 0.085, 0, 1, 0.17, 1, round ? silver : black, round ? tube : soft)
    if (round) {
      for (let i = 0; i < 24; i++) {
        const a = (i * Math.PI) / 12
        b(Math.sin(a) * 0.48, 0.57, Math.cos(a) * 0.48, 0.01, 0.86, 0.01, silver, tube)
      }
      for (let i = 0; i < 5; i++) b(0, 0.18 + i * 0.2, 0, 1, 0.017, 1, silver, tube)
    } else
      for (const s of sides) {
        for (let j = -6; j <= 6; j++) {
          b(j * 0.08, 0.572, 0.479 * s, 0.011, 0.839, 0.017, black)
          b(s * 0.48, 0.572, j * 0.08, 0.011, 0.839, 0.017, black)
          b(j * 0.08, 0.982, 0, 0.011, 0.018, 0.97, black)
        }
        for (const y of [0.18, 0.54, 0.981]) {
          b(0, y, 0.48 * s, 0.99, 0.031, 0.046, black)
          b(0.48 * s, y, 0, 0.024, 0.031, 0.976, black)
        }
      }
    return true
  }
  if (/basketball_hoop/.test(id) && h > 2) {
    b(0, 0.026, -0.384, 0.212, 0.052, 0.221, black)
    b(0, 0.457, -0.387, 0.051, 0.91, 0.046, black)
    b(0, 0.904, -0.19, 0.049, 0.026, 0.414, black)
    b(0, 0.863, 0, 1, 0.274, 0.033, 0x596066)
    for (const s of sides) {
      b(0.206 * s, 0.823, 0.021, 0.018, 0.117, 0.01, black)
      b(0, 0.823 + 0.054 * s, 0.022, 0.429, 0.009, 0.012, black)
    }
    for (let i = 0; i < 16; i++) {
      const a = (i * Math.PI) / 8
      b(Math.sin(a) * 0.148, 0.758, 0.148 + Math.cos(a) * 0.148, 0.063, 0.009, 0.014, 0xad4f2a).rotation.y = a
    }
    return true
  }
  if (/microwave|radio_alarm|speaker_portable/.test(id)) {
    const oven = id.includes('microwave')
    b(0, 0.5, 0, 1, 1, 0.942, id.includes('radio_alarm') ? white : tone, soft)
    b(oven ? -0.117 : 0, 0.5, 0.463, oven ? 0.712 : 0.971, 0.856, 0.074, black, soft)
    if (oven) {
      b(0.249, 0.503, 0.496, 0.041, 0.752, 0.04, silver, soft)
      for (let i = 0; i < 4; i++) b(0.377, 0.204 + i * 0.15, 0.481, 0.132, 0.084, 0.048, black)
    } else for (let i = 0; i < 4; i++) b(0.089 * i - 0.137, 1, 0, 0.06, 0.041, 0.118, trim, soft)
    return true
  }
  if (/chain.link|chainlink/.test((o.n + ' ' + id).toLowerCase())) {
    for (const s of sides) {
      b(0.492 * s, 0.5, 0, 0.016, 1, 0.984, silver)
      b(0, 0.5 + 0.482 * s, 0, 1, 0.028, 0.88, silver)
      for (let i = -9; i <= 9; i++) {
        const length = 1 - Math.abs(i / 10)
        b(i * 0.05, 0.5 + s * i * 0.05, 0, 0.004, length * Math.SQRT2, 0.069, silver).rotation.z =
          (s * Math.PI) / 4
      }
    }
    return true
  }
  if (k === 'Shelves') {
    const { lines } = decode(ref)
    let shelves = 0,
      on = false
    for (const row of lines) {
      const solid = row.fill > ref[0] * 0.73
      if (solid && !on) shelves++
      on = solid
    }
    const count = h < 0.25 ? 1 : Math.min(8, Math.max(2, shelves, Math.round(h / 0.39) + 1))
    const t = Math.min(0.15, 0.044 / h)
    for (let i = 0; i < count; i++)
      b(0, count === 1 ? 0.87 : t / 2 + (i * (1 - t)) / (count - 1), 0, 1, t, 1, i % 2 ? tone : trim)
    for (const side of [-1, 1]) {
      if (count === 1) b(0.37 * side, 0.46, -0.37, 0.038, 0.92, 0.064, tone)
      else b(0.476 * side, 0.5, 0, 0.048, 1, 0.974, tone)
    }
    if (!/metal|rack/.test(id) && count > 1) b(0, 0.5, -0.483, 1, 1, 0.034, trim)
    return true
  }
  if (k === 'Umbrellas & Gazebos' && /parasol|umbrella/.test(id) && Math.max(w, l) > 0.96) {
    b(0, 0.452, 0, 0.024, 0.904, 0.024, trim, tube)
    b(0, 0.029, 0, 0.227, 0.058, 0.227, trim, tube)
    b(0, 0.876, 0, 1, 0.248, 1, tone, new T.CylinderGeometry(0.025, 0.5, 1, 10))
    for (let i = 0; i < 10; i++) {
      const a = (i * Math.PI) / 5
      b(0.247 * Math.sin(a), 0.872, 0.247 * Math.cos(a), 0.009, 0.562, 0.01, trim).rotation.set(
        -1.11,
        a,
        0,
        'YXZ',
      )
    }
    return true
  }
  if (k === 'Mattresses & Pillows' && !id.includes('heart')) {
    b(0, 0.5, 0, 1, 0.88, 1, tone, soft)
    b(0, 0.5, 0, 0.967, 1, 0.942, tone, ball)
    b(0, 0.5, 0, 1, 0.063, 1, trim, soft)
    return true
  }
  if (Math.max(w, l, h) <= 0.65) {
    const result = small(o, b, soft, tube, ball, tone, trim, w, l, h)
    if (result === 'parts') return true
    if (result === 'block' && !allowOutline) return 'block'
  }
  if (o.d === 'Building' && structure(o, b, w, l, h, tone)) return true
  if (furnishing(o, b, w, l, h, tone, trim)) return true
  let geo = geometryCache.get(id)
  if (!geo) {
    const flat = h < Math.min(w, l) * 0.37
    const thin =
      Math.min(w, l) < 0.25 * Math.max(w, l) ||
      ['Gates', 'Fences', 'Railings', 'Dividers', 'Neon Signs', 'Curtains & Blinds'].includes(k)
    const round =
      k === 'Bottles' ||
      (/bottle|jar_|vase_|cup_|glass_|candle_|can_|bowl_|urn_|planter/.test(id) &&
        Math.max(w, l) < 1.55 * Math.min(w, l) &&
        !flat)
    const sample = decode(ref)
    geo = round ? vessel(sample) : relief(sample, flat, thin)
    if (!flat && l > w * 1.6) geo.rotateY(Math.PI / 2)
    geometryCache.set(id, geo)
  }
  const mesh = b(0, 0, 0, 1, 1, 1, tone, geo)
  mesh.material = showColors ? painted : plain
  return true
}
