import * as T from 'three'
import { assembly } from './railings.js'
import { neon } from './neon.js'
const wheel = new T.TorusGeometry(0.408, 0.092, 8, 26),
  sphere = new T.SphereGeometry(0.5, 14, 10),
  tube = new T.CylinderGeometry(0.5, 0.5, 1, 16),
  taper = new T.CylinderGeometry(0.03, 0.5, 1, 16)
const white = 0xe1ded3,
  black = 0x282b31,
  metal = 0x828c95,
  wood = 0x935f3c,
  red = 0xb84332,
  blue = 0x2c7397,
  green = 0x688459,
  gold = 0xdca646,
  glass = 0x84bec9
const sides = [-1, 1],
  pi = Math.PI
const xrot = (a) => new T.Quaternion().setFromAxisAngle(new T.Vector3(1, 0, 0), a)
const yrot = (a) => new T.Quaternion().setFromAxisAngle(new T.Vector3(0, 1, 0), a)
export function furnishing(o, add, w, d, h, c, trim) {
  const id = o.m.replace(/^prop_am_/, ''),
    has = (re) => re.test(id)
  const sideways = has(/fairylight_02|sign_pizza|wetsuit_rack/) && d > w * 1.5
  const {
    part: b,
    beam,
    along,
    finish,
  } = assembly((...args) => {
    const m = add(...args)
    if (sideways) m.rotation.y = pi / 2
  })
  const ball = (x, y, z, a, e, f, col = c) => b(x, y, z, a, e, f, col, sphere)
  const cylinder = (x, y, z, a, e, col = c) => b(x, y, z, a, e, a, col, tube)
  const ring = (x, y, z, a, e, col = black, rot) => b(x, y, z, a, e, Math.min(a, e), col, wheel, rot)
  const arc = (n, fn) => {
    for (let i = 0; i < n; i++) fn(Math.sin((2 * pi * i) / n), Math.cos((2 * pi * i) / n), i)
  }
  const legs = (height = 0.9, width = 0.91, depth = 0.79, col = black) => {
    for (let s of sides)
      for (let t of sides) b(width * 0.5 * s, height * 0.5, depth * 0.5 * t, 0.045, height, 0.045, col)
  }
  const base = (y = 0.03, col = c) => b(0, y, 0, 1, 0.06, 0.88, col)
  const path = (points, r, col) => points.slice(1).forEach((p, i) => beam(points[i], p, r, col, true))
  if (has(/^sign_neon/)) {
    neon(id, { b, beam, path, ball })
  } else if (has(/^mint_bin|^bin_int/)) {
    if (has(/01a|05a/)) {
      cylinder(0, 0.46, 0, 0.9, 0.91)
      cylinder(0, 0.92, 0, 1, 0.096, trim)
      cylinder(0, 0.976, 0, 0.74, 0.014, black)
      cylinder(0, 0.05, 0, 0.97, 0.1, metal)
    } else {
      b(0, 0.44, 0, 0.89, 0.87, 0.83, c)
      base(0.056, black)
      b(0, 0.9, 0, 1, 0.08, 0.92, trim)
      b(0, 0.944, 0, 0.77, 0.02, 0.67, black)
      if (has(/mint/)) for (let s of sides) ball(0.421 * s, 0.08, 0, 0.12, 0.16, 0.16, black)
    }
  } else if (has(/^(beachball_box|box_|case_makeup|rat_box|bil_wheel)/)) {
    const tall = has(/fabric/),
      lid = has(/painted|step|rat_|makeup/)
    base()
    for (let s of sides) {
      b(0.48 * s, 0.35, 0, 0.04, 0.7, 0.88, c)
      b(0, 0.35, s * 0.424, 1, 0.7, 0.039, c)
    }
    if (lid) {
      b(0, 0.74, 0, 1.04, 0.1, 0.92, trim)
      b(0, 0.702, 0.463, 0.15, 0.17, 0.035, metal)
    }
    if (has(/makeup/))
      for (let s of sides) {
        b(0.63 * s, 0.91, 0, 0.48, 0.08, 0.76, black)
        b(0.83 * s, 1, 0, 0.038, 0.22, 0.73, metal)
      }
    if (has(/dvd/))
      along(6, (t, i) => b(t * 0.84 - 0.42, 0.5, 0, 0.102, 0.91, 0.69, [black, white, red, metal][i % 4]))
    if (has(/beachball/))
      arc(6, (x, z, i) => ball(x * 0.13, 0.76, z * 0.13, 0.44, 0.45, 0.44, [blue, gold, red][i % 3]))
    if (tall) for (let x of [-0.23, 0, 0.23]) b(x, 0.69, 0, 0.17, 0.9, 0.162, black)
    if (has(/wheel/)) ring(0, 0.38, 0.449, 0.32, 0.34, black)
  } else if (has(/mint_rug_hide|deer_skin/)) {
    const flat = has(/rug/),
      shade = has(/01b/) ? wood : c
    // Shallow overlapping lobes form a hide silhouette with splayed ends.
    ball(0, 0, 0, 0.67, flat ? 0.025 : 0.87, flat ? 0.87 : 0.025, shade)
    for (let s of sides)
      for (let t of sides)
        ball(
          0.343 * s,
          flat ? 0 : 0.355 * t,
          flat ? 0.355 * t : 0,
          0.27,
          flat ? 0.018 : 0.54,
          flat ? 0.54 : 0.018,
          shade,
        )
    for (let i = 0; i < 5; i++)
      ball(
        0.18 * Math.cos(i * 2.4),
        flat ? 0.011 : 0.12 * (i - 2),
        flat ? 0.12 * (i - 2) : 0.011,
        0.19,
        flat ? 0.006 : 0.134,
        flat ? 0.134 : 0.006,
        trim,
      )
  } else if (has(/radio_controls|printer/)) {
    if (has(/3d_printer/)) {
      legs(1)
      base()
      base(0.98)
      b(0, 0.55, -0.41, 1, 0.9, 0.04, black)
      b(0, 0.26, 0, 0.87, 0.05, 0.78, metal)
      b(0, 0.72, 0, 0.93, 0.052, 0.044, metal)
      b(0.086, 0.63, 0, 0.16, 0.18, 0.16, black)
    } else {
      b(0, 0.5, 0, 1, 1, 0.84, c)
      b(0, 0.67, 0.44, 0.91, 0.46, 0.05, black)
      if (has(/radio/))
        along(6, (t) => beam([t * 0.82 - 0.41, 0.21, 0.4], [t * 0.82 - 0.41, 0.21, 0.55], 0.083, metal, true))
      else {
        b(0, 0.51, 0.54, 0.76, 0.033, 0.41, white)
        b(0, 0.21, 0.43, 0.87, 0.25, 0.034, trim)
        b(0, 1.04, 0, 1, 0.08, 0.89, black)
      }
    }
  } else if (has(/^gym_mat/)) {
    base(0.031, white)
    for (let s of sides) b(0.48 * s, 0.069, 0, 0.024, 0.024, 0.88, metal)
  } else if (has(/gym_rack_power|basketball_rack/)) {
    if (has(/basketball/)) {
      for (let s of sides) {
        b(s * 0.324, 0.5, -0.32, 0.032, 1, 0.041, metal)
        b(s * 0.324, 0.024, 0, 0.061, 0.048, 0.91, black)
      }
      along(3, (t) => {
        b(0, t * 0.285 + 0.08, -0.32, 0.677, 0.027, 0.034, metal)
        ring(0, t * 0.285 + 0.08, 0, 0.653, 0.644, black, xrot(pi / 2))
      })
      return finish()
    }
    legs(1, 0.91, 0.83, c)
    for (let s of sides) {
      b(0.455 * s, 0.024, 0, 0.07, 0.048, 1, black)
      b(0.455 * s, 0.958, 0, 0.055, 0.051, 0.87, c)
      along(8, (t) => b(0.455 * s, 0.17 + t * 0.7, 0.445, 0.017, 0.017, 0.009, black))
    }
    b(0, 0.96, -0.413, 0.94, 0.048, 0.054, c)
    b(0, 0.947, 0.414, 0.94, 0.045, 0.054, black)
    for (let s of sides) b(0.455 * s, 0.414, 0, 0.046, 0.043, 0.85, metal)
  } else if (has(/gym_treadmill/)) {
    b(0, 0.098, 0, 1, 0.173, 1, c)
    b(0, 0.19, 0, 0.81, 0.021, 0.95, black)
    for (let x of sides) {
      path(
        [
          [x * 0.46, 0.11, -0.17],
          [x * 0.46, 0.82, -0.39],
          [x * 0.46, 0.82, 0.076],
        ],
        0.056,
        metal,
      )
      b(x * 0.45, 0.2, 0, 0.042, 0.03, 0.96, metal)
    }
    b(0, 0.896, -0.38, 0.99, 0.22, 0.18, black, undefined, xrot(-0.36))
    b(0, 0.917, -0.274, 0.46, 0.109, 0.02, blue, undefined, xrot(-0.36))
  } else if (has(/^exercise_bike/)) {
    for (let z of sides) b(0, 0.038, 0.36 * z, 0.57, 0.065, 0.065, black)
    ring(0, 0.264, 0.197, 0.44, 0.44, black, yrot(pi / 2))
    path(
      [
        [0, 0.046, -0.36],
        [0, 0.5, -0.153],
        [0, 0.17, 0.22],
        [0, 0.046, 0.36],
      ],
      0.064,
      metal,
    )
    beam([0, 0.2, 0.19], [0, 0.923, 0.39], 0.05, metal)
    b(0, 0.92, 0.39, 0.55, 0.056, 0.062, black)
    b(0, 0.612, -0.184, 0.315, 0.074, 0.231, black)
    beam([0, 0.467, -0.145], [0, 0.61, -0.184], 0.047, metal)
    for (let s of sides) b(0.13 * s, 0.25 + s * 0.086, 0.04, 0.156, 0.041, 0.086, black)
  } else if (has(/weight_rack|poolcue_shelf|pool_rack/)) {
    for (let s of sides) beam([s * 0.46, 0, 0.31], [s * 0.46, 1, has(/weight/) ? -0.28 : 0.31], 0.063, c)
    const n = has(/weight/) ? 2 : 1
    along(n, (t) => b(0, 0.062 + 0.91 * t, 0.31 - (has(/weight/) ? 0.59 * t : 0), 1, 0.062, 0.4, trim))
    if (has(/cue/)) along(7, (t) => cylinder(t * 0.77 - 0.385, 0.5, 0.3, 0.031, 0.93, wood))
  } else if (has(/bench/)) {
    if (has(/ffl|piano/)) {
      legs(0.48, 0.88, 0.7, c)
      b(0, 0.54, 0, 1, 0.139, 0.87, c)
      if (has(/ffl/)) for (let y of [0.779, 0.992]) b(0, y, -0.377, 1, 0.196, 0.111, wood)
    } else {
      const incline = has(/incline|upright/),
        rack = has(/incline|weight_bench_0[12]a/)
      for (let s of sides) {
        b(0, 0.039, s * 0.414, 0.67, 0.078, 0.072, black)
        b(0, 0.161, s * 0.414, 0.072, 0.25, 0.073, metal)
      }
      b(0, 0.244, 0, 0.089, 0.071, 0.91, metal)
      b(0, 0.323, 0.313, 0.37, 0.082, 0.315, black)
      b(
        0,
        incline ? 0.596 : 0.323,
        -0.146,
        0.37,
        0.084,
        incline ? 0.815 : 0.59,
        black,
        undefined,
        xrot(incline ? 0.754 : 0),
      )
      if (rack)
        for (let x of sides) {
          b(x * 0.393, 0.48, -0.33, 0.052, 0.96, 0.062, metal)
          b(x * 0.393, 0.035, -0.16, 0.137, 0.068, 0.67, black)
          b(x * 0.393, 0.817, -0.256, 0.068, 0.043, 0.127, black)
        }
    }
  } else if (has(/table_checkers|pool_table_top|table_tennis/)) {
    const check = has(/checkers/),
      pool = has(/pool_table/)
    if (!pool) legs(0.824, 0.86, 0.92, metal)
    b(0, 0.875, 0, 1, 0.092, 1, check ? green : pool ? blue : 0x4d826c)
    if (check) {
      for (let i = 0; i < 8; i++)
        for (let j = 0; j < 8; j++)
          b((i - 3.5) * 0.11, 0.925, (j - 3.5) * 0.11, 0.11, 0.012, 0.11, (i + j) % 2 ? white : black)
      for (let s of sides) {
        b(0, 0.48, 0.76 * s, 0.83, 0.08, 0.263, green)
        b(0, 0.26, 0.76 * s, 0.099, 0.52, 0.1, metal)
      }
    } else {
      for (let s of sides) b(0.48 * s, 0.926, 0, 0.019, 0.014, 1, white)
      if (!pool) {
        b(0, 1.034, 0, 1.03, 0.2, 0.012, black)
        b(0, 1.143, 0, 1.04, 0.021, 0.021, white)
        b(0, 0.925, 0, 0.016, 0.012, 1, white)
      }
    }
  } else if (has(/^bowling/)) {
    base()
    for (let s of sides) {
      b(0.48 * s, 0.26, 0, 0.044, 0.5, 0.87, wood)
      b(0, 0.26, 0.42 * s, 1, 0.49, 0.04, wood)
    }
    for (let i = 0; i < 3; i++)
      for (let s of sides) {
        const x = (i - 1) * 0.3,
          z = 0.21 * s
        if (has(/pin/)) {
          ball(x, 0.495, z, 0.256, 0.66, 0.22, white)
          cylinder(x, 0.812, z, 0.111, 0.22, red)
          ball(x, 0.947, z, 0.162, 0.193, 0.162, white)
        } else ball(x, 0.49, z, 0.33, 0.44, 0.36, [blue, black, red][i])
      }
  } else if (has(/surfboard/)) {
    const ceiling = has(/ceiling/),
      n = has(/wall_01b/) ? 4 : 1
    for (let i = 0; i < n; i++) {
      const y = i * 0.28
      ball(0, y, 0, 1, ceiling ? 0.063 : 0.207, ceiling ? 0.32 : 0.062, c)
      b(0, y + (ceiling ? 0.03 : 0), ceiling ? 0 : 0.03, 0.89, 0.016, 0.014, trim)
    }
    if (ceiling) for (let x of sides) beam([x * 0.29, 0, 0], [x * 0.29, 0.44, 0], 0.016, black)
  } else if (has(/^drum/)) {
    const kit = has(/kit/)
    function drum(x, y, z, r, height, rot = 0) {
      const offset = (sign) => [
        x,
        y + ((sign * height) / 2) * Math.cos(rot),
        z + ((sign * height) / 2) * Math.sin(rot),
      ]
      b(x, y, z, r, height, r, c, tube, xrot(rot))
      for (let s of sides) {
        b(...offset(s), r * 1.034, 0.03, r * 1.034, metal, tube, xrot(rot))
        b(...offset(s), r * 0.87, 0.036, r * 0.87, white, tube, xrot(rot))
      }
    }
    if (kit) {
      drum(0, 0.274, 0.2, 0.541, 0.346, pi / 2)
      for (let s of sides) {
        drum(0.174 * s, 0.669, 0.1, 0.301, 0.218, 0.34)
        drum(0.433 * s, 0.382, -0.05, 0.329, 0.33)
        cylinder(0.53 * s, 0.453, 0, 0.019, 0.906, metal)
        ball(0.53 * s, 0.932, 0, 0.426, 0.044, 0.43, gold)
        for (let x of sides) beam([0.53 * s, 0.18, 0], [0.53 * s + 0.133 * x, 0, 0.131 * x], 0.018, metal)
      }
    } else if (has(/conga/)) {
      drum(0, 0.5, 0, 0.43, 0.94)
      arc(8, (x, z) => cylinder(0.216 * x, 0.81, 0.216 * z, 0.019, 0.25, metal))
    } else drum(0, 0.36, 0, 0.71, 0.52, pi / 2)
  } else if (has(/guitar/)) {
    if (has(/case/)) {
      ball(0, 0.1, 0.267, 0.52, 0.21, 0.55, black)
      ball(0, 0.1, 0.032, 0.426, 0.21, 0.344, black)
      b(0, 0.103, -0.237, 0.216, 0.2, 0.62, black)
      for (let z of [-0.28, -0.1]) b(0.113, 0.12, z, 0.025, 0.067, 0.052, gold)
    } else {
      ball(-0.279, 0.36, 0, 0.421, 0.54, 0.131, c)
      ball(-0.105, 0.406, 0, 0.278, 0.4, 0.126, c)
      beam([-0.18, 0.39, 0], [0.536, 0.65, 0], 0.089, wood)
      for (let s of sides) beam([-0.19, 0.39, 0.056], [0.52, 0.65 + s * 0.026, 0.056], 0.006, white)
      ball(-0.19, 0.397, 0.063, 0.136, 0.132, 0.02, black)
    }
  } else if (has(/^piano_/)) {
    for (let [x, z] of [
      [-0.394, 0.39],
      [0.394, 0.39],
      [0, -0.374],
    ])
      b(x, 0.235, z, 0.054, 0.47, 0.056, black)
    b(0, 0.496, 0.136, 1, 0.177, 0.657, black)
    ball(0, 0.5, -0.217, 0.946, 0.164, 0.59, black)
    b(0, 0.556, 0.473, 1, 0.073, 0.216, black)
    along(28, (t, i) => {
      let x = (t - 0.5) * 0.924
      b(x, 0.602, 0.491, 0.03, 0.032, 0.163, white)
      if (i % 7 !== 2 && i % 7 !== 6 && i < 28) b(x + 0.016, 0.627, 0.462, 0.017, 0.027, 0.102, black)
    })
    b(0, 0.824, 0, 1, 0.048, 0.834, black, undefined, xrot(-0.526))
    beam([0.38, 0.557, 0.28], [0.38, 1.013, 0.36], 0.021, gold)
  } else if (has(/studio_sound_panel/)) {
    b(0, 0.5, 0, 0.66, 1, 0.074, c)
    along(9, (t) => b(t * 0.61 - 0.305, 0.5, 0.051, 0.041, 0.99, 0.06, black))
  } else if (has(/garden_flower|ornament_(windmill|insect|seahorse|mushroom)|palm_frond/)) {
    if (has(/palm/))
      arc(10, (x, z) => beam([0, 0.28, 0], [x * 0.51, 0, z * 0.51], 0.155, green, false, 0.039))
    else if (has(/mushroom/)) {
      cylinder(0, 0.35, 0, 0.252, 0.663, wood)
      ball(0, 0.694, 0, 0.81, 0.55, 0.81, c)
      arc(7, (x, z) => ball(x * 0.295, 0.867, z * 0.295, 0.101, 0.085, 0.102, white))
    } else if (has(/seahorse/)) {
      path(
        [
          [0.24, 0.84, 0],
          [0, 0.93, 0],
          [-0.125, 0.73, 0],
          [0.046, 0.46, 0],
          [-0.064, 0.19, 0],
        ],
        0.102,
        c,
      )
      ring(-0.04, 0.123, 0, 0.24, 0.236, c)
      ball(0.036, 0.883, 0, 0.251, 0.189, 0.14)
    } else {
      cylinder(0, 0.389, 0, 0.024, 0.778, metal)
      arc(has(/insect/) ? 4 : 8, (x, y, i) => {
        const col = i % 2 ? trim : c
        beam([0, 0.772, 0], [x * 0.286, 0.772 + y * 0.286, 0.021], 0.05, col)
        ball(x * 0.219, 0.772 + y * 0.219, 0, 0.13, 0.126, 0.056, col)
      })
      ball(0, 0.772, 0.048, 0.149, 0.149, 0.057, gold)
    }
  } else if (has(/^dog_bed|bed_animal/)) {
    ball(0, 0.125, 0, 1, 0.217, 0.79, c)
    ring(0, 0.235, 0, 1, 0.8, trim, xrot(pi / 2))
    ball(0, 0.216, 0, 0.716, 0.123, 0.544, white)
  } else if (has(/^rack_(metal|wood|plastic)/)) {
    legs(1, 0.94, 0.814, c)
    const levels = has(/snake/) ? 5 : 3
    along(levels, (t) => base(t, c))
    if (has(/snake/))
      for (let i = 0; i < levels; i++) {
        b(0, (i + 0.5) / levels, 0, 0.94, 0.17, 0.8, black)
        b(0, (i + 0.5) / levels, 0.415, 0.83, 0.132, 0.032, glass)
        b(0.31, (i + 0.5) / levels, 0.44, 0.09, 0.019, 0.03, metal)
      }
    else
      for (let s of sides) {
        along(12, (t) => b(t * 0.93 - 0.465, 0.5, s * 0.41, 0.012, 0.99, 0.013, metal))
        along(8, (t) => b(s * 0.47, 0.5, t * 0.8 - 0.4, 0.013, 0.99, 0.013, metal))
      }
  } else if (has(/tyre|tyres|oildrum|outboard_rack/)) {
    const tall = has(/shelf_tyres|chepalle/),
      drums = has(/oildrum/),
      motor = has(/outboard/),
      n = tall ? 2 : 1
    legs(tall ? 1 : 0.37, 0.976, 0.671, metal)
    for (let j = 0; j < n; j++) {
      const y = j * 0.5 + 0.12
      for (let z of sides) b(0, y, z * 0.269, 1.02, 0.043, 0.048, c)
      along(drums ? 1 : 3, (t, i) => {
        const x = (t - 0.5) * (drums ? 0.46 : 0.721)
        if (drums) {
          cylinder(x, 0.55, 0, 0.424, 0.7, black)
          for (let dy of [0.241, 0.51, 0.836]) cylinder(x, dy, 0, 0.442, 0.035, metal)
        } else if (motor) {
          b(x, 0.45, 0, 0.063, 0.698, 0.092, metal)
          b(x, 0.8, 0, 0.197, 0.26, 0.314, i % 2 ? black : c)
          ball(x, 0.076, 0.031, 0.167, 0.081, 0.283, black)
        } else {
          const r = tall ? 0.384 : 0.62
          for (let dx of [-0.04, 0, 0.04])
            ring(x + dx, y + r * 0.41, 0, r, r, has(/rim/) ? metal : black, yrot(pi / 2))
        }
      })
    }
    if (has(/chepalle/)) b(0, 0.972, 0, 1, 0.128, 0.716, green)
  } else if (
    has(/shelf_clothes|drying_rack|rod_rack|flipflop_rack|shelf_pegboard|postcard_rack|wetsuit_rack/)
  ) {
    if (has(/drying/)) {
      for (let s of sides)
        for (let t of sides) beam([0.312 * s, 0, 0.409 * t], [0.312 * s, 0.813, -0.409 * t], 0.029, metal)
      along(9, (t) => b(0.624 * t - 0.312, 0.812, 0, 0.017, 0.019, 1.37, metal))
      for (let z of sides) b(0, 0.812, z * 0.681, 0.665, 0.032, 0.032, metal)
    } else if (has(/postcard|flipflop/)) {
      base(0, black)
      cylinder(0, 0.5, 0, 0.061, 1, metal)
      for (let i = 0; i < 6; i++)
        for (let s of sides) {
          b(0, 0.093 + i * 0.16, 0.162 * s, 0.37, 0.123, 0.024, i % 2 ? c : trim)
          b(0, 0.054 + i * 0.16, 0.187 * s, 0.414, 0.018, 0.041, black)
        }
    } else {
      legs(1, 0.938, 0.42, metal)
      for (let y of [0.052, 0.988]) b(0, y, 0, 1, 0.041, 0.47, wood)
      if (has(/pegboard|rod_rack/)) {
        if (has(/pegboard/)) {
          b(0, 0.5, -0.195, 0.94, 0.944, 0.035, c)
          along(5, (t) =>
            along(9, (u) => b(u * 0.81 - 0.405, 0.19 + t * 0.13, -0.171, 0.017, 0.017, 0.013, black)),
          )
        }
        along(has(/rod_rack/) ? 1 : 5, (t) => b(0, 0.112 + t * 0.81, 0.01, 1, 0.024, 0.48, metal))
      } else
        for (let i = 0; i < 5; i++) {
          let x = (i - 2) * 0.158
          ring(x, 0.933, 0, 0.069, 0.073, metal, yrot(pi / 2))
          b(x, 0.684, 0, 0.111, 0.403, 0.35, i % 2 ? black : c)
          for (let s of sides) beam([x, 0.514, s * 0.067], [x, 0.097, s * 0.085], 0.132, black)
        }
    }
  } else if (has(/fairylight/)) {
    const hanging = has(/_02/),
      n = Math.max(5, Math.round(Math.max(w, d) / 0.18))
    b(0, 1, 0, 1, 0.033, 0.027, black)
    along(n, (t, i) => {
      const x = t - 0.5,
        len = hanging ? 0.56 + 0.36 * Math.cos(2 * i) ** 2 : 0.19
      b(x, 1 - len / 2, 0, 0.005, len, 0.016, black)
      for (let j = 1; j <= (hanging ? 4 : 1); j++)
        ball(
          x,
          1 - (len * j) / (hanging ? 4 : 1),
          0,
          0.029,
          hanging ? 0.058 : 0.126,
          0.05,
          [gold, white, 0xffc778][i % 3],
        )
    })
  } else if (has(/^excon_raft|^excon_sleigh|^excon_coffin/)) {
    if (has(/raft/)) {
      along(8, (t) => b(t - 0.5, 0.063, 0, 0.108, 0.09, 0.96, wood))
      cylinder(0, 0.55, 0, 0.038, 1, wood)
      b(0.105, 0.69, 0, 0.48, 0.458, 0.032, white)
    } else if (has(/sleigh/)) {
      for (let s of sides)
        path(
          [
            [0.397 * s, 0.048, -0.45],
            [0.397 * s, 0.048, 0.41],
            [0.397 * s, 0.132, 0.55],
            [0.397 * s, 0.28, 0.486],
          ],
          0.044,
          gold,
        )
      base(0.21, red)
      b(0, 0.45, -0.364, 0.921, 0.56, 0.08, red)
      b(0, 0.35, 0, 0.81, 0.23, 0.44, green)
      for (let x of sides) {
        b(0.43 * x, 0.34, 0, 0.067, 0.299, 0.836, red)
        b(0.43 * x, 0.493, 0, 0.075, 0.032, 0.848, gold)
      }
    } else {
      b(0, 0.167, 0, 0.66, 0.33, 1, black)
      b(0, 0.341, 0, 0.684, 0.029, 1.016, gold)
      b(0, 0.397, 0, 0.67, 0.091, 1, wood)
      b(0, 0.448, 0, 0.054, 0.019, 0.496, gold)
      b(0, 0.448, 0.094, 0.293, 0.021, 0.054, gold)
    }
  } else if (has(/^excon_.*(peach|apple|orange)sign/)) {
    const fruit = has(/orange/) ? 0xd97823 : has(/apple/) ? 0xb9392a : 0xed9369
    ball(0, 0.52, 0, 0.886, 0.81, 0.858, fruit)
    beam([0, 0.86, 0], [0.038, 1.04, 0], 0.054, wood)
    ball(0.13, 0.964, 0, 0.266, 0.067, 0.117, green)
    if (!has(/giant|big/)) {
      cylinder(0, 0.052, 0, 0.59, 0.105, black)
      cylinder(0, 0.147, 0, 0.124, 0.17, metal)
    }
  } else if (has(/^excon_sign/)) {
    if (has(/pizza/)) {
      b(0, 0.54, 0, 0.98, 0.91, 0.166, gold, taper, xrot(pi))
      ball(0, 0.964, 0, 1, 0.129, 0.182, wood)
      for (let i = 0; i < 4; i++) ball(0.124 * (-1) ** i, 0.453 + 0.128 * i, 0.054, 0.156, 0.135, 0.06, red)
    } else if (has(/shrimp/)) {
      for (let i = 0; i < 9; i++)
        ball(
          0.26 * Math.sin(0.49 * i),
          0.54 + 0.35 * Math.cos(0.49 * i),
          0,
          0.31 - i * 0.014,
          0.247,
          0.231,
          i % 2 ? red : 0xf9a98b,
        )
      ball(0.04, 0.89, 0.099, 0.042, 0.042, 0.041, black)
    } else {
      b(0, 0.304, 0, 0.546, 0.604, 0.546, gold, taper, xrot(pi))
      for (let i = 0; i < 3; i++)
        ball(0, 0.613 + i * 0.117, 0, 0.593 - i * 0.091, 0.23, 0.593 - i * 0.091, white)
    }
  } else if (has(/excon_beercan/)) {
    cylinder(0, 0.5, 0, 0.69, 0.933, white)
    for (let y of [0.032, 0.968]) cylinder(0, y, 0, 0.686, 0.061, metal)
    for (let y of [0.16, 0.812]) cylinder(0, y, 0, 0.698, 0.073, red)
  } else if (has(/oversizedtire/)) {
    for (let i = -3; i <= 3; i++) ring(0, 0.5, 0.054 * i, 1, 1, black)
    arc(32, (x, y) => b(x * 0.479, 0.5 + y * 0.479, 0, 0.061, 0.06, 0.41, 0x38393a))
  } else if (has(/^inflatable_|beach_lg_float|boat_covered/)) {
    if (has(/pelican|turtle|beer/)) {
      const col = has(/turtle/) ? green : gold
      for (let y of [0.13, 0.231]) ring(0, y, 0, 1, 0.88, col, xrot(pi / 2))
      if (has(/beer/))
        for (let x of sides) {
          cylinder(x * 0.157, 0.43, 0, 0.198, 0.59, wood)
          cylinder(x * 0.157, 0.799, 0, 0.09, 0.228, wood)
          cylinder(x * 0.157, 0.916, 0, 0.1, 0.026, gold)
        }
      else {
        const bird = has(/pelican/)
        ball(0, bird ? 0.485 : 0.28, 0.396, 0.23, bird ? 0.67 : 0.29, 0.233, col)
        if (bird) ball(0, 0.701, 0.55, 0.222, 0.136, 0.38, 0xec8c2d)
        for (let x of sides) {
          ball(x * 0.061, bird ? 0.744 : 0.34, 0.492, 0.039, 0.044, 0.039, black)
          ball(x * 0.434, 0.2, 0, 0.33, 0.111, 0.32, col)
        }
      }
    } else if (has(/kayak/)) {
      const long = d > w
      ball(0, 0.191, 0, long ? 0.45 : 1, 0.35, long ? 1 : 0.45, c)
      ball(0, 0.282, 0, long ? 0.32 : 0.8, 0.216, long ? 0.8 : 0.32, trim)
    } else {
      ball(0, 0.48, 0, 0.34, 0.944, 0.215, red)
      ring(0, 0.939, 0, 0.144, 0.164, black)
    }
  } else if (has(/gator|aligator/)) {
    if (has(/warning/)) {
      cylinder(0, 0.454, 0, 0.048, 0.908, metal)
      b(0, 0.79, 0, 0.754, 0.454, 0.067, white)
      b(0, 0.917, 0.038, 0.728, 0.128, 0.021, red)
      for (let y of [0.627, 0.684, 0.741]) b(0, y, 0.041, 0.6, 0.021, 0.018, black)
    } else {
      ball(0, 0.441, 0, 0.484, 0.72, 0.266, green)
      ball(0, 0.779, 0.126, 0.439, 0.249, 0.564, green)
      for (let x of sides) {
        ball(x * 0.123, 0.891, 0.223, 0.091, 0.093, 0.073, black)
        beam([0.15 * x, 0.558, 0], [0.36 * x, 0.369, 0], 0.084, green)
        ball(0.168 * x, 0.074, 0.07, 0.221, 0.149, 0.314, green)
      }
    }
  } else if (has(/gaspump|gas_prices/)) {
    for (let x of sides) b(0.344 * x, 0.458, 0, 0.079, 0.91, 0.109, black)
    b(0, 0.678, 0, 0.765, 0.53, 0.156, c)
    b(0, 0.978, 0, 0.86, 0.102, 0.21, red)
    if (has(/pump/)) {
      b(0, 0.224, 0, 0.706, 0.438, 0.47, black)
      ball(0, 0.645, 0.089, 0.47, 0.366, 0.035, white)
    } else for (let i = 0; i < 3; i++) b(0, 0.536 + i * 0.119, 0.09, 0.67, 0.076, 0.026, white)
  } else return false
  return finish()
}
