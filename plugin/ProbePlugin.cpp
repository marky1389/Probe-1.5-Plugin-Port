// PROBE 1.5 plugin - DSP side (DPF)
#include "DistrhoPlugin.hpp"
#include "DistrhoPluginUtils.hpp"
#include "extra/Base64.hpp"
#include "ProbePlugin.hpp"
#include "FactoryData.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#if defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
# include <xmmintrin.h>
# define PROBE_HAVE_SSE 1
#elif defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
# define PROBE_HAVE_ARM_FZ 1   // Apple Silicon: FPCR.FZ is the counterpart of SSE's FTZ + DAZ
#endif

START_NAMESPACE_DISTRHO

using namespace probe;

// --------------------------------------------------------------------------------------------------------------------

static int checkedRate(double rate)
{
    return rate >= 8000.0 && rate <= 1536000.0 ? (int)std::lround(rate) : 44100;
}

ProbePlugin::ProbePlugin()
    : Plugin(kParamCount, 1 + factorySoundCount(), kStateCount),
      fSynth(checkedRate(getSampleRate()))
{
    // the PARM settings the user chose last are the defaults of every new PROBE
    fSettings = readEngineSettings();
    fDefault.setDefault();
    fDefault.name = "Untitled";
    fShadow = fDefault;
    for (int i = 0; i < kParamCount; i++) {
        fValues[i].store((float)defaultValue(i));
        fDirty[i].store(false);
    }
    fSynth.setPolyphony(fSettings.polyphony);
    fSynth.setOutputClip(fSettings.outputClip);
    fSynth.setLookahead(!fSettings.lowLatency);
    fSynth.setDelayGlide(fSettings.delayGlide);
    fSynth.setVcoPan(fSettings.vcoPan);
    fSynth.setDcBlock(fSettings.dcBlock);
    fSynth.setArpHost(fSettings.arpHost);
    fSynth.setPolyMode(fSettings.polyMode);
    fPrefsGen = globalPrefsGeneration();
    fSynth.loadPatch(fShadow);
    for (int k = 0; k <= seq::kTabs; k++) { fSeqAudioTabGen[k] = 0; fSeqAudioTabValid[k] = false; fSeqMbTabGen[k] = 0; }
    fLastLatency = (uint32_t)fSynth.latency();
    setLatency(fLastLatency);
    for (int i = 0; i < 4; i++) fHeld[i].store(0);
    fRecBuf = new float[kRecFrames * 2]();
}

ProbePlugin::~ProbePlugin()
{
    fRecording.store(false);
    delete[] fRecBuf;
}

int ProbePlugin::defaultValue(int index) const
{
    const ParamInfo& pi = paramInfo(index);
    switch (pi.kind) {
    case kGlobalTune: return 0;
    case kPolyphony: return fSettings.polyphony;
    case kLowLatency: return fSettings.lowLatency ? 1 : 0;
    case kOutputClip: return fSettings.outputClip ? 1 : 0;
    case kDelayGlide: return fSettings.delayGlide ? 1 : 0;
    case kVcoPanOn: return fSettings.vcoPan ? 1 : 0;
    case kDcBlock: return fSettings.dcBlock ? 1 : 0;
    case kArpSync: return fSettings.arpHost ? 1 : 0;
    case kPolyMode: return fSettings.polyMode ? 1 : 0;
    default: return paramGet(fDefault, index);
    }
}

// --------------------------------------------------------------------------------------------------------------------
// information

const char* ProbePlugin::getDescription() const
{
    return "PROBE 1.5 CLv10 - port of Synoptic PROBE 1.5 (1998): 3 VCOs with additive synthesis, 2 multimode VCFs, "
           "2 LFOs, 2 ADSRs, 4 modulation links, noise, arpeggiator, distortion, delay, reverb and the "
           "17-track step sequencer.";
}

void ProbePlugin::initAudioPort(bool input, uint32_t index, AudioPort& port)
{
    port.groupId = kPortGroupStereo;
    Plugin::initAudioPort(input, index, port);
}

void ProbePlugin::initParameter(uint32_t index, Parameter& p)
{
    const ParamInfo& pi = paramInfo((int)index);
    p.hints = kParameterIsInteger;
    if (pi.automatable) p.hints |= kParameterIsAutomatable;
    if (pi.labels != nullptr && pi.minimum == 0 && pi.maximum == 1) p.hints |= kParameterIsBoolean;
    p.name = pi.name;
    p.shortName = pi.shortName;
    p.symbol = pi.symbol;
    p.unit = pi.unit;
    p.ranges.min = (float)pi.minimum;
    p.ranges.max = (float)pi.maximum;
    p.ranges.def = (float)defaultValue((int)index);
    if (pi.labels != nullptr) {
        const int n = pi.maximum - pi.minimum + 1;
        ParameterEnumerationValue* const values = new ParameterEnumerationValue[n];
        for (int k = 0; k < n; k++) {
            values[k].value = (float)(pi.minimum + k);
            values[k].label = pi.labels[k];
        }
        p.enumValues.count = (uint8_t)n;
        p.enumValues.restrictedMode = true;
        p.enumValues.values = values;
    }
}

