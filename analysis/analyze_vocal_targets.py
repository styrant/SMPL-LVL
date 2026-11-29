"""Measure vocal-target curves from smart-EQ renders of vocal_target_pink.wav.
usage: analyze_vocal_targets.py ref.wav out_prefix name=file.flac ...
Writes <out_prefix>.npz with third-octave curves (dB, out/in, level-normalised) and prints a summary."""
import numpy as np, soundfile as sf, sys
from scipy.signal import welch, resample_poly
ref, sr = sf.read(sys.argv[1]); out = sys.argv[2]
fc = 1000 * 2 ** (np.arange(-17, 14) / 3)          # third-octave centres, ~20 Hz .. 20 kHz
fc = fc[(fc >= 25) & (fc <= 16000)]
def bands(f, P):
    return np.array([P[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].mean() for c in fc])
def spec(x):
    f, P = welch(x, sr, nperseg=16384, noverlap=8192, window='hann'); return f, P
names, curves, varis, info = [], [], [], []
seg = slice(int(20 * sr), int(58 * sr))           # skip learning; noise runs 2..60 s
f, Pr = spec(ref[seg])
for arg in sys.argv[3:]:
    k, fn = arg.split('=', 1); d, s2 = sf.read(fn)
    m = d.mean(1) if d.ndim > 1 else d
    if s2 != sr: m = resample_poly(m, sr, s2)
    # align on the click at 1.000 s
    i0 = int(np.argmax(np.abs(m[:int(1.5 * sr)]))); lag = i0 - sr
    m = m[lag:] if lag >= 0 else np.concatenate([np.zeros(-lag), m])
    m = np.pad(m, (0, max(0, len(ref) - len(m))))[:len(ref)]
    _, Po = spec(m[seg])
    c = 10 * np.log10(bands(f, Po) / bands(f, Pr))
    ref_mask = (fc >= 100) & (fc <= 10000)
    gain = c[ref_mask].mean(); c = c - gain           # level-normalised: average 100 Hz-10 kHz = 0 dB
    # time variation: curve in 4 s windows (dynamic plugins)
    w = []
    for t0 in range(20, 54, 4):
        s_ = slice(int(t0 * sr), int((t0 + 4) * sr)); _, a = spec(ref[s_]); _, b = spec(m[s_])
        cc = 10 * np.log10(bands(f, b) / bands(f, a)); w.append(cc - cc[ref_mask].mean())
    v = np.std(w, 0)[ref_mask].mean()
    names.append(k); curves.append(c); varis.append(v)
    info.append(f'{k:22s} sr {s2} lag {lag:+5d} smp  level change {gain:+5.1f} dB  time variation {v:.2f} dB')
C = np.array(curves); med = np.median(C, 0)
np.savez(out + '.npz', fc=fc, names=names, curves=C, median=med, var=np.array(varis))
print('\n'.join(info))
print('\nthird-octave curves (dB, normalised), selected bands:')
sel = [i for i, c in enumerate(fc) if min(abs(np.log2(c / t)) for t in (63, 125, 250, 500, 1000, 2000, 3150, 5000, 8000, 12500)) < .1]
print(f'{"":22s}' + ''.join(f'{fc[i]:>7.0f}' for i in sel))
for n, c in zip(names, C): print(f'{n:22s}' + ''.join(f'{c[i]:+7.1f}' for i in sel))
print(f'{"MEDIAN":22s}' + ''.join(f'{med[i]:+7.1f}' for i in sel))
print(f'{"spread (IQR)":22s}' + ''.join(f'{np.subtract(*np.percentile(C[:, i], [75, 25])):7.1f}' for i in sel))
