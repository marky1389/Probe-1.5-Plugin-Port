// PROBE 1.5 plugin - the sequencer document (main thread side)
//
// The song data, the track names as the .psq file stores them, the sounds of tabs 2..8 and the
// decoded samples. The plugin owns the document; the editor edits a copy and sends it back. The audio
// thread receives plain copies (the song, the tab sounds) and pointers to the samples.
#pragma once
#include "../src/engine/sequence.h"
#include "../src/engine/patch.h"

#include <memory>
#include <string>
#include <vector>

namespace probe {

struct SeqDoc {
    seq::Song song;
    std::string names[seq::kTracks];                    // as in the .psq: "tr909-set\Base Drum 2.wav", "bass.psf"
    // tabs 2..8 (index = tab number); tab 1 is the panel's sound
    Patch tabs[seq::kTabs + 1];
    bool tabLoaded[seq::kTabs + 1] = {};
    uint32_t tabGen[seq::kTabs + 1] = {};               // changes whenever a tab gets a new sound
    // samples of the sample tracks: decoded data, and the original file when it is not built in
    std::shared_ptr<const seq::Sample> samples[seq::kTracks];
    std::shared_ptr<const std::vector<uint8_t>> sampleFiles[seq::kTracks];
    std::string sampleNames[seq::kTracks];              // retained while this track is set to a synth tab
    std::string samplePaths[seq::kTracks];              // the file a sample was read from (when known)
    std::string fileName;                               // .psq name (window title)
    int pattern = 0;                                    // pattern shown in the editor (0..15)
    int songStep = 1;                                   // STEP display (1..100)
    int armed = 0;                                      // PLAY (1) / SONG PLAY (2) pressed in HOST mode: the
                                                        // sequence starts with the host's transport

    bool empty() const;                                 // nothing worth saving
    void clearAll();
    // project state: the song (as a .psq), the tab sounds and the samples that are not built in
    std::vector<uint8_t> serialize() const;
    bool deserialize(const uint8_t* data, size_t size, std::string* err);
};

// the 13 demo songs of PROBE 1.5 (Sequence folder), built into the plugin
int demoSongCount();
const char* demoSongName(int i);
bool demoSongData(int i, const uint8_t*& data, size_t& size);

// sample of a track name: a built-in kit sample (decoded), or nullptr
std::shared_ptr<const seq::Sample> builtinSampleFor(const std::string& name);
// a factory sound by .psf name ("bass rave.psf"), false if none
bool factorySoundFor(const std::string& name, Patch& out);

} // namespace probe
