// PROBE 1.5 engine port - voices and the polyphonic synthesizer
//
// The original renders in fixed control blocks of 512 samples @44.1 kHz (11.6 ms):
// LFOs, envelopes, modulation links and the arpeggiator are evaluated once per block
// and audio-rate parameters are ramped across the block.  This port keeps that grid
// (scaled to the host sample rate) and makes MIDI sample accurate by ending a block
// early whenever an event is due (MIDI, an arpeggiator step or a sequencer step).  In
// "lookahead" mode the engine runs one control block behind the host (reported as plugin
// latency) so the grid never depends on the host buffer size.
#pragma once
#include "dsp.h"
#include "patch.h"
#include "sequence.h"
#include <vector>
#include <memory>

namespace probe {

class Synth;
constexpr int kMaxVoices = 16;

struct Voice {
    int index = 0;
    bool master = false;       // +0xb4: voice 0 owns the LEDs (and in the original the arpeggiator)
    // performance state (field offsets of the original voice object)
    double pitch = 0.0;        // +0x00 octaves above 8.1758 Hz
    double bend = 0.0;         // +0x08 -1..1
    double target = 0.0;       // +0x10 portamento target
    double portaStep = 0.0;    // +0x18 octaves per control block
    double velocity = 1.0;     // +0x20
    double aftertouch = 0.0;   // +0x28
    double modwheel = 0.0;     // +0x30
    double volume = 1.0;       // +0x40 (CC7)
    int bendRange = 2;         // +0x48 semitones
    int portaCC = 0;           // +0x4c (CC5)
    uint32_t noteOffTime = 0;  // +0x50
    int note = 28;             // +0x70
    uint32_t lfo1T0 = 0, lfo2T0 = 0;   // +0x9c / +0xa0
    double vcaGain = 0.0;      // +0xa8
    int vcaReset = 0;          // +0xb0
    int noteOnFlag = 0;        // +0xd8
    // The original evaluated the VCA and the filter cutoffs once per 512-sample block and ramped them
    // across it. A voice keeps that control grid of its own, restarted at its note on / note off, so
    // shorter blocks (small host buffers, events a few samples apart) continue a ramp instead of
    // squeezing it into a few samples (which clicked). On 512-sample blocks this is the original.
    int ctlLeft = 0;           // samples to the voice's next control point
    int ctlGp = -1;            // the control point in the current block (-1 none)
    bool gateEvent = false;    // note off: the next block starts a control period
    double vcaStep = 0.0, vcaTarget = 0.0;
    int vcaLeft = 0;           // samples left of the current VCA ramp
    Osc osc[3];
    Filter vcf[2];
    Env env[2];
    std::vector<double> out, ring, sync;   // 2 routing buses, VCO3 ring buffer, hard-sync buffer
    double lfo1 = 0, lfo2 = 0, adsr1 = 0, adsr2 = 0;
    double mod[6] = {0, 0, 0, 0, 0, 0};    // VCO1, VCO2, VCO3, VCF1, VCF2, VCA
    double bendOct = 0.0;
    int ringFlag = 0;
    int written[2] = {0, 0};
    int sh1Cur = 1, sh1Prev = 1; double sh1Val = 0.0;
    int sh2Cur = 1, sh2Prev = 1; double sh2Val = 0.0;
    int noiseIdx = 0;
    double ringAmt[5] = {0, 0, 0, 0, 0};  // VCO3 ring amount into VCO1, VCO2, VCF1, VCF2, VCA
    // plugin-era VCO panning: right-channel buses and filters, per-VCO gains of the last block
    std::vector<double> outR, tmp;
    Filter vcfR[2];
    double panMod[3] = {0.0, 0.0, 0.0};   // link modulation of the pan of VCO I / II / III
    double panG[3][2] = {{1, 1}, {1, 1}, {1, 1}};
    bool stereoLast = false;

