// The time rule in shotTime.js, case by case. Run with `npm test`.
import assert from 'node:assert/strict'
import { test } from 'node:test'

import { shotTime, timeReadout } from './shotTime.js'

// A v6 record from current firmware: a brew on the 1Cup lever, first drip
// 10 s after the press, stopped by a flat weight 19 s later, with a
// press-to-stop time and a machine timer that agree.
const shot = (over = {}) => ({
  machine_timer_s: 28.0,
  pump_to_stop_s: 29.0,
  total_s: 19.0,
  stop_ms: 19000,
  pump_line: 1,
  detector_version: '0a.9',
  firmware_version: '0.17.0',
  ...over,
})

test('a timer inside the window is the headline time', () => {
  assert.deepEqual(shotTime(shot()), { s: 28.0, label: 'Time', timer: null })
})

test('the window on detector 0a.8 and 0a.9: 3 s under the press-to-stop time, 3 s over', () => {
  for (const detector_version of ['0a.8', '0a.9', '0a.8-dirty', '0a.9.1', '0a.9-rc']) {
    const at = (machine_timer_s) => shotTime(shot({ detector_version, machine_timer_s })).timer
    assert.equal(at(26.0), null) // 3.0 under
    assert.equal(at(25.9), 'disagreed')
    assert.equal(at(32.0), null) // 3.0 over
    assert.equal(at(32.1), 'disagreed')
  }
})

test('the window on 0a.7 and earlier, or an unknown detector: 9 s under', () => {
  for (const detector_version of ['0a.7', '0a.6', '0a.10', '0a.80', '0b.1', null, undefined]) {
    const at = (machine_timer_s) => shotTime(shot({ detector_version, machine_timer_s })).timer
    assert.equal(at(20.0), null, String(detector_version)) // 9.0 under
    assert.equal(at(19.9), 'disagreed', String(detector_version))
    assert.equal(at(32.1), 'disagreed', String(detector_version))
  }
})

test('the edges of the window hold at any decimal, not only where floats are exact', () => {
  // 20.1 - 11.1 is 9.000000000000002 in floating point.
  const edge = (detector_version, pump_to_stop_s, machine_timer_s) =>
    shotTime(shot({ detector_version, pump_to_stop_s, machine_timer_s })).timer
  assert.equal(edge('0a.7', 20.1, 11.1), null)
  for (let tenths = 200; tenths <= 450; tenths++) {
    const p = tenths / 10
    assert.equal(edge('0a.7', p, (tenths - 90) / 10), null, `0a.7, ${p} s, 9 s under`)
    assert.equal(edge('0a.9', p, (tenths - 30) / 10), null, `0a.9, ${p} s, 3 s under`)
    assert.equal(edge('0a.9', p, (tenths + 30) / 10), null, `0a.9, ${p} s, 3 s over`)
    assert.equal(edge('0a.7', p, (tenths - 91) / 10), 'disagreed', `0a.7, ${p} s, 9.1 s under`)
    assert.equal(edge('0a.9', p, (tenths - 31) / 10), 'disagreed', `0a.9, ${p} s, 3.1 s under`)
    assert.equal(edge('0a.9', p, (tenths + 31) / 10), 'disagreed', `0a.9, ${p} s, 3.1 s over`)
  }
  // The press-to-stop time has millisecond resolution: one millisecond
  // outside the window is outside.
  assert.equal(edge('0a.9', 23101 / 1000, 20.1), 'disagreed')
  assert.equal(edge('0a.9', 17099 / 1000, 20.1), 'disagreed')
  assert.equal(edge('0a.7', 29101 / 1000, 20.1), 'disagreed')
  assert.equal(edge('0a.9', 23100 / 1000, 20.1), null)
  assert.equal(edge('0a.9', 17100 / 1000, 20.1), null)
  assert.equal(edge('0a.7', 29100 / 1000, 20.1), null)
})

test('a lift while settling on 0a.7: timer 35.9 against 42.3 pressed to stop (the figures of shot 212)', () => {
  const s = shot({ detector_version: '0a.7', machine_timer_s: 35.9, pump_to_stop_s: 42.3 })
  assert.equal(shotTime(s).s, 35.9)
})

test('a rejected timer falls back to press-to-stop and stays visible', () => {
  const s = shot({ machine_timer_s: 10.5, pump_to_stop_s: 32.0 })
  assert.deepEqual(shotTime(s), { s: 32.0, label: 'Press→stop', timer: 'disagreed' })
  assert.deepEqual(timeReadout(s), {
    value: '32.0',
    unit: 's',
    label: 'Press→stop',
    mark: '≠',
    note: '≠ 10.5s',
    title: 'machine timer 10.5 s disagreed; showing press→stop',
  })
})

