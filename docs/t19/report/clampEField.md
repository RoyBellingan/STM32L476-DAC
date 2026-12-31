# The current clamp as an electric field sensor

**Status 2026-12-31: it works on a floating board for a whole day. The angle turns with the temperature, about 17 mrad per °C, and it does
so again every time. So one fixed θ is not enough, but a correction with a temperature sensor holds the power within about 1 %. Humidity,
cold, heat and weeks are not tested (§8).**

This file collects everything about the idea: measurements, recordings, notes, mistakes and ideas. All numbers from
2026-12-27 on are computed again from the raw data by [`make_data.py`](make_data.py). The numbers of 2026-12-26 come from
the notes in TX_R6 `todo/eFieldSensorStudy.md` §11, the captures are not on this PC. The day of temperature (§4.10) has its own script,
[`day.py`](day.py).

Two independent reviewers (Fable 5.2 and Opus 5.6) checked the text against the raw data, a third one (Opus 5.6) the day of
temperature. What they changed is in §12.

## 1. The short answer

| Question | Answer | Where |
|---|---|---|
| Does the clamp see the mains voltage, with no contact? | **Yes**, also its shape: 0.8 % rms away from the scope, after aligning the 50 Hz phase. A plain sine is 2.3 % away. This was with USB connected | §4.1 |
| Does it work on a floating board, on battery? | **Yes.** 14 – 18 mV, about 30 times the limit of the firmware | §4.4 |
| Is the phase steady when nothing moves? | **Once settled, yes:** 7 mrad in 150 s. But the first 20 s of the same run moved it by 72 mrad, and I do not know why | §4.4 |
| Does a person near it matter? | **Yes.** The level rose by 23 %, the phase turned by 18 mrad | §4.4 |
| Does the load current disturb it? | **No difference seen** between 3.1 and 6.0 A of a stove (less than 0.1°), and between charging and feeding back 300 or 800 W | §4.2, §4.10 |
| Does it matter where the clamp is? | **Yes**, 163 mrad between three places. So θ must be learned after the install | §4.3 |
| Is it better than the antenna? | **On one day, with a correction: yes**, 13 mrad left over against 34 – 82 for the five fluxes. Without a correction the one strong antenna is better | §4.10 |
| How do the antennas take the temperature? | With a strong signal **1.3 mrad/°C**, with a weak one up to 42. Four weeks, 10 – 30 °C, from the data of the office | §4.9 |
| Does the temperature change it? | **Yes, about 17 mrad/°C**, 18 – 25 °C. The slope repeats within ± 7 % | §4.10 |
| Can that be corrected? | **For one day, yes.** Learned in the night, the next day is at most 14 mrad wrong at 300 W or more: 1 % of the power at PF 0.8. Without: 6 % | §4.10 |
| Does humidity change it? | **Not known.** It stayed at 46 – 53 % | §8 |

![How much the phase moved in each test](fig/07_spread.png)

## 2. Why

The flux needs the phase of the mains voltage to calculate the power. It has no contact to the voltage, so it uses an
antenna and an angle θ that the spine learns for each unit. On 2026-12-04, moving the board alone turned the antenna
signal by 1.0 rad. That makes the power useless.

The idea (O2 in the study): the current clamp is already around the wire. With **both leads joined**, it is no longer a
current sensor. It is a piece of metal near the live wire, so an electrode. No new part, no change to the clamp, no extra
step for the user.

**Decided by Roy:**

| Date | Decision |
|---|---|
| 2026-12-06 | No voltage phase from the Leaf by radio (C5) |
| 2026-12-26 | The clamp can't be modified: no foil, no custom clamp (O1, O3, T12). No extra part on the main wire |
| 2026-12-27 | **θ is learned per install** ("target B"): "once something is installed, no one is going to move" |
| 2026-12-29 | What matters now is time, temperature and humidity: "we know changes based on geometry, we need to know if changes based on weather" |

### What happened when

| Date | Step |
|---|---|
| 12-04 | The antenna turns by 1.0 rad when the board moves |
| 12-06 | Literature, a model, seven options (O1 – O7) |
| 12-26 | First test on the scope: the clamp gives a clean signal |
| 12-27 | Ground clips found on both sides of the shunt and corrected. Clamp moved and touched. T19 firmware written |
| 12-28 | Self test of the board passed |
| 12-29 | Clamps connected. First runs on the cell. USB in and out compared, with the waveform |
| 12-30 | SD card, clock and a DHT22 (temperature, humidity) added. Stove up to 6 A. First warm-up. Then a battery of 300 W as load for the night |
| 12-31 | One day in one piece, cooling and warming. Third review |

## 3. How it works

### 3.1 The capacitor

The live wire and the clamp form a capacitor of a few pF. The current through it follows the **slope** of the voltage:

    I = C · dV/dt        for a sine: I = V · ω · C, and it leads the voltage by 90°

This current goes through R1 (150 kΩ) and gives the signal E. Because it follows the slope, a harmonic number h is h times
larger in E than in the voltage. To get the voltage back, divide every harmonic by its number.

| Case | E | Capacitance needed (230 V, 150 kΩ) |
|---|---|---|
| Board floating, evening of 12-29 | 14.4 mV | 1.3 pF |
| Board floating, run 1 | 18.2 mV | 1.7 pF |
| The same as the first line, USB in | 30.3 mV | 2.8 pF |
| USB in, afternoon of 12-29, other place | 62 mV | 5.7 pF |

These are the values of one capacitor that would give the same signal. The real circuit has at least four (next part).

### 3.2 The floating board (model, not proven)

A battery board has no fixed zero. Its ground floats at a voltage that depends on what is around it. With e = clamp,
b = board, L = live, 0 = neutral, earth and the rest:

    I = jω · V · (C_eL · C_b0 − C_e0 · C_bL) / (C_eL + C_e0 + C_bL + C_b0)

- The two products have opposite signs. If the board sees as much of L as the clamp does, the signal is **zero**. If it
  sees more, the signal is **inverted**.
- The worst place for this is the board lying along the live cable. It is not tested.
- With the USB connected, the board is tied to the PC: C_b0 becomes much larger, and so does the signal. That is what we
  saw (§4.5).
