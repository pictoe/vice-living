import * as T from 'three'
const dark = 0x25282c,
  metal = 0xb6b6b0,
  white = 0xefeadd,
  gold = 0xc69a4a,
  wood = 0x976448,
  red = 0xb23132,
  blue = 0x577287
const ring = new T.TorusGeometry(0.437, 0.063, 8, 32)
const arch = new T.TorusGeometry(0.441, 0.045, 8, 28, Math.PI)
const cone = new T.CylinderGeometry(0.02, 0.5, 1, 24)
const cup = new T.CylinderGeometry(0.5, 0.365, 1, 28)
const sides = [-1, 1]
// Called only for small items still using a single photo silhouette.
export function small(o, b, soft, tube, ball, c, t, w, l, h) {
  const k = o.k,
    id = o.m
  const cyl = (x, y, z, a, e, f, color) => b(x, y, z, a, e, f, color, tube)
  const face = (x, y, z, a, e, f, color) => (cyl(x, y, z, a, f, e, color).rotation.x = Math.PI / 2)
  const hoop = (x, y, z, a, e, f, color) => (b(x, y, z, a, f, e, color, ring).rotation.x = Math.PI / 2)
  const circle = (n, fn) => {
    for (let i = 0; i < n; i++) {
      const a = (i * Math.PI * 2) / n
      fn(Math.sin(a), Math.cos(a), a, i)
    }
  }
  if (/clock_wall|clock_.*wall|dartboard/.test(id)) {
    const darts = id.includes('dart'),
      light = /247|wall_01b/.test(id),
      ink = light ? dark : white
    face(0, 0.5, 0, 1, 1, 0.9, c)
    face(0, 0.5, 0.46, 0.874, 0.874, 0.08, darts ? dark : light ? white : c)
    b(0, 0.5, 0.475, 0.994, 0.994, 0.86, t, ring)
    circle(
      darts ? 20 : 12,
      (x, y, a, i) =>
        (b(
          0.36 * x,
          0.5 + 0.36 * y,
          0.524,
          0.021,
          i % 3 ? 0.052 : 0.098,
          0.03,
          darts ? (i % 2 ? red : 0x368562) : ink,
        ).rotation.z = -a),
    )
    if (!darts) {
      for (const [a, len] of [
        [1.14, 0.303],
        [-0.95, 0.208],
      ])
        b(0.5 * len * Math.sin(a), 0.5 + 0.5 * len * Math.cos(a), 0.56, 0.029, len, 0.04, ink).rotation.z = -a
      b(0.029, 0.332, 0.59, 0.012, 0.34, 0.015, red).rotation.z = 0.17
    }
    face(0, 0.5, 0.614, 0.071, 0.071, 0.032, red)
  } else if (/headphones/.test(id)) {
    b(0, 0.49, 0, 0.933, 1, 0.9, dark, arch)
    for (const s of sides) {
      b(0.414 * s, 0.416, 0, 0.062, 0.278, 0.22, metal, soft)
      b(0.392 * s, 0.229, 0, 0.203, 0.449, 1, c, ball)
      b(0.303 * s, 0.229, 0, 0.123, 0.424, 0.954, dark, soft)
      b(0.235 * s, 0.229, 0, 0.94, 0.424, 0.544, dark, ring).rotation.y = Math.PI / 2
    }
  } else if (/cell_phone|phone_wall/.test(id)) {
    const keys = /02a/.test(id)
    b(0, 0.5, 0, 1, 1, 0.81, c, soft)
    b(0, keys ? 0.705 : 0.518, 0.41, 0.865, keys ? 0.372 : 0.799, 0.062, 0x172630, soft)
    b(0, 0.943, 0.41, 0.33, 0.02, 0.079, dark)
    if (keys)
      for (let i = 0; i < 12; i++)
        b(((i % 3) - 1) * 0.259, 0.105 + Math.floor(i / 3) * 0.101, 0.446, 0.18, 0.06, 0.095, metal, soft)
    else face(0, 0.065, 0.428, 0.123, 0.054, 0.044, metal)
    if (id.includes('wall')) b(-0.38, 0.51, 0.54, 0.29, 0.769, 0.37, white, soft)
  } else if (id.includes('phone_vintage')) {
    b(0, 0.226, 0, 0.88, 0.452, 0.94, red, soft)
    const dial = (r, y, color) => (cyl(0, y, 0.12, r, 0.078, r, color).rotation.x = 0.35)
    dial(0.61, 0.478, dark)
    dial(0.54, 0.509, metal)
    dial(0.256, 0.555, red)
    circle(
      10,
      (x, z) =>
        (cyl(0.208 * x, 0.563 - 0.071 * z, 0.12 + 0.199 * z, 0.079, 0.028, 0.079, dark).rotation.x = 0.35),
    )
    for (const j of sides) b(j * 0.371, 0.698, -0.258, 0.25, 0.421, 0.376, red, soft)
    b(0, 0.839, -0.28, 0.94, 0.186, 0.26, red, soft)
  } else if (/printer|game_console|handdry/.test(id)) {
    b(0, 0.42, 0, 1, 0.84, 1, c, soft)
    b(0, 0.335, 0.49, 0.826, 0.151, 0.043, dark)
    b(0.313, 0.661, 0.51, 0.129, 0.049, 0.032, 0x559983)
    if (!id.includes('handdry')) {
      b(0, 0.865, 0, 0.97, 0.09, 0.99, t, soft)
      if (id.includes('printer')) {
        b(0, 0.277, 0.734, 0.79, 0.051, 0.49, white)
        if (id.includes('02')) b(0, 1.137, -0.317, 0.719, 0.536, 0.03, white).rotation.x = -0.31
      }
    }
  } else if (/boombox|radio_|amp_|speaker_ceiling/.test(id)) {
    const stereo = id.includes('boombox')
    b(0, 0.44, 0, 1, 0.88, 0.8, c, soft)
    for (const x of stereo ? [-0.29, 0.29] : [-0.137]) {
      face(x, 0.401, 0.43, stereo ? 0.354 : 0.587, 0.651, 0.1, dark)
      b(x, 0.401, 0.49, stereo ? 0.355 : 0.588, 0.641, 0.28, metal, ring)
      face(x, 0.401, 0.497, 0.126, 0.196, 0.042, t)
    }
    for (const y of [0.28, 0.6]) face(stereo ? 0 : 0.354, y, 0.449, 0.112, 0.132, 0.127, metal)
    if (stereo) {
      b(0, 1.058, 0, 0.705, 0.045, 0.114, dark)
      for (const j of sides) b(j * 0.33, 0.967, 0, 0.046, 0.19, 0.105, dark)
    }
  } else if (id.includes('tissue_box')) {
    b(0, 0.312, 0, 1, 0.624, 1, c, soft)
    b(0, 0.627, 0, 0.605, 0.02, 0.146, dark, ball)
    for (const j of sides) b(0.066 * j, 0.799, 0, 0.321, 0.393, 0.06, white, soft).rotation.z = -j * 0.337
  } else if (/toothpaste|paint_tube/.test(id)) {
    cyl(0, 0.48, 0.029, 0.862, 0.743, 0.838, c).rotation.x = -Math.PI / 2
    b(0, 0.48, -0.397, 1, 0.132, 0.14, t, soft)
    cyl(0, 0.48, 0.445, 0.423, 0.147, 0.564, white).rotation.x = Math.PI / 2
    b(0, 0.857, 0.036, 0.352, 0.067, 0.428, white, soft)
  } else if (/razor_disposable/.test(id)) {
    b(0, 0.413, 0, 0.186, 0.832, 0.568, dark, soft)
    b(0, 0.902, 0, 1, 0.19, 0.934, c, soft)
    for (const y of [0.88, 0.937]) b(0, y, 0.48, 0.906, 0.021, 0.032, metal)
  } else if (/scales_bathroom|mat_bathroom|card_tarot|sign_beware/.test(id)) {
    b(0, 0.5, 0, 1, 0.98, 1, c, soft)
    if (id.includes('scales')) {
      b(0, 0.996, -0.327, 0.306, 0.042, 0.162, dark)
      b(0, 1.024, -0.327, 0.237, 0.022, 0.114, 0x85978b)
    }
  } else if (/mug_brush|paint_brushes|pencil_pot|cutlery_can|utensils_holder|scent_sticks/.test(id)) {
    const scent = id.includes('scent')
    cyl(0, 0.209, 0, 0.841, 0.418, 0.842, c)
    cyl(0, 0.421, 0, 0.748, 0.012, 0.752, dark)
    circle(7, (x, z, a, i) => {
      const y = 0.35 + 0.055 * (i % 4),
        color = scent ? wood : [red, blue, wood, dark][i % 4]
      cyl(0.283 * x, 0.404 + y / 2, 0.282 * z, scent ? 0.036 : 0.074, y, 0.068, color).rotation.z = -0.31 * x
      if (!scent) b((0.283 + y * 0.15) * x, 0.399 + y, 0.282 * z, 0.108, 0.111, 0.104, metal, ball)
    })
  } else if (/knife_block/.test(id)) {
    b(0, 0.301, 0, 0.875, 0.599, 0.797, wood, soft).rotation.x = 0.271
    b(0, 0.044, 0, 1, 0.088, 1, dark)
    for (let i = 0; i < 5; i++) {
      const x = ((i % 3) - 1) * 0.266,
        z = i < 3 ? -0.15 : 0.229
      b(x, 0.616, z, 0.101, 0.237, 0.16, metal).rotation.x = 0.271
      b(x, 0.811, z + 0.061, 0.131, 0.357, 0.192, dark, soft).rotation.x = 0.271
    }
  } else if (
    /cup_travel|cup_slush|cup_plastic|cup_polystyrene|cup_peanut|drink_coffee|icecream_cup/.test(id)
  ) {
    const straw = id.includes('slush'),
      lid = /travel|drink_coffee/.test(id)
    const n = id.includes('icecream') ? Math.min(10, Math.max(1, Math.round((h / w) * 1.5))) : 1
    b(0, 0.456, 0, 0.943, 0.912, 0.943, c, cup)
    for (let i = 0; i < n; i++)
      cyl(0, 0.923 - (i * 0.804) / n, 0, 1 - (0.2 * i) / n, 0.041, 1 - (0.2 * i) / n, t)
    cyl(0, 0.947, 0, 0.879, 0.019, 0.879, lid ? dark : t)
    if (lid) cyl(0, 0.995, 0, 0.888, 0.093, 0.888, dark)
    if (straw) {
      b(0, 0.952, 0, 0.899, 0.308, 0.89, white, ball)
      cyl(0.107, 1.171, 0, 0.073, 0.422, 0.073, red).rotation.z = -0.232
      circle(10, (x, z, a) =>
        b(x * 0.411, 0.464, z * 0.411, 0.113, 0.889, 0.032, white).rotation.set(0.122, a, 0, 'YXZ'),
      )
    }
  } else if (
    /pot_roman|urn_|orn_bowl|decor_bowl|dog_foodtray|ashtray|candy_bowl|gold_cup|gold_chalice|bowl_singing|pot_pouri/.test(
      id,
    )
  ) {
    const foot = /chalice|candy|pot_roman_0[67]/.test(id)
    cyl(0, 0.054, 0, 0.696, 0.108, 0.696, t)
    if (foot) cyl(0, 0.279, 0, 0.179, 0.454, 0.179, c)
    b(0, foot ? 0.697 : 0.486, 0, 0.969, foot ? 0.52 : 0.881, 0.966, c, cup)
    cyl(0, 0.933, 0, 0.903, 0.02, 0.903, dark)
    hoop(0, 0.962, 0, 1, 0.395, 1, t)
    if (/candy|shells/.test(id))
      circle(10, (x, z, a, i) =>
        b(0.303 * x, 0.99, 0.303 * z, 0.16, 0.193, 0.156, [red, white, gold][i % 3], ball),
      )
  } else if (k === 'Boxes & Baskets' || k === 'Boxes & Jars' || /box_|tarot_deck/.test(id)) {
    const tray = /produce|cigar|packets|things/.test(id)
    if (tray) {
      b(0, 0.041, 0, 1, 0.081, 1, c)
      for (const s of sides) {
        b(0.469 * s, 0.391, 0, 0.061, 0.78, 1, c)
        b(0, 0.391, 0.469 * s, 0.94, 0.78, 0.061, c)
      }
      if (!/01b/.test(id))
        for (let i = 0; i < 9; i++)
          b(
            ((i % 3) - 1) * 0.279,
            0.657,
            (Math.floor(i / 3) - 1) * 0.28,
            0.246,
            0.655,
            0.246,
            /mango/.test(id) ? gold : /berry/.test(id) ? red : t,
            ball,
          )
    } else {
      b(0, 0.455, 0, 0.959, 0.91, 0.959, c, soft)
      b(0, 0.922, 0, 1, 0.156, 1, t, soft)
      b(0, 0.513, 0.484, 0.594, 0.306, 0.018, white)
      for (const y of [0.461, 0.55]) b(0, y, 0.501, 0.412, 0.035, 0.019, c)
      if (/tackle|trinket/.test(id)) b(0, 0.816, 0.515, 0.16, 0.243, 0.061, gold)
    }
  } else if (id.includes('orn_car')) {
    b(0, 0.321, 0, 0.961, 0.41, 0.909, c, soft)
    b(-0.054, 0.641, 0, 0.553, 0.4, 0.844, 0x344452, soft)
    b(-0.054, 0.871, 0, 0.534, 0.094, 0.844, c, soft)
    for (const j of sides) {
      b(0, 0.667, 0.425 * j, 0.045, 0.367, 0.048, c)
      b(0.478 * j, 0.284, 0, 0.046, 0.123, 0.948, metal)
      for (const v of sides) {
        face(0.319 * j, 0.225, 0.422 * v, 0.191, 0.45, 0.173, dark)
        face(0.319 * j, 0.225, 0.515 * v, 0.11, 0.236, 0.025, metal)
      }
    }
  } else if (/rubber_duck/.test(id)) {
    b(0, 0.325, 0, 1, 0.638, 0.89, 0xf4cf49, ball)
    b(0, 0.695, 0.186, 0.777, 0.591, 0.632, 0xf4cf49, ball)
    b(0, 0.627, 0.504, 0.479, 0.141, 0.344, 0xe67a28, ball)
    for (const j of sides) {
      b(j * 0.205, 0.778, 0.448, 0.091, 0.086, 0.083, dark, ball)
      b(j * 0.427, 0.334, -0.017, 0.254, 0.341, 0.58, gold, ball)
    }
  } else if (/pumpkin|jackolantern|mushroom/.test(id)) {
    if (id.includes('mushroom')) {
      cyl(0, 0.314, 0, 0.35, 0.628, 0.35, white)
      b(0, 0.705, 0, 1, 0.621, 1, c, ball)
    } else {
      circle(9, (x, z) => b(0.267 * x, 0.436, 0.267 * z, 0.471, 0.872, 0.471, c, ball))
      cyl(0, 0.889, 0, 0.116, 0.232, 0.114, wood).rotation.z = 0.205
    }
  } else if (/orn_crystal|orn_obelisk|orn_pyramid|excon_gem/.test(id)) {
    if (id.includes('ball')) {
      cyl(0, 0.082, 0, 0.828, 0.164, 0.828, wood)
      b(0, 0.571, 0, 1, 0.858, 1, c, ball)
    } else if (id.includes('pyramid'))
      b(0, 0.5, 0, 1, 1, 1, c, new T.CylinderGeometry(0, 0.7, 1, 4)).rotation.y = Math.PI / 4
    else {
      cyl(0, 0.374, 0, 1, 0.748, 1, c)
      b(0, 0.869, 0, 0.92, 0.262, 0.92, t, cone)
    }
  } else if (/trophy_generic|trophy_joh|trophy_wifa/.test(id)) {
    b(0, 0.073, 0, 0.78, 0.146, 0.781, dark, soft)
    b(0, 0.075, 0.392, 0.483, 0.086, 0.021, gold)
    cyl(0, 0.354, 0, 0.169, 0.427, 0.167, gold)
    b(0, 0.719, 0, 0.685, 0.428, 0.686, c, cup)
    hoop(0, 0.94, 0, 0.711, 0.292, 0.71, gold)
    for (const j of sides) b(0.339 * j, 0.713, 0, 0.319, 0.314, 0.68, gold, ring)
  } else if (/orn_stones|egg_brass|cannon_ball/.test(id)) {
    b(0, 0.5, 0, 1, 1, 1, c, ball)
  } else if (/bin_int|buoy_|paint_thinner|air_freshener/.test(id)) {
    cyl(0, 0.426, 0, 0.932, 0.851, 0.932, c)
    cyl(0, 0.849, 0, 1, 0.07, 1, t)
    cyl(0, 0.934, 0, 0.512, 0.138, 0.512, dark)
  } else if (k === 'Bottles' && id.includes('bottle') && !id.includes('row')) return 'vessel'
  else return 'block'
  return 'parts'
}
