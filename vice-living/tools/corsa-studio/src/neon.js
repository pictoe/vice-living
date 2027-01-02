// Short strokes keep lettering legible and leave real gaps between tubes.
const letters = {
  A: '00 15 25 40/03 33',
  B: '00 05 35 44 33 03/33 41 30 00',
  C: '45 15 04 01 10 40',
  D: '00 05 25 44 41 20 00',
  E: '45 05 00 40/03 33',
  F: '00 05 45/03 33',
  G: '45 15 04 01 10 40 42 22',
  H: '00 05/40 45/03 43',
  I: '05 45/25 20/00 40',
  K: '00 05/45 02 40',
  L: '05 00 40',
  N: '00 05 40 45',
  O: '10 01 04 15 35 44 41 30 10',
  P: '00 05 35 44 43 32 02',
  R: '00 05 35 44 43 32 02/22 40',
  S: '45 15 04 03 42 41 30 00',
  T: '05 45/25 20',
  U: '05 01 10 30 41 45',
  W: '05 10 23 30 45',
  Y: '05 23 45/23 20',
}
export function neon(id, { b, beam, path, ball }) {
  const key = id.split('_')[2]
  const label = {
    bar: 'BAR',
    barracho: 'BARRACHO',
    benedict: 'BENEDICT',
    blarneys: 'BLARNEYS',
    cocktail: 'BAR',
    coffee: 'COFFEE',
    dreich: 'DREICH',
    logger: 'LOGGER',
    patriotbeer: 'BEER',
    patriot: 'PATRIOT',
    piswasser: 'PISWASSER',
    pool: 'POOL',
    pride: 'PRIDE',
    psychic: 'PSYCHIC',
    shop: 'SHOP',
    open: 'OPEN',
    gun: 'GUN',
  }[key]
  const black = 0x232832,
    red = 0xfd5853,
    blue = 0x36baff,
    gold = 0xffcc55,
    green = 0x39de91
  const hanging = /window|shop|psychic|open_0[14]/.test(id),
    vertical = key === 'bar'
  for (let x of [-0.4, 0.4]) beam([x, -0.32, -0.058], [x, hanging ? 1.02 : 0.32, -0.058], 0.017, black)
  for (let y of [-0.21, 0.21]) b(0, y, -0.045, 1, 0.019, 0.034, black)
  if (/window|shop|open_0[14]/.test(id)) b(0, 0, -0.022, 1, 0.63, 0.033, black)
  if (!label) {
    for (let y of [-0.196, 0.196]) b(0, y, 0.006, 0.91, 0.022, 0.02, blue)
    return
  }
  // Use narrow tubing for the perimeter so the letters remain visible.
  if (/open|pool|patriot|pride|shop|psychic/.test(id)) {
    const points = Array.from({ length: 41 }, (_, i) => [
      0.56 * Math.cos((i * Math.PI) / 20),
      0.306 * Math.sin((i * Math.PI) / 20),
      0.018,
    ])
    path(points, 0.024, blue)
  } else if (/coffee|cocktail|open_02/.test(id)) {
    path(
      [
        [-0.32, 0.26, 0],
        [0, 0.51, 0],
        [0.32, 0.26, 0],
        [-0.32, 0.26, 0],
      ],
      0.028,
      green,
    )
  } else if (!vertical) {
    for (let y of [-0.196, 0.196]) b(0, y, 0.009, 0.98, 0.017, 0.018, green)
  }
  const step = vertical ? 0.68 : 0.865 / label.length
  for (let i = 0; i < label.length; i++) {
    const x = vertical ? 0 : step * (i - (label.length - 1) / 2),
      y = vertical ? 0.235 * (1 - i) : 0
    const color =
      key === 'pride' ? [red, gold, green, blue, 0xcf74ed][i] : /coffee|benedict/.test(id) ? gold : red
    for (const stroke of letters[label[i]].split('/')) {
      const pts = stroke
        .split(' ')
        .map((p) => [x + (+p[0] - 2) * step * 0.168, y + (+p[1] - 2.5) * (vertical ? 0.032 : 0.048), 0.041])
      path(pts, vertical ? 0.019 : 0.015, color)
      for (const p of pts) ball(...p, 0.014, 0.014, 0.014, color)
    }
  }
}
