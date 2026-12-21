const { seal, unseal, token } = require('../lib/relay');

const send = (res, status, obj) => { res.statusCode = status; res.setHeader('Content-Type', 'application/json'); res.setHeader('Cache-Control', 'no-store'); res.end(JSON.stringify(obj)); };

module.exports = async (req, res) => {
  if (req.method !== 'POST') return send(res, 405, { error: 'POST only' });
  let t = unseal(req.body && req.body.key);
  if (!t) return send(res, 401, { error: 'bad code' });
  let renewed = false;
  if (Date.now() > t.x - 5 * 60 * 1000) {
    const n = await token({ grant_type: 'refresh_token', refresh_token: t.r });
    if (n.error) return send(res, n.error === 'invalid_grant' ? 401 : 502, { error: n.error });
    t = { ...n, r: n.r || t.r };
    renewed = true;
  }
  const r = await fetch('https://open.tiktokapis.com/v2/user/info/?fields=display_name,follower_count', { headers: { Authorization: 'Bearer ' + t.a } });
  const j = await r.json().catch(() => ({}));
  const count = j.data && j.data.user && j.data.user.follower_count;
  const out = renewed ? { key: seal(t) } : {};
  // a renewed key must reach the sign even if the count lookup fails
  if (typeof count !== 'number') return send(res, 502, { error: (j.error && j.error.code) || 'no count', ...out });
  send(res, 200, { followers: count, ...out });
};
