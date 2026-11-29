"""Fit a compressor model to the reference renders (1 ms envelope-rate simulation).

Model:  drive D dB -> linked peak detector (instant attack, two-stage release)
        -> soft-knee gain computer (threshold T, ratio R, knee W, peak-referenced) -> gain = D - GR
Two-stage release: fast envelope (release tf) + slow envelope that charges toward the fast one
(time constant ts_a) and releases with ts_r; detector = max(fast, slow).
"""
import soundfile as sf, numpy as np, csv, sys
from scipy.optimize import minimize
S, U = sys.argv[1], sys.argv[2]
x, sr = sf.read(S + '/comp_test.wav')
segs = [(float(a), float(b), c) for a, b, c, _ in list(csv.reader(open(S + '/comp_test_map.csv')))[1:]]
files = {5: '159ada28-5_comp_test_mono.flac', 10: 'd4719839-10_comp_test_mono.flac', 20: '279e083c-20_comp_test_mono.flac', 36: 'ec6d57fa-36_comp_test_mono.flac'}
R = {k: sf.read(U + '/' + f)[0][:len(x)] for k, f in files.items()}
W = sr // 1000; m = len(x) // W
pk = np.abs(x[:m * W]).reshape(m, W).max(1)                     # 1 ms block peak of the input
ms = lambda s: np.mean(s[:m * W].reshape(m, W) ** 2, 1)
xin = ms(x)
meas = {k: 10 * np.log10(ms(y) / np.maximum(xin, 1e-20)) for k, y in R.items()}   # measured gain per ms
valid = xin > 10 ** (-60 / 10)
valid[:3000] = False                                              # skip render start-up glitch / sync

def gr_curve(P, T, Rt, Wk):   # gain reduction (dB, >=0) for detector level P (dBFS peak)
    o = P - T
    return np.where(2 * o < -Wk, 0, np.where(2 * o > Wk, o * (1 - 1 / Rt), (1 - 1 / Rt) * (o + Wk / 2) ** 2 / (2 * Wk)))

def simulate(D, p):
    T, Rt, Wk, tf, tsa, tsr = p
    a_f, a_sa, a_sr = np.exp(-1e-3 / tf), 1 - np.exp(-1e-3 / tsa), np.exp(-1e-3 / tsr)
    e = pk * 10 ** (D / 20); ef = es = 0.0; det = np.empty(m)
    for i in range(m):
        v = e[i]
        ef = v if v > ef else ef * a_f
        es = es + (ef - es) * a_sa if ef > es else es * a_sr
        det[i] = max(ef, es)
    return D - gr_curve(20 * np.log10(det + 1e-12), T, Rt, Wk)

# fit on a ~120 s excerpt covering staircase + timing sections, every setting
sel = np.zeros(m, bool)
for a, b, c in segs:
    if c.startswith(('A sine', 'A2', 'B', 'C ')): sel[int(a * 1000):int(b * 1000)] = True
sel &= valid
def loss(p):
    if p[1] < 1.01 or p[2] < 0 or min(p[3:]) <= 1e-4: return 1e9
    return sum(np.mean((simulate(D, p)[sel] - meas[D][sel]) ** 2) for D in meas)
p0 = [-8.0, 4.0, 12.0, 0.005, 0.2, 0.3]
res = minimize(loss, p0, method='Nelder-Mead', options={'maxiter': 600, 'xatol': 1e-3, 'fatol': 1e-4})
p = res.x
print('fit: threshold %.1f dBFS peak, ratio %.2f:1, knee %.1f dB, fast release %.1f ms, slow attack %.0f ms, slow release %.0f ms' %
      (p[0], p[1], p[2], p[3] * 1e3, p[4] * 1e3, p[5] * 1e3))
print('rms error (dB):', {D: round(float(np.sqrt(np.mean((simulate(D, p)[sel] - meas[D][sel]) ** 2))), 2) for D in meas})
np.save(S + '/comp_fit.npy', p)
for sec in ('A sine', 'C ', 'B loud hold 0.1', 'B loud hold 2.0'):
    print('--', sec, '(setting 36: measured / model)')
    for a, b, c in segs:
        if c.startswith(sec):
            if sec.startswith('B'):
                t = np.array([0, 10, 50, 100, 250, 500, 1000]) + int(b * 1000)
                print('   after end', ' '.join(f'{meas[36][i]:+.1f}/{simulate(36, p)[i]:+.1f}' for i in t))
            else:
                i = int(b * 1000) - 200; print(f'   {c[:28]:28s} {meas[36][i-300:i].mean():+6.1f} / {simulate(36, p)[i-300:i].mean():+6.1f}')
