#!/usr/bin/env python3
"""Simulateur sur PC : une page web locale qui pilote la carte par le câble USB.

    .venv/bin/python tools/simulateur.py        puis ouvrir http://127.0.0.1:8760

Ne redémarre pas la carte et n'envoie rien sur le CAN de la voiture."""
import base64, io, json, os, select, struct, sys, termios, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from PIL import Image

PORT = sys.argv[1] if len(sys.argv) > 1 else '/dev/ttyACM0'
ADDR = ('127.0.0.1', 8760)
lock = threading.Lock()


def serial(command, done, timeout):
    """Envoie une ligne et lit jusqu'à la ligne reconnue par done(). Le port n'est ouvert que le temps de l'échange."""
    with lock:
        fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            a = termios.tcgetattr(fd)
            a[0] = a[1] = a[3] = 0
            a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL      # sans HUPCL : pas de redémarrage
            a[4] = a[5] = termios.B921600
            termios.tcsetattr(fd, termios.TCSANOW, a)
            termios.tcflush(fd, termios.TCIFLUSH)
            # par petits paquets : la carte perd des caractères si tout arrive d'un coup pendant une copie écran
            data = ('\n' + command + '\n').encode()
            while data:
                select.select([], [fd], [], 1)
                data = data[os.write(fd, data[:32]):]
                termios.tcdrain(fd)
                time.sleep(0.002)
            lines, pending, end = [], b'', time.time() + timeout
            while time.time() < end:
                if not select.select([fd], [], [], 0.1)[0]:
                    continue
                pending += os.read(fd, 65536)
                *full, pending = pending.split(b'\n')
                for raw in full:
                    lines.append(raw.decode('utf-8', 'replace').strip())
                    if done(lines[-1]):
                        return lines
            raise TimeoutError('la carte ne répond pas (est-elle branchée, en cours de démarrage ?)')
        finally:
            os.close(fd)


def screenshot():
    lines = serial('SHOT', lambda s: s == 'SHOT END', 20)
    rows = [base64.b64decode(s + '=' * (-len(s) % 4))[:1024] for s in lines if len(s) > 1000]
    data = b''.join(rows)
    if len(data) != 512 * 300 * 2:
        raise ValueError('capture incomplète, recommencer')
    px = struct.unpack('<%dH' % (512 * 300), data)
    img = Image.new('RGB', (512, 300))
    img.putdata([((v >> 11) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31) for v in px])
    out = io.BytesIO()
    img.save(out, 'PNG')
    return out.getvalue()