    void init(const Tables* T, int idx, int maxBlock, uint32_t now);
    void trigger(Synth& s, Patch& p, uint32_t now);          // FUN_00402510
    void noteOn(Synth& s, Patch& p, int n, uint32_t now);    // FUN_00402380
    void release(const Patch& p, uint32_t now);              // FUN_00402990
    void forceOff(uint32_t now) { env[0].off(now); env[1].off(now); gateEvent = true; }   // FUN_00402a10
    // FUN_00402a30; stereo = VCO panning on (the VCOs are panned into a left and a right bus)
    void process(Synth& s, Patch& p, int n, uint32_t now, bool stereo);
    void vca(const Patch& p, int n, bool stereo, int ref);    // FUN_00402260
};

struct VoiceSlot {          // 0x30-byte slot of the original MIDI manager
    int note = -1;
    double aftertouch = 0.0;
    double velocity = 1.0;
    uint32_t time = 0;      // 0 = free; otherwise allocation order
    uint32_t relTime = 0;   // order of the last release (POLY: the voice released longest ago goes first)
    bool keyDown = false;   // key physically held (sustain pedal bookkeeping)
    int seqTrack = -1;      // sequencer track playing this voice (tab 1), -1 = a key
};

struct MidiEv { uint64_t time; uint8_t d[3]; };

// Effects and master pan of one sound (FUN_0041b870 .. FUN_0041bc10 and the pan law of FUN_00404ba0).
// With VCO panning the voices render a left and a right signal; each goes through its own copy of
// the effects (identical input gives identical output, so centred VCOs sound exactly like mono).
struct FxChain {
    Fx fx, fxR;
    int panCache = 0; double panA = 0, panB = 0;
    int glideTime = -1, glideClass = -1;
    bool stereoLast = false;
    void init(const Tables* T, uint32_t now);
    void setup(const Patch& p, uint32_t now, int n, int refLen, bool glide, bool stereo);
    // inR == nullptr: mono input. Writes (add = false) or adds the stereo output; clip = the original
    // +-0.99 clip of the two effect outputs; returns the block's peak of |(alt + main) / 2|
    double process(const double* inL, const double* inR, int n, float* outL, float* outR, bool add, bool clip);
    // per-block master pan of the sound (ramped when it changes)
    double A = 0, B = 0, dA = 0, dB = 0; bool ramp = false;
};

// host transport, given for the first frame of each render() call
struct Transport {
    bool valid = false;      // the host reports tempo / position
    bool playing = false;
    double bpm = 120.0;
    double ppq = 0.0;        // position in quarter notes
};

// Arpeggiator TEMPO against the host tempo (PARM "Arpeggiator follows the host tempo"). The panel value
// T is the original's steps per minute; with the host tempo it stands for the note value it gives at
// 120 BPM (a step of 120 / T quarter notes: 120 = 1/4, 240 = 1/8, 480 = 1/16), rounded to the nearest of
// the usual arpeggio note values. Each value has the TEMPO that selects it exactly.
struct ArpDivision { int num, den; double quarters; int tempo; };
constexpr int kArpDivCount = 14;
const ArpDivision& arpDivision(int i);       // 0 = 1/1 (slowest) .. kArpDivCount - 1 = 1/32
int arpDivisionIndex(int tempo);             // nearest note value for a TEMPO value

// sequencer state shown by the GUI
struct SeqStatus {
    int mode = 0;            // 0 stopped, 1 pattern (PLAY), 2 song (SONG PLAY)
    bool running = false;    // steps are being played (HOST mode: the host transport runs or a preview)
    int pattern = 0;         // pattern being played (or selected)
    int queued = -1;
    int step = -1;           // step last played (-1 none)
    int songStep = 1;        // 1-based
    int hostTempo = 0;       // the host's tempo (bpm, rounded), 0 = unknown (filled in by the plugin)
};

class Synth {
public:
    explicit Synth(int sampleRate = 44100);
    void setSampleRate(int fs);            // not real-time safe
    int sampleRate() const { return fs; }
    void setPolyphony(int n);              // 1..kMaxVoices, real-time safe
    int polyphony() const { return userPoly; }
    int voiceCount() const { return numVoices; }   // voices in use (all of them with POLY)
    void setLookahead(bool on);            // not real-time safe (resets the timeline)
    bool lookaheadMode() const { return lookahead; }
    int latency() const { return lookahead ? refLen : 0; }
    void setOutputClip(bool on) { clipOutput = on; }
    int refBlock() const { return refLen; }
    void reset();                          // silence everything, keep patch
    // NEW: like a fresh instance - every voice, held key, effect tail and performance controller is
    // reset; the sound, the timeline and the settings stay (real-time safe, no allocation)
    void silence();

    Patch& patch() { return snd; }
    const Patch& patch() const { return snd; }
    void loadPatch(const Patch& p);        // like the original document load: stops the arpeggiator
    void setField(int field, int value);   // edit a sound field, with the original GUI side effects

    // plugin-era settings
    void setVcoPan(bool on) { vcoPan = on; }             // VCO I/II/III pan + PAN link destination
    bool vcoPanOn() const { return vcoPan; }
    void setDcBlock(bool on) { if (dcBlock != on) { dcBlock = on; dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0; } }
    void setArpHost(bool on) { arpHost = on; }        // TEMPO as a note value of the host tempo
    bool arpHostOn() const { return arpHost; }
    // POLY button (plugin addition, in place of CV IN): every voice of the engine is used and a new key
    // takes a silent voice, else the one released longest ago, else the oldest key - a key never cuts a
    // voice that still sounds while another is free. Off: the original's allocation over the PARM voices.
    void setPolyMode(bool on);
    bool polyModeOn() const { return polyMode; }
    void setTransport(const Transport& t); // before render(): transport at hostFrame()