void ProbePlugin::initProgramName(uint32_t index, String& name)
{
    if (index == 0) name = "Init (new sound)";
    else name = factorySound((int)index - 1).name;
}

void ProbePlugin::initState(uint32_t index, State& state)
{
    switch (index) {
    case kStatePatch:
        state.key = "patch";
        state.label = "Sound";
        state.hints = kStateIsBase64Blob | kStateIsOnlyForDSP;
        break;
    case kStateName:
        state.key = "name";
        state.label = "Sound name";
        state.defaultValue = "Untitled";
        state.hints = kStateIsHostReadable;
        break;
    case kStateUiBackground:
        state.key = "ui_background";
        state.label = "Panel background";
        state.defaultValue = "default";
        state.hints = 0;
        break;
    case kStateUiOptions:
        state.key = "ui_options";
        state.label = "Panel options";
        state.defaultValue = "";
        state.hints = 0;
        break;
    case kStateSequence:
        state.key = "sequence";
        state.label = "Sequencer";
        state.defaultValue = "";
        state.hints = kStateIsBase64Blob | kStateIsOnlyForDSP;
        break;
    }
}

// --------------------------------------------------------------------------------------------------------------------
// parameters

float ProbePlugin::getParameterValue(uint32_t index) const
{
    return index < kParamCount ? fValues[index].load(std::memory_order_relaxed) : 0.f;
}

void ProbePlugin::setParameterValue(uint32_t index, float value)
{
    if (index >= kParamCount) return;
    const ParamInfo& pi = paramInfo((int)index);
    if (!std::isfinite(value)) return;
    int v = (int)std::lround(std::clamp(value, (float)pi.minimum, (float)pi.maximum));
    if (isGlobalPrefKind(pi.kind)) {
        // the user's preferences (PARM): a project or the host does not change them; the host is told
        // the value in use again
        if (v != (int)std::lround(fValues[index].load(std::memory_order_relaxed)))
            fReportPrefs.store(true, std::memory_order_release);
        return;
    }
    fValues[index].store((float)v, std::memory_order_relaxed);
    fDirty[index].store(true, std::memory_order_release);
    fAnyDirty.store(true, std::memory_order_release);
}

// --------------------------------------------------------------------------------------------------------------------
// programs and state

static bool decodePatch(const uint8_t* data, size_t size, Patch& out)
{
    std::string err;
    Patch p;
    if (!p.loadPSF(data, size, &err)) return false;
    out = p;
    return true;
}

void ProbePlugin::applyPatchFromMainThread(const Patch& p, bool updateParams)
{
    const std::lock_guard<std::mutex> shadow(fShadowMutex);
    fShadow = p;
    if (updateParams) {
        for (int i = 0; i < kParamCount; i++) {
            const ParamInfo& pi = paramInfo(i);
            if (isGlobalKind(pi.kind))
                continue;
            fValues[i].store((float)std::clamp(paramGet(p, i), pi.minimum, pi.maximum), std::memory_order_relaxed);
            fDirty[i].store(false, std::memory_order_relaxed);
        }
    }
    {
        const std::lock_guard<std::mutex> lk(fPendingMutex);
        // A full load supersedes earlier additive edits. Later edits share this mailbox.
        for (bool& pending : fMwaPending) pending = false;
        fHasMwaPending.store(false, std::memory_order_relaxed);
        fPending = p;
        fHasPending.store(true, std::memory_order_release);
    }
    fPatchSerial.fetch_add(1, std::memory_order_release);
}

void ProbePlugin::loadProgram(uint32_t index)
{
    // Some hosts send the program again with the same value (e.g. after restoring a project or when the
    // transport starts); reloading it would throw away the edits made since, including a NEW or a sound
    // picked in PROBE's own list. Only a program that differs from the host's last one is loaded.
    if (index > (uint32_t)factorySoundCount() || (int)index == fLastHostProgram) return;
    fLastHostProgram = (int)index;
    Patch p;
    if (index == 0) {
        p = fDefault;
        p.name = "Untitled";
    } else {
        const FactoryItem& it = factorySound((int)index - 1);
        if (!decodePatch(it.data, it.size, p)) return;
        p.name = it.name;
    }
    applyPatchFromMainThread(p, true);
}

Patch ProbePlugin::currentPatch() const
{
    Patch p;
    {
        const std::lock_guard<std::mutex> lk(fShadowMutex);
        p = fShadow;
    }
    for (int i = 0; i < kParamCount; i++) {
        const ParamInfo& pi = paramInfo(i);
        if (isGlobalKind(pi.kind))
            continue;
        paramSet(p, i, (int)std::lround(fValues[i].load(std::memory_order_relaxed)));
    }
    return p;
}

