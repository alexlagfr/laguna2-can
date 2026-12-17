#!/usr/bin/env python3
"""Interroge la carte SANS la redémarrer (ne touche pas aux lignes DTR/RTS) : serial_peek.py [CMD] [secondes]"""
import os, select, sys, termios, time

fd = os.open('/dev/ttyACM0', os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd)
a[0] = a[1] = a[3] = 0
a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL     # sans HUPCL
a[4] = a[5] = termios.B921600
termios.tcsetattr(fd, termios.TCSANOW, a)
os.write(fd, ((sys.argv[1] if len(sys.argv) > 1 else 'STAT') + '\n').encode())
end, out = time.time() + float(sys.argv[2] if len(sys.argv) > 2 else 3), b''
while time.time() < end:
    if select.select([fd], [], [], 0.2)[0]:
        out += os.read(fd, 4096)
print(out.decode('utf-8', 'replace'))
os.close(fd)
