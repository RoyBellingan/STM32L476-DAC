#!/usr/bin/env python3
"""T19 on the PC: read the log, watch it live, send a command, make the report.
Use and wiring: docs/t19/t19.md. Needs only Python; `--swd` needs openocd.

  t19.py read  out.csv            the log, through the USB of the Nucleo
  t19.py read  out.csv --swd      the log, through a separate ST-LINK
  t19.py live [--swd]             one line per second
  t19.py cmd   mark|wave|erase|test-on|test-off [--swd]
  t19.py cmd   time [--swd]       set the clock of the board from this PC (UTC)
  t19.py report out.csv --places a,a_ant,b,b_ant,...
  t19.py check out.csv            the test signal: A2 wired to D12 and A0

--sn <serial> picks one ST-LINK when several are plugged in (both ways).
--khz 25 with --swd: a slow link, needed while the board runs on USB power.
"""
import argparse
import cmath
import csv
import glob
import itertools
import math
import os
import re
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time
import zlib

LOG_ADDR, LOG_SIZE = 0x08080000, 512 * 1024
MAIL = 0x10007F00
MAIL_CMD, MAIL_UTC, MAIL_CARD = MAIL + 64, MAIL + 72, MAIL + 76
REC = struct.Struct('<I HH I H h HH f ff I ff f hhI HH I')    # T19/Inc/rec.hpp
REC_OLD = struct.Struct('<I HH I H h HH f fff ff ffI HH I')
KHZ = None                                                    # --khz
MAGIC, MAGIC_A, MAGIC_B = 0x63393154, 0x61393154, 0x62393154    # A and B: older rows, see rec.hpp
WAVE_ADDR, WAVE_SLOT, WAVE_N, WAVE_MAGIC = 0x08040000, 21 * 2048, 6, 0x77393154
WAVE_HDR = struct.Struct('<IHHIIfHHII')       # wave.hpp, Hdr
CMDS = {'test-on': (1, 'test on'), 'test-off': (2, 'test off'), 'mark': (3, 'mark'), 'erase': (4, 'erase yes'),
        'wave': (5, 'wave'), 'time': (6, 'time')}
COLS = ('kind,boot,mark,t_s,flags,temp_c,vdda_mv,missed,f_hz,e_mv,b_mv,e_rest_mv,b_rest_mv,'
        'eb_deg,e_dc_mv,e_pk_mv,utc,air_c,rh').split(',')
F_ECLIP, F_ELOW, F_NOB, _, F_NEW, F_TEST, F_BCLIP, _, F_ADC, F_NOLSE, F_CHANGE, F_CARD, F_NOCARD = (1 << i for i in range(13))
FLAGS = 'E-clip E-low no-B - new self-test B-clip - adc no-crystal changing card no-card'.split()
CARD = ['no error', 'no answer: no card, no supply, or a wire', 'the first commands fail: supply or a bad wire',
        'does not become ready', 'setup fails', 'a read failed', 'a write failed']      # sd.hpp, Step

assert REC.size == REC_OLD.size == 64


# --- rows ---------------------------------------------------------------------

def parse_rec(raw, kind='L'):
    if len(raw) != 64:
        return None
    magic, crc = struct.unpack('<I56xI', raw)
    if magic not in (MAGIC, MAGIC_A, MAGIC_B) or crc != zlib.crc32(raw[:60]):
        return None
    if magic == MAGIC:
        _, boot, mark, t_s, flags, temp, vdda, missed, f, e, b, _, er, br, eb, air, rh, utc, dc, pk, _ = REC.unpack(raw)
        air, rh = (math.nan if x == -32768 else x / 10 for x in (air, rh))
    else:
        _, boot, mark, t_s, flags, temp, vdda, missed, f, e, b, _, er, br, eb, _, utc, dc, pk, _ = REC_OLD.unpack(raw)
        air = rh = math.nan
    utc = 0 if magic == MAGIC_A else utc                      # it was another value
    return dict(zip(COLS, (kind, boot, mark, t_s, flags, temp / 10, vdda, missed, f, e, b, er, br,
                           math.degrees(eb), dc, pk, utc, air, rh)))


def rows_from_image(img):
    rows, bad = [], 0
    end = len(img) // 64
    while end and img[(end - 1) * 64:end * 64] == b'\xff' * 64:
        end -= 1
    for i in range(end):
        r = parse_rec(img[i * 64:i * 64 + 64])
        if r is None:
            bad += 1
        else:
            rows.append(r)
    rows.sort(key=lambda r: (r['boot'], r['t_s']))        # after a card error, older rows come last
    return rows, bad


