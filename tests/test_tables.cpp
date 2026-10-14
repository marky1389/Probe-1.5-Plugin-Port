#include "../src/engine/tables.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <string>
using namespace probe;
static std::vector<double> loadf64(const std::string& fn) {
    FILE* f = fopen(fn.c_str(), "rb"); std::vector<double> v;
    if (!f) { printf("cannot open %s\n", fn.c_str()); return v; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    v.resize(n / 8); fread(v.data(), 8, v.size(), f); fclose(f); return v;
}
int main(int argc, char** argv) {
    std::string dir = argv[1];
    for (int fs : {44100, 22050}) {
        Tables t; t.build(fs);
        auto ref = loadf64(dir + (fs == 44100 ? "/onde44.dat" : "/onde22.dat"));
        double maxd = 0; int bad = 0;
        for (int w = 0; w < 5; w++) for (int b = 0; b < 11; b++) {
            const double* tab = t.waveTable(w, b);
            for (int i = 0; i < 2048; i++) {
                double d = fabs(tab[i] - ref[(w * 11 + b) * 2048 + i]);
                if (d > maxd) maxd = d;
                if (d > 1e-9) bad++;
            }
        }
        printf("fs %d bands %d wavetable max abs diff %.3e (bad %d)\n", fs, t.numBands, maxd, bad);
        const char* names[4] = {"6", "12", "18", "24"};
        for (int hp = 0; hp < 2; hp++) for (int o = 1; o <= 4; o++) {
            char fn[256]; snprintf(fn, sizeof fn, "%s/f%d_%s%s.flt", dir.c_str(), fs == 44100 ? 44 : 22, names[o-1], hp ? "hp" : "lp");
            auto r = loadf64(fn);
            double maxrel = 0; int rec = 2*o+3;
            for (int i = 0; i < 2060; i++) for (int k = 0; k < rec; k++) {
                double a = t.filtRecord(hp, o, i)[k], b = r[i*rec+k];
                double rel = fabs(a - b) / (fabs(b) > 1e-300 ? fabs(b) : 1);
                if (rel > maxrel) maxrel = rel;
            }
            printf("  filt %s%s max rel %.3e\n", names[o-1], hp ? "hp" : "lp", maxrel);
        }
    }
    Tables t; t.build(44100);
    printf("noise white[0..2] %.17g %.17g %.17g\n", t.noise[0][0], t.noise[0][1], t.noise[0][2]);
    printf("noise pink[100] %.17g brown[100] %.17g\n", t.noise[1][100], t.noise[2][100]);
    printf("addSin[1][0..2] %d %d %d  [512][0] %d\n", t.addSin[1][0], t.addSin[1][1], t.addSin[1][2], t.addSin[512][0]);
    printf("lfo tri[1023] %.17g [1024] %.17g [3071] %.17g\n", t.lfo[1][1023], t.lfo[1][1024], t.lfo[1][3071]);
    return 0;
}
