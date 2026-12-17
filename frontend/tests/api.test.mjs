import {test} from 'node:test'
import assert from 'node:assert/strict'
// Set a browser-compatible storage before importing the singleton module.
function memoryStorage() {
  const data = new Map();
  return {
    getItem: key => data.get(key) ?? null, setItem: (key, value) => data.set(key, value),
             removeItem: key => data.delete(key), data
  }
}
globalThis.sessionStorage = memoryStorage()
const {createApi, ApiError} = await import('../src/api.js')
test('ambiguous response retry retains idempotency key without storing credentials', async () => {
const storage = memoryStorage(), keys = []
  const api = createApi({
storage, fetcher: async (_, options) => {
keys.push(options.headers['Idempotency-Key'])
if (keys.length === 1)
throw new Error('response lost after commit')
return new Response(JSON.stringify({data : {id : 9}}), {status : 200})
}
})
const body = {
  pickup_code : 'SECRET-CODE',
  contact : '13800000000',
  fee : 300
}
await assert.rejects(api.post('/errands', body),
                     error => error instanceof ApiError && error.uncertain)
assert.ok(!JSON.stringify([...storage.data ]).includes('SECRET-CODE'))
assert.deepEqual(await api.post('/errands', body), {id : 9})
assert.equal(keys[0], keys[1])
assert.equal(storage.data.size, 0)
})
test('known state conflict does not keep a successful-request key; 401 clears session centrally', async () => {
const storage = memoryStorage();
let unauthorized = 0
const api = createApi({
  storage,
  onUnauthorized : () => unauthorized++,
  fetcher : async () => new Response(
      JSON.stringify({error : {code : 'UNAUTHENTICATED', message : 'expired'}}), {status : 401})
})
await assert.rejects(api.post('/orders/1/pay'), error => error.status === 401)
assert.equal(unauthorized, 1);
assert.equal(storage.data.size, 0)
})
