// The boiler-temperature scale of the overlay chart. Run with `npm test`.
import assert from 'node:assert/strict'
import { test } from 'node:test'

import { tempPath, tempScale } from './tempScale.js'

const curve = (...cs) => cs.map((c, i) => ({ t: i, w: i, c }))

test('a curve without readings has no scale', () => {
  assert.equal(tempScale([]), null)
  assert.equal(tempScale(curve(null, null, null)), null)
  assert.equal(tempScale(curve(null, 93.1)), null)
})

test('the scale is whole fives around the readings and skips the gaps', () => {
  assert.deepEqual(tempScale(curve(null, 92.6, 84.2, 86)), { lo: 80, hi: 95, step: 5 })
})

test('a flat curve still gets a scale 10 degrees tall', () => {
  assert.deepEqual(tempScale(curve(86.1, 86.4)), { lo: 85, hi: 95, step: 5 })
  assert.deepEqual(tempScale(curve(90, 90)), { lo: 85, hi: 95, step: 5 })
})

test('a wide range is ticked every 10 degrees, from a ten to a ten', () => {
  assert.deepEqual(tempScale(curve(46, 95)), { lo: 40, hi: 100, step: 10 })
  for (const c of [curve(46, 88), curve(41, 95.1), curve(93, 230)]) {
    const s = tempScale(c)
    assert.equal(s.step, 10)
    assert.ok(Number.isInteger((s.hi - s.lo) / s.step), JSON.stringify(s))
  }
})

test('exactly 40 degrees is still ticked every 5', () => {
  assert.deepEqual(tempScale(curve(55, 95)), { lo: 55, hi: 95, step: 5 })
})

const x = (t) => t * 10
const y = (c) => 100 - c

test('the line lifts the pen where a sample has no reading', () => {
  assert.equal(tempPath(curve(null, 90, 91, null, null, 92, 93), x, y),
    'M10.0,10.0 L20.0,9.0 M50.0,8.0 L60.0,7.0')
})

test('a reading with none beside it draws nothing', () => {
  assert.equal(tempPath(curve(90, null, 91, 92, null, 93), x, y), 'M20.0,9.0 L30.0,8.0')
  assert.equal(tempPath(curve(null, null), x, y), '')
})
