#!/usr/bin/env python3
"""The figures of clampEField.md, from data/clamp_data.json (make_data.py).

    /home/roy/Public/DHO900/.venv/bin/python docs/t19/report/make_fig.py
"""
import json, os
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
H = os.path.dirname(os.path.abspath(__file__))
D = json.load(open(f'{H}/data/clamp_data.json'))
BLUE, ORANGE, AQUA = '#257de0', '#f47230', '#00b894'
INK, INK2, GRID, BASE, WASH = '#191919', '#666666', '#e7e7e7', '#c2c2c2', '#f0f0ee'
plt.rcParams.update({'font.size': 10, 'text.color': INK, 'axes.labelcolor': INK2, 'xtick.color': INK2, 'ytick.color': INK2,
                     'axes.titlesize': 11, 'axes.titleweight': 'bold', 'axes.titlelocation': 'left', 'lines.linewidth': 2,
                     'lines.solid_capstyle': 'round', 'legend.frameon': False, 'axes.axisbelow': True})
arr = lambda v: np.array([np.nan if x is None else x for x in v], float)


def new(r, c, size, **kw):
    f, a = plt.subplots(r, c, figsize=size, layout='constrained', squeeze=False, **kw)
    for x in a.flat:
        x.grid(axis='y', color=GRID, lw=.8)
        x.tick_params(length=0)
        for s in ('top', 'right', 'left'):
            x.spines[s].set_visible(False)
        x.spines['bottom'].set_color(BASE)
    return f, a


def save(f, name):
    f.savefig(f'{H}/fig/{name}.png', dpi=110)
    plt.close(f)


def shade(ax, t, chg):
    i = 0
    while i < len(t):
        if chg[i]:
            j = i
            while j + 1 < len(t) and chg[j + 1]:
                j += 1
            ax.axvspan(t[i] - .5, t[j] + .5, color=WASH, lw=0)
            i = j
        i += 1


ms = np.arange(200) * .1
L = D['lead']
f, a = new(1, 1, (9, 4))
a = a[0, 0]
a.plot(ms, L['v_scope'], color=BLUE, lw=5, alpha=.35, label='Scope, wired to the mains')
a.plot(ms, L['v_clamp'], color=ORANGE, label='Clamp A, no contact (every harmonic divided by its number)')
a.set_title('The mains voltage, seen by the scope and by the clamp', pad=26)
a.set_xlabel('ms, one mains period'); a.set_ylabel('scaled to 1 V rms'); a.margins(x=0)
a.legend(loc='lower left', bbox_to_anchor=(0, 1), ncols=2, borderaxespad=0)
save(f, '01_voltage')

f, a = new(2, 1, (9, 5.6), sharex=True, height_ratios=[3, 2])
r = D['run1']; t = arr(r['t']); k = (t >= 105) & (t <= 434)
shade(a[0, 0], t[k] - 105, np.array(r['chg'])[k]); shade(a[1, 0], t[k] - 105, np.array(r['chg'])[k])
a[0, 0].plot(t[k] - 105, arr(r['e'])[k], color=BLUE); a[0, 0].set_ylim(0, 22); a[0, 0].set_ylabel('E, mV')
a[1, 0].plot(t[k] - 105, arr(r['ev'])[k], 'o', ms=3, color=BLUE, mec='none'); a[1, 0].set_ylim(85, 105); a[1, 0].set_ylabel('E − V, degrees')
a[0, 0].set_title('Run 1: floating on the cell, hands off'); a[1, 0].set_xlabel('seconds (grey: D7 closed, setting up)'); a[1, 0].margins(x=.01)
save(f, '02_run1')

f, a = new(2, 1, (9, 5.6), sharex=True, height_ratios=[3, 2])
r = D['run2']; t = arr(r['t']); k = (t >= 258) & (t <= 503); t0 = 258
for x in a[:, 0]:
    shade(x, t[k] - t0, np.array(r['chg'])[k])
a[0, 0].plot(t[k] - t0, arr(r['e'])[k], color=BLUE); a[0, 0].set_ylim(0, 22); a[0, 0].set_ylabel('E, mV')
a[1, 0].plot(t[k] - t0, arr(r['ev'])[k], 'o', ms=4, color=BLUE, mec='none'); a[1, 0].set_ylim(80, 100); a[1, 0].set_ylabel('E − V, degrees')
mk, c = np.array(r['mark'])[k], np.array(r['chg'])[k]
for m in range(2, 7):
    a[0, 0].text((t[k] - t0)[(mk == m) & (c == 0)].mean(), 18, f'test {m}', ha='center', color=INK2)