def rows_from_text(lines):
    rows, head = [], COLS
    for v in csv.reader(lines):
        if v and v[0] == '#kind':              # older files have other columns
            head = ['kind'] + v[1:]
        cols = head if len(v) == len(head) else COLS       # a new firmware goes on in the file of an old one
        if len(v) != len(cols) or v[0] not in ('L', 'D'):
            continue
        got = dict(zip(cols, v))
        r = {k: got.get(k, '0' if k == 'utc' else 'nan') for k in COLS}
        for k in COLS[1:]:
            r[k] = int(r[k], 0) if k in ('boot', 'mark', 't_s', 'flags', 'missed', 'utc') else float(r[k])
        rows.append(r)
    return rows


def waves_from_image(img):
    """[{boot, mark, t_s, n, fs_hz, vdda_mv, e, b}], e and b in mV at the pins"""
    out, end, key = [], 0, struct.pack('<I', WAVE_MAGIC)
    while (at := img.find(key, end)) >= 0:                    # one that was cut is skipped
        end = at + 4
        if len(img) < at + 32 or zlib.crc32(img[at:at + 28]) != struct.unpack_from('<I', img, at + 28)[0]:
            continue
        _, boot, mark, t_s, n, fs, vdda, gain, dcrc, _ = WAVE_HDR.unpack_from(img, at)
        data = img[at + 32:at + 32 + 4 * n]
        if len(data) != 4 * n or zlib.crc32(data) != dcrc:
            continue
        end = at + 32 + 4 * n
        v = struct.unpack(f'<{2 * n}H', data)
        mv = vdda / (4095 * 16)
        out.append(dict(boot=boot, mark=mark, t_s=t_s, n=n, fs_hz=fs, vdda_mv=vdda,
                        e=[x * mv / gain for x in v[:n]], b=[x * mv for x in v[n:]]))
    return out


def load(path):
    raw = open(path, 'rb').read()
    if raw[:4] in [struct.pack('<I', m) for m in (MAGIC, MAGIC_A, MAGIC_B)]:
        rows, bad = rows_from_image(raw)
        if bad:
            print(f'{bad} bad rows skipped')
        return rows
    rows = rows_from_text(raw.decode(errors='replace').splitlines())
    logged = [r for r in rows if r['kind'] == 'L']
    return logged or rows                      # a live capture has only D rows


def save(path, rows):
    with open(path, 'w', newline='') as f:
        f.write('#' + ','.join(COLS) + '\n')
        w = csv.writer(f)
        for r in rows:
            w.writerow([r['kind'], *(f'{r[k]:.4f}' if isinstance(r[k], float) else r[k] for k in COLS[1:])])


# --- serial port (Nucleo USB) ---------------------------------------------------

class Uart:
    def __init__(self, sn):
        ports = glob.glob('/dev/serial/by-id/*STLink*') + glob.glob('/dev/serial/by-id/*STLINK*')
        ports = [p for p in ports if not sn or sn in p]
        if len(ports) != 1:
            sys.exit(f'need one ST-LINK serial port, found {len(ports)}: {ports}. Use --sn or --swd')
        self.fd = os.open(ports[0], os.O_RDWR | os.O_NOCTTY)
        a = termios.tcgetattr(self.fd)
        a[0] = a[1] = a[3] = 0                                  # raw
        a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        a[4] = a[5] = termios.B460800
        termios.tcsetattr(self.fd, termios.TCSANOW, a)
        self.buf = b''
        self.send('')

    def send(self, s):
        os.write(self.fd, (s + '\r').encode())

    def lines(self, timeout):
        while True:
            while b'\n' in self.buf:
                ln, self.buf = self.buf.split(b'\n', 1)
                yield ln.decode(errors='replace').strip()
            if not select.select([self.fd], [], [], timeout)[0]:
                return
            self.buf += os.read(self.fd, 65536)


# --- separate ST-LINK (SWD), the program keeps running --------------------------

