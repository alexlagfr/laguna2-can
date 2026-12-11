#!/usr/bin/env python3
"""Écoute le CAN d'une Laguna II à travers un renifleur ESP32 branché en USB (rien n'est émis vers la voiture).
   Port : variable d'environnement CAN_PORT (défaut /dev/ttyACM0). Le renifleur doit afficher « ms ID octets »
   pour chaque trame qui change (voir esp32_sniffer/), et comprendre DUMP (bascule) et CLEAR.
   can_scan.py capture <fichier> [secondes]     enregistre les trames qui changent
   can_scan.py bilan <fichier>...               résume les identifiants et ce qui varie
   can_scan.py direct [secondes]                valeurs converties, rafraîchies en continu (Ctrl+C pour quitter)
   can_scan.py changements [secondes]           affiche chaque octet qui change, au moment où il change
   can_scan.py photo <fichier>                  état de tous les identifiants à l'instant (à comparer avant / après)"""
import os, re, select, sys, termios, time

PORT = os.environ.get('CAN_PORT', '/dev/ttyACM0')


def clear(fd):
    """Le renifleur oublie les dernières valeurs : chaque identifiant se réaffiche une fois."""
    os.write(fd, b'CLEAR\n')
    os.write(fd, b'HTTP POST /api/can/clear\n')     # même chose pour le firmware de l'écran d'origine


NAMES = {(0x731, 4): 'ceinture conducteur (0D débouclée, 0C bouclée)', (0x766, 0): 'ouvrants / veilleuses',
         (0x766, 5): 'feux / boîte', (0x766, 7): 'clignotants', (0x711, 0): 'frein à main', (0x711, 5): 'antibrouillard AR',
         (0x5EC, 4): 'antibrouillard AV', (0x386, 5): 'marche arrière', (0x7B1, 1): 'bouton vocal', (0x0FA, 4): 'pédale de frein'}
KNOWN = {0x0FA: 'régime, papillon, frein (octets 0-1, 3, 4)', 0x77A: 'eau, régulateur (0, 4, 7)', 0x741: 'vitesse (0-1)',
         0x201: 'volant (4-5)', 0x766: 'ouvrants, feux, boîte, clignotants (0, 5, 7)', 0x5EC: 'antibrouillard avant (4)',
         0x386: 'marche arrière (5)', 0x711: 'frein à main, antibrouillard arrière (0-1, 5)', 0x7B1: 'bouton vocal (1)'}
LINE = re.compile(r'^(\d+) ([0-9A-F]{3})((?: [0-9A-F]{2})*)\r?$')

def open_port(port):
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    a = termios.tcgetattr(fd)
    a[0] = a[1] = a[3] = 0
    a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL     # sans HUPCL : pas de redémarrage
    a[4] = a[5] = termios.B921600
    termios.tcsetattr(fd, termios.TCSANOW, a)
    termios.tcflush(fd, termios.TCIOFLUSH)
    return fd

def capture(path, seconds, port=PORT):
    fd = open_port(port)

    def read(duration, out):
        end = time.time() + duration
        while time.time() < end:
            if select.select([fd], [], [], 0.2)[0]:
                out.extend(os.read(fd, 8192))
    data = bytearray()
    os.write(fd, b'DUMP\n')
    try:
        read(seconds, data)
    finally:
        os.write(fd, b'DUMP\n')                             # DUMP est une bascule : on coupe
        read(0.5, data)
        os.close(fd)
    lines = [l for l in data.decode('utf-8', 'replace').split('\n') if LINE.match(l)]
    with open(path, 'w') as f:
        f.write(''.join(l.rstrip('\r') + '\n' for l in lines))
    print('%d trames enregistrées dans %s' % (len(lines), path))

