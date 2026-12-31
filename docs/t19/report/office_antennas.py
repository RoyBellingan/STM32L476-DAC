#!/usr/bin/env python3
"""The antennas of the five office fluxes against temperature: data/office_antennas.json, for section 4.9 of clampEField.md.

    /home/roy/Public/DHO900/.venv/bin/python office_antennas.py DIR

DIR holds sh.tsv.gz and fx.tsv.gz. Get them from the RV2, read only (ssh root@192.168.0.27 'mariadb -N -B --quick digitalSpine | gzip'):
  sh: select ts, flow, reactiveFlow, voltage, minPower, maxPower from reading where applianceId=435 and channel=0 and ts>=1794956400 order by ts
  fx: select applianceId, ts, packetId, curr, dpf, angle, temperature from fluxReading where ts>=1794956400
      and applianceId in (71524,71538,71539,71552,71558) and packetId in (28,29)

theta = raw angle (B - E) - phi, phi = -atan2(Q, P) of the Shelly minute (plus: the current leads). Steady minutes only
(max - min of P below 10 % + 3 W), at least 3 rows an hour, median of the hour. The lead of the current clamp is taken out
relative to 1 A. Temperature: packet 29 of the same unit, not older than 30 minutes. A stretch ends where the units were moved.
E: median counts from digitalSpine --fluxEField on the same stretch.
"""
import calendar, gzip, json, os, sys
import numpy as np
H = os.path.dirname(os.path.abspath(__file__))
load = lambda f: np.array([[np.nan if x == 'NULL' else float(x) for x in l.split('\t')] for l in gzip.open(f, 'rt')], np.float64)
ts = lambda s: calendar.timegm((2026, int(s[:2]), int(s[3:5]), int(s[6:8]), 0, 0))
wrap = lambda a: (a + np.pi) % (2 * np.pi) - np.pi
LAG = [.12707, .18952, .44879, 3.3124, 4.82299], [.158406, .153973, .150203, .124093, .116937]
lag = lambda i: np.interp(i, *LAG)
E1, E2 = ('11-17 23', '12-10 14'), ('12-10 19', '12-16 22')
SEG = [(71524, *E2, 395), (71558, *E1, 29), (71552, *E1, 28), (71538, *E1, 22), (71552, *E2, 20), (71524, '11-17 23', '12-01 18', 20),
       (71558, *E2, 15), (71539, *E1, 12), (71539, *E2, 8), (71524, '12-02 00', '12-10 14', 7), (71538, *E2, 6)]

sh, fx = load(f'{sys.argv[1]}/sh.tsv.gz'), load(f'{sys.argv[1]}/fx.tsv.gz')
sh = sh[sh[:, 2] != 0]
phi = -np.arctan2(sh[:, 2], sh[:, 1])
steady = sh[:, 5] - sh[:, 4] < .1 * np.maximum(np.abs(sh[:, 1]), 30) + 3
row = {int(t): i for i, t in enumerate(sh[:, 0])}
hours = {}
for u in {s[0] for s in SEG}:
    r = fx[fx[:, 0] == u]; r = r[np.argsort(r[:, 1])]
    k = r[(r[:, 2] == 29) & (r[:, 6] > -40) & (r[:, 6] < 60)]
    T = np.interp(r[:, 1], k[:, 1], k[:, 6])
    n = np.clip(np.searchsorted(k[:, 1], r[:, 1])[:, None] + np.array([-1, 0]), 0, len(k) - 1)
    i = np.array([row.get(int(t // 60 * 60), -1) for t in r[:, 1]])
    ok = (np.abs(r[:, 1][:, None] - k[n, 1]).min(1) < 1800) & np.isfinite(r[:, 5]) & (r[:, 5] > -32768) & (r[:, 3] > 0) & (i >= 0) & steady[i]
    r, T, i = r[ok], T[ok], i[ok]
    th, h = wrap(r[:, 5] / 1e3 - phi[i]), (r[:, 1] // 3600).astype(int)
    hours[u] = np.array([[x * 3600, np.median(th[h == x]), T[h == x].mean(), np.median(r[h == x, 3]) / 1e3] for x in np.unique(h) if (h == x).sum() > 2])

rng, out = np.random.default_rng(1), []
for u, a, b, e in SEG:
    q = hours[u]; t, th, T, I = q[(q[:, 0] >= ts(a)) & (q[:, 0] < ts(b))].T
    y = wrap(th - np.angle(np.mean(np.exp(1j * th)))) - (lag(I) - lag(1.)); y = (y - np.median(y)) * 1e3
    A, day = np.c_[np.ones(len(T)), T], (t // 86400).astype(int); days = np.unique(day)
    fit = lambda w: np.linalg.lstsq(A[w], y[w], rcond=None)[0][1]
    bs = [fit(np.concatenate([np.flatnonzero(day == x) for x in rng.choice(days, len(days))])) for _ in range(400)]
    night, low, p = (t // 3600 % 24 >= 22) | (t // 3600 % 24 < 6), I < 1.1, np.percentile(y, [5, 95])
    s = dict(unit=u, frm=a, to=b, counts=e, hours=len(t), slope=fit(np.ones(len(t), bool)), lo=np.percentile(bs, 5), hi=np.percentile(bs, 95),
             night=fit(night), low=fit(low), r=np.corrcoef(T, y)[0, 1], spread=p[1] - p[0], Tmin=T.min(), Tmax=T.max())
    s = {k: round(float(v), 2) if isinstance(v, float) else v for k, v in s.items()}
    print(s); out.append(s | dict(T=np.round(T, 1).tolist(), y=np.round(y, 1).tolist()))
json.dump(out, open(f'{H}/data/office_antennas.json', 'w'), separators=(',', ':'))
