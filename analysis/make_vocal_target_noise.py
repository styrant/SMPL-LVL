"""Pink noise for capturing 'vocal target' curves from smart-EQ plugins.
60 s, 48 kHz, 24-bit mono, -18 dBFS RMS, exact -3 dB/octave (20 Hz - 20 kHz), 50 ms fades.
A single click at 1.000 s (on 0.5 s of silence) for alignment; noise starts at 2.0 s.
usage: python3 make_vocal_target_noise.py out.wav"""
import numpy as np, soundfile as sf, sys
SR, DUR = 48000, 58.0
rng = np.random.default_rng(2026)
n = int(SR * DUR)
X = np.fft.rfft(rng.standard_normal(n)); f = np.fft.rfftfreq(n, 1 / SR); f[0] = f[1]
X /= np.sqrt(f); X[(f < 20) | (f > 20000)] = 0
p = np.fft.irfft(X, n); p /= np.sqrt(np.mean(p ** 2)); p *= 10 ** (-18 / 20)
k = int(.05 * SR); w = np.linspace(0, 1, k); p[:k] *= w; p[-k:] *= w[::-1]
lead = np.zeros(2 * SR); lead[SR] = 0.5
y = np.concatenate([lead, p])
sf.write(sys.argv[1], y, SR, subtype='PCM_24')
print(sys.argv[1], f'{len(y)/SR:.1f} s, peak {20*np.log10(np.abs(y).max()):.1f} dBFS')
