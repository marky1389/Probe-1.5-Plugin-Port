// Headless synchronous Audio Unit (v2) test host for PROBE on macOS. It loads the .component bundle
// in-process (no system registration needed), and runs the same scripts as host_clap.cpp:
//   render <ms> | midi <hex status> <hex d1> <hex d2> | param <id> <value> | getparam <id> | listparams
//   program <n> | play <bpm> [beats] | stop | locate <beats> | notransport | quiet | save <file> | load <file>
//   restart | mark <text>
// MIDI and parameter changes take effect at the start of the next block, as in host_clap.cpp.
// usage: host_au PROBE.component script out.wav      (PROBE_FS, PROBE_BLOCK as in host_clap)
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct HostTime {
    double fs = 48000.0, bpm = 120.0, beats = 0.0;
    bool playing = false, changed = false, transport = true;
    int64_t sample = 0;
} gT;

OSStatus beatAndTempo(void*, Float64* outBeat, Float64* outTempo)
{
    if (!gT.transport) return kAudioUnitErr_CannotDoInCurrentContext;
    if (outBeat) *outBeat = gT.beats;
    if (outTempo) *outTempo = gT.bpm;
    return noErr;
}

OSStatus musicalTimeLocation(void*, UInt32* outDeltaSampleOffsetToNextBeat, Float32* outNum, UInt32* outDenom,
                             Float64* outDownBeat)
{
    if (!gT.transport) return kAudioUnitErr_CannotDoInCurrentContext;
    if (outDeltaSampleOffsetToNextBeat) {
        const double frac = gT.beats - std::floor(gT.beats);
        *outDeltaSampleOffsetToNextBeat = frac == 0.0 ? 0 : (UInt32)std::lround((1.0 - frac) * 60.0 / gT.bpm * gT.fs);
    }
    if (outNum) *outNum = 4.0f;
    if (outDenom) *outDenom = 4;
    if (outDownBeat) *outDownBeat = std::floor(gT.beats / 4.0) * 4.0;
    return noErr;
}

OSStatus transportState2(void*, Boolean* outIsPlaying, Boolean* outIsRecording, Boolean* outChanged,
                         Float64* outSampleInTimeLine, Boolean* outIsCycling, Float64* outCycleStart, Float64* outCycleEnd)
{
    if (!gT.transport) return kAudioUnitErr_CannotDoInCurrentContext;
    if (outIsPlaying) *outIsPlaying = gT.playing;
    if (outIsRecording) *outIsRecording = false;
    if (outChanged) { *outChanged = gT.changed; gT.changed = false; }
    if (outSampleInTimeLine) *outSampleInTimeLine = gT.beats * 60.0 / gT.bpm * gT.fs;
    if (outIsCycling) *outIsCycling = false;
    if (outCycleStart) *outCycleStart = 0.0;
    if (outCycleEnd) *outCycleEnd = 0.0;
    return noErr;
}

OSStatus transportState1(void* u, Boolean* outIsPlaying, Boolean* outChanged, Float64* outSample, Boolean* outIsCycling,
                         Float64* outCycleStart, Float64* outCycleEnd)
{
    return transportState2(u, outIsPlaying, nullptr, outChanged, outSample, outIsCycling, outCycleStart, outCycleEnd);
}

std::string bundleBinary(const std::string& bundle)
{
    const std::string dir = bundle + "/Contents/MacOS";
    std::string bin;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) if (e->d_name[0] != '.') { bin = dir + "/" + e->d_name; break; }
        closedir(d);
    }
    return bin;
}

bool check(OSStatus st, const char* what)
{
    if (st == noErr) return true;
    fprintf(stderr, "[host] %s failed: %d\n", what, (int)st);
    return false;
}

}   // namespace

