// PROBE 1.5 engine port - the original 44.1 kHz data files, embedded (tools/embed_tables.py)
#pragma once
#include <cstdint>

namespace probe {
// sys/onde44.dat: 5 waveforms x 11 octave bands x 2048 doubles
extern const uint64_t kOnde44[5 * 11 * 2048];
// sys/f44_{6,12,18,24}{lp,hp}.flt: 2060 records of (2 * order + 3) doubles, [hp][order - 1]
extern const uint64_t* const kFlt44[2][4];
}
