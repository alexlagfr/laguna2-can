#!/usr/bin/env python3
"""Écoute une durée donnée et liste, dans l'ordre, les octets qui changent (pour repérer une commande).
   can_event.py <fichier> [secondes]    — rien n'est émis vers la voiture"""
import os, select, sys, time
import can_scan as c

path, seconds = sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 60
fd = c.open_port('/dev/ttyACM0')
buf = bytearray()

def read(s):
    end = time.time() + s
    while time.time() < end:
        if select.select([fd], [], [], 0.1)[0]:
            buf.extend(os.read(fd, 8192))

os.write(fd, b'DUMP\n')
read(0.3)
os.write(fd, b'HTTP POST /api/can/clear\n')       # chaque identifiant se réaffiche une fois : état de départ
try:
    read(seconds)
finally:
    os.write(fd, b'DUMP\n')
    read(0.3)
    os.close(fd)

lines = [m for m in (c.LINE.match(l.rstrip('\r')) for l in buf.decode('utf-8', 'replace').split('\n')) if m]
open(path, 'w').write(''.join(m[0].rstrip('\r') + '\n' for m in lines))
frames = [(int(m[1]), m[2], bytes.fromhex(m[3])) for m in lines]
# octets qui varient sans arrêt (mesures, compteurs) : écartés
values = {}
for _, i, d in frames:
    for k, b in enumerate(d):
        values.setdefault((i, k), []).append(b)
busy = {key for key, v in values.items() if sum(a != b for a, b in zip(v, v[1:])) > 25}
last, t0 = {}, frames[0][0]
print('%d trames, %d octets agités écartés' % (len(frames), len(busy)))
for t, i, d in frames:
    old = last.get(i)
    last[i] = d
    if not old:
        continue
    diff = ['o%d %02X>%02X' % (k, old[k], d[k]) for k in range(min(len(d), len(old))) if d[k] != old[k] and (i, k) not in busy]
    if diff:
        print('%6.1f s  %s  %s' % ((t - t0) / 1000, i, '  '.join(diff)))