- **Clamp B is part of this too.** Its winding is board ground, around the same live wire, so it adds to C_bL. In the
  product there is no second clamp.

### 3.3 Why damp could matter (estimate)

1.3 pF at 50 Hz is an impedance of 2.4 GΩ. A leak across it adds a current **in phase** with the voltage and turns the
signal back from 90°:

| Leak in parallel with 1.3 pF | Phase turns by |
|---|---|
| 240 GΩ | 10 mrad |
| 48 GΩ | 50 mrad |
| 24 GΩ | 100 mrad |

Dry PVC does not leak this much. A damp, dusty surface may. Two more ways the weather can come in:

- **The return path of the board.** Its ground has only a few pF to the room (about 2.5 pF in the simplest model), so also
  GΩ. A leak of 24 GΩ there turns the phase by about 28 mrad. A damp floor under the battery counts.
- **PVC itself.** At 50 Hz it is a lossy material, and the loss changes with temperature. On the scope the clamp was at
  77 – 86° and not at 90°, with the same angle at 50, 250 and 350 Hz (§4.8). That fits a lossy material, not a leak.

Only D12 itself is safe: there the impedance is 150 kΩ.

**The harmonics can tell the causes apart**, and we record them anyway:

| Cause | How the angle changes with the harmonic number h |
|---|---|
| Leak over a damp surface | Falls as 1 / h |
| Lossy material (PVC, body of the clamp) | The same for all h |
| Timing (clock, reference) | Grows with h |

## 4. Measurements

**Words used here.** E = level of clamp A, B = level of clamp B, both in mV rms at 50 Hz. Both are **at the pin, before
the amplifier**: the firmware divides E by the 8 of the PGA. So 18 mV here are 144 mV rms at the ADC. E − B, E − V, I − V = phase
differences, plus means that the first one leads. 1° = 17.5 mrad.

On the board there is no direct voltage signal. The phase against the voltage comes from three parts:

    E − V = (E − B, measured) + (I − V of the load) + (lead of clamp B)

- I − V: 0 for the soldering iron. +9.4° for the digital PSU, from the scope.
- Lead of clamp B: 8.6 – 9.1° at these small currents, from the table in the firmware. **This part was missing in everything I reported before the evening of
  2026-12-29.** All E − V values of the board were about 9° too low. The spreads and drifts do not change (§4.6).

### 4.1 The clamp sees the mains voltage

The memory of the ADC was read at 15:54, the scope capture is from 15:55. USB connected, load: iron and PSU.

![The mains voltage from the scope and from the clamp](fig/01_voltage.png)

| | Difference to the scope, rms |
|---|---|
| Voltage rebuilt from clamp A | 1.9 % |
| The same, 50 Hz phase aligned (it was 0.92° off) | **0.8 %** |
| A plain sine | 2.3 % |

E leads the voltage by **89.1°** in this setup. A pure capacitor gives 90°. The scatter is 0.8°, but the true error is larger:
a second method gives 92 – 94° (§4.8). So read all E − V values of the board as ± 3 – 5°.

![Harmonics of the current and of the voltage](fig/05_harmonics.png)

- The **size** of the voltage harmonics 5, 7 and 13 agrees within 0.1 % of the 50 Hz level. Harmonic 3 does not: 0.42 %
  from the clamp, 0.74 % from the scope.
- Their **phase** does not agree: 17° off at harmonic 5, 10° at 7, about 30° at 3. Reason not known.
- On the floating board the shape is worse: 1.8 % away from the scope, against 0.9 % with USB in the same evening.
- The current: clamp B against the shunt. These two are 2.5 hours apart, so small differences may be real.
- The curve of E is flat while the PSU draws current and jumps when the current stops (§4.5). At that moment the top of
  the mains voltage is flat: no slope, no signal.

### 4.2 Load current

Scope, clamp A closed on L, 2026-12-27, `aq_2026-12-27_212804`. Hands off, iron off, on for 6.8 s, off:

| Part | E | E − V |
|---|---|---|
| Off | 37.15 mV | 76.66° |
| Iron on, 0.46 A falling to 0.24 A | 37.21 mV | 76.55° |
| Off | 37.31 mV | 76.58° |

The current changes the phase by at most 2 mrad. But 0.46 A is small, a house has 1 – 40 A in that wire. So on 2026-12-30 the same
on the board, floating, with a stove: **3.15 A and 6.03 A give the same 90.86°**. Above 6 A is still to do (T15).

From 2026-12-26 (scope, notes only), angle of the load current found with E as the voltage reference:

**These captures still had the fault of the ground clips (§7), and for the iron the clamp was near the wire, not closed on
it.** The angles are probably right, the test has to be repeated.

| Load | True angle | With E | Error |
|---|---|---|---|
| Iron | −1.7° | −0.6° | 19 mrad |
| PSU without load, three captures | 75.7 – 79.1° | 76.3 – 80.3° | 11 – 21 mrad |
| PSU with 20 W, two captures | 9.1 – 9.5° | 8.3 – 9.3° | 4 – 19 mrad, uncertain: the correction of CH2 is not clear there (review F4) |

When the PSU was switched on, E rose by about 20 % and fell back after. It follows the voltage on the PSU and its cable,
not the current. **So a new live cable near the clamp changes the level.**

### 4.3 Place of the clamp

Scope, clamp A closed on L, no load, 20 s each, 2026-12-27:

![Clamp with the iron, moved, and touched](fig/06_scope27.png)

| What | E | E − V |
|---|---|---|
| Place 1, hands off | 37.2 mV | 76.6° |
| Place 2, before it was moved | 35.8 mV | 77.9° |
| Moved by hand | 20 – 54 mV | 77.6 – 92.5° |
| Place 3, hands off | 49.6 – 51.5 mV | 85.0 – 85.9° |
| Place 3, clamp or wire touched | 45 – 52 mV | 84.7 – 87.9° |