def openocd(sn, *cmds, quiet=True):
    a = ['openocd', '-f', 'interface/stlink.cfg']
    if sn:
        a += ['-c', f'adapter serial {sn}']
    a += ['-f', 'target/stm32l4x.cfg']
    if KHZ:
        a += ['-c', f'adapter speed {KHZ}']
    a += ['-c', 'init']
    for c in cmds:
        a += ['-c', c]
    a += ['-c', 'shutdown']
    r = subprocess.run(a, capture_output=True, text=True)
    text = r.stdout + r.stderr
    if r.returncode or 'Error:' in text:
        sys.exit('openocd failed:\n' + '\n'.join(text.splitlines()[-12:]))
    return text


def swd_dump(sn, addr, size):
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'x.bin')
        openocd(sn, f'dump_image {p} {addr:#x} {size:#x}')
        return open(p, 'rb').read()


# --- commands -------------------------------------------------------------------

def show(r):
    fl = ' '.join(n for i, n in enumerate(FLAGS) if r['flags'] >> i & 1)
    clock = time.strftime('%F %T', time.gmtime(r['utc'])) if r['utc'] else 'no time'
    print(f"{clock} | boot {r['boot']} test {r['mark']} t {r['t_s']:5d} s | E {r['e_mv']:7.2f} mV  B {r['b_mv']:7.2f} mV | "
          f"E-B {r['eb_deg']:8.2f} deg | "
          f"{r['f_hz']:.3f} Hz {r['temp_c']:.1f} C  air {r['air_c']:.1f} C {r['rh']:.1f} %  dc {r['e_dc_mv']:.0f} pk {r['e_pk_mv']:.0f} | {fl}", flush=True)


def cmd_read(o):
    if o.swd:
        rows, bad = rows_from_image(swd_dump(o.sn, LOG_ADDR, LOG_SIZE))
        print(f'{len(rows)} rows, {bad} bad')
    else:
        u = Uart(o.sn)
        u.send('dump')
        text, end = [], None
        for ln in u.lines(3.0):
            if ln.startswith('#end'):
                end = ln
                break
            text.append(ln)
        if end is None:
            sys.exit('no end of the dump: incomplete, nothing saved. Try again')
        rows = [r for r in rows_from_text(text) if r['kind'] == 'L']
        want = int(end.split('rows=')[1].split()[0])
        if len(rows) != want:
            sys.exit(f'{len(rows)} rows received, the board sent {want}: nothing saved. Try again')
        print(end)
    save(o.file, rows)
    print('saved', o.file)


def cmd_waves(o):
    """SWD only: saves the flash image as it is, waves_from_image() reads it"""
    img = swd_dump(o.sn, WAVE_ADDR, WAVE_N * WAVE_SLOT)
    open(o.file, 'wb').write(img)
    for w in waves_from_image(img):
        print(f"boot {w['boot']} test {w['mark']} t {w['t_s']} s: {w['n']} samples, {w['fs_hz']:.1f} per second")
    print('saved', o.file)


def cmd_live(o):
    if o.swd:
        last = None
        while True:
            m = swd_dump(o.sn, MAIL, 80)
            r = parse_rec(m[:64], 'D')
            if r and r['t_s'] != last:
                show(r)
                if r['flags'] & F_NOCARD:
                    e = struct.unpack('<I', m[76:])[0]
                    why = 'no FAT32 on it (exFAT does not work)' if e >> 8 == 13 else CARD[min(e & 0xFF, 6)]
                    print(f'    card: {why} (FatFs {e >> 8})')
                last = r['t_s']
            time.sleep(0.5)
    u = Uart(o.sn)
    while True:
        for ln in u.lines(3.0):
            r = rows_from_text([ln])
            if r:
                show(r[0])
        print('(no data for 3 s)', flush=True)


def set_time(o):
    """the clock of this PC, at the start of a second, then compared with the next row"""
    if o.swd:
        t = openocd(o.sn, 'set s [clock seconds]; while {[clock seconds] == $s} {}; '
                          f'mww {MAIL_UTC:#x} [clock seconds]; mww {MAIL_CMD:#x} {0x7E570000 | CMDS["time"][0]:#x}',
                    'sleep 2500', f'mdw {MAIL:#x} 17', 'echo "now [clock seconds]"')
        w = [int(x, 16) for ln in re.findall(r'^0x[0-9a-f]{8}: (.*)$', t, re.M) for x in ln.split()]
        r = parse_rec(struct.pack('<16I', *w[:16]), 'D') if len(w) == 17 else None
        done, now = r and w[16] == 0x600D0000 | CMDS['time'][0], int(re.search(r'^now (\d+)', t, re.M)[1])
    else:
        u = Uart(o.sn)
        time.sleep(1 - time.time() % 1)
        u.send(f'time {round(time.time())}')
        got = list(itertools.islice(u.lines(2.0), 4))
        done, r, now = 'ok' in got, None, int(time.time())
        for ln in got:
            r = (rows_from_text([ln]) or [r])[0]
    if not done or not r or not r['utc']:
        sys.exit('the clock is NOT set. No crystal, an old firmware, or a bad wire: try again')
    show(r)
    if not -2 <= r['utc'] - now <= 1:                         # the row is up to 1 s old, and is read later
        sys.exit(f'the clock of the board is {r["utc"] - now} s off')
    print('ok, the clock is set. It goes on through a reset, not through a power loss')


