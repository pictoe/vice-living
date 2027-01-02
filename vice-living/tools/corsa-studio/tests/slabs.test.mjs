import { test } from 'node:test'
import assert from 'node:assert/strict'
import { cleanSlabs } from '../src/slabs.js'
const catalog = new Map(
  [1, 5].map((n) => {
    const m = 'prop_am_code_block_' + n + 'x' + n
    return [m, { m, n: m, b: [-n / 2, -n / 2, 0, n / 2, n / 2, 0.1] }]
  }),
)
function block(x, y, z, size = 1, width = 5, h = 0) {
  return {
    ...catalog.get('prop_am_code_block_' + width + 'x' + width),
    known: true,
    at: [x, y, z],
    h,
    size,
    tail: ['2', String(size)],
  }
}
test('A rotated 10 m slab keeps its surface, center, heading and tint', () => {
  const source = block(4, 2, 3.1, 2, 5, 0.42)
  const original = structuredClone(source)
  const { pieces } = cleanSlabs([source], catalog)
  assert.equal(pieces.length, 4)
  for (const p of pieces) {
    assert.equal(p.size, 1)
    assert.equal(p.at[2], 3.2)
    assert.equal(p.h, 0.42)
    assert.deepEqual(p.tail, ['2', '1'])
    assert.ok(Math.abs(Math.hypot(p.at[0] - 4, p.at[1] - 2) - Math.sqrt(12.5)) < 1e-8)
  }
  assert.deepEqual(source, original)
  assert.deepEqual(cleanSlabs(pieces, catalog).pieces, pieces)
})
test('Only covered filler and exact copies are removed', () => {
  const source = [
    block(-5, 0, 0, 2),
    block(5, 0, 0, 2),
    block(0, 0, 0),
    block(0, 0, 0),
    block(9, 0, 0),
    block(0, 0, 3.1),
  ]
  const plan = cleanSlabs(source, catalog)
  assert.equal(plan.removed, 2)
  assert.equal(plan.pieces.length, 10)
  assert.deepEqual(plan.pieces.slice(-2), source.slice(-2))
})
test('Nonintegral coverage stays intact and item limits are respected', () => {
  const custom = block(0, 0, 0, 1.36)
  assert.deepEqual(cleanSlabs([custom], catalog).pieces, [custom])
  assert.equal(cleanSlabs([block(0, 0, 0, 2)], catalog, 3).limited, 1)
  assert.equal(cleanSlabs([block(0, 0, 0, 2, 1)], catalog).pieces.length, 4)
  assert.equal(cleanSlabs([block(0, 0, 0, 1.2)], catalog).pieces.length, 12)
})
