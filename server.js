// Servidor estático mínimo (sem dependências). Uso: node server.js
const http = require('http');
const fs = require('fs');
const path = require('path');

const root = __dirname;
const port = process.env.PORT || 5173;
const types = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css' };

http.createServer((req, res) => {
  let url;
  try { url = decodeURIComponent(req.url.split('?')[0]); } catch { res.writeHead(400).end(); return; }
  const file = path.join(root, url === '/' ? 'index.html' : url);
  const type = types[path.extname(file)];
  if (!file.startsWith(root + path.sep) || !type) { res.writeHead(404).end('404'); return; }
  fs.readFile(file, (err, data) => {
    if (err) { res.writeHead(404).end('404'); return; }
    res.writeHead(200, { 'Content-Type': type, 'Cache-Control': 'no-store' }).end(data);
  });
}).listen(port, '127.0.0.1', () => console.log(`Zest Studio em http://localhost:${port}`));
