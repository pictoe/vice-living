import * as T from 'three'
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js'

const cube = new T.BoxGeometry(),
  pipe = new T.CylinderGeometry(0.5, 0.5, 1, 12)
const up = new T.Vector3(0, 1, 0)
const iron = 0x30363c,
  zinc = 0x939b9e,
  cream = 0xc6c5be,
  pine = 0x624431
// Radii and elevations of the turned shafts, from foot to capital.
function turned(profile) {
  return new T.LatheGeometry(
    profile.map(([x, y]) => new T.Vector2(x, y)),
    16,
  )
}
const stone = turned([
  [0, 0],
  [0.49, 0],
  [0.49, 0.05],
  [0.36, 0.08],
  [0.31, 0.14],
  [0.405, 0.16],
  [0.405, 0.19],
  [0.31, 0.21],
  [0.28, 0.27],
  [0.46, 0.4],
  [0.49, 0.46],
  [0.47, 0.52],
  [0.27, 0.72],
  [0.25, 0.8],
  [0.39, 0.82],
  [0.39, 0.86],
  [0.28, 0.89],
  [0.42, 0.96],
  [0.5, 0.97],
  [0.5, 1],
  [0, 1],
])
const oldStone = turned([
  [0, 0],
  [0.5, 0],
  [0.5, 0.035],
  [0.25, 0.095],
  [0.48, 0.16],
  [0.5, 0.215],
  [0.27, 0.7],
  [0.26, 0.78],
  [0.42, 0.81],
  [0.42, 0.83],
  [0.29, 0.85],
  [0.29, 0.92],
  [0.5, 0.99],
  [0.5, 1],
  [0, 1],
])

