// Dump the generated tables in the memory layout of ptvas-15.exe (for emulator comparisons)
#include "../src/engine/tables.h"
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
    int fs = argc > 2 ? atoi(argv[2]) : 44100;
    auto T = probe::Tables::get(fs);
    FILE* f = fopen(argv[1], "wb");
    // wavetables: 5 waves x 11 bands x 2048 (original layout), band 11 of mine is not dumped
    for (int w = 0; w < 5; w++) for (int b = 0; b < 11; b++) fwrite(T->waveTable(w, b), 8, 2048, f);
    fwrite(T->lfo, 8, 5 * 4096, f);
    fwrite(T->addSin, 4, 2048 * 20, f);
    for (int k = 0; k < 3; k++) fwrite(T->noise[k].data(), 8, T->noise[k].size(), f);
    for (int order = 1; order <= 4; order++) for (int hp = 0; hp < 2; hp++)
        fwrite(T->filt[hp][order - 1].data(), 8, T->filt[hp][order - 1].size(), f);
    fclose(f);
    printf("bands=%d maxPitch=%.8f filtMax=%d noise=%zu\n", T->numBands, T->maxPitch, T->filtMaxIndex, T->noise[0].size());
    return 0;
}
