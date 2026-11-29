"""Generate SMPL-LVL reference test signal (48 kHz, 24-bit, mono).
All levels are RMS dBFS. A segment map is written alongside as CSV."""
import numpy as np, soundfile as sf, sys
SR = 48000; rng = np.random.default_rng(1)
def shaped(n, slope_db_oct):           # noise with spectral slope (0 white, -3 pink, -6 brown)
    X = np.fft.rfft(rng.standard_normal(n)); f = np.fft.rfftfreq(n, 1/SR); f[0] = f[1]
    X *= (f/1000.0)**(slope_db_oct/6.02); X[f < 20] = 0
    y = np.fft.irfft(X, n); return y/np.sqrt(np.mean(y**2))
def tone(n, hz): t=np.arange(n)/SR; return np.sqrt(2)*np.sin(2*np.pi*hz*t)
L = lambda db: 10**(db/20)
segs = []; out = []; t = 0.0
def add(name, sig, db, dur, fade=0.005):
    global t
    n = int(dur*SR); y = sig(n)*L(db) if db is not None else np.zeros(n)
    k = int(fade*SR)
    if k and db is not None: w=np.linspace(0,1,k); y[:k]*=w; y[-k:]*=w[::-1]
    out.append(y); segs.append((round(t,3), round(t+dur,3), name, '' if db is None else db)); t += dur
pink = lambda n: shaped(n,-3)
PART = int(sys.argv[2]) if len(sys.argv)>2 else 0   # 0 = all, 1/2/3 = upload-sized parts
def sync():
    add('silence', None, None, 1.0)
    out.append(np.r_[0.5, np.zeros(int(.5*SR)-1)]); segs.append((round(t,3),round(t+.5,3),'sync impulse -6 dBFS peak',''))
    globals()['t'] += .5; add('silence', None, None, 1.5)
sync()
if PART in (0,1):
 # A. static curve: pink staircase up, 3 s per step (fades 0 so steps are true steps)
 for db in range(-60, -14, 3): add('A stair up pink', pink, db, 3.0, fade=0)
 # B. staircase down, 6 dB steps (hysteresis / release)
 for db in range(-15, -61, -5): add('B stair down pink', pink, db, 3.0, fade=0)
 add('silence', None, None, 3.0)
if PART in (0,2):
 if PART==2: sync()
 # C. attack/release: steps around two base levels
 for base in (-36, -27):
     add('C base', pink, base, 6, fade=0)
     add('C jump +12', pink, base+12, 5, fade=0); add('C base', pink, base, 6, fade=0)
     add('C jump -12', pink, base-12, 5, fade=0); add('C base', pink, base, 6, fade=0)
     add('C burst +12 0.25s', pink, base+12, .25, fade=0); add('C base', pink, base, 4, fade=0)
     add('C burst +12 1s', pink, base+12, 1, fade=0); add('C base', pink, base, 4, fade=0)
     add('C dropout -12 0.5s', pink, base-12, .5, fade=0); add('C base', pink, base, 4, fade=0)
 add('silence', None, None, 3.0)
if PART in (0,3):
 if PART==3: sync()
 # D. spectral weighting: same RMS (-24), different spectra, pink between each
 specs = [('white (bright)', lambda n: shaped(n,0)), ('brown (dark)', lambda n: shaped(n,-6)),
         ('sine 100 Hz', lambda n: tone(n,100)),
          ('sine 1 kHz', lambda n: tone(n,1000)), ('sine 5 kHz', lambda n: tone(n,5000)),
          ('noise -9dB/oct (dark)', lambda n: shaped(n,-9))]
 for name, f in specs:
     add('D ref pink', pink, -24, 4); add('D '+name, f, -24, 5)
 add('D ref pink', pink, -24, 4)
 # E. gate: silence, very low noise, silence
 add('silence', None, None, 3); add('E low pink', pink, -70, 4); add('silence', None, None, 3)
y = np.concatenate(out)
assert np.max(np.abs(y)) < 1.0, np.max(np.abs(y))
dst = sys.argv[1] if len(sys.argv)>1 else 'smpl_lvl_test.wav'
sf.write(dst, y, SR, subtype='PCM_24')
with open(dst.replace('.wav','_map.csv'),'w') as fh:
    fh.write('start_s,end_s,segment,rms_dbfs\n'); [fh.write(f'{a},{b},{c},{d}\n') for a,b,c,d in segs]
print(dst, round(len(y)/SR,1),'s peak', round(20*np.log10(np.max(np.abs(y))),1),'dBFS')
