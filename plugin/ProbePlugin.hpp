// PROBE 1.5 plugin - DSP class (shared with the UI through DPF direct access)
#pragma once
#include "DistrhoPlugin.hpp"
#include "../src/engine/synth.h"
#include "Params.h"
#include "SeqDoc.h"
#include "Settings.h"

#include <atomic>
#include <map>
#include <mutex>
#include <string>

START_NAMESPACE_DISTRHO

enum ProbeStates { kStatePatch = 0, kStateName, kStateUiBackground, kStateUiOptions, kStateSequence, kStateCount };

// sequencer commands from the editor
enum SeqCommand { kSeqCmdPlay = 0, kSeqCmdPattern, kSeqCmdSongStep };

class ProbePlugin : public Plugin
{
public:
    ProbePlugin();
    ~ProbePlugin() override;

    // ---- direct access API used by the UI (main thread)
    probe::Patch currentPatch() const;                 // sound as the host sees it (params + extra data)
    // NEW / LOAD / factory sound from the UI; fullReset (NEW) also silences everything that still sounds
    void uiLoadPatch(const probe::Patch& p, bool fullReset = false);
    void uiSetMwaBlock(int block, const int32_t* data); // additive editor edits
    void uiSetName(const char* name);
    std::string uiGetName() const;
    void uiSendMidi(uint8_t s, uint8_t d1, uint8_t d2);  // on-screen keyboard
    void uiPanic();
    String uiGetBackground() const;
    std::string uiGetOptions() const;
    void uiSetBackground(const char* name);
    float uiTakePeak() { return fPeak.exchange(0.0f, std::memory_order_relaxed); }   // max since last call
    float uiParamValue(int index) const { return fValues[index].load(std::memory_order_relaxed); }
    int uiParamDefault(int index) const { return defaultValue(index); }
    int uiLeds() const { return fLeds.load(std::memory_order_relaxed); }
    void uiHeldNotes(uint32_t bits[4]) const {
        for (int i = 0; i < 4; i++) bits[i] = fHeld[i].load(std::memory_order_relaxed);
    }
    uint32_t uiPatchSerial() const { return fPatchSerial.load(std::memory_order_acquire); }
    double uiSampleRate() const { return getSampleRate(); }
    // PARM preferences (host buffer, output clip, delay smoothing, DC protection): not host-settable
    void uiSetGlobalPrefs(const probe::EngineSettings& s);

    // sequencer: the editor works on a copy of the document and sends it back after each edit
    probe::SeqDoc uiSeqDoc() const;
    uint32_t uiSeqSerial() const { return fSeqSerial.load(std::memory_order_acquire); }  // replaced from outside
    void uiSeqSet(const probe::SeqDoc& d);
    void uiSeqCommand(int cmd, int arg);
    probe::SeqStatus uiSeqStatus() const;
    double uiHostTempo() const { return fHostBpm.load(std::memory_order_relaxed); }      // 0 = unknown
    bool uiHostPlaying() const { return fHostPlaying.load(std::memory_order_relaxed); }