String ProbePlugin::getState(const char* key) const
{
    if (std::strcmp(key, "patch") == 0) {
        const Patch p = currentPatch();
        const std::vector<uint8_t> data = p.savePSF();
        return String::asBase64(data.data(), data.size());
    }
    if (std::strcmp(key, "name") == 0) {
        const std::lock_guard<std::mutex> lk(fShadowMutex);
        return String(fShadow.name.c_str());
    }
    if (std::strcmp(key, "ui_background") == 0) {
        const std::lock_guard<std::mutex> lk(fShadowMutex);
        return String(fUiBackground.c_str());
    }
    if (std::strcmp(key, "ui_options") == 0) {
        const std::lock_guard<std::mutex> lk(fShadowMutex);
        return String(fUiOptions.c_str());
    }
    if (std::strcmp(key, "sequence") == 0) {
        std::vector<uint8_t> data;
        {
            const std::lock_guard<std::mutex> lk(fSeqMutex);
            if (fSeqDoc.empty()) return String();
            SeqDoc d = fSeqDoc;
            // HOST mode: whether PLAY / SONG PLAY is pressed, so the project starts with the host again
            d.armed = 0;
            if (d.song.sync != 0) {
                const std::lock_guard<std::mutex> mb(fSeqMbMutex);
                d.armed = fSeqMbArm >= 0 ? fSeqMbArm : fSeqStMode.load(std::memory_order_relaxed);
                for (int k = 0; k < fSeqCmdCount.load(std::memory_order_relaxed); ++k)
                    if (fSeqCmds[k].cmd == kSeqCmdPlay) d.armed = fSeqCmds[k].arg;
            }
            data = d.serialize();
        }
        return String::asBase64(data.data(), data.size());
    }
    return String();
}

void ProbePlugin::setState(const char* key, const char* value)
{
    if (std::strcmp(key, "patch") == 0) {
        const std::vector<uint8_t> data = d_getChunkFromBase64String(value);
        Patch p;
        if (data.empty() || !decodePatch(data.data(), data.size(), p)) return;
        {
            const std::lock_guard<std::mutex> lk(fShadowMutex);
            p.name = fShadow.name;
        }
        applyPatchFromMainThread(p, true);
        return;
    }
    if (std::strcmp(key, "name") == 0) {
        {
            const std::lock_guard<std::mutex> lk(fShadowMutex);
            fShadow.name = value;
        }
        fPatchSerial.fetch_add(1, std::memory_order_release);
        return;
    }
    if (std::strcmp(key, "ui_background") == 0) {
        const std::lock_guard<std::mutex> lk(fShadowMutex);
        fUiBackground = value;
        return;
    }
    if (std::strcmp(key, "ui_options") == 0) {
        const std::lock_guard<std::mutex> lk(fShadowMutex);
        fUiOptions = value;
        return;
    }
    if (std::strcmp(key, "sequence") == 0) {
        // Parse outside the audio mailbox. A failed nonempty restore leaves the live document intact.
        SeqDoc d;
        if (value && value[0]) {
            const std::vector<uint8_t> data = d_getChunkFromBase64String(value);
            if (data.empty() || !d.deserialize(data.data(), data.size(), nullptr)) return;
        } else {
            d.clearAll();
        }
        const std::lock_guard<std::mutex> lk(fSeqMutex);
        for (int k = 0; k <= seq::kTabs; ++k) d.tabGen[k] = fSeqDoc.tabGen[k] + 1;
        fSeqDoc = d;
        postSequence(d, d.song.sync != 0 ? d.armed : 0);
        fSeqSerial.fetch_add(1, std::memory_order_release);
        return;
    }
}

// --------------------------------------------------------------------------------------------------------------------
// direct access helpers for the UI (non-parameter sound data)

void ProbePlugin::uiLoadPatch(const Patch& p, bool fullReset)
{
    if (fullReset) {
        const std::lock_guard<std::mutex> lk(fPendingMutex);
        fPendingReset = true;
    }
    applyPatchFromMainThread(p, true);
}

void ProbePlugin::uiSetMwaBlock(int block, const int32_t* data)
{
    if (!data || (block != F::MWA_VCO1 && block != F::MWA_VCO2 &&
                  block != F::MWA_LFO1 && block != F::MWA_LFO2)) return;
    const std::lock_guard<std::mutex> shadow(fShadowMutex);
    memcpy(&fShadow.v[block], data, sizeof(int32_t) * MWA::SIZE);
    const std::lock_guard<std::mutex> lk(fPendingMutex);
    fMwaPending[block == F::MWA_VCO1 ? 0 : block == F::MWA_VCO2 ? 1 : block == F::MWA_LFO1 ? 2 : 3] = true;
    memcpy(&fMwaData[block == F::MWA_VCO1 ? 0 : block == F::MWA_VCO2 ? 1 : block == F::MWA_LFO1 ? 2 : 3][0], data,
           sizeof(int32_t) * MWA::SIZE);
    fHasMwaPending.store(true, std::memory_order_release);
}

