#!/usr/bin/env python3
"""Compare two float32 renders: WAV files from host_clap/host_au, or raw files from regress.
usage: compare.py a b [frames-per-block-to-report]
Prints identical / the largest difference and its position, the peak level, and rejects empty, invalid or out-of-range renders."""
import array, hashlib, math, sys

def load(path):
    data = open(path, 'rb').read()
    if data[:4] == b'RIFF':
        i = data.find(b'data')
        if i < 0 or len(data) < i + 8 or int.from_bytes(data[i+4:i+8], 'little') != len(data)-i-8:
            sys.exit('Invalid WAV data length')
        data = data[i + 8:]
    a = array.array('f')
    a.frombytes(data)
    if not a or not all(math.isfinite(x) and abs(x) <= 1 for x in a) or not any(a):
        sys.exit('Empty, non-finite, over-range or silent render')
    return a

a, b = load(sys.argv[1]), load(sys.argv[2])
if len(a) != len(b):
    print(f'DIFFERENT LENGTH {len(a)} vs {len(b)}')
    sys.exit(1)
if a.tobytes() == b.tobytes():
    peak = max((abs(x) for x in a), default=0.0)
    print(f'identical ({len(a)} samples, peak {peak:.4f}, sha256 {hashlib.sha256(a.tobytes()).hexdigest()[:16]})')
    sys.exit(0)
worst, at, n = 0.0, 0, 0
peak = 0.0
for i, (x, y) in enumerate(zip(a, b)):
    d = abs(x - y)
    if d > 0:
        n += 1
    if d > worst:
        worst, at = d, i
    peak = max(peak, abs(x))
db = 20 * math.log10(worst / peak) if worst > 0 and peak > 0 else float('-inf')
print(f'max diff {worst:.3e} at sample {at} ({db:.1f} dB below peak {peak:.4f}); {n} of {len(a)} samples differ')

sys.exit(1)
