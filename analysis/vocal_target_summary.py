"""Combine vocal-target curves: median within each plugin, then median across plugins. Plots + band table."""
import numpy as np, sys
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
d = np.load(sys.argv[1], allow_pickle=True); fc, names, C = d['fc'], list(d['names']), d['curves']
fam = lambda n: n.split()[0]
fams = list(dict.fromkeys(fam(n) for n in names))
F = np.array([np.median(C[[i for i, n in enumerate(names) if fam(n) == f]], 0) for f in fams])
target = np.median(F, 0)                       # with 4 plugins = mean of the middle two
plain = np.median(C, 0)
np.savez(sys.argv[2] + '.npz', fc=fc, target=target, families=F, fams=fams)
# our shaper bands: octave averages of the third-octave target (in power)
SB = [125, 250, 500, 1000, 2000, 4000, 8000, 12000]
tb = [10 * np.log10(np.mean(10 ** (target[(fc >= b / 2 ** .5) & (fc < b * 2 ** .5)] / 10))) for b in SB]
print('plugin-weighted target per shaper band (dB rel. pink):', ' '.join(f'{b}:{v:+.1f}' for b, v in zip(SB, tb)))
print('per-plugin medians at shaper bands:')
for f, c in zip(fams, F):
    print(f'  {f:10s}', ' '.join(f'{10*np.log10(np.mean(10**(c[(fc>=b/2**.5)&(fc<b*2**.5)]/10))):+5.1f}' for b in SB))
print('plain median of all 13:', ' '.join(f'{10*np.log10(np.mean(10**(plain[(fc>=b/2**.5)&(fc<b*2**.5)]/10))):+5.1f}' for b in SB))

bg, ink, dim, grid = '#191919', '#efefef', '#9c9c9c', '#333333'
cols = ['#338ced', '#e76624', '#00a888', '#d28e05']
plt.rcParams.update({'font.family': 'DejaVu Sans', 'font.size': 11})
fig, ax = plt.subplots(figsize=(11, 5.6), dpi=150); fig.patch.set_facecolor(bg); ax.set_facecolor(bg)
for c in C: ax.semilogx(fc, c, color=dim, lw=0.8, alpha=0.35)
for f, c, col in zip(fams, F, cols):
    ax.semilogx(fc, c, color=col, lw=2, label=f)
    ax.annotate(f, (fc[-1], c[-1]), xytext=(6, 0), textcoords='offset points', color=ink, fontsize=10, va='center')
ax.semilogx(fc, target, color=ink, lw=3.2, label='VOCAL target (median across plugins)')
ax.annotate('VOCAL target', (fc[-1], target[-1]), xytext=(6, -12), textcoords='offset points', color=ink, fontsize=10, fontweight='bold', va='center')
ax.axhline(0, color=dim, lw=1)
ax.set_xlim(25, 30000); ax.set_ylim(-18, 12)
ax.set_xticks([31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000]); ax.set_xticklabels(['31', '63', '125', '250', '500', '1k', '2k', '4k', '8k', '16k'])
ax.minorticks_off()
for s in ax.spines.values(): s.set_visible(False)
ax.grid(True, color=grid, lw=0.8); ax.tick_params(colors=dim)
ax.set_xlabel('Frequency (Hz)', color=dim); ax.set_ylabel('Change applied to pink noise (dB, level-matched)', color=dim)
ax.set_title('Smart-EQ vocal targets: change each applies to pink noise', color=ink, loc='left', fontsize=13, pad=24)
ax.text(0, 1.015, 'Thin grey: all 13 renders · coloured: median per plugin · white: median across plugins', transform=ax.transAxes, color=dim, fontsize=9.5)
leg = ax.legend(loc='lower center', frameon=False, ncol=5, fontsize=9.5)
for t in leg.get_texts(): t.set_color(ink)
fig.tight_layout(); fig.savefig(sys.argv[2] + '.png', facecolor=bg)
