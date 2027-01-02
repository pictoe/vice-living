import * as T from 'three'
import { assembly } from './railings.js'

const iron = 0x313639,
  white = 0xd5d3c8,
  zinc = 0x888e8e,
  wood = 0x764b35
const point = new T.CylinderGeometry(0, 0.5, 1, 4),
  round = new T.CylinderGeometry(0.5, 0.5, 1, 12)
const ring = new T.TorusGeometry(0.45, 0.05, 6, 20)
const sides = [-1, 1]
export function structure(o, add, width, depth, h, tone) {
  const id = o.m.replace(/^(prop|prefab)_am_/, ''),
    has = (re) => re.test(id)
  if (
    !has(
      /^(fence|gate_|partition_|mint_divider|mint_curtain_club|td_resi_(balcony_cage|wall_(shoproller|rollerdoor)))/,
    )
  )
    return false
  // Most panels run along X. The balcony cage and macrame divider run along depth.
  const sideways = has(/balcony_cage|macrame/),
    w = sideways ? depth : width
  const { part, beam, along, finish } = assembly((...args) => {
    const mesh = add(...args)
    if (sideways) mesh.rotation.y = Math.PI / 2
  })
  const rail = (y, t, c, z = 0) => part(w / 2, y, z, w, t, t, c)
  const bays = Math.max(1, Math.round(w / 2))
  const posts = (n, c, t = 0.074) =>
    along(n, (f) => {
      const x = f * w
      part(x, h / 2, 0, t, h, t, c)
      part(x, h, 0, t * 1.17, 0.033, t * 1.17, c)
    })
  const frame = (c, t = 0.052) => {
    posts(1, c, t)
    rail(0.04, t, c)
    rail(h - 0.04, t, c)
  }
  const strips = (n, y0, y1, c, fill = 0.91, z = 0) => {
    const step = (y1 - y0) / n
    for (let i = 0; i < n; i++) part(w / 2, y0 + step * (i + 0.5), z, w, step * fill, 0.043, c)
  }
  function mesh(low, high, spacing, c, t = 0.014) {
    const rise = high - low
    for (let j = -Math.ceil(rise / spacing); j * spacing < w; j++) {
      const start = j * spacing,
        a = Math.max(start, 0),
        b = Math.min(w, start + rise)
      if (b - a < 0.001) continue
      for (const s of sides) {
        const p = (x) => [x, s > 0 ? low + x - start : high - x + start, s * t * 0.45]
        beam(p(a), p(b), t, c)
      }
    }
  }
  function pickets(color, spacing, top, base = 0.07, thickness = 0.031, tips = false) {
    const n = Math.max(2, Math.round(w / spacing))
    for (let i = 1; i < n; i++) {
      const x = (i * w) / n,
        y = top(i / n)
      part(x, (base + y) / 2, 0, thickness, y - base, thickness, color)
      if (tips) part(x, y + 0.046, 0, 0.068, 0.13, 0.068, color, point)
    }
  }
  const light = /white|cream/i.test(o.n),
    c = light ? white : /red wood/i.test(o.n) ? 0x753d2d : /dark|black|iron/i.test(o.n) ? iron : tone
  if (has(/_post$|wood_res_04e|wood_14a/)) {
    part(0, h / 2, 0, w, h, depth, c)
    part(0, h, 0, w * 1.09, 0.038, depth * 1.09, c)
  } else if (has(/wood_14b/)) {
    posts(1, wood, 0.15)
  } else if (has(/partition/)) {
    frame(iron)
    part(w / 2, h * 0.345, 0, w, h * 0.69, 0.036, c)
    rail(h * 0.69, 0.043, iron)
    if (has(/02a/)) part(w / 2, h * 0.845, 0, 0.04, h * 0.31, 0.04, iron)
    part(w / 2, h * 0.84, 0, w, h * 0.3, 0.016, has(/02a/) ? 0x84bec9 : c)
  } else if (has(/divider_chaceys/)) {
    part(w / 2, h * 0.2, 0, w, h * 0.4, 0.12, wood)
    for (let i = 0; i < 11; i++)
      part(
        w * (0.5 + 0.12 * Math.sin(i * 3.7)),
        h * (0.41 + i * 0.056),
        0,
        w * (0.58 + 0.19 * Math.cos(i)),
        0.039 * h,
        0.08,
        wood,
      )
    part(w / 2, h * 0.7, 0, 0.046, h * 0.6, 0.04, iron)
  } else if (has(/divider_marbles/)) {
    for (const x of [0, w]) part(x, h / 2, depth / 2, 0.1, h, depth, 0x243956)
    part(w / 2, h / 2, 0, w, h, 0.1, 0x243956)
  } else if (has(/macrame/)) {
    rail(h, 0.051, wood)
    along(40, (t) => {
      const x = w * t,
        y = h * (0.85 - 0.14 * Math.sin(Math.PI * t))
      beam([x, h, 0], [x, y, 0], 0.026, white)
      if (t < 0.2 || t > 0.8) beam([x, y, 0], [t < 0.2 ? 0.062 * w : 0.938 * w, 0, 0], 0.052, white)
    })
  } else if (has(/bamboo/)) {
    const n = Math.ceil(w / 0.065)
    for (let i = 0; i < n; i++)
      part((w * (i + 0.5)) / n, h / 2, 0, w / n, h, w / n, [0x716348, 0x877a5f, 0x594e3d][i % 3], round)
    for (let f of [0.16, 0.5, 0.85]) rail(f * h, 0.036, iron, 0.029)
  } else if (has(/balcony_cage|shoproller/)) {
    frame(iron)
    pickets(iron, 0.144, () => h - 0.05, 0.04, 0.024)
    along(Math.max(2, Math.round(h / 0.32)), (t) => rail(0.04 + t * (h - 0.08), 0.026, iron))
    if (sideways) for (let x of [0.15 * w, 0.85 * w]) part(x, h / 2, 0, 0.063, h, 0.055, iron)
  } else if (has(/rollerdoor|metal_corg|gate_yard/)) {
    frame(zinc)
    if (has(/roller|gate_yard/)) {
      strips(Math.round(h / 0.096), 0.04, h - 0.04, c, 0.974)
      rail(h * 0.51, 0.055, iron, 0.033)
    } else {
      const n = Math.ceil(w / 0.075)
      along(n, (t) => part(t * w, h / 2, 0, w / n, h, 0.045 + 0.025 * Math.cos(t * n * Math.PI), c))
      posts(bays, zinc)
    }
  } else if (has(/wire|security|tennis|metal_mesh|farm_04/)) {
    const col = has(/metal_mesh/) ? 0x815c4f : has(/wire_01|wire_gate/) ? iron : zinc
    frame(col, 0.044)
    posts(bays, col, 0.045)
    const screen = has(/wire_03|leonida|security/)
    if (screen)
      part(
        w / 2,
        h * (has(/03b/) ? 0.33 : 0.5),
        0,
        w,
        h * (has(/03b/) ? 0.55 : 0.92),
        0.018,
        has(/security/) ? 0x527b9f : c,
      )
    if (has(/metal_mesh/)) {
      pickets(col, 0.15, () => h - 0.03, 0.03, 0.015)
      along(6, (t) => rail(h * t, 0.016, col))
    } else if (!screen || has(/03b/)) mesh(0.042, h - 0.04, 0.167, col, 0.009)
    rail(h * (has(/wire_01|wire_gate/) ? 0.82 : 0.5), 0.027, col)
  } else if (has(/log_03/)) beam([0, 0, 0], [w, 0, 0], 0.21, wood, true)
  else if (has(/wood_farm|log_04/)) {
    const log = has(/log/)
    posts(Math.max(1, Math.round(w / 3)), wood, 0.117)
    for (const y of log ? [0.56, 0.89] : [0.34, 0.62, 0.9])
      beam([0, h * y, 0.065], [w, h * y, 0.065], 0.106, wood, log)
  } else if (
    has(/gate_res_07|gate_res_46|gate_res_54|gate_res_59|gate_res_16|gate_res_17a_[lr]|gate_res_27b/)
  ) {
    frame(c)
    const rows = has(/res_07/) ? 4 : has(/res_46/) ? 8 : has(/res_16/) ? 13 : 3
    const cols = has(/res_07/) ? 1 : Math.max(2, Math.round(w / (has(/res_46/) ? 0.23 : 0.49)))
    const grid = has(/res_46|res_54|res_16/)
    const thickness = grid ? 0.065 : 0.034
    for (let j = 1; j < rows; j++) rail((h * j) / rows, thickness, c)
    for (let i = 1; i < cols; i++) part((w * i) / cols, h / 2, 0, thickness, h, thickness, c)
    if (!grid) {
      const solid = has(/res_07|res_17/)
      if (solid) part(w / 2, h / 2, -0.025, w, h, 0.024, c)
      else pickets(c, 0.127, () => h - 0.063, 0.068, 0.029)
    }
  } else if (has(/gate_res_18|gate_res_03|gate_res_31c|gate_res_42/)) {
    frame(c)
    strips(Math.round(h / 0.114), 0.03, h - 0.03, c, has(/res_18/) ? 0.958 : 0.68)
    posts(bays, c, 0.059)
  } else if (has(/gate_wood_02|gate_farm/)) {
    frame(iron, 0.145)
    rail(0.5 * h, 0.12, iron)
    const r = has(/_r$/)
    beam([0, r ? h - 0.09 : 0.09, 0], [w, r ? 0.09 : h - 0.09, 0], 0.115, iron)
  } else if (has(/wood_res_11|res_(17|31|42|37|20b)|metal_03b|wood_board/)) {
    const horizontal = has(/res_17|wood_board/) ? 0x423534 : c
    posts(bays, iron)
    strips(
      Math.max(4, Math.round(h / (has(/20b/) ? 0.27 : 0.13))),
      0.052,
      h - 0.052,
      horizontal,
      has(/17|board/) ? 0.89 : 0.64,
      0.036,
    )
    if (has(/metal_03b/)) mesh(0.05, 0.42 * h, 0.18, iron, 0.017)
  } else if (has(/wood|picket|metal_res|res_(07|24|03|18|45a)|motel/)) {
    const curved = has(/wood_res_0[57]|fencewood_0[57]/),
      lattice = has(/res_04|fencewood_04|fencewood_res_02/)
    const slats = has(/hotel|picket|wood_13|wood_res_03|beach|wood_10|wood_18|wood_res_07|res_45|motel/)
    const col = has(/hotel/) ? 0x352f2c : c
    const n = Math.max(2, Math.round(w / (slats ? 0.139 : 0.122)))
    for (let j = 0; j < n; j++) {
      const t = (j + 0.5) / n,
        x = w * t,
        z = has(/hotel_01a/) ? Math.sin(Math.PI * t) * depth : 0
      const y =
        h *
        (lattice
          ? 0.76
          : curved
            ? 1 - 0.133 * Math.sin(t * Math.PI)
            : has(/wood_10/)
              ? 0.9 + 0.09 * Math.cos(j * 7.6)
              : 1)
      const width = (w / n) * (slats ? 0.54 : 0.956)
      part(x, y / 2, z, width, y, 0.045, col)
      if (has(/picket|wood_18/))
        part(
          x,
          y,
          z,
          width,
          width,
          0.047,
          col,
          round,
          new T.Quaternion().setFromAxisAngle(new T.Vector3(1, 0, 0), Math.PI / 2),
        )
      if (has(/wood_13|wood_res_03/)) part(x, y + 0.05, z, width, 0.103, 0.046, col, point)
    }
    if (!has(/hotel/)) {
      for (let y of [0.2, 0.72]) rail(h * y, 0.068, col, -0.047)
      if (!has(/wood_10|wood_13|wood_18|beach/)) posts(bays, col, 0.083)
      if (lattice) {
        mesh(h * 0.756, h, 0.134, col, 0.023)
        rail(h, 0.06, col)
      }
    }
  } else if (has(/arched/)) {
    const r = Math.min(w * 0.5, h * 0.42),
      y = h - r
    for (let x of [0, w]) part(x, y / 2, 0, 0.074, y, 0.074, iron)
    for (let i = 0; i < 24; i++) {
      const pt = (j) => [
        w * 0.5 * (1 - Math.cos((j * Math.PI) / 24)),
        y + r * Math.sin((j * Math.PI) / 24),
        0,
      ]
      beam(pt(i), pt(i + 1), 0.075, iron)
    }
    if (!has(/frame/)) {
      rail(0.04, 0.05, iron)
      rail(y, 0.05, iron)
      pickets(iron, 0.145, (t) => y + r * Math.sqrt(1 - (2 * t - 1) ** 2))
    }
  } else {
    const pair = has(/_[lr]$/),
      right = has(/_r$/),
      arch = has(/res_(04|21|25|55|29|46|05|01|06|08)/)
    const top = (t) =>
      h * (arch ? 0.94 - (pair ? 0.26 * (right ? t : 1 - t) ** 1.35 : 0.19 * (2 * t - 1) ** 2) : 0.935)
    const col = light ? white : iron
    const bottom = has(/res_(01|06|21|25)/) ? 0.205 * h : 0.063
    const scroll = has(/res_(04|21|50|05|08)|garden/)
    const tips = has(/res_(01|04|21|50|52|08)|garden/)
    if (bottom > 0.08 || has(/res_05|res_25/))
      part(w / 2, has(/res_05/) ? 0.326 * h : bottom / 2, 0, w, has(/res_05/) ? 0.65 * h : bottom, 0.05, col)
    rail(bottom, 0.058, col)
    for (let x of [0, w]) {
      const y = top(x / w)
      part(x, y / 2, 0, 0.073, y, 0.073, col)
    }
    const n = Math.max(4, Math.round(w / 0.16))
    for (let i = 0; i < n; i++) {
      const line = (j, dy) => [(j * w) / n, top(j / n) - dy, 0]
      beam(line(i, 0), line(i + 1, 0), 0.05, col)
      if (scroll || has(/res_(27|46|54)/)) beam(line(i, 0.195), line(i + 1, 0.195), 0.029, col)
      if (scroll) part(((i + 0.5) * w) / n, top((i + 0.5) / n) - 0.096, 0, w / n, 0.165, 0.16, col, ring)
    }
    if (has(/trellis|res_(06|25|16)/)) mesh(bottom, Math.min(top(0), top(1)), 0.189, col, 0.021)
    else {
      pickets(col, 0.16, top, bottom, 0.031, tips)
      if (has(/res_(27|46|54)|park/)) along(5, (t) => rail(bottom + (top(0.5) - bottom) * t, 0.031, col))
      if (has(/res_(21|50|04)|garden/))
        for (let i = 1; i < n; i += 2) part((w * i) / n, h * 0.51, 0, 0.269, 0.41, 0.202, col, ring)
    }
  }
  return finish()
}