PAGE = """<!DOCTYPE html><html lang="fr"><head><meta charset="utf-8"><title>Simulateur Laguna</title><style>
body{margin:0 auto;max-width:900px;padding:16px;background:#0b0e14;color:#eef2f8;font:15px system-ui,sans-serif}
h1{font-size:19px}h2{font-size:12px;text-transform:uppercase;letter-spacing:.08em;color:#8794a8;margin:0 0 10px}
.card{background:#151b26;border:1px solid #2a3444;border-radius:14px;padding:14px;margin-bottom:12px}
button,select{font:inherit;color:inherit;background:#222b3a;border:1px solid #2a3444;border-radius:9px;padding:9px 12px;cursor:pointer}
button.on{background:#ffcd00;border-color:#ffcd00;color:#111;font-weight:700}
.row{display:flex;flex-wrap:wrap;gap:8px}label{display:grid;grid-template-columns:130px 1fr 90px;gap:10px;align-items:center;margin:7px 0}
input[type=range]{accent-color:#ffcd00}img{max-width:100%;border-radius:10px;margin-top:10px}#msg{color:#8794a8;min-height:1.4em}
</style></head><body>
<h1>Simulateur Laguna <small id="msg"></small></h1>
<div class="card"><h2>Ouvrants</h2><div class="row" data-group="open"></div></div>
<div class="card"><h2>Éclairage</h2><div class="row" data-group="light"></div></div>
<div class="card"><h2>Conduite</h2><div class="row" data-group="drive"></div><div id="sliders"></div>
  <label>Régul. / limit.<select id="cruise"><option value="0">Désactivé</option></select><span></span></label></div>
<div class="card"><h2>Écran</h2><div class="row">
  <button data-cmd="PAGE 0">Accueil</button><button data-cmd="PAGE 1">Conduite</button><button data-cmd="PAGE 2">Voiture</button>
  <button id="shot">Capturer l'écran</button><button id="reset">Tout arrêter (retour au réel)</button></div>
  <img id="img" hidden></div>
<script>
const GROUPS={open:{doorFL:'Porte conducteur',doorFR:'Porte passager',doorRL:'Porte AR gauche',doorRR:'Porte AR droite',hood:'Capot',trunk:'Coffre'},
 light:{pos:'Veilleuses',low:'Croisement',high:'Route',fogFront:'Antibrouillard AV',fogRear:'Antibrouillard AR',turnL:'Clignotant G',turnR:'Clignotant D',hazard:'Détresse'},
 drive:{reverse:'Marche arrière',brakePedal:'Frein',handbrake:'Frein à main'}};
const SLIDERS=[['speed','Vitesse',0,220,1,0,'km/h'],['rpm','Régime',0,7000,50,850,'tr/min'],['coolant','Eau',0,125,1,85,'°C'],
 ['throttle','Papillon',0,100,1,0,'%'],['steer','Volant',-540,540,5,0,'°'],['cruiseSpd','Consigne',0,180,1,0,'km/h']];
const CRUISE=['Régulateur prêt','Régulateur actif','Régulateur en pause','Limiteur prêt','Limiteur actif','Limiteur en pause'];
const $=id=>document.getElementById(id);let state={},active=false,timer=0;
const say=t=>$('msg').textContent=t;
async function cmd(c){try{const r=await fetch('/cmd',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({cmd:c})});
 const j=await r.json();say(r.ok?'':j.error);return r.ok}catch(e){say('le programme simulateur.py ne tourne plus');return false}}
function payload(){const p={...state};for(const s of SLIDERS)p[s[0]]=+$(s[0]).value;p.cruise=+$('cruise').value;return p}
function send(){active=true;clearTimeout(timer);timer=setTimeout(()=>cmd('HTTP POST /api/body/simulate '+JSON.stringify(payload())),120)}
for(const [g,items] of Object.entries(GROUPS))for(const [k,name] of Object.entries(items)){const b=document.createElement('button');b.textContent=name;
 b.onclick=()=>{state[k]=!state[k];b.classList.toggle('on',state[k]);send()};b.dataset.key=k;document.querySelector(`[data-group=${g}]`).append(b)}
$('sliders').innerHTML=SLIDERS.map(([k,n,a,b,st,v,u])=>`<label>${n}<input type="range" id="${k}" min="${a}" max="${b}" step="${st}" value="${v}"><span><b id="v-${k}">${v}</b> ${u}</span></label>`).join('');
for(const [k] of SLIDERS)$(k).oninput=()=>{$('v-'+k).textContent=$(k).value;send()};
CRUISE.forEach((n,i)=>$('cruise').add(new Option(n,i+1)));$('cruise').onchange=send;
document.querySelectorAll('[data-cmd]').forEach(b=>b.onclick=()=>cmd(b.dataset.cmd));
$('reset').onclick=()=>{active=false;state={};document.querySelectorAll('[data-key]').forEach(b=>b.classList.remove('on'));cmd('HTTP POST /api/body/simulate {"reset":true}')};
$('shot').onclick=async()=>{say('capture en cours (l\\'écran se fige 5 s)…');const r=await fetch('/screen',{method:'POST',headers:{'Content-Type':'application/json'}});
 if(!r.ok)return say((await r.json()).error);$('img').src=URL.createObjectURL(await r.blob());$('img').hidden=false;say('')};
// la carte revient au réel après 2 minutes sans nouvelle commande : on entretient la simulation
setInterval(()=>{if(active)send()},60000);
</script></body></html>"""


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, code, kind, body):
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def local(self):
        # refuse tout ce qui ne vient pas de la page locale elle-même
        return self.headers.get('Host') in ('127.0.0.1:8760', 'localhost:8760')

    def do_GET(self):
        if self.path == '/' and self.local():
            self.reply(200, 'text/html; charset=utf-8', PAGE.encode())
        else:
            self.reply(404, 'text/plain', b'')

    def do_POST(self):
        if not self.local() or self.headers.get('Content-Type') != 'application/json':
            return self.reply(403, 'text/plain', b'')
        try:
            if self.path == '/screen':
                return self.reply(200, 'image/png', screenshot())
            command = json.loads(self.rfile.read(int(self.headers.get('Content-Length', 0))))['cmd']
            if '\n' in command or not command.startswith(('HTTP ', 'PAGE ')):
                raise ValueError('commande refusée')
            if command.startswith('PAGE '):
                command = 'HTTP GET /api/page?p=' + command[5:]
            lines = serial(command, lambda s: s.startswith('[HTTP]'), 6)
            if '200 OK' not in lines[-1]:
                raise ValueError(lines[-1])
            self.reply(200, 'application/json', b'{}')
        except Exception as e:
            self.reply(500, 'application/json', json.dumps({'error': str(e)}).encode())


if __name__ == '__main__':
    print(f'Simulateur : http://{ADDR[0]}:{ADDR[1]}   (carte sur {PORT}, Ctrl+C pour arrêter)')
    ThreadingHTTPServer(ADDR, Handler).serve_forever()
