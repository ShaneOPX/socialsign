const { seal, token, redirectUri } = require('../lib/relay');

function page(res, status, html) {
  res.statusCode = status;
  res.setHeader('Content-Type', 'text/html; charset=utf-8');
  res.setHeader('Cache-Control', 'no-store');
  res.setHeader('Referrer-Policy', 'no-referrer');
  res.end('<!doctype html><meta name=viewport content="width=device-width,initial-scale=1"><body style="font-family:system-ui;max-width:520px;margin:24px auto;padding:0 12px">' + html);
}

module.exports = async (req, res) => {
  const { code, state } = req.query;
  const cookie = /(?:^|;\s*)st=([a-f0-9]{32})/.exec(req.headers.cookie || '');
  if (!code || !cookie || cookie[1] !== state) return page(res, 400, '<h3>That did not work.</h3><p><a href="/api/connect">Try again</a></p>');
  const t = await token({ grant_type: 'authorization_code', code: String(code), redirect_uri: redirectUri() });
  if (t.error) return page(res, 502, '<h3>TikTok did not accept the login.</h3><p><a href="/api/connect">Try again</a></p>');
  page(res, 200, '<h3>TikTok connected</h3><p>Copy this code into your sign: Settings, Connect code. Treat it like a password.</p>' +
    `<textarea id=c rows=7 style="width:100%" readonly>${seal(t)}</textarea>` +
    '<p><button onclick="navigator.clipboard.writeText(document.getElementById(\'c\').value);this.textContent=\'Copied\'">Copy</button></p>');
};