- Hands off, three places: 76.6 – 85.9° = **163 mrad**. One θ for all units is not possible.
- A touch turns the phase by 2 – 3° and it comes back within 0.9° (16 mrad).
- **The level can't correct the phase.** At 35 – 39 mV the phase was anywhere from 76.6 to 81.9° (with the data of 12-26).
- On N the clamp gives 93 % of the signal on L **at the same phase** (82.0° and 81.9°, 12-26). It works because it is near,
  not because of the wire in the jaw. The current in N is reversed. So the same clamp on N instead of L should turn import into
  export, unless θ is learned (from the theory, not measured).

### 4.4 Floating on the cell

First runs without any cable, 2026-12-29. Nucleo-L476RG, one LiFePO4 cell on 3V3.

**Run 1: hands off, 330 s.** `t19_battery4`, start 3, test 1. Load: PSU, and an iron that heats now and then.

![Run 1](fig/02_run1.png)

| Part | E | E − V |
|---|---|---|
| Quiet part, 150 s | 18.1 – 18.3 mV | 97.4°, 10 s means within **7 mrad** |
| Same load (PSU only), 3.5 minutes apart | 17.8, 18.2 mV | 96.2°, 96.9°: **13 mrad** |
| From 50 s to the end, all loads | 16.9 – 18.3 mV | 10 s means within about 30 mrad |
| **All, from the moment the PSU ran (21 s)** | 16.4 – 18.6 mV | 93.6 – 97.7°: **72 mrad**, nearly all in the first 20 s |
| **A person comes to plug in the USB, 11 s** | 18.2 → 22.4 mV | 96.9 → 95.8°: **18 mrad** |
| USB in | 58.9 mV | 90.7° |

- **7 mrad is the best part, not the whole run.** I chose it after seeing the data.
- The person: D7 was closed in those 11 s, so a hand was at the board. The USB was not in yet.
- Before 21 s the PSU was in standby. My correction for its current is wrong there, so the phase of those seconds is not
  shown. (With it, the run would span 134 mrad.)
- Why the start was not steady is not known. The level made steps of up to 2 mV there. A person walking away is a good
  guess: the row above shows what a person does.
- The iron at part power reads about 1° higher than the PSU alone. Probably the way it switches. Compare only rows with
  the same load.
- Noise, quiet part: 5 mrad for one second, 1.2 mrad for a mean of 10 s. Longer means do not get better.

**Run 2: wires moved, a hand near.** `t19_battery5`, start 4, tests 2 – 6. Load: iron only. What was done in each test is not
known. Roy: "moved wires around kept my hand around".

![Run 2](fig/03_run2.png)

| Test | E | E − V | sd | Rows |
|---|---|---|---|---|
| 2 | 14.9 mV | 92.5° | 0.17° | 12 |
| 3 | 14.1 mV | 90.4° | 0.03° | 3 |
| 4, first | 10.6 mV | 85.0° | 0.24° | 7 |
| 4, later | 11.6 mV | 86.8° | 0.03° | 2 |
| 5 | 13.4 mV | 89.7° | 0.05° | 11 |
| 6, first | 13.2 mV | 87.9° | 0.05° | 6 |
| 6, later | 13.0 mV | 88.9° | 0.23° | 2 |

132 mrad between the tests, 142 mrad between single seconds. The signal never came near zero: 10.5 mV at the worst moment.

### 4.5 USB in or out

Nothing moved, only the USB cable of the ST-LINK. Load: PSU. `t19_battery7`, start 5, `t19_waves_usb`.

![USB in and out](fig/04_usb.png)

| | E | E − B | E − V | B |
|---|---|---|---|---|
| USB in | 30.3 mV | 72.1° | 90.5° | 3.11 mV |
| **USB out** | **14.4 mV** | **76.6°** | **95.0°** | 3.11 mV |
| USB in again | 30.5 mV | 72.3° | 90.7° | 3.10 mV |

- The USB doubles the level and turns the phase by 4.4° (77 mrad) in the log, 4.6° (80 mrad) in the waveforms. It comes
  back when the USB comes back.
- In run 1 it was more: 3.2 times the level and 108 mrad.
- **So only runs without USB count.** The same holds for a charger on the battery, or any other cable to the mains.
- Floating, E leads by **more** than 90° (95 – 97° here and in run 1). One lossy capacitor can't do that. In the model of §3.2
  it is possible when the board itself also sees L **and** one of the paths has losses. The second method also gives more than
  90° (§4.8). The cause is not proven.

### 4.6 The lead of clamp B

A current transformer is not perfect: its output leads the current. Two methods that do not depend on each other:

| Method | At 0.4 A |
|---|---|
| Table in the flux firmware, `clampPhaseMappingHp`, 20 Ω | 8.7° |
| Harmonics 3, 5, 7 of clamp B against the shunt, 8 pieces of 0.5 s | **8.9° (sd 0.2°)** |

With the PSU alone (0.14 A) the harmonics give 8.2° and the table 9.0°, so read it as ± 0.7°.

The table is for the 20 Ω of the flux, clamp B here has 22 Ω. More resistance gives a little more lead: by the theory at most
10 % (0.9°), not measured and not corrected. With the same load it is always the same, so the spreads and drifts do not change.

The lead changes with the **current** (9.1° at 0.13 A, 7.1° at 3.3 A in the table) and also with the **temperature**, because
it depends on the resistance of the winding. Both reviewers estimate 0.5 – 1.5 mrad/°C. Not measured. In the weather test
this would look like a change of E (§8.5).

### 4.7 What is not a fair comparison

- **Antenna against clamp.** The 1000 mrad of the antenna are from a flux in another place. The control (same place, antenna on
  D12 in place of the clamp) is not done. The weather run will be fair: same wire, same days as five fluxes (§8.4).
- **Scope against board.** 77 – 86° on the scope, 89 – 91° on the board with USB. Part of it is the place, part of it the
  ± 3 – 5° of the board. The rest is not explained.
- **Run 2 is not the place test.** The places of the plan (board along the live cable, on earthed metal, in a box) are not done.

### 4.8 A second method, without clamp B

The mains voltage is not a clean sine. If the clamp turns every harmonic by the same angle, that angle can be found from
the **shape** of E and V alone, with no current reference:

| Case | Direct | From harmonic 5 | From harmonic 7 |
|---|---|---|---|
| Scope, place 1 | 76.7° | 76.8° | 76.6° |
| Scope, place 3 | 85.9° | 86.6° | 86.3° |
| Board, USB in, 15:54 | 89.1° | 94.3° | 91.8° |
| Board, USB in, evening | 90.5° | 91.4° | 91.3° |
| Board, floating, evening | 95.1° | 97.2° | 97.3° |

- On the scope, where the true angle is known, it is right within 0.7°. So there the angle really is the same at all
  harmonics.
- For the board it needs the shape of the voltage from the scope. In the evening that was 2.5 hours old.
- It agrees that the floating board is above 90°, and about 6° above USB in.

### 4.9 The antennas in the office: four weeks of temperature

The five fluxes in the office have done a weather run already, with their antennas. The data were in the RV2: their angle, their
temperature, and since 2026-11-17 the reactive power of Shelly 435. So θ is known at any load, with its sign. The office went
from 10 to 30 °C.

![The antennas in the office against temperature](fig/09_antennas.png)

| Flux | From – to (2026) | Signal, counts | θ turns by, mrad/°C | 90 % range | Spread of the hours, mrad |
|---|---|---|---|---|---|
| **71524** | 12-10 – 12-16 | **395** | **−1.3** | −1.8 … −1.0 | **41** |
| 71558 | 11-17 – 12-10 | 29 | −4.4 | −8.8 … +0.3 | 252 |
| 71552 | 11-17 – 12-10 | 28 | +14 | +11 … +16 | 262 |
| 71538 | 11-17 – 12-10 | 22 | +0.1 | −1.0 … +0.9 | 82 |
| 71552 | 12-10 – 12-16 | 20 | −15 | −17 … −13 | 218 |
| 71524 | 11-17 – 12-01 | 20 | +4.3 | +2.1 … +7.0 | 107 |
| 71558 | 12-10 – 12-16 | 15 | −32, not a clean line | −40 … −21 | 524 |
| 71539 | 11-17 – 12-10 | 12 | +16 | +14 … +19 | 283 |
| 71539 | 12-10 – 12-16 | 8 | −42 | −46 … −38 | 537 |
| 71524 | 12-02 – 12-10 | 7 | +9.8 | +2.1 … +14 | 230 |
| 71538 | 12-10 – 12-16 | 6 | +6.9 | +4.4 … +9.3 | 159 |

Medians of one hour, only minutes with a steady load. Spread: 5 % to 95 % of the hours. All units jump on 2026-12-10 around
16:00 UTC, 71524 also on 2026-12-01, so every stretch is fitted alone.

- **A strong signal is what counts.** The same board, 71524, turned by 4 and 10 mrad/°C with a weak signal, and by 1.3 with a
  strong one. In October 71558 had 130 counts and turned by 1 mrad/°C.
- **With a weak signal it is a lottery.** 71538 was lucky before the move. 71539 and 71552 even changed the sign after it. So a
  fixed correction per °C does not work, it would have to be learned again after every move.
- A likely reason: the study found about 8 counts on the E input of a flux that come from the current and not from the field.
  Next to 10 counts that is a lot, next to 400 it is little. Not proven.
- **The reference is good.** The 1.3 mrad/°C of 71524 hold everything together: antenna, current clamp, Shelly and load. So none
  of them turns by much more than that, unless two of them cancel.
- People and load do not explain it: with only the night hours, or only the low load, the units that turn most (71552, 71539)
  give nearly the same slopes. For 71524 and 71558 before the move the slope does depend on which hours are used.
- Humidity was not measured. Only one unit had a strong signal, and only for six days.

**What it means for the clamp:** one count is 0.8 mV at the ADC. The 14 – 18 mV of the floating board would be only 17 – 22 counts
on a flux without an amplifier. That is the weak group. With the × 8 of this board they are about 140 – 180 counts. So in a product
the clamp needs an amplifier, **before** the place where the 8 counts come in.

### 4.10 One day of temperature: the clamp and five fluxes

2026-12-30 22:15 to 2026-12-31 21:30 UTC, 1 row per second, no gap longer than 2 s. The board on a power bank, nothing else connected. The office cooled
down in the night and warmed up in the morning. The load was a battery: charging, feeding back and in standby.

![One day: the angle follows the temperature](fig/10_day.png)

| Part | Load | Air | E − V turns by | Left over (sd) |
|---|---|---|---|---|
| Warm-up of 12-30, before a wire moved | Stove, 4 points | 19.6 – 23.9 °C | 17 ± 1 mrad/°C | 4 mrad |
| Cooling in the night | +300 W | 23.7 – 17.8 °C | 17.7 mrad/°C | 2.0 mrad |
| Warm-up | +300 W | 17.7 – 24.8 °C | 16.0 mrad/°C | 3.4 mrad |
| Cooling in the evening | Standby, 0.64 A | 23.5 – 20.2 °C | 18.0 mrad/°C | 0.8 mrad |

**Can it be corrected?** The line was learned in the night only, and then used for the day:

| Predicted | Wrong by, 5 – 95 % | Worst | Power at PF 0.8, worst |
|---|---|---|---|
| Warm-up, +300 W | −12 … +4 mrad | 13 mrad | 1.0 % |
| −300 W | −10 … −7 mrad | 11 mrad | 0.8 % |
| ±800 W | −13 … −9 mrad | 14 mrad | 1.0 % |
| −100 W | +4 … +10 mrad | 11 mrad | 0.8 % |
| Standby | +19 … +22 mrad | 23 mrad | 1.8 % |
| No correction, θ from the first 3 hours, 300 W and more | | 81 mrad | 6 % |

In watts, mean of an hour, at +300 W: at most 11 W wrong with a fixed θ, 2 W with the correction.

- **The angle is about 11 minutes behind the air.** So at the same temperature, cooling and warm-up are up to 0.7° apart. With the delay taken out about
  0.3° are left. One day cannot separate a slow drift from the delay.
- **It is the temperature, not the water in the air.** Water alone leaves 11 mrad, temperature 2.2, both together also 2.2. A damp
  surface is something else, and it is not tested.