void ProbePlugin::uiSetName(const char* name)
{
    {
        const std::lock_guard<std::mutex> lk(fShadowMutex);
        fShadow.name = name;
    }
    fPatchSerial.fetch_add(1, std::memory_order_release);
}

void ProbePlugin::uiSendMidi(uint8_t s, uint8_t d1, uint8_t d2)
{
    const std::lock_guard<std::mutex> lk(fUiMidiMutex);
    const int n = fUiMidiCount.load(std::memory_order_relaxed);
    if (n >= kUiMidiCap) {
        // The on-screen keyboard may fill the queue while playback is suspended.
        // Replace the backlog with all-sound-off and controller reset.
        fUiMidi[0][0] = 0xb0; fUiMidi[0][1] = 120; fUiMidi[0][2] = 0;
        fUiMidi[1][0] = 0xb0; fUiMidi[1][1] = 121; fUiMidi[1][2] = 0;
        fUiMidiCount.store(2, std::memory_order_release);
    } else {
        fUiMidi[n][0] = s; fUiMidi[n][1] = d1; fUiMidi[n][2] = d2;
        fUiMidiCount.store(n + 1, std::memory_order_release);
    }
}

void ProbePlugin::uiPanic()
{
    uiSendMidi(0xB0, 120, 0);
    uiSendMidi(0xB0, 121, 0);
}

String ProbePlugin::uiGetBackground() const
{
    const std::lock_guard<std::mutex> lk(fShadowMutex);
    return String(fUiBackground.c_str());
}

std::string ProbePlugin::uiGetOptions() const
{
    const std::lock_guard<std::mutex> lk(fShadowMutex);
    return fUiOptions;
}

void ProbePlugin::uiSetBackground(const char* name)
{
    const std::lock_guard<std::mutex> lk(fShadowMutex);
    fUiBackground = name;
}

std::string ProbePlugin::uiGetName() const
{
    const std::lock_guard<std::mutex> lk(fShadowMutex);
    return fShadow.name;
}

void ProbePlugin::uiRecordStart()
{
    fRecording.store(false, std::memory_order_release);
    fRecRead.store(fRecWrite.load(std::memory_order_acquire), std::memory_order_release);
    fRecOverflow.store(false);
    fRecording.store(true, std::memory_order_release);
}

uint32_t ProbePlugin::uiRecordRead(float* dst, uint32_t maxFrames)
{
    const uint32_t r = fRecRead.load(std::memory_order_relaxed);
    const uint32_t w = fRecWrite.load(std::memory_order_acquire);
    uint32_t n = w - r;
    if (n > maxFrames) n = maxFrames;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t k = (r + i) & (kRecFrames - 1);
        dst[2 * i] = fRecBuf[2 * k];
        dst[2 * i + 1] = fRecBuf[2 * k + 1];
    }
    fRecRead.store(r + n, std::memory_order_release);
    return n;
}

// --------------------------------------------------------------------------------------------------------------------
// sequencer

SeqDoc ProbePlugin::uiSeqDoc() const
{
    const std::lock_guard<std::mutex> lk(fSeqMutex);
    return fSeqDoc;
}

void ProbePlugin::uiSeqSet(const SeqDoc& d)
{
    const std::lock_guard<std::mutex> lk(fSeqMutex);
    fSeqDoc = d;
    postSequence(d);
}

void ProbePlugin::uiSeqCommand(int cmd, int arg)
{
    const std::lock_guard<std::mutex> lk(fSeqMbMutex);
    const int n = fSeqCmdCount.load(std::memory_order_relaxed);
    // Preserve the most recent command even if the host is suspended during many edits.
    const int slot = std::min(n, (int)(sizeof(fSeqCmds) / sizeof(fSeqCmds[0])) - 1);
    fSeqCmds[slot] = SeqCmd{cmd, arg};
    fSeqCmdCount.store(slot + 1, std::memory_order_release);
}

SeqStatus ProbePlugin::uiSeqStatus() const
{
    SeqStatus s;
    s.mode = fSeqStMode.load(std::memory_order_relaxed);
    s.running = fSeqStRunning.load(std::memory_order_relaxed);
    s.pattern = fSeqStPattern.load(std::memory_order_relaxed);
    s.queued = fSeqStQueued.load(std::memory_order_relaxed);
    s.step = fSeqStStep.load(std::memory_order_relaxed);
    s.songStep = fSeqStSongStep.load(std::memory_order_relaxed);
    const double bpm = fHostBpm.load(std::memory_order_relaxed);
    s.hostTempo = bpm > 0.0 ? (int)std::lround(std::max(1.0, std::min(999.0, bpm))) : 0;
    return s;
}