a[0, 0].set_title('Run 2: floating, wires moved with a hand near'); a[1, 0].set_xlabel('seconds (grey: D7 closed). Phase only while the iron heats'); a[1, 0].margins(x=.01)
save(f, '03_run2')

f, a = new(3, 1, (9, 7.4), sharex=True)
x = np.arange(100) * .2
for w, c, n in zip(D['waves'], (BLUE, ORANGE), ('USB in', 'USB out')):
    e = arr(w['e_per'])
    a[0, 0].plot(x, e, color=c, label=n); a[1, 0].plot(x, e / w['e'], color=c, label=n); a[2, 0].plot(x, w['b_per'], color=c, label=n)
a[0, 0].set_title('Clamp A, mV', pad=8); a[1, 0].set_title('Clamp A, each scaled to its own 50 Hz level'); a[2, 0].set_title('Clamp B (current of the PSU), mV')
a[0, 0].legend(loc='lower right', bbox_to_anchor=(1, 1), ncols=2, borderaxespad=0); a[2, 0].set_xlabel('ms, one mains period, from the zero crossing of the voltage'); a[2, 0].margins(x=0)
save(f, '04_usb')

f, a = new(1, 2, (10, 3.8))
h = [3, 5, 7, 9, 11, 13]; xx = np.arange(len(h))
s = D['scope29']['aq_2026-12-29_154458']['ih']; b = D['waves'][0]['bh']
a[0, 0].bar(xx - .19, [s[str(i)] for i in h], .34, color=BLUE, label='Scope, shunt'); a[0, 0].bar(xx + .19, [b[str(i)] for i in h], .34, color=ORANGE, label='Clamp B')
a[0, 0].set_title('Current of the PSU, % of 50 Hz')
a[0, 1].bar(xx - .19, [L['vh_scope'][str(i)] for i in h], .34, color=BLUE, label='Scope, divider'); a[0, 1].bar(xx + .19, [L['vh_clamp'][str(i)] for i in h], .34, color=ORANGE, label='Clamp A / harmonic number')
a[0, 1].set_title('Mains voltage, % of 50 Hz')
for q in a[0]:
    q.set_xticks(xx, h); q.set_xlabel('harmonic'); q.legend()
save(f, '05_harmonics')

f, a = new(2, 3, (11, 5), sharey='row', height_ratios=[1, 1])
for j, (cap, n) in enumerate((('aq_2026-12-27_212804', 'Iron on and off, hands off'), ('aq_2026-12-27_213936', 'Clamp moved by hand'), ('aq_2026-12-27_214118', 'Clamp and wire touched'))):
    s = D['scope27'][cap]
    a[0, j].plot(s['t'], s['e'], color=BLUE); a[1, j].plot(s['t'], s['ev'], color=BLUE); a[0, j].set_title(n); a[1, j].set_xlabel('seconds')
a[0, 0].set_ylim(0, 60); a[0, 0].set_ylabel('E, mV'); a[1, 0].set_ylabel('E − V, degrees'); a[1, 0].set_ylim(74, 95)
save(f, '06_scope27')

f, a = new(1, 1, (9, 3.6))
a = a[0, 0]; a.grid(False); a.grid(axis='x', color=GRID, lw=.8)
B = [('Antenna, board moved (2026-12-04)', 1000), ('Clamp, 3 places, scope (2026-12-27)', 163), ('Clamp, floating, wires moved, hand near', 132), ('Clamp, floating, 14 hours, 18 to 25 °C', 109),
     ('Clamp, floating, USB plugged in or out', 80), ('Clamp, floating, hands off, whole run 1', 72), ('Clamp, floating, 14 hours, temperature taken out', 20), ('Clamp, floating, a person comes near', 18),
     ('Clamp, floating, 3.5 minutes apart', 13), ('Clamp, floating, hands off, best 150 s', 7)]
y = np.arange(len(B))[::-1]
a.barh(y, [v for _, v in B], .5, color=[ORANGE] + [BLUE] * (len(B) - 1)); a.set_yticks(y, [n for n, _ in B]); a.set_xlim(0, 1100)
for q, (_, v) in zip(y, B):
    a.text(v + 10, q, str(v), va='center')
a.set_title('How much the phase moved, mrad peak to peak')
save(f, '07_spread')

f, a = new(1, 1, (9, 3.8))
a = a[0, 0]
p = np.linspace(.3, 1, 200)
for d, c in ((13, AQUA), (50, BLUE), (132, ORANGE)):
    v = 100 * (np.sin(np.arccos(p)) / p * np.sin(d / 1e3) + 1 - np.cos(d / 1e3))
    a.plot(p, v, color=c, label=f'{d} mrad')
