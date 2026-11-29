"""Overlay the shaper's target curves (BR/PI/WH/VO) as tonal balance, computed like the engine does:
same noise generators, 70 Hz 24 dB/oct analysis high-pass, octave band-pass pairs (Q 1.41) at the 8 shaper bands.
Smooth lines: third-octave curves of the same signals (VO = pink + measured vocal-target curve)."""
import numpy as np, sys
from scipy.signal import lfilter, welch
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
sr = 48000; n = sr * 20; rng = np.random.default_rng(1)
def biq_hp(f, q=.707):
    w = 2*np.pi*f/sr; c, a = np.cos(w), np.sin(w)/(2*q); return [(1+c)/2, -(1+c), (1+c)/2], [1+a, -2*c, 1-a]
def biq_bp(f, q):
    w = 2*np.pi*f/sr; c, a = np.cos(w), np.sin(w)/(2*q); return [a, 0, -a], [1+a, -2*c, 1-a]
def hp70(x):
    b, a = biq_hp(70); return lfilter(b, a, lfilter(b, a, x))
w = rng.uniform(-1, 1, n)
white = w
pink = lfilter([0.049922035, -0.095993537, 0.050612699, -0.004408786], [1, -2.494956002, 2.017265875, -0.522189400], w)  # -3 dB/oct
brown = lfilter([.05], [1, -.998], w)
SB = np.array([125, 250, 500, 1000, 2000, 4000, 8000, 12000])
VO = dict(zip(SB, [-4.8, -0.9, 3.1, 2.7, 1.5, -0.4, -2.9, -4.8]))
def shares(x):
    x = hp70(x); e = []
    for f in SB:
        b, a = biq_bp(f, 1.41); y = lfilter(b, a, lfilter(b, a, x)); e.append(np.mean(y[sr:] ** 2))
    e = np.array(e); return 10 * np.log10(e / e.sum())
ref = {'BR': shares(brown), 'PI': shares(pink), 'WH': shares(white)}
vo = ref['PI'] + np.array([VO[f] for f in SB]); vo -= 10 * np.log10(np.sum(10 ** (vo / 10))); ref['VO'] = vo
# smooth third-octave versions
fc = 1000 * 2 ** (np.arange(-17, 14) / 3); fc = fc[(fc >= 25) & (fc <= 16000)]
def third(x):
    f, P = welch(hp70(x)[sr:], sr, nperseg=16384)
    return 10 * np.log10(np.array([P[(f >= c / 2**(1/6)) & (f < c * 2**(1/6))].sum() for c in fc]) + 1e-30)
sm = {'BR': third(brown), 'PI': third(pink), 'WH': third(white)}
vt = np.load(sys.argv[1]); sm['VO'] = sm['PI'] + np.interp(np.log(fc), np.log(vt['fc']), vt['target'])
voc = np.fromfile(sys.argv[2], '<f4').astype(float); sm['vocal'] = third(voc)
# normalise every curve to 0 dB at 1 kHz
i1 = np.argmin(abs(fc - 1000)); k1 = list(SB).index(1000)
for k in sm: sm[k] = sm[k] - sm[k][i1]
for k in ref: ref[k] = ref[k] - ref[k][k1]
print('shaper band targets (dB rel. 1 kHz):'); print('     ' + ''.join(f'{f:>7}' for f in SB))
for k in ref: print(f'  {k} ' + ''.join(f'{v:+7.1f}' for v in ref[k]))

bg, ink, dim, grid = '#191919', '#efefef', '#9c9c9c', '#333333'
col = {'BR': '#a8774f', 'PI': '#ff8fb3', 'WH': '#f4f4f6', 'VO': '#9887ef'}
name = {'BR': 'BR brown', 'PI': 'PI pink', 'WH': 'WH white', 'VO': 'VO vocal'}
mk = {'BR': 's', 'PI': 'o', 'WH': '^', 'VO': 'D'}
plt.rcParams.update({'font.family': 'DejaVu Sans', 'font.size': 11})
fig, ax = plt.subplots(figsize=(11, 6), dpi=150); fig.patch.set_facecolor(bg); ax.set_facecolor(bg)
ax.axvspan(20, 60, color='#262626', zorder=0); ax.text(23, 11, 'no target\nbelow 60 Hz', color=dim, fontsize=9, va='top')
ax.semilogx(fc, sm['vocal'], color=dim, lw=1.6, ls='--', label='your raw vocal (average)', zorder=2)
for k in ('BR', 'PI', 'WH', 'VO'):
    ax.semilogx(fc, sm[k], color=col[k], lw=2, zorder=3)
    ax.semilogx(SB, ref[k], color=col[k], lw=0, marker=mk[k], ms=8, markeredgecolor=bg, markeredgewidth=2, label=name[k], zorder=4)
    ax.annotate(name[k], (fc[-1], sm[k][-1]), xytext=(8, 0), textcoords='offset points', color=ink, fontsize=10, va='center')
ax.annotate('raw vocal', (fc[-1], sm['vocal'][-1]), xytext=(8, 0), textcoords='offset points', color=dim, fontsize=10, va='center')
ax.axhline(0, color=dim, lw=0.8)
ax.set_xlim(20, 30000); ax.set_ylim(-40, 14)
ax.set_xticks([31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000]); ax.set_xticklabels(['31', '63', '125', '250', '500', '1k', '2k', '4k', '8k', '16k']); ax.minorticks_off()
for s in ax.spines.values(): s.set_visible(False)
ax.grid(True, color=grid, lw=0.8); ax.tick_params(colors=dim)
ax.set_xlabel('Frequency (Hz)', color=dim); ax.set_ylabel('Level per third-octave, rel. 1 kHz (dB)', color=dim)
ax.set_title('SHAPE targets: tonal balance each one pushes toward', color=ink, loc='left', fontsize=13, pad=24)
ax.text(0, 1.015, 'Lines: full curve · markers: the 8 band values the shaper uses · all at 0 dB at 1 kHz', transform=ax.transAxes, color=dim, fontsize=9.5)
leg = ax.legend(loc='lower left', frameon=False, ncol=5, fontsize=9.5)
for t in leg.get_texts(): t.set_color(ink)
fig.tight_layout(); fig.savefig(sys.argv[3], facecolor=bg)
