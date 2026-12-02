#!/usr/bin/env python3
"""memlog.bin (from memlog.exe MEMLOG_RAW) -> <run>/memlog_race.csv + launch summary.
Usage: memlog_csv.py <run-dir>
t = 0 at the first record with gear (vehicle+0x14c) == 0, i.e. 1st gear engaged at green."""
import csv, sys
import numpy as np

run = sys.argv[1]
rec = np.fromfile(f'{run}/memlog.bin', dtype=np.uint8).reshape(-1, 4 + 0x800)
t = rec[:, :4].copy().view(np.float32)[:, 0]
f = rec[:, 4:].copy().view(np.float32)          # [0..255] vehicle floats, [256..511] jeep floats
gear = rec[:, 4 + 0x14c:4 + 0x150].copy().view(np.int32)[:, 0]
g0 = int(np.argmax(gear == 0))
tg, z0 = t[g0], f[g0, 0x24 // 4]
J = lambda off: f[:, 256 + off // 4]
with open(f'{run}/memlog_race.csv', 'w', newline='') as fh:
    w = csv.writer(fh)
    w.writerow(['t_ms', 'cap_0x180', 'gear_0x14c', 'tach_0x2e0', 'jeep_0x4c', 'x_0x1c', 'y_0x20', 'z_0x24', 'jeep_0x48'])
    for i in range(max(g0 - 5, 0), len(t)):
        if t[i] > tg + 40000:
            break
        w.writerow([round(float(t[i] - tg), 2), f[i, 0x180 // 4], gear[i], f[i, 0x2e0 // 4], J(0x4c)[i],
                    f[i, 7], f[i, 8], f[i, 9], J(0x48)[i]])
dz = f[:, 9] - z0
mv = g0 + int(np.argmax(np.abs(J(0x4c)[g0:]) > 0.02))
print(f'first motion (|jeep+0x4c|>0.02) at {t[mv] - tg:.0f} ms')
for s in (500, 1000, 1500, 2000, 2500, 3000):
    i = int(np.argmin(np.abs(t - (tg + s))))
    print(f'dz at {s} ms: {dz[i]:.3f}')
fin = g0 + int(np.argmax(dz[g0:] >= 157.48))
print(f'dz >= 157.48 at {t[fin] - tg:.0f} ms; max |jeep+0x4c| {np.nanmax(np.abs(J(0x4c)[g0:fin])):.3f}')
for i in range(g0 + 1, fin):
    if gear[i] != gear[i - 1]:
        print(f'gear {gear[i - 1]}->{gear[i]} at {t[i] - tg:.0f} ms cap {f[i, 0x60]:.4f} speed {J(0x4c)[i]:.3f}')