- **The angle of the battery** comes from its power and a fixed capacitor of 8.76 µF, measured with clamp B in standby. E is not in it.
- **The steps between the levels are probably the plug.** 4.5 W more than it shows would bring all levels together within 2 mrad. A fit, not a proof.
- **Charging or feeding back: no difference seen**, 0.1° at 300 W (known to ± 0.6°) and at 800 W (± 0.3°).

**The same night, the five fluxes of the office.** They are on the same supply but at another place, so each one is compared with its own temperature
sensor. Those five agree within 1 °C most of the time, and 2 °C while it warms up.

![The clamp and the five fluxes, same night](fig/11_fluxes.png)

| | E − V turns by, mrad/°C | Mid December (§4.9) | Spread, raw | Spread, corrected |
|---|---|---|---|---|
| **Clamp** | +16.6 | – | 93 mrad | **13 mrad** |
| 71524, strong signal | +0.6 | +1.3 | **34 mrad** | 34 mrad |
| 71539, weak | +41.6 | **+42** | 276 mrad | 35 mrad |
| 71552, weak | +6.6 | +15 | 71 mrad | 49 mrad |
| 71538, weak | −13.0 | −7 | 122 mrad | 65 mrad |
| 71558, weak | +46.6 | +32 | 356 mrad | 82 mrad |

Medians of 10 minutes at +300 W, spread is 5 % to 95 %. The signs are E − V, so opposite to §4.9.

- **With a correction the clamp is the best of the six, on this day. Without one it is 71524.** A strong antenna needs no correction at all.
- **71539 kept its slope for two weeks**, with a weak signal. The others changed by up to a factor of two. So "a fixed correction per °C does not work"
  (§4.9) is true after a move, not always without one.
- The comparison is a little unfair to the fluxes: their reference is the whole office, the one of the clamp is the plug of the battery alone.

**Which part turns?** Not decided.

- **Clamp B is not likely.** Its whole lead is 141 mrad and would have to change by 115. Against the plug it moves by 0.03 % per °C.
- **Not a leak at clamp A alone.** A leak, or a lossy material there, can only pull the angle below 90°, and more when it grows. Here it goes up with the
  temperature, to 98° in the stove run. In the model of §3.2 the loss is then on the other side: between the live wire and the board, with the winding of
  clamp B, or between clamp A and the room. It fits, it is not proven. In a product without the second clamp the slope can be another one.
- The harmonics can't tell it: the ones of the mains change too much over the day.

## 5. What a phase error costs

    error of the power = cos(φ + δ) / cos(φ) − 1

![Error of the power](fig/08_cost.png)

| Phase error | PF 1 | PF 0.9 | PF 0.8 | PF 0.6 | PF 0.5 |
|---|---|---|---|---|---|
| 7 mrad | 0.0 % | 0.3 % | 0.5 % | 0.9 % | 1.2 % |
| 13 mrad | 0.0 % | 0.6 % | 1.0 % | 1.7 % | 2.3 % |
| 50 mrad (limit) | 0.1 % | 2.5 % | 3.9 % | 6.8 % | 8.8 % |
| 80 mrad | 0.3 % | 4.2 % | 6.3 % | 11 % | 14 % |
| 100 mrad | 0.5 % | 5.3 % | 8.0 % | 14 % | 18 % |
| 132 mrad | 0.9 % | 7.2 % | 11 % | 18 % | 24 % |
| 1000 mrad | 46 % | 87 % | 109 % | 158 % | 192 % |

Above 100 % the sign is wrong: import is booked as export.

## 6. The setup

### 6.1 Board

![Wiring](../t19_wiring.png)

| Signal | Pin | Parts |
|---|---|---|
| E: clamp A, both leads joined | D12 | R1 150 kΩ to a bias of VDD / 16, then the amplifier in the chip, × 8 |
| B: clamp B, on the same wire | A0 | 22 Ω across the leads, middle of the supply on the other lead. 22 mV per ampere |
| Test marker | D7 | Wire to GND while the setup changes |
| Voltage by optocoupler | A5 | Not built, not needed for the weather run. A5 is on GND |
| Supply | CN6 pins 4 and 6 | One LiFePO4 cell, 3.0 – 3.6 V, no regulator |

- 5000 samples per second, three ADCs started by the same edge. Every second: one Hann window and the 50 Hz phase of
  every channel.
- One row per second goes to the flash (2 h 16 min). Two seconds of waveform per test, room for six.
- Self test of 2026-12-28 (same sine on all three inputs): phase error below 0.01°, gain 0.994 of 8.

Details and commands: [`../t19.md`](../t19.md).

### 6.2 Scope

Rigol DHO900. CH1 = shunt in the neutral (taken as 1 Ω), CH2 = mains through 1.2 MΩ / 0.9 kΩ, CH3 = clamp A on 150 kΩ.
From `aq_2026-12-29_155551` on, CH2 is inverted in the scope.

**The shunt is not checked.** Clamp B and the scope agree within +2 % (PSU, 0.141 A against 0.138 A) and −12 % (iron and
PSU, 0.370 A against 0.420 A). The −12 % is not explained: the two were read a minute apart, and the current of the iron changes
(§4.2). A better check is the Shelly plug of the battery, 2026-12-30: 1.472 A from clamp B, 1.476 A from the plug.

## 7. Faults found on the way

| Fault | How it showed | What it was |
|---|---|---|
| Two ground clips on opposite sides of the shunt | CH2 contained 50 – 60 % of CH1 | The probe grounds bridged the shunt. After the fix: 2.1 % |
| Probe factor counted twice | The numbers did not fit | Probe at 10X and scope at 10X is already right. All currents of 12-26 are 10 times too high in the notes |
| Divider bottom 0.9 kΩ, not 10 kΩ | The level of CH2 did not fit | Wrong value in the notes. 230 V gives 172 mV |
| E was 0.03 mV | The DC level looked right (206 mV) | R1 was bypassed, D12 sat directly on C1 |
| A5 open | 353 mV of 50 Hz on it | An open pin picks up the mains. It goes to GND without the optocoupler |
| Four restarts, supply 2.96 – 3.15 V | Ground of the breadboard 60 mV off | Supply through thin breadboard wires. The cell goes straight to CN6 |
| No phase with a 32 W load | LED: two flashes | Limit for clamp B was 5 mV, the PSU gives 3.1. Now 2 mV |
| All E − V values 9° too low | Clamp B and the shunt compared, harmonic by harmonic | The lead of clamp B was forgotten (§4.6) |
| All currents from clamp B 10 % too high | Roy, 2026-12-30 | Its resistor is 22 Ω, not 20 Ω. The angles change by less than 0.1° |
| Start of run 1 looked worse than it was | A reviewer saw the PSU in standby | The PSU correction was used while the PSU did not run (§4.4) |

