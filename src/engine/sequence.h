// PROBE 1.5 engine port - the 17-track step sequencer (SEQ window of the original)
//
// Data model of the original CSequenceDoc: 17 tracks x 16 patterns x 24 steps plus a 100-step song
// list, stored in .psq files (MFC archive "SEQ1.x"). A track plays nothing (type 0), a sample (.wav,
// type 1) or one of the synth "tabs" (type k >= 2 plays tab k - 1). In the plugin, tab 1 is the
// sound on the panel (the polyphonic synthesizer); tabs 2..8 are sequencer instruments, each a
// monophonic PROBE voice with its own sound and effects, like the voices of the original's
// multi-mono mode.
#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace probe { namespace seq {

constexpr int kTracks = 17, kPatterns = 16, kSteps = 24, kSongSteps = 100, kTabs = 8;
constexpr int kControllers = 37;      // sound parameters a synth track can automate
constexpr int kDurations = 39;        // note duration table (FUN_004255f0, DAT_004773d0)

struct Step {
    uint8_t cval = 0;      // controller value: 0 = none, 1..128 = MIDI value + 1
    uint8_t vel = 100;     // note velocity 0..127
    int8_t transp = 0;     // -24..+12 semitones (samples: playback rate)
    uint8_t note = 0;      // 1 = note event
    int32_t dur = 0;       // index into the duration table (0 = until the next note)
};

struct TrackPattern {
    uint8_t root = 36;     // root note of a synth track (24..72, 36 = C4 in the original's naming)
    uint8_t ctrl = 11;     // automated parameter (0..36, 11 = VCF1 Cutoff)
    Step steps[kSteps];
};

struct Pattern {
    int16_t length = 16;   // 1..24 steps
    TrackPattern tracks[kTracks];
};

struct Track {
    int16_t type = 0;      // 0 none, 1 sample, k >= 2 synth tab k - 1
    int32_t vol = 99;      // 0..99
    int32_t pan = 0;       // -10..10
    int32_t flags = 0;     // kMute | kSolo | kSoloMuted
};
enum TrackFlags : int32_t { kMute = 0x01, kSolo = 0x10, kSoloMuted = 0x20 };
inline bool trackSilent(const Track& t) { return (t.flags & (kMute | kSoloMuted)) != 0; }

struct SongStep {
    int16_t reps = 1;      // repetitions; for the end marker (pattern 0): the step the loop restarts at
    int16_t pattern = 0;   // 1..16, 0 = end of the song
};

// Everything the audio thread needs (plain data, copied with memcpy)
struct Song {
    int32_t tempo = 120;   // 20..360 BPM (one beat = 4 steps)
    int32_t loop = 1;      // song loop
    int32_t wave = 100;    // WAVE level 0..127
    int32_t synth = 100;   // SYNTH level 0..127
    int32_t sync = 1;      // 0 INT (own tempo), 1 HOST (follows the host transport); SEQ1.6 "sync"
    Track tracks[kTracks];
    Pattern patterns[kPatterns];
    SongStep song[kSongSteps];

    Song() { clearAll(); }
    void clearPattern(int p);     // CLEAR "current pattern"
    void clearPatterns();         // CLEAR "all patterns" (instruments stay)
    void clearAll();              // CLEAR "patterns, instruments and song" / new
    bool trackIsSynth(int t) const { return tracks[t].type >= 2; }
    int trackTab(int t) const { return tracks[t].type - 1; }   // 1..8 for synth tracks
};

// controller table of the sequencer (FUN_004255f0): field of the sound and value mapping
struct Controller {
    const char* name;      // as in the original's lists ("VCF1 Cutoff")
    int field;             // sound field (probe::F)
    int lo, hi, offset, scaleTo;   // field = clamp((v * scaleTo) / 127 + offset, lo, hi), v = 0..127
};
const Controller& controller(int index);
int controllerValue(int index, int v);           // 0..127 -> field value
extern const double kDuration[kDurations];       // in steps (sixteenth notes)
std::string noteName(int note);                  // "C4" (the original's octave numbering: n / 12 + 1)

// .psq files (versions SEQ1.1 .. SEQ1.6 are read; SEQ1.6 is written)
bool loadPSQ(const uint8_t* data, size_t size, Song& song, std::string names[kTracks], std::string* err);
std::vector<uint8_t> savePSQ(const Song& song, const std::string names[kTracks]);

// ---------------------------------------------------------------------------------------------
// samples
struct Sample {
    int rate = 44100;
    int channels = 1;                 // 1 or 2
    size_t frames = 0;
    std::vector<float> data;          // interleaved, -1..1
};
// RIFF WAVE: PCM 8/16/24/32 bit, IEEE float 32/64, 1..8 channels (more than 2 are mixed down)
bool decodeWav(const uint8_t* data, size_t size, Sample& out, std::string* err);

// the sample kits of PROBE 1.5 (Wave folder), built into the plugin
int builtinSampleCount();
const char* builtinSampleName(int i);             // "tr909-set\\Base Drum 2.wav"
bool builtinSampleData(int i, const uint8_t*& data, size_t& size);
int findBuiltinSample(const std::string& fileName); // by relative path, then by file name; -1 if none

}} // namespace probe::seq
