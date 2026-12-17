#!/usr/bin/env python3
"""Page web des valeurs CAN converties, mise à jour en continu : http://localhost:8790
   (lit l'écran par USB sans le redémarrer ; rien n'est émis vers la voiture). Ctrl+C pour arrêter."""
import http.server, json, os, select, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import can_scan as c

live, lock, state = c.Live(), threading.Lock(), {'frames': 0, 'text': 'Connexion à l\'écran…', 'error': ''}

def reader():
    fd = c.open_port('/dev/ttyACM0')
    os.write(fd, b'DUMP\n')
    time.sleep(0.2)
    os.write(fd, b'HTTP POST /api/can/clear\n')
    buf, last, start = b'', 0, time.time()
    try:
        while True:
            if select.select([fd], [], [], 0.1)[0]:
                buf += os.read(fd, 8192)
                *lines, buf = buf.split(b'\n')
                with lock:
                    for l in lines:
                        m = c.LINE.match(l.decode('utf-8', 'replace').rstrip('\r'))
                        if m:
                            live.add(int(m[2], 16), bytes.fromhex(m[3]))
                            state['frames'] += 1
            now = time.time()
            if now - last >= 0.25:
                with lock:
                    if not state['frames'] and now - start > 2:      # le mode était déjà actif : on vient de le couper
                        os.write(fd, b'DUMP\n')
                        start = now + 3600
                    state['text'] = live.screen(now)
                last = now
    finally:
        os.write(fd, b'DUMP\n')
        os.close(fd)

PAGE = '''<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Laguna — CAN en direct</title>
<style>body{background:#0b0f16;color:#e8edf5;font:15px/1.45 ui-monospace,Menlo,monospace;margin:20px}
h1{font:600 20px system-ui;margin:0 0 4px}#n{color:#8a96a8;font:13px system-ui;margin-bottom:14px}
pre{margin:0;white-space:pre}.s{color:#f2c94c;font-weight:700}.ok{color:#56d39a}.p{color:#8fb7ff}.u{color:#8a96a8}</style>
<h1>Laguna II — données CAN en direct</h1><div id="n"></div><pre id="t"></pre>
<script>
const esc=s=>s.replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]));
async function tick(){try{const r=await (await fetch('/data')).json();
document.getElementById('n').textContent=r.frames+' trames reçues'+(r.error?' — '+r.error:'');
document.getElementById('t').innerHTML=esc(r.text).split('\\n').map(l=>/^[A-ZÉ]/.test(l)?'<span class="s">'+l+'</span>':
 l.replace(/(sûr|confirmé.*)$/,'<span class="ok">$1</span>').replace(/(probable.*)$/,'<span class="p">$1</span>')).join('\\n')}
catch(e){document.getElementById('n').textContent='serveur arrêté'}setTimeout(tick,250)}tick()</script>'''

class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path == '/data':
            with lock:
                body = json.dumps(state).encode()
            kind = 'application/json'
        else:
            body, kind = PAGE.encode(), 'text/html; charset=utf-8'
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(body)

def run():
    try:
        reader()
    except Exception as e:
        state['error'] = 'lecture de l\'écran : %s' % e

threading.Thread(target=run, daemon=True).start()
print('Ouvre http://localhost:8790 — Ctrl+C pour arrêter', flush=True)
http.server.ThreadingHTTPServer(('127.0.0.1', 8790), H).serve_forever()
