"""Refit only the compressor timing (static curve fixed from fit_comp.py), on the burst/release sections."""
import soundfile as sf, numpy as np, csv, sys
from scipy.optimize import minimize
S, U = sys.argv[1], sys.argv[2]
T, Rt, Wk = [float(v) for v in np.load(S + '/comp_fit.npy')[:3]]
x, sr = sf.read(S + '/comp_test.wav')
segs = [(float(a), float(b), c) for a, b, c, _ in list(csv.reader(open(S + '/comp_test_map.csv')))[1:]]
files = {5: '159ada28-5_comp_test_mono.flac', 10: 'd4719839-10_comp_test_mono.flac', 20: '279e083c-20_comp_test_mono.flac', 36: 'ec6d57fa-36_comp_test_mono.flac'}
b0 = min(a for a, b, c in segs if c.startswith('B ')); b1 = max(b for a, b, c in segs if c.startswith('B2'))
W = sr // 1000; s0, s1 = int(b0 * 1000), int(b1 * 1000)
xs = x[s0 * W:s1 * W]; m = len(xs) // W
pk = np.abs(xs).reshape(m, W).max(1); xin = np.mean(xs.reshape(m, W) ** 2, 1)
meas = {}
for k, f in files.items():
    y = sf.read(U + '/' + f)[0][s0 * W:s1 * W]
    meas[k] = 10 * np.log10(np.mean(y.reshape(m, W) ** 2, 1) / xin)
def gr(P):
    o = P - T
    return np.where(2 * o < -Wk, 0, np.where(2 * o > Wk, o * (1 - 1 / Rt), (1 - 1 / Rt) * (o + Wk / 2) ** 2 / (2 * Wk)))
def sim(D, p):
    tf, tsa, tsr = np.exp(p)
    af, asa, asr = np.exp(-1e-3 / tf), 1 - np.exp(-1e-3 / tsa), np.exp(-1e-3 / tsr)
    e = pk * 10 ** (D / 20); ef = es = 0.0; det = np.empty(m)
    for i in range(m):
        v = e[i]; ef = v if v > ef else ef * af
        es = es + (ef - es) * asa if ef > es else es * asr
        det[i] = max(ef, es)
    return D - gr(20 * np.log10(det + 1e-12))
loss = lambda p: sum(np.mean((sim(D, p) - meas[D]) ** 2) for D in meas)
res = minimize(loss, np.log([0.005, 0.5, 0.3]), method='Nelder-Mead', options={'maxiter': 300})
tf, tsa, tsr = np.exp(res.x)
print(f'timing fit: fast release {tf*1e3:.1f} ms, slow charge {tsa*1e3:.0f} ms, slow release {tsr*1e3:.0f} ms; rms err',
      {D: round(float(np.sqrt(np.mean((sim(D, res.x) - meas[D]) ** 2))), 2) for D in meas})
np.save(S + '/comp_timing.npy', np.exp(res.x))
off = lambda c: [b for a, b, cc in segs if cc.startswith(c)][0]
for c in ('B loud hold 0.1', 'B loud hold 2.0'):
    i0 = int((off(c) - b0) * 1000); p = sim(36, res.x)
    print(c, 'after end (ms 0,10,50,100,250,500,1000) measured/model:', ' '.join(f'{meas[36][i0+t]:+.1f}/{p[i0+t]:+.1f}' for t in (0, 10, 50, 100, 250, 500, 1000)))
