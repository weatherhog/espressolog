// api.js against a stand-in for fetch. Run with `npm test`.
//
// api.js caches curves by shot id for the life of the module, so each test
// that fetches a curve uses a shot id of its own.
import assert from 'node:assert/strict'
import { afterEach, beforeEach, mock, test } from 'node:test'

import * as api from './api.js'

let calls
let reply

const response = (status, body) => ({
  ok: status >= 200 && status < 300,
  status,
  json: async () => {
    if (status === 204) throw new SyntaxError('Unexpected end of JSON input')
    return body
  },
  text: async () => (typeof body === 'string' ? body : JSON.stringify(body)),
})

beforeEach(() => {
  calls = []
  reply = () => response(200, {})
  mock.method(globalThis, 'fetch', async (url, init) => {
    calls.push({ url, ...init })
    return reply(url, init)
  })
})

afterEach(() => mock.restoreAll())

test('fetchShots asks for a limit and returns the list', async () => {
  reply = () => response(200, [{ id: 1 }])
  assert.deepEqual(await api.fetchShots(), [{ id: 1 }])
  await api.fetchShots(5)
  assert.deepEqual(calls.map((c) => c.url), ['/api/v1/shots?limit=100', '/api/v1/shots?limit=5'])
})

test('fetchBeans returns the list', async () => {
  reply = () => response(200, [{ id: 2, name: 'x' }])
  assert.deepEqual(await api.fetchBeans(), [{ id: 2, name: 'x' }])
  assert.deepEqual(calls.map((c) => c.url), ['/api/v1/beans'])
})

test('no network: reads and writes reject, they do not return empty', async () => {
  reply = () => { throw new TypeError('fetch failed') }
  await assert.rejects(api.fetchShots(), /fetch failed/)
  await assert.rejects(api.fetchBeans(), /fetch failed/)
  await assert.rejects(api.fetchCurve(9002), /fetch failed/)
  await assert.rejects(api.patchShot(1, {}), /fetch failed/)
})

test('a failed read throws with the status', async () => {
  reply = () => response(500, 'boom')
  await assert.rejects(api.fetchShots(), /shots: 500/)
  await assert.rejects(api.fetchBeans(), /beans: 500/)
  await assert.rejects(api.fetchCurve(9001), /shot 9001: 500/)
})

test('fetchCurve converts to seconds and grams, keeps the boiler temperature and asks once per shot', async () => {
  reply = () => response(200, {
    samples: [
      { t_ms: 0, weight_mg: 0, boiler_c: null },
      { t_ms: 1500, weight_mg: 2250, boiler_c: 93.4 },
      { t_ms: 1600, weight_mg: 2300 },
    ],
  })
  const curve = await api.fetchCurve(7)
  assert.deepEqual(curve, [{ t: 0, w: 0, c: null }, { t: 1.5, w: 2.25, c: 93.4 }, { t: 1.6, w: 2.3, c: null }])
  assert.equal(await api.fetchCurve(7), curve)
  assert.deepEqual(calls.map((c) => c.url), ['/api/v1/shots/7'])
})

test('a failed curve is not cached', async () => {
  reply = () => response(404, 'gone')
  await assert.rejects(api.fetchCurve(8))
  reply = () => response(200, { samples: [] })
  assert.deepEqual(await api.fetchCurve(8), [])
  assert.equal(calls.length, 2)
})

test('writes go to the right path, with a JSON body where there is one', async () => {
  await api.patchShot(3, { grind_dial: 7.9 })
  await api.postTasting(3, { rating: 4 })
  await api.postBean({ name: 'x' })
  await api.patchBean(2, { name: 'y' })
  await api.loadBean(2)
  await api.deleteShot(3)
  assert.deepEqual(
    calls.map((c) => [c.method, c.url, c.body]),
    [
      ['PATCH', '/api/v1/shots/3', '{"grind_dial":7.9}'],
      ['POST', '/api/v1/shots/3/tasting', '{"rating":4}'],
      ['POST', '/api/v1/beans', '{"name":"x"}'],
      ['PATCH', '/api/v1/beans/2', '{"name":"y"}'],
      ['POST', '/api/v1/beans/2/load', undefined],
      ['DELETE', '/api/v1/shots/3', undefined],
    ],
  )
  for (const c of calls.filter((c) => c.body !== undefined)) {
    assert.equal(c.headers['Content-Type'], 'application/json', c.url)
  }
})

test('a 204 gives null, any other success its JSON', async () => {
  reply = () => response(204)
  assert.equal(await api.deleteShot(1), null)
  reply = () => response(200, { id: 1 })
  assert.deepEqual(await api.patchShot(1, {}), { id: 1 })
})

test('a failed write throws with method, path, status and the server text', async () => {
  reply = () => response(409, 'grind epoch closed')
  await assert.rejects(api.patchShot(1, {}), /PATCH \/api\/v1\/shots\/1: 409 grind epoch closed/)
})

test('health is true on 2xx, false on an error status or no network', async () => {
  assert.equal(await api.health(), true)
  assert.equal(calls[0].url, '/healthz')
  reply = () => response(503, '')
  assert.equal(await api.health(), false)
  reply = () => { throw new TypeError('fetch failed') }
  assert.equal(await api.health(), false)
})
