"""Use fresh instances and fixed sample positions. Print numerical deltas and compare reruns."""
from hosts import render,peak
import math
for sr in (44100,48000,96000,192000):
    ms=(16384-0.25)*1000/sr
    for case in ("Init", "ElecPiano 3", "no delay/reverb", "no pitch bend"):
        program="" if case=="Init" else "program 31\n"
        if case=="no delay/reverb": program+="param 60 0\nparam 65 0\n"
        bend="" if case=="no pitch bend" else "midi e0 50 43\n"
        script=program+f"render {ms}\nmidi 90 3c 6f\nrender {ms}\n{bend}render {ms}\nmidi 80 3c 00\nrender {ms}\n"
        base=render("vst2",script,sr,256)
        assert base==render("vst2",script,sr,256)
        for size in (32,512,4096):
            other=render("vst2",script,sr,size)
            assert len(base)==len(other)==65536*8
            diff=[abs(x-y) for x,y in zip(memoryview(base).cast("f"),memoryview(other).cast("f"))]
            print(sr,case,256,"vs",size,"first changed frame",next((i//2 for i,v in enumerate(diff) if v),"-"),"max",format(max(diff),".8g"),"rms",format(math.sqrt(sum(d*d for d in diff)/len(diff)),".8g"))
for sr in (44100,48000):
    changes=[]
    ms=(16384-0.25)*1000/sr
    script="".join(f"restart\nprogram {i}\nrender {ms}\nmidi 90 3c 6f\nrender {ms}\nmidi e0 50 43\nrender {ms}\nmidi 80 3c 00\nrender {ms}\n" for i in range(1,73))
    base=render("vst2",script,sr,256)
    other=render("vst2",script,sr,512)
    assert len(base)==len(other)==65536*8*72
    for i in range(72):
        span=slice(i*65536*8,(i+1)*65536*8)
        x,y=base[span],other[span]
        if x!=y:
            changes.append(i+1)
            mx=max(abs(a-b) for a,b in zip(memoryview(x).cast("f"),memoryview(y).cast("f")))
            print("VST2",sr,"program",i+1,"max delta",format(mx,".8g"))
    print("VST2 summary",sr,"fresh instances 256 vs 512:",len(changes),"of 72 differ",changes)
