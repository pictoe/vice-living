import * as T from 'three'
// Shared profiles keep repeated props cheap. Each assembly is normalized once by shape().
const steel = 0xa6acaf,
  coal = 0x27282a,
  white = 0xf4eee1,
  glass = 0x84bec9,
  edge = 0xb3c9cd,
  wood = 0x996341,
  red = 0xbd3930,
  green = 0x758a39,
  gold = 0xd99f4e,
  blue = 0x38527a
const sides = [-1, 1],
  pi = Math.PI
const drum = new T.CylinderGeometry(0.5, 0.5, 1, 24)
const flare = new T.CylinderGeometry(0.5, 0.345, 1, 24)
const cone = new T.CylinderGeometry(0.061, 0.5, 1, 16)
const loop = new T.TorusGeometry(0.45, 0.05, 8, 28)
const arch = new T.TorusGeometry(0.444, 0.056, 8, 24, pi)
const blade = new T.TorusGeometry(0.434, 0.119, 8, 24, pi)
const profiles = new Map()
function lathe(s) {
  if (!profiles.has(s))
    profiles.set(
      s,
      new T.LatheGeometry(
        s.split(' ').map((v) => new T.Vector2(...v.split(',').map(Number))),
        28,
      ),
    )
  return profiles.get(s)
}
const pan = lathe('0,0 .35,0 .413,.095 .5,.98 .47,1 .39,.2 0,.2')
const pot = lathe('0,0 .425,0 .483,.08 .5,1 .465,1 .45,.11 0,.11')
const dish = lathe('0,0 .276,0 .35,.15 .5,.914 .485,1 .31,.326 0,.326')
const mug = lathe('0,0 .432,0 .49,.076 .5,1 .448,1 .44,.099 0,.099')
const glassCup = lathe('0,0 .366,0 .404,.056 .5,1 .464,1 .366,.103 0,.103')
const round = lathe('0,0 .274,0 .411,.176 .492,.49 .5,.687 .414,1 .378,1 .459,.627 .43,.368 .318,.157 0,.075')
const wine = lathe('0,0 .441,0 .5,.044 .5,.626 .48,.664 .217,.726 .178,.766 .178,1 0,1')
const beer = lathe('0,0 .437,0 .5,.053 .5,.55 .475,.61 .333,.719 .203,.833 .171,1 0,1')
const jug = lathe('0,0 .374,0 .49,.17 .5,.363 .442,.653 .318,.781 .318,1 0,1')
const colors = [red, gold, green, blue, wood, white]
export function kitchen(o, b, soft, ball, c, t, w, l, h) {
  const m = o.m,
    k = o.k,
    has = (re) => re.test(m)
  const post = (x, y, z, r, height, color = steel) => b(x, y, z, r, height, r, color, drum)
  const rod = (x, y, z, r, len, color = steel) => (post(x, y, z, r, len, color).rotation.z = pi / 2)
  const face = (x, y, z, r, len, color = steel) => (post(x, y, z, r, len, color).rotation.x = pi / 2)
  const rim = (x, y, z, r, thick, color) => (b(x, y, z, r, r, thick, color, loop).rotation.x = pi / 2)
  const around = (n, fn) => {
    for (let i = 0; i < n; i++) {
      const a = (i * 2 * pi) / n
      fn(Math.sin(a), Math.cos(a), i, a)
    }
  }
  function label(x, y, z, a, e, paper, ink) {
    b(x, y, z, a, e, 0.014, paper, soft)
    for (const [dy, len] of [
      [0.19, 0.712],
      [-0.058, 0.521],
      [-0.209, 0.399],
    ])
      b(x, y + dy * e, z + 0.009, a * len, e * (dy > 0 ? 0.134 : 0.056), 0.009, ink)
  }
  function tray(x, y, z, a, e, f, color) {
    b(x, y, z, a, e * 0.123, f, color)
    for (const s of sides) {
      b(x + s * a * 0.475, y + e * 0.49, z, a * 0.05, e, f, color)
      b(x, y + e * 0.49, z + s * f * 0.475, a * 0.93, e, f * 0.05, color)
    }
  }
  function bottle(x, y, z, r, H, color, band, shape = beer) {
    b(x, y, z, r, H * 0.959, r, color, shape)
    post(x, y + 0.385 * H, z, r * 1.012, 0.271 * H, band)
    post(x, y + 0.965 * H, z, 0.461 * r, 0.078 * H, band)
  }
  function feet(y, color = steel) {
    for (const x of sides) for (const z of sides) b(x * 0.44, y / 2, z * 0.41, 0.045, y, 0.052, color)
  }
  function fruit(x, y, z, r, col) {
    b(x, y, z, r, r * 0.93, r, col, ball)
    b(x + r * 0.063, y + r * 0.484, z, r * 0.07, r * 0.231, r * 0.08, wood).rotation.z = -0.235
  }
  function buttons(x, y, z, n, step, r) {
    for (let i = 0; i < n; i++) face(x + i * step, y, z, r, 0.039, i === 0 ? red : steel)
  }
  if (k === 'Pots & Pans') {
    if (has(/cutlery_knife|knife_chef|knife_vegetable|spoon|ladle|fork_/)) {
      const knife = has(/knife/),
        fork = has(/fork/),
        ladle = has(/ladle/),
        grip = has(/ladle|chef|vegetable|utensils_spoon/)
      const x = knife ? -0.145 : 0
      b(x, 0.151, 0.241, knife ? 0.454 : 0.301, 0.258, 0.524, grip ? 0x413329 : steel, soft)
      if (grip) for (const z of [0.087, 0.234, 0.411]) post(x, 0.283, z, 0.046, 0.015, white)
      if (knife) {
        b(0, 0.152, -0.187, 0.918, 0.079, 0.367, steel, soft)
        b(0, 0.152, -0.357, 0.912, 0.081, 0.284, steel, ball)
        b(0.427, 0.157, -0.189, 0.071, 0.047, 0.372, white)
      } else {
        b(0, 0.173, -0.092, 0.167, 0.142, 0.211, steel, soft)
        if (fork) {
          b(0, 0.201, -0.227, 0.984, 0.139, 0.133, steel, soft)
          for (let i = 0; i < 4; i++)
            b((i - 1.5) * 0.292, 0.231, -0.381, 0.104, 0.115, 0.257, steel, soft).rotation.x = 0.251
        } else b(0, 0.02, -0.343, 1, ladle ? 0.824 : 0.414, 0.332, steel, pan)
      }
    } else if (has(/cutlery_holder/)) {
      b(0, 0.309, 0, 0.99, 0.613, 1, steel, soft)
      for (let i = 0; i < 6; i++) b(0, 0.694 + i * 0.032, (i - 2.5) * 0.141, 0.849, 0.407, 0.053, white)
    } else if (has(/_pan_|_pot_0/) && !has(/rice/)) {
      const fry = has(/_pan_/),
        lid = has(/pot_04/),
        two = has(/pan_05|pot_01|pot_02d|pot_04/),
        color = has(/pan_02|pan_06|pot_0[134]/) ? steel : coal
      b(0, 0, 0, 1, 1, 1, color, fry ? pan : pot)
      post(0, fry ? 0.211 : 0.121, 0, fry ? 0.726 : 0.871, 0.013, fry ? 0x493f36 : 0x58595a)
      rim(0, 1, 0, 1, 0.42, steel)
      if (two || has(/pan_03|pot_02c/))
        for (const j of two ? sides : [-1])
          b(j * 0.536, 0.8, 0, 0.251, 0.264, 0.338, color, loop).rotation.x = pi / 2
      if (!two) {
        const s = has(/pan_0[346]|pot_03/) ? -1 : 1
        rod(s * 0.565, 0.763, 0, 0.089, 0.208, steel)
        b(s * 0.848, 0.876, 0, 0.519, 0.176, 0.114, has(/pan_06/) ? wood : color, soft).rotation.z = s * 0.256
      }
      if (lid) {
        post(0, 1.031, 0, 1.018, 0.085, steel)
        post(0, 1.14, 0, 0.18, 0.14, coal)
      }
    } else if (has(/chopstick|skewer/)) face(0, 0, 0, 0.014, 1, wood)
    else if (has(/cleaver/)) {
      b(0.05, 0.671, 0, 0.76, 0.658, 0.436, steel)
      b(0.414, 0.671, 0, 0.082, 0.651, 0.201, white)
      face(-0.216, 0.903, 0.223, 0.09, 0.022, coal)
      b(-0.176, 0.19, 0, 0.304, 0.38, 1, coal, soft)
      for (const y of [0.08, 0.273]) face(-0.176, y, 0.499, 0.075, 0.023, steel)
    } else if (has(/mezzaluna/)) {
      b(0, 0.72, 0, 1, 1, 0.857, steel, blade).rotation.z = pi
      for (const j of sides) b(j * 0.371, 0.837, 0, 0.093, 0.362, 0.214, steel).rotation.z = 0.35 * j
      b(0, 1, 0, 0.706, 0.187, 0.348, coal, soft)
    } else if (has(/tongs|cutlery_set_01a/)) {
      for (const j of sides) {
        b(j * 0.19, 0.433, 0.076, 0.116, 0.39, 0.863, steel, soft).rotation.y = -j * 0.33
        b(j * 0.375, 0.424, -0.377, 0.236, 0.816, 0.226, steel, ball)
        b(j * 0.111, 0.43, 0.246, 0.132, 0.429, 0.29, coal, soft).rotation.y = -j * 0.33
      }
      post(0, 0.43, 0.436, 0.172, 0.8, steel)
    } else if (has(/cutlery_set_01b/)) {
      face(0, 0, 0, 0.175, 1, white)
      for (const x of sides) face(x * 0.04, 0, -0.458, 0.029, 0.235, steel)
    } else if (has(/cutlery_tray|condiment_bin/)) {
      tray(0, 0, 0, 1, 1, 1, c)
      for (const x of [-0.238, 0, 0.238]) b(x, 0.49, 0, 0.043, 0.972, 0.931, c)
      if (has(/01a/))
        for (const x of [-0.36, -0.119, 0.119, 0.36]) {
          b(x, 0.203, 0.075, 0.044, 0.148, 0.592, steel, soft)
          b(x, 0.241, -0.242, 0.158, 0.202, 0.26, steel, ball)
        }
    } else if (has(/iceream/)) {
      b(0, 0, -0.188, 0.832, 0.673, 0.523, steel, pan)
      b(0, 0.308, 0.231, 0.194, 0.223, 0.561, steel, soft)
    } else if (has(/utensils_0/)) {
      rod(0, 0.943, 0, 0.046, 1, coal)
      for (let i = 0; i < 4; i++) {
        const x = i * 0.243 - 0.362
        post(x, 0.704, 0, 0.048, 0.487, coal)
        post(x, 0.359, 0, 0.019, 0.238)
        if (i % 2) b(x, 0.182, 0, 0.136, 0.239, 0.153, steel, soft)
        else b(x, 0.174, 0, 0.171, 0.276, 0.166, steel, ball)
      }
    } else if (has(/cutlery_can|utensils_holder/)) {
      b(0, 0, 0, 0.934, 0.526, 0.926, c, pot)
      around(6, (x, z, i) => {
        post(0.279 * x, 0.657, z * 0.251, 0.046, 0.489, i % 2 ? wood : steel).rotation.z = -x * 0.24
        b(0.342 * x, 0.918, z * 0.251, 0.132, 0.154, 0.099, steel, i % 2 ? soft : ball)
      })
    } else if (has(/bread_basket|fryer_basket/)) {
      const fry = has(/fryer/)
      for (let i = -4; i <= 4; i++) {
        for (const j of sides) {
          post(0.118 * i, 0.375, 0.47 * j, 0.028, 0.75, c)
          post(0.47 * j, 0.375, 0.118 * i, 0.028, 0.75, c)
        }
        face(0.118 * i, 0, 0, 0.034, 0.96, c)
      }
      for (const y of [0, 0.355, 0.747])
        for (const j of sides) {
          rod(0, y, 0.47 * j, 0.046, 0.99, c)
          face(0.47 * j, y, 0, 0.044, 0.99, c)
        }
      if (fry) {
        post(0.47, 0.953, 0, 0.048, 0.471)
        rod(0.891, 1.17, 0, 0.113, 0.873, blue)
      } else
        for (let i = 0; i < 7; i++)
          b(
            0.114 * i - 0.341,
            0.606,
            i % 2 ? 0.11 : -0.118,
            0.188,
            1.01,
            0.211,
            i % 2 ? gold : wood,
            ball,
          ).rotation.x = i % 2 ? 0.49 : -0.49
    } else if (has(/bread_rack/)) {
      feet(1)
      for (let i = 0; i < 7; i++) tray(0, 0.04 + i * 0.146, 0, 0.971, 0.049, 0.917, steel)
    } else if (has(/butchers_block/)) {
      for (const x of sides) for (const z of sides) post(0.272 * x, 0.341, 0.274 * z, 0.082, 0.682, coal)
      rod(0, 0.225, 0, 0.073, 0.706, coal)
      face(0, 0.221, 0, 0.074, 0.707, coal)
      post(0, 0.808, 0, 1, 0.379, wood)
      post(0, 1, 0, 1, 0.047, gold)
    } else if (has(/cup_stand/)) {
      post(0, 0.045, 0, 0.741, 0.09, wood)
      post(0, 0.509, 0, 0.066, 0.935, wood)
      for (let i = 0; i < 4; i++)
        b((i % 2 ? 1 : -1) * 0.189, 0.242 + i * 0.183, 0, 0.343, 0.18, 0.416, colors[i], mug).rotation.z =
          i % 2 ? -0.599 : 0.599
    } else if (has(/rice_pot/)) {
      b(0, 0, 0, 1, 1, 1, blue, pan)
      rim(0, 1, 0, 1, 0.61, white)
      if (has(/01b/)) post(0, 0.885, 0, 0.844, 0.077, white)
    } else if (has(/pot_roman/)) {
      if (has(/04|05/)) {
        tray(0, 0, 0, 1, 1, 1, c)
        b(0, 0.947, 0, 1.038, 0.051, 1.038, t)
      } else {
        const base = has(/06|07|09/)
        if (base) {
          post(0, 0.047, 0, 0.561, 0.094, c)
          post(0, 0.264, 0, 0.239, 0.415, c)
        }
        b(0, base ? 0.437 : 0, 0, 1, base ? 0.526 : 0.958, 1, c, pan)
        rim(0, 0.965, 0, 1, 0.795, t)
        rim(0, 0.851, 0, 0.966, 0.329, c)
      }
    } else if (has(/kitchengrill/)) {
      feet(0.624)
      b(0, 0.648, 0, 1, 0.182, 1, steel)
      for (let i = 0; i < 10; i++) face(i * 0.095 - 0.429, 0.751, 0, 0.031, 0.947, coal)
      b(0, 0.865, -0.469, 1, 0.338, 0.061, steel)
    } else return false
  } else if (k === 'Plates & Glasses') {
    if (has(/cup_peanut/)) {
      b(0, 0, 0, 1, 0.794, 1, c, pan)
      around(10, (x, z, i) =>
        b(x * 0.286, 0.76 + 0.05 * (i % 2), z * 0.292, 0.171, 0.18, 0.277, i % 2 ? gold : wood, ball),
      )
      post(0, 0.734, 0, 0.567, 0.177, wood)
    } else if (has(/glass_/)) {
      const stem = has(/wine|brandy|champagne|cocktail_01/),
        martini = has(/cocktail_01/),
        y = stem ? 0.426 : 0
      if (stem) {
        post(0, 0.02, 0, 0.854, 0.04, edge)
        post(0, 0.237, 0, 0.073, 0.436, edge)
      }
      const geo = martini ? lathe('0,0 .047,0 .5,1 .469,1 0,.093') : stem ? round : glassCup
      b(0, y, 0, 1, 1 - y, 1, glass, geo)
      rim(0, 1, 0, stem && !martini ? 0.858 : 1, 0.194, edge)
      if (has(/01b|03b|01c|brandy|orng|tumbler/)) {
        b(0, y + 0.08 * (1 - y), 0, 0.777, (1 - y) * 0.36, 0.777, has(/orng/) ? gold : 0x632e2b, flare)
      }
      if (has(/tumbler|01c/)) post(0.093, 0.818, 0, 0.034, 1.021, coal).rotation.z = -0.159
    } else if (has(/orn_plate|wall_art_plate|woodenplate/)) {
      const n = has(/wall_art/) ? 6 : has(/sb01_01a/) ? 4 : has(/sb01_01b/) ? 2 : 1
      for (let i = 0; i < n; i++) {
        const x = n === 6 ? (i < 3 ? i - 1 : i < 5 ? i - 3.5 : 0) : n === 1 ? 0 : (i % 2) - 0.5,
          y = n === 6 ? (i < 3 ? 0 : i < 5 ? 0.89 : 1.78) : Math.floor(i / 2)
        face(x, y, 0, 0.931, 0.116, c)
        for (const r of [0.636, 0.866]) b(x, y, 0.065, r, r, 0.247, t, loop)
        if (n === 1) for (const j of sides) post(j * 0.26, -0.407, 0.064, 0.044, 0.223, coal)
      }
    } else if (has(/plate_cake|chicken_wing|plate_fruit|plate_cloche|bowl_fruit_02/)) {
      const fruitBowl = has(/bowl_fruit/)
      b(0, 0, 0, 1, fruitBowl ? 0.47 : 0.146, 1, fruitBowl ? coal : white, dish)
      if (has(/cloche/)) {
        b(0, 0.091, 0, 0.87, 0.359, 0.87, steel, lathe('0,0 .5,0 .48,.31 .41,.62 .3,.84 .16,.962 0,1'))
        post(0, 0.455, 0, 0.094, 0.128, steel)
      } else if (has(/cake/)) {
        for (let i = 0; i < 5; i++)
          b(0, 0.124 + i * 0.077, 0, 0.545, 0.078, 0.358, i % 2 ? 0x512b1b : 0x321f1a, soft)
      } else
        around(7, (x, z, i) =>
          fruit(
            x * 0.264,
            fruitBowl ? 0.45 : 0.194 + (i % 2) * 0.062,
            z * 0.269,
            fruitBowl ? 0.307 : 0.212,
            fruitBowl ? colors[i % 3] : has(/wing/) ? wood : gold,
          ),
        )
    } else if (has(/plate_0|plate_saucer/)) {
      b(0, 0, 0, 1, 1, 1, white, dish)
      rim(0, 0.903, 0, 0.964, 0.813, c)
      if (has(/03a|saucer/)) rim(0, 0.395, 0, 0.533, 0.919, t)
    } else if (has(/cup_mug|drink_mug|cup_coffee|espresso|cafecito|jewel_mug|cup_flags/)) {
      const isCup = has(/espresso|cup_coffee|cafecito/),
        saucer = isCup && has(/01[bef]/),
        body = isCup ? white : has(/drink_mug/) ? glass : c
      if (saucer) {
        b(0, 0, 0, 1.61, 0.158, 1.61, white, dish)
        b(0.458, 0.139, 0.071, 0.048, 0.056, 0.826, steel, soft).rotation.y = -0.274
        b(0.346, 0.148, 0.464, 0.189, 0.068, 0.258, steel, ball)
      }
      const y = saucer ? 0.072 : 0
      b(0, y, 0, 1, 1, 1, body, isCup ? pan : mug)
      b(0.553, y + 0.53, 0, 0.435, 0.652, 1.006, body === glass ? edge : body, loop)
      rim(0, y + 1, 0, 0.968, 0.337, body === glass ? edge : body)
      if (has(/flags|jewel/)) {
        for (const j of sides) {
          post(0.213 * j, 1.18, 0, 0.042, 0.913, wood).rotation.z = -j * 0.232
          b(0.567 * j, 1.497, 0, 0.536, 0.368, 0.025, j > 0 ? blue : red)
        }
      } else if (isCup ? has(/01[cdef]/) : has(/drink_mug|01b/))
        post(0, y + 0.871, 0, 0.854, 0.036, has(/01[cf]/) ? gold : wood)
      if (!isCup && !has(/mug_0|drink_mug/)) label(0, 0.497, 0.483, 0.481, 0.354, white, t)
    } else if (has(/coffee_tray/)) {
      b(0, 0.654, 0, 1, 0.114, 1, 0xc9a674, soft)
      for (const x of sides) for (const z of sides) b(x * 0.263, 0, z * 0.263, 0.42, 1, 0.42, 0xb58f5e, pan)
    } else return false
  } else if (k === 'Small Appliances') {
    if (has(/microwave/)) {
      const body = has(/04/) ? coal : c
      b(0, 0.5, 0, 1, 1, 0.951, body, soft)
      b(-0.104, 0.5, 0.486, 0.759, 0.911, 0.037, coal)
      b(-0.121, 0.49, 0.512, 0.611, 0.648, 0.021, 0x3b464c)
      for (let i = 0; i < 6; i++) b(-0.121, 0.29 + i * 0.08, 0.526, 0.57, 0.013, 0.01, 0x283138)
      b(0.235, 0.501, 0.566, 0.035, 0.719, 0.062, steel, soft)
      b(0.383, 0.773, 0.49, 0.151, 0.147, 0.034, 0x182c27)
      for (let i = 0; i < 12; i++)
        b(0.332 + (i % 3) * 0.052, 0.208 + Math.floor(i / 3) * 0.112, 0.499, 0.035, 0.073, 0.026, steel)
    } else if (has(/toaster/)) {
      b(0, 0.449, 0, 1, 0.889, 1, c, soft)
      b(0, 0.045, 0, 1.034, 0.088, 1.039, coal, soft)
      for (const z of sides) b(0, 0.897, 0.21 * z, 0.782, 0.016, 0.156, coal, soft)
      b(0.503, 0.579, 0, 0.02, 0.612, 0.061, coal)
      b(0.563, 0.736, 0, 0.155, 0.073, 0.194, coal, soft)
      rod(0.525, 0.205, 0.211, 0.164, 0.093, steel)
    } else if (has(/kettle|mokka|coffee_jug/)) {
      const moka = has(/mokka/),
        carafe = has(/coffee_jug/),
        camp = has(/camp/),
        urn = has(/urn/),
        decor = has(/decor/),
        body = carafe ? glass : decor ? white : steel
      if (moka) {
        b(0, 0.194, 0, 0.876, 0.387, 0.876, steel, new T.CylinderGeometry(0.318, 0.5, 1, 8))
        post(0, 0.425, 0, 0.514, 0.124, coal)
        b(0, 0.694, 0, 0.953, 0.47, 0.953, steel, new T.CylinderGeometry(0.49, 0.329, 1, 8))
      } else if (carafe || camp || decor) b(0, 0, 0, 1, 0.884, 1, body, jug)
      else post(0, 0.466, 0, 0.884, 0.885, body)
      const lid = carafe || moka ? coal : body
      post(0, 0.906, 0, carafe || camp || decor ? 0.693 : 0.945, 0.08, lid)
      post(0, 0.982, 0, 0.14, 0.124, coal)
      if (camp) b(0, 0.955, 0, 0.846, 0.965, 1.034, coal, arch)
      else if (urn) {
        face(0, 0.218, 0.483, 0.103, 0.212, coal)
        post(0, 0.165, 0.56, 0.072, 0.112, coal)
      } else b(0.455, 0.552, 0, 0.48, 0.621, 1.104, decor ? white : coal, loop)
      if (!carafe && !urn) b(-0.452, 0.733, 0, 0.279, 0.482, 0.257, body, cone).rotation.z = 0.884
      if (carafe && has(/02a/)) post(0, 0.246, 0, 0.858, 0.37, 0x45291e)
    } else if (has(/blender|juicer|grinder/)) {
      const manual = has(/manual/),
        pitcher = has(/pitcher/),
        top = manual ? 0.44 : pitcher ? 0.04 : 0.338
      post(0, top / 2, 0, 0.881, top, c)
      if (!pitcher && !manual) face(0, 0.181, 0.437, 0.155, 0.075, steel)
      if (manual) {
        b(0, 0.4, 0, 1, 0.139, 1, white, dish)
        b(0, 0.683, 0, 0.563, 0.51, 0.563, gold, cone)
      } else {
        const r = has(/juicer/) ? 0.654 : 0.921
        b(0, (top + 0.934) / 2, 0, r, 0.934 - top, r, glass, flare)
        post(0, top + 0.061, 0, 0.654, 0.073, steel)
        post(0, 0.945, 0, r, 0.073, coal)
        post(0, 0.994, 0, 0.317, 0.063, steel)
        if (has(/blender/)) b(0.455, 0.653, 0, 0.391, 0.434, 0.772, coal, loop)
        if (has(/juicer/)) post(0, 1.121, 0, 0.368, 0.286, coal)
      }
    } else if (has(/vending/)) {
      b(0, 0.5, 0, 1, 1, 1, coal, soft)
      b(0, 0.638, 0.51, 0.682, 0.347, 0.05, 0x37414b)
      buttons(-0.217, 0.363, 0.529, 4, 0.141, 0.066)
      b(0, 0.207, 0.526, 0.54, 0.157, 0.062, steel)
    } else {
      const n = has(/machine_01/) ? 3 : has(/machine_02/) ? 2 : 1
      b(0, 0.062, 0, 1, 0.125, 1, coal, soft)
      b(0, 0.49, -0.281, 0.973, 0.949, 0.41, c, soft)
      b(0, 0.782, 0.041, 1, 0.379, 0.899, c, soft)
      for (let i = 0; i < n; i++) {
        const x = (i + 0.5) / n - 0.5
        post(x, 0.562, 0.247, 0.264 / n, 0.119, steel)
        rod(x + 0.108 / n, 0.514, 0.254, 0.041, 0.367 / n, coal)
        buttons(x - 0.123 / n, 0.787, 0.497, 3, 0.119 / n, 0.069 / n)
        if (has(/filter/)) {
          b(x, 0.117, 0.149, 0.617, 0.314, 0.61, glass, jug)
          b(0.337, 0.278, 0.15, 0.218, 0.204, 0.675, coal, loop)
        }
      }
      for (let i = 0; i < 9; i++) b((i - 4) * 0.103, 0.126, 0.191, 0.022, 0.013, 0.505, steel)
    }
  } else if (k === 'Stoves & Hoods') {
    const hob = has(/hob|electric/),
      grill = has(/grill/),
      range = has(/cooker_0/)
    if (has(/hood/)) {
      b(0, 0.421, 0, 1, 0.661, 1, c, soft)
      b(0, 0.805, -0.264, 1, 0.386, 0.466, t)
      for (let i = 0; i < 9; i++) b(-0.402 + i * 0.099, 0.425, 0.507, 0.059, 0.236, 0.027, coal)
    } else if (has(/camping/)) {
      post(0, 0.264, 0, 0.584, 0.529, wood)
      post(0, 0.612, 0, 0.146, 0.216, steel)
      post(0, 0.745, 0, 0.726, 0.072, coal)
      for (const j of sides) b(0, 0.879, 0, 1, 0.114, 0.054, coal).rotation.y = (j * pi) / 4
    } else {
      b(0, 0.407, 0, 1, 0.811, 1, c, soft)
      if (!hob) {
        b(0, 0.356, 0.503, 0.854, 0.533, 0.033, coal)
        b(0, 0.348, 0.524, 0.739, 0.389, 0.021, 0x37414b)
        rod(0, 0.604, 0.582, 0.045, 0.809)
        buttons(-0.342, 0.729, 0.518, 5, 0.171, 0.084)
      }
      if (hob || range) {
        const n = has(/electric/) ? 1 : 2
        for (let i = 0; i < n; i++)
          for (const j of sides) {
            const z = n === 1 ? 0 : i * 0.472 - 0.236
            post(j * 0.241, 0.829, z, 0.395, 0.04, coal)
            rim(j * 0.241, 0.856, z, 0.297, 0.261, steel)
            post(j * 0.241, 0.862, z, 0.131, 0.045, coal)
          }
      } else if (grill) {
        b(0, 0.821, 0, 0.911, 0.046, 0.877, coal)
        for (let i = 0; i < 11; i++) face((i - 5) * 0.076, 0.857, 0, 0.026, 0.837, steel)
        b(0, 1.031, -0.411, 0.943, 0.414, 0.074, c)
      } else b(0, 0.923, 0, 1, 0.228, 0.999, t)
    }
  } else if (k === 'Fridges & Freezers') {
    const display = has(/bar_fridge|wall_fridge|vending_fridge/),
      chest = has(/chest|icecream|freezer_unit/),
      dual = has(/fridge_0[234]|fridge_com/),
      mini = has(/half|hotel|mini/),
      body = display ? coal : c
    b(0, 0.5, -0.031, 1, 1, 0.922, body, soft)
    if (chest) {
      for (const j of sides) {
        b(j * 0.234, 1, 0, 0.45, 0.035, 0.794, 0x37414b)
        b(j * 0.234, 1.021, 0, 0.402, 0.015, 0.723, steel)
        rod(j * 0.236, 0.837, 0.465, 0.045, 0.213, coal)
      }
      if (has(/icecream/)) {
        for (const x of sides) for (const z of sides) post(0.446 * x, 1.286, 0.394 * z, 0.027, 0.575, steel)
        b(0, 1.568, 0, 0.948, 0.039, 0.88, glass)
      }
    } else if (display) {
      const n = Math.min(4, Math.max(1, Math.round(w / 0.609)))
      for (let i = 0; i < n; i++) {
        const x = (i + 0.5) / n - 0.5
        b(x, 0.506, 0.435, 0.966 / n, 0.814, 0.032, steel)
        b(x, 0.506, 0.455, 0.897 / n, 0.771, 0.026, 0x213039)
        for (let j = 0; j < 3; j++) {
          b(x, 0.153 + j * 0.233, 0.485, 0.861 / n, 0.018, 0.063, steel)
          for (let f = 0; f < 4; f++)
            b(
              x + ((f - 1.5) * 0.201) / n,
              0.162 + j * 0.233,
              0.489,
              0.133 / n,
              0.162,
              0.049,
              colors[(f + j) % 6],
              beer,
            )
        }
        b(x, 0.514, 0.529, 0.876 / n, 0.743, 0.019, glass)
        post(x + 0.381 / n, 0.49, 0.568, 0.024, 0.332, steel)
      }
    } else {
      if (dual)
        for (const j of sides) {
          b(j * 0.246, 0.505, 0.441, 0.479, 0.961, 0.098, c, soft)
          post(j * 0.068, 0.505, 0.536, 0.036, 0.502, steel)
        }
      else {
        if (!mini) b(0, 0.656, 0.483, 0.953, 0.021, 0.025, coal)
        if (!mini) b(0, 0.821, 0.442, 0.977, 0.318, 0.106, c, soft)
        b(0, mini ? 0.505 : 0.347, 0.442, 0.976, mini ? 0.955 : 0.613, 0.107, c, soft)
        post(-0.386, 0.469, 0.526, 0.037, 0.268, steel)
        if (!mini) post(-0.386, 0.779, 0.526, 0.038, 0.159, steel)
      }
      if (has(/01[de]|ky35|nm16/))
        for (let i = 0; i < 6; i++)
          b(
            ((i % 3) - 1) * 0.148,
            0.738 + 0.106 * Math.floor(i / 3),
            0.503,
            0.078,
            0.062,
            0.014,
            colors[i],
          ).rotation.z = 0.311 * i
      if (has(/03a|04a/)) b(-0.249, 0.574, 0.509, 0.212, 0.213, 0.051, coal)
    }
  } else if (k === 'Kitchen Units & Sinks') {
    if (has(/kitchenmessy_sink/)) {
      b(0, 0.5, 0, 1, 1, 0.96, c, soft)
      b(0.493, 0.596, 0.308, 0.166, 0.415, 0.05, steel, soft)
    } else if (has(/sink/)) {
      const cabinet = has(/cupboard/),
        n = has(/steel_03|underbar_sink_01c/) ? 2 : 1
      if (cabinet) {
        b(0, 0.321, 0, 1, 0.642, 0.954, c)
        for (const j of sides) b(0.247 * j, 0.326, 0.499, 0.477, 0.561, 0.045, t)
      } else {
        feet(0.744)
        b(0, 0.176, 0, 0.941, 0.033, 0.901, steel)
      }
      for (let i = 0; i < n; i++) tray((i + 0.5) / n - 0.5, 0.621, 0, 0.981 / n, 0.171, 0.811, steel)
      b(0, 0.772, -0.443, 1, 0.267, 0.079, steel)
      post(0, 0.89, -0.324, 0.04, 0.257)
      face(0, 1, -0.181, 0.042, 0.311)
      post(0, 0.954, -0.036, 0.047, 0.095)
      for (const x of sides) post(0.109 * x, 0.832, -0.339, 0.061, 0.096)
    } else if (has(/shelf/)) {
      b(0, 0.91, 0, 1, 0.115, 1, steel)
      for (const x of sides) b(0.392 * x, 0.444, -0.241, 0.026, 0.953, 0.095, steel).rotation.x = 0.579
    } else {
      const dishwasher = has(/dishwasher/),
        n = dishwasher ? 1 : Math.min(4, Math.max(1, Math.round(w / 0.536)))
      b(0, 0.49, -0.039, 1, 0.979, 0.914, c, soft)
      for (let i = 0; i < n; i++) {
        const x = (i + 0.5) / n - 0.5
        b(x, 0.455, 0.446, 0.967 / n, 0.856, 0.087, c, soft)
        if (dishwasher) {
          rod(0, 0.766, 0.529, 0.064, 0.746, coal)
          buttons(0.18, 0.937, 0.469, 4, 0.083, 0.043)
        } else post(x + 0.344 / n, 0.521, 0.526, 0.029, 0.216, t)
      }
      b(0, 0.979, 0, 1.026, 0.058, 1, t)
    }
  } else if (k === 'Bottles') {
    if (has(/trolley/)) {
      for (const x of sides)
        for (const z of sides) {
          post(0.458 * x, 0.534, 0.438 * z, 0.031, 0.914, wood)
          face(0.454 * x, 0.048, 0.441 * z, 0.103, 0.07, coal)
        }
      for (const y of [0.147, 0.84]) tray(0, y, 0, 1, 0.067, 1, c)
      for (const x of sides) face(0.462 * x, 1, 0, 0.039, 0.928, wood)
      for (let i = 0; i < 4; i++)
        bottle((i - 1.5) * 0.187, 0.163, 0, 0.118, 0.41, i % 2 ? green : wood, white)
    } else if (has(/globe/)) {
      post(0, 0.044, 0, 0.689, 0.088, wood)
      post(0, 0.226, 0, 0.112, 0.302, steel)
      b(0, 0.632, 0, 0.784, 0.784, 0.784, has(/drinks/) ? wood : blue, ball)
      b(0, 0.632, 0, 0.985, 0.985, 0.445, gold, loop).rotation.y = 0.614
      if (has(/drinks/)) rim(0, 0.544, 0, 1, 0.747, wood)
    } else if (has(/drinks_tray/)) {
      b(0, 0, 0, 1, 0.085, 1, white, dish)
      if (has(/01a/)) for (const j of sides) b(j * 0.172, 0.043, 0, 0.268, 0.619, 0.268, glass, glassCup)
    } else if (has(/winerack/)) {
      for (const j of sides) b(0.477 * j, 0.5, 0, 0.046, 1, 1, wood)
      for (let i = 0; i < 4; i++) b(0, i * 0.313 + 0.035, 0, 1, 0.07, 1, wood)
      for (let i = 0; i < 9; i++)
        b(
          ((i % 3) - 1) * 0.293,
          0.182 + Math.floor(i / 3) * 0.31,
          -0.472,
          0.224,
          1.161,
          0.224,
          i % 2 ? green : wood,
          wine,
        ).rotation.x = pi / 2
    } else if (has(/_row_/)) {
      const n = Math.max(5, Math.round(w / 0.111))
      for (let i = 0; i < n; i++)
        bottle((i - (n - 1) / 2) * 0.252, 0, 0, 0.244, 1, colors[Math.floor(i / 2) % 5], colors[(i + 1) % 5])
    } else {
      const tall = has(/wine|champ|beer/),
        soda = has(/soda|juice|water/),
        square = has(/whiskey|gin_|vodka_crudos/),
        shape = has(/beer|champ/) ? beer : wine
      const color = has(/water/) ? 0x7596a6 : has(/beer/) ? 0x623921 : has(/wine/) ? 0x382426 : c
      if (square) {
        b(0, 0.345, 0, 0.963, 0.69, 0.928, color, soft)
        post(0, 0.814, 0, 0.328, 0.302, color)
      } else b(0, 0, 0, 1, 0.98, 1, color, shape)
      post(0, 0.973, 0, 0.441, 0.056, t)
      post(0, 0.848, 0, 0.373, 0.057, tall ? gold : t)
      if (soda) for (const y of [0.073, 0.137, 0.53, 0.588]) rim(0, y, 0, 1.024, 0.166, color)
      const paper = has(/wine|vodka|tequila/) ? white : t
      if (!square) post(0, 0.328, 0, 1.009, 0.261, paper)
      label(0, 0.33, square ? 0.469 : 0.505, 0.473, 0.219, paper, paper === white ? wood : white)
    }
  } else if (k === 'Boxes & Jars') {
    if (has(/food_box_(pd|ck|burger)/)) {
      const open = has(/01b/)
      tray(0, 0, 0, 1, 0.266, 1, white)
      if (open) {
        b(0, 0.521, -0.592, 1, 1, 0.092, white, soft).rotation.x = -0.214
        post(0, 0.203, 0, 0.714, 0.102, gold)
        post(0, 0.303, 0, 0.754, 0.108, wood)
        b(0, 0.374, 0, 0.736, 0.302, 0.736, gold, ball)
      } else b(0, 0.377, 0, 0.958, 0.232, 0.958, c, soft)
    } else if (has(/produce_box|chicken_grilled/)) {
      tray(0, 0, 0, 1, 0.427, 1, wood)
      for (const x of sides) for (const z of sides) b(x * 0.446, 0.252, z * 0.446, 0.084, 0.535, 0.087, t)
      label(0, 0.202, 0.505, 0.517, 0.239, white, green)
      const pineapple = has(/pineapple/),
        col = has(/apple|strawberry|dragon/) ? red : has(/blueberry/) ? blue : has(/orange/) ? 0xda7325 : gold
      if (!has(/01b/))
        for (let i = 0; i < 9; i++) {
          const x = ((i % 3) - 1) * 0.288,
            z = (Math.floor(i / 3) - 1) * 0.288
          if (has(/banana/)) b(x, 0.39, z, 0.281, 0.23, 0.479, col, arch).rotation.z = pi
          else {
            fruit(x, 0.418, z, 0.286, col)
            if (pineapple)
              for (const j of sides)
                b(x + j * 0.042, 0.631, z, 0.067, 0.259, 0.064, green, cone).rotation.z = -j * 0.383
          }
        }
    } else if (has(/sweet_jar|_row_|orn_jars/)) {
      const n = has(/sweet/) ? 6 : has(/orn/) ? 3 : Math.round(w / 0.128),
        tiers = has(/sweet_jar_01b/) ? 3 : 1
      for (let j = 0; j < tiers; j++)
        for (let i = 0; i < n; i++) {
          const x = (i - (n - 1) / 2) * 0.66,
            y = j * 1.401,
            H = 0.82 + (i % 3) * 0.08
          post(x, y + H / 2, 0, 0.574, H, colors[(i + j) % 6])
          post(x, y + H, 0, 0.603, 0.098, coal)
          post(x, y + H * 0.48, 0, 0.581, 0.269, white)
        }
    } else if (has(/coffee_02c/)) {
      post(0, 0.242, 0, 1, 0.47, white)
      post(0, 0.693, 0, 0.872, 0.449, white)
    } else if (has(/drink_coffee|icecream_cup/)) return false
    else if (has(/jar|coffee_tin|icecream_pot|kombucha/)) {
      const n = has(/icecream/) ? Math.max(1, Math.round((h / w) * 1.16)) : 1
      for (let i = 0; i < n; i++) {
        const y = i * 0.653
        b(0, y + 0.279, 0, 0.93, 0.552, 0.934, c, has(/icecream/) ? flare : drum)
        post(0, y + 0.593, 0, 0.961, 0.094, t)
        label(0, y + 0.292, 0.452, 0.581, 0.279, white, c)
      }
    } else if (has(/sack/)) {
      b(0, 0.444, 0, 0.959, 0.828, 0.881, c, lathe('0,0 .396,0 .5,.15 .416,.59 .47,.841 .428,1 0,1'))
      b(0, 0.868, 0, 0.958, 0.139, 0.393, t, soft)
      b(0, 0.95, 0, 0.984, 0.06, 0.157, wood)
      label(0, 0.466, 0.39, 0.487, 0.32, white, c)
    } else if (has(/coffee_.*pack/)) {
      b(0, 0.422, 0, 0.949, 0.807, 0.956, c, soft)
      b(0, 0.871, 0, 1, 0.173, 0.896, t, soft)
      b(0, 0.978, 0, 0.982, 0.058, 0.156, coal)
      label(0, 0.432, 0.476, 0.713, 0.433, white, c)
    } else if (has(/cigar_box/)) {
      tray(0, 0, 0, 1, 0.191, 1, c)
      b(0, 0.506, -0.582, 1, 1, 0.046, wood).rotation.x = -0.199
      if (!has(/01a/)) for (let i = 0; i < 6; i++) face((i - 2.5) * 0.144, 0.183, 0, 0.129, 0.892, wood)
    } else if (has(/pizza|donut/)) {
      b(0, 0.441, 0, 1, 0.834, 1, c, soft)
      b(0, 0.906, 0, 1.021, 0.179, 1.02, t)
      post(0, 1.002, 0, 0.663, 0.024, white)
      post(0, 1.025, 0, 0.531, 0.024, c)
      for (let i = 0; i < 3; i++) b(0, 1.044, (i - 1) * 0.089, 0.292, 0.019, 0.037, white)
    } else {
      const n = has(/food_box_01/) ? 3 : 1
      for (let i = 0; i < n; i++) {
        const x = i * 1.044
        b(x, 0.432, 0, 0.973, 0.853, 0.956, c, soft)
        b(x, 0.908, 0, 1, 0.182, 1, t, soft)
        label(x, 0.569, 0.485, 0.707, 0.46, white, c)
        b(x, 0.146, 0.479, 0.929, 0.083, 0.024, t)
      }
    }
  } else if (k === 'Vending Machines') {
    const pop = has(/popcorn/)
    b(0, 0.5, 0, 1, 1, 0.923, c, soft)
    b(-0.098, 0.552, 0.466, 0.727, 0.684, 0.052, coal)
    for (let j = 0; j < 4; j++) {
      for (let i = 0; i < 5; i++)
        b(
          -0.364 + i * 0.132,
          0.288 + j * 0.146,
          0.495,
          0.092,
          0.117,
          0.05,
          colors[(i + j) % 6],
          pop ? ball : drum,
        )
      b(-0.098, 0.223 + j * 0.146, 0.512, 0.707, 0.014, 0.045, steel)
    }
    b(-0.098, 0.552, 0.539, 0.72, 0.677, 0.018, glass)
    b(0.362, 0.611, 0.49, 0.154, 0.259, 0.06, coal)
    b(0.362, 0.671, 0.529, 0.117, 0.061, 0.022, green)
    b(0, 0.103, 0.479, 0.657, 0.107, 0.057, coal)
  } else if (k === 'Laundry & Cleaning' && has(/vacuum|wiper|sewing|iron_board/)) {
    if (has(/iron_board/)) {
      b(0, 0.931, 0, 1, 0.091, 1, c, soft)
      for (const s of sides) b(0, 0.467, 0, 0.051, 1.051, 0.035, steel).rotation.x = s * 0.52
    } else if (has(/sewing/)) {
      b(0, 0.069, 0, 1, 0.138, 1, white, soft)
      b(0.34, 0.435, 0, 0.285, 0.69, 0.795, c, soft)
      b(0, 0.78, 0, 0.93, 0.244, 0.81, white, soft)
      post(-0.36, 0.467, 0, 0.034, 0.436)
      post(0.205, 0.951, 0, 0.074, 0.105)
    } else if (has(/wiper/)) {
      post(0, 0.515, 0, 0.035, 0.961)
      b(0, 0.023, 0, 1, 0.046, 1, c)
    } else {
      post(0, 0.413, 0, 0.818, 0.593, c)
      post(0, 0.75, 0, 0.89, 0.143, coal)
      b(0, 0.784, 0, 0.771, 0.469, 1.77, coal, arch)
      for (const x of sides) face(x * 0.348, 0.119, 0.173, 0.224, 0.454, coal)
      face(0, 0.604, 0.433, 0.202, 0.184, steel)
    }
  } else if (k === 'Fans & Heating' && has(/heater|tower/)) {
    post(0, 0.047, 0, 0.949, 0.094, coal)
    post(0, 0.454, 0, 0.162, 0.8, steel)
    if (has(/heater_01/)) {
      post(0, 0.84, 0, 0.326, 0.244, c)
      b(0, 0.958, 0, 1, 0.084, 1, steel, cone)
    } else {
      post(0, 0.558, 0, 0.704, 0.819, c)
      for (let i = 0; i < 13; i++) post(0, 0.241 + i * 0.053, 0, 0.716, 0.015, coal)
    }
  } else return false
  return true
}
