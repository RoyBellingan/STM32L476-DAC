#!/usr/bin/env python3
"""Recomputes every number of the report from the raw data and writes data/clamp_data.json.

    /home/roy/Public/DHO900/.venv/bin/python docs/t19/report/make_data.py [folder with the scope captures]

Board: data/raw/*.bin.gz (flash dumps, layout in T19/Inc/rec.hpp and wave.hpp).
Scope: aq_* folders of the DHO900, not in this repository (80 MB each).
All levels are the 50 Hz part, mV rms. All phases in degrees.
"""
import gzip, json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../../../tools'))
import t19

SCOPE = sys.argv[1] if len(sys.argv) > 1 else '/home/roy/Public/DHO900'
KDIV = 1200900 / 900                     # divider 1.2 M / 0.9 k
R1 = 150e3                               # from D12 to the bias
# Phase lead of a clamp on 20 Ohm against the true current: TX_R6 Core/Src/Renew/clamp_phase_comp.cpp,
# clampPhaseMappingHp (A, rad). Checked below with the harmonics (D['lead']).
LEAD_A = (0.12707, 0.18952, 0.44879, 3.31240)
LEAD_RAD = (0.15840608, 0.15397294, 0.15020303, 0.12409290)
D = {}
deg = lambda z: float(np.degrees(np.angle(z)))
r_ = lambda v, n=3: [None if not np.isfinite(x) else round(float(x), n) for x in v]


def lead(b_mv):
    """degrees, from the clamp B level in mV on 22 Ohm (1:1000)"""
    return np.degrees(np.interp(np.asarray(b_mv, np.float64) / 22, LEAD_A, LEAD_RAD))


def raw(name):
    return gzip.open(f'{HERE}/data/raw/{name}.bin.gz').read()


def rows(name):
    q, bad = t19.rows_from_image(raw(name))
    return q


def col(q, k):
    return np.array([r[k] for r in q], np.float64)


def ang_stats(a):
    a = a[np.isfinite(a)]
    return dict(n=len(a), mean=round(float(a.mean()), 2), sd=round(float(a.std()), 2)) if len(a) else dict(n=0)


# ---- scope ------------------------------------------------------------------------
def load(cap, chans, dec):
    out = {}
    for c in chans:
        m = json.load(open(f'{SCOPE}/{cap}/_CHAN{c}.json'))
        x = np.fromfile(f'{SCOPE}/{cap}/_CHAN{c}.bin', '<i2').astype(np.float64) * m['scale'] + m['offset']
        n = len(x) // dec
        out[c] = x[:n * dec].reshape(n, dec).mean(1)
    return out, m['dt'] * dec


def ph(x, f, dt, a=0, b=None):
    b = len(x) if b is None else b
    w = np.hanning(b - a)
    t = np.arange(a, b) * dt
    s = x[a:b]
    return np.sum((s - s.mean()) * w * np.exp(-2j * np.pi * f * t)) / w.sum() * math.sqrt(2)