def cmd_cmd(o):
    if o.what == 'time':
        return set_time(o)
    n, text = CMDS[o.what]
    if o.swd:
        openocd(o.sn, f'mww {MAIL_CMD:#x} {0x7E570000 | n:#x}', 'sleep 4500' if o.what == 'erase' else 'sleep 1500')
        v = struct.unpack('<I', swd_dump(o.sn, MAIL_CMD, 4))[0]
        ok = v == 0x600D0000 | n
        print('ok' if ok else f'failed ({v:#010x}). Does the board run T19?')
    else:
        u = Uart(o.sn)
        u.send(text)
        ok = False
        for ln in u.lines(2.0):
            if ln.startswith(('ok', 'error')):
                ok = ln.startswith('ok')
                print(ln)
                break
    sys.exit(0 if ok else 1)


def mean_ang(v):
    z = sum(cmath.exp(1j * math.radians(x)) for x in v)
    m = math.degrees(cmath.phase(z))
    sd = math.sqrt(sum(((x - m + 180) % 360 - 180) ** 2 for x in v) / len(v))
    return m, sd


def spread(v):
    """peak to peak of angles in deg, around the first one"""
    d = [(x - v[0] + 180) % 360 - 180 for x in v]
    return max(d) - min(d)


def places(rows, settle, tail):
    out = []
    for key in sorted({(r['boot'], r['mark']) for r in rows}):
        g = [r for r in rows if (r['boot'], r['mark']) == key]
        t0, t1 = g[0]['t_s'], g[-1]['t_s']
        changing = [r['t_s'] for r in g if r['flags'] & F_CHANGE]
        if changing:                           # the time counts from the end of the short
            t0 = changing[-1] + 1
        use = [r for r in g if t0 + settle <= r['t_s'] <= t1 - tail
               and not r['flags'] & (F_CHANGE | F_NEW | F_TEST | F_ECLIP | F_ELOW | F_ADC | F_CARD)]
        out.append((key, g, use))
    return out


def cmd_report(o):
    rows = load(o.file)
    if o.boot:
        rows = [r for r in rows if r['boot'] == o.boot]
    P = places(rows, o.settle, o.tail)
    names = o.places.split(',') if o.places else []
    top = max((key[1] for key, _, _ in P), default=-1)
    if names and len(names) != top + 1:
        print(f'NOTE: {len(names)} names, but the tests go from 0 to {top}. Check the list below.')
    print(f'not used: the short, {o.settle} s after it, and the last {o.tail} s of every test')
    print(f'{"name":8s} boot/test {"used":>9s} {"E mV":>7s} {"load A":>7s} | {"E-B deg":>8s} {"sd":>5s} | drift mrad | flags')
    table = []
    for key, g, use in P:
        name = names[key[1]] if key[1] < len(names) else f'test {key[1]}'
        fl = 0
        for r in g:
            fl |= r['flags'] & ~(F_NEW | F_CHANGE)
        ft = ' '.join(n for k, n in enumerate(FLAGS) if fl >> k & 1)
        if not use:
            print(f'{name:8s} {key[0]:4d}/{key[1]:<4d} {0:4d}/{len(g):<4d}  no usable rows | {ft}')
            continue
        n = len(use)
        e = sum(r['e_mv'] for r in use) / n
        amp = sum(r['b_mv'] for r in use) / n / 22.0             # 1:1000 and 22 Ohm
        v = [r['eb_deg'] for r in use if not math.isnan(r['eb_deg'])]
        ang = mean_ang(v) if len(v) > n / 2 else None
        drift = float('nan')
        if ang:
            ten = [mean_ang(v[j:j + 10])[0] for j in range(0, len(v) - 9, 10)]
            drift = math.radians(spread(ten)) * 1e3 if ten else drift
        s = f'{ang[0]:8.2f} {ang[1]:5.2f}' if ang else f'{"-":>8s} {"-":>5s}'
        print(f'{name:8s} {key[0]:4d}/{key[1]:<4d} {n:4d}/{len(g):<4d} {e:7.2f} {amp:7.2f} | {s} | {drift:10.1f} | {ft}')
        table.append((name, e, ang))
    if not names:
        print('\nGive --places (a, b, c, d, a2, ...; add _ant for the antenna) for the verdict.')
        return
    print()
    for label, ant in (('clamp', False), ('antenna', True)):
        sel = [t for t in table if t[0][0] in 'abcd' and t[0].endswith('_ant') == ant]
        v = [(t[0], t[1], t[2][0]) for t in sel if t[2]]
        if len(v) < 2:
            continue
        pp = math.radians(spread([x[2] for x in v])) * 1e3
        lo, hi = min(x[1] for x in v), max(x[1] for x in v)
        print(f'{label:8s} against clamp B: {len(v)} places, phase {pp:6.0f} mrad p-p (limit 100), '
              f'E {lo:.1f} - {hi:.1f} mV')
        if not ant:
            ok = pp <= 100 and lo >= 0.2 * hi
            print(f'         {"within the limits" if ok else "OUTSIDE the limits"}'
                  f'{"" if lo >= 0.2 * hi else ": E falls below 20 % of its maximum, look for a null"}')
    print('The meaning of each result: TX_R6 todo/eFieldSensorStudyReview.md, T19.')


