"""Measure compressor renders of comp_test.wav. usage: analyze_comp.py test.wav map.csv name=render.flac ..."""
import soundfile as sf, numpy as np, csv, sys
x, sr = sf.read(sys.argv[1]); segs = [(float(a), float(b), c) for a, b, c, _ in list(csv.reader(open(sys.argv[2])))[1:]]
R = {}
for arg in sys.argv[3:]:
    k, f = arg.split('=', 1); d, _ = sf.read(f); R[k] = (d.mean(1) if d.ndim > 1 else d)[:len(x)]
K = list(R)
rms = lambda s: 10 * np.log10(np.mean(s ** 2) + 1e-20)
w = lambda s, a, b: s[int(a * sr):int(b * sr)]
def gain(k, a, b): return rms(w(R[k], a, b)) - rms(w(x, a, b))
print('settings:', K)
print('\n-- click (1 sample, no compression possible): gain = makeup')
print('  ', *[f'{k}: {20*np.log10(abs(R[k][48000])/0.5):+.1f}' for k in K])
for sec in ('A sine', 'A2 pink'):
    print(f'\n-- {sec} static curve: gain (last 0.5 s of each step)')
    for a, b, c in segs:
        if c.startswith(sec): print(f'  in {rms(w(x,b-.5,b)):6.1f}', *[f'{gain(k,b-.5,b):+6.1f}' for k in K])
print('\n-- C peak vs RMS (all at -20 dB RMS)')
for a, b, c in segs:
    if c.startswith('C ') and 'gap' not in c: print(f'  {c:32s}', *[f'{gain(k,b-2,b):+6.1f}' for k in K])
print('\n-- D detector frequency (-14 dB RMS)')
for a, b, c in segs:
    if c.startswith('D ') and 'gap' not in c: print(f'  {c:20s}', *[f'{gain(k,b-2,b):+6.1f}' for k in K])
print('\n-- E distortion: THD of output (harmonics 2-10 rel. fundamental)')
for a, b, c in segs:
    if c.startswith('E thd'):
        hz = float(c.split()[2]); lv = rms(w(x, b - 2, b)); out = []
        for k in K:
            y = w(R[k], b - 2, b) * np.hanning(int(2 * sr)); Y = np.abs(np.fft.rfft(y)); f = np.fft.rfftfreq(len(y), 1 / sr)
            amp = lambda h: Y[np.abs(f - h) < 3].max()
            out.append(10 * np.log10(sum(amp(hz * n) ** 2 for n in range(2, 11)) / amp(hz) ** 2))
        print(f'  {c:14s} in {lv:5.1f}', *[f'{v:6.1f}' for v in out])
# timing: gain trace in 1 ms windows
W = int(.001 * sr)
def trace(k, a, b):
    xs, ys = w(x, a, b), w(R[k], a, b); m = len(xs) // W
    return 10 * np.log10(np.mean(ys[:m*W].reshape(m, W) ** 2, 1) / np.mean(xs[:m*W].reshape(m, W) ** 2, 1))
print('\n-- B attack/release, setting', K[-1], '(gain dB at ms after loud onset / after loud end)')
for a, b, c in segs:
    if c.startswith('B loud'):
        on = trace(K[-1], a - .01, b); off = trace(K[-1], b, b + 6)
        base = trace(K[-1], a - 1, a).mean()
        print(f'  {c:18s} base {base:+5.1f} | onset', ' '.join(f'{on[10+i]:+5.1f}' for i in (0, 1, 2, 5, 10, 20) if 10 + i < len(on)),
              '| after end @0,10,50,100,250,500,1000,2000,4000ms', ' '.join(f'{off[i]:+5.1f}' for i in (0, 10, 50, 100, 250, 500, 1000, 2000, 4000)))
print('\n-- B2 attack vs step size, setting', K[-1], '(gain at 0,1,2,5,10,20,50,200 ms)')
for a, b, c in segs:
    if c.startswith('B2 jump'):
        on = trace(K[-1], a, b); print(f'  {c:12s}', ' '.join(f'{on[i]:+5.1f}' for i in (0, 1, 2, 5, 10, 20, 50, 200, 1500)))
