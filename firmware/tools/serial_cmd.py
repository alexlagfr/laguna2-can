#!/usr/bin/env python3
"""Port série de la carte : serial_cmd.py [--reset] "CMD[@attente]" ... [--shot fichier.png]"""
import base64, struct, sys, time
import serial
from PIL import Image

def read_for(p, sec):
    end = time.time() + sec
    while time.time() < end:
        line = p.readline()
        if line:
            print(line.decode('utf-8', 'replace').rstrip())

def shot(p, path):
    p.reset_input_buffer()
    p.write(b'SHOT\n')
    rows, on, end = [], False, time.time() + 30
    while time.time() < end:
        s = p.readline().decode('ascii', 'replace').strip()
        if s.startswith('SHOT 512'): on = True
        elif s == 'SHOT END': break
        elif on and len(s) > 1000: rows.append(base64.b64decode(s + '=' * (-len(s) % 4))[:1024])
    data = b''.join(rows)
    if len(data) != 512 * 300 * 2:
        print('capture incomplète', len(rows)); return
    img = Image.new('RGB', (512, 300))
    px = struct.unpack('<%dH' % (512 * 300), data)
    img.putdata([((v >> 11) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31) for v in px])
    img.save(path)
    print('capture ->', path)

p = serial.Serial(None, 921600, timeout=0.2)
p.port = '/dev/ttyACM0'
p.dtr = False
p.rts = False
p.open()
args = sys.argv[1:]
while args:
    a = args.pop(0)
    if a == '--reset':
        p.rts = True; time.sleep(0.2); p.rts = False
    elif a == '--shot':
        shot(p, args.pop(0))
    else:
        cmd, _, wait = a.partition('@')
        if cmd:
            p.write((cmd + '\n').encode())
        read_for(p, float(wait or 1))