class Live:
    """Dernière trame de chaque identifiant, et cumuls des compteurs depuis le lancement."""
    def __init__(self):
        self.f, self.count, self.history = {}, {}, []
        self.metres = self.fuel = 0.0
        self.levels = []

    def add(self, i, d):
        old = self.f.get(i)
        if old and i == 0x741 and len(d) >= 4:
            self.metres += ((d[2] << 8 | d[3]) - (old[2] << 8 | old[3])) % 65536 / 10
        if old and i == 0x77A and len(d) >= 2:
            self.fuel += (d[1] - old[1]) % 256 * 80e-6          # litres, à 80 µL par pas (supposé)
        self.f[i] = d
        self.count[i] = self.count.get(i, 0) + 1

    def get(self, i, fn):
        try:
            return fn(self.f[i])
        except (KeyError, IndexError):
            return None

    def screen(self, now):
        self.history.append((now, self.metres, self.fuel))
        while now - self.history[0][0] > 4:
            self.history.pop(0)
        g = self.get
        lvl = g(0x711, lambda d: d[7] & 0x7F)
        if lvl is not None:
            self.levels.append((now, lvl))
        while self.levels and now - self.levels[0][0] > 60:
            self.levels.pop(0)
        rows = []
        recent = [v for t, v in self.levels if now - t <= 10]
        rows.append('CARBURANT')
        rows.append('  %-30s %14s %-7s %s' % ('Brut, en temps réel', '--' if lvl is None else lvl, 'L', 'non lissé'))
        rows.append('  %-30s %14s %-7s %s' % ('Écart sur 10 s', '%d à %d' % (min(recent), max(recent)) if recent else '--', 'L', ''))

        def title(t):
            rows.append('\n' + t)

        def row(name, value, fmt='%s', unit='', trust=''):
            rows.append('  %-30s %14s %-7s %s' % (name, '--' if value is None else fmt % value, unit, trust))

        def bit(i, k, mask, yes, no):
            return g(i, lambda d: yes if d[k] & mask else no)
        s16 = lambda i, k: g(i, lambda d: ((d[k] << 8 | d[k + 1]) ^ 0x8000) - 0x8000)

        lv = sorted(v for _, v in self.levels)
        rows.append('  %-30s %14s %-7s %s' % ('Lissé (médiane 60 s)', lv[len(lv) // 2] if lv else '--', 'L', 'probable'))
        title('MOTEUR')
        row('Régime', g(0x0FA, lambda d: (d[0] << 8 | d[1]) / 8), '%.0f', 'tr/min', 'sûr')
        row('Papillon', g(0x0FA, lambda d: d[3] * 100 / 255), '%.0f', '%', 'sûr')
        row('Pression d\'admission (brut)', g(0x0FA, lambda d: d[2]), '%d', '', 'probable')
        row('Température d\'eau', g(0x77A, lambda d: d[0] - 40), '%d', '°C', 'sûr')
        row('Température d\'air admission', g(0x063, lambda d: d[7] - 40), '%d', '°C', 'probable')
        t, m, l = self.history[0]
        dm, dl, dt = self.metres - m, self.fuel - l, now - t
        row('Débit de carburant', dl / dt * 3600 if dt > 1 else None, '%.1f', 'L/h', 'confirmé (diag compteur)')
        row('Conso instantanée', dl / dm * 1e5 if dm > 5 else None, '%.1f', 'L/100', 'confirmé (échelle à étalonner)')
        row('Conso moyenne (depuis lancement)', self.fuel / self.metres * 1e5 if self.metres > 50 else None, '%.1f', 'L/100', '')
        row('Carburant consommé', self.fuel, '%.3f', 'L', '')

        title('ROULAGE')
        row('Vitesse réelle', g(0x741, lambda d: (d[0] << 8 | d[1]) / 100), '%.1f', 'km/h', 'sûr')
        row('Vitesse au compteur', g(0x731, lambda d: (d[5] << 8 | d[6]) / 100), '%.1f', 'km/h', 'sûr')
        row('Roues (3 capteurs ABS)', g(0x101, lambda d: '%.1f / %.1f / %.1f' % tuple((d[k] << 8 | d[k + 1]) / 100 for k in (0, 2, 4))), '%s', 'km/h', 'sûr')
        row('Accélération longitudinale', g(0x101, lambda d: (d[7] - 200) * 0.0525 / 9.81), '%+.2f', 'g', 'probable (capteur ESP)')
        row('Virage, capteur ESP 1 (brut)', s16(0x301, 0), '%+d', '', 'probable : suit le volant')
        row('Virage, capteur ESP 2 (brut)', s16(0x301, 2), '%+d', '', 'probable')
        row('Virage, capteur ESP 3 (brut)', s16(0x301, 4), '%+d', '', 'probable')
        row('Angle volant', g(0x201, lambda d: ((d[4] << 8 | d[5]) & 0x7FFF) / 10 * (1 if d[4] & 0x80 else -1)), '%+.1f', '°', 'sûr')
        row('Boîte', g(0x766, lambda d: {4: 'point mort', 5: 'rapport engagé'}.get(d[5] & 15, '?')), '%s', '', 'sûr')
        row('Marche arrière', bit(0x386, 5, 0x02, 'oui', 'non'), '%s', '', 'sûr')
        row('Pédale de frein', bit(0x0FA, 4, 0x40, 'appuyée', 'relâchée'), '%s', '', 'sûr')
        row('Frein à main', g(0x711, lambda d: 'serré' if (d[0] | d[1]) & 0x04 else 'desserré'), '%s', '', 'sûr')
        row('Régulateur (état, consigne)', g(0x77A, lambda d: '%02X, %s' % (d[4], d[7] if 30 <= d[7] <= 240 else '-')), '%s', 'km/h', 'sûr')
        row('Distance depuis le lancement', self.metres / 1000, '%.3f', 'km', 'sûr')
        row('Kilométrage total', g(0x711, lambda d: d[1] << 16 | d[2] << 8 | d[3]), '%d', 'km', 'sûr')

        title('HABITACLE ET CARROSSERIE')
        row('Ceinture conducteur', bit(0x731, 4, 0x01, 'débouclée', 'bouclée'), '%s', '', 'confirmé')
        row('Portes', bit(0x766, 2, 0x10, 'verrouillées', 'déverrouillées'), '%s', '', 'confirmé')
        row('Ouvrants', g(0x766, lambda d: ', '.join(n for n, mk in (('AVG', 8), ('AVD', 16), ('ARG', 32), ('ARD', 64), ('coffre', 128)) if d[0] & mk) or 'tout fermé'), '%s', '', 'sûr')
        row('Feux', g(0x766, lambda d: ', '.join(n for n, ok in (('veilleuses', d[0] & 4), ('croisement', d[5] & 0x80), ('route', d[5] & 0x40)) if ok) or 'éteints'), '%s', '', 'sûr')
        row('Antibrouillards AV / AR', g(0x5EC, lambda d: 'oui' if d[4] & 2 else 'non'), '%s', '', 'sûr')
        row('Clignotants', g(0x766, lambda d: {0: '-', 0x10: 'gauche', 0x20: 'droite', 0x30: 'détresse'}[d[7] & 0x30]), '%s', '', 'sûr')

        title('INCONNU (valeurs brutes)')
        for i in sorted(self.f):
            if i in (0x449, 0x49A, 0x5E6, 0x685, 0x769, 0x7A3, 0x7D1, 0x7D6, 0x75E, 0x1BA, 0x203):
                rows.append('  %03X  %s' % (i, self.f[i].hex(' ').upper()))
        return '\n'.join(rows).lstrip('\n')

def direct(seconds, port=PORT):
    fd = open_port(port)
    live, buf, screens = Live(), b'', sys.stdout.isatty()
    start = last = time.time()
    got = asked = 0
    os.write(fd, b'DUMP\n')
    time.sleep(0.2)
    clear(fd)       # chaque identifiant se réaffiche une fois
    try:
        while not seconds or time.time() - start < seconds:
            if select.select([fd], [], [], 0.1)[0]:
                buf += os.read(fd, 8192)
                *lines, buf = buf.split(b'\n')
                for l in lines:
                    m = LINE.match(l.decode('utf-8', 'replace'))
                    if m:
                        live.add(int(m[2], 16), bytes.fromhex(m[3]))
                        got += 1
            now = time.time()
            if not got and not asked and now - start > 2:      # le mode était déjà actif : on vient de le couper
                os.write(fd, b'DUMP\n')
                asked = 1
            if screens and now - last >= 0.5:
                print('\033[H\033[2J' + live.screen(now) + '\n\n%d trames reçues — Ctrl+C pour quitter' % got, flush=True)
                last = now
            elif not screens and now - last >= 0.5:
                live.screen(now)                                 # garde la fenêtre de la conso instantanée
                last = now
    except KeyboardInterrupt:
        pass
    finally:
        os.write(fd, b'DUMP\n')
        time.sleep(0.3)
        os.close(fd)
    if not screens:
        print(live.screen(time.time()) + '\n\n%d trames reçues' % got)

def changes(seconds, port=PORT, learn=6):
    """Apprend quelques secondes ce qui bouge tout seul, puis affiche le reste en direct."""
    fd = open_port(port)
    last, counts, buf = {}, {}, b''
    start = time.time()
    os.write(fd, b'DUMP\n')
    time.sleep(0.2)
    clear(fd)
    print('Apprentissage de %d s : ne touche à rien...' % learn, flush=True)
    ready = False
    try:
        while not seconds or time.time() - start < seconds:
            now = time.time() - start
            if not ready and now >= learn:
                noisy = {k for k, n in counts.items() if n >= 2}
                print('Prêt (%d octets agités ignorés). Actionne une commande, Ctrl+C pour quitter.\n' % len(noisy), flush=True)
                ready = True
            if not select.select([fd], [], [], 0.1)[0]:
                continue
            buf += os.read(fd, 8192)
            *lines, buf = buf.split(b'\n')
            for l in lines:
                m = LINE.match(l.decode('utf-8', 'replace').rstrip('\r'))
                if not m:
                    continue
                i, d = int(m[2], 16), bytes.fromhex(m[3])
                old = last.get(i)
                last[i] = d
                if not old:
                    continue
                for k in range(min(len(d), len(old))):
                    if d[k] == old[k]:
                        continue
                    if not ready:
                        counts[(i, k)] = counts.get((i, k), 0) + 1
                    elif (i, k) not in noisy:
                        bits = d[k] ^ old[k]
                        print('%6.1f s   %03X octet %d : %02X -> %02X   bits %s   %s' % (now, i, k, old[k], d[k],
                              ','.join(str(b) for b in range(8) if bits >> b & 1), NAMES.get((i, k), '')), flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        os.write(fd, b'DUMP\n')
        time.sleep(0.3)
        os.close(fd)

def photo(path, port=PORT):
    """Toutes les trames une fois : le renifleur vide sa table, chaque identifiant réapparaît."""
    fd = open_port(port)
    buf, first = bytearray(), {}
    def read(s):
        end = time.time() + s
        while time.time() < end:
            if select.select([fd], [], [], 0.1)[0]:
                buf.extend(os.read(fd, 8192))
    os.write(fd, b'DUMP\n')
    read(0.5)
    clear(fd)
    read(4)
    os.write(fd, b'DUMP\n')
    read(0.3)
    os.close(fd)
    for l in buf.decode('utf-8', 'replace').split('\n'):
        m = LINE.match(l.rstrip('\r'))
        if m:
            first.setdefault(m[2], m[3].strip())
    text = ''.join('%s  %s\n' % (k, first[k]) for k in sorted(first))
    open(path, 'w').write(text)
    print(text + '%d identifiants enregistrés dans %s' % (len(first), path))

def frames(path):
    for l in open(path, errors='replace'):
        m = LINE.match(l.rstrip('\n'))
        if m:
            yield int(m[2], 16), bytes.fromhex(m[3])

def summary(paths):
    ids = {}
    for p in paths:
        for i, d in frames(p):
            e = ids.setdefault(i, [0, []])
            e[0] += 1
            while len(e[1]) < len(d):
                e[1].append(set())
            for k, b in enumerate(d):
                e[1][k].add(b)
    for i in sorted(ids):
        n, cols = ids[i]
        var = ['o%d: %s' % (k, ('%02X..%02X (%d val.)' % (min(s), max(s), len(s))) if len(s) > 4 else
                            '/'.join('%02X' % v for v in sorted(s))) for k, s in enumerate(cols) if len(s) > 1]
        print('%03X %-5s %5d chg | %s' % (i, 'connu' if i in KNOWN else 'NOUV', n, ' ; '.join(var) or 'fixe : ' +
                                           ' '.join('%02X' % min(s) for s in cols)))
        if i in KNOWN:
            print('              (%s)' % KNOWN[i])

if __name__ == '__main__':
    if sys.argv[1] == 'capture':
        capture(sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 60)
    elif sys.argv[1] == 'photo':
        photo(sys.argv[2])
    elif sys.argv[1] == 'changements':
        changes(float(sys.argv[2]) if len(sys.argv) > 2 else 0)
    elif sys.argv[1] == 'direct':
        direct(float(sys.argv[2]) if len(sys.argv) > 2 else 0)
    else:
        summary(sys.argv[2:])
