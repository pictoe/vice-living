// Local coordinates in the catalog bounding box. The camera-facing side is +Z.
export function detailedShape(id, k, b, soft, tube, ball, tone, trim, w, l) {
  const iron = 0x27282a,
    walnut = 0x392a22,
    ivory = 0xede6d9,
    brass = 0xb39358,
    silver = 0xbfc0ba
  const sides = [-1, 1]
  const radial = (n, fn) => {
    for (let i = 0; i < n; i++) {
      const a = (i * 2 * Math.PI) / n
      fn(Math.sin(a), Math.cos(a), a, i)
    }
  }
  const feet = (height, c = iron) => {
    for (const x of sides) for (const z of sides) b(0.429 * x, height / 2, 0.423 * z, 0.044, height, 0.045, c)
  }
  if (id === 'prop_am_bed_king_02a' || /bed_double_02[ab]$/.test(id)) {
    const blanket = id.endsWith('02b') ? 0x697768 : ivory
    for (const s of sides) {
      b(s * 0.467, 0.164, 0, 0.04, 0.156, 0.91, walnut)
      for (const t of sides)
        b(s * 0.478, t < 0 ? 0.5 : 0.326, t * 0.468, 0.044, t < 0 ? 1 : 0.652, 0.049, walnut)
    }
    for (const s of sides) {
      b(0, s < 0 ? 0.588 : 0.412, s * 0.469, 0.951, s < 0 ? 0.783 : 0.445, 0.044, walnut)
      b(0, s < 0 ? 0.98 : 0.649, s * 0.469, 1, 0.04, 0.062, 0x513c2a)
    }
    b(0, 0.371, 0, 0.92, 0.29, 0.892, ivory, soft)
    b(0, 0.54, 0.09, 0.962, 0.131, 0.705, blanket, soft)
    b(0, 0.611, -0.203, 0.96, 0.046, 0.117, 0xd6ccbe, soft)
    for (const s of sides) {
      b(s * 0.224, 0.59, -0.351, 0.427, 0.162, 0.176, 0x55483e, soft).rotation.x = 0.24
      for (let i = 0; i < 11; i++)
        b(
          0.477 * s,
          0.398,
          0.12 + 0.055 * (i - 5),
          0.033,
          0.312 + (i % 3) * 0.032,
          0.065,
          blanket,
          soft,
        ).rotation.z = s * 0.04
    }
  } else if (/bed_(fold_02|double_04a)/.test(id)) {
    for (const s of sides) {
      b(s * 0.485, 0.46, 0, 0.03, 0.06, 1, iron)
      b(0, 0.46, s * 0.477, 1, 0.06, 0.04, iron)
      for (const t of sides) b(s * 0.464, 0.25, t * 0.45, 0.03, 0.5, 0.033, iron)
    }
    for (let i = 0; i < 5; i++) b(0, 0.464, (i - 2) * 0.17, 0.95, 0.034, 0.028, iron)
  } else if (/bed_(crib|bunker)/.test(id)) {
    const bunk = id.includes('bunker'),
      c = bunk ? iron : ivory
    for (const s of sides) for (const t of sides) b(s * 0.476, 0.5, t * 0.477, 0.047, 1, 0.045, c)
    for (const y of bunk ? [0.135, 0.725] : [0.36]) {
      b(0, y, 0, 0.98, 0.106, 0.976, bunk ? 0x566065 : 0xe4dbce, soft)
      for (const s of sides) {
        b(s * 0.476, 0.963, 0, 0.045, 0.06, 1, c)
        b(0, 0.963, s * 0.477, 1, 0.06, 0.045, c)
        if (!bunk)
          for (let i = 0; i < 11; i++) {
            b(s * 0.476, 0.64, (i - 5) * 0.08, 0.018, 0.59, 0.018, c)
            b((i - 5) * 0.08, 0.64, s * 0.477, 0.018, 0.59, 0.018, c)
          }
      }
    }
    if (bunk) for (let i = 0; i < 6; i++) b(0.476, 0.16 + i * 0.135, 0.31, 0.04, 0.018, 0.29, c)
  } else if (/modular_couches|sofa_curved/.test(id)) {
    const wide = id.includes('modular'),
      span = wide ? (id.endsWith('c') ? 5.2 : 3.12) : 1.67
    for (let i = 0; i < 14; i++) {
      const a = (i / 13 - 0.5) * span,
        s = Math.sin(a),
        c = Math.cos(a)
      b(
        0.39 * s,
        0.328,
        -0.385 * c,
        (0.412 * span) / 13,
        0.25,
        0.21,
        wide ? tone : 0xd6c39e,
        soft,
      ).rotation.y = -a
      b(
        0.46 * s,
        0.68,
        -0.46 * c,
        (0.472 * span) / 13,
        0.606,
        0.08,
        wide ? trim : 0xe2c9a1,
        soft,
      ).rotation.y = -a
      if (i % 2 === 0) b(0.39 * s, 0.12, -0.39 * c, 0.022, 0.24, 0.022, iron)
    }
  } else if (/sofa_(38|corner_|09a|bk04_01a|11a_3s)/.test(id)) {
    const straight = /38[ed]$|11a_3s/.test(id),
      mirrored = /09a_r|corner_03a|38c_l/.test(id)
    const width = straight ? 1 : Math.min(0.62, 1 / l),
      side = mirrored ? -1 : 1
    const count = /11a_3s/.test(id) ? 3 : Math.max(2, Math.round(w / 1.03))
    const c = /38|11a_3s/.test(id) ? 0xe0d8ce : id.includes('corner_02') ? 0xc9b798 : tone
    for (let i = 0; i < count; i++) {
      const x = (i + 0.5) / count - 0.5,
        z = width / 2 - 0.5
      b(x, 0.227, z, 0.995 / count, 0.197, width, c, soft)
      b(x, 0.388, z + 0.095 * width, 0.987 / count, 0.193, width * 0.81, c, soft)
      b(x, 0.613, -0.444, 0.993 / count, 0.579, 0.11, c, soft)
      b(x, 0.719, -0.5 + 0.188 * width, 0.954 / count, 0.537, 0.227 * width, c, soft).rotation.x = -0.137
      for (const t of sides) b(x, 0.073, z + t * width * 0.381, 0.021, 0.146, 0.04, iron)
    }
    if (!straight) {
      const depth = 1 - width,
        sw = Math.min(0.475, 1 / w)
      b(side * (0.5 - sw / 2), 0.231, width / 2, sw, 0.191, depth, c, soft)
      b(side * (0.5 - sw / 2), 0.384, width / 2, sw, 0.193, depth, c, soft)
      if (/corner|bk04/.test(id)) b(side * 0.46, 0.645, width / 2, 0.08, 0.606, depth, c, soft)
    }
    for (const s of sides) {
      b(s * 0.477, 0.468, -0.5 + width * 0.49, 0.046, 0.555, width * 0.977, c, soft)
      if (!id.includes('11a') && (!id.includes('38e') || s === 1))
        b(s * 0.399, 0.679, -0.5 + 0.47 * width, 0.123, 0.532, 0.16 * width, 0x302b28, soft).rotation.z =
          -s * 0.048
    }
  } else if (/table_coffee_27/.test(id)) {
    b(0, 0.431, 0, 0.477, 0.843, 0.477, iron, tube)
    radial(24, (x, z, a) => (b(x * 0.238, 0.432, z * 0.238, 0.035, 0.82, 0.026, 0x494542).rotation.y = a))
    b(0, 0.871, 0, 1, 0.074, 1, iron, tube)
    b(0, 0.953, 0, 1, 0.094, 1, 0xdfbf91, tube)
  } else if (/table_dining_08/.test(id)) {
    for (const s of sides)
      for (const t of sides) b(0.344 * s, 0.451, 0, 0.042, 0.976, 0.112, iron).rotation.x = t * 0.535
    b(0, 0.879, 0, 1, 0.101, 1, iron)
    for (let i = 0; i < 6; i++) b(0, 0.964, (i - 2.5) / 6, 1, 0.072, 0.163, i % 2 ? 0x916443 : 0xa47a55)
  } else if (/chair_stool_02/.test(id)) {
    for (const s of sides)
      for (const t of sides) {
        const leg = b(s * 0.358, 0.462, t * 0.358, 0.063, 0.929, 0.064, iron, tube)
        leg.rotation.x = -t * 0.17
        leg.rotation.z = s * 0.17
      }
    for (const s of sides) {
      b(s * 0.36, 0.414, 0, 0.053, 0.035, 0.728, iron)
      b(0, 0.414, s * 0.36, 0.73, 0.035, 0.053, iron)
    }
    b(0, 0.947, 0, 1, 0.106, 1, 0xe2c696, tube)
  } else if (/chair_wicker_(01|08)/.test(id)) {
    feet(0.45)
    const chair = id.includes('08'),
      c = chair ? 0x372826 : 0xd3c9ae
    b(0, 0.467, 0, 0.953, 0.115, 0.96, c, soft)
    b(0, 0.723, -0.41, 0.953, 0.527, 0.129, c, soft).rotation.x = -0.155
    if (chair) {
      b(0, 0.56, 0.05, 0.86, 0.121, 0.841, ivory, soft)
      b(0, 0.771, -0.303, 0.819, 0.426, 0.139, 0xa69a92, soft).rotation.x = -0.145
      for (const s of sides) b(s * 0.458, 0.632, -0.022, 0.082, 0.33, 0.895, c, soft)
    }
  } else if (id === 'prop_am_lounger_01b') {
    for (let i = 0; i < 5; i++) {
      const y = 0.44 + i * 0.127
      b(0, y, 0, 0.974, 0.08, 0.97, i % 2 ? 0x56473e : ivory, soft)
      for (const s of sides) {
        b(0.475 * s, y - 0.045, 0, 0.05, 0.048, 1, silver)
        for (const t of sides)
          b(s * 0.47, y - 0.234, t * 0.301, 0.044, 0.414, 0.022, silver).rotation.x = t * 0.19
        b(s * 0.47, y - 0.427, 0, 0.049, 0.046, 0.53, silver)
      }
    }
  } else if (id === 'prop_am_wardrobe_01a') {
    feet(0.08, silver)
    b(0, 0.503, -0.024, 0.957, 0.9, 0.923, 0xb9b4ac)
    for (const s of sides) {
      b(s * 0.231, 0.508, 0.449, 0.455, 0.848, 0.075, 0xd0cbc4)
      b(s * 0.231, 0.508, 0.489, 0.375, 0.779, 0.015, 0xc3bfb7)
      b(s * 0.042, 0.478, 0.496, 0.031, 0.021, 0.028, iron, ball)
      b(0, 0.508 + s * 0.456, 0, 1, 0.055, 1, ivory)
    }
  } else if (id === 'prop_am_bathtub_nm16_apt1b_01a') {
    b(0, 0.24, 0, 0.925, 0.475, 0.925, 0x3a3836)
    b(0, 0.49, 0, 0.944, 0.067, 0.944, ivory)
    b(0, 0.524, 0, 0.764, 0.019, 0.764, 0x98b0b2, tube)
    for (const s of sides) {
      b(0, 0.535, s * 0.455, 0.977, 0.073, 0.075, ivory)
      b(s * 0.455, 0.535, 0, 0.075, 0.073, 0.976, ivory)
    }
    b(0, 0.752, -0.477, 1, 0.496, 0.046, 0x796247)
    b(-0.477, 0.752, 0, 0.046, 0.496, 0.994, 0x796247)
    b(0, 0.647, 0.431, 0.042, 0.161, 0.042, silver, tube)
    b(0, 0.725, 0.392, 0.043, 0.047, 0.112, silver)
  } else if (/mint_counter_(surf|tattoo|drinks_marbles)/.test(id)) {
    const surf = id.includes('surf'),
      bar = id.includes('drinks'),
      c = bar ? 0xddd7c9 : 0xa0958a
    b(0, 0.443, 0, 0.967, 0.844, 0.887, surf ? iron : c)
    b(0, 0.895, 0, 1, 0.094, 1, bar ? 0x545256 : 0x986541)
    if (surf)
      for (let i = 0; i < 24; i++)
        b(
          (i - 11.5) / 25,
          0.458,
          0.451,
          0.038,
          0.725,
          0.042,
          [0x843937, 0x29414c, 0x94643d, 0x2f675e, 0x4b493d][i % 5],
        )
    else
      for (let i = -1; i <= 1; i++) {
        b(i * 0.315, 0.443, 0.458, 0.307, 0.768, 0.048, !bar && i === 0 ? walnut : c)
        b(i * 0.315, 0.745, 0.488, 0.117, 0.021, 0.022, iron)
      }
    b(0, 0.966, -0.462, 1, 0.068, 0.058, bar ? c : iron)
  } else if (id.includes('art_sculpture_01')) {
    b(0, 0.11, 0, 0.67, 0.22, 0.67, 0xbeb9af)
    b(0, 0.244, 0, 0.062, 0.105, 0.062, iron, tube)
    for (let i = 0; i < 7; i++)
      b(
        Math.sin(i * 1.57) * 0.161,
        0.343 + i * 0.096,
        Math.cos(i * 1.57) * 0.153,
        0.437,
        0.25,
        0.447,
        id.endsWith('a') ? 0x372021 : 0x817f77,
        ball,
      ).rotation.z = i * 0.71
  } else if (/lounger_(30|01)/.test(id)) {
    const striped = id.includes('30')
    for (const s of sides) {
      b(s * 0.469, 0.269, 0.113, 0.043, 0.049, 0.773, iron)
      for (const z of [-0.19, 0.439]) b(s * 0.464, 0.131, z, 0.039, 0.262, 0.02, iron)
    }
    for (let i = 0; i < 10; i++) {
      const c = striped && i % 2 ? 0x49372d : ivory,
        x = (i - 4.5) * 0.098
      b(x, 0.339, 0.146, 0.097, 0.115, 0.694, c, soft)
      b(x, 0.663, -0.341, 0.097, 0.722, 0.065, c, soft).rotation.x = -0.395
    }
  } else if (id.includes('light_globe_lamp')) {
    b(0, 0.089, 0, 0.653, 0.178, 0.653, iron, tube)
    b(0, 0.577, 0, 1, 0.846, 1, 0xffefd7, ball)
  } else if (id.includes('light_chandelier_01')) {
    b(0, 0.55, 0, 0.027, 0.9, 0.027, brass, tube)
    radial(10, (x, z, a, i) => {
      const r = i % 2 ? 0.412 : 0.268,
        y = i % 2 ? 0.338 : 0.22
      b((x * r) / 2, y - 0.094, (z * r) / 2, 0.022, 0.031, r, brass).rotation.y = a
      b(x * r, y, z * r, 0.163, 0.132, 0.163, 0xffedc4, tube)
      b(x * r, y + 0.063, z * r, 0.173, 0.023, 0.173, brass, tube)
      if (i % 2)
        b(x * 0.195, 0.583, z * 0.195, 0.012, 0.808, 0.012, brass, tube).rotation.set(-0.48, a, 0, 'YXZ')
    })
  } else if (id.includes('pooltable_light')) {
    for (const s of sides) b(0, 0.591, s * 0.338, 0.025, 0.818, 0.01, iron)
    b(0, 0.103, 0, 1, 0.206, 1, 0x23473b)
    b(0, 0.206, 0, 0.523, 0.046, 0.952, brass)
    b(0, 0.012, 0, 0.888, 0.023, 0.926, 0xffe4aa)
  } else if (id.includes('firepit')) {
    const wide = id.includes('05')
    b(0, 0.393, 0, 0.971, 0.786, 0.959, wide ? iron : 0x575451)
    b(0, 0.79, 0, 0.926, 0.032, 0.915, 0x221f1d)
    for (const s of sides) {
      b(0.455 * s, 0.871, 0, 0.09, 0.258, 1, wide ? silver : 0xc5b394)
      b(0, 0.871, s * 0.45, 0.82, 0.258, 0.1, wide ? silver : 0xc5b394)
    }
    radial(18, (x, z, a, i) =>
      b(
        x * (0.16 + 0.065 * (i % 4)),
        0.856,
        z * 0.286,
        0.112,
        0.095,
        0.126,
        i % 2 ? 0x665040 : 0x8e6a46,
        ball,
      ),
    )
  } else if (id.includes('toilet_')) {
    b(0, 0.184, 0.006, 0.643, 0.367, 0.644, ivory, tube)
    b(0, 0.373, 0.089, 1, 0.285, 0.813, ivory, ball)
    b(0, 0.506, 0.09, 0.979, 0.06, 0.794, ivory, tube)
    b(0, 0.542, 0.096, 0.747, 0.022, 0.627, 0x625f56, tube)
    b(0, 0.669, -0.383, 0.955, 0.507, 0.231, ivory, soft)
    b(0, 0.733, -0.234, 0.94, 0.526, 0.093, ivory, ball)
  } else if (id.includes('fridge_')) {
    const small = id.includes('half')
    b(0, 0.5, -0.04, 1, 1, 0.92, tone, soft)
    for (const [y, h] of small
      ? [[0.5, 0.985]]
      : [
          [0.327, 0.642],
          [0.831, 0.33],
        ]) {
      b(0, y, 0.43, 0.987, h, 0.097, silver, soft)
      b(-0.387, y, 0.488, 0.043, h * 0.448, 0.024, iron, soft)
    }
  } else if (id.includes('cooker_01')) {
    b(0, 0.397, 0, 0.99, 0.794, 0.946, silver)
    b(0, 0.887, -0.43, 1, 0.226, 0.14, silver)
    b(0, 0.345, 0.477, 0.8, 0.395, 0.038, iron, soft)
    b(0, 0.584, 0.482, 0.922, 0.043, 0.036, iron)
    for (const x of [-1, 1])
      for (const z of [-1, 1]) b(0.238 * x, 0.81, 0.19 * z, 0.308, 0.032, 0.306, iron, tube)
  } else return false
  return true
}