a.set_ylim(0, 40); a.set_xlabel('power factor of the load'); a.set_ylabel('error of the power, %'); a.legend(); a.set_title('What a phase error costs'); a.margins(x=0)
save(f, '08_cost')

O = json.load(open(f'{H}/data/office_antennas.json'))
f, a = new(1, 2, (11, 4), width_ratios=[3, 2])
for u, c in ((71539, ORANGE), (71552, AQUA), (71524, BLUE)):
    s = next(s for s in O if s['unit'] == u and s['frm'] == '12-10 19')
    a[0, 0].plot(s['T'], s['y'], 'o', ms=4, color=c, mec='white', mew=.4, label=f"{u}, signal {s['counts']} counts")
a[0, 0].set_xlabel('temperature of the board, °C'); a[0, 0].set_ylabel('θ, mrad from its median'); a[0, 0].legend(); a[0, 0].set_title('Three antennas, same six days, same supply')
a[0, 1].plot([s['counts'] for s in O], [abs(s['slope']) for s in O], 'o', ms=8, color=BLUE, mec='white')
a[0, 1].set_xscale('log'); a[0, 1].set_xlim(4, 600); a[0, 1].set_xticks([5, 10, 20, 50, 100, 400], ['5', '10', '20', '50', '100', '400']); a[0, 1].minorticks_off(); a[0, 1].set_ylim(0, 45)
a[0, 1].set_xlabel('signal of the antenna, counts'); a[0, 1].set_ylabel('θ turns by, mrad/°C, without sign'); a[0, 1].set_title('All stretches')
save(f, '09_antennas')

Y = json.load(open(f'{H}/data/day.json'))
S = Y['series']
f, a = new(2, 1, (11, 5.6), sharex=True, height_ratios=[3, 2])
x, z = arr(S['t']), Y['all']['at20']
a[0, 0].plot(x, arr(S['th']) - z, color=BLUE, label='measured')
a[0, 0].plot(x, arr(S['cor']) - z, color=ORANGE, label='temperature taken out, one straight line')
a[0, 0].set_title('Angle of E against the voltage, mrad from its value at 20 °C', pad=24); a[0, 0].legend(loc='lower left', bbox_to_anchor=(0, 1), ncols=2, borderaxespad=0)
a[1, 0].plot(x, arr(S['air']), color=INK2); a[1, 0].set_title('Air at the board, °C'); a[1, 0].margins(x=0)
i = 0
while i < len(x):                                # a wash on every second level of the battery, its name on top
    j = i
    while j + 1 < len(x) and S['lev'][j + 1] == S['lev'][i]:
        j += 1
    n = S['lev'][i]
    label, at = n.replace('-', '−') + (' W' if n == '+300' else ''), (x[i] + x[j]) / 2
    if n == '-800':                              # two short ones next to each other share a label
        label, at = '−800 | +800', x[j]
    if n in ('-100', '-800', 'standby'):
        for q in a[:, 0]:
            q.axvspan(x[i], x[j], color=WASH, lw=0)
    if n != '+800':
        a[0, 0].text(at, 1, label, transform=a[0, 0].get_xaxis_transform(), ha='center', va='top', fontsize=8.5, color=INK2)
    i = j + 1
a[1, 0].set_xticks(range(0, 22, 3), [f'{h:02d}:00' for h in range(0, 22, 3)]); a[1, 0].set_xlabel('2026-12-31, UTC. Plus: the battery charges, minus: it feeds back')
save(f, '10_day')

f, a = new(2, 3, (11, 6.2), sharex=True, sharey=True)
for q, s in zip(a.flat, Y['same']):
    q.plot(s['T'], s['y'], 'o', ms=4, color=BLUE if s['name'] == 'clamp' else INK2, mec='white', mew=.4)
    w = np.array([min(s['T']), max(s['T'])]); q.plot(w, s['slope'] * (w - 21), color=INK, lw=1.2)
    q.set_title('Clamp' if s['name'] == 'clamp' else 'Flux ' + s['name'])
    r = s['slope'] < 0
    q.text(.98 if r else .02, .97, f"{s['slope']:+.0f} mrad/°C\n{s['cor']:.0f} mrad left over".replace('-', '−'), transform=q.transAxes, ha='right' if r else 'left', va='top')
for q in a[1]:
    q.set_xlabel('temperature at its own place, °C')
for q in a[:, 0]:
    q.set_ylabel('E − voltage, mrad from its middle')
save(f, '11_fluxes')
print(os.listdir(f'{H}/fig'))