def cmd_check(o):
    run = []                                   # the last run of rows with the test signal
    for r in load(o.file):
        if r['flags'] & F_TEST:
            if run and (r['boot'] != run[-1]['boot'] or r['t_s'] != run[-1]['t_s'] + 1):
                run = []
            run.append(r)
    use = [r for r in run[2:] if not r['flags'] & (F_ECLIP | F_ADC)]
    if len(use) < 5:
        sys.exit('need 7 rows or more with the test signal on')
    bad = 0
    n = len(use)
    m = {k: sum(r[k] for r in use) / n for k in ('e_mv', 'b_mv', 'f_hz', 'vdda_mv')}

    def line(what, got, want, tol, unit):
        nonlocal bad
        ok = abs(got - want) <= tol                               # NaN fails
        bad += not ok
        print(f'{"ok  " if ok else "FAIL"} {what:28s} {got:9.3f}  want {want:g} +- {tol:g} {unit}')

    want = round(70.7 * m['vdda_mv'] / 3300, 1)                 # the DAC follows the supply
    line('B amplitude', m['b_mv'], want, 3, 'mV rms')
    line('E / B (gain of the PGA)', m['e_mv'] / max(m['b_mv'], 1e-9), 1, 0.02, '')
    line('frequency', m['f_hz'], 49.9993, 0.0005, 'Hz')
    a, sd = mean_ang([r['eb_deg'] for r in use]) if not any(math.isnan(r['eb_deg']) for r in use) else (math.nan, 0)
    line(f'phase EB (sd {sd:.3f})', a, 0, 0.3, 'deg')
    print('FAILED' if bad else 'all ok')
    sys.exit(1 if bad else 0)


ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
sub = ap.add_subparsers(dest='c', required=True)
for name, fn in (('read', cmd_read), ('waves', cmd_waves), ('live', cmd_live), ('cmd', cmd_cmd), ('report', cmd_report), ('check', cmd_check)):
    p = sub.add_parser(name)
    p.set_defaults(fn=fn)
    if name in ('read', 'waves', 'report', 'check'):
        p.add_argument('file')
    if name == 'cmd':
        p.add_argument('what', choices=CMDS)
    if name in ('read', 'waves', 'live', 'cmd'):
        p.add_argument('--swd', action='store_true')
        p.add_argument('--sn')
        p.add_argument('--khz', type=int)
    if name == 'report':
        p.add_argument('--places')
        p.add_argument('--boot', type=int)
        p.add_argument('--settle', type=int, default=5)
        p.add_argument('--tail', type=int, default=3)
if __name__ == '__main__':
    o = ap.parse_args()
    KHZ = getattr(o, 'khz', None)
    try:
        o.fn(o)
    except KeyboardInterrupt:
        pass
