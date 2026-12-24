// The boiler-temperature scale of the overlay chart. Run with `npm test`.
import assert from 'node:assert/strict'
import { test } from 'node:test'

import { tempScale } from './tempScale.js'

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

test('a wide range is ticked every 10 degrees', () => {
  assert.deepEqual(tempScale(curve(46, 95)), { lo: 45, hi: 95, step: 10 })
})
