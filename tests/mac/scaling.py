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
    assert frames[4] == frames[5], "100% changed"
    subprocess.run(["out/tools/vector", "--expected", str(folder)], check=True)
    # Keep the actual GL readbacks for diagnosing any pixel mismatch on a runner.
    for n in (1, 4, 6, 7, 9, 11, 13, 14, 15):
        shutil.copyfile(folder / f"panel-{n}-gl.png", f"out/renders/scaling-{n}.png")
    for off, on in [(3, 1), (6, 7), (8, 9), (10, 11), (12, 13)]:
        w, h, rgb = frames[on]
        expected = (folder / f"expected-{w}.ppm").read_bytes().split(b"\n", 3)[-1]
        assert frames[off][:2] == (w, h) and frames[off][2] != rgb, (w, "toggle had no effect")
        assert rgb == expected, (w, "OpenGL presentation differs from the vector scene")
        print(f"{w}x{h} vector frame matched every displayed RGB sample")
    prefs = dict(item.split("=", 1) for item in cfg.read_text().strip().split(";") if "=" in item)
    assert prefs["zoom"] == "1250" and prefs["smartpixels"] == "1" and prefs["vcopan"] == "1"
    for before, after in [(6, 14), (7, 15)]:
        assert frames[before][:2] == frames[after][:2], (after, "125% size changed on reopen")
        a, b = frames[before][2], frames[after][2]
        assert a == b, (after, "125% changed on reopen", sum(i != j for i, j in zip(a, b)), "channels differ")
    for n, name in [(1, "smart"), (2, "menu"), (3, "nearest")]:
        shutil.copyfile(folder / f"panel-{n}-gl.png", f"out/renders/scaling-{name}.png")
    print("100% unchanged. 125% and the filter preference survived reopening.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(dir="out") as scratch:
        check(Path(scratch).resolve())
