// Drive the effects chain with a deterministic signal and per-block settings; dump main/alt.
#include "../src/engine/synth.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
int main(int argc, char** argv) {
    // settings: dist type pos neg | dly type level time modlev modfreq | rev on level time
    if (argc < 15) { fprintf(stderr, "usage: fx_test out.bin blocks dt dp dn yt yl ytime yml ymf ron rl rt switchBlock\n"); return 1; }
    int blocks = atoi(argv[2]);
    int dt = atoi(argv[3]), dp = atoi(argv[4]), dn = atoi(argv[5]);
    int yt = atoi(argv[6]), yl = atoi(argv[7]), ytm = atoi(argv[8]), yml = atoi(argv[9]), ymf = atoi(argv[10]);
    int ron = atoi(argv[11]), rl = atoi(argv[12]), rt = atoi(argv[13]);
    int sw = atoi(argv[14]);
    auto T = probe::Tables::get(44100);
    probe::Fx fx; fx.init(T.get(), 100000);
    FILE* f = fopen(argv[1], "wb");
    probe::MsvcRand r;
    for (int b = 0; b < blocks; b++) {
        uint32_t now = 100000 + (uint32_t)(((uint64_t)b * 512 * 1000) / 44100);
        int t2 = (b >= sw) ? ytm / 2 + 1 : ytm;   // change delay time mid-way
        fx.setDistortion(dt, dp, dn);
        fx.setDelay(yt, yl, t2, yml, ymf, now, 512, 512);
        fx.setReverb(b < sw * 2 ? ron : 0, rl, rt);
        for (int i = 0; i < 512; i++) {
            int n = b * 512 + i;
            double x = (n < 20000) ? 0.6 * std::sin(n * 0.031) * std::exp(-n / 8000.0) + 0.05 * r.uniform() : 0.0;
            double m = fx.process(x);
            double a = fx.alt;
            fwrite(&m, 8, 1, f); fwrite(&a, 8, 1, f);
        }
    }
    fclose(f);
}
