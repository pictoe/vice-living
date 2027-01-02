import * as T from 'three'
const ring = new T.TorusGeometry(0.455, 0.045, 8, 36)
const cone = new T.CylinderGeometry(0.49, 0.38, 1, 24)
const taper = new T.CylinderGeometry(0.15, 0.5, 1, 24)
const barrel = new T.CylinderGeometry(0.5, 0.5, 1, 30)
const sides = [-1, 1],
  steel = 0xaeb5b8,
  ink = 0x22262b,
  white = 0xeee9dc,
  brass = 0xc8a25b,
  wood = 0x8c5940
// Build the visible parts before normalizing the assembly to catalog bounds.
export function parts(o, b, soft, tube, ball, c, t, w, l, h) {
  const id = o.m,
    k = o.k
  const radial = (n, fn) => {
    for (let i = 0; i < n; i++) {
      const a = (i * 2 * Math.PI) / n
      fn(Math.sin(a), Math.cos(a), a, i)
    }
  }
  const disk = (x, y, z, width, height, depth, color) =>
    (b(x, y, z, width, depth, height, color, barrel).rotation.x = Math.PI / 2)
  const topRing = (x, y, z, r, d, color) => (b(x, y, z, r, d, r, color, ring).rotation.x = Math.PI / 2)
  const posts = (y, hh, color) => {
    for (const s of sides) for (const j of sides) b(s * 0.463, y, j * 0.46, 0.048, hh, 0.057, color)
  }
  if (k === 'Books & Magazines' && !/rack|shelf|display/.test(id)) {
    if (h > l * 0.69) {
      const n = Math.max(1, Math.min(12, Math.round(w / 0.048)))
      for (let i = 0; i < n; i++) {
        const x = (i + 0.5) / n - 0.5,
          height = 1 - 0.045 * (i % 4)
        b(x, height / 2, 0, 0.965 / n, height, 0.98, [c, t, wood, ink][i % 4])
        b(x, height / 2, 0, 0.71 / n, height + 0.005, 0.895, white)
        for (const y of [0.125, 0.76]) b(x, y, 0.496, 0.8 / n, 0.021, 0.014, brass)
      }
    } else {
      const n = Math.min(5, Math.max(1, Math.round(h / 0.045)))
      for (let i = 0; i < n; i++) {
        const y = (i + 0.5) / n
        b(0, y, 0, 0.966, 0.811 / n, 0.968, white)
        for (const s of sides) b(0, y + (s * 0.435) / n, 0, 1, 0.119 / n, 1, i % 2 ? t : c)
        b(-0.483, y, 0, 0.039, 0.99 / n, 1, c)
      }
      b(0, 1, 0.0, 0.63, 0.01, 0.52, t)
      for (let i = 0; i < 3; i++) b(0, 1.01, -0.371 + i * 0.033, 0.46 - i * 0.067, 0.01, 0.019, white)
    }
  } else if (k === 'Kitchen Units & Sinks' && id.includes('sink')) {
    posts(0.327, 0.654, steel)
    b(0, 0.682, 0, 1, 0.198, 1, c)
    b(0, 0.783, 0, 1, 0.041, 1, steel)
    b(0, 0.806, 0.053, 0.748, 0.016, 0.658, 0x576267, soft)
    b(0, 0.818, 0.053, 0.62, 0.01, 0.529, 0x39434a, soft)
    b(0, 0.896, -0.331, 0.041, 0.208, 0.042, steel, barrel)
    b(0, 0.982, -0.19, 0.053, 0.036, 0.301, steel, soft)
    b(0, 0.953, -0.049, 0.041, 0.075, 0.041, steel, barrel)
  } else if (k === 'Lockers & Filing' || /kitchen_cupboard|^mint_cupboard/.test(id)) {
    const locker = k === 'Lockers & Filing'
    const n = Math.min(5, Math.max(1, Math.round(w / (locker ? 0.36 : 0.55))))
    const rows = id.includes('locker_changing_01') ? 2 : 1
    b(0, 0.5, -0.02, 1, 1, 0.95, locker ? ink : t)
    for (let i = 0; i < n; i++)
      for (let row = 0; row < rows; row++) {
        const x = (i + 0.5) / n - 0.5,
          y = (row + 0.5) / rows
        b(x, y, 0.464, 0.947 / n, 0.942 / rows, 0.047, c)
        b(x - 0.344 / n, y, 0.499, 0.068 / n, 0.127 / rows, 0.029, steel)
        if (locker)
          for (const v of [-0.36, 0.31])
            for (let j = 0; j < 3; j++)
              b(x, y + (v + 0.023 * j) / rows, 0.49, 0.58 / n, 0.012 / rows, 0.01, ink)
      }
  } else if (k === 'Curtains & Blinds' || id.includes('shower_curtain')) {
    b(0, 0.979, 0, 1, 0.042, 0.4, t)
    if (id.includes('blind')) {
      const count = id.includes('roller') ? 1 : Math.min(22, Math.max(4, Math.round(h / 0.111)))
      for (let i = 0; i < count; i++)
        b(0, ((i + 0.5) * 0.963) / count, 0, 0.985, 0.935 / count, 0.223, c).rotation.x =
          count === 1 ? 0 : 0.12
      for (const s of sides) b(0.419 * s, 0.481, 0, 0.006, 0.959, 0.13, t)
    } else
      for (let i = 0; i < 15; i++)
        b((i - 7) / 15, 0.49, 0.207 * Math.cos(i * Math.PI), 0.083, 0.973, 0.562, c, soft)
  } else if ((k === 'Rugs' || k === 'Door & Bath Mats') && !/hide|pelt|deer|skin/.test(id)) {
    if (id.includes('roll')) b(0, 0.5, 0, 1, 1, 1, c, barrel).rotation.z = Math.PI / 2
    else {
      const geo = /round|oval|circle/.test(id) ? barrel : soft
      b(0, 0.25, 0, 1, 0.5, 1, t, geo)
      b(0, 0.61, 0, 0.969, 0.25, 0.957, c, geo)
      b(0, 0.76, 0, 0.878, 0.132, 0.855, t, geo)
      b(0, 0.903, 0, 0.85, 0.194, 0.82, c, geo)
    }
  } else if (k === 'Towels') {
    const hanging = h > Math.min(w, l) * 1.85 && !/pile|stack/.test(id)
    if (hanging) {
      b(0, 0.533, -0.215, 1, 0.934, 0.56, c, soft)
      b(0, 0.579, 0.223, 0.992, 0.842, 0.55, c, soft)
      for (const y of [0.229, 0.271]) b(0, y, 0.503, 0.964, 0.019, 0.021, t)
      b(0, 0.933, 0, 1, 0.134, 1, c, barrel).rotation.z = Math.PI / 2
    } else {
      const n = Math.min(6, Math.max(1, Math.round(h / 0.074)))
      for (let i = 0; i < n; i++) {
        b(0, (i + 0.5) / n, 0, 1, 0.95 / n, 1, i % 2 ? t : c, soft)
        for (const s of sides) b(0.394 * s, (i + 0.5) / n, 0.494, 0.023, 0.67 / n, 0.019, i % 2 ? c : t)
      }
    }
  } else if (
    /box_cardboard|box_shoe|shoe_box|pizza_box|cereal_|box_plastic|statue_cube|mobile_phone_box|boardgame/.test(
      id,
    )
  ) {
    b(0, 0.474, 0, 0.969, 0.936, 0.968, c)
    b(0, 0.93, 0, 1, 0.14, 1, t)
    if (id.includes('cardboard')) {
      b(0, 1, 0, 0.152, 0.01, 1, 0xb18d65)
      b(0.213, 0.524, 0.487, 0.357, 0.252, 0.01, white)
      for (let i = 0; i < 5; i++) b(0.141 + 0.025 * i, 0.5, 0.495, 0.012, 0.084, 0.009, ink)
    }
  } else if (/basket|trashcan/.test(id) && !id.includes('basketball')) {
    const bath = id.includes('shower')
    b(0, 0.071, 0, 1, 0.142, 1, c, soft)
    for (const s of sides) {
      for (const y of [0.217, 0.401, 0.582]) {
        b(0, y, 0.478 * s, 1, 0.049, 0.044, c)
        b(0.478 * s, y, 0, 0.044, 0.049, 1, c)
      }
      for (let i = -4; i <= 4; i++) {
        b(0.118 * i, 0.349, 0.477 * s, 0.033, 0.529, 0.034, c)
        b(0.477 * s, 0.349, 0.118 * i, 0.034, 0.529, 0.033, c)
      }
    }
    if (bath)
      for (let i = 0; i < 3; i++) {
        b((i - 1) * 0.279, 0.518, 0, 0.262, 0.642 + i * 0.071, 0.451, [c, white, t][i], tube)
        b((i - 1) * 0.279, 0.881 + i * 0.034, 0, 0.126, 0.083, 0.244, ink, tube)
      }
  } else if (/dryer_|washing_machine|washer_|laundry_washer/.test(id)) {
    b(0, 0.494, 0, 1, 0.975, 0.909, c, soft)
    b(0, 0.912, 0.462, 0.984, 0.173, 0.065, steel)
    for (const x of [-0.364, -0.198]) disk(x, 0.912, 0.51, 0.105, 0.083, 0.05, ink)
    b(0.233, 0.912, 0.499, 0.345, 0.078, 0.013, ink)
    if (/ind_|laundry/.test(id)) {
      disk(0, 0.438, 0.468, 0.795, 0.64, 0.079, steel)
      disk(0, 0.438, 0.518, 0.683, 0.548, 0.034, ink)
      disk(0, 0.438, 0.542, 0.542, 0.436, 0.023, 0x41505a)
      b(0.339, 0.451, 0.546, 0.068, 0.167, 0.044, white, soft)
    } else b(0, 0.998, -0.035, 0.815, 0.044, 0.726, t, soft)
  } else if (/speaker_|guitar_amp|stereo_/.test(id) && !/ceiling|portable/.test(id)) {
    b(0, 0.5, 0, 1, 1, 0.925, c, soft)
    b(0, 0.5, 0.471, 0.957, 0.955, 0.04, ink)
    const n = w > h * 1.12 ? 2 : 1
    for (let i = 0; i < n; i++) {
      const x = n === 2 ? i - 0.5 : 0,
        xx = x * 0.527,
        wide = 0.82 / n,
        high = Math.min(0.654, (wide * w) / h)
      disk(xx, 0.418, 0.501, wide, high, 0.042, 0x474b4c)
      disk(xx, 0.418, 0.523, wide * 0.82, high * 0.82, 0.023, ink)
      disk(xx, 0.418, 0.54, wide * 0.335, high * 0.335, 0.022, t)
      disk(xx, 0.82, 0.51, wide * 0.317, Math.min(0.185, high * 0.365), 0.041, steel)
    }
  } else if (/turntable/.test(id)) {
    b(0, 0.295, 0, 1, 0.59, 1, c, soft)
    b(-0.085, 0.689, 0, 0.749, 0.208, 0.848, ink, barrel)
    b(-0.085, 0.814, 0, 0.201, 0.051, 0.224, t, barrel)
    b(0.36, 0.794, -0.046, 0.027, 0.116, 0.68, steel).rotation.y = -0.15
  } else if (/fan_ceiling/.test(id)) {
    b(0, 0.643, 0, 0.038, 0.711, 0.038, ink, tube)
    b(0, 0.96, 0, 0.167, 0.083, 0.167, ink, tube)
    b(0, 0.265, 0, 0.202, 0.251, 0.202, t, tube)
    radial(4, (x, z, a) =>
      b(0.267 * x, 0.31, 0.267 * z, 0.111, 0.038, 0.46, c, soft).rotation.set(0, a, 0.126, 'YXZ'),
    )
    b(0, 0.12, 0, 0.134, 0.234, 0.134, white, ball)
  } else if (k === 'Fans & Heating' && id.includes('fan') && !id.includes('tower')) {
    const tall = h > w * 1.4,
      y = tall ? 0.786 : 0.5,
      r = tall ? 0.42 : 0.94
    if (tall) {
      b(0, 0.33, 0, 0.081, 0.653, 0.096, ink, tube)
      b(0, 0.044, 0, 0.811, 0.088, 0.899, ink, tube)
    } else if (/fan_03/.test(id))
      for (const s of sides) {
        b(0.483 * s, 0.5, 0, 0.034, 1, 0.861, c)
        b(0, 0.5 + s * 0.48, 0, 1, 0.04, 0.861, c)
      }
    b(0, y, 0, 0.987, r, 0.321, c, ring)
    radial(
      5,
      (x, z, a) => (b(0.241 * x, y + 0.242 * r * z, 0, 0.157, 0.439 * r, 0.118, t, soft).rotation.z = -a),
    )
    disk(0, y, 0.094, 0.191, r * 0.191, 0.57, ink)
    radial(
      8,
      (x, z, a) => (b(0.23 * x, y + 0.23 * r * z, 0.217, 0.014, 0.47 * r, 0.022, steel).rotation.z = -a),
    )
  } else if (/coffee_machine|coffee_filter|blender_|toaster/.test(id)) {
    if (id.includes('blender')) {
      b(0, 0.182, 0, 0.87, 0.364, 0.841, ink, soft)
      b(0, 0.621, 0, 0.829, 0.564, 0.838, 0x758991, cone)
      b(0, 0.93, 0, 0.914, 0.064, 0.951, ink, tube)
      b(0, 0.981, 0, 0.278, 0.047, 0.276, t, tube)
      b(0.488, 0.648, 0, 0.085, 0.373, 0.116, ink, soft)
      for (const y of [0.481, 0.825]) b(0.414, y, 0, 0.21, 0.058, 0.11, ink)
      disk(0, 0.18, 0.43, 0.226, 0.086, 0.046, steel)
    } else if (id.includes('toaster')) {
      b(0, 0.48, 0, 1, 0.96, 1, c, soft)
      for (const s of sides) b(0, 0.96, s * 0.196, 0.808, 0.037, 0.112, ink, soft)
    } else {
      b(0, 0.076, 0, 1, 0.152, 1, ink, soft)
      b(0, 0.48, -0.287, 0.977, 0.84, 0.426, c, soft)
      b(0, 0.822, 0, 1, 0.318, 0.963, c, soft)
      for (const s of sides) {
        b(0.213 * s, 0.621, 0.174, 0.167, 0.129, 0.168, steel, tube)
        b(0.213 * s, 0.539, 0.174, 0.053, 0.092, 0.057, ink, tube)
        disk(0.317 * s, 0.848, 0.485, 0.105, 0.082, 0.025, ink)
      }
      b(0, 0.795, 0.49, 0.318, 0.123, 0.021, ink)
      for (let i = -3; i <= 3; i++) b(0.103 * i, 0.152, 0.241, 0.039, 0.022, 0.373, steel)
    }
  } else if (k === 'Pots & Pans' && /pot_|pan_/.test(id) && !/roman/.test(id)) {
    b(0, 0.48, 0, 1, 0.935, 1, c, cone)
    topRing(0, 0.954, 0, 1, 1, t)
    b(0, 0.961, 0, 0.861, 0.036, 0.861, ink, barrel)
    if (w > l * 1.35) b(0.841, 0.842, 0, 0.82, 0.136, 0.156, t, soft)
    else for (const s of sides) b(0.52 * s, 0.776, 0, 0.173, 0.144, 0.266, t, soft)
  } else if (/_plate_|dog_bowl|bowl_animal/.test(id)) {
    b(0, 0.451, 0, 1, 0.836, 1, c, cone)
    topRing(0, 0.867, 0, 1, 1, t)
    b(0, 0.871, 0, 0.778, 0.064, 0.778, white, barrel)
  } else if (/arcade_game/.test(id)) {
    b(0, 0.237, 0, 0.96, 0.474, 0.895, c)
    b(0, 0.668, -0.226, 0.964, 0.481, 0.447, ink)
    for (const s of sides) b(s * 0.476, 0.729, -0.087, 0.048, 0.538, 0.715, c)
    b(0, 0.716, 0.015, 0.833, 0.311, 0.121, ink, soft).rotation.x = -0.31
    b(0, 0.72, 0.062, 0.697, 0.255, 0.088, 0x30475a, soft).rotation.x = -0.31
    b(0, 0.945, -0.067, 1, 0.11, 0.803, c)
    b(0, 0.944, 0.339, 0.857, 0.072, 0.016, t)
    b(0, 0.505, 0.239, 0.968, 0.072, 0.518, ink)
    b(-0.245, 0.558, 0.284, 0.036, 0.056, 0.037, steel, tube)
    b(-0.245, 0.589, 0.284, 0.092, 0.035, 0.082, 0xb83d3c, ball)
    for (let i = 0; i < 3; i++)
      b(0.066 + i * 0.109, 0.548, 0.293, 0.082, 0.023, 0.074, [0xe28528, 0x349289, 0xbc4536][i], barrel)
  } else if (/guitar_(acoustic|electric|bass)/.test(id)) {
    const guitar = id.includes('acoustic')
    b(0, 0.149, 0, 1, 0.299, 0.88, c, ball)
    b(0, 0.339, 0, 0.768, 0.236, 0.836, c, ball)
    b(0, 0.226, 0, 0.667, 0.282, 0.856, c, soft)
    b(0, 0.648, 0, 0.146, 0.523, 0.31, wood)
    b(0, 0.938, 0, 0.207, 0.124, 0.299, t, soft)
    if (guitar) disk(0, 0.297, 0.445, 0.297, 0.112, 0.039, ink)
    b(0, 0.137, 0.462, 0.412, 0.039, 0.065, ink)
    for (let i = 0; i < 5; i++) b((i - 2) * 0.021, 0.52, 0.507, 0.004, 0.768, 0.011, steel)
    for (let i = 0; i < 3; i++) b(0, 0.904 + i * 0.034, 0, 0.288, 0.011, 0.089, steel)
  } else if (/piano_keyboard|pc_keyboard/.test(id)) {
    const music = id.includes('piano')
    b(0, 0.375, 0, 1, 0.75, 1, c, soft)
    const n = music ? 28 : 14
    for (let i = 0; i < n; i++) {
      const x = (i + 0.5) / n - 0.5
      if (music) {
        b(x, 0.787, 0.115, 0.972 / n, 0.211, 0.699, white)
        if (![2, 6].includes(i % 7)) b(x + 0.5 / n, 0.923, -0.047, 0.626 / n, 0.158, 0.399, ink)
      } else
        for (let j = 0; j < 5; j++) b(x, 0.857, (j - 2) * 0.185, 0.058, 0.286, 0.156, i % 2 ? t : c, soft)
    }
  } else if (/terrarium|tank_reptile/.test(id)) {
    const round = id.includes('terrarium_01')
    b(0, 0.118, 0, 1, 0.236, 1, ink, round ? barrel : soft)
    b(0, 0.962, 0, 1, 0.076, 1, ink, round ? barrel : soft)
    if (!round) posts(0.574, 0.793, ink)
    b(0, 0.589, 0, 0.961, 0.733, 0.963, 0x84bec9, round ? barrel : soft)
    b(0, 0.248, 0, 0.947, 0.073, 0.947, wood, round ? barrel : soft)
    for (let i = 0; i < 4; i++) {
      b(i * 0.196 - 0.294, 0.435, 0, 0.031, 0.422, 0.054, wood).rotation.z = i % 2 ? 0.33 : -0.24
      b(i * 0.196 - 0.294, 0.582, 0.049, 0.165, 0.242, 0.332, 0x536d43, ball)
    }
  } else if (/toy_teddy|plushcute/.test(id)) {
    b(0, 0.376, 0, 0.693, 0.657, 0.783, c, ball)
    b(0, 0.731, 0, 0.784, 0.508, 0.771, c, ball)
    for (const s of sides) {
      b(0.288 * s, 0.905, 0, 0.224, 0.21, 0.215, c, ball)
      b(0.172 * s, 0.765, 0.347, 0.076, 0.069, 0.085, ink, ball)
      b(0.332 * s, 0.187, 0.282, 0.317, 0.324, 0.461, t, ball)
      b(0.354 * s, 0.475, 0.171, 0.215, 0.406, 0.215, c, ball).rotation.z = s * 0.389
    }
    b(0, 0.662, 0.361, 0.318, 0.179, 0.181, t, ball)
    b(0, 0.698, 0.453, 0.114, 0.07, 0.088, ink, ball)
  } else if (/toy_figurine/.test(id)) {
    b(0, 0.458, 0, 0.729, 0.36, 0.758, c)
    b(0, 0.809, 0, 0.981, 0.381, 1, c, soft)
    for (const s of sides) {
      b(0.194 * s, 0.154, 0, 0.339, 0.304, 0.723, t)
      b(0.43 * s, 0.447, 0, 0.165, 0.389, 0.647, t)
      b(0.205 * s, 0.833, 0.505, 0.13, 0.039, 0.032, white)
      b(0.205 * s, 0.828, 0.528, 0.059, 0.034, 0.028, ink)
    }
    b(0, 0.732, 0.502, 0.184, 0.03, 0.027, t)
  } else if (/ornament_flamingo|orn_flamingo/.test(id)) {
    const pink = 0xd75185
    b(0, 0.048, 0, 0.869, 0.096, 0.62, 0x3e4837, barrel)
    for (const s of sides) b(0.107 * s, 0.364, -0.154, 0.042, 0.654, 0.024, ink, tube)
    b(0, 0.773, -0.186, 0.945, 0.357, 0.684, pink, ball)
    b(0, 0.698, 0.148, 0.282, 0.461, 0.145, pink, tube).rotation.x = -0.524
    b(0, 0.517, 0.289, 0.356, 0.144, 0.218, pink, ball)
    b(0, 0.471, 0.397, 0.235, 0.11, 0.131, ink, ball)
  } else if (/garden_ornament_ball|basketball_signed|dog_toy_01/.test(id)) {
    b(0, 0.543, 0, 1, 1, 1, c, ball)
    if (id.includes('garden')) b(0, 0.031, 0, 0.876, 0.082, 0.876, ink)
  } else if (/bbq_0[23]/.test(id)) {
    for (const s of sides) {
      for (const q of sides)
        b(s * 0.122, 0.311, q * 0.201, 0.032, 0.548, 0.049, ink, barrel).rotation.x = q * 0.29
      disk(-0.122, 0.113, 0.278 * s, 0.106, 0.156, 0.048, ink)
      if (id.includes('03'))
        for (let i = 0; i < 4; i++) b(s * 0.365, 0.692, (i - 1.5) * 0.118, 0.255, 0.031, 0.105, wood)
    }
    b(0, 0.594, 0, 0.548, 0.394, 0.896, ink, ball)
    b(0, 0.744, 0, 0.56, 0.342, 0.935, id.includes('03') ? 0x863b35 : ink, ball)
    b(0, 0.708, 0, 0.564, 0.038, 0.931, steel, barrel)
    b(0, 0.931, 0, 0.161, 0.051, 0.056, ink, soft)
    b(0, 0.259, 0, 0.281, 0.037, 0.536, wood)
  } else if (/bbq/.test(id) && h > 0.4) {
    const round = id.includes('02') || id.includes('03')
    posts(0.298, 0.596, ink)
    b(0, 0.636, 0, 0.951, 0.167, 0.936, ink, soft)
    b(0, 0.825, 0, 0.863, 0.316, 0.88, c, round ? ball : soft)
    b(0, 0.986, 0, 0.256, 0.053, 0.092, ink, soft)
    if (!round)
      for (const s of sides) {
        b(0.552 * s, 0.632, 0, 0.285, 0.053, 0.844, wood)
        disk(0.204 * s, 0.634, 0.48, 0.056, 0.049, 0.044, steel)
      }
  } else if (k === 'Cabins & Huts') {
    const container = id.includes('container')
    b(0, 0.48, 0, 0.972, 0.929, 0.976, c)
    b(0, 0.966, 0, 1, 0.068, 1, t)
    b(0, 0.036, 0, 1, 0.072, 1, ink)
    if (id.includes('cabin_portable'))
      for (let i = 0; i < 24; i++) b((i - 11.5) / 25, 0.49, 0.489, 0.007, 0.852, 0.011, steel)
    if (container)
      for (let i = 0; i < 15; i++)
        for (const s of sides) b(s * 0.493, 0.483, (i - 7) * 0.064, 0.021, 0.909, 0.021, c)
    else {
      b(0.246, 0.437, 0.49, 0.213, 0.759, 0.027, ink)
      b(0.246, 0.437, 0.51, 0.183, 0.718, 0.027, t)
      b(-0.174, 0.601, 0.492, 0.355, 0.39, 0.034, ink)
      for (const s of sides) b(-0.174 + s * 0.081, 0.603, 0.514, 0.151, 0.346, 0.012, 0x57737b)
    }
  } else if (k === 'Roofs & Gazebos' || id.includes('gazebo')) {
    if (h > 0.99) posts(0.418, 0.836, t)
    if (/pergola|frame|carport/.test(id)) {
      for (let i = 0; i < 10; i++) b((i - 4.5) * 0.106, 0.92, 0, 0.039, 0.067, 1, c)
      for (const s of sides) b(0, 0.856, 0.459 * s, 1, 0.071, 0.061, t)
    } else {
      b(0, 0.817, 0, 1, 0.071, 1, t)
      b(0, 0.918, 0, 1.414, 0.164, 1.414, c, new T.CylinderGeometry(0.012, 0.5, 1, 4)).rotation.y =
        Math.PI / 4
    }
  } else if (/blender|faucet|shower_tap|mint_shower_01/.test(id)) {
    b(0, 0.24, 0, 0.142, 0.48, 0.142, steel, tube)
    b(0, 0.505, 0.144, 0.136, 0.146, 0.37, steel, soft)
    if (id.includes('shower')) {
      b(0, 0.68, 0, 0.068, 0.64, 0.069, steel, tube)
      b(0, 0.95, 0.185, 0.177, 0.074, 0.424, steel, soft)
      b(0, 0.876, 0.382, 0.552, 0.116, 0.311, steel, cone)
    }
  } else return false
  return true
}