void ProbePlugin::postSequence(const SeqDoc& d, int arm)
{
    // main thread: a plain copy for the audio thread (picked up at the start of a process call)
    uint32_t serial;
    {
        const std::lock_guard<std::mutex> lk(fSeqMbMutex);
        fSeqMbSong = d.song;
        for (int t = 0; t < seq::kTracks; t++) fSeqMbSamples[t] = d.samples[t].get();
        for (int k = 2; k <= seq::kTabs; k++) {
            fSeqMbTabValid[k] = d.tabLoaded[k];
            fSeqMbTabGen[k] = d.tabGen[k];
            if (d.tabLoaded[k]) std::memcpy(fSeqMbTabs[k], d.tabs[k].v, sizeof(fSeqMbTabs[k]));
        }
        serial = ++fSeqPostSerial;
        fSeqMbSerial = serial;
        if (arm >= 0) {
            fSeqMbArm = arm;
            fSeqMbPattern = d.pattern;
            fSeqMbStep = d.songStep;
            fSeqCmdCount.store(0, std::memory_order_relaxed); // commands for the old document
        }
        fSeqMbPending.store(true, std::memory_order_release);
    }
    // keep every sample of this snapshot alive until the audio thread has installed a later one
    for (int t = 0; t < seq::kTracks; t++)
        if (d.samples[t]) fSeqRefs[d.samples[t].get()] = std::make_pair(serial, d.samples[t]);
    const uint32_t ack = fSeqAck.load(std::memory_order_acquire);
    for (auto it = fSeqRefs.begin(); it != fSeqRefs.end();) {
        if (it->second.first < ack) it = fSeqRefs.erase(it);
        else ++it;
    }
}

void ProbePlugin::applySequenceMailbox()
{
    // audio thread
    // run() holds the mailbox while applying the document and its ordered commands.
    if (!fSeqMbPending.load(std::memory_order_relaxed)) return;
    fSynth.seqSetSong(fSeqMbSong);
    for (int t = 0; t < seq::kTracks; t++) fSynth.seqSetSample(t, fSeqMbSamples[t]);
    for (int k = 2; k <= seq::kTabs; k++) {
        if (fSeqMbTabValid[k] == fSeqAudioTabValid[k] && fSeqMbTabGen[k] == fSeqAudioTabGen[k]) continue;
        fSynth.seqSetTabSound(k, fSeqMbTabValid[k] ? fSeqMbTabs[k] : nullptr);
        fSeqAudioTabValid[k] = fSeqMbTabValid[k];
        fSeqAudioTabGen[k] = fSeqMbTabGen[k];
    }
    if (fSeqMbArm >= 0) {
        fSynth.seqPlay(0);
        fSynth.seqSelectPattern(fSeqMbPattern);
        fSynth.seqSetSongStep(fSeqMbStep);
        if (fSeqMbArm > 0) fSynth.seqPlay(fSeqMbArm, false);
        fSeqMbArm = -1;
    }
    fSeqAck.store(fSeqMbSerial, std::memory_order_release);
    fSeqMbPending.store(false, std::memory_order_relaxed);
}

Transport ProbePlugin::hostTransport() const
{
    // DPF hands the host position over as bar / beat / tick; this undoes its conversion
    const TimePosition& tp = getTimePosition();
    Transport t;
    t.playing = tp.playing;
    t.bpm = tp.bbt.beatsPerMinute > 1.0 && tp.bbt.beatsPerMinute <= 9999.0 ? tp.bbt.beatsPerMinute : 120.0;
    t.valid = tp.bbt.valid;
    if (!tp.bbt.valid) return t;
    const double tpb = tp.bbt.ticksPerBeat > 0.0 ? tp.bbt.ticksPerBeat : 1920.0;
    const double num = tp.bbt.beatsPerBar > 0.0f ? (double)tp.bbt.beatsPerBar : 4.0;
    const double den = tp.bbt.beatType > 0.0f ? (double)tp.bbt.beatType : 4.0;
    const double inBar = (double)(tp.bbt.beat - 1) + tp.bbt.tick / tpb;   // beats of the time signature
    if (std::strcmp(getPluginFormatName(), "CLAP") == 0) {
        t.ppq = (double)(tp.bbt.bar - 1) * num + inBar;                 // CLAP: beats are quarter notes
    } else {
        double perBar = (double)(int)(num * 4.0 / den);                  // as DPF computes it (integer,
        if (perBar < 1.0) perBar = 1.0;                                  // at least 1)
        t.ppq = (double)(tp.bbt.bar - 1) * perBar + inBar * perBar / num;
    }
    return t;
}

// --------------------------------------------------------------------------------------------------------------------
// processing

void ProbePlugin::activate()
{
    const int fs = checkedRate(getSampleRate());
    if (fs != fSynth.sampleRate()) {
        fSynth.setSampleRate(fs);
        fNeedFullSync = true;
    }
    fSynth.reset();
    const uint32_t lat = (uint32_t)fSynth.latency();
    if (lat != fLastLatency) { fLastLatency = lat; setLatency(lat); }
}

void ProbePlugin::sampleRateChanged(double newSampleRate)
{
    fSynth.setSampleRate(checkedRate(newSampleRate));
    fNeedFullSync = true;
}

