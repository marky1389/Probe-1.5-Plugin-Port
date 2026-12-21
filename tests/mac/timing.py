"""Compare actual plug-in renders, using Init and no external audio input."""
from hosts import render,peak
import math
def events(fmt, values):
    lo={61:1,64:1,66:1,69:-20,70:-20}
    hi={60:4,61:999,62:100,63:100,64:999,65:1,66:500,67:100,68:2,69:20,70:20}
    def native(i,v):
        low=lo.get(i,0)
        return v if fmt.startswith("clap") else (v-low)/(hi[i]-low)
    return "".join(f"param {i} {native(i,v)}\n" for i,v in values.items())
def first(dry,wet):
    a,b=memoryview(dry).cast("f"),memoryview(wet).cast("f")
    return next((i//2 for i,(x,y) in enumerate(zip(a,b)) if x!=y),-1)
def tone(fmt,fx,n,bpm=120,fs=48000):
    seq=f"play {bpm} 0\n"+events(fmt,fx)+"render 20\nmidi 90 3c 60\nrender 185\nmidi 80 3c 00\nrender 425\n"
    return render(fmt,seq,fs,n)
for fs in (44100,48000):
    for n in (32,64,127,128,256,512):
        for typ in (1,2,3,4):
            params={60:typ,61:250,62:65,63:0}
            x,y=(tone(fmt,params,n,fs=fs) for fmt in ("clap","vst2"))
            assert x==y and 0.1 < peak(x) <= 1
            dry=tone("clap",{},n,fs=fs)
            start=next(i//2 for i,v in enumerate(memoryview(dry).cast("f")) if v)
            delta=first(dry,x)-start
            expected=fs*(.250 if typ<=2 else .025)*(n-1)/n
            assert abs(delta-expected)<=1
            print(f"VST2=CLAP {fs} Hz block {n:3d} type {typ}, TIME 250, first wet difference after onset {delta} samples, {delta*1000/fs:.6f} ms, within one sample of fractional tap {abs(delta-expected)<=1}")
for typ in (1,2,3,4):
    for mod in (0,80):
        params={60:typ,61:250,62:55,63:mod,64:360}
        variants=[tone(fmt,params,256,bpm=bpm) for bpm in (60,120,180) for fmt in ("clap","vst2")]
        assert len(set(variants))==1
        print(f"Mode {typ} mod {mod} at FREQ 360: VST2 and CLAP at transport 60/120/180 BPM identical={len(set(variants))==1}")
for a in (0,64,128,255):
    base="param 69 20\nparam 70 20\nmidi 90 3c 60\nrender 5\n"
    x=render("clap",base+"render 11\n")
    y=render("clap",base+f"param 68 1 {a}\nrender 11\n")
    assert first(x,y)==256
    print("CLAP distortion enable requested frame",a,"first changed frame",first(x,y)-256)
# Compare small selections of valid combos as audio, including extremes and feedback.
for sr in (44100,48000,96000,192000):
    def stress(fmt):
        script="play 123 0\n"
        for d in range(5):
            for r in range(2):
                for s in range(3):
                    p={60:d,61:999,62:100,63:100,64:999,65:r,66:500,67:100,68:s,69:20,70:-20}
                    script+=events(fmt,p)+"midi 90 3c 7f\nrender 140\nmidi 80 3c 00\nrender 160\n"
                    script+=events(fmt,{61:1,64:1,66:1,69:-20,70:20})+"render 60\n"
        return render(fmt,script,sr,127)
    x,y=stress("vst2"),stress("clap")
    print("Stress all 30 type combinations at",sr,"VST2=CLAP",x==y,"peak",peak(x),"frames",len(x)//8)
    assert x==y and 0.1 < peak(x) <= 1
