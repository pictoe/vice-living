// Vice Living's dark floor blocks are square, centered on XY, with their pivot at the bottom.
const large = 'prop_am_code_block_5x5'
const small = 'prop_am_code_block_1x1'
const square = (p) => p.m === large || p.m === small
const width = (p) => (p.m === large ? 5 : 1) * p.size
const top = (p) => p.at[2] + p.b[5] * p.size
const color = (p) => p.tail[0] || '0'

// Subtract the footprints of wider, aligned slabs. Only discard a lower
// block if every part is covered and it touches the same deck.
function covered(p, wider) {
  const [x, y, z] = p.at,
    radius = width(p) / 2,
    c = Math.cos(p.h),
    s = Math.sin(p.h)
  let gaps = [[-radius, -radius, radius, radius]]
  for (const q of wider) {
    if (width(q) <= width(p) || color(p) !== color(q) || Math.abs(Math.sin(2 * (q.h - p.h))) > 0.0002)
      continue
    if (q.at[2] < z - 0.00001 || q.at[2] > top(p) + 0.003 || top(q) < top(p) - 0.00001) continue
    const dx = q.at[0] - x,
      dy = q.at[1] - y,
      u = dx * c + dy * s,
      v = dy * c - dx * s,
      r = width(q) / 2
    if (Math.abs(u) >= radius + r || Math.abs(v) >= radius + r) continue
    const next = []
    for (const [a, b, d, e] of gaps) {
      const l = Math.max(a, u - r),
        h = Math.min(d, u + r),
        lo = Math.max(b, v - r),
        hi = Math.min(e, v + r)
      if (l >= h || lo >= hi) {
        next.push([a, b, d, e])
        continue
      }
      if (l - a > 0.00001) next.push([a, b, l, e])
      if (d - h > 0.00001) next.push([h, b, d, e])
      if (lo - b > 0.00001) next.push([l, b, h, lo])
      if (e - hi > 0.00001) next.push([l, hi, h, e])
    }
    gaps = next
    if (!gaps.length) return true
  }
  return false
}

function standardTiles(p, catalog) {
  const side = Math.round(width(p))
  // A fractional footprint cannot be filled by whole 1 m and 5 m squares.
  if (Math.abs(side - width(p)) > 0.000001 || side > 10 || p.size > 2) return null
  const big = catalog.get(large),
    little = catalog.get(small)
  if (!big || !little) return null
  const grid = 5 * Math.floor(side / 5),
    c = Math.cos(p.h),
    s = Math.sin(p.h),
    tiles = []
  function tile(model, i, j, w) {
    const u = i + (w - side) / 2,
      v = j + (w - side) / 2
    const at = [p.at[0] + u * c - v * s, p.at[1] + u * s + v * c, top(p) - model.b[5]]
    tiles.push({
      ...p,
      m: model.m,
      n: model.n,
      b: model.b,
      at,
      size: 1,
      tail: [color(p), '1', ...p.tail.slice(2)],
    })
  }
  for (let i = 0; i < grid; i += 5) for (let j = 0; j < grid; j += 5) tile(big, i, j, 5)
  for (let i = 0; i < side; i++)
    for (let j = 0; j < side; j++) if (i >= grid || j >= grid) tile(little, i, j, 1)
  return tiles
}

export function cleanSlabs(input, catalog, maxPieces = 3500) {
  const seen = new Set(),
    removed = new Set(),
    unique = []
  for (const p of input) {
    if (!square(p) || !p.known) continue
    const key = JSON.stringify([p.m, ...p.at, p.h, p.size, color(p), ...p.tail.slice(2)])
    if (seen.has(key)) removed.add(p)
    else {
      seen.add(key)
      unique.push(p)
    }
  }
  const wider = unique.filter((p) => p.size > 1).sort((a, b) => width(b) - width(a))
  for (const p of unique) if (wider.length && covered(p, wider)) removed.add(p)
  let converted = 0,
    custom = 0,
    limited = 0
  const pieces = []
  let count = input.length - removed.size
  for (const p of input) {
    if (removed.has(p)) continue
    if (square(p) && p.known && p.size > 1) {
      const tiles = standardTiles(p, catalog)
      if (!tiles) custom++
      else if (count + tiles.length - 1 > maxPieces) limited++
      else {
        pieces.push(...tiles)
        count += tiles.length - 1
        converted++
        continue
      }
    }
    pieces.push(p)
  }
  return { pieces, removed: removed.size, converted, custom, limited }
}
