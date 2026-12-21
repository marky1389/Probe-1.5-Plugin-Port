"""Exercise local macOS VST2/CLAP binaries using the port's synchronous hosts."""
import base64, hashlib, math, os, pathlib, subprocess, tempfile
P = pathlib.Path
HOME = str(P(tempfile.mkdtemp(dir="out")).resolve())
def render(fmt, script, sr=48000, block=256):
    P("out/case.txt").write_text("quiet\n"+script)
    ext = "vst" if fmt == "vst2" else "clap"
    result = subprocess.run(["out/tools/host_"+fmt, "bin/PROBE."+ext, "out/case.txt", "out/case.wav"],
              env=dict(os.environ, HOME=HOME, PROBE_FS=str(sr), PROBE_BLOCK=str(block)),
              stdout=subprocess.PIPE, check=True, timeout=60)
    assert b'FAILED' not in result.stdout and b'no program' not in result.stdout
    data = P("out/case.wav").read_bytes()
    assert data[:4]==b"RIFF" and len(data)>44 and len(data)%8==4
    return data[44:]
def peak(data):
    values = memoryview(data).cast('f')
    assert all(map(math.isfinite,values))
    level = max(map(abs,values))
    assert level <= 1
    return level
def describe(data):
    return f"{len(data)//8} frames, peak {peak(data):.8f}, sha256 {hashlib.sha256(data).hexdigest()}"
def loadseq(fmt, b64):
    if fmt=="vst2":
        P("out/seq.bin").write_bytes(b"sequence\0"+b64+b"\0\0")
        return "load out/seq.bin\n"
    P("out/sequence.b64").write_bytes(b64)
    return "seqstate out/sequence.b64\n"
if __name__=="__main__":
    fmts = ("vst2", "clap")
    for fmt in fmts:
        for n in (0,511,512,1000):
            tail=render(fmt,"midi 90 3c 64\nrender 250\n"+"midi b0 03 00\n"*n+"midi 80 3c 00\nrender 3000\n")[-24000*8:]
            print(fmt,n,"CCs before note-off, last 500ms",describe(tail))
            assert peak(tail) == 0
        for release in ("midi 90 3c 00\n", "midi b0 78 00\n", "midi b0 7b 00\n", "midi 80 3c 00\nmidi b0 40 00\n", "midi 80 3c 00\n"*810):
            pedal = "midi b0 40 7f\n" if "b0 40" in release else ""
            song = "midi 90 3c 64\n"+pedal+"render 250\n"+"midi b0 03 00\n"*512+release+"render 3000\n"
            assert peak(render(fmt,song)[-24000*8:]) == 0, (fmt,release[:20])
        seq=base64.b64decode(P('out/p4.b64').read_bytes())
        offset=12+int.from_bytes(seq[8:12],"little")
        assert int.from_bytes(seq[offset:offset+4],"little")==3 and seq[-1]==1
        for case in ("P4","P1 control"):
            if case.startswith("P1"):
                # Move the very same note to P1 and select that pattern using a second serialized fixture.
                seq=base64.b64decode(P('out/p1.b64').read_bytes())
            data=render(fmt,loadseq(fmt,base64.b64encode(seq))+"play 120 0\nrender 100\n",44100,512)
            if case=="P4": original=data
            assert data==original and peak(data)>0.25
            print(fmt,"recall",case,describe(data))
        data=render(fmt,"program 8\nrender 50\nsave out/one\nrestart\nload out/one\nrender 50\nsave out/two\n")
        print(fmt,"fresh instance patch restore, bytes",P("out/one").stat().st_size,"identical",P("out/one").read_bytes()==P("out/two").read_bytes())
        assert P("out/one").read_bytes()==P("out/two").read_bytes()
    reset=render("clap","midi 90 3c 64\nrender 250\nreset\nrender 3000\n")
    assert peak(reset[-24000*8:])==0
    print("CLAP reset without host restart, last 500ms",describe(reset[-24000*8:]))
    for sr in (44100,48000,96000,192000):
        script="play 123 0\n"+"".join(f"program {i}\nrender 15\nmidi 90 3c 68\nmidi 90 40 50\nrender 260\nmidi 80 40 00\nmidi 80 3c 00\nrender 120\n" for i in range(1,73))
        a,b=(render(fmt,script,sr,127) for fmt in fmts)
        print("72-program sweep",sr,"block 127",describe(a),"VST2=CLAP",a==b)
        assert a==b and peak(a)>0.1
    for sr in (44100,48000,96000,192000):
        # Keep absolute event positions fixed, avoiding each host script's round-up to a whole block.
        ms=(16384-0.25)*1000/sr
        script=f"program 31\nrender {ms}\nmidi 90 3c 6f\nrender {ms}\nmidi e0 50 43\nrender {ms}\nmidi 80 3c 00\nrender {ms}\n"
        base=render("vst2",script,sr,256)
        diffs=[]
        for fmt in fmts:
            for block in (32,64,128,256,512,1024,2048,4096):
                if render(fmt,script,sr,block)!=base: diffs.append((fmt,block))
        print("Fixed MIDI timeline",sr,describe(base),"differences relative to VST2/256:",diffs)
