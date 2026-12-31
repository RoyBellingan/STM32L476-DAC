#!/usr/bin/env python3
"""The day of temperature, 2026-12-30 22:15 to 2026-12-31 21:41 UTC: data/day.json, for section 4.10 of clampEField.md.

    /home/roy/Public/DHO900/.venv/bin/python docs/t19/report/day.py [--card DIR]

--card DIR reads the files of the SD card again (20261230/31 .CSV and .BIN, 44 MB, not in git) and writes t19_minutes.csv.gz and
t19_harmonics.csv.gz. Without it these two files are used. The rest is in docs/t19/data/2026-12-31/:
  plug_battery.csv.gz   Shelly plug of the battery, read every 10 s: utc, W, V, A          (from 00:12)
  plug_minutes.tsv.gz   the same plug in digitalSpine, one row a minute: ts, W, V, A       (from 22:04)
  office_shelly.tsv.gz  Shelly 435 ch 0 from the RV2: ts, flow, reactiveFlow, voltage, minPower, maxPower
  office_fluxes.tsv.gz  fluxReading from the RV2: applianceId, ts, packetId, curr, dpf, angle, temperature

E - V = (E - B) + lead of clamp B + phi.  phi of the battery = atan2(w C V^2, P): a load P and a fixed capacitor, the current leads.
C = 8.76 uF is S / (w V^2) of clamp B in standby, so E is not in it. When the battery feeds back the plug shows about 3 % too much: the
office Shelly saw steps of 494 and 1608 W where the plug saw 512 and 1637, and the battery itself says 299 and 797 W for 310 and 822.
All angles here are E - V, also the ones of the fluxes: section 4.9 (office_antennas.py) has them with the opposite sign.
"""
import calendar, csv, gzip, json, math, os, sys, time
import numpy as np
H = os.path.dirname(os.path.abspath(__file__))
DD = f'{H}/../data/2026-12-31'
C_BAT, REVERSE = 8.76e-6, .97
LEAD = [.12707, .18952, .44879, 3.3124, 4.82299, 9.282], [.158406, .153973, .150203, .124093, .116937, .107163]
lead = lambda i: np.interp(i, *LEAD)
U = lambda s: calendar.timegm(time.strptime('2026-12-' + s, '%Y-%m-%d %H:%M'))
wrap = lambda a: (a + np.pi) % (2 * np.pi) - np.pi
# level of the battery, plus = charging
LEVELS = [('+300', '30 22:15', '30 23:57', 1), ('+300', '31 00:02', '31 12:56', 1), ('-100', '31 12:59', '31 13:51', -1), ('-300', '31 13:54', '31 15:38', -1),
          ('-800', '31 15:41', '31 16:18', -1), ('+800', '31 16:22', '31 16:53', 1), ('standby', '31 16:56', '31 21:30', 1)]
WIRE = U('30 22:40')                             # a wire was pulled at 22:31 and settled by then
PARTS = [('Cooling, +300 W', '30 22:40', '31 09:00'), ('Warm-up, +300 W', '31 09:00', '31 12:56'), ('Cooling, standby', '31 16:56', '31 21:30')]
ODD = np.arange(1, 16, 2)


def tsv(f):
    return np.array([[np.nan if x == 'NULL' else float(x) for x in l.rstrip('\n').split('\t')] for l in gzip.open(f'{DD}/{f}', 'rt')], float)