## 8. The weather run

**Where it stands, 2026-12-31.** It runs, but not as planned: the load is a battery behind a Shelly plug in place of the whole office, and the
sensor is a DHT22. By the limits of §8.4, which were set before:

| Question | Answer of the first day |
|---|---|
| Is one θ for ever enough (1.25 mrad/°C, 50 mrad)? | **No.** 17 mrad/°C, and 81 mrad between the evening and the next day |
| Row in the table of §8.4 | "It needs a correction from the temperature" |
| Is the weather tested? | **No verdict.** 8 °C of 15, 8 % humidity of 40, no condensation |
| Does the correction hold? | One day yes. There was no limit for it. **Proposal: the same 50 mrad, against the prediction, without a new fit** |

**Next, without touching the circuit:**

- Keep it running. **The slope (16.9 mrad/°C) and the delay (11 minutes) are fixed from now on.** Only the offset is learned again, because the ST-LINK and the card
  were touched on 12-31. Then every new day is a test, not a fit.
- A load of 300 W or more. In standby the angle of the battery is not known well enough.
- Colder nights: 40 °C between summer and winter are 680 mrad. 1 mrad/°C wrong in the slope is 40 mrad there.
- Once: the air of the room above 65 % humidity, at the same temperature.

What follows is the plan of 2026-12-29 and 12-30.


**The question: with nothing moved, does temperature or humidity turn the phase?** Everything measured until now was at 24 – 26 °C
(chip temperature), for minutes, in one room.

### 8.1 Before the long run

| # | Step | Why |
|---|---|---|
| 1 | See that the rows of the five fluxes come in again | They stop on 2026-12-16 21:55. The rows of Shelly 435, the reference, are back since 2026-12-29 (§8.2) |
| 2 | Both clamps on **L** of the office supply. Write down the time | On N clamp A sees almost no voltage. The five fluxes were on N on 2026-11-16. If their cables move, their θ moves too |
| 3 | Small cell, 10 minutes, then the power bank, 10 minutes. Move nothing else | Its size, its cable and its converter are part of the board now. Do they change E? |
| 4 | Compare clamp B with the current of the Shelly, at night load and with a big load | Checks clamp B, and gives the clock (§8.3) |
| 5 | One minute alone in the room, one minute with a person near, alone again | Is the start of run 1 explained by a person? |
| 6 | 24 – 48 h with everything connected. Pull the supply once | Does it start again by itself, in a new file? |

### 8.2 Hardware

**Place and reference: the office supply, with its Shelly** (Roy, 2026-12-29). The office always draws current, and Shelly 435
channel 0 (Pro EM-50) measures the same wire. So no optocoupler is needed. A5 stays on GND.

The Shelly gives voltage, power and current as a mean of every minute. From these comes the angle φ of the load:

    φ = acos(P / (V · I))      or, with the reactive power Q:      φ = −atan2(Q, P)
    E − V = (E − B, measured) + φ + (lead of clamp B)

φ is plus when the current leads. I is the 50 Hz current from clamp B.

- With the acos: good at a low power factor, but the sign has to be known. At night it is plus.
- With Q (lag is plus): good at any power factor, and it has a sign.

What we know about this wire, from the notes in digitalSpine:

| Load | S | Power factor | Clamp B | 1 % error of P turns φ by | 50 mrad cost |
|---|---|---|---|---|---|
| Night, 38 W, 0.78 A | 183 VA | 0.21 | 17 mV | 2 mrad | 9 W |
| Evening with a PC, 460 W, 2.3 A | 540 VA | 0.85 | 51 mV | 16 mrad | 14 W |

- **The night load is the best one for this test:** nobody in the office, nearly the same load every night (two nights in
  November had another one), clamp B 8 times over its limit of
  2 mV, and φ is known within a few mrad.
- By day φ from the power alone is weak: near power factor 1 the acos says nothing. Q solves that.
- **Shelly 435 gives Q.** Checked in the RV2: every minute since 2026-11-17 23:15, with the right sign (minus, the current
  leads). θ of the fluxes comes out nearly the same at every angle of the load.
- **The rows of the Shelly are complete in the RV2** (2026-12-29). They had stopped there on 2026-12-21 17:51: since then live
  stores the readings in ClickHouse only, and the hourly copy still looked in MariaDB. The copy now reads ClickHouse, and the gap
  is filled: the longest hole is 4 minutes. The copy job fails with an error when its newest row is older than 3 hours.
- What the optocoupler could still add: if the angle moves, it tells if clamp A or clamp B did it. For the flux this does not
  matter, because θ always holds both.

**SD card:**

| Card module | Nucleo | Pin |
|---|---|---|
| CLK | CN7 pin 1 | PC10 |
| DO (MISO) | CN7 pin 2 | PC11 |
| DI (MOSI) | CN7 pin 3 | PC12 |
| CS | CN7 pin 4 | PD2 |
| 3.3 V, GND | CN7 pin 16, pin 20 | 47 – 100 µF at the module |

- **The module of BatV1 only with USB power.** It has its own regulator (AMS1117) and needs 5 V: its VCC goes to CN7 pin 18, not to
  pin 16. With the cell there is no 5 V, and from 3.3 V the card would get about 2.2 V, it needs 2.7 V. Then use a bare 3.3 V
  module, or go in behind the regulator.
- Keep away from CN7 pins 5 and 7: a short between them stops the board from starting.
- Format FAT32, the driver does not read exFAT.
- Done on 2026-12-30: the file system of BatV1, with a new SPI part for the L476.