    // MIDI: frame is the absolute host frame (same timeline as render())
    void queueMidi(uint64_t frame, uint8_t status, uint8_t d1, uint8_t d2);
    void midi(uint8_t status, uint8_t d1, uint8_t d2);     // apply immediately
    uint64_t hostFrame() const { return hostPos; }
    void render(float* L, float* R, int n);

    // engine-originated sound field changes (arpeggiator interlocks, CC10 pan, sequencer
    // controllers on tab 1) for the host/UI
    bool popFieldChange(int& field, int& value);

    // ---- sequencer (audio thread side; the plugin feeds it from the main thread's document)
    void seqSetSong(const seq::Song& s);                       // copy of the song data
    void seqSetSample(int track, const seq::Sample* s);        // nullptr = none (pointer stays valid
                                                                // until the plugin retires it)
    void seqSetTabSound(int tab, const int32_t* fields);       // tab 2..8: sound fields (F::NUM ints), nullptr = none
    void seqPlay(int mode, bool preview = true);                                    // 0 stop, 1 pattern, 2 song
    void seqSelectPattern(int p);                              // P1..P16 (queued while a pattern plays)
    void seqSetSongStep(int s);                                // STEP display (1..100)
    const SeqStatus& seqStatus() const { return seqStat; }
    bool seqUsesTab(int tab) const;                            // some unmuted track plays this tab
    void seqReleaseSamples();                                  // forget every sample pointer

    int gtune = 0;             // GENE. PITCH (-100..100), global like the original
    double peak = 0.0;
    bool lfo1Led = false, lfo2Led = false, arpLed = false;
    // FUN_00427f90: the original's LED setter draws one rand() on the audio thread whenever an LED
    // (LFO I, LFO II, arpeggiator) changes state, which shifts the S&H LFO's random sequence
    void setLed(bool& led, bool on) { if (led != on) { led = on; (void)audioRand.uniform(); } }
    // Delay-time glide (plugin option, default on): DAW automation can jump the delay time by
    // hundreds of milliseconds per block, which the original's one-block ramp turns into wild
    // read-head jumps. With the glide the value reaching the effect moves at most 4 ms per
    // control block; changes of up to 4 ms per block (the panel's spin buttons) pass unchanged.
    void setDelayGlide(bool on) { delayGlide = on; mainFx.glideTime = -1; for (auto& t : tabs) t.fx.glideTime = -1; }
    bool delayGlideOn() const { return delayGlide; }
    bool sustainPedal() const { return sustain; }
    bool arpRunning() const { return arpOn; }
    // keys currently held on the voice slots (the dots on the test keyboard, FUN_0041b220)
    void heldNotes(uint32_t bits[4]) const;
    uint32_t nowMs() const { return msNow; }
    const Tables* tables() const { return T.get(); }
    MsvcRand audioRand;        // the audio thread's CRT rand() stream (S&H LFO)
    Voice& voiceRef(int i) { return voices[i]; }   // tests / UI inspection

private:
    friend struct Voice;
    struct TransportAt { bool valid = false, playing = false; double bpm = 120.0, ppq = 0.0; };
    TransportAt transportAt(uint64_t frame) const;
    uint64_t transportBreak(uint64_t frame) const;   // next known frame where the transport jumps/starts/stops
    void renderNextBlock(uint64_t limit);
    void renderBlock(int n, float* L, float* R);
    void applyMidi(const uint8_t* d);
    void noteOn(int note, int vel);
    void noteOff(int note);
    void controlChange(int cc, int val);
    void releaseUnheld();
    void stopArp();
    void pushFieldChange(int field, int value);
    double lfoEval(int which, uint32_t now, Voice& v, const Patch& p, bool* led);
    int allocVoice();
    // arpeggiator (plugin rework, see README: chord mode, key gating, host tempo sync)
    void arpKeyOn(int note, int vel);
    void arpKeyOff(int note);
    void arpLatchRelease();               // pedal / HOLD up: drop the keys that are no longer held
    uint64_t arpTick(const TransportAt& tr);   // returns samples to the next step (UINT64_MAX none)
    void arpStep();
    // sequencer
    uint64_t seqTick(const TransportAt& tr);   // returns samples to the next step
    void seqPlayStep();                         // FUN_004255f0 body for one step
    void seqAdvance();                          // next step / pattern / song step
    void seqLocate(int64_t g);                  // HOST mode: position for sixteenth g
    void seqStopNotes();
    void seqStartTracks(bool start);            // track volume / pan of the tab sounds
    void seqSongEnd();
    void seqPublish();
    void seqNoteMain(int track, int note, int vel, uint32_t durMs);
    void seqTriggerSample(int track, const seq::Step& st);
    void seqApplyController(int tab, int ctrl, int value);
    double seqTempo(const TransportAt& tr) const;