def from_card(d):
    src = open(f'{H}/../../../tools/t19.py').read().split('ap = argparse.ArgumentParser')[0]
    t19 = {'__name__': 't19'}
    exec(compile(src, 't19.py', 'exec'), t19)
    rows, waves = [], []
    for day in ('20261230', '20261231'):
        r = t19['load'](f'{d}/{day}.CSV')
        rows += r[0] if isinstance(r, tuple) else r
        waves += t19['waves_from_image'](open(f'{d}/{day}.BIN', 'rb').read())
    rows = [r for r in rows if r['boot'] == 6 and r['utc']]
    print(len(rows), 'rows,', len(waves), 'waveforms')
    log, db, of = {}, {int(r[0]): r for r in tsv('plug_minutes.tsv.gz')}, {int(r[0]): r for r in tsv('office_shelly.tsv.gz')}
    for r in csv.reader(gzip.open(f'{DD}/plug_battery.csv.gz', 'rt')):
        if r and r[0][0].isdigit() and r[1]:
            log.setdefault(int(float(r[0]) // 60) * 60, []).append((float(r[1]), float(r[2])))
    low = np.median([np.mean(log[m], 0)[1] - of[m][3] for m in log if m in of])     # the office Shelly has whole volts, on another wire
    print('volts of the plug minus volts of the office: %.2f' % low)
    mins = {}
    for r in rows:
        mins.setdefault(r['utc'] // 60 * 60, []).append(r)
    with gzip.GzipFile(f'{DD}/t19_minutes.csv.gz', 'wb', mtime=0) as f:
        f.write(b'utc,e_mv,i_a,eb_deg,sd_deg,air_c,rh,chip_c,e_dc_mv,p_w,v\n')
        for m, x in sorted(mins.items()):
            a = np.array([r['eb_deg'] for r in x])
            a = a[~np.isnan(a)]
            if len(x) < 50 or len(a) < 40:
                continue
            z = np.exp(1j * np.radians(a))
            mid = np.angle(z.mean())
            p = v = np.nan
            if m in log:
                p, v = np.mean(log[m], 0)
            elif m in db:
                p, v = db[m][1], db[m][2] or (of[m][3] + low if m in of else np.nan)      # the plug had no volts from 22:16 to 00:30
            med = lambda k: np.median([r[k] for r in x])
            air = [r['air_c'] for r in x if r['air_c'] == r['air_c']] or [np.nan]
            rh = [r['rh'] for r in x if r['rh'] == r['rh']] or [np.nan]
            f.write((f"{m},{med('e_mv'):.3f},{med('b_mv') / 22:.4f},{math.degrees(mid):.3f},{math.degrees(np.angle(z * np.exp(-1j * mid)).std()):.3f},{np.mean(air):.2f},"
                     f"{np.mean(rh):.1f},{med('temp_c'):.1f},{med('e_dc_mv'):.0f},{p:.1f},{v:.2f}\n").encode())
    row = {r['t_s']: r for r in rows}

    def harmonics(x, f, fs):
        w, k = np.hanning(len(x)), np.arange(len(x)) / fs
        x = (x - x.mean()) * w
        return [math.sqrt(2) * np.sum(x * np.exp(-2j * np.pi * h * f * k)) / w.sum() for h in ODD]
    with gzip.GzipFile(f'{DD}/t19_harmonics.csv.gz', 'wb', mtime=0) as g:
        g.write(('utc,f_hz,' + ','.join(f'{c}{h}_mv,{c}{h}_rad' for c in 'eb' for h in ODD) + '\n').encode())
        for w in waves:
            r = row.get(w['t_s']) or row.get(w['t_s'] - 1)
            if w['boot'] != 6 or not r or not r['f_hz'] == r['f_hz']:
                continue
            e, b, f, n, fs = np.array(w['e']), np.array(w['b']), r['f_hz'], w['n'] // 2, w['fs_hz']
            for _ in range(3):                   # the frequency from the phase step between the two halves
                k, hw = np.arange(n) / fs, np.hanning(n)
                z = [np.sum((q - e.mean()) * hw * np.exp(-2j * np.pi * f * (k + o))) for q, o in ((e[:n], 0), (e[n:2 * n], n / fs))]
                f += np.angle(z[1] / z[0]) / (2 * np.pi * n / fs)
            g.write((f"{r['utc']},{f:.5f}," + ','.join(f'{abs(z):.4f},{np.angle(z):.5f}' for z in harmonics(e, f, fs) + harmonics(b, f, fs)) + '\n').encode())


def line(x, y):
    c = np.polyfit(x, y, 1)
    return c[0], y - np.polyval(c, x)


spread = lambda y: float(np.subtract(*np.percentile(y, [95, 5])))


def ten(t, *cols):
    k = (t // 600).astype(int)
    return np.array([[j * 600 + 300] + [np.median(c[k == j]) for c in cols] for j in np.unique(k) if (k == j).sum() >= 3]).T


if __name__ == '__main__':
    if '--card' in sys.argv:
        from_card(sys.argv[sys.argv.index('--card') + 1])
    M = np.genfromtxt(gzip.open(f'{DD}/t19_minutes.csv.gz', 'rt'), delimiter=',', names=True)
    out = {}
    lev, sign = np.full(len(M), '', object), np.zeros(len(M))
    for n, a, b, s in LEVELS:
        m = (M['utc'] >= U(a)) & (M['utc'] <= U(b))
        lev[m], sign[m] = n, s
    q = (sign != 0) & np.isfinite(M['p_w']) & np.isfinite(M['v'])
    M, lev, sign = M[q], lev[q], sign[q]
    t, air, I, V = M['utc'], M['air_c'], M['i_a'], M['v']
    P = M['p_w'] * np.where(sign < 0, -REVERSE, 1)
    phi = np.arctan2(2 * np.pi * 50 * C_BAT * V ** 2, P)
    th = np.unwrap((np.radians(M['eb_deg']) + lead(I) + phi) % (2 * np.pi)) * 1e3             # E - V, mrad
    s = lev == 'standby'
    print('C of the battery from clamp B in standby: %.2f uF' % np.median(np.sqrt((V[s] * I[s]) ** 2 - P[s] ** 2) / (2 * np.pi * 50 * V[s] ** 2) * 1e6))
    ok, names = t >= WIRE, list(dict.fromkeys(l[0] for l in LEVELS))
    A = np.c_[air - 20, np.array([[x == n for n in names] for x in lev], float)]
    k = np.linalg.lstsq(A[ok], th[ok], rcond=None)[0]
    rest = th[ok] - A[ok] @ k
    out['all'] = dict(slope=k[0], rest=rest.std(), spread=spread(rest), n=int(ok.sum()), tmin=air[ok].min(), tmax=air[ok].max(), at20=k[1])
    sl, e = line(air[ok], th[ok])                # the same with one offset for all levels
    out['one'] = dict(slope=sl, rest=e.std(), spread=spread(e), worst=abs(e).max())
    out['levels'] = [dict(name=n, amp=float(np.median(I[lev == n])), offset=k[1 + i] - k[1]) for i, n in enumerate(names)]
    out['parts'] = []
    for n, a, b in PARTS:
        m = (t >= U(a)) & (t < U(b))
        sl, e = line(air[m], th[m])
        out['parts'].append(dict(name=n, slope=sl, rest=e.std(), tmin=air[m].min(), tmax=air[m].max(), rhmin=M['rh'][m].min(), rhmax=M['rh'][m].max(), n=int(m.sum())))
    def late(tau):                               # the air sensor, seen through a delay of tau minutes
        x = air.copy()
        for i in range(1, len(x)):
            x[i] = x[i - 1] + (1 if tau == 0 else 1 - math.exp(-(t[i] - t[i - 1]) / 60 / tau)) * (air[i] - x[i - 1])
        return x
    m, best = ok & (lev == '+300'), []
    for tau in range(0, 31):                     # the clamps follow the air sensor with a delay
        sl, e = line(late(tau)[m], th[m])
        best.append((e.std(), tau, sl))
    out['lag'] = dict(minutes=min(best)[1], slope=min(best)[2], rest=min(best)[0], rest0=best[0][0])
    # a real prediction: learned in the night only, then used for the day. delta = what the angle is wrong
    night, w8 = (t >= WIRE) & (t < U('31 09:00')), []
    pf8 = lambda d: 100 * abs(np.cos(np.arccos(.8) + d / 1e3) / .8 - 1)
    out['predict'] = []
    for tau in (0, out['lag']['minutes']):
        x = late(tau)
        c = np.polyfit(x[night], th[night], 1)
        d = th - np.polyval(c, x)
        for n, q in [('warm-up +300', (lev == '+300') & (t >= U('31 09:00')))] + [(n, lev == n) for n in ('-300', '-800', '+800', '-100', 'standby')]:
            out['predict'].append(dict(delay=tau, name=n, lo=np.percentile(d[q], 5), hi=np.percentile(d[q], 95), worst=abs(d[q]).max(), pf8=pf8(d[q]).max()))
        if tau == 0:
            fixed = th - np.mean(th[ok & (t < WIRE + 3 * 3600)])         # one theta, learned in the first 3 hours
            for n, q in (('fixed', fixed), ('corrected', d)):            # what the customer sees: watts, mean of an hour
                dw = V * I * np.cos(phi - q / 1e3) - V * I * np.cos(phi)
                for l in ('+300', '-300', '-800', '+800'):
                    g = ok & (lev == l) & (night == 0)
                    h = (t // 3600).astype(int)
                    w8.append(dict(theta=n, level=l, watt=max(abs(np.mean(dw[g & (h == k)])) for k in np.unique(h[g]))))
            out['fixed_worst'] = float(abs(fixed[ok & (abs(P) > 250)]).max())
    out['watts'] = w8
    # water in the air next to the temperature, +300 W
    hPa = 6.112 * np.exp(17.62 * air / (243.12 + air)) * M['rh'] / 100
    m, x = ok & (lev == '+300'), late(out['lag']['minutes'])
    for n, A2 in (('temperature', [x]), ('water', [hPa]), ('both', [x, hPa])):
        q = np.c_[tuple([np.ones(len(x))] + A2)][m]
        c = np.linalg.lstsq(q, th[m], rcond=None)[0]
        out.setdefault('water', []).append(dict(fit=n, coef=c[1:].tolist(), rest=(th[m] - q @ c).std()))
    # how many watts more than the plug says would remove the steps between the levels?
    best = []
    for more in np.arange(-2, 10.01, .5):
        p2 = np.arctan2(2 * np.pi * 50 * C_BAT * V ** 2, P + more)
        y = th + (p2 - phi) * 1e3
        e = y[ok] - A[ok] @ np.linalg.lstsq(A[ok], y[ok], rcond=None)[0]
        o = np.linalg.lstsq(A[ok], y[ok], rcond=None)[0][1:]
        best.append((np.ptp(o), more, (o - o[0]).tolist(), line(air[ok], y[ok])[1].std()))
    out['watt_offset'] = dict(zip(('steps', 'watt', 'offsets', 'rest_one'), min(best)))
    j = np.arange(0, len(t), 5)
    out['series'] = dict(t=((t[j] - U('31 00:00')) / 3600).round(3).tolist(), th=th[j].round(1).tolist(), cor=(th[j] - k[0] * (air[j] - 20)).round(1).tolist(), air=air[j].round(1).tolist(),
                         lev=lev[j].tolist())

    # the same night, the fluxes: method of office_antennas.py, each with its own temperature sensor (packet 29), the clamp with the DHT22
    a, b = WIRE, U('31 12:56')
    cl = ten(t, th, air)
    sh, fx = tsv('office_shelly.tsv.gz'), tsv('office_fluxes.tsv.gz')
    sh = sh[sh[:, 2] != 0]
    ph, S = -np.arctan2(sh[:, 2], sh[:, 1]), np.hypot(sh[:, 1], sh[:, 2])
    steady, row = sh[:, 5] - sh[:, 4] < .1 * S + 3, {int(x): i for i, x in enumerate(sh[:, 0])}
    T, near = {'clamp': (cl[0], cl[1], cl[2])}, []
    grid = np.arange(WIRE, U('31 21:00'), 1800)
    for u in (71524, 71552, 71538, 71539, 71558):
        k29 = fx[(fx[:, 0] == u) & (fx[:, 2] == 29) & (fx[:, 6] > -40) & (fx[:, 6] < 60)]
        k29 = k29[np.argsort(k29[:, 1])]
        by = [k29[abs(k29[:, 1] - x) < 1200, 6] for x in grid]
        near.append([np.median(v) if len(v) else np.nan for v in by])
        r = fx[(fx[:, 0] == u) & np.isin(fx[:, 2], (28, 29)) & (fx[:, 3] > 0) & np.isfinite(fx[:, 5]) & (fx[:, 5] > -32768)]
        r = r[np.argsort(r[:, 1])]
        i = np.array([row.get(int(x // 60 * 60), -1) for x in r[:, 1]])
        g = (i >= 0) & steady[i]
        r, i = r[g], i[g]
        y = wrap(r[:, 5] / 1e3 - ph[i])
        y = -(wrap(y - np.angle(np.mean(np.exp(1j * y)))) - lead(r[:, 3] / 1e3)) * 1e3               # B - E of the flux -> E - V
        c = ten(r[:, 1], y)
        T[str(u)] = (c[0], c[1], np.interp(c[0], k29[:, 1], k29[:, 6]))
    full = np.genfromtxt(gzip.open(f'{DD}/t19_minutes.csv.gz', 'rt'), delimiter=',', names=True)
    near, dht = np.array(near), np.interp(grid, full['utc'], full['air_c'])
    mid, wide = np.nanmedian(near, 0), np.nanmax(near, 0) - np.nanmin(near, 0)
    out['sensors'] = dict(spread=np.median(wide), spread_max=wide.max(), dht=[np.mean(dht - mid), np.min(dht - mid), np.max(dht - mid)],
                          flux={n: [np.nanmean(v - mid), np.nanstd(v - mid)] for n, v in zip(list(T)[1:], near)})
    out['same'] = []
    for n, (x, y, T2) in T.items():
        m = (x >= a) & (x < b)
        sl, e = line(T2[m], y[m])
        half = [line(T2[w], y[w])[0] for w in (m & (x < U('31 09:00')), m & (x >= U('31 09:00')))]
        mid = np.median(y[m] - sl * (T2[m] - 21))
        out['same'].append(dict(name=n, slope=sl, cool=half[0], warm=half[1], raw=spread(y[m]), cor=spread(e), n=int(m.sum()), T=T2[m].round(2).tolist(), y=(y[m] - mid).round(1).tolist()))

    # which part turns? Phase of harmonic h of E minus h times the phase of the fundamental: clamp B and the clock are not in it
    W = np.genfromtxt(gzip.open(f'{DD}/t19_harmonics.csv.gz', 'rt'), delimiter=',', names=True)
    T2, out['harm'] = np.interp(W['utc'], full['utc'], full['air_c']), []
    for h in ODD[1:]:
        o = []
        for _, x, y in PARTS:
            m = (W['utc'] >= U(x)) & (W['utc'] < U(y))
            p = np.exp(1j * (W[f'e{h}_rad'][m] - h * W['e1_rad'][m]))
            sl, e = line(T2[m], wrap(np.angle(p) - np.angle(p.mean())) * 1e3)
            o.append((sl, e.std()))
        out['harm'].append(dict(h=int(h), mv=float(np.median(W[f'e{h}_mv'])), slope=[v[0] for v in o], scatter=[v[1] for v in o]))
    rnd = lambda v: round(float(v), 3) if isinstance(v, (float, np.floating)) else [rnd(x) for x in v] if isinstance(v, list) else {q: rnd(x) for q, x in v.items()} if isinstance(v, dict) else v
    out = rnd(out)
    json.dump(out, open(f'{H}/data/day.json', 'w'), separators=(',', ':'))
    for k in ('all', 'one', 'lag', 'watt_offset', 'fixed_worst', 'sensors'):
        print(k, out[k])
    for k in ('levels', 'parts', 'predict', 'watts', 'water', 'harm'):
        print(k, *out[k], sep='\n   ')
    for s in out['same']:
        print('same night', {k: v for k, v in s.items() if k not in 'Ty'})
