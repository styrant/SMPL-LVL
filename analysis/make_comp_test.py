"""Generate test signals for measuring a one-knob (opto-style) compressor.

Writes (48 kHz, 24-bit):
  comp_test.wav         mono, ~3.5 min  - static curve, timing, detector, colour
  comp_test_stereo.wav  stereo, ~25 s   - stereo link behaviour
plus a *_map.csv segment map for each. All levels are RMS dBFS.
usage: python3 make_comp_test.py [out_dir]
"""
import numpy as np, soundfile as sf, sys, os

SR = 48000
rng = np.random.default_rng(7)
L = lambda db: 10 ** (db / 20)
t_of = lambda n: np.arange(n) / SR


def pink(n):
    X = np.fft.rfft(rng.standard_normal(n)); f = np.fft.rfftfreq(n, 1 / SR); f[0] = f[1]
    X /= np.sqrt(f); X[f < 20] = 0
    y = np.fft.irfft(X, n); return y / np.sqrt(np.mean(y ** 2))

def sine(hz):
    return lambda n: np.sqrt(2) * np.sin(2 * np.pi * hz * t_of(n))

def square(hz):
    return lambda n: np.sign(np.sin(2 * np.pi * hz * t_of(n)) + 1e-12)

def pulses(n):   # 2 ms 1 kHz bursts every 50 ms -> high crest factor (~ +17 dB)
    y = np.sqrt(2) * np.sin(2 * np.pi * 1000 * t_of(n)) * ((np.arange(n) % int(.05 * SR)) < int(.002 * SR))
    return y / np.sqrt(np.mean(y ** 2))


class Track:
    def __init__(self, ch=1):
        self.ch, self.out, self.segs, self.t = ch, [], [], 0.0

    def add(self, name, sig, db, dur, fade=0.002, right=None, rdb=None):
        n = int(round(dur * SR))
        def make(s, d):
            if d is None or s is None: return np.zeros(n)
            y = s(n) * L(d); k = int(fade * SR)
            if k: w = np.linspace(0, 1, k); y[:k] *= w; y[-k:] *= w[::-1]
            return y
        a = make(sig, db)
        if self.ch == 2:
            b = make(right if right is not None else sig, rdb if right is not None or rdb is not None else db)
            a = np.stack([a, b], 1)
        self.out.append(a)
        self.segs.append((round(self.t, 4), round(self.t + dur, 4), name, '' if db is None else db))
        self.t += dur

    def sync(self):
        self.add('silence', None, None, 1.0)
        n = int(.5 * SR); y = np.zeros((n, self.ch) if self.ch == 2 else n); y[0] = 0.5
        self.out.append(y); self.segs.append((round(self.t, 4), round(self.t + .5, 4), 'sync impulse -6 dBFS peak', '')); self.t += .5
        self.add('silence', None, None, 1.5)

    def write(self, path):
        y = np.concatenate(self.out)
        assert np.max(np.abs(y)) < 0.99, np.max(np.abs(y))
        sf.write(path, y, SR, subtype='PCM_24')
        with open(path.replace('.wav', '_map.csv'), 'w') as fh:
            fh.write('start_s,end_s,segment,rms_dbfs\n')
            for a, b, c, d in self.segs: fh.write(f'{a},{b},{c},{d}\n')
        print(path, f'{len(y) / SR:.1f} s', f'peak {20 * np.log10(np.max(np.abs(y))):.1f} dBFS')


out_dir = sys.argv[1] if len(sys.argv) > 1 else '.'
BASE = -40          # quiet level, assumed below threshold
LOUD = -10          # loud level for timing tests (1 kHz sine, peak -7 dBFS)

m = Track(1)
m.sync()
# A. static curve: 1 kHz sine staircase, 2 dB steps, 1.5 s each (sine = known crest factor)
for db in range(-50, -3, 2): m.add('A sine stair', sine(1000), db, 1.5, fade=0)
m.add('silence', None, None, 2)
# A2. same with pink noise (crest ~ +12 dB) to compare peak vs RMS sensing across the curve
for db in range(-50, -13, 3): m.add('A2 pink stair', pink, db, 1.5, fade=0)
m.add('silence', None, None, 2)
# B. attack / release vs. how long it was compressing (opto-style program dependence)
for hold in (0.02, 0.1, 0.5, 2.0, 6.0):
    m.add('B base', sine(1000), BASE, 3, fade=0)
    m.add(f'B loud hold {hold}s', sine(1000), LOUD, hold, fade=0)
    m.add('B release', sine(1000), BASE, 6, fade=0)
# B2. step sizes: base -> +10 / +20 / +30 dB for 2 s
for jump in (10, 20, 30):
    m.add('B2 base', sine(1000), -40, 3, fade=0)
    m.add(f'B2 jump +{jump}', sine(1000), -40 + jump, 2, fade=0)
m.add('B2 base', sine(1000), -40, 4, fade=0)
# C. peak vs RMS: same RMS (-20), different crest factors
for name, f in (('square 1k (crest 0 dB)', square(1000)), ('sine 1k (crest 3 dB)', sine(1000)),
                ('pink (crest ~12 dB)', pink), ('pulse train (crest ~17 dB)', pulses)):
    m.add('C gap', sine(1000), BASE, 3, fade=0); m.add('C ' + name, f, -20, 4, fade=0)
# D. detector frequency weighting: loud sines at different frequencies
for hz in (50, 100, 200, 1000, 5000, 10000):
    m.add('D gap', sine(1000), BASE, 3, fade=0); m.add(f'D sine {hz} Hz', sine(hz), -14, 4, fade=0)
# E. colour / distortion under gain reduction (low freq shows ripple from fast release)
for hz in (60, 1000):
    for db in (-30, -14, -6):
        m.add('E gap', sine(1000), BASE, 2, fade=0); m.add(f'E thd {hz} Hz', sine(hz), db, 3, fade=0)
m.add('silence', None, None, 3)
m.write(os.path.join(out_dir, 'comp_test.wav'))

# Stereo link: loud on one side only, quiet on the other
s = Track(2)
s.sync()
s.add('S both quiet', sine(1000), BASE, 3, fade=0)
s.add('S L loud / R quiet', sine(1000), LOUD, 5, fade=0, right=sine(500), rdb=BASE)
s.add('S both quiet', sine(1000), BASE, 3, fade=0)
s.add('S L quiet / R loud', sine(1000), BASE, 5, fade=0, right=sine(500), rdb=LOUD)
s.add('S both quiet', sine(1000), BASE, 3, fade=0)
s.add('S both loud', sine(1000), LOUD, 5, fade=0)
s.add('silence', None, None, 2)
s.write(os.path.join(out_dir, 'comp_test_stereo.wav'))
