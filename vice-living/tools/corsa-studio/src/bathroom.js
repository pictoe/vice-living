import * as T from 'three'
const steel = 0xa1a7ac,
  black = 0x21262a,
  ivory = 0xf3efe3,
  blue = 0x294575,
  sides = [-1, 1]
const loop = new T.TorusGeometry(0.46, 0.04, 10, 40)
const bend = new T.TorusGeometry(0.4, 0.081, 12, 28, Math.PI)
const drum = new T.CylinderGeometry(0.5, 0.5, 1, 32)
const slope = new T.CylinderGeometry(0.5, 0.304, 1, 32)
const flare = new T.CylinderGeometry(0.294, 0.5, 1, 32)
const cap = new T.CylinderGeometry(0.094, 0.455, 1, 24)
const cosmetics = new T.LatheGeometry(
  [
    [0, 0],
    [0.415, 0],
    [0.49, 0.023],
    [0.5, 0.13],
    [0.497, 0.76],
    [0.47, 0.85],
    [0.39, 0.916],
    [0.22, 0.97],
    [0.22, 1],
    [0, 1],
  ].map(([r, y]) => new T.Vector2(r, y)),
  32,
)
const detergent = new T.LatheGeometry(
  [
    [0, 0],
    [0.43, 0],
    [0.5, 0.054],
    [0.482, 0.29],
    [0.405, 0.58],
    [0.484, 0.74],
    [0.456, 0.83],
    [0.31, 0.914],
    [0.172, 0.954],
    [0.172, 1],
    [0, 1],
  ].map(([r, y]) => new T.Vector2(r, y)),
  32,
)
// Bathroom-specific parts run before general furniture and photo-outline rules.
// The editor normalizes each assembly to the original catalog bounds.
export function bathroom(o, b, soft, ball, c, t, w, l, h) {
  const m = o.m
  const post = (x, y, z, r, height, color = steel) => b(x, y, z, r, height, r, color, drum)
  const face = (x, y, z, r, depth, color = steel) => (post(x, y, z, r, depth, color).rotation.x = Math.PI / 2)
  const rod = (x, y, z, r, width, color = steel) => (post(x, y, z, r, width, color).rotation.z = Math.PI / 2)
  const label = (x, y, z, width, height, paper, ink) => {
    b(x, y, z, width, height, 0.019, paper, soft)
    for (const [dy, len, thick] of [
      [0.235, 0.69, 0.109],
      [0.016, 0.49, 0.048],
      [-0.13, 0.58, 0.044],
      [-0.26, 0.36, 0.043],
    ])
      b(x, y + dy * height, z + 0.012, width * len, height * thick, 0.011, ink)
  }
  if (/soap_dish_|soapdish|apt1_soap_/.test(m)) {
    if (!m.includes('apt1_soap_')) {
      b(0, 0.06, 0, 1, 0.12, 1, ivory, soft)
      for (const j of sides) {
        b(0, 0.147, 0.46 * j, 1, 0.233, 0.079, ivory, soft)
        b(0.46 * j, 0.147, 0, 0.08, 0.233, 0.84, ivory, soft)
      }
      for (let i = -2; i <= 2; i++) b(i * 0.145, 0.135, 0, 0.036, 0.047, 0.708, steel, soft)
    }
    if (!m.includes('soapdish')) {
      b(0, 0.317, 0, 0.753, 0.296, 0.65, 0xe7d7a7, soft)
      b(0, 0.466, 0, 0.338, 0.012, 0.259, 0xcebe99, ball)
      b(0, 0.47, 0, 0.302, 0.014, 0.211, 0xf7e9c7, ball)
    }
    return true
  }
  if (m.includes('toothpaste')) {
    b(0, 0, 0.024, 0.82, 0.777, 0.711, 0xb33832, slope).rotation.x = Math.PI / 2
    b(0, 0, -0.369, 1, 0.104, 0.061, 0xc6afa8)
    b(0, 0, 0.412, 0.744, 0.115, 0.643, ivory, flare).rotation.x = Math.PI / 2
    face(0, 0, 0.509, 0.396, 0.119, ivory)
    b(0, 0.336, 0.024, 0.398, 0.052, 0.47, ivory, soft).rotation.x = -0.135
    for (const x of [-0.092, 0.01, 0.112])
      b(x, 0.369, 0.021, 0.046, 0.014, 0.241, 0x902e23).rotation.x = -0.135
    return true
  }
  if (m.includes('toothbrush') && !m.includes('holder')) {
    const color = m.includes('bk04') ? 0xb18954 : 0xe03d35
    b(0, 0.156, 0.168, 0.725, 0.274, 0.645, color, soft)
    b(0, 0.296, 0.18, 0.363, 0.042, 0.429, black, soft)
    b(0, 0.219, -0.231, 0.34, 0.201, 0.293, color, soft).rotation.x = 0.41
    b(0, 0.3, -0.433, 0.648, 0.229, 0.158, color, soft)
    for (let i = 0; i < 7; i++)
      for (const x of [-0.156, 0.156]) {
        b(x, 0.626, -0.493 + i * 0.021, 0.233, i % 3 ? 0.481 : 0.589, 0.016, i % 3 ? ivory : blue)
      }
    return true
  }
  if (m.includes('toothbrush_holder') || m.includes('cottonbuds')) {
    const buds = m.includes('cotton')
    const n = buds ? 19 : 2,
      r = buds ? 0.607 : 0.513
    post(0, r / 2, 0, 0.887, r, buds ? 0xb8afa5 : ivory)
    post(0, r, 0, 0.814, 0.018, black)
    b(0, r, 0, 0.873, 0.885, 0.419, steel, loop).rotation.x = Math.PI / 2
    if (buds) label(0, 0.285, 0.437, 0.493, 0.265, ivory, black)
    for (let i = 0; i < n; i++) {
      const a = i * 2.4,
        x = buds ? Math.sin(a) * 0.302 : (i - 0.5) * 0.427,
        z = buds ? Math.cos(a) * 0.302 : (i - 0.5) * 0.158
      const top = 0.931 - (i % 4) * 0.038,
        shaft = top - r
      const tint = buds ? ivory : i ? 0xa14b47 : blue
      b(
        x,
        r + shaft / 2,
        z,
        buds ? 0.033 : 0.111,
        shaft * 1.11,
        buds ? 0.033 : 0.092,
        tint,
        drum,
      ).rotation.z = -x * 1.12
      const edge = x + shaft * 0.55 * Math.sin(x * 1.12)
      b(
        edge,
        top,
        z,
        buds ? 0.072 : 0.143,
        0.091,
        buds ? 0.072 : 0.113,
        buds ? ivory : tint,
        buds ? ball : soft,
      )
      if (!buds)
        for (let j = 0; j < 4; j++) b(edge, top - 0.033 + 0.023 * j, z + 0.091, 0.119, 0.018, 0.081, ivory)
    }
    return true
  }
  if (m.includes('toiletroll_hold_03')) {
    const single = m.endsWith('03b')
    const tint = m.endsWith('03c') ? ivory : 0x344568
    if (!single) b(0, 0.5, 0, 0.63, 0.921, 0.761, tint, soft)
    for (const x of single ? [0] : [-0.318, 0.318]) {
      face(x, 0.5, 0, 1, 0.779, tint)
      face(x, 0.5, 0.398, 0.812, 0.029, tint)
      face(x, 0.5, 0.425, 0.159, 0.052, black)
      face(x, 0.5, 0.453, 0.083, 0.016, steel)
    }
    b(0, 0.082, 0.237, 0.653, 0.075, 0.308, black, soft)
    b(0, 0.003, 0.224, 0.561, 0.139, 0.051, ivory)
    return true
  }
  if (m.includes('handdry')) {
    b(0, 0.525, 0, 1, 0.949, 0.667, c, soft)
    if (m.includes('01a')) {
      face(-0.115, 0.439, 0.337, 0.484, 0.165, steel)
      face(-0.115, 0.439, 0.434, 0.334, 0.056, black)
      face(0.298, 0.459, 0.349, 0.154, 0.09, steel)
      for (let i = -2; i <= 2; i++) b(i * 0.092, 0.838, 0.342, 0.056, 0.084, 0.032, black)
    } else {
      b(0, 0.723, 0.316, 0.805, 0.305, 0.119, black, soft)
      b(0, 0.636, 0.412, 0.884, 0.239, 0.119, ivory, soft)
      b(0, 0.281, 0.336, 0.683, 0.047, 0.048, black)
    }
    return true
  }
  if (/shampoo|conditioner|lotion|cream_parable|soap_bottle|bottle_soap|aftershave|bottles_hair/.test(m)) {
    const soap = m.includes('soap_bottle'),
      jar = m.includes('parable_01'),
      spray = m.includes('hair_01a'),
      hair = m.includes('hair_01b'),
      drop = /parable_02|ultralux/.test(m),
      pump = /chichi|specialiste|conditioner_lustre|soap_bottle/.test(m),
      sq = /aftershave|chichi|soap_bottle_02/.test(m),
      squeeze = /shampoo_01a/.test(m),
      wash = m.includes('soap_dishes')
    const body = wash
      ? 0x99bc3b
      : hair
        ? black
        : spray
          ? 0xc8d1bb
          : jar
            ? 0x333538
            : soap
              ? m.endsWith('02a')
                ? ivory
                : m.endsWith('01b')
                  ? 0x97455d
                  : 0x296587
              : m.includes('chichi')
                ? m.includes('shampoo')
                  ? 0x325fb4
                  : 0x705888
                : m.includes('ultralux')
                  ? 0x1c344f
                  : squeeze
                    ? 0x742e53
                    : m.includes('lustre')
                      ? 0xc5d7ce
                      : c
    const top = jar ? 0.685 : pump ? 0.772 : spray ? 0.739 : drop ? 0.805 : 0.877
    const lid = soap || wash || m.includes('chichi') ? ivory : hair ? 0x17171a : black
    if (squeeze) {
      b(0, 0.54, 0, 0.975, 0.835, 0.57, body, slope)
      b(0, 0.968, 0, 1, 0.05, 0.102, body)
      post(0, 0.073, 0, 0.47, 0.146, black)
    } else if (sq) b(0, top / 2, 0, 0.844, top, 0.679, body, soft)
    else if (jar || hair || drop) post(0, top / 2, 0, 0.862, top, body)
    else b(0, 0, 0, 0.92, top, 0.89, body, wash ? detergent : cosmetics)
    if (pump) {
      post(0, 0.79, 0, 0.41, 0.079, lid)
      post(0, 0.878, 0, 0.145, 0.105, steel)
      post(0, 0.943, 0, 0.276, 0.048, lid)
      b(0.254, 0.951, 0, 0.617, 0.041, 0.185, lid, soft)
      b(0.533, 0.931, 0, 0.117, 0.061, 0.173, lid, soft).rotation.z = -0.32
    } else if (spray) {
      post(0, 0.778, 0, 0.412, 0.102, black)
      b(0, 0.889, 0, 0.834, 0.134, 0.413, black, soft)
      b(0.272, 0.79, 0, 0.128, 0.187, 0.124, black, soft).rotation.z = 0.379
      rod(0.445, 0.904, 0, 0.118, 0.144, ivory)
    } else if (drop || wash) {
      post(0, top + 0.031, 0, 0.514, 0.071, lid)
      b(0, top + 0.111, 0, 0.36, 0.094, 0.36, lid, cap)
      post(0, top + 0.174, 0, 0.084, 0.054, lid)
    } else if (!squeeze) {
      post(0, top + 0.014, 0, jar ? 0.857 : 0.451, 0.029, steel)
      post(0, (1 + top) / 2 + 0.009, 0, jar ? 0.9 : hair ? 0.74 : 0.586, 1 - top, lid)
    }
    label(
      0,
      top * 0.493,
      sq ? 0.344 : squeeze ? 0.249 : jar || drop || hair ? 0.436 : wash ? 0.412 : 0.448,
      sq ? 0.554 : 0.476,
      top * 0.431,
      jar ? 0x777b77 : ivory,
      body === ivory ? black : blue,
    )
  } else if (/towel_hook/.test(m)) {
    const square = m.endsWith('01c')
    if (square) b(0, 0.46, -0.288, 0.56, 0.536, 0.466, steel)
    else face(0, 0.443, -0.406, 0.711, 0.126, steel)
    face(0, 0.443, -0.279, 0.402, 0.19, black)
    face(0, 0.443, 0.03, 0.265, 0.643, steel)
    if (m.endsWith('01a')) face(0, 0.443, 0.353, 0.481, 0.147, steel)
    else b(0, 0.672, 0.356, 0.194, 0.61, 0.172, steel, square ? undefined : drum)
    if (m.endsWith('01f')) b(0, 0.191, 0.223, 0.153, 0.516, 0.145, black, soft).rotation.x = -0.594
  } else if (/towel_roll/.test(m)) {
    const loose = m.endsWith('03a')
    face(0, 0, 0, 0.991, 2.5, ivory)
    for (let i = 0; i < 9; i++) face(0, 0, -1.14 + i * 0.285, 1, 0.126, 0x474640)
    for (const j of sides) for (let r of [0.28, 0.59, 0.889]) b(0, 0, j * 1.251, r, r, 0.259, 0x938e84, loop)
    if (loose) b(0.844, -0.418, 0, 1.042, 0.136, 2.444, ivory, soft)
  } else if (/towel_rail_wall|bathroom_handrail/.test(m)) {
    const rack = m.endsWith('04a'),
      ladder = m.endsWith('03a')
    for (const j of sides) {
      for (const y of ladder ? [0, 1.4] : [0]) {
        face(j * 0.457, y, -0.177, 0.081, 0.029)
        face(j * 0.457, y, -0.081, 0.033, 0.192)
      }
      if (ladder) post(j * 0.457, 0.7, 0, 0.036, 1.48)
      if (rack) post(j * 0.457, 0.068, 0, 0.028, 0.154)
    }
    for (const y of ladder ? [0, 0.28, 0.56, 0.84, 1.12, 1.4] : [0]) rod(0, y, 0, 0.031, 0.946)
    if (rack) {
      for (let i = 0; i < 5; i++) rod(0, 0.131, -i * 0.058, 0.022, 0.94)
      for (const j of sides) face(j * 0.455, 0.13, -0.117, 0.025, 0.254)
    }
  } else if (/towel_pile/.test(m)) {
    const n = Number(m.match(/pile_(\d)/)[1])
    for (let i = 0; i < n; i++) {
      const x = ((i % 2) - 0.5) * 0.038,
        y = (i + 0.5) / n
      b(x, y, 0, 0.954, 0.924 / n, 0.966, c, soft)
      b(x, y, 0.481, 0.875, 0.071 / n, 0.019, black)
      for (const j of sides) b(x + j * 0.368, y, 0.489, 0.033, 0.757 / n, 0.012, t)
    }
  } else if (/towel_ring/.test(m)) {
    face(0, 0.93, -0.067, 0.228, 0.205)
    b(0, 0.498, 0.043, 0.982, 0.982, 0.958, steel, loop)
    if (m.endsWith('01a')) {
      b(0, -0.865, 0.105, 0.68, 1.91, 0.157, c, soft)
      for (const y of [-1.6, -1.69]) b(0, y, 0.184, 0.663, 0.039, 0.02, t)
    }
  } else if (o.k === 'Towels') {
    const hanging = h > Math.min(w, l) * 1.68
    if (hanging) {
      b(0, 0.56, -0.235, 1, 0.878, 0.474, c, soft)
      b(0, 0.5, 0.237, 1, 1, 0.493, c, soft)
      for (const y of [0.08, 0.116, 0.888]) b(0, y, 0.484, 0.993, 0.015, 0.012, t)
      for (const x of [-0.32, 0.03, 0.31]) b(x, 0.499, 0.471, 0.027, 0.994, 0.049, c, soft)
    } else {
      b(0, 0.49, 0, 0.992, 0.963, 0.992, c, soft)
      for (const j of sides) for (const z of [0.382, 0.43]) b(0, 0.981, j * z, 0.975, 0.038, 0.024, t)
    }
  } else if (/mint_mat_bathroom|mint_bathmat/.test(m)) {
    b(0, 0.5, 0, 1, 1, 1, c, soft)
    for (const j of sides) {
      b(j * 0.454, 1, 0, 0.018, 0.033, 0.918, t)
      b(0, 1, j * 0.454, 0.918, 0.033, 0.018, t)
    }
  } else if (/bath_cabinet|bathroom_worktop|bathroom_shelving/.test(m)) {
    if (m.includes('shelving')) {
      for (const x of sides) for (const z of sides) post(x * 0.471, 0.5, z * 0.457, 0.048, 1, c)
      for (let i = 0; i < 6; i++) b(0, 0.041 + i * 0.185, 0, 1, 0.042, 0.98, t)
    } else if (m.includes('worktop')) {
      b(0, 0.944, 0, 1, 0.106, 1, ivory)
      for (const j of sides) {
        b(j * 0.318, 0.443, 0, 0.323, 0.878, 0.875, c)
        for (let i = 0; i < 4; i++) b(j * 0.318, 0.17 + i * 0.203, 0.448, 0.303, 0.182, 0.046, t)
      }
    } else {
      b(0, 0.5, 0, 1, 1, 0.895, c, soft)
      b(0, 0.534, 0.463, 0.875, 0.837, 0.052, 0x98a8ab)
      b(0, 0.081, 0.497, 0.875, 0.066, 0.089, steel)
    }
  } else if (m.includes('birdbath')) {
    post(0, 0.061, 0, 0.569, 0.12, c)
    post(0, 0.437, 0, 0.171, 0.711, c)
    b(0, 0.832, 0, 1, 0.258, 1, c, slope)
    post(0, 0.961, 0, 0.866, 0.02, 0x7f9caa)
  } else if (m.includes('laundrybasket')) {
    post(0, 0.412, 0, 0.959, 0.824, c)
    post(0, 0.83, 0, 0.915, 0.018, black)
    for (let i = 0; i < 10; i++) post(0, 0.022 + i * 0.092, 0, 1, 0.022, t)
    if (m.endsWith('01a')) {
      post(0, 0.874, 0, 1, 0.065, 0xc8a884)
      post(0, 0.93, 0, 0.137, 0.071, black)
    }
  } else if (/bath_tap|bathroom_tap|faucet|shower_tap/.test(m)) {
    if (/bk04|nb15|shower_tap/.test(m)) {
      const tall = m.includes('bk04')
      if (tall) b(0, 0.5, 0, 0.486, 1, 0.096, steel, soft)
      else face(0, 0.5, 0, 1, 0.084)
      for (const y of tall ? [0.232, 0.47, 0.716] : m.includes('nb15') ? [0.289, 0.707] : [0.5]) {
        face(0, y, 0.108, 0.241, 0.169, black)
        face(0, y, 0.201, 0.222, 0.115)
        b(0.092, y, 0.269, 0.297, 0.071, 0.066, steel, soft)
      }
    } else if (m.includes('bathroom_tap')) {
      post(0, 0.325, -0.325, 0.089, 0.65, black)
      b(0, 0.65, 0, 0.78, 0.822, 0.589, black, bend).rotation.y = -Math.PI / 2
      post(0, 0.606, 0.325, 0.089, 0.139, black)
      for (const j of sides) {
        post(0.335 * j, 0.106, -0.325, 0.122, 0.212, black)
        b(j * 0.407, 0.217, -0.325, 0.236, 0.041, 0.05, black, soft)
      }
    } else {
      const single = m.endsWith('faucet_01a'),
        wall = m.includes('ky35')
      for (const j of single ? [0] : sides) {
        if (wall) face(0.348 * j, 0.183, 0, 0.259, 0.217)
        else post(0.348 * j, 0.172, 0, 0.19, 0.344)
        post(0.348 * j, 0.357, 0, 0.218, 0.069, black)
        post(0.348 * j, 0.45, 0, 0.234, 0.145)
        b(0.348 * j, 0.531, 0.081, 0.124, 0.056, 0.246, steel, soft)
      }
      if (!single) rod(0, 0.174, 0, 0.146, 0.736)
      post(0, 0.212, 0, 0.176, 0.359)
      b(0, 0.349, 0.317, 0.149, 0.133, 0.708, steel, soft)
      post(0, 0.269, 0.632, 0.132, 0.138)
      post(0, 0.199, 0.632, 0.113, 0.023, black)
    }
  } else if (/toilet_stall/.test(m)) {
    const n = w > 4 ? 4 : w > 2 ? 2 : 1
    for (let i = 0; i <= n; i++) {
      const x = i / n - 0.5
      b(x, 0.519, 0, 0.019, 0.878, 1, c)
      post(x, 0.5, 0.496, 0.024, 1, steel)
    }
    if (!/02a|05a/.test(m))
      for (let i = 0; i < n; i++) b((i + 0.5) / n - 0.5, 0.523, 0.491, 0.94 / n, 0.812, 0.026, t)
    b(0, 0.986, 0.49, 1, 0.028, 0.036, steel)
  } else return false
  return true
}
