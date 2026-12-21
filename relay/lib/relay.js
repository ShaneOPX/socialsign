// SocialSign relay: shared code. SPDX-License-Identifier: GPL-3.0-or-later
// Environment variables: TIKTOK_CLIENT_KEY, TIKTOK_CLIENT_SECRET, SEAL_KEY (32+ random characters), BASE_URL
const crypto = require('crypto');

function env(name) {
  const v = process.env[name];
  if (!v) throw new Error('Missing environment variable ' + name);
  return v.trim();
}
function sealKey() {
  const k = env('SEAL_KEY');
  if (k.length < 32) throw new Error('SEAL_KEY must be 32 characters or more');
  return crypto.createHash('sha256').update(k).digest();
}
// The sign stores the tokens, but encrypted so only this relay can read them.
function seal(obj) {
  const iv = crypto.randomBytes(12);
  const c = crypto.createCipheriv('aes-256-gcm', sealKey(), iv);
  const body = Buffer.concat([c.update(JSON.stringify(obj)), c.final()]);
  return Buffer.concat([iv, c.getAuthTag(), body]).toString('base64url');
}
function unseal(text) {
  const key = sealKey();
  try {
    const b = Buffer.from(String(text), 'base64url');
    const d = crypto.createDecipheriv('aes-256-gcm', key, b.subarray(0, 12), { authTagLength: 16 });
    d.setAuthTag(b.subarray(12, 28));
    return JSON.parse(Buffer.concat([d.update(b.subarray(28)), d.final()]).toString());
  } catch { return null; }
}
async function token(params) {
  const r = await fetch('https://open.tiktokapis.com/v2/oauth/token/', {
    method: 'POST',
    headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams({ client_key: env('TIKTOK_CLIENT_KEY'), client_secret: env('TIKTOK_CLIENT_SECRET'), ...params }),
  });
  const j = await r.json().catch(() => ({}));
  if (!j.access_token) return { error: j.error || 'http_' + r.status };
  return { a: j.access_token, r: j.refresh_token, x: Date.now() + (j.expires_in || 3600) * 1000 };
}
const redirectUri = () => env('BASE_URL').replace(/\/+$/, '') + '/api/callback';

module.exports = { env, seal, unseal, token, redirectUri };