**Supply: a USB power bank** (Roy, 2026-12-30). The 12 V 100 Ah AGM battery is too bulky. It ran for 28 hours without switching off.

- **Cell off first**, then the power bank on the USB connector of the ST-LINK, JP5 on U5V, **jumper JP1 fitted**. Without JP1
  the STM32 gets no power from a USB charger (UM1724, 7.3.1), and with JP1 the limit is 100 mA.
- It needs the solder bridge SB2 closed. If it was opened for the cell, USB does not power the STM32: see [`../t19.md`](../t19.md).
- **Many power banks switch off when the load is small**, often below 50 – 100 mA. Test it for one night before the run. If it
  switches off: another bank, or 100 Ω / 1 W across the 5 V (50 mA more, so about half the time), at the bank and away from the
  board, because it gets warm.
- The board takes about 50 mA (a guess, measure it). 10,000 mAh is then about 5 days, 20,000 mAh about 10, less what the bank
  uses itself.
- No charger during the run: it ties the board to the mains, like the USB of a PC.
- Bank off the floor, bank and cable fixed. To change it, take the same place again, and compare θ before and after at the same
  load: a step there is the change of the bank, not the weather.

**Humidity and temperature:** a sensor (SHT31, BME280 or AHT20) on D14 / D15. Roy might have one. In the same air as the clamp, but
30 cm or more away from the live cable, fixed from the first day: its wires are board ground too. Without a sensor: a
hygrometer with memory.

### 8.3 What to record

| What | How often | Per day |
|---|---|---|
| Row: E, B, E − B, supply, chip temperature, humidity | 1 s | 5.5 MB |
| Waveform of E and B, 2 s | 1 min | 58 MB |
| Mean of 10 minutes, in the flash, in case the card fails | 10 min | 57 days of room |
| Shelly 435: P, Q, V, smallest and largest P | 1 min | Already stored by the spine |
| Shelly 435: current | 1 min | Only in the Shelly. It keeps about 60 days, so read it once a month |

- **The clock comes from the load.** The board does not know the time. Every load that is switched shows in clamp B and in the
  Shelly, so the two records can be aligned afterwards, and the drift of the crystal too.
- Collect the rows in memory and write the card once a minute, after the waveform. Mark that second in the log: the card
  takes current from the supply that the ADC uses.
- A new file every day. The firmware also needs a watchdog, T19 has none.

### 8.4 How to judge it (proposal)

The value that counts is **θ = E − V with the lead of clamp B left in**, so (E − B) + φ. The spine learns the same number, with
the opposite sign.
Take 10-minute means with a steady load, the same load every time, against the mean of the **first day**.

| Result | Meaning |
|---|---|
| Less than 15 °C or less than 40 % humidity of change, or never condensation | **No verdict.** The weather did not test it |
| The clamp and the fluxes move together | **No verdict on the clamp.** Then it is the load, the Shelly or the mains |
| Always within 50 mrad of the first day, **and** at most 1.25 mrad/°C | **Pass.** θ learned once is enough |
| More than 50 mrad, but slow, over weeks | θ has to be learned again from time to time |
| More than 50 mrad between day and night | Learning again is too slow. It needs a correction from the temperature |
| It moves and does not come back | Ageing, or something moved. Find out before anything else |
| E below 2 mV at any time | The null of §3.2 is near. The place of the board matters |

**Second check, the one the customer sees:** the power from the two clamps with one fixed θ, against the power of the Shelly,
for every hour. The voltage value comes from the Shelly, as the Leaf gives it to a flux.

**What the clamp has to beat** (§4.9): the weak antennas turn by up to 42 mrad/°C, the strong one, 71524, by 1.3.

- **71524 is the best neighbour for this test.** In clamp minus 71524, at the same minute, load and Shelly drop out.
  Leave this unit exactly where it is.
- Look at the level of E first. A weak E is the first suspect when the angle turns.
- 1.25 mrad/°C is 50 mrad over 40 °C, a summer and a winter. The plan (T22) says 3 mrad/°C: that is 120 mrad over the same
  range, too much for a θ that is learned once.
- **A pass is only valid for this rig.** The flux is much smaller, so its board floats more. It has to be tested again.

### 8.5 What could fool us

| Trap | What to do |
|---|---|
| **People.** One person gave 18 mrad and 23 % of level (§4.4) | The office is used by day. Judge the hours of the night |
| **The load changes its own angle.** Another device on at night turns φ | Compare only the same load. φ comes from the Shelly every minute, not from one value |
| The clamp of the Shelly also has a temperature | Then the clamp and all five fluxes move together |
| **Clamp B moves, not E.** Its lead changes with the current (8.5° at 0.8 A, 6° at 10 A) and with temperature | Same load every time. For θ it does not matter which of the two moved |
| **Everything follows the day:** temperature, humidity, mains voltage, loads in the house | Several days. Look for hours with the same temperature and another humidity |
| The board sees the weather, not the clamp | Power bank off the floor. Later: board and battery in a dry box, only the clamp in the damp |
| Someone moves a cable | Photo at the start and the end. The level E jumps when something moves, weather is slow |
| New live cables near the clamp | Same place for the whole run, no other device plugged in there |
| Clock drift | Write down the start time. The crystal is good to a few seconds per day |

If the phase moves, the stored waveforms help to find the cause: leak, material or timing (§3.3).

### 8.6 The fast version: one evening

Clamp A and a piece of the cable in a closed plastic box, no mains joint inside. Three steps, 30 minutes each:

| Step | What changes |
|---|---|
| Warm and dry (box near a heater) | Temperature only |
| Room temperature, wet cloth inside | Humidity only |
| Cup of hot water, then open the box | Both, with condensation |

A cold clamp brought into a warm room is the worst case: water condenses on it. If the phase holds here, a rainy week will
probably not hurt. Slow effects (water going into the plastic, dust) need the long run.

## 9. Still open

