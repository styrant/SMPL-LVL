import soundfile as sf,numpy as np,csv,sys
U='/root/.claude/uploads/fc450150-d2f2-5b7f-b13e-2bdc4253ece5/'
S=sys.argv[1]
x,sr=sf.read(S+'/full.wav')
segs=[(float(a),float(b),c,d) for a,b,c,d in list(csv.reader(open(S+'/full_map.csv')))[1:]]
R={p:sf.read(U+f)[0].mean(1)[:len(x)] for p,f in [('0','86865817-0_percent_consolidated_compressed.flac'),('50','80b99cde-50_percent_consolidated_compressed.flac'),('100','2c520600-100_per_consolidated_compressed.flac')]}
rms=lambda s:10*np.log10(np.mean(s**2)+1e-20)
def win(s,a,b):return s[int(a*sr):int(b*sr)]
print('0% null: residual vs input',round(rms(R['0']-x)-rms(x),1),'dB')
print('\n-- A/B static curve (last 1 s of each step) --')
for a,b,c,d in segs:
    if c.startswith(('A','B','E')):
        i=rms(win(x,b-1,b));print(f'{c[:12]:12s} in {i:6.1f}',*(f'{p}%: out {rms(win(R[p],b-1,b)):6.1f} g {rms(win(R[p],b-1,b))-i:+5.1f}' for p in ['50','100']))
print('\n-- C step response, gain(t) at 100% (50ms env) --')
W=int(.05*sr)
def gtrace(p,a,b):
    xs,ys=win(x,a,b),win(R[p],a,b);m=len(xs)//W
    return 10*np.log10(np.mean(ys[:m*W].reshape(m,W)**2,1)/np.mean(xs[:m*W].reshape(m,W)**2,1))
for a,b,c,d in segs:
    if c.startswith('C') and 'base' not in c:
        g=gtrace('100',a-1,b+3);print(f'{c:20s}@{d}:',' '.join(f'{v:+.1f}' for v in g[::2]))
print('\n-- D spectral (gain over last 3 s) --')
for a,b,c,d in segs:
    if c.startswith('D'):
        print(f'{c:28s}',*(f'{p}%:{rms(win(R[p],b-3,b))-rms(win(x,b-3,b)):+5.1f}' for p in ['0','50','100']))
