import numpy as np, wave, sys
D=sys.argv[-3]; MG=float(sys.argv[-2]); VG=float(sys.argv[-1]); sr=48000
def rd(n):
    w=wave.open(f"{D}/{n}.wav"); return np.frombuffer(w.readframes(w.getnframes()),np.int16).reshape(-1,2).astype(np.float64)/32768
mix=rd('mix'); voice=np.zeros_like(mix)
for n in ['B03_01','B04_01','B04_02','voice']:
    v=rd(n); m=mix.mean(1); vm=v.mean(1); k=4
    c=np.fft.irfft(np.fft.rfft(m[::k],len(m)//k+len(vm)//k+2)*np.conj(np.fft.rfft(vm[::k],len(m)//k+len(vm)//k+2)))
    o0=int(np.argmax(c[:len(m)//k]))*k
    best=None
    for o in range(o0-k,o0+k+1):
        seg=mix[o:o+len(v)]; vv=v[:len(seg)]
        g=(seg*vv).sum()/(vv*vv).sum(); e=((seg-g*vv)**2).sum()
        if best is None or e<best[0]: best=(e,o,g)
    e,o,g=best; L=min(len(v),len(mix)-o); voice[o:o+L]+=g*v[:L]
    print("SEG",n,"t",round(o/sr,3),"g",round(g,3))
music=mix-voice
def db(x): return 20*np.log10(np.sqrt(np.mean(x**2))+1e-12)
print("LEVELS mix",round(db(mix),1),"voice",round(db(voice),1),"music",round(db(music),1))
out=music*MG+voice*VG
pk=np.abs(out).max(); lim=10**(-5.5/20)
if pk>lim:
    # soft limit only the peaks above -3 dBFS
    t=10**(-8/20); a=np.abs(out); over=a>t
    out[over]=np.sign(out[over])*(t+(lim-t)*np.tanh((a[over]-t)/(lim-t)))
print("OUT peak dB",round(20*np.log10(np.abs(out).max()),2),"rms",round(db(out),1),"music",round(db(music*MG),1),"voice",round(db(voice*VG),1))
pcm=(np.clip(out,-1,1)*32767).astype('<i2').tobytes()
open(f"{D}/dialog_v19.pcm","wb").write(pcm)
w=wave.open(f"{D}/Story45_runtime_v19.wav","wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(sr); w.writeframes(pcm); w.close()
print("BYTES",len(pcm))
