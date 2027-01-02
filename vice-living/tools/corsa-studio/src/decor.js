import * as T from 'three'

// Shared unit meshes. The editor fits the complete assembly to the catalog bounds.
const drum = new T.CylinderGeometry(0.5, 0.5, 1, 20),
  cone = new T.CylinderGeometry(0, 0.5, 1, 16),
  cup = new T.CylinderGeometry(0.5, 0.31, 1, 24),
  ring = new T.TorusGeometry(0.45, 0.05, 8, 32),
  arch = new T.TorusGeometry(0.44, 0.06, 8, 24, Math.PI),
  gem = new T.OctahedronGeometry(0.5),
  pyramid = new T.CylinderGeometry(0, 0.5, 1, 4).rotateY(Math.PI / 4),
  up = new T.Vector3(0, 1, 0)
const gold = 0xd4a352,
  black = 0x23242a,
  ivory = 0xf2e6cd,
  red = 0xb53839,
  blue = 0x33769b,
  wood = 0x875131,
  steel = 0xadb9bf,
  pink = 0xef7799,
  green = 0x478967,
  glass = 0x84bec9
const colors = [red, blue, gold, green, pink, ivory],
  sides = [-1, 1],
  pi = Math.PI
export function decor(o, add, soft, ball, tone, trim) {
  const id = o.m.replace(/^prop_am_/, ''),
    has = (r) => r.test(id),
    isGold = has(/^excon_gold/),
    c = isGold ? gold : tone
  // Some narrow catalog items have their long axis along depth.
  const rotate = has(/^(dog_toy_05|statue_horse|trophy_fish_0[16]|statue_lion)/)
  const pieces = []
  const b = rotate
    ? (...args) => {
        const part = add(...args)
        pieces.push(part)
        return part
      }
    : add
  const orb = (x, y, z, w, h, d, color = c) => b(x, y, z, w, h, d, color, ball)
  const cyl = (x, y, z, w, h, color = c) => b(x, y, z, w, h, w, color, drum)
  const loop = (x, y, z, w, h, color = c) => b(x, y, z, w, h, Math.min(w, h), color, ring)
  const rim = (x, y, z, w, d, color = c) => (loop(x, y, z, w, d, color).rotation.x = pi / 2)
  const rod = (a, end, r, color = c, geo = drum) => {
    const u = new T.Vector3(...a),
      v = new T.Vector3(...end),
      m = b(...u.clone().lerp(v, 0.5).toArray(), r, u.distanceTo(v), r, color, geo)
    m.quaternion.setFromUnitVectors(up, v.sub(u).normalize())
    return m
  }
  const path = (points, r, color = c) => points.slice(1).forEach((p, i) => rod(points[i], p, r, color))
  const around = (n, fn) => {
    for (let i = 0; i < n; i++) fn(Math.sin((i * 2 * pi) / n), Math.cos((i * 2 * pi) / n), i)
  }
  const base = () => {
    cyl(0, 0.04, 0, 0.66, 0.08, black)
    cyl(0, 0.092, 0, 0.57, 0.025, gold)
  }
  const eyes = (y, z, s, col = black) => {
    for (let x of sides) orb(x * s, y, z, s * 0.63, s * 0.76, s * 0.35, col)
  }
  const dial = (y, z, r) => {
    orb(0, y, z, r * 2, r * 2, 0.07, ivory)
    loop(0, y, z + 0.025, 2 * r, 2 * r, gold)
    around(12, (x, v) => orb(x * r * 0.74, y + v * r * 0.74, z + 0.04, r * 0.1, r * 0.1, 0.02, black))
    path(
      [
        [-0.45 * r, y + 0.22 * r, z + 0.05],
        [0, y, z + 0.05],
        [0.29 * r, y + 0.58 * r, z + 0.05],
      ],
      r * 0.08,
      black,
    )
  }
  if (has(/^paint_brush_/)) {
    rod([-0.49, 0, 0], [0.19, 0, 0], 0.034, black)
    b(0.26, 0, 0, 0.16, 0.05, 0.08, steel)
    b(0.416, 0, 0, 0.16, 0.043, 0.076, wood, soft)
  } else if (has(/^paint_brushes_/)) {
    cyl(0, 0.27, 0, 0.46, 0.54, black)
    rim(0, 0.54, 0, 0.47, 0.47, steel)
    around(7, (x, z, i) => {
      const y = 0.8 + 0.048 * (i % 4)
      rod([x * 0.1, 0.29, z * 0.1], [x * 0.33, y, z * 0.33], 0.036, wood)
      rod([x * 0.33, y, z * 0.33], [x * 0.37, y + 0.14, z * 0.37], 0.066, colors[i % 6], cone)
    })
  } else if (has(/^excon_mythological/)) {
    for (let s of sides) {
      orb(s * 0.256, 0.55, 0, 0.39, 0.32, 0.18, steel)
      orb(s * 0.147, 0.8, 0, 0.19, 0.29, 0.16, steel)
      for (let j of [1, 3]) rod([s * 0.13 * j, 0.53, 0], [s * 0.16 * j, 0.14, 0], 0.063, steel)
      rod([s * 0.42, 0.59, 0], [s * 0.57, 0.86, 0], 0.066, steel, cone)
      rod([s * 0.16, 0.89, 0], [s * 0.27, 1.04, 0], 0.064, gold, cone)
    }
  } else if (has(/^statue_ball/)) {
    orb(0, 0.5, 0, 1, 1, 1, gold)
    rim(0, 0.46, 0, 1, 1, trim)
  } else if (has(/^statue_bench/)) {
    for (let i = -4; i <= 4; i++) {
      let a = i * 0.21
      b(Math.sin(a) * 0.8, 0.56, Math.cos(a) * 0.8, 0.189, 0.4, 0.34, green, soft).rotation.y = a
      if (i % 2 === 0) cyl(Math.sin(a) * 0.8, 0.2, Math.cos(a) * 0.8, 0.105, 0.4, steel)
    }
  } else if (has(/^statue_cylinder/)) {
    rod([0, 0.5, -0.5], [0, 0.5, 0.5], 0.55, c)
    for (let z of [-0.41, -0.32, 0.32, 0.41]) rod([0, 0.5, z], [0, 0.5, z + 0.048], 0.57, trim)
  } else if (has(/^statue_deepeyes/)) {
    base()
    cyl(0, 0.35, 0, 0.053, 0.55, steel)
    orb(0, 0.69, 0, 0.74, 0.66, 0.65)
    loop(0, 0.696, 0.31, 0.49, 0.49, trim)
    orb(0, 0.696, 0.318, 0.34, 0.34, 0.14, black)
  } else if (has(/^statue_flower/)) {
    around(5, (x, y) => orb(x * 0.31, 0.5 + y * 0.31, 0, 0.39, 0.39, 0.22, c))
    orb(0, 0.5, 0.05, 0.28, 0.28, 0.24, trim)
  } else if (has(/^club_nine1nine|^sculpture_(armthenation|losewood)/)) {
    if (has(/club/)) {
      for (let i = 0; i < 5; i++) cyl(0, 0.083 + i * 0.15, 0, 1 - 0.16 * i, 0.16, i % 2 ? trim : c)
      orb(0, 0.91, 0, 0.29, 0.3, 0.29, black)
    } else {
      cyl(0, 0.42, 0, 0.056, 0.84, steel)
      b(0, 0.92, 0, 0.39, 0.16, 0.12, c, soft)
      for (let s of sides) b(s * 0.18, 0.92, 0, 0.053, 0.19, 0.15, trim)
    }
  } else if (has(/^trophy_beaver/)) {
    orb(0, 0.38, 0, 0.54, 0.66, 0.47, wood)
    orb(0, 0.698, 0.121, 0.472, 0.39, 0.41, wood)
    eyes(0.73, 0.303, 0.105)
    orb(0, 0.64, 0.334, 0.103, 0.066, 0.062, black)
    orb(0, 0.076, -0.4, 0.27, 0.086, 0.65, trim)
    for (let s of sides) {
      orb(0.15 * s, 0.84, 0.07, 0.14, 0.127, 0.067, wood)
      b(s * 0.041, 0.562, 0.314, 0.07, 0.104, 0.029, ivory)
      orb(s * 0.154, 0.11, 0.17, 0.171, 0.18, 0.235, black)
    }
  } else if (has(/^mask_decor_ecl/)) {
    for (let i = 0; i < 4; i++) {
      let x = i * 0.33
      orb(x, 0.5, 0, 0.266, 0.86, 0.15, i % 2 ? trim : c)
      for (let s of sides) orb(x + s * 0.054, 0.59, 0.07, 0.071, 0.08, 0.019, ivory)
      b(x, 0.434, 0.086, 0.066, 0.174, 0.063, wood, cone)
      b(x, 0.286, 0.069, 0.095, 0.021, 0.012, black)
    }
  } else if (has(/^decor_ball_glass/)) {
    cyl(0, 0.58, 0, 0.025, 0.83, black)
    orb(0, 0.116, 0, 0.24, 0.24, 0.24, black)
    cyl(0, 0.236, 0, 0.075, 0.057, gold)
  } else if (has(/^orn_stones/) && !has(/egg/)) {
    for (let i = 0; i < 5; i++) {
      let x = (i - 2) * 0.198
      orb(x, 0.086, (i % 2) * 0.07, 0.21, 0.124, 0.207, i % 2 ? trim : c)
      if (i % 2) orb(x, 0.174, 0.068, 0.145, 0.091, 0.164, ivory)
    }
  } else if (has(/^excon_gold_necklace/)) {
    for (let j = 0; j < 3; j++) loop(0, 0.87, 0, 0.86 - j * 0.185, 1.32 - j * 0.24, gold)
    for (let i = -4; i <= 4; i++) b(i * 0.085, 0.106 + i * i * 0.022, 0, 0.083, 0.34, 0.046, gold, gem)
  } else if (has(/^excon_gold_bracelet/)) {
    cyl(0, 0.5, 0, 0.83, 0.92, gold)
    for (let y of [0.06, 0.17, 0.84, 0.94]) rim(0, y, 0, 0.96, 0.96, wood)
    cyl(0, 0.964, 0, 0.74, 0.01, black)
  } else if (has(/^excon_candycane/)) {
    for (let i = 0; i < 14; i++) cyl(0, i * 0.059, 0, 0.094, 0.06, i % 2 ? red : ivory)
    b(0.167, 0.769, 0, 0.38, 0.38, 0.77, ivory, arch)
    cyl(0.333, 0.711, 0, 0.093, 0.126, red)
  } else if (has(/^excon_watch/)) {
    b(0, 0.154, 0, 1, 0.31, 0.88, black, soft)
    b(0, 0.317, 0, 0.88, 0.027, 0.76, wood)
    for (let i = -3; i <= 3; i++) b(0, 0.356, i * 0.095, 0.23, 0.053, 0.089, steel)
    cyl(0, 0.398, 0, 0.426, 0.082, gold)
    cyl(0, 0.445, 0, 0.386, 0.012, ivory)
    rod([-0.125, 0.46, 0.034], [0, 0.46, 0], 0.018, black)
    rod([0, 0.46, 0], [0.026, 0.46, -0.15], 0.019, black)
  } else if (has(/^excon_(gold_sundisc|compass|astrolabe)/)) {
    cyl(0, 0.045, 0, 1, 0.09, gold)
    rim(0, 0.104, 0, 0.93, 0.93, wood)
    rim(0, 0.104, 0, 0.7, 0.7, ivory)
    around(12, (x, z) => rod([0, 0.116, 0], [x * 0.33, 0.116, z * 0.33], 0.028, wood))
    orb(0, 0.136, 0, 0.29, 0.056, 0.29, gold)
  } else if (has(/^pliers_rack/)) {
    b(0, 0.3, 0, 1, 0.124, 0.34, black)
    for (let i = 0; i < 6; i++) {
      let x = i * 0.161 - 0.405
      for (let s of sides) {
        rod([x + s * 0.057, 0.03, 0], [x, 0.55, 0], 0.036, i % 2 ? red : blue)
        rod([x, 0.55, 0], [x + s * 0.054, 0.85, 0], 0.032, steel)
      }
    }
  } else if (has(/^trophy_fish_0[345]/)) {
    orb(0, 0.5, -0.18, 0.89, 0.99, 0.122, wood)
    orb(0, 0.48, 0.092, 0.76, 0.703, 0.65)
    for (let s of sides) {
      orb(0.231 * s, 0.597, 0.329, 0.105, 0.105, 0.095, black)
      b(0.37 * s, 0.397, 0.086, 0.235, 0.255, 0.071, trim, cone).rotation.z = s * 0.96
    }
    orb(0, 0.392, 0.397, 0.459, 0.22, 0.121, black)
    loop(0, 0.392, 0.446, 0.499, 0.241, trim)
  } else if (has(/^orn_crystal_02/)) {
    cyl(0, 0.072, 0, 0.83, 0.14, 0x443667)
    around(11, (x, z, i) => {
      let p = [x * 0.344, 0.37 + (i % 4) * 0.087, z * 0.344]
      rod([x * 0.21, 0.071, z * 0.21], p, 0.182, i % 2 ? 0x9251b6 : 0x563376)
      rod(p, [x * 0.427, p[1] + 0.202, z * 0.427], 0.182, 0xc192e7, cone)
    })
    cyl(0, 0.44, 0, 0.244, 0.86, 0x81459e)
    b(0, 0.94, 0, 0.244, 0.217, 0.244, 0xb579dd, cone)
  } else if (has(/^orn_spiritual_crystal_grid/)) {
    base()
    cyl(0, 0.29, 0, 0.041, 0.38, gold)
    orb(0, 0.66, 0, 0.77, 0.77, 0.065, c)
    loop(0, 0.66, 0.04, 0.78, 0.78, gold)
    around(6, (x, y) => loop(0.142 * x, 0.66 + 0.142 * y, 0.049, 0.314, 0.314, gold))
  } else if (has(/^trophy_business|^trophy_joh_0[234]/)) {
    base()
    cyl(0, 0.23, 0, 0.071, 0.28, gold)
    dial(0.65, 0.05, 0.354)
  } else if (has(/^orn_figurine_05|^statue_wrapped/)) {
    base()
    orb(0, 0.54, 0, 0.29, 0.69, 0.26)
    orb(0, 0.914, 0, 0.203, 0.192, 0.19)
    for (let i = 0; i < 6; i++) rim(0, 0.292 + i * 0.09, 0, 0.296, 0.274, trim)
  } else if (has(/^paint_palette/)) {
    orb(0, 0.04, 0, 1, 0.08, 0.75, wood)
    orb(-0.25, 0.076, 0.09, 0.14, 0.02, 0.14, black)
    around(7, (x, z, i) => orb(x * 0.36, 0.076, z * 0.25, 0.15, 0.055, 0.13, colors[i % 6]))
  } else if (has(/^clock_digital/)) {
    b(0, 0.4, 0, 1, 0.65, 0.45, black, soft)
    b(0, 0.4, 0.23, 0.91, 0.5, 0.02, 0x162521)
    for (let i = 0; i < 4; i++) {
      const x = [-0.33, -0.14, 0.14, 0.33][i]
      ;[6, 91, 63, 109][i]
        .toString(2)
        .padStart(7, '0')
        .split('')
        .reverse()
        .forEach((v, j) => {
          if (v === '1') {
            const [dx, dy] = [
              [0, 1],
              [1, 0.5],
              [1, -0.5],
              [0, -1],
              [-1, -0.5],
              [-1, 0.5],
              [0, 0],
            ][j]
            b(
              x + dx * 0.068,
              0.4 + dy * 0.16,
              0.25,
              dx ? 0.025 : 0.13,
              dx ? 0.14 : 0.025,
              0.015,
              has(/01b/) ? 0x8affb7 : 0xff5242,
            )
          }
        })
    }
    for (let s of sides) orb(0, 0.4 + s * 0.07, 0.25, 0.035, 0.035, 0.02, ivory)
    b(0, 0.74, 0, 0.45, 0.04, 0.19, steel, soft)
  } else if (has(/^clock_grandfather/)) {
    b(0, 0.46, 0, 0.38, 0.85, 0.25, wood)
    b(0, 0.39, 0.13, 0.29, 0.56, 0.02, black)
    cyl(0, 0.45, 0.16, 0.018, 0.4, gold)
    orb(0, 0.23, 0.16, 0.18, 0.18, 0.04, gold)
    dial(0.8, 0.15, 0.19)
    for (let y of [0.05, 0.94]) b(0, y, 0, 0.47, 0.1, 0.31, wood, soft)
    orb(0, 0.97, 0, 0.35, 0.19, 0.25, wood)
  } else if (has(/^(orn_)?anchor_/)) {
    loop(0, 0.91, 0, 0.2, 0.2)
    cyl(0, 0.47, 0, 0.072, 0.79)
    b(0, 0.72, 0, 0.66, 0.065, 0.08, trim)
    for (let s of sides) {
      path(
        [
          [0, 0.08, 0],
          [s * 0.23, 0.15, 0],
          [s * 0.37, 0.31, 0],
        ],
        0.075,
      )
      rod([s * 0.35, 0.26, 0], [s * 0.44, 0.47, 0], 0.2, c, cone)
    }
  } else if (has(/^ship_wheel/)) {
    const col = has(/02/) ? ivory : wood
    loop(0, 0.5, 0, 0.79, 0.79, col)
    loop(0, 0.5, 0.035, 0.72, 0.72, gold)
    around(8, (x, y) => {
      rod([0, 0.5, 0], [x * 0.51, 0.5 + y * 0.51, 0], 0.042, col)
      orb(x * 0.49, 0.5 + y * 0.49, 0, 0.066, 0.066, 0.066, col)
    })
    orb(0, 0.5, 0, 0.21, 0.21, 0.13, col)
    orb(0, 0.5, 0.067, 0.1, 0.1, 0.03, gold)
  } else if (has(/^buoy_decoration|^fishing_buoys|^excon_coral_buoys/)) {
    for (let i = 0; i < (has(/buoy_decoration/) ? 1 : 4); i++) {
      let x = i * 0.27,
        y = (i % 2) * 0.17
      rod([x, y, 0], [x, 1, 0], 0.022, wood)
      orb(x, y + 0.32, 0, 0.25, 0.56, 0.25, c)
      cyl(x, y + 0.32, 0, 0.252, 0.12, ivory)
      cyl(x, y + 0.6, 0, 0.093, 0.14, trim)
      loop(x, 0.99, 0, 0.08, 0.08, black)
    }
  } else if (has(/^cannon_(siege|mortar)/)) {
    for (let s of sides) {
      loop(0, 0.25, s * 0.27, 0.51, 0.51, wood)
      around(6, (x, y) => rod([0, 0.25, s * 0.27], [x * 0.23, 0.25 + y * 0.23, s * 0.27], 0.03, wood))
    }
    b(0, 0.26, 0, 0.75, 0.13, 0.48, wood)
    let end = has(/mortar/) ? [0.17, 0.88, 0] : [0.68, 0.62, 0]
    rod([-0.28, 0.39, 0], end, 0.29, black)
    orb(-0.28, 0.39, 0, 0.29, 0.29, 0.29, black)
    rod(end, [end[0] + 0.05, end[1] + 0.03, 0], 0.34, trim)
  } else if (has(/^boat_decoration/)) {
    orb(0, 0.13, 0, 1, 0.24, 0.36, wood)
    cyl(0, 0.6, 0, 0.026, 0.8, wood)
    for (let s of sides)
      b(s * 0.2, 0.55, 0, 0.42, s === 1 ? 0.68 : 0.5, 0.062, ivory, cone).rotation.z = s * 0.39
  } else if (
    has(
      /^(orn_(bag_gems|bowl|tray|spiritual_bowl)|decor_bowl|centrepiec_tray|pot_pouri|tray_wood|excon_decorative_bowl)/,
    )
  ) {
    if (has(/tray/)) {
      b(0, 0.04, 0, 1, 0.08, 0.72, wood, soft)
      for (let s of sides) {
        b(s * 0.48, 0.1, 0, 0.04, 0.13, 0.72, trim)
        b(0, 0.1, s * 0.34, 1, 0.13, 0.04, trim)
      }
      if (has(/orn_tray/))
        around(3, (x, z, i) => {
          let h = 0.26 + i * 0.12
          cyl(x * 0.24, 0.08 + h / 2, z * 0.15, 0.25, h, ivory)
          cyl(x * 0.24, h + 0.1, z * 0.15, 0.013, 0.05, black)
        })
    } else {
      b(0, 0.18, 0, 1, 0.35, 1, c, cup)
      rim(0, 0.345, 0, 1, 1, trim)
      cyl(0, 0.31, 0, 0.91, 0.02, black)
      if (has(/gems|shell|pouri|safehouse/))
        around(
          12,
          (x, z, i) =>
            (b(
              0.29 * x,
              0.38 + (i % 3) * 0.04,
              0.29 * z,
              0.24,
              0.27,
              0.22,
              has(/gems/) ? colors[i % 6] : i % 2 ? ivory : wood,
              has(/gems/) ? gem : ball,
            ).rotation.z = i),
        )
    }
  } else if (has(/crystal_ball|tableglobe|hollowglobe/)) {
    const globe = has(/globe/)
    base()
    cyl(0, 0.2, 0, 0.09, 0.28, gold)
    orb(0, 0.6, 0, 0.69, 0.69, 0.69, globe ? blue : 0x9895cf)
    if (globe) {
      loop(0, 0.6, 0, 0.85, 0.85, gold).rotation.y = 0.45
      for (let i = -1; i <= 1; i++)
        rim(0, 0.6 + i * 0.16, 0, 0.73 - Math.abs(i) * 0.08, 0.73 - Math.abs(i) * 0.08, gold)
      around(7, (x, z, i) =>
        orb(x * 0.31, 0.6 + 0.13 * Math.sin(i * 4), z * 0.31, 0.17, 0.22, 0.17, 0x91a576),
      )
    } else {
      rim(0, 0.37, 0, 0.56, 0.56, gold)
      orb(-0.13, 0.77, 0.25, 0.11, 0.1, 0.07, ivory)
    }
  } else if (has(/^orn_(crystal_|obelisk|pyramid|stones_egg)/)) {
    if (has(/egg/)) orb(0, 0.5, 0, 0.68, 1, 0.68, 0x633f9c)
    else if (has(/pyramid/)) b(0, 0.5, 0, 1, 1, 1, c, pyramid)
    else {
      const col = has(/02/) ? 0x8353a6 : c
      b(0, 0.37, 0, 0.28, 0.74, 0.28, col, has(/obelisk/) ? undefined : drum)
      b(0, 0.86, 0, 0.29, 0.25, 0.29, col, has(/obelisk/) ? pyramid : cone)
      if (has(/02/))
        around(9, (x, z, i) =>
          rod(
            [x * 0.13, 0, z * 0.13],
            [x * 0.48, 0.38 + (i % 4) * 0.13, z * 0.48],
            0.28,
            i % 2 ? col : 0xaf83ce,
            cone,
          ),
        )
    }
  } else if (has(/^(orn_cat|lucky_cat|statue_lion)/)) {
    let col = has(/lucky/) ? ivory : c
    orb(0, 0.36, 0, 0.55, 0.66, 0.47, col)
    orb(0, 0.75, 0, 0.58, 0.48, 0.5, col)
    for (let s of sides) {
      b(s * 0.18, 0.98, 0, 0.21, 0.25, 0.2, col, cone)
      orb(s * 0.16, 0.1, 0.16, 0.19, 0.17, 0.26, col)
      rod([s * 0.17, 0.43, 0.13], [s * 0.18, 0.12, 0.23], 0.125, col)
    }
    eyes(0.78, 0.232, 0.115, gold)
    orb(0, 0.695, 0.252, 0.085, 0.055, 0.045, pink)
    rim(0, 0.55, 0, 0.48, 0.44, red)
    orb(0, 0.5, 0.24, 0.1, 0.1, 0.05, gold)
    if (has(/lucky/)) {
      rod([0.21, 0.34, 0], [0.37, 0.72, 0.08], 0.14, col)
      orb(0.37, 0.76, 0.08, 0.17, 0.2, 0.16, col)
    } else
      path(
        [
          [0, 0.1, 0],
          [-0.37, 0.09, 0],
          [-0.46, 0.3, 0],
          [-0.4, 0.47, 0],
        ],
        0.08,
        col,
      )
  } else if (has(/^(orn_horse|statue_horse|orn_elephant|excon_gold_llama|excon_reindeer)/)) {
    let elephant = has(/elephant/)
    orb(0, 0.45, 0, 0.69, 0.39, 0.3)
    rod([0.21, 0.48, 0], [0.36, 0.83, 0], 0.2)
    orb(0.42, 0.82, 0, 0.34, 0.24, 0.21)
    for (let s of sides) {
      for (let z of sides)
        rod([s * 0.22, 0.44, z * 0.09], [s * 0.29, 0.035, z * 0.12], elephant ? 0.15 : 0.068)
      orb(0.46, 0.86, s * 0.096, 0.04, 0.04, 0.025, black)
      orb(0.32, 0.92, s * 0.105, elephant ? 0.25 : 0.07, elephant ? 0.35 : 0.15, 0.055)
      if (has(/reindeer/))
        path(
          [
            [0.34, 0.9, s * 0.06],
            [0.26, 1.16, s * 0.22],
            [0.15, 1.24, s * 0.25],
          ],
          0.04,
          wood,
        )
    }
    if (elephant)
      path(
        [
          [0.53, 0.8, 0],
          [0.63, 0.53, 0],
          [0.75, 0.64, 0],
        ],
        0.092,
      )
    else {
      orb(0.55, 0.766, 0, 0.22, 0.14, 0.16)
      rod([-0.26, 0.54, 0], [-0.47, 0.2, 0], 0.089, trim)
    }
  } else if (
    has(
      /^(orn_fish|orn_sugarfish|fish_trophy|trophy_fish|garden_ornament_fish|excon_gold_fish|sign_neon_fish|excon_sign_fish)/,
    )
  ) {
    if (has(/fish_trophy|neon/)) orb(0, 0.46, -0.15, 1.25, 0.67, 0.09, wood)
    for (let i = 0; i < (has(/^orn_fish/) ? 3 : 1); i++) {
      let y = 0.46 + i * 0.48,
        x = (i % 2) * 0.35
      orb(x, y, 0, 0.78, 0.37, 0.23)
      for (let s of sides) {
        rod([x + 0.28, y, 0], [x + 0.57, y + s * 0.2, 0], 0.19, c, cone)
        orb(x - 0.22, y + 0.045, s * 0.095, 0.058, 0.058, 0.033, black)
      }
      b(x, y + 0.2, 0, 0.27, 0.19, 0.052, trim, cone).rotation.z = -0.44
      orb(x - 0.06, y - 0.08, 0.095, 0.21, 0.11, 0.065, trim)
    }
  } else if (
    has(
      /^(orn_flamingo|orn_rooster|bird_taxidermy|mint_peacock_taxidermy|garden_ornament_bird|statue_bird|inflatable_flamingo|flamingo_drink)/,
    )
  ) {
    const flamingo = has(/flamingo/),
      float = has(/float|inflatable/),
      col = flamingo ? pink : c
    if (float) {
      rim(0, 0.35, 0, 1, 0.94, col)
      rim(0, 0.42, 0, 0.86, 0.8, col)
    } else {
      base()
      for (let s of sides) {
        rod([s * 0.065, 0.11, 0], [s * 0.065, 0.43, 0], 0.031, gold)
        orb(0, 0.46, s * 0.126, 0.39, 0.208, 0.072, trim)
      }
      orb(0, 0.45, 0, 0.54, 0.31, 0.29, col)
      rod([-0.15, 0.46, 0], [-0.45, 0.63, 0], 0.19, col, cone)
    }
    let x = float ? 0.42 : 0.19,
      y = flamingo ? 0.99 : 0.72
    path(
      [
        [x, 0.45, 0],
        [x - 0.05, 0.64, 0],
        [x, y, 0],
      ],
      flamingo ? 0.083 : 0.14,
      col,
    )
    orb(x, y, 0, 0.245, 0.22, 0.21, col)
    rod([x + 0.08, y, 0], [x + 0.26, y - 0.064, 0], 0.103, flamingo ? black : gold, cone)
    for (let s of sides) orb(x + 0.042, y + 0.025, s * 0.098, 0.036, 0.036, 0.02, black)
    if (has(/rooster/)) orb(x, y + 0.11, 0, 0.14, 0.12, 0.07, red)
    if (has(/peacock/))
      for (let i = -5; i <= 5; i++)
        orb(-0.28, 0.59 + i * 0.047, i * 0.076, 0.18, 0.72, 0.12, i % 2 ? green : blue)
  } else if (has(/^helmet_dive|^football_helmet/)) {
    const brass = has(/dive/),
      col = brass ? gold : c
    orb(0, 0.59, 0, 0.9, 0.86, 0.9, col)
    orb(0, 0.53, 0.34, 0.72, 0.62, 0.25, black)
    if (brass) {
      cyl(0, 0.12, 0, 0.95, 0.24, gold)
      loop(0, 0.53, 0.47, 0.64, 0.64, gold)
      for (let i = -1; i <= 1; i++) b(0.12 * i, 0.53, 0.475, 0.021, 0.51, 0.03, gold)
    } else
      for (let y of [0.24, 0.37])
        path(
          [
            [-0.41, 0.5, 0.08],
            [-0.36, y, 0.57],
            [0.36, y, 0.57],
            [0.41, 0.5, 0.08],
          ],
          0.041,
          steel,
        )
    for (let s of sides) orb(s * 0.427, 0.52, 0, 0.11, 0.25, 0.25, trim)
  } else if (has(/^orn_glasspot|^excon_(bottle_rum|tea_caddy)/)) {
    b(0, 0.35, 0, 0.7, 0.7, 0.62, c, soft)
    cyl(0, 0.78, 0, 0.23, 0.18, gold)
    cyl(0, 0.93, 0, 0.32, 0.17, trim)
    b(0, 0.36, 0.315, 0.36, 0.27, 0.01, ivory)
  } else if (has(/hanging_decor|wind_chimes/)) {
    cyl(0, 0.87, 0, 0.018, 0.26, black)
    loop(0, 0.66, 0, 0.49, 0.46)
    loop(0, 0.66, 0, 0.29, 0.27, trim)
    for (let i = -2; i <= 2; i++) {
      let y = 0.09 * Math.abs(i)
      rod([i * 0.087, 0.54, 0], [i * 0.087, y, 0], 0.012, black)
      b(i * 0.087, y + 0.12, 0, 0.061, 0.26, 0.061, i % 2 ? trim : c, has(/chimes/) ? drum : gem)
    }
  } else if (has(/^orn_modern_0[2345]|round_sculpture|^sculpture_artisan|^statue_arch/)) {
    if (has(/arch/)) {
      b(0, 0.55, 0, 1, 1, 0.9, c, arch)
      for (let s of sides) cyl(0.44 * s, 0.275, 0, 0.12, 0.55)
    } else
      for (let i = 0; i < 5; i++) loop(0, 0.5, 0, 1, 1, i % 2 ? trim : c).rotation.set(0.31 * i, 0.67 * i, 0)
  } else if (has(/^decoration_fan/)) {
    for (let i = -6; i <= 6; i++) {
      let a = i * 0.2
      rod([0, 0, 0], [Math.sin(a), Math.cos(a), 0], 0.03, wood)
      b(Math.sin(a) * 0.68, Math.cos(a) * 0.68, 0.022, 0.2, 0.61, 0.032, i % 2 ? ivory : c).rotation.z = -a
    }
  } else if (has(/^orn_deco/)) {
    for (let i = -1; i <= 1; i++) {
      let h = 0.92 - 0.24 * Math.abs(i)
      b(0.28 * i, h / 2, 0, 0.28, h, 0.38, c)
      for (let j = 1; j < 5; j++) b(0.28 * i, (h * j) / 5, 0.195, 0.19, 0.062, 0.02, trim)
    }
  } else if (
    has(
      /^(orn_spiritual_incence|magnifying_glass|compass_vintage|orn_spiritual_mallet|decor_rainstick|drum_stick|torch_tiki|excon_spyglass|pad_barbell|kayak_paddle)/,
    )
  ) {
    if (has(/incence/)) {
      orb(0, 0.04, 0, 1, 0.08, 0.28, wood)
      rod([-0.34, 0.08, 0], [0.31, 0.87, 0], 0.017, black)
    } else if (has(/compass/)) {
      for (let s of sides) rod([s * 0.36, 0, 0], [0, 0.9, 0], 0.072, steel)
      loop(0, 0.89, 0, 0.16, 0.16, gold)
    } else if (has(/magnifying/)) {
      rim(-0.19, 0.05, 0, 0.59, 0.59, steel)
      orb(-0.19, 0.05, 0, 0.53, 0.03, 0.53, glass)
      rod([0.09, 0.05, 0], [0.66, 0.05, 0], 0.091, black)
    } else {
      let vert = has(/rainstick|torch/),
        r = has(/pad_barbell/) ? 0.25 : 0.08
      rod([0, 0, 0], vert ? [0, 1, 0] : [1, 0, 0], r, has(/drum_stick|mallet/) ? wood : c)
      if (vert) for (let y of [0.07, 0.12, 0.85, 0.9, 0.95]) cyl(0, y, 0, 0.102, 0.026, trim)
      else if (has(/paddle/)) orb(0.86, 0, 0, 0.39, 0.074, 0.24)
      else if (has(/spyglass/))
        for (let i = 0; i < 4; i++)
          rod([i * 0.25, 0, 0], [i * 0.25 + 0.24, 0, 0], 0.1 + i * 0.039, i % 2 ? gold : wood)
      else orb(0.97, 0, 0, 0.16, 0.144, 0.144, trim)
    }
  } else if (has(/glass_stand/)) {
    base()
    cyl(0, 0.55, 0, 0.16, 0.92)
    for (let i = 0; i < 6; i++) {
      let y = 0.19 + i * 0.14
      b(0, y, 0.11, 0.47, 0.018, 0.03, steel)
      for (let s of sides) loop(s * 0.127, y, 0.13, 0.216, 0.128, i % 2 ? trim : black)
    }
  } else if (has(/^orn_football|^orn_basketball/)) {
    base()
    let w = has(/football/) ? 0.95 : 0.68
    orb(0, 0.44, 0, w, 0.64, 0.64, wood)
    for (let i = -2; i <= 2; i++) b(i * 0.056, 0.49, 0.316, 0.021, 0.12, 0.022, ivory)
    b(0, 0.49, 0.32, 0.31, 0.017, 0.024, ivory)
  } else if (has(/^umbrella_souv|^parasol_(03c|07b|08b|beach_0[1234]b)$/)) {
    cyl(0, 0.48, 0, 0.035, 0.96, wood)
    b(0, 0.65, 0, 0.32, 0.72, 0.32, c, cone)
    cyl(0, 0.39, 0, 0.246, 0.04, trim)
  } else if (has(/^orn_surf|^surfboard_0|^beach_lg_surf/)) {
    orb(0, 0.5, 0, 0.38, 1, 0.07)
    b(0, 0.5, 0.034, 0.022, 0.93, 0.008, ivory)
    b(0, 0.16, -0.062, 0.035, 0.12, 0.12, trim, cone)
  } else if (has(/^card_tarot/)) {
    const h = has(/deck/) ? 0.18 : 0.02
    b(0, h / 2, 0, 0.65, h, 1, ivory)
    b(0, h, 0, 0.57, 0.009, 0.91, c)
    rim(0, h + 0.012, 0, 0.44, 0.44, gold)
    b(0, h + 0.023, 0, 0.2, 0.017, 0.32, ivory, gem)
    for (let s of sides) b(0, h + 0.013, 0.36 * s, 0.42, 0.01, 0.037, gold)
  } else if (
    has(/^(orn_skull_alligator|wooden_alligator|alligator_stuffed|trophy_alligator|inflatable_alligator)/)
  ) {
    orb(0, 0.29, 0, 0.71, 0.33, 0.37)
    orb(0.44, 0.28, 0, 0.48, 0.17, 0.28)
    rod([-0.24, 0.28, 0], [-0.92, 0.12, 0], 0.32, c, cone)
    for (let s of sides) {
      orb(0.29, 0.405, 0.089 * s, 0.065, 0.064, 0.064, black)
      for (let x of [-0.23, 0.23]) rod([x, 0.27, 0.11 * s], [x + 0.09, 0.06, 0.31 * s], 0.092)
    }
    for (let i = 0; i < 6; i++) b(-0.34 + i * 0.1, 0.444, 0, 0.09, 0.115, 0.08, trim, cone)
  } else if (has(/^mint_garland|^balloon_/)) {
    let arc = has(/arch|garland/),
      flag = has(/garland/)
    for (let i = 0; i < (arc ? 17 : 9); i++) {
      let a = (i * pi) / 16,
        x = arc ? Math.cos(a) * 0.5 : Math.sin(i * 2.4) * 0.21,
        y = arc ? Math.sin(a) * (flag ? -0.19 : 0.63) : 0.5 + 0.053 * i,
        z = arc ? 0 : 0.16 * Math.cos(i * 2.4)
      if (flag) b(x, y, z, 0.096, 0.15, 0.04, colors[i % 6], cone).rotation.x = pi
      else {
        let r = arc ? 0.15 : 0.31
        orb(x, y, z, r, r * 1.13, r, colors[i % 6])
        if (!arc) rod([0, 0, 0], [x, y, z], 0.007, steel)
      }
    }
  } else if (has(/^halloween_(footbone|forearmbone|ribcage|thighbone)|^shark_jaw/)) {
    if (has(/ribcage/)) {
      cyl(0, 0.5, -0.21, 0.085, 1, ivory)
      for (let i = 0; i < 7; i++) rim(0, 0.16 + i * 0.114, 0, 0.67 + 0.2 * Math.sin(i * 0.5), 0.49, ivory)
    } else if (has(/jaw/)) {
      loop(0, 0.5, 0, 1, 0.94, ivory)
      around(24, (x, y) =>
        rod([x * 0.43, 0.5 + y * 0.4, 0], [x * 0.31, 0.5 + y * 0.29, 0], 0.08, ivory, cone),
      )
    } else
      for (let i = 0; i < (has(/foot/) ? 5 : 1); i++) {
        rod([0, 0, 0], [1, 0, i * 0.14], 0.088, ivory)
        for (let x of [0, 1]) orb(x, 0, x * i * 0.14, 0.16, 0.17, 0.15, ivory)
      }
  } else if (has(/^(jewel_bust)/)) {
    base()
    orb(0, 0.46, 0, 0.77, 0.74, 0.39)
    cyl(0, 0.83, 0, 0.36, 0.34)
    orb(0, 0.69, 0, 0.87, 0.34, 0.39)
    path(
      [
        [-0.21, 0.83, 0.06],
        [-0.27, 0.64, 0.16],
        [0, 0.33, 0.21],
        [0.27, 0.64, 0.16],
        [0.21, 0.83, 0.06],
      ],
      0.025,
      gold,
    )
    b(0, 0.29, 0.225, 0.12, 0.16, 0.056, gold, gem)
  } else if (
    has(
      /^(orn_skull_|halloween_skull|excon_halloween_skull|mask_decor|excon_(mask|gold_funeralmask|robot_head)|statue_head|mint_.*head_sculpture|orn_spiritual_0|tikiman_)/,
    )
  ) {
    const skull = has(/skull/),
      col = skull ? ivory : c
    orb(0, 0.59, 0, 0.79, 0.84, 0.64, col)
    b(0, 0.23, 0.098, 0.51, 0.39, 0.37, col, soft)
    for (let s of sides) {
      orb(0.165 * s, 0.56, 0.282, 0.19, skull ? 0.22 : 0.09, 0.084, black)
      b(0.165 * s, 0.674, 0.297, 0.24, 0.051, 0.045, col).rotation.z = s * 0.22
    }
    b(0, 0.399, 0.32, 0.12, 0.19, 0.13, skull ? black : col, cone)
    b(0, 0.206, 0.291, 0.31, 0.035, 0.028, black)
    if (skull) for (let i = -2; i <= 2; i++) b(i * 0.063, 0.189, 0.31, 0.052, 0.112, 0.023, ivory)
    else if (has(/spiritual/)) {
      base()
      orb(0, 0.91, 0, 0.66, 0.26, 0.6, trim)
      orb(0, 1.08, 0, 0.24, 0.22, 0.24, trim)
    }
  } else if (has(/^trophy_deer|^orn_horns/)) {
    if (!has(/antler|horns/)) {
      orb(0, 0.32, 0, 0.41, 0.57, 0.36, ivory)
      orb(0, 0.16, 0.15, 0.25, 0.39, 0.28, ivory)
      eyes(0.34, 0.14, 0.137)
      orb(0, 0.067, 0.27, 0.15, 0.08, 0.052, black)
    }
    for (let s of sides) {
      path(
        [
          [0, 0.4, 0],
          [s * 0.32, 0.55, 0],
          [s * 0.52, 0.77, 0],
          [s * 0.58, 1, 0],
        ],
        0.059,
        wood,
      )
      for (let j = 1; j < 4; j++)
        rod(
          [s * (0.12 + j * 0.11), 0.37 + j * 0.106, 0],
          [s * (0.08 + j * 0.089), 0.58 + j * 0.13, 0.077],
          0.066,
          ivory,
          cone,
        )
    }
  } else if (has(/^snake_taxidermy/)) {
    for (let i = 0; i < 6; i++) rim(i * 0.106, 0, 0, 0.37, 0.37, i % 2 ? wood : c)
  } else if (has(/^toy_helicopter/)) {
    orb(0, 0.42, 0, 0.71, 0.43, 0.39)
    orb(0.2, 0.45, 0, 0.38, 0.31, 0.35, 0x36546a)
    rod([-0.18, 0.44, 0], [-0.86, 0.6, 0], 0.13)
    cyl(0, 0.655, 0, 0.044, 0.18, steel)
    for (let a of [0, pi / 2]) {
      b(0, 0.74, 0, 1.34, 0.022, 0.048, black).rotation.y = a
      b(-0.85, 0.61, 0.08, 0.34, 0.028, 0.019, black).rotation.z = a
    }
    for (let s of sides)
      path(
        [
          [-0.33, 0.12, 0.18 * s],
          [0.29, 0.12, 0.18 * s],
          [0.35, 0.18, 0.18 * s],
        ],
        0.032,
        black,
      )
    for (let s of sides) rod([0, 0.31, 0], [0, 0.12, 0.18 * s], 0.046, steel)
  } else if (has(/^gnome|^excon_santa|^excon_snowman/)) {
    const snow = has(/snow/)
    orb(0, 0.31, 0, 0.62, 0.61, 0.55, snow ? ivory : c)
    orb(0, 0.67, 0, 0.42, 0.41, 0.42, snow ? ivory : 0xdea57f)
    eyes(0.69, 0.185, 0.082)
    orb(0, 0.624, 0.214, 0.085, 0.09, 0.13, 0xe58339)
    if (!snow) b(0, 0.48, 0.224, 0.34, 0.36, 0.17, ivory, cone).rotation.x = pi
    b(0, 0.973, 0, 0.5, 0.52, 0.5, snow ? black : red, snow ? drum : cone)
    rim(0, 0.776, 0, 0.54, 0.54, snow ? black : ivory)
    for (let s of sides) orb(0.18 * s, 0.076, 0.13, 0.23, 0.151, 0.31, black)
  } else if (
    has(
      /^(orn_(clown|figure|figurine|dancer|flamenco|girl|modern_01|warrior)|manikin|trophy_(gym|business|bodybuilder)|statue_(classical|mermaid|skunkape)|bk04_statue_soldier|art_sculpture_01|excon_(ivory_saint|gold_male|ceramic_character))/,
    )
  ) {
    const clown = has(/clown/),
      dress = has(/flamenco|girl|classical|saint|figurine_0[23]/),
      raised = has(/gym|dancer|bodybuilder|flamenco|warrior/),
      col = has(/trophy/) ? gold : c
    base()
    orb(0, 0.612, 0, 0.28, 0.36, 0.18, col)
    orb(0, 0.854, 0, 0.2, 0.221, 0.19, clown ? ivory : col)
    if (dress) b(0, 0.345, 0, 0.51, 0.55, 0.43, col, cone)
    for (let s of sides) {
      rod([s * 0.056, 0.5, 0], [s * 0.091, 0.11, s * 0.04], 0.079, col)
      orb(0.09 * s, 0.139, 0.039, 0.091, 0.068, 0.172, trim)
      path(
        [
          [s * 0.091, 0.708, 0],
          [s * 0.235, raised ? 0.79 : 0.55, 0],
          [s * (raised ? 0.3 : 0.19), raised ? 0.975 : 0.44, 0.082],
        ],
        0.07,
        col,
      )
      if (clown) orb(0.19 * s, 0.863, 0, 0.18, 0.103, 0.09, clown ? red : col)
    }
    if (clown) {
      eyes(0.876, 0.091, 0.043)
      orb(0, 0.839, 0.098, 0.066, 0.066, 0.061, red)
      b(0, 1.018, 0, 0.19, 0.206, 0.19, blue, cone)
      for (let y of [0.57, 0.64, 0.71]) orb(0, y, 0.089, 0.049, 0.05, 0.039, gold)
    }
    if (has(/gym/)) {
      rod([-0.48, 0.99, 0.08], [0.48, 0.99, 0.08], 0.03, steel)
      for (let s of sides) rod([s * 0.34, 0.99, 0.08], [s * 0.46, 0.99, 0.08], 0.17, black)
    }
  } else if (has(/billybullseye|^mint_toy_teddy|^toy_teddy|^mint_plushcute/)) {
    const bear = has(/teddy|plush/)
    orb(0, 0.41, 0, 0.47, 0.56, 0.39)
    orb(0, 0.767, 0, 0.56, 0.48, 0.48)
    orb(0, 0.705, 0.207, 0.26, 0.19, 0.123, ivory)
    orb(0, 0.747, 0.268, 0.09, 0.06, 0.043, black)
    eyes(0.834, 0.225, 0.102)
    for (let s of sides) {
      orb(s * 0.22, 0.943, 0, 0.172, 0.18, 0.114)
      orb(0.18 * s, 0.145, 0.116, 0.221, 0.248, 0.264)
      rod([0.16 * s, 0.526, 0], [0.316 * s, 0.29, 0.068], 0.139)
    }
    if (!bear) {
      rim(0, 0.56, 0, 0.46, 0.39, red)
      cyl(0, 0.977, 0, 0.55, 0.067, trim)
      cyl(0, 1.051, 0, 0.31, 0.12, trim)
    }
  } else if (has(/^(trophy_generic_0[2-6]|trophy_joh)/)) {
    base()
    cyl(0, 0.379, 0, 0.072, 0.58, gold)
    cyl(0, 0.181, 0, 0.17, 0.15, wood)
    if (has(/02/))
      around(5, (x, y) =>
        rod([x * 0.09, 0.75 + y * 0.09, 0], [x * 0.37, 0.75 + y * 0.37, 0], 0.21, gold, cone),
      )
    else b(0, 0.764, 0, 0.28, 0.46, 0.28, has(/06/) ? blue : gold, has(/03|06/) ? gem : cup)
  } else if (has(/^excon_(diptych|silverbelt)/)) {
    if (has(/diptych/)) b(0, 0.5, 0, 1, 1, 0.1, wood)
    dial(0.5, 0.116, 0.49)
    around(8, (x, y) => orb(0.31 * x, 0.5 + 0.31 * y, 0.173, 0.064, 0.064, 0.024, gold))
  } else if (has(/^excon_gold_avianplate/)) {
    rim(0, 0.04, 0, 1, 0.83, gold)
    around(16, (x, z) => b(x * 0.45, 0.055, z * 0.37, 0.126, 0.126, 0.122, gold, gem))
    b(0, 0.06, 0.5, 0.34, 0.11, 0.36, gold, gem)
  } else if (has(/^excon_gold_(ceremonialcup|vessel)|^excon_(bell|shipbell|candle_holder)|^art_vase/)) {
    base()
    cyl(0, 0.4, 0, 0.118, 0.62, c)
    let bell = has(/bell/)
    b(0, 0.63, 0, 0.62, 0.66, 0.62, c, cup).rotation.x = bell ? pi : 0
    rim(0, bell ? 0.3 : 0.96, 0, 0.66, 0.66, gold)
    if (bell) loop(0, 1, 0, 0.16, 0.16, gold)
    else cyl(0, 0.955, 0, 0.56, 0.012, wood)
  } else if (has(/^excon_gold_(bar|whistle|sacrificialknife|spoon)|^excon_ivory_pipe/)) {
    if (has(/_bar/)) {
      b(0, 0.14, 0, 1, 0.28, 0.46, gold, soft)
      b(0, 0.281, 0, 0.38, 0.01, 0.2, wood)
      b(0, 0.29, 0, 0.32, 0.01, 0.15, gold)
    } else {
      rod([0, 0, 0], [0.79, 0, 0], 0.085, c)
      if (has(/knife/)) rod([0.46, 0, 0], [1.14, 0, 0], 0.24, gold, cone)
      else if (has(/pipe/)) cyl(0.8, 0.13, 0, 0.29, 0.34, ivory)
      else orb(0.86, 0, 0, 0.36, 0.154, 0.25, gold)
    }
  } else if (has(/^excon_gold_burialglove|statue_hand/)) {
    b(0, 0.34, 0, 0.51, 0.63, 0.18, c, soft)
    for (let i = 0; i < 4; i++) cyl((i - 1.5) * 0.121, 0.746, 0, 0.109, 0.52 - 0.09 * Math.abs(i - 1))
    rod([-0.18, 0.33, 0], [-0.4, 0.62, 0], 0.141)
  } else if (has(/^excon_(fakegrave|outdoor_movie)/)) {
    b(0, 0.45, 0, 0.78, 0.84, 0.14, c, soft)
    b(0, 0.46, 0.076, 0.69, 0.68, 0.014, black)
    b(0, 0.46, 0.086, 0.63, 0.62, 0.013, trim)
    b(0, 0.052, 0, 1, 0.104, 0.39, c)
  } else if (has(/^(excon_hotdog|inflatable_weiner)/)) {
    for (let z of sides) orb(0, 0.18, 0.117 * z, 0.93, 0.24, 0.21, 0xe2a263)
    orb(0, 0.24, 0, 1.09, 0.19, 0.19, red)
    for (let i = -3; i <= 3; i++)
      rod([i * 0.12, 0.333, (-1) ** i * 0.035], [(i + 1) * 0.12, 0.333, -((-1) ** i) * 0.035], 0.026, gold)
  } else if (has(/^camera_(video|shoulder)/)) {
    b(0, 0.65, 0, 0.68, 0.36, 0.43, black, soft)
    rod([0, 0.65, 0.16], [0, 0.65, 0.47], 0.31, black)
    rod([0, 0.65, 0.47], [0, 0.65, 0.48], 0.24, blue)
    b(0, 0.92, 0, 0.46, 0.057, 0.095, steel)
    cyl(-0.18, 0.87, 0, 0.056, 0.116, steel)
    if (has(/shoulder|02/)) around(3, (x, z) => rod([0, 0.51, 0], [x * 0.31, 0, z * 0.31], 0.035, black))
    else b(0, 0.455, 0, 0.43, 0.042, 0.34, steel)
  } else if (has(/^antenna_radio/)) {
    rod([-0.5, 0.28, 0], [0.5, 0.28, 0], 0.028, steel)
    for (let i = 0; i < 8; i++) {
      let r = 0.5 - 0.044 * i
      rod([-0.44 + i * 0.12, 0.28, -r], [-0.44 + i * 0.12, 0.28, r], 0.016, steel)
    }
    cyl(0, 0.15, 0, 0.039, 0.3, black)
  } else if (has(/^phone_stand/)) {
    b(0, 0.05, 0, 0.7, 0.1, 0.63, black, soft)
    b(0, 0.49, 0, 0.62, 0.94, 0.085, c, soft).rotation.x = -0.31
    b(0, 0.17, 0.179, 0.62, 0.072, 0.22, black)
  } else if (has(/^(cat_toy|dog_toy_0[12])/)) {
    orb(0, 0.5, 0, 1, 1, 1)
    for (let s of sides) rim(0, 0.5 + s * 0.19, 0, 0.971, 0.971, ivory)
  } else if (has(/^dog_toy_0[345]/)) {
    rod([-0.47, 0, 0], [0.47, 0, 0], 0.092, c)
    for (let s of sides) {
      if (has(/05/)) orb(s * 0.43, 0, 0, 0.24, 0.21, 0.21, green)
      else rod([s * 0.16, 0, 0], [s * 0.34, 0.157, 0.069], 0.062)
    }
  } else if (has(/^guitar_(stand|bracket)/)) {
    for (let s of sides)
      path(
        [
          [0, 0.09, -0.22],
          [s * 0.32, 0.09, 0.31],
          [s * 0.32, 0.21, 0.33],
        ],
        0.059,
        black,
      )
    if (has(/stand/)) {
      cyl(0, 0.55, -0.22, 0.06, 1, black)
      b(0, 0.99, -0.16, 0.36, 0.055, 0.12, black)
    } else b(0, 0.12, -0.23, 0.53, 0.22, 0.065, black, soft)
  } else if (has(/^basketball_hoop_(03a|01[cdef])|^hoop_toy/)) {
    if (has(/hoop_toy/)) rim(0, 0, 0, 1, 1)
    else {
      if (!has(/01d/)) {
        b(0, 0.71, 0, 1, 0.61, 0.044, ivory)
        b(0, 0.64, 0.026, 0.43, 0.31, 0.012, red)
        b(0, 0.64, 0.034, 0.38, 0.265, 0.012, ivory)
      }
      rim(0, 0.5, 0.247, 0.49, 0.49, red)
      around(10, (x, z) =>
        rod([0.217 * x, 0.5, 0.247 + 0.217 * z], [0.158 * x, 0.15, 0.247 + 0.158 * z], 0.012, ivory),
      )
      rim(0, 0.15, 0.247, 0.34, 0.34, ivory)
    }
  } else if (has(/^chess_/)) {
    b(0, 0.045, 0, 1, 0.09, 1, wood)
    for (let i = 0; i < 8; i++)
      for (let j = 0; j < 8; j++) {
        let x = (i - 3.5) * 0.115,
          z = (j - 3.5) * 0.115
        b(x, 0.094, z, 0.115, 0.01, 0.115, (i + j) % 2 ? ivory : black)
        if ((j < 2 || j > 5) && has(/01a/)) {
          let height = j === 0 || j === 7 ? 0.161 : 0.097
          rod([x, 0.1, z], [x, 0.1 + height, z], 0.077, j < 2 ? black : ivory, cone)
          orb(x, 0.09 + height, z, 0.054, 0.054, 0.054, j < 2 ? black : ivory)
        }
      }
  } else if (has(/^bag_player_arcade|^jukebox/)) {
    b(0, 0.49, 0, 0.83, 0.98, 0.55, c, soft)
    b(0, 0.63, 0.282, 0.69, 0.55, 0.029, black, soft)
    b(0, 0.65, 0.302, 0.56, 0.4, 0.016, blue)
    b(0, 0.29, 0.34, 0.79, 0.097, 0.22, trim)
    for (let s of sides) orb(s * 0.19, 0.37, 0.386, 0.099, 0.095, 0.099, red)
  } else if (has(/^tool_bench_grinder/)) {
    b(0, 0.062, 0, 0.74, 0.125, 0.48, black)
    cyl(0, 0.214, 0, 0.27, 0.26, steel)
    rod([-0.39, 0.36, 0], [0.39, 0.36, 0], 0.29, gold)
    for (let s of sides) rod([s * 0.37, 0.36, 0], [s * 0.52, 0.36, 0], 0.56, black)
  } else if (
    has(
      /^pliers_rack|^mag_rack|^display_magazine|^magazine_rack|^shelf_(magazine|book|com_magazine|trophy)|^mint_garage_shelf|^shelf_(1m|2m|supermarket|display|trolley)|^mint_shelf_(pipes|grocery)/,
    )
  ) {
    let n = has(/pliers|^mag_rack/) ? 1 : has(/trolley/) ? 2 : 4
    for (let s of sides) for (let z of sides) b(s * 0.48, 0.5, z * 0.2, 0.038, 1, 0.038, trim)
    for (let i = 0; i < n; i++) {
      let y = 0.045 + i / n
      b(0, y, 0, 1, 0.043, 0.47, c)
      if (has(/magazine|book|pliers|mag_rack/))
        for (let j = 0; j < 6; j++) {
          let x = (j - 2.5) * 0.15,
            h = (0.67 + (j % 3) * 0.076) / n
          b(x, y + h / 2 + 0.022, 0, 0.131, h, 0.19, colors[j], soft)
          b(x, y + h * 0.7, 0.097, 0.091, 0.042, 0.009, ivory)
        }
      if (has(/trophy/))
        for (let x of [-0.3, 0, 0.3]) {
          cyl(x, y + 0.067, 0, 0.037, 0.116, gold)
          b(x, y + 0.134, 0, 0.136, 0.117, 0.129, gold, cup)
        }
    }
  } else if (has(/^tool_(drawer|cabinet)|^drawer_plastic_0[12]|^trolley_drawers/)) {
    b(0, 0.5, 0, 1, 0.92, 0.54, c, soft)
    for (let i = 0; i < 5; i++) {
      let y = 0.153 + i * 0.173
      b(0, y, 0.272, 0.94, 0.157, 0.042, c)
      b(0, y + 0.048, 0.303, 0.81, 0.023, 0.043, steel)
    }
    b(0, 0.976, 0, 1.02, 0.05, 0.57, black)
  } else if (has(/^workbench_wood|^tool_(bench|table)|^metal_table/)) {
    for (let x of sides) for (let z of sides) b(x * 0.443, 0.46, z * 0.196, 0.078, 0.92, 0.074, trim)
    b(0, 0.96, 0, 1, 0.08, 0.51, c)
    b(0, 0.17, 0, 0.92, 0.051, 0.41, trim)
    if (has(/bench_rb|^tool_bench|04a/)) b(0, 1.29, -0.22, 1, 0.65, 0.052, c)
  } else if (has(/^beach_bbq_01a|^garden_fountain|^water_fountain|^garden_jet_fountain/)) {
    let bbq = has(/bbq/)
    cyl(0, 0.104, 0, 0.54, 0.207)
    cyl(0, 0.421, 0, 0.154, 0.64, trim)
    b(0, 0.716, 0, 1, 0.28, 1, c, cup)
    rim(0, 0.849, 0, 1, 1, steel)
    cyl(0, 0.842, 0, 0.936, 0.018, bbq ? black : blue)
    if (bbq)
      for (let i = -3; i <= 3; i++) b(0, 0.87, i * 0.114, 0.92 - Math.abs(i) * 0.092, 0.021, 0.02, steel)
    else cyl(0, 0.957, 0, 0.117, 0.23, steel)
  } else if (has(/^paddlingpool|^inflatable_(dinghy|floatie|lilo)/)) {
    b(0, 0.031, 0, 1, 0.061, 0.78, c, drum)
    for (let i = 0; i < 3; i++) rim(0, 0.07 + i * 0.092, 0, 1, 0.78, i === 1 ? trim : c)
  } else if (has(/^fence_wood_13c|^mint_wallart_waves/)) {
    for (let i = 0; i < 5; i++)
      b(0, 0.1 + i * 0.2, 0, 1, 0.147, 0.093, i % 2 ? c : trim).rotation.z = has(/waves/) ? 0.24 : 0
  } else return false
  for (const part of pieces) {
    part.position.applyAxisAngle(up, pi / 2)
    part.rotateOnWorldAxis(up, pi / 2)
  }
  return true
}