// Draw at catalog scale, then batch by finish so a 12 m fence costs only a few draw calls.
export function railing(o, add, w, d, h) {
  const id = o.m.replace(/^(prop|prefab)_am_/, '')
  if (
    o.d !== 'Building' ||
    !/^(balustrade_|int_handrail_bulk_|railing_sidemount_|con_railings_|bridge_int_stairs_|fence_metal_02|fence_woodlattice_02|fence_rail_|fence_wood_(01b|06[acd]|log_02a)|fencetech_(rail_|wood_(01|11|12)_)|gate_res_(48a|51a|40a))/.test(
      id,
    )
  )
    return false
  const { part, beam, along, finish } = assembly(add)
  const bar = (y, size, color, z = 0, depth = size) => part(w / 2, y, z, w, size, depth, color)
  const post = (x, color, size = 0.062, height = h) => {
    part(x, height / 2, 0, size, height, size, color)
    part(x, 0.02, 0, size * 1.45, 0.04, size * 1.45, color)
  }
  const has = (re) => re.test(id)
  if (has(/^balustrade/)) {
    const old = has(/_b_/),
      capped = has(/_02/),
      col = old ? 0x736f62 : 0xb6b0a5
    const n = has(/single/) ? 1 : capped ? (w > 1.5 ? 6 : 3) : old ? 9 : 7
    const foot = capped ? 0.1 : 0,
      shaft = h - 2 * foot,
      diameter = old ? 0.145 : 0.21
    if (capped)
      for (const s of [0, h - 0.1]) {
        bar(s + 0.05, 0.1, col, 0, 0.286)
        bar(s + 0.05, 0.041, 0xe1d6c3, 0, 0.32)
      }
    for (let i = 0; i < n; i++) {
      const x = n === 1 ? 0 : diameter * 0.5 + (i * (w - diameter)) / (n - 1)
      part(x, foot, 0, diameter, shaft, diameter, col, old ? oldStone : stone)
      if (!old)
        for (const y of [foot + 0.028, foot + shaft - 0.028]) part(x, y, 0, diameter, 0.056, diameter, col)
      part(
        x,
        foot + shaft * 0.82,
        0,
        diameter * 0.86,
        0.018,
        diameter * 0.86,
        old ? 0xcaa164 : 0xa19481,
        pipe,
      )
    }
  } else if (has(/^int_handrail|^railing_sidemount/)) {
    const side = has(/sidemount/),
      n = side ? 3 : has(/dbl/) ? 4 : 2
    along(n, (t) => {
      const x = 0.025 + (w - 0.05) * t
      part(x, h / 2, 0, 0.041, h, 0.041, iron, pipe)
      if (side) part(x, 0.026, 0, 0.095, 0.052, 0.095, zinc, pipe)
    })
    for (const y of [side ? 0.22 : 0.11, side ? 0.6 : 0.485, h - 0.027])
      beam([0, y, 0], [w, y, 0], y > h - 0.1 ? 0.055 : 0.026, iron, true)
  } else if (has(/^con_railings/)) {
    const corner = has(/01e/),
      stair = has(/01[jh]/),
      rise = stair ? h - 1.21 : 0
    const upright = (x, z, y) => part(x, y + 0.59, z, 0.073, 1.18, 0.073, 0x543e30)
    if (corner) {
      for (const [x, z] of [
        [0, 0],
        [w, 0],
        [0, -d],
      ])
        upright(x, z, 0)
      for (const y of [0.58, 1.11]) {
        part(w / 2, y, 0.051, w, 0.096, 0.04, pine)
        part(-0.051, y, -d / 2, 0.04, 0.096, d, pine)
      }
    } else {
      const n = stair ? (d > 2 ? 3 : 2) : Math.max(2, Math.round(d))
      const alongHeight = (t) => t * rise
      for (let i = 0; i < n; i++) {
        const t = stair ? 0.045 + (0.91 * i) / (n - 1) : (i + 0.5) / n
        upright(0, -t * d, alongHeight(t))
      }
      for (const y of [0.59, 1.113]) beam([0.056, y, 0], [0.056, y + rise, -d], 0.041, pine, false, 0.097)
    }
  } else if (has(/^bridge_int_stairs/)) {
    const side = has(/01b/) ? 1 : -1,
      run = d - 0.36,
      rise = h - 0.99,
      n = 14
    for (let i = 0; i < n; i++)
      part(0, ((i + 1) * rise) / n - 0.028, (-run * (i + 0.5)) / n, 1.5, 0.056, run / n + 0.026, iron)
    for (const s of [-1, 1]) beam([s * 0.74, 0.03, 0], [s * 0.74, rise, -run], 0.091, zinc)
    for (const y of [0.5, 0.958]) beam([side * 0.85, y, 0], [side * 0.85, y + rise, -run], 0.051, zinc, true)
    along(3, (t) => part(side * 0.85, t * rise + 0.484, -t * run, 0.051, 0.968, 0.051, zinc, pipe))
    part(0, rise - 0.024, -run - 0.18, 1.53, 0.05, 0.36, iron)
  } else if (has(/^fence_metal_02|woodlattice/)) {
    const lattice = has(/lattice/),
      span = lattice ? 1.39 : 1.5,
      n = Math.round(w / span),
      color = lattice ? 0xb9b2a3 : zinc
    const margin = lattice ? 0.065 : 0.034,
      step = (w - 2 * margin) / n,
      low = 0.165,
      high = h - (lattice ? 0.08 : 0.16)
    along(n, (t) => post(margin + (w - 2 * margin) * t, color, lattice ? 0.104 : 0.055))
    bar(h - 0.033, 0.066, color, 0, lattice ? 0.139 : 0.07)
    bar(low, 0.05, color)
    bar(high, 0.045, color)
    for (let j = 0; j < n; j++) {
      const left = margin + j * step
      if (lattice) {
        // Clip both sets of diagonal slats at the panel edges.
        const height = high - low
        for (let i = -5; i < 9; i++) {
          const offset = (i * step) / 8,
            a = Math.max(0, offset),
            b = Math.min(step, offset + height)
          if (b <= a) continue
          for (const sign of [-1, 1]) {
            const p = (x) => [left + x, sign > 0 ? low + x - offset : high - x + offset, sign * 0.012]
            beam(p(a), p(b), 0.026, color, false, 0.019)
          }
        }
      } else {
        const wire = 0x798387
        along(24, (t) => part(left + t * step, (low + high) / 2, 0, 0.009, high - low, 0.009, wire))
        along(12, (t) => part(left + step / 2, low + t * (high - low), 0.004, step, 0.009, 0.009, wire))
        for (const x of [left + 0.07, left + step - 0.07])
          for (const y of [low, high]) part(x, y, 0.033, 0.032, 0.032, 0.019, iron)
      }
    }
  } else if (has(/^fence_wood_|^fencetech_wood/)) {
    const dark = has(/wood_01b/),
      two = has(/wood_06/),
      log = has(/log/),
      color = dark ? 0x47372f : log || has(/wood_11/) ? 0x61432e : has(/wood_12/) ? 0x91877a : cream
    if (log) {
      beam([0, h - 0.13, 0], [w, h - 0.13, 0], 0.26, color, true)
      for (let x of [w * 0.18, w * 0.82]) part(x, h * 0.43, 0, 0.19, h * 0.86, 0.19, 0x4a3527, pipe)
    } else {
      const single = has(/post/),
        n = single ? 1 : two ? Math.round(w / 1.25) : 1
      for (let j = 0; j < n; j++) {
        const x = (j * w) / n + 0.058
        part(x, h / 2, 0, 0.116, h, 0.116, color)
        part(x, h - 0.024, 0, 0.13, 0.048, 0.13, color)
      }
      if (!single) {
        for (const y of two || dark ? [0.4, 0.91] : [0.35, 0.62, 0.89]) bar(y * h, 0.126, color, 0.067, 0.051)
        if (dark) {
          beam([0.08, 0.4 * h, 0.032], [w, 0.91 * h, 0.032], 0.102, color, false, 0.05)
          beam([0.08, 0.91 * h, -0.021], [w, 0.4 * h, -0.021], 0.102, color, false, 0.05)
        }
      }
    }
  } else {
    const white = has(/rail_01|res_48|res_40/),
      green = has(/rail_04|rail_10/),
      heavy = has(/rail_09/),
      security = has(/rail_06/),
      gate = has(/gate/),
      tarp = has(/rail_02[de]/),
      color = white ? cream : green ? 0x254640 : heavy ? zinc : iron
    const half = has(/res_40/),
      postOnly = has(/post|rail_09c|rail_10c/),
      size = heavy ? 0.125 : gate ? 0.05 : 0.078
    const bays = Math.max(1, Math.round(w / (gate ? 4 : has(/rail_07/) ? 1.5 : 2)))
    if (postOnly) post(0, color, size)
    else {
      const n = Math.max(4, Math.round(w / (heavy ? 0.24 : green ? 0.19 : 0.145)))
      const low = half ? h * 0.51 : 0.127,
        high = h - 0.103
      along(bays, (t) => post(size / 2 + t * (w - size), color, size))
      for (const y of [low, high]) bar(y, 0.048, color)
      if (green || security || has(/res_48/)) bar(high - 0.154, 0.033, color)
      if (security || has(/res_48/)) bar(low + 0.168, 0.034, color)
      if (half) {
        part(w * 0.5, h * 0.26, 0, w, 0.5 * h, 0.05, color)
        along(4, (t) => bar(low + t * (high - low), 0.026, color))
      } else {
        for (let i = 1; i < n; i++) {
          const x = (i * w) / n
          if ((Math.abs((i * bays) / n - Math.round((i * bays) / n)) * w) / bays < size / 2) continue
          part(x, h * 0.5, 0, heavy ? 0.053 : 0.022, h - 0.07, heavy ? 0.053 : 0.022, color)
        }
        if (tarp) {
          part(w / 2, h * 0.49, 0.06, w - 0.12, h * 0.79, 0.021, 0x1e335e)
          along(12, (t) => part(0.08 + t * (w - 0.16), h * 0.49, 0.074, 0.031, h * 0.78, 0.021, 0x294374))
        }
      }
    }
  }
  return finish()
}

export function assembly(add) {
  const batches = new Map()
  function part(x, y, z, width, height, depth, color, geo = cube, rotation) {
    const g = geo.clone().scale(width, height, depth)
    if (rotation) g.applyQuaternion(rotation)
    g.translate(x, y, z)
    if (!batches.has(color)) batches.set(color, [])
    batches.get(color).push(g)
  }
  function beam(a, b, thickness, color, round = false, depth = thickness) {
    const from = new T.Vector3(...a),
      to = new T.Vector3(...b),
      center = from.clone().lerp(to, 0.5)
    part(
      ...center.toArray(),
      thickness,
      from.distanceTo(to),
      depth,
      color,
      round ? pipe : cube,
      new T.Quaternion().setFromUnitVectors(up, to.sub(from).normalize()),
    )
  }
  const along = (n, fn) => {
    for (let i = 0; i <= n; i++) fn(i / n, i)
  }
  function finish() {
    for (const [color, parts] of batches) {
      const merged = mergeGeometries(parts)
      add(0, 0, 0, 1, 1, 1, color, merged)
      for (const part of parts) part.dispose()
    }
    return true
  }
  return { part, beam, along, finish }
}