    // WAVE button: capture of the output (audio thread -> lock-free ring -> UI thread -> file)
    void uiRecordStart();
    void uiRecordStop() { fRecording.store(false, std::memory_order_release); }
    bool uiRecording() const { return fRecording.load(std::memory_order_acquire); }
    uint32_t uiRecordRead(float* interleaved, uint32_t maxFrames);   // returns frames copied
    bool uiRecordOverflowed() { return fRecOverflow.exchange(false); }

protected:
    const char* getLabel() const override { return "PROBE"; }
    const char* getDescription() const override;
    const char* getMaker() const override { return "PROBE port (orig. Synoptic)"; }   // no colon (AU names are "maker: name"), fits VST2's 31 characters
    const char* getHomePage() const override { return "https://github.com/DISTRHO/DPF"; }
    const char* getLicense() const override { return "Proprietary original; port for personal use"; }
    uint32_t getVersion() const override { return d_version(1, 5, 7); }   // PROBE 1.5 CLv7
    int64_t getUniqueId() const override { return d_cconst('P', 'r', '1', '5'); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override;
    void initParameter(uint32_t index, Parameter& parameter) override;
    void initProgramName(uint32_t index, String& programName) override;
    void initState(uint32_t index, State& state) override;

    float getParameterValue(uint32_t index) const override;
    void setParameterValue(uint32_t index, float value) override;
    void loadProgram(uint32_t index) override;
    String getState(const char* key) const override;
    void setState(const char* key, const char* value) override;

    void activate() override;
    void sampleRateChanged(double newSampleRate) override;
    void run(const float** inputs, float** outputs, uint32_t frames,
             const MidiEvent* midiEvents, uint32_t midiEventCount) override;

private:
    int defaultValue(int index) const;
    void applyParameter(int index, int value);
    void applyPatchFromMainThread(const probe::Patch& p, bool updateParams);
    void postSequence(const probe::SeqDoc& d, int arm = -1);   // main thread -> audio thread (arm: play mode)
    void applySequenceMailbox();                        // audio thread
    probe::Transport hostTransport() const;

    probe::Synth fSynth;
    probe::Patch fDefault;
    probe::EngineSettings fSettings;                    // the user's PARM settings (defaults of new instances)

    // parameter values as seen by the host
    std::atomic<float> fValues[probe::kParamCount];
    std::atomic<bool> fDirty[probe::kParamCount];
    std::atomic<bool> fAnyDirty{false};
    bool fNeedFullSync = true;
    uint32_t fPrefsGen = 0;                             // process-wide PARM preferences last applied
    std::atomic<bool> fReportPrefs{false};              // tell the host the preferences in use

    // sound data that is not exposed as parameters (main-thread copy)
    mutable std::mutex fShadowMutex;
    probe::Patch fShadow;
    std::string fUiBackground = "default";
    std::string fUiOptions;            // "led=0;draw=0" (PARM display / drawing options)
    std::atomic<uint32_t> fPatchSerial{1};

    // main -> audio thread mailboxes
    std::mutex fPendingMutex;
    probe::Patch fPending;
    std::atomic<bool> fHasPending{false};
    bool fPendingReset = false;                         // guarded by fPendingMutex
    int fLastHostProgram = -1;                          // program last chosen by the host (see loadProgram)
    bool fMwaPending[4] = {false, false, false, false};
    int32_t fMwaData[4][probe::MWA::SIZE];
    std::atomic<bool> fHasMwaPending{false};

    static constexpr int kUiMidiCap = 256;
    std::mutex fUiMidiMutex;
    uint8_t fUiMidi[kUiMidiCap][3];
    std::atomic<int> fUiMidiCount{0};                   // written under fUiMidiMutex, peeked without it

    // sequencer: document (main thread), mailbox to the audio thread, commands, status
    mutable std::mutex fSeqMutex;
    probe::SeqDoc fSeqDoc;
    std::atomic<uint32_t> fSeqSerial{1};
    std::mutex fSeqMbMutex;
    probe::seq::Song fSeqMbSong;
    const probe::seq::Sample* fSeqMbSamples[probe::seq::kTracks] = {};
    int32_t fSeqMbTabs[probe::seq::kTabs + 1][probe::F::NUM];
    bool fSeqMbTabValid[probe::seq::kTabs + 1] = {};
    uint32_t fSeqMbTabGen[probe::seq::kTabs + 1] = {};
    uint32_t fSeqMbSerial = 0;
    int fSeqMbArm = -1;                                 // play mode to set with the song (state restore)
    std::atomic<bool> fSeqMbPending{false};
    uint32_t fSeqPostSerial = 0;                        // main thread
    std::atomic<uint32_t> fSeqAck{0};                   // last snapshot the audio thread installed
    uint32_t fSeqAudioTabGen[probe::seq::kTabs + 1];    // audio thread
    bool fSeqAudioTabValid[probe::seq::kTabs + 1];
    // samples handed to the audio thread stay alive until it has moved past them
    std::map<const probe::seq::Sample*, std::pair<uint32_t, std::shared_ptr<const probe::seq::Sample>>> fSeqRefs;
    std::mutex fSeqCmdMutex;
    struct SeqCmd { int cmd, arg; };
    SeqCmd fSeqCmds[64];
    std::atomic<int> fSeqCmdCount{0};                   // written under fSeqCmdMutex, peeked without it
    std::atomic<int> fSeqStMode{0}, fSeqStPattern{0}, fSeqStQueued{-1}, fSeqStStep{-1}, fSeqStSongStep{1};
    std::atomic<bool> fSeqStRunning{false};
    std::atomic<double> fHostBpm{0.0};
    std::atomic<bool> fHostPlaying{false};

    // audio -> UI
    std::atomic<float> fPeak{0.0f};
    std::atomic<int> fLeds{0};
    std::atomic<uint32_t> fHeld[4];
    int fLastArpCount = -1;
    bool fArpDirty = false;
    uint32_t fLastLatency = 0;
    // CPU LED (the original polled KERNEL\CPUUsage every 170 blocks: <60% green, <80% yellow, else red);
    // here it shows the share of the real-time budget spent in this plugin
    double fBusySeconds = 0.0, fAudioSeconds = 0.0;
    int fCpuState = 0;

    // output capture ring (stereo interleaved)
    static constexpr uint32_t kRecFrames = 1u << 19;
    float* fRecBuf = nullptr;
    std::atomic<uint32_t> fRecWrite{0}, fRecRead{0};
    std::atomic<bool> fRecording{false}, fRecOverflow{false};


    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProbePlugin)
};

END_NAMESPACE_DISTRHO