    std::shared_ptr<const Tables> T;
    int fs = 44100;
    Patch snd;
    Voice voices[kMaxVoices];
    VoiceSlot slots[kMaxVoices];
    int numVoices = 8;
    int userPoly = 8;                    // PARM polyphony (numVoices unless POLY is on)
    uint32_t relClock = 0;               // release order (POLY allocation)
    void applyVoiceCount();
    uint32_t slotClock = 0;
    FxChain mainFx;
    bool lookahead = true, clipOutput = true, sustain = false;
    bool delayGlide = true;
    bool vcoPan = false, dcBlock = true;
    double dcX[2] = {0, 0}, dcY[2] = {0, 0}, dcR = 0.9993;
    double ccVolume = 1.0;     // last CC7 (voices of live notes)
    int refLen = 512;
    uint64_t hostPos = 0, intPos = 0;
    uint32_t msNow = 100000, msBase = 100000;
    // output FIFO (one control block)
    std::vector<float> fifoL, fifoR;
    int fifoPos = 0, fifoLen = 0;
    // pending MIDI
    static constexpr int kEvCap = 8192;
    std::vector<MidiEv> evq;
    int evHead = 0, evCount = 0;
    // RPN / NRPN selection
    int rpnMsb = 127, rpnLsb = 127, nrpnMsb = 127, nrpnLsb = 127;
    // feedback FIFO
    static constexpr int kFbCap = 128;
    int fbField[kFbCap], fbValue[kFbCap]; int fbHead = 0, fbCount = 0;
    // transport anchors (one per render call, newest last)
    struct Anchor { uint64_t frame; Transport t; };
    static constexpr int kAnchors = 256;
    Anchor anchors[kAnchors];
    int anchorHead = 0, anchorCount = 0;
    // arpeggiator
    bool arpHost = true;
    bool polyMode = false;
    bool arpOn = false, arpPending = false, arpLedWant = false;
    int arpKeys[kMaxVoices * 2]; uint8_t arpVel[kMaxVoices * 2]; bool arpDown[kMaxVoices * 2];
    int arpKeyCount = 0;
    int64_t arpCounter = -1;             // steps played since the start
    int64_t arpGrid = INT64_MIN;         // host grid index of the last step
    uint64_t arpT0 = 0;                  // free clock origin (internal samples)
    int64_t arpFreeK = 0;
    double arpVelocity = 1.0;
    // sequencer
    struct TabInst {
        Patch p;
        Voice v;
        FxChain fx;
        bool loaded = false;
        double volume = 1.0;
    };
    TabInst tabs[seq::kTabs];            // [k] = tab k + 1; [0] unused (tab 1 = the panel's sound)
    struct SamplePlay {
        const seq::Sample* s = nullptr;  // sample of the track (set by the plugin)
        const seq::Sample* cur = nullptr;   // sample being played
        double pos = 0, inc = 0; float gL = 0, gR = 0;
        const seq::Sample* tail = nullptr;  // previous hit, faded out over ~1.5 ms (de-click)
        double tpos = 0, tinc = 0; float tgL = 0, tgR = 0; int tailLeft = 0, tailLen = 1;
    };
    SamplePlay samples[seq::kTracks];
    seq::Song song;
    bool songLoaded = false;
    SeqStatus seqStat;
    int seqMode = 0;                     // requested mode (PLAY / SONG PLAY lit)
    bool seqRunning = false, seqPreview = false, seqEnded = false;
    uint64_t seqArmFrame = 0;                   // host frame of the last PLAY / SONG PLAY / stop
    int seqClock = 0;                    // 0 none, 1 free clock, 2 host transport
    int seqPattern = 0, seqQueued = -1, seqStepIdx = 0, seqSongStep = 1, seqReps = 1;
    int64_t seqLastG = INT64_MIN, seqG0 = 0;
    double seqNextTick = 0.0;            // free clock: internal sample of the next step
    int seqTrackPanSent[seq::kTracks];
    std::vector<double> mixL, mixR;      // tab voices / samples
    bool seqDirtyTracks = false;
};

} // namespace probe
