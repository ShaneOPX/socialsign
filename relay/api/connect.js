const crypto = require('crypto');
const { env, redirectUri } = require('../lib/relay');

module.exports = (req, res) => {
  const state = crypto.randomBytes(16).toString('hex');
  const q = new URLSearchParams({
    client_key: env('TIKTOK_CLIENT_KEY'), response_type: 'code',
    scope: 'user.info.basic,user.info.stats', redirect_uri: redirectUri(), state,
  });
  res.setHeader('Set-Cookie', `st=${state}; HttpOnly; Secure; SameSite=Lax; Path=/api; Max-Age=600`);
  res.writeHead(302, { Location: 'https://www.tiktok.com/v2/auth/authorize/?' + q });
  res.end();
};