test('a hot-water press rejects any timer, whatever the firmware', () => {
  // pump_line exists from format v3, firmware 0.10.0.
  for (const firmware_version of ['0.10.0', '0.16.0', '0.16.1', '0.17.0']) {
    const s = shot({ pump_line: 3, firmware_version })
    assert.deepEqual(shotTime(s), { s: 29.0, label: 'Press→stop', timer: 'disagreed' }, firmware_version)
  }
  assert.equal(shotTime(shot({ pump_line: 3, pump_to_stop_s: null })).label, 'Pour')
})

test('press-to-stop is not usable on an abort or a forced stop', () => {
  // total_s 0: aborted under 5 g. stop_ms 60000: a forced stop at 60 s,
  // which is not backdated.
  const abort = shot({ total_s: 0, stop_ms: 0, machine_timer_s: 5.0 })
  assert.deepEqual(shotTime(abort), { s: 5.0, label: 'Time', timer: null })
  const forced = shot({ stop_ms: 60000, total_s: 60.0, pump_to_stop_s: 70.0, machine_timer_s: 5.0 })
  assert.deepEqual(shotTime(forced), { s: 5.0, label: 'Time', timer: null })
})

test('no press-to-stop time: firmware 0.16.1 and later is trusted', () => {
  for (const firmware_version of ['0.16.1', '0.16.2', '0.17.0', '1.0.0', '0.16.1-dirty']) {
    const s = shot({ pump_to_stop_s: null, machine_timer_s: 5.0, firmware_version })
    assert.deepEqual(shotTime(s), { s: 5.0, label: 'Time', timer: null }, firmware_version)
  }
  // ... even with no press seen: this rule comes before the pump_line one
  const noPress = shot({ pump_to_stop_s: null, pump_line: 0 })
  assert.deepEqual(shotTime(noPress), { s: 28.0, label: 'Time', timer: null })
})

test('no press-to-stop time, older firmware', () => {
  const at = (over) => shotTime(shot({ pump_to_stop_s: null, firmware_version: '0.16.0', ...over }))
  // no press seen at all: a missed hot-water press looks the same
  assert.equal(at({ pump_line: 0 }).timer, 'unchecked')
  // a brew's length on 0.9.7 or later stands alone
  assert.equal(at({ machine_timer_s: 15.0 }).timer, null)
  assert.equal(at({ machine_timer_s: 15.0, firmware_version: '0.9.7' }).timer, null)
  assert.equal(at({ machine_timer_s: 14.9 }).timer, 'unchecked')
  // before 0.9.7 a misread idle frame could be stored as 9.5 s
  assert.equal(at({ machine_timer_s: 28.0, firmware_version: '0.9.6' }).timer, 'unchecked')
  assert.equal(at({ machine_timer_s: 28.0, firmware_version: undefined }).timer, 'unchecked')
  assert.equal(at({ machine_timer_s: 28.0, firmware_version: 'x0.17.0' }).timer, 'unchecked')
  // records before format v3 (firmware before 0.10.0) carry no pump_line
  assert.equal(at({ machine_timer_s: 28.0, pump_line: null, firmware_version: '0.9.7' }).timer, null)
})

test('an unchecked timer falls back to the pour and stays visible', () => {
  const s = shot({ pump_to_stop_s: null, firmware_version: '0.16.0', pump_line: 0 })
  assert.deepEqual(shotTime(s), { s: 19.0, label: 'Pour', timer: 'unchecked' })
  assert.deepEqual(timeReadout(s), {
    value: '19.0',
    unit: 's',
    label: 'Pour',
    mark: '?',
    note: '? 28.0s',
    title: 'machine timer 28.0 s unchecked; showing pour',
  })
})

test('no machine timer', () => {
  for (const machine_timer_s of [null, undefined, 0]) {
    assert.deepEqual(shotTime(shot({ machine_timer_s })), { s: 29.0, label: 'Press→stop', timer: null })
  }
  const pourOnly = shot({ machine_timer_s: null, pump_to_stop_s: null })
  assert.deepEqual(timeReadout(pourOnly), { value: '19.0', unit: 's', label: 'Pour' })
})

test('nothing to show', () => {
  const s = shot({ machine_timer_s: null, pump_to_stop_s: null, total_s: 0 })
  assert.deepEqual(shotTime(s), { s: null, label: 'Time', timer: null })
  assert.deepEqual(timeReadout(s), { value: '—', unit: 's', label: 'Time' })
})

test('a rejected timer with nothing to fall back on says so', () => {
  const s = shot({ pump_line: 3, pump_to_stop_s: null, total_s: 0 })
  assert.equal(timeReadout(s).title, 'machine timer 28.0 s disagreed; no other time available')
})