void ProbePlugin::applyParameter(int i, int v)
{
    const ParamInfo& pi = paramInfo(i);
    switch (pi.kind) {
    case kField:
        fSynth.setField(pi.field, v);
        break;
    case kLinkSource:
        for (int s = 0; s < 5; s++) fSynth.setField(F::LINKS + pi.field * LNK::STRIDE + LNK::S_LFO1 + s, v == s + 1 ? 1 : 0);
        break;
    case kLinkMidi:
        for (int s = 0; s < 3; s++) fSynth.setField(F::LINKS + pi.field * LNK::STRIDE + LNK::M_CTL1 + s, v == s + 1 ? 1 : 0);
        break;
    case kLinkDest:
        fSynth.setField(F::LINKS + pi.field * LNK::STRIDE + LNK::D_VCO1 + pi.sub, v ? 1 : 0);
        break;
    case kGlobalTune:
        fSynth.gtune = v;
        break;
    case kPolyphony:
        fSynth.setPolyphony(v);
        break;
    case kLowLatency:
        if (fSynth.lookaheadMode() == (v != 0)) fSynth.setLookahead(v == 0);
        break;
    case kOutputClip:
        fSynth.setOutputClip(v != 0);
        break;
    case kDelayGlide:
        if (fSynth.delayGlideOn() != (v != 0)) fSynth.setDelayGlide(v != 0);
        break;
    case kVcoPanOn:
        fSynth.setVcoPan(v != 0);
        break;
    case kDcBlock:
        fSynth.setDcBlock(v != 0);
        break;
    case kArpSync:
        fSynth.setArpHost(v != 0);
        break;
    case kPolyMode:
        fSynth.setPolyMode(v != 0);
        break;
    }
}

void ProbePlugin::uiSetGlobalPrefs(const EngineSettings& s)
{
    // PARM in this editor: the preferences go to this PROBE at once (the others follow through the
    // process-wide generation, see run())
    const int vals[4] = {s.lowLatency ? 1 : 0, s.outputClip ? 1 : 0, s.delayGlide ? 1 : 0, s.dcBlock ? 1 : 0};
    const int idx[4] = {kParamLowLatency, kParamOutputClip, kParamDelayGlide, kParamDcBlock};
    bool changed = false;
    for (int k = 0; k < 4; k++) {
        if ((int)std::lround(fValues[idx[k]].load(std::memory_order_relaxed)) == vals[k]) continue;
        fValues[idx[k]].store((float)vals[k], std::memory_order_relaxed);
        fDirty[idx[k]].store(true, std::memory_order_release);
        fAnyDirty.store(true, std::memory_order_release);
        changed = true;
    }
    fSettings.lowLatency = s.lowLatency;
    fSettings.outputClip = s.outputClip;
    fSettings.delayGlide = s.delayGlide;
    fSettings.dcBlock = s.dcBlock;
    if (changed) fReportPrefs.store(true, std::memory_order_release);
}

void ProbePlugin::run(const float**, float** outputs, uint32_t frames, const MidiEvent* midiEvents, uint32_t midiEventCount)
{
    if (!outputs || !outputs[0] || !outputs[1] || frames == 0) return;
    const auto tStart = std::chrono::steady_clock::now();
#ifdef PROBE_HAVE_SSE
    const unsigned int oldCsr = _mm_getcsr();
    _mm_setcsr(oldCsr | 0x8040);   // flush denormals to zero
#elif defined(PROBE_HAVE_ARM_FZ)
    uint64_t oldFpcr = 0;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(oldFpcr));
    __asm__ __volatile__("msr fpcr, %0" :: "r"(oldFpcr | 0x1000000ull));   // flush denormals to zero
    __asm__ __volatile__("isb");
