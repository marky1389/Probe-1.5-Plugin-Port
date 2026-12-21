"""Exercise the actual zoom menu and compare the Mac editor's OpenGL readbacks."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


def load_frame(folder, number):
    data = (folder / f"panel-{number}.ppm").read_bytes()
    magic, dims, depth, rgb = data.split(b"\n", 3)
    w, h = map(int, dims.split())
    assert magic == b"P6" and depth == b"255" and len(rgb) == w * h * 3
    return w, h, rgb


def compare_pixels(base, nearest, smart):
    # Check a grid across the stationary controls. A screen pixel at x spans
    # [x, x+1]. Its share of the first source column ends at (i+1)*zoom.
    w, h, rgb = smart
    assert nearest[:2] == (w, h)
    zoom = min(w / 789, h / 466)
    error = original_error = count = bad = 0
    for y in range(3, int(255 * zoom), 5):
        j = int(y / zoom)
        b = min(1, (j + 1) * zoom - y)
        for x in range(3, int(780 * zoom), 5):
            i = int(x / zoom)
            a = min(1, (i + 1) * zoom - x)
            for c in range(3):
                p = 3 * (j * 789 + i) + c
                q = p + 3 * 789
                upper = a * base[p] + (1 - a) * base[p + 3]
                lower = a * base[q] + (1 - a) * base[q + 3]
                ideal = b * upper + (1 - b) * lower
                dest = 3 * (y * w + x) + c
                delta = abs(rgb[dest] - ideal)
                original_error += abs(nearest[2][dest] - ideal)
                error += delta
                bad += delta > 3
                count += 1
    print(f"{w}x{h} mean channel error (0-255) smart {error/count:.3f}, "
          f"nearest {original_error/count:.3f}, over 3 levels {bad}/{count}")
    assert error < original_error and error < count and bad < count * 0.01


def check(folder):
    home = folder / "panel-home"
    cfg = home / "Library/Application Support/PROBE/PROBE-ui.cfg"
    cfg.parent.mkdir(parents=True)
    # An existing user's preferences with a custom zoom and no filter choice yet.
    cfg.write_text("zoom=1498;ctx=1;clip=1;matrix=1;vcopan=1\n")
    env = dict(os.environ, HOME=str(home), PROBE_TEST_GLDUMP=str(folder / "frame"))
    subprocess.run(["out/tools/ui_vst2", "bin-test/PROBE.vst", str(folder / "panel"), "--scaling"],
                   env=env, check=True, timeout=60)
    frames = {n: load_frame(folder, n) for n in range(1, 16)}
    assert frames[1][:2] == (1182, 698) and frames[2] != frames[1]
    for n, dims in [(4, (789, 466)), (6, (986, 582)), (8, (1184, 699)),
                    (10, (1381, 816)), (12, (1578, 932))]:
        assert frames[n][:2] == dims, (n, frames[n][:2])
    assert frames[4] == frames[5] and frames[12] == frames[13], "whole zoom changed"
    for off, on in [(3, 1), (6, 7), (8, 9), (10, 11)]:
        compare_pixels(frames[4][2], frames[off], frames[on])
    assert frames[14] == frames[6] and frames[15] == frames[7], "125% changed on reopen"
    prefs = dict(item.split("=", 1) for item in cfg.read_text().strip().split(";") if "=" in item)
    assert prefs["zoom"] == "1250" and prefs["smartpixels"] == "1" and prefs["vcopan"] == "1"
    for n, name in [(1, "smart"), (2, "menu"), (3, "nearest")]:
        shutil.copyfile(folder / f"panel-{n}-gl.png", f"out/renders/scaling-{name}.png")
    print("100% and 200% unchanged. 125% and the filter preference survived reopening.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir="out") as scratch:
        check(Path(scratch).resolve())
