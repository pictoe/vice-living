import * as T from 'three'
// Revolve closed cross sections to leave real openings in bowls, cups and paper rolls.
const sections = new Map()
function turn(points) {
  if (!sections.has(points)) {
    const a = points.split(' ').map((p) => new T.Vector2(...p.split(',').map(Number)))
    sections.set(points, new T.LatheGeometry(a, 32))
  }
  return sections.get(points)
}
const roof = new T.CylinderGeometry(0.115, 0.705, 1, 4)
const china = 0xeeeae2,
  chrome = 0xb6babe,
  shadow = 0x35373b,
  water = 0x89a4aa,
  sides = [-1, 1]
const rim = turn('.5,0 .5,.8 .46,1 .38,1 .36,.76 .36,0 .5,0')
const bowl = turn('0,0 .22,0 .37,.27 .47,.68 .5,.97 .48,1 .44,1 .4,.66 .32,.36 .18,.16 0,.16')
const roll = turn('.5,0 .5,1 .16,1 .16,0 .5,0')
const bottle = turn('0,0 .44,0 .5,.045 .5,.63 .48,.69 .26,.78 .19,.82 .18,1 0,1')
const cup = turn('0,0 .35,0 .42,.07 .5,1 .45,1 .37,.12 0,.12')
export function fixtures(o, b, soft, tube, ball, c, t, w, l, h) {
  const id = o.m,
    k = o.k
  const cyl = (x, y, z, a, e, f, color = chrome) => b(x, y, z, a, e, f, color, tube)
  const tap = (x, y, z, s = 1, color = chrome) => {
    cyl(x, y + 0.1 * s, z, 0.085 * s, 0.2 * s, 0.09 * s, color)
    b(x, y + 0.19 * s, z + 0.09 * s, 0.076 * s, 0.055 * s, 0.25 * s, color, soft)
    cyl(x, y + 0.16 * s, z + 0.19 * s, 0.072 * s, 0.06 * s, 0.075 * s, color)
    for (const j of sides) {
      cyl(x + j * 0.16 * s, y + 0.045 * s, z, 0.076 * s, 0.09 * s, 0.076 * s, color)
      b(x + j * 0.19 * s, y + 0.094 * s, z, 0.13 * s, 0.024 * s, 0.05 * s, color, soft)
    }
  }
  const rail = (x, y, z, len, d, color = chrome) => (cyl(x, y, z, d, len, d, color).rotation.z = Math.PI / 2)
  const plate = (x, y, z, width, height, depth, color) =>
    (cyl(x, y, z, width, depth, height, color).rotation.x = Math.PI / 2)
  const pump = (x, y, z, r, color) => {
    cyl(x, y + 0.035, z, r * 0.34, 0.07, r * 0.34, color)
    cyl(x, y + 0.105, z, r * 0.14, 0.08, r * 0.14, color)
    b(x + r * 0.22, y + 0.155, z, r * 0.72, 0.045, r * 0.21, color, soft)
    cyl(x + r * 0.52, y + 0.125, z, r * 0.1, 0.05, r * 0.12, color)
  }
  if (k === 'Toilets' && !id.includes('portable')) {
    const bidet = id.includes('bidet'),
      steel = id.includes('steel'),
      tank = /01b|public_toilet_01[ab]/.test(id),
      wall = id.includes('05'),
      color = steel ? chrome : china
    if (!wall) {
      cyl(0, 0.045, 0.02, 0.71, 0.09, 0.69, color)
      b(0, 0.18, 0.005, 0.57, 0.31, 0.51, color, soft)
    }
    b(0, 0.205, 0.11, 1, 0.26, 0.81, color, bowl)
    cyl(0, 0.283, 0.11, 0.54, 0.015, 0.46, water)
    b(0, 0.36, -0.27, 0.73, 0.18, 0.31, color, soft)
    if (bidet) tap(0, 0.45, -0.29, 1.1)
    else {
      const seat = /01[bcd]|05[bd]/.test(id) ? china : 0x555251
      b(0, 0.475, 0.12, 0.995, 0.046, 0.795, seat, rim)
      for (const j of sides) rail(0.235 * j, 0.505, -0.235, 0.16, 0.045)
      if (!tank && !id.includes('public') && !steel) {
        plate(0, 0.788, -0.3, 0.96, 0.6, 0.055, seat)
        b(0, 0.78, -0.25, 0.94, 0.058, 0.57, seat, rim).rotation.x = -Math.PI / 2
      }
      if (tank) {
        b(0, 0.65, -0.412, 0.94, 0.46, 0.23, color, soft)
        b(0, 0.887, -0.412, 0.99, 0.044, 0.25, color, soft)
        b(-0.32, 0.805, -0.285, 0.18, 0.036, 0.04, chrome, soft)
      } else if (!wall) {
        cyl(0, 0.7, -0.425, 0.08, 0.54, 0.06)
        cyl(0, 0.94, -0.425, 0.18, 0.13, 0.14)
        rail(0.14, 0.93, -0.425, 0.22, 0.042)
        if (id.includes('public')) b(0, 0.54, -0.49, 0.96, 1.08, 0.045, c, soft)
      }
    }
  } else if (k === 'Sinks') {
    const unit = id.includes('unit'),
      long = /sink_0[34]|ky34/.test(id) && w > 0.9,
      desk = unit || long,
      counter = /03d|07a/.test(id) ? shadow : china
    const count = w > 3 ? 5 : w > 2.25 ? 3 : w > 1.8 ? 2 : 1
    if (unit) {
      b(0, 0.405, 0, 0.97, 0.77, 0.91, c, soft)
      for (let i = 0; i < count * 2; i++) {
        const a = 0.96 / (count * 2),
          x = (i + 0.5) * a - 0.48
        b(x, 0.398, 0.46, a * 0.96, 0.69, 0.055, c)
        b(x, 0.39, 0.495, a * 0.81, 0.57, 0.02, t)
        b(x, 0.39, 0.509, a * 0.75, 0.53, 0.02, c)
        b(x + (i % 2 ? -0.32 : 0.32) * a, 0.595, 0.535, 0.07 * a, 0.13, 0.05, chrome, soft)
      }
    } else if (/sink_02|sink_05/.test(id)) {
      cyl(0, 0.36, 0, 0.27, 0.72, 0.32, c)
      cyl(0, 0.035, 0, 0.4, 0.07, 0.48, c)
    } else if (id.includes('04')) {
      for (const j of sides) for (const v of sides) cyl(j * 0.469, 0.39, v * 0.424, 0.019, 0.78, 0.042)
    } else if (!id.includes('01b')) {
      for (let i = 0; i < count; i++) {
        const x = (i + 0.5) / count - 0.5
        cyl(x, 0.51, 0, 0.08 / count, 0.44, 0.08)
        b(x, 0.32, -0.21, 0.08 / count, 0.071, 0.49, chrome, soft)
      }
    }
    if (desk) {
      for (const j of sides) b(0, 0.78, j * 0.434, 1, 0.136, 0.135, counter)
      for (let i = 0; i <= count; i++)
        b((i / count - 0.5) * 0.93, 0.78, 0, 0.09 / count, 0.136, 0.76, counter)
    }
    for (let i = 0; i < count; i++) {
      const x = (i + 0.5) / count - 0.5
      if (!desk) b(x, 0.795, -0.341, 0.77, 0.113, 0.22, china, soft)
      const square = long || id.includes('03b')
      if (square) {
        b(x, 0.693, 0.015, 0.94 / count, 0.05, 0.77, counter)
        for (const j of sides) {
          b(x + (j * 0.452) / count, 0.767, 0.014, 0.05 / count, 0.16, 0.766, counter)
          b(x, 0.767, 0.014 + j * 0.35, 0.91 / count, 0.16, 0.067, counter)
        }
      } else b(x, 0.615, 0.045, 0.996 / count, 0.245, 0.873, china, bowl)
      cyl(x, square ? 0.722 : 0.658, 0.02, 0.091 / count, 0.012, 0.08, shadow)
      tap(x, 0.844, -0.356, 0.88 / count ** 0.35)
    }
  } else if (k === 'Tubs & Showers' && /bath/.test(id)) {
    b(0, 0.087, 0, 0.96, 0.17, 0.95, china, soft)
    for (const j of sides) {
      b(j * 0.461, 0.476, 0, 0.073, 0.849, 0.98, china, soft)
      b(0, 0.476, j * 0.454, 0.96, 0.849, 0.09, china, soft)
      b(j * 0.461, 0.919, 0, 0.095, 0.07, 1, china, soft)
      b(0, 0.919, j * 0.454, 0.93, 0.07, 0.112, china, soft)
    }
    cyl(-0.32, 0.18, 0, 0.056, 0.02, 0.123)
    tap(-0.26, 0.95, -0.445, 0.63)
    if (id.includes('low')) b(0, 1.26, -0.505, 1, 0.67, 0.05, t)
  } else if (/mint_shower_01|beach_shower|wall_shower/.test(id)) {
    const beach = id.includes('beach'),
      wall = id.includes('wall'),
      d = beach ? 0.35 : 0.085
    if (!wall) {
      cyl(0, 0.48, -0.365, d, 0.96, d, beach ? c : chrome)
      for (const y of [0.14, 0.42, 0.85]) plate(0, y, -0.397, 0.21, 0.062, 0.177, chrome)
      rail(0, 0.22, -0.26, 0.85, 0.076)
      for (const j of sides) plate(j * 0.358, 0.22, -0.18, 0.15, 0.072, 0.19, chrome)
    }
    if (wall) plate(0, 0.92, -0.4, 0.33, 0.32, 0.12, chrome)
    b(0, 0.94, -0.059, 0.075, 0.041, 0.65, chrome, soft)
    cyl(0, 0.894, 0.245, 0.071, 0.1, 0.071)
    cyl(0, 0.825, 0.245, 0.745, 0.063, 0.455)
    cyl(0, 0.79, 0.245, 0.68, 0.014, 0.42, shadow)
    for (let i = -2; i <= 2; i++)
      for (let j = -2; j <= 2; j++)
        if (i * i + j * j < 6) cyl(i * 0.121, 0.78, 0.245 + j * 0.074, 0.038, 0.012, 0.026)
  } else if (k === 'Bathroom Things' && /faucet|bath_tap|bathroom_tap/.test(id) && !/bk04|nb15/.test(id)) {
    if (id.includes('bathroom_tap')) {
      cyl(-0.28, 0.35, 0, 0.085, 0.71, 0.17, shadow)
      for (let i = 0; i <= 12; i++) {
        const a = (i * Math.PI) / 12
        b(0.28 * Math.cos(a), 0.69 + 0.269 * Math.sin(a), 0, 0.089, 0.088, 0.165, shadow, ball)
      }
      cyl(0.28, 0.61, 0, 0.085, 0.17, 0.17, shadow)
      cyl(-0.56, 0.12, 0, 0.124, 0.24, 0.23, shadow)
    } else tap(0, 0, 0)
  } else if (/shower_basket/.test(id)) {
    for (const y of [0.02, 0.18, 0.315]) {
      for (const j of sides) {
        rail(0, y, j * 0.46, 0.97, 0.025)
        b(j * 0.47, y, 0, 0.025, 0.024, 0.93, chrome)
      }
    }
    for (let i = -4; i <= 4; i++) {
      b(i * 0.112, 0.025, 0, 0.02, 0.02, 0.95, chrome)
      for (const j of sides) cyl(i * 0.112, 0.17, j * 0.46, 0.019, 0.305, 0.02)
    }
    if (!/03a|02a/.test(id))
      for (let i = 0; i < 3; i++) {
        const x = (i - 1) * 0.29,
          y = [0.58, 0.95, 0.77][i]
        b(x, 0.04, 0, 0.274, y, 0.48, [0xe9dfca, 0x254262, 0x415434][i], bottle)
        cyl(x, y + 0.04, 0, 0.123, 0.07, 0.242, shadow)
      }
  } else if (/toiletroll/.test(id)) {
    if (id.includes('hold_03')) {
      b(0, 0.5, 0, 1, 1, 0.97, c, soft)
      plate(0, 0.53, 0.475, 0.81, 0.81, 0.11, t)
      plate(0, 0.53, 0.542, 0.165, 0.165, 0.03, shadow)
      b(0, 0.081, 0.51, 0.36, 0.15, 0.073, china)
    } else if (id.includes('hold')) {
      rail(0, 0.57, 0, 1, 0.12)
      for (const j of sides) {
        plate(j * 0.449, 0.57, -0.458, 0.116, 0.256, 0.084, chrome)
        b(j * 0.449, 0.57, -0.22, 0.047, 0.065, 0.48, chrome)
      }
      b(0.354, 0.57, 0, 0.654, 0.708, 0.82, china, roll).rotation.z = Math.PI / 2
      b(0, 0.325, 0.406, 0.695, 0.504, 0.017, china, soft)
    } else {
      const multi = id.includes('02')
      for (const [x, y, z] of multi
        ? [
            [-1, 0, 0],
            [0, 0, 0.79],
            [1, 0, 0],
            [-0.5, 1, 0.38],
            [0.5, 1, 0.38],
          ]
        : [[0, 0, 0]]) {
        b(x, y, z, 0.99, 0.99, 0.99, china, roll)
        b(x, y + 0.006, z, 0.319, 0.988, 0.319, 0x967858, roll)
      }
    }
  } else if (/plunger|toilet_brush/.test(id)) {
    const pl = id.includes('plunger')
    cyl(0, 0.59, 0, 0.141, 0.82, 0.141, pl ? 0x8c6041 : chrome)
    if (pl) {
      b(0, 0.083, 0, 0.94, 0.169, 0.94, 0x682f23, ball)
      cyl(0, 0.024, 0, 1, 0.048, 1, 0x59251b)
      cyl(0, 0.155, 0, 0.29, 0.082, 0.29, 0x682f23)
    } else {
      b(0, 0, 0, 1, id.includes('02') ? 0.63 : 0.32, 1, c, cup)
      cyl(0, 0.976, 0, 0.22, 0.044, 0.22, shadow)
      cyl(0, 0.44, 0, 0.176, 0.382, 0.176, chrome)
    }
  } else if (/toothbrush|cottonbuds/.test(id)) {
    if (/holder|cotton/.test(id)) {
      const buds = id.includes('cotton')
      b(0, 0, 0, 1, buds ? 0.69 : 0.54, 1, c, cup)
      for (let i = 0; i < (buds ? 14 : 3); i++) {
        const a = i * 2.4,
          x = Math.sin(a) * 0.32,
          z = Math.cos(a) * 0.32
        cyl(x, 0.64, z, 0.065, 0.63, 0.065, [china, 0x365279, shadow][i % 3]).rotation.z = -x * 0.39
        b(x * 1.33, 0.946, z, 0.102, 0.137, 0.111, china, buds ? ball : soft)
      }
    } else {
      b(0, 0.18, 0.132, 0.799, 0.36, 0.727, c, soft)
      b(0, 0.18, -0.286, 0.34, 0.265, 0.289, t, soft)
      b(0, 0.222, -0.43, 0.61, 0.34, 0.144, c, soft)
      for (let i = 0; i < 6; i++) b(0, 0.66, -0.49 + i * 0.023, 0.576, 0.547, 0.017, i % 3 ? china : water)
    }
  } else if (/soap_dish|soapdish|apt1_soap_/.test(id)) {
    if (!id.includes('apt1_soap_')) {
      b(0, 0.075, 0, 1, 0.15, 1, c, soft)
      for (const j of sides) {
        b(0, 0.159, 0.45 * j, 1, 0.231, 0.098, c, soft)
        b(0.45 * j, 0.159, 0, 0.098, 0.231, 0.859, c, soft)
      }
    }
    if (!id.includes('soapdish')) b(0, 0.315, 0, 0.754, 0.33, 0.72, 0xf4dfad, ball)
  } else if (
    k === 'Bathroom Things' &&
    /shampoo|conditioner|lotion|soap_bottle|cream_|aftershave|hair_|bottle_soap/.test(id)
  ) {
    const dispenser = /chichi|ultralux|lustre|soap_bottle|hair_01a/.test(id)
    const body = /soap_bottle|chichi|aftershave/.test(id) ? soft : tube
    b(0, 0.389, 0, 0.885, 0.778, 0.86, c, body)
    b(0, 0.405, 0.421, 0.613, 0.354, 0.028, china, soft)
    for (let i = 0; i < 3; i++)
      b(0, 0.471 - i * 0.055, 0.441, i ? 0.283 : 0.456, i ? 0.012 : 0.044, 0.01, i ? shadow : t)
    if (dispenser) pump(0, 0.778, 0, 0.93, t)
    else cyl(0, 0.836, 0, 0.673, 0.12, 0.67, t)
  } else if (/towel_ring/.test(id)) {
    b(0, 0.43, 0, 0.91, 0.095, 0.86, chrome, rim).rotation.x = Math.PI / 2
    plate(0, 0.915, -0.113, 0.175, 0.16, 0.25, chrome)
    if (id.endsWith('01a')) b(0, 0.026, 0.08, 0.394, 1, 0.083, c, soft)
  } else if (/towel_rail|bathroom_handrail/.test(id)) {
    for (const j of sides) {
      plate(0.45 * j, 0, -0.39, 0.092, 1, 0.16, chrome)
      b(0.45 * j, 0, -0.15, 0.041, 0.409, 0.54, chrome)
    }
    rail(0, 0, 0.093, 0.932, 0.061)
  } else if (k === 'Lanterns & Candles' && !/chinese|row|candelabra/.test(id)) {
    const lamp = /lamp_|lantern/.test(id),
      stand = id.includes('stick'),
      n = id.includes('candles') ? 3 : 1
    if (lamp) {
      b(0, 0.054, 0, 1, 0.108, 1, c, soft)
      for (const x of sides) for (const z of sides) b(0.398 * x, 0.429, 0.398 * z, 0.065, 0.68, 0.065, c)
      b(0, 0.752, 0, 1, 0.059, 1, c)
      b(0, 0.834, 0, 0.677, 0.167, 0.677, c, roof).rotation.y = Math.PI / 4
      b(0, 0.92, 0, 0.235, 0.046, 0.185, chrome, rim).rotation.x = Math.PI / 2
    } else if (stand) {
      cyl(0, 0.04, 0, 1, 0.08, 1, c)
      cyl(0, 0.139, 0, 0.517, 0.146, 0.517, t)
      cyl(0, 0.445, 0, 0.183, 0.586, 0.183, c)
      cyl(0, 0.743, 0, 0.552, 0.072, 0.552, t)
    }
    for (let i = 0; i < n; i++) {
      const base = lamp ? 0.106 : stand ? 0.775 : 0,
        y = (lamp ? 0.397 : stand ? 0.225 : 1) * (1 - 0.19 * i),
        r = lamp || stand ? 0.396 : 1,
        x = i - (n - 1) / 2,
        z = i === 1 ? 0.53 : 0
      cyl(x, base + y / 2, z, r, y, r, lamp ? china : c)
      cyl(x, base + y, z, r * 0.788, 0.016, r * 0.788, lamp ? 0xffda8a : china)
      cyl(x, base + y + 0.038, z, r * 0.041, 0.076, r * 0.041, shadow)
      if (lamp) b(x, base + y + 0.073, z, 0.109, 0.143, 0.109, 0xffb44d, ball)
    }
  } else if (k === 'Plates & Glasses' && /glass_/.test(id)) {
    const stem = /wine|brandy|champagne|cocktail_01/.test(id),
      martini = id.includes('cocktail_01'),
      tint = 0xb1c8cc
    const bottom = stem ? 0.466 : 0
    if (stem) {
      cyl(0, 0.021, 0, 0.805, 0.042, 0.805, tint)
      cyl(0, 0.263, 0, 0.077, 0.487, 0.077, tint)
    }
    const shape = martini
      ? turn('0,0 .055,0 .5,1 .47,1 0,.086')
      : stem
        ? turn('0,0 .3,.067 .48,.29 .5,.536 .386,1 .349,1 .452,.522 .43,.31 .278,.132 0,.06')
        : cup
    b(0, bottom, 0, 1, 1 - bottom, 1, tint, shape)
    if (/01b|03b|brandy|orng/.test(id))
      cyl(
        0,
        bottom + (1 - bottom) * 0.33,
        0,
        0.802,
        (1 - bottom) * 0.358,
        0.802,
        id.includes('orng') ? 0xd6913b : 0x6b3032,
      )
  } else if (k === 'Plates & Glasses' && /cup_coffee|espresso|cup_mug|cup_cafecito/.test(id)) {
    const saucer = /coffee|espresso/.test(id) && /01[bef]/.test(id),
      mug = id.includes('mug'),
      r = saucer ? 0.61 : 1
    if (saucer) {
      b(0, 0, 0, 1, 0.133, 1, china, bowl)
      b(0.32, 0.122, 0.072, 0.04, 0.029, 0.644, chrome, soft).rotation.y = -0.329
      b(0.23, 0.122, 0.327, 0.119, 0.046, 0.196, chrome, ball)
    }
    const y = saucer ? 0.041 : 0
    b(0, y, 0, r, 1, r, mug ? c : china, mug ? cup : bowl)
    b(r * 0.482, y + 0.61, 0.041, r * 0.383, 0.096, 0.597, mug ? c : china, rim).rotation.x = Math.PI / 2
    if (!mug && !/01[ab]/.test(id))
      cyl(0, y + 0.833, 0, r * 0.831, 0.034, r * 0.831, /01[cf]/.test(id) ? 0xc08c60 : 0x48291c)
    if (mug && !/cup_mug_0/.test(id)) {
      b(0, 0.468, 0.462, 0.378, 0.361, 0.033, t, soft)
      b(0, 0.468, 0.484, 0.23, 0.114, 0.018, china)
    }
  } else if (k === 'Plates & Glasses' && /^(prop_am_)?(bowl_|plate_0|plate_saucer)/.test(id)) {
    b(0, 0, 0, 1, 1, 1, c, bowl)
    if (id.includes('fruit_02'))
      for (let i = 0; i < 7; i++)
        b(
          0.284 * Math.sin(i),
          0.89 + 0.121 * (i % 2),
          0.284 * Math.cos(i),
          0.26,
          0.672,
          0.257,
          [0xb54028, 0xe6ae44, 0x879c46][i % 3],
          ball,
        )
  } else if (k === 'Pots & Pans' && /fork_|spoon_|knife_(chef|butter|fish|vegetable|01)|ladle_/.test(id)) {
    const knife = id.includes('knife'),
      fork = id.includes('fork'),
      grip = /chef|vegetable|ladle/.test(id)
    b(0, 0.132, 0.195, knife ? 0.398 : 0.292, 0.236, 0.607, grip ? 0x533a28 : chrome, soft)
    if (grip) for (const z of [0.087, 0.362]) cyl(0, 0.26, z, 0.084, 0.03, 0.022)
    if (fork) {
      b(0, 0.139, -0.179, 1, 0.218, 0.156, chrome, soft)
      for (let i = 0; i < 4; i++)
        b((i - 1.5) * 0.279, 0.186, -0.374, 0.13, 0.174, 0.265, chrome, soft).rotation.x = 0.36
    } else if (knife) {
      b(-0.118, 0.124, -0.258, 0.702, 0.091, 0.328, chrome, soft)
      b(-0.12, 0.125, -0.414, 0.702, 0.091, 0.197, chrome, ball)
      b(0.232, 0.125, -0.238, 0.051, 0.066, 0.286, china)
    } else b(0, 0, -0.307, 1, 0.498, 0.417, chrome, bowl)
  } else if (k === 'Computers & Phones' && /camera_(analog|digital|action)/.test(id)) {
    b(0, 0.428, -0.215, 1, 0.764, 0.498, c, soft)
    b(-0.36, 0.422, 0.031, 0.237, 0.68, 0.206, shadow, soft)
    b(0, 0.884, -0.22, 0.334, 0.232, 0.331, shadow, soft)
    cyl(-0.331, 0.849, -0.218, 0.139, 0.132, 0.171, chrome)
    for (const [z, size, color] of [
      [0.08, 0.569, shadow],
      [0.215, 0.51, chrome],
      [0.325, 0.523, shadow],
      [0.413, 0.441, chrome],
      [0.451, 0.398, shadow],
      [0.467, 0.295, 0x243846],
    ])
      plate(0.076, 0.444, z, size, size * 1.26, 0.096, color)
    plate(0.124, 0.51, 0.519, 0.059, 0.069, 0.008, water)
  } else if (k === 'Boxes & Jars' && /jar_|coffee_tin|icecream_pot/.test(id) && !/row|jars/.test(id)) {
    cyl(0, 0.441, 0, 0.943, 0.881, 0.943, c)
    cyl(0, 0.884, 0, 0.808, 0.086, 0.808, chrome)
    cyl(0, 0.953, 0, 1, 0.094, 1, t)
    b(0, 0.437, 0.461, 0.569, 0.359, 0.041, china, soft)
    for (const y of [0.361, 0.482]) b(0, y, 0.485, 0.384, 0.046, 0.017, t)
  } else return false

  return true
}
