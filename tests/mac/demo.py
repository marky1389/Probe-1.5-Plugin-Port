"""Encode six seconds of the actual stereo VST3 output, with no gain adjustment."""
from array import array
from pathlib import Path
import math, wave, sys
assert sys.byteorder == "little"
src = array("f", Path("out/renders/delay-offsets.f32").read_bytes())
assert len(src) == 48000*6*2 and all(math.isfinite(v) and abs(v)<1 for v in src)
pcm = array("h", (round(v*32767) for v in src))
with wave.open("out/renders/delay-offsets.wav", "wb") as output:
    output.setparams((2,2,48000,0,"NONE","not compressed"))
    output.writeframes(pcm.tobytes())
for offset in range(3):
    values = pcm[192000*offset:192000*(offset+1):2]
    active = [i for i,v in enumerate(values) if abs(v)>8]
    gaps = [(a,b) for a,b in zip(active,active[1:]) if b-a>480]
    print("offset",offset,"peak",max(map(abs,values)),"quiet gaps >10 ms",gaps,
          "final 100ms peak",max(map(abs,values[-4800:])))

import hashlib
assert hashlib.sha256(Path("out/renders/delay-offsets.wav").read_bytes()).hexdigest() == "6d8cfa0489167ac012be7c9fcdd9392ed099c2a63e36186b8456450a226d9052"