def mains_f(x, dt):
    f = 50.0
    L = round(0.2 / dt)
    for _ in range(4):
        p = np.unwrap([np.angle(ph(x, f, dt, a, a + L)) for a in range(0, len(x) - L, L // 2)])
        f += np.polyfit(np.arange(len(p)) * (L // 2) * dt, p, 1)[0] / 2 / np.pi
    return f


D['scope27'] = {}
for cap in ('aq_2026-12-27_212804', 'aq_2026-12-27_213936', 'aq_2026-12-27_214118'):
    ch, dt = load(cap, (1, 2, 3), 10)
    f = mains_f(ch[2], dt)
    W = round(1 / f / dt)
    st = range(0, len(ch[2]) - 4 * W, 4 * W)
    Z = {c: np.array([ph(ch[c], f, dt, a, a + 4 * W) for a in st]) * 1e3 for c in ch}
    ez = Z[3] / (Z[2] / np.abs(Z[2]))
    D['scope27'][cap] = dict(f=round(f, 3), t=r_([(a + 2 * W) * dt for a in st], 2), e=r_(np.abs(ez), 2),
                             ev=r_(np.degrees(np.angle(ez)), 2), i=r_(np.abs(Z[1]), 1), v=r_(np.abs(Z[2]) * KDIV / 1e3, 1))

D['scope29'] = {}
for cap, sv in (('aq_2026-12-29_154458', None), ('aq_2026-12-29_155551', None)):
    ch, dt = load(cap, (1, 2), 20)
    i, v = ch[1], ch[2]
    f = mains_f(v, dt)
    # One of the two is inverted in the first capture. The power must be positive.
    sg = np.sign(np.mean((i - i.mean()) * (v - v.mean())))
    i = i * sg
    V, I = ph(v, f, dt), ph(i, f, dt)
    P = float(np.mean((i - i.mean()) * (v - v.mean())) * KDIV)
    # mean period, 200 bins, zero = rising zero crossing of the 50 Hz voltage
    k = (((2 * np.pi * f * np.arange(len(v)) * dt + np.angle(V) + np.pi / 2) % (2 * np.pi)) / 2 / np.pi * 200).astype(int) % 200
    per = lambda x: np.array([np.mean((x - x.mean())[k == j]) for j in range(200)])
    D['scope29'][cap] = dict(f=round(f, 3), volts=round(float(abs(V)) * KDIV, 1), amps_1ohm=round(float(abs(I)), 4), P=round(P, 1),
                             S=round(float(i.std() * v.std() * KDIV), 1), pf=round(P / float(i.std() * v.std() * KDIV), 3),
                             iv=round(deg(I / V), 2), v_per=r_(per(v) * KDIV, 1), i_per=r_(per(i), 4),
                             vh={h: [round(abs(ph(v, h * f, dt)) / abs(V) * 100, 3),
                                     round(deg(ph(v, h * f, dt) / (V / abs(V)) ** h), 1)] for h in range(2, 26)},
                             ih={h: round(abs(ph(i, h * f, dt)) / abs(I) * 100, 2) for h in range(2, 26)})
PSU_LEAD = D['scope29']['aq_2026-12-29_154458']['iv']

# ---- run 1: 330 s on the cell ------------------------------------------------------
q = [r for r in rows('t19_battery4') if r['boot'] == 3]
t, e, b, eb = (col(q, k) for k in ('t_s', 'e_mv', 'b_mv', 'eb_deg'))
chg = np.array([bool(r['flags'] & 1024) for r in q])
psu = float(np.median(b[(b > 2.9) & (b < 3.2)]))
ev = eb + np.degrees(np.arcsin(np.clip(psu * math.sin(math.radians(PSU_LEAD)) / b, -1, 1)))
ev = ev + lead(b)
# The PSU correction holds only while the PSU runs. In standby (rest of B near 1 mV, not 4) its current is another one.
ev[(b < 2.5) | (col(q, 'b_rest_mv') < 2.5) | (t < 131)] = np.nan   # it ran from 131 s on
q1 = (t >= 263) & (t <= 412)
m10 = [float(np.nanmean(ev[(t >= a) & (t < a + 10)])) for a in range(263, 413, 10)]
part = lambda a, z, lim=3.2: (t >= a) & (t <= z) & (b < lim) & np.isfinite(ev)
D['run1'] = dict(t=r_(t, 0), e=r_(e, 2), ev=r_(ev, 2), b=r_(b, 2), chg=[int(x) for x in chg], temp=r_(col(q, 'temp_c'), 1),
                 vdda=r_(col(q, 'vdda_mv'), 0), mark=[r['mark'] for r in q], psu_mv=round(psu, 3),
                 quiet=dict(e=[round(float(e[q1].min()), 2), round(float(e[q1].max()), 2)], ev=ang_stats(ev[q1]), m10=r_(m10, 2),
                            m10_pp_mrad=round(math.radians(max(m10) - min(m10)) * 1e3, 1),
                            temp=[float(col(q, 'temp_c')[q1].min()), float(col(q, 'temp_c')[q1].max())]))
# everything after the PSU ran and before the hand came back; and the 11 s before the USB went in, with a person at the board
w10 = [float(np.nanmean(ev[(t >= a) & (t < a + 10)])) for a in range(131, 431, 10)]
far, near, usb = (t >= 428) & (t <= 438), (t >= 440) & (t <= 450), (t >= 452)
D['run1']['whole'] = dict(m10=r_(w10, 2), pp_mrad=round(math.radians(max(w10) - min(w10)) * 1e3, 1))
D['run1']['person'] = {k: [round(float(e[s].mean()), 1), round(float(np.nanmean(ev[s])), 2)] for k, s in (('far', far), ('near', near), ('usb', usb))}
# noise against the averaging time, in the quiet part, slow change removed by differences
y = ev[q1]; y = y[np.isfinite(y)]
D['run1']['allan'] = [[n, round(float(np.sqrt(np.mean(np.diff(y[:len(y) // n * n].reshape(-1, n).mean(1)) ** 2) / 2)) * 17.4533, 2)]
                      for n in (1, 2, 3, 5, 10, 15, 25)]

# ---- run 2: wires moved, hand near -------------------------------------------------
q = [r for r in rows('t19_battery5') if r['boot'] == 4]
t, e, b, eb = (col(q, k) for k in ('t_s', 'e_mv', 'b_mv', 'eb_deg'))
eb2 = np.where(b > 4.0, eb + lead(b), np.nan)    # the iron only: resistive, so the current is in phase with V
chg = np.array([bool(r['flags'] & 1024) for r in q])
D['run2'] = dict(t=r_(t, 0), e=r_(e, 2), ev=r_(eb2, 2), b=r_(b, 2), chg=[int(x) for x in chg], mark=[r['mark'] for r in q],
                 temp=r_(col(q, 'temp_c'), 1))
s = np.isfinite(eb2) & ~chg & (t <= 503)
D['run2']['pp'] = [round(float(eb2[s].min()), 2), round(float(eb2[s].max()), 2)]

# ---- USB in / out ------------------------------------------------------------------
q = [r for r in rows('t19_battery7') if r['boot'] == 5]
t, e, b, eb = (col(q, k) for k in ('t_s', 'e_mv', 'b_mv', 'eb_deg'))
chg = np.array([bool(r['flags'] & 1024) for r in q]); mk = col(q, 'mark')
D['usb_log'] = dict(t=r_(t, 0), e=r_(e, 2), eb=r_(np.where(b > 2, eb, np.nan), 2), b=r_(b, 3), chg=[int(x) for x in chg],
                    mark=[int(x) for x in mk])
sel = {'in': (mk == 8) & ~chg, 'out': (mk == 9) & ~chg, 'in again': (mk == 10) & (t >= t[mk == 10][-1] - 60)}
D['usb_sum'] = {n: dict(e=round(float(np.median(e[s])), 2), b=round(float(np.median(b[s])), 3),
                        eb=round(float(np.nanmedian(eb[s])), 2), n=int(s.sum())) for n, s in sel.items()}
D['waves'] = []
for w in t19.waves_from_image(raw('t19_waves_usb')):
    x, y = np.asarray(w['e'], np.float64), np.asarray(w['b'], np.float64)
    dt = 1 / w['fs_hz']
    f = max(np.arange(49.9, 50.1, .0005), key=lambda g: abs(ph(x, g, dt)))
    B, E = ph(y, f, dt), ph(x, f, dt)
    vref = np.angle(B) - math.radians(PSU_LEAD + lead(abs(B)))      # the mains voltage, from the PSU current
    k = (((2 * np.pi * f * np.arange(len(x)) * dt + vref + np.pi / 2) % (2 * np.pi)) / 2 / np.pi * 100).astype(int) % 100
    per = lambda s: np.array([np.median((s - s.mean())[k == j]) for j in range(100)])
    H = {h: ph(x, h * f, dt) for h in range(1, 26)}
    HB = {h: ph(y, h * f, dt) for h in range(1, 26)}
    # The voltage from the clamp: every harmonic divided by h and turned back by 90 deg. The fundamental is
    # put at the phase of the mains, so only the shape is tested.
    u0 = E / abs(E)
    th = np.arange(200) / 200 * 2 * np.pi - np.pi / 2
    vr = sum(np.real(H[h] / u0 ** h * (1j ** h) / (1j * h) * np.exp(1j * h * th)) for h in range(1, 26)) / abs(E) * math.sqrt(2)
    D['waves'].append(dict(mark=w['mark'], f=round(float(f), 4), e=round(abs(E), 3), b=round(abs(B), 3), eb=round(deg(E / B), 2),
                           ev=round(deg(E / B) + PSU_LEAD + float(lead(abs(B))), 2), e_per=r_(per(x), 2), b_per=r_(per(y), 3), v_from_e=r_(vr, 4),
                           eh={h: [round(abs(H[h]) / abs(E) * 100, 3), round(abs(H[h]) / abs(E) * 100 / h, 3),
                                   round(deg(H[h] / u0 ** h * (1j ** h) / (1j * h)), 1)] for h in range(2, 26)},
                           bh={h: round(abs(HB[h]) / abs(B) * 100, 2) for h in range(2, 26)},
                           pf=round(abs(E) * 1e-3 / R1 / (2 * np.pi * f * 230) * 1e12, 2)))

# ---- ADC memory read while the scope was near: lead of clamp B, and the voltage seen by clamp A --------------
wrap = lambda a: (a + 180) % 360 - 180
ch, dt = load('aq_2026-12-29_155551', (1, 2), 20)
f = mains_f(ch[2], dt)
SV = {h: ph(ch[2], h * f, dt) for h in range(1, 26)}
SI = {h: ph(ch[1], h * f, dt) for h in range(1, 26)}
rel = lambda Z, h: deg(Z[h] / (Z[1] / abs(Z[1])) ** h)          # phase of harmonic h when the fundamental is at 0
iv = D['scope29']['aq_2026-12-29_155551']['iv']
fits, harm, evs, Es = [], [], [], []
for name in ('adc_ram_iron_a', 'adc_ram_iron_b'):
    a = np.frombuffer(gzip.open(f'{HERE}/data/raw/{name}.bin.gz').read(), '<u2').astype(np.float64).reshape(2, 3, 5000) * 3321 / 65536
    for half in (0, 1):
        for lo in (0, 2500):
            x, y = a[half, 0, lo:lo + 2500] / 8, a[half, 1, lo:lo + 2500]
            d = 1 / 4999.93
            g = max(np.arange(49.9, 50.1, .001), key=lambda q: abs(ph(y, q, d)))
            B = {h: ph(y, h * g, d) for h in range(1, 26)}
            E = {h: ph(x, h * g, d) for h in range(1, 26)}
            best = min((float(np.sqrt(np.mean([wrap(rel(B, h) - rel(SI, h) - math.degrees(math.atan(math.tan(math.radians(l)) / h)) + h * l) ** 2
                                               for h in (3, 5, 7)]))), l) for l in np.arange(0, 20, .05))
            fits.append([round(float(best[1]), 2), round(best[0], 2)])
            L = float(lead(abs(B[1])))
            evs.append(deg(E[1] / B[1]) + iv + L)
            vr = B[1] / abs(B[1]) * np.exp(-1j * math.radians(iv + L))
            harm.append([wrap(deg(E[h] / vr ** h) - rel(SV, h)) for h in range(1, 26)])
            Es.append([E[h] / vr ** h / abs(E[1]) for h in range(1, 26)])
Em = np.mean(np.array(Es), 0)
th = np.arange(200) / 200 * 2 * np.pi
wave = lambda c: r_(sum(np.real(c[h - 1] * np.exp(1j * h * (th - np.pi / 2))) for h in range(1, 26)) * math.sqrt(2), 4)
SVn = np.array([SV[h] / (SV[1] / abs(SV[1])) ** h / abs(SV[1]) for h in range(1, 26)])
D['lead'] = dict(fits=fits, mean=round(float(np.mean([q[0] for q in fits])), 2), sd=round(float(np.std([q[0] for q in fits])), 2),
                 table=round(float(lead(8.1)), 2), ev=ang_stats(np.array(evs)),
                 e_lead_per_harmonic={h: [round(float(np.mean([q[h - 1] for q in harm])), 1), round(float(np.std([q[h - 1] for q in harm])), 1)] for h in (1, 3, 5, 7)},
                 vh_scope={h: round(float(abs(SVn[h - 1])) * 100, 2) for h in range(2, 26)},
                 vh_clamp={h: round(float(abs(Em[h - 1])) / h * 100, 2) for h in range(2, 26)},
                 v_scope=wave(SVn), v_clamp=wave(np.array([Em[h - 1] / (1j * h) for h in range(1, 26)])))

# ---- second method: E - V from the shapes alone, without clamp B -------------------------------------------
# With one angle a for all harmonics: angle(E_h) - angle(V_h) = a. Phases relative to the own fundamental give
# a = -(rel(E, h) - rel(V, h)) / (h - 1), modulo 360 / (h - 1); the value next to 90 is taken.
D['shape'] = {}
def shape(name, relE, relV, direct):
    out = {}
    for h in (5, 7):
        b_ = wrap(relE[h] - relV[h])
        out[h] = round(min(((-b_ + 360 * k) / (h - 1) for k in range(-7, 8)), key=lambda x: abs(x - 90)), 1)
    D['shape'][name] = dict(direct=round(float(direct), 1), **{f'h{h}': v for h, v in out.items()})
for cap, nm in (('aq_2026-12-27_212804', 'scope, place 1'), ('aq_2026-12-27_214118', 'scope, place 3')):
    c_, d_ = load(cap, (2, 3), 10)
    n_ = round(1 / d_); v_, e_ = c_[2][:n_], c_[3][:n_]; f_ = mains_f(v_, d_)
    ZV, ZE = ({h: ph(x, h * f_, d_) for h in (1, 5, 7)} for x in (v_, e_))
    shape(nm, {h: rel(ZE, h) for h in (5, 7)}, {h: rel(ZV, h) for h in (5, 7)}, deg(ZE[1] / ZV[1]))
a0 = D['lead']['ev']['mean']
shape('board, USB in, 15:54', {h: D['lead']['e_lead_per_harmonic'][h][0] - h * a0 for h in (5, 7)}, {5: 0, 7: 0}, a0)
VH = D['scope29']['aq_2026-12-29_154458']['vh']
for w, nm in zip(D['waves'], ('board, USB in, evening', 'board, floating, evening')):
    shape(nm, {h: w['eh'][h][2] - 90 * (h - 1) for h in (5, 7)}, {h: VH[h][1] for h in (5, 7)}, w['ev'])

json.dump(D, open(f'{HERE}/data/clamp_data.json', 'w'), separators=(',', ':'))
if __name__ == '__main__':
    print('json', os.path.getsize(f'{HERE}/data/clamp_data.json') // 1024, 'KB; PSU leads by', PSU_LEAD)
    for c, s in D['scope27'].items():
        a = np.array(s['ev'], float); m = np.array(s['e'], float); print(c, 'E %.1f-%.1f  E-V %.2f-%.2f' % (m.min(), m.max(), a.min(), a.max()), 'V', np.median(s['v']), 'CH1 max', max(s['i']))
    for c, s in D['scope29'].items():
        print(c, {k: s[k] for k in ('f', 'volts', 'amps_1ohm', 'P', 'S', 'pf', 'iv')}, 'V harm', {h: s['vh'][h][0] for h in (3, 5, 7, 9, 11, 13)}, 'I harm', {h: s['ih'][h] for h in (3, 5, 7, 9, 11, 13)})
    print('run1', D['run1']['quiet'], 'noise', D['run1']['allan'])
    print('run1 whole', D['run1']['whole']['pp_mrad'], 'person', D['run1']['person'])
    print('shape', D['shape'])
    print('run2 E-V', D['run2']['pp'], '= %.0f mrad' % (math.radians(D['run2']['pp'][1] - D['run2']['pp'][0]) * 1e3))
    print('usb', D['usb_sum'])
    for w in D['waves']:
        print('wave', w['mark'], w['e'], w['b'], w['eb'], w['ev'], 'pF', w['pf'], 'V harm from E', {h: w['eh'][h][1:] for h in (3, 5, 7, 9, 11, 13)}, 'B harm', {h: w['bh'][h] for h in (3, 5, 7, 9, 11, 13)})
    print('lead', {k: v for k, v in D['lead'].items() if not k.startswith('v_')})
    a, b_ = np.array(D['lead']['v_scope']), np.array(D['lead']['v_clamp']); print('voltage from the clamp against the scope: rms difference %.1f %%, correlation %.4f' % (100 * np.std(a - b_) / np.std(a), np.corrcoef(a, b_)[0, 1]))
    print('scope V harm with phase', {h: D['scope29']['aq_2026-12-29_154458']['vh'][h] for h in (3, 5, 7, 9, 11, 13)})