#endif
    // 1) whole-patch loads (programs, state, UI file loads)
    if ((fHasPending.load(std::memory_order_acquire) ||
         fHasMwaPending.load(std::memory_order_acquire)) && fPendingMutex.try_lock()) {
        if (fHasPending.load(std::memory_order_relaxed)) {
            if (fPendingReset) { fSynth.silence(); fPendingReset = false; }
            fSynth.loadPatch(fPending);
            fHasPending.store(false, std::memory_order_relaxed);
            fNeedFullSync = true;
        }
        static const int blocks[4] = {F::MWA_VCO1, F::MWA_VCO2, F::MWA_LFO1, F::MWA_LFO2};
        for (int k = 0; k < 4; k++) {
            if (!fMwaPending[k]) continue;
            for (int j = 0; j < MWA::SIZE; j++) fSynth.setField(blocks[k] + j, fMwaData[k][j]);
            fMwaPending[k] = false;
        }
        fHasMwaPending.store(false, std::memory_order_relaxed);
        fPendingMutex.unlock();
    }
    // 2) parameter changes. PARM preferences changed in another PROBE of this process come first.
    {
        const uint32_t g = globalPrefsGeneration();
        if (g != fPrefsGen) {
            fPrefsGen = g;
            const GlobalPrefs gp = globalPrefs();
            const int vals[4] = {gp.lowLatency ? 1 : 0, gp.outputClip ? 1 : 0, gp.delayGlide ? 1 : 0, gp.dcBlock ? 1 : 0};
            const int idx[4] = {kParamLowLatency, kParamOutputClip, kParamDelayGlide, kParamDcBlock};
            for (int k = 0; k < 4; k++) {
                if ((int)std::lround(fValues[idx[k]].load(std::memory_order_relaxed)) == vals[k]) continue;
                fValues[idx[k]].store((float)vals[k], std::memory_order_relaxed);
                fDirty[idx[k]].store(true, std::memory_order_release);
                fAnyDirty.store(true, std::memory_order_release);
                fReportPrefs.store(true, std::memory_order_release);
            }
        }
    }
    if (fNeedFullSync) {
        fNeedFullSync = false;
        for (int i = 0; i < kParamCount; i++) {
            fDirty[i].store(false, std::memory_order_relaxed);
            applyParameter(i, (int)std::lround(fValues[i].load(std::memory_order_relaxed)));
        }
    } else if (fAnyDirty.exchange(false, std::memory_order_acq_rel)) {
        for (int i = 0; i < kParamCount; i++) {
            if (fDirty[i].exchange(false, std::memory_order_acq_rel))
                applyParameter(i, (int)std::lround(fValues[i].load(std::memory_order_relaxed)));
        }
    }
    const uint32_t lat = (uint32_t)fSynth.latency();
    if (lat != fLastLatency) { fLastLatency = lat; setLatency(lat); }

    // sequencer: song / sounds / samples from the editor, PLAY buttons, host transport
    if ((fSeqMbPending.load(std::memory_order_acquire) ||
         fSeqCmdCount.load(std::memory_order_acquire) > 0) && fSeqMbMutex.try_lock()) {
        applySequenceMailbox();
        const int n = fSeqCmdCount.load(std::memory_order_relaxed);
        for (int k = 0; k < n; k++) {
            const SeqCmd& c = fSeqCmds[k];
            if (c.cmd == kSeqCmdPlay) fSynth.seqPlay(c.arg);
            else if (c.cmd == kSeqCmdPattern) fSynth.seqSelectPattern(c.arg);
            else if (c.cmd == kSeqCmdSongStep) fSynth.seqSetSongStep(c.arg);
        }
        fSeqCmdCount.store(0, std::memory_order_relaxed);
        fSeqStMode.store(fSynth.seqStatus().mode, std::memory_order_relaxed);
        fSeqMbMutex.unlock();
    }
    {
        const Transport tr = hostTransport();
        fSynth.setTransport(tr);
        fHostBpm.store(tr.valid ? tr.bpm : 0.0, std::memory_order_relaxed);
        fHostPlaying.store(tr.valid && tr.playing, std::memory_order_relaxed);
    }

    // 3) MIDI (host events are sample accurate, UI keyboard events go first)
    const uint64_t base = fSynth.hostFrame();
    if (fUiMidiCount.load(std::memory_order_acquire) > 0 && fUiMidiMutex.try_lock()) {
        const int n = fUiMidiCount.load(std::memory_order_relaxed);
        for (int k = 0; k < n; k++) fSynth.queueMidi(base, fUiMidi[k][0], fUiMidi[k][1], fUiMidi[k][2]);
        fUiMidiCount.store(0, std::memory_order_relaxed);
        fUiMidiMutex.unlock();
    }
    for (uint32_t k = 0; k < midiEventCount; k++) {
        const MidiEvent& ev = midiEvents[k];
        if (ev.size < 1 || ev.size > 3) continue;
        const uint8_t* d = ev.data;
#ifdef PROBE_TEST_HOOKS
        // automated tests: CC 119 = 127 on channel 16 dumps the engine's live sound and globals
        if (ev.size == 3 && d[0] == 0xBF && d[1] == 119 && d[2] == 127) {
            if (const char* path = std::getenv("PROBE_TEST_ENGINE_DUMP")) {
                static int dumpNo = 0;
                char fn[1024];
                std::snprintf(fn, sizeof fn, "%s.%d", path, dumpNo++);
                if (FILE* f = std::fopen(fn, "wb")) {
                    std::fwrite(fSynth.patch().v, sizeof(int32_t), F::NUM, f);
                    const int32_t extra[4] = {fSynth.gtune, fSynth.polyphony(), fSynth.lookaheadMode() ? 1 : 0, 0};
                    std::fwrite(extra, sizeof(int32_t), 4, f);
                    std::fclose(f);
                }
            }
            continue;
        }
#endif
        fSynth.queueMidi(base + std::min(ev.frame, frames - 1), d[0], ev.size > 1 ? d[1] : 0, ev.size > 2 ? d[2] : 0);
    }

    // 4) audio
    fSynth.render(outputs[0], outputs[1], (int)frames);

    // Last line of defense at the host boundary, including WAVE capture. The normal
    // ±0.99 engine clip is untouched. Never send invalid floats or >0 dBFS to the host
    // even if a user has turned off the PARM clip and stacked several hot tracks.
    for (int ch = 0; ch < 2; ++ch) {
        for (uint32_t i = 0; i < frames; ++i) {
            float& x = outputs[ch][i];
            if (!std::isfinite(x)) x = 0.f;
            else if (x > 1.f) x = 1.f;
            else if (x < -1.f) x = -1.f;
        }
    }

    // 5) feedback of engine-side sound changes to the host
    int field, value;
    while (fSynth.popFieldChange(field, value)) {
        const int idx = paramIndexForField(field);
        if (idx < 0) continue;
        fValues[idx].store((float)value, std::memory_order_relaxed);
        requestParameterValueChange((uint32_t)idx, (float)value);
    }
    // the PARM preferences in use, after a host or project tried to change them (or PARM did)
    if (fReportPrefs.exchange(false, std::memory_order_acq_rel)) {
        for (const int idx : {(int)kParamLowLatency, (int)kParamOutputClip, (int)kParamDelayGlide, (int)kParamDcBlock})
            requestParameterValueChange((uint32_t)idx, fValues[idx].load(std::memory_order_relaxed));
    }
    // arpeggio recorded from MIDI lives in the sound: mirror it for saving / the UI
    const Patch& ep = fSynth.patch();
    if (ep[F::ARP_COUNT] != fLastArpCount || fArpDirty) {
        if (fShadowMutex.try_lock()) {
            fShadow[F::ARP_COUNT] = ep[F::ARP_COUNT];
            memcpy(&fShadow.v[F::ARP_NOTES_D], &ep.v[F::ARP_NOTES_D], sizeof(int32_t) * 200);
            fShadowMutex.unlock();
            fLastArpCount = ep[F::ARP_COUNT];
            fArpDirty = false;
        } else {
            fArpDirty = true;
        }
    }
    // WAVE capture
    if (fRecording.load(std::memory_order_acquire)) {
        const uint32_t w = fRecWrite.load(std::memory_order_relaxed);
        const uint32_t r = fRecRead.load(std::memory_order_acquire);
        uint32_t n = frames;
        const uint32_t space = kRecFrames - (w - r);
        if (n > space) { n = space; fRecOverflow.store(true, std::memory_order_relaxed); }
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t k = (w + i) & (kRecFrames - 1);
            fRecBuf[2 * k] = outputs[0][i];
            fRecBuf[2 * k + 1] = outputs[1][i];
        }
        fRecWrite.store(w + n, std::memory_order_release);
    }

    // sequencer position for the editor
    {
        const SeqStatus& st = fSynth.seqStatus();
        fSeqStMode.store(st.mode, std::memory_order_relaxed);
        fSeqStRunning.store(st.running, std::memory_order_relaxed);
        fSeqStPattern.store(st.pattern, std::memory_order_relaxed);
        fSeqStQueued.store(st.queued, std::memory_order_relaxed);
        fSeqStStep.store(st.step, std::memory_order_relaxed);
        fSeqStSongStep.store(st.songStep, std::memory_order_relaxed);
    }

    // UI meters / LEDs / keyboard dots
    const float pk = (float)std::min(1.0, fSynth.peak);
    if (pk > fPeak.load(std::memory_order_relaxed)) fPeak.store(pk, std::memory_order_relaxed);
    fSynth.peak = 0.0;
    uint32_t held[4];
    fSynth.heldNotes(held);
    for (int i = 0; i < 4; i++) fHeld[i].store(held[i], std::memory_order_relaxed);

#ifdef PROBE_HAVE_SSE
    _mm_setcsr(oldCsr);
#elif defined(PROBE_HAVE_ARM_FZ)
    __asm__ __volatile__("msr fpcr, %0" :: "r"(oldFpcr));
#endif
    const double fs = getSampleRate();
    fBusySeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count();
    fAudioSeconds += fs > 0.0 ? (double)frames / fs : 0.0;
    if (fAudioSeconds >= 2.0) {
        const double load = 100.0 * fBusySeconds / fAudioSeconds;
        fCpuState = load < 60.0 ? 0 : (load < 80.0 ? 1 : 2);
        fBusySeconds = fAudioSeconds = 0.0;
    }
    fLeds.store((fSynth.lfo1Led ? 1 : 0) | (fSynth.lfo2Led ? 2 : 0) | (fSynth.arpLed ? 4 : 0) |
                (fSynth.arpRunning() ? 8 : 0) | (fSynth.sustainPedal() ? 16 : 0) | (fCpuState << 8),
                std::memory_order_relaxed);
}

// --------------------------------------------------------------------------------------------------------------------

Plugin* createPlugin()
{
    return new ProbePlugin();
}

END_NAMESPACE_DISTRHO