| # | Open | Why it matters |
|---|---|---|
| 1 | Humidity, cold, heat, and weeks (T22). One day of 18 – 25 °C is done | §8 |
| 2 | Load current above 6 A (T15) | 3 and 6 A of a stove give the same angle. A house goes up to 40 A |
| 3 | Board lying along the live cable (T19 b) | The null of the model. The only place where the idea could fail completely |
| 4 | Antenna in the same place (control) | The five fluxes in the office are on the same wire. Not the same place on it, but the same days |
| 5 | One clamp for both jobs (T20) | The product has one clamp. Here clamp A gives only E and clamp B only the current |
| 6 | Three phases (T13) | Expected to be worse: the clamp also sees the neighbours at 120° |
| 7 | The real flux in place of the Nucleo | Smaller board, less capacitance to the room, so a smaller signal |
| 8 | Clamp B taken off, only the Shelly as reference | Clamp B is board ground on the live wire. The product does not have it, and it may be a part of the 17 mrad/°C (§4.10) |
| 9 | Why the start of run 1 was not steady | Step 5 of §8.1 |
| 10 | Phase of the voltage harmonics, scope against board | It limits the board to ± 3 – 5° absolute |
| 11 | True value of the shunt | Small |

**Point 5 is the largest step to a product.** The two clamps here are only for the test. In the O2 circuit one clamp must
give the current between its leads and the field on both leads together.

## 10. Ideas

- **Learn θ from resistive loads.** A kettle or heater has I − V = 0. The spine can take θ from such events, and take it
  again when the season changes.
- **Watch the level.** The level can't correct the phase (§4.3), but a jump of the level says "something moved, θ is no
  longer valid". A person near it does the same for a moment, so wait before deciding.
- **Use the harmonics.** The clamp gives the shape of the voltage for free. If the usual shape of the mains is known, it could
  even check θ (§4.8). Today this is good to about 2 – 5°.
- **A dummy capacitor as a control.** A second electrode with a fixed small capacitor in dry plastic. If both move, it is the
  board. If only the clamp moves, it is the clamp. It needs its own amplifier: A5 is free, but has none.
- **Two clamps, on L and on N.** They have the same E phase and opposite current. One look tells which wire is which.

## 11. Files

| What | Where |
|---|---|
| Raw logs and waveforms, packed | `data/raw/` here |
| All numbers behind the figures | `data/clamp_data.json`, made by `make_data.py` |
| The day of temperature (§4.10) | `../data/2026-12-31/`, `data/day.json`, made by `day.py`. The card files, 44 MB, are only in `build/card_2026-12-31/` |
| Antennas of the office (§4.9) | `data/office_antennas.json`, made by `office_antennas.py` from the RV2 |
| Figures | `fig/`, made by `make_fig.py` |
| Scope captures 12-27 and 12-29 | `/home/roy/Public/DHO900/aq_2026-12-2*`, about 80 MB each, not in git |
| Scope captures 12-26 | `/home/roy/Public/Rigol-DSO900-Code/`, not on this PC |
| Firmware, wiring, commands | `T19/`, [`../t19.md`](../t19.md), `tools/t19.py` |
| Plan and test list | TX_R6 `todo/eFieldSensorStudyReview.md` |
| Study, options, literature | TX_R6 `todo/eFieldSensorStudy.md` |
| SD card driver | `/home/roy/Public/BatV1`, `App/Src/sd_spi.cpp`, `sd_fs.cpp`, `sd_diskio.cpp`; notes in `docs/DETECTOR_NOTES.md` |

Everything is on branch `t19`.

    /home/roy/Public/DHO900/.venv/bin/python docs/t19/report/make_data.py
    /home/roy/Public/DHO900/.venv/bin/python docs/t19/report/day.py
    /home/roy/Public/DHO900/.venv/bin/python docs/t19/report/make_fig.py
    python3 docs/t19/report/make_html.py

## 12. What the reviews changed

**The first two, 2026-12-29.** Both recomputed the main numbers from the raw data with their own code. The tables were right, with small exceptions.
The conclusions were too friendly in some places:

| Point | Found by | Change |
|---|---|---|
| "7 mrad" was the best window of run 1 | Opus | The whole run is in the table and in the first figure |
| The start of run 1 used a wrong PSU correction | Fable | 72 mrad, not 134. The seconds before are left out |
| No reference for weeks without a load | Fable | First the optocoupler. Then solved by Roy: the office load and its Shelly (§8.2) |
| LED of the optocoupler on the L side would add to the signal | Fable | No optocoupler in this run any more |
| Pass limit ± 50 mrad around the middle allows an error of 100 | both | 50 mrad from the first day, and a limit per °C |
| Card module of BatV1 has a regulator | both | Bare 3.3 V module, or this one on 5 V with USB power (§8.2) |
| The big battery makes the board less floating | both | Compare with the small cell first |
| Clamp B changes with temperature | both | Same load every time, and the Shelly as reference |
| People were missing from the traps | both | Added, and measured in run 1 |
| Angle from the harmonics, without clamp B | Opus | New §4.8 |

One finding was not used: a signal on channel 3 of the scope in `aq_2026-12-29_154458`. Roy had said that this channel was not
connected to a clamp then.

**The third, 2026-12-31, only the day of temperature.** It read the card files with its own code. The slope, the jump at 22:31 and the comparison with the
fluxes were right. Changed:

| It said before | Now |
|---|---|
| "3 mrad are left", "0.3 % of the power" | That was the average of a fit with a free offset for every load. The real prediction: up to 1 %, 1.8 % in standby |
| "No drift above 0.3° at the same temperature" | Up to 0.7°. 0.3° only with the delay of 11 minutes taken out |
| "The direction of the power does not matter, within 0.06°" | No difference seen, but it is known only to ± 0.6° and ± 0.3° |
| The steps between the load levels are the clamp or the battery | Probably 4.5 W in the plug |
| "Humidity follows the temperature, no verdict" | The water in the air is not needed to explain it. Only damp surfaces are open |
| Two values for the capacitor of the battery, 9.04 and 8.76 µF | One: 8.76 µF. The other was fitted to make the levels agree |
| Angles of the fluxes with the opposite sign | E − V for all |
| No verdict by the limits set before | Added (§8) |

**And by Roy, the same evening:** the board is not where the fluxes are, so its sensor is not their temperature. With their own sensors 71539 leaves 35 mrad and not
79, and has the same slope as in mid December. The text had said that no weak antenna keeps its slope over weeks.