int main(int argc, char** argv)
{
    if (argc < 4) { fprintf(stderr, "usage: %s PROBE.component script out.wav\n", argv[0]); return 1; }
    gT.fs = getenv("PROBE_FS") ? atof(getenv("PROBE_FS")) : 48000.0;
    const UInt32 block = getenv("PROBE_BLOCK") ? (UInt32)atoi(getenv("PROBE_BLOCK")) : 256;

    const std::string binary = bundleBinary(argv[1]);
    void* lib = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen %s: %s\n", binary.c_str(), dlerror()); return 1; }
    void* factory = dlsym(lib, "PluginAUFactory");
    if (!factory) { fprintf(stderr, "no PluginAUFactory\n"); return 1; }
    const AudioComponentDescription desc = {kAudioUnitType_MusicDevice, 'Pr15', 'PrbP', 0, 0};
    AudioComponent comp = AudioComponentRegister(&desc, CFSTR("PROBE test: PROBE 1.5"), 0x10506,
                                                 (AudioComponentFactoryFunction)factory);
    if (!comp) { fprintf(stderr, "AudioComponentRegister failed\n"); return 1; }

    AudioUnit au = nullptr;
    auto create = [&]() -> bool {
        if (!check(AudioComponentInstanceNew(comp, &au), "AudioComponentInstanceNew")) return false;
        AudioStreamBasicDescription f = {};
        f.mSampleRate = gT.fs;
        f.mFormatID = kAudioFormatLinearPCM;
        f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
        f.mBytesPerPacket = 4; f.mFramesPerPacket = 1; f.mBytesPerFrame = 4; f.mChannelsPerFrame = 2; f.mBitsPerChannel = 32;
        if (!check(AudioUnitSetProperty(au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &f, sizeof(f)),
                   "StreamFormat")) return false;
        const UInt32 maxFrames = 4096;
        check(AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames,
                                   sizeof(maxFrames)), "MaximumFramesPerSlice");
        HostCallbackInfo cb = {};
        cb.hostUserData = nullptr;
        cb.beatAndTempoProc = beatAndTempo;
        cb.musicalTimeLocationProc = musicalTimeLocation;
        cb.transportStateProc = transportState1;
        cb.transportStateProc2 = transportState2;
        check(AudioUnitSetProperty(au, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &cb, sizeof(cb)),
              "HostCallbacks");
        return check(AudioUnitInitialize(au), "AudioUnitInitialize");
    };
    if (!create()) return 1;

    UInt32 latency = 0;
    {
        Float64 l = 0; UInt32 sz = sizeof(l);
        if (AudioUnitGetProperty(au, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &l, &sz) == noErr)
            latency = (UInt32)std::lround(l * gT.fs);
        UInt32 n = 0; Boolean w = false;
        AudioUnitGetPropertyInfo(au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &n, &w);
        printf("[host] AU latency %u params %u\n", latency, (unsigned)(n / sizeof(AudioUnitParameterID)));
    }

    std::vector<float> outL, outR, bufL(block), bufR(block);
    struct Pending { bool midi; UInt32 a, b, c; AudioUnitParameterID id; float v; };
    std::vector<Pending> pending;

    auto processOne = [&]() {
        for (const Pending& p : pending) {
            if (p.midi) MusicDeviceMIDIEvent(au, p.a, p.b, p.c, 0);
            else AudioUnitSetParameter(au, p.id, kAudioUnitScope_Global, 0, p.v, 0);
        }
        pending.clear();
        struct { AudioBufferList l; AudioBuffer second; } abl;
        abl.l.mNumberBuffers = 2;
        abl.l.mBuffers[0].mNumberChannels = 1; abl.l.mBuffers[0].mDataByteSize = block * 4; abl.l.mBuffers[0].mData = bufL.data();
        abl.second.mNumberChannels = 1; abl.second.mDataByteSize = block * 4; abl.second.mData = bufR.data();
        AudioTimeStamp ts = {};
        ts.mSampleTime = (Float64)gT.sample;
        ts.mFlags = kAudioTimeStampSampleTimeValid;
        AudioUnitRenderActionFlags flags = 0;
        const OSStatus st = AudioUnitRender(au, &flags, &ts, 0, block, &abl.l);
        if (st != noErr) { fprintf(stderr, "[host] render error %d\n", (int)st); std::fill(bufL.begin(), bufL.end(), 0.f); std::fill(bufR.begin(), bufR.end(), 0.f); }
        const float* l = (const float*)abl.l.mBuffers[0].mData;
        const float* r = (const float*)abl.second.mData;
        outL.insert(outL.end(), l, l + block);
        outR.insert(outR.end(), r, r + block);
        gT.sample += block;
        if (gT.playing) gT.beats += (double)block * gT.bpm / (60.0 * gT.fs);
    };
    auto renderMs = [&](double ms) {
        const int64_t n = (int64_t)std::ceil(ms * gT.fs / 1000.0 / block);
        for (int64_t i = 0; i < n; i++) processOne();
    };

    std::ifstream sc(argv[2]);
    std::string line;
    while (std::getline(sc, line)) {
        std::istringstream ss(line);
        std::string cmd; ss >> cmd;
        if (cmd.empty() || cmd[0] == '#') continue;
        printf("[script %ld] %s\n", (long)gT.sample, line.c_str());
        if (cmd == "render") { double ms; ss >> ms; renderMs(ms); }
        else if (cmd == "midi") { unsigned a, b, c; ss >> std::hex >> a >> b >> c; pending.push_back({true, a, b, c, 0, 0.f}); }
        else if (cmd == "param") { unsigned id; double v; ss >> id >> v; pending.push_back({false, 0, 0, 0, id, (float)v}); }
        else if (cmd == "getparam" || cmd == "listparams") {
            std::vector<AudioUnitParameterID> ids;
            if (cmd == "getparam") { unsigned id; ss >> id; ids.push_back(id); }
            else {
                UInt32 sz = 0; Boolean w = false;
                AudioUnitGetPropertyInfo(au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, &w);
                ids.resize(sz / sizeof(AudioUnitParameterID));
                AudioUnitGetProperty(au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &sz);
            }
            for (AudioUnitParameterID id : ids) {
                AudioUnitParameterValue v = 0;
                AudioUnitGetParameter(au, id, kAudioUnitScope_Global, 0, &v);
                AudioUnitParameterInfo info = {}; UInt32 sz = sizeof(info);
                AudioUnitGetProperty(au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &sz);
                char name[256] = "";
                if (info.cfNameString) CFStringGetCString(info.cfNameString, name, sizeof(name), kCFStringEncodingUTF8);
                else std::strncpy(name, info.name, sizeof(name) - 1);
                printf("[param] %u %s = %g (def %g, %g..%g) flags %x\n", (unsigned)id, name, v, info.defaultValue,
                       info.minValue, info.maxValue, (unsigned)info.flags);
                if ((info.flags & kAudioUnitParameterFlag_CFNameRelease) && info.cfNameString) CFRelease(info.cfNameString);
            }
        }
        else if (cmd == "program") {
            int n = 0; ss >> n;
            AUPreset pr = {n, nullptr};
            const OSStatus st = AudioUnitSetProperty(au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof(pr));
            printf("[host] program %d %s\n", n, st == noErr ? "ok" : "FAILED");
        }
        else if (cmd == "play") { ss >> gT.bpm; double b; if (ss >> b) gT.beats = b; gT.playing = true; gT.changed = true; }
        else if (cmd == "stop") { gT.playing = false; gT.changed = true; }
        else if (cmd == "locate") { ss >> gT.beats; gT.changed = true; }
        else if (cmd == "notransport") gT.transport = false;
        else if (cmd == "quiet") {}
        else if (cmd == "save") {
            std::string f; ss >> f;
            CFPropertyListRef pl = nullptr; UInt32 sz = sizeof(pl);
            const OSStatus st = AudioUnitGetProperty(au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &pl, &sz);
            size_t bytes = 0;
            if (st == noErr && pl) {
                if (CFDataRef d = CFPropertyListCreateData(nullptr, pl, kCFPropertyListBinaryFormat_v1_0, 0, nullptr)) {
                    bytes = (size_t)CFDataGetLength(d);
                    std::ofstream o(f, std::ios::binary);
                    o.write((const char*)CFDataGetBytePtr(d), (std::streamsize)bytes);
                    CFRelease(d);
                }
                CFRelease(pl);
            }
            printf("[host] saved %zu bytes (%s)\n", bytes, st == noErr && bytes ? "ok" : "FAILED");
        }
        else if (cmd == "load") {
            std::string f; ss >> f; std::ifstream i(f, std::ios::binary);
            std::vector<char> d((std::istreambuf_iterator<char>(i)), std::istreambuf_iterator<char>());
            OSStatus st = -1;
            if (CFDataRef data = CFDataCreate(nullptr, (const UInt8*)d.data(), (CFIndex)d.size())) {
                if (CFPropertyListRef pl = CFPropertyListCreateWithData(nullptr, data, kCFPropertyListImmutable, nullptr, nullptr)) {
                    st = AudioUnitSetProperty(au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &pl, sizeof(pl));
                    CFRelease(pl);
                }
                CFRelease(data);
            }
            printf("[host] load %s\n", st == noErr ? "ok" : "FAILED");
        }
        else if (cmd == "restart") {
            AudioUnitUninitialize(au);
            AudioComponentInstanceDispose(au);
            au = nullptr;
            if (!create()) { fprintf(stderr, "re-create failed\n"); return 1; }
            printf("[host] new instance\n");
        }
        else if (cmd == "mark") { std::string l; std::getline(ss, l); printf("[mark] frame %ld beats %.4f%s\n", (long)outL.size(), gT.beats, l.c_str()); }
        fflush(stdout);
    }
    AudioUnitUninitialize(au);
    AudioComponentInstanceDispose(au);

    FILE* f = fopen(argv[3], "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", argv[3]); return 1; }
    const uint32_t n = (uint32_t)outL.size();
    auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + n * 8); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(3); w16(2);
    w32((uint32_t)gT.fs); w32((uint32_t)gT.fs * 8); w16(8); w16(32);
    fwrite("data", 1, 4, f); w32(n * 8);
    for (uint32_t i = 0; i < n; i++) { fwrite(&outL[i], 4, 1, f); fwrite(&outR[i], 4, 1, f); }
    fclose(f);
    printf("[host] wrote %u frames\n", n);
    return 0;
}
