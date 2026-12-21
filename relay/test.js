Object.assign(process.env, { TIKTOK_CLIENT_KEY: 'k', TIKTOK_CLIENT_SECRET: 's', SEAL_KEY: 'x'.repeat(40), BASE_URL: 'https://example.test/' });
const assert = require('assert'); const { seal, unseal } = require('./lib/relay'); const h = require('./api/followers');
const run = async key => { const res = { setHeader() {}, end(b) { this.body = JSON.parse(b); } }; await h({ method: 'POST', body: { key } }, res); return res; };
(async () => {
  global.fetch = async url => ({ status: 200, json: async () => url.includes('oauth') ? { access_token: 'new', refresh_token: 'r2', expires_in: 86400 } : { data: { user: { follower_count: 42 } } } });
  let r = await run(seal({ a: 'a', r: 'r', x: Date.now() + 3600e3 })); assert.deepStrictEqual(r.body, { followers: 42 });
  r = await run(seal({ a: 'a', r: 'r', x: 0 })); assert.strictEqual(r.body.followers, 42); assert.strictEqual(unseal(r.body.key).r, 'r2');
  r = await run('junk'); assert.strictEqual(r.statusCode, 401);
  console.log('relay tests passed; sealed code length', seal({ a: 'a'.repeat(80), r: 'r'.repeat(80), x: Date.now() }).length);
})();
