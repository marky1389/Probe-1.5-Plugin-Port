// Headless synchronous VST2 test host for PROBE: transport, MIDI, programs, params, chunks; writes a float WAV.
// Runs the same scripts as host_clap.cpp, so a render can be compared between formats and machines.
// Linux: host_vst2 PROBE-vst.so script out.wav      macOS: host_vst2 PROBE.vst (the bundle) script out.wav
// "param <index> <value>" takes VST2's normalized 0..1 value (the scripts only switch boolean parameters).
// "program <n>": DPF's VST2 wrapper has no host programs, so factory sound n is loaded through the plugin's
// "patch" state in a chunk, the same decode-and-apply path as a program change (only the sound's name differs).
// Build with plugin/FactoryData.cpp (the factory sounds).
#include "FactoryData.h"
#include <dlfcn.h>
#include <dirent.h>
#include <sys/stat.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// the VST 2.4 ABI (struct layout and opcode numbers as every host uses them)
struct AEffect;
typedef intptr_t (*HostCallback)(AEffect*, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt);
struct AEffect {
    int32_t magic;
    intptr_t (*dispatcher)(AEffect*, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt);
    void (*process)(AEffect*, float**, float**, int32_t);
    void (*setParameter)(AEffect*, int32_t, float);
    float (*getParameter)(AEffect*, int32_t);
    int32_t numPrograms, numParams, numInputs, numOutputs, flags;
    intptr_t resvd1, resvd2;
    int32_t initialDelay, realQualities, offQualities;
    float ioRatio;
    void* object;
    void* user;
    int32_t uniqueID, version;
    void (*processReplacing)(AEffect*, float**, float**, int32_t);
    void (*processDoubleReplacing)(AEffect*, double**, double**, int32_t);
    char future[56];
};
enum {
    effOpen = 0, effClose = 1, effSetProgram = 2, effGetProgram = 3, effGetProgramName = 5, effGetParamLabel = 6,
    effGetParamDisplay = 7, effGetParamName = 8, effSetSampleRate = 10, effSetBlockSize = 11, effMainsChanged = 12,
    effGetChunk = 23, effSetChunk = 24, effProcessEvents = 25, effGetEffectName = 45, effGetVendorString = 47,
    effGetProductString = 48, effGetVendorVersion = 49, effCanDo = 51, effGetVstVersion = 58, effStartProcess = 71,
    effStopProcess = 72
};
enum {
    audioMasterAutomate = 0, audioMasterVersion = 1, audioMasterCurrentId = 2, audioMasterIdle = 3,
    audioMasterWantMidi = 6, audioMasterGetTime = 7, audioMasterProcessEvents = 8, audioMasterIOChanged = 13,
    audioMasterSizeWindow = 15, audioMasterGetSampleRate = 16, audioMasterGetBlockSize = 17,
    audioMasterGetCurrentProcessLevel = 23, audioMasterGetVendorString = 32, audioMasterGetProductString = 33,
    audioMasterGetVendorVersion = 34, audioMasterCanDo = 37, audioMasterUpdateDisplay = 42, audioMasterBeginEdit = 43,
    audioMasterEndEdit = 44
};
struct VstMidiEvent {
    int32_t type, byteSize, deltaFrames, flags, noteLength, noteOffset;
    char midiData[4];
    char detune, noteOffVelocity, reserved1, reserved2;
};
struct VstEvents {
    int32_t numEvents;
    intptr_t reserved;
    void* events[2];
};
struct VstTimeInfo {
    double samplePos, sampleRate, nanoSeconds, ppqPos, tempo, barStartPos, cycleStartPos, cycleEndPos;
    int32_t timeSigNumerator, timeSigDenominator, smpteOffset, smpteFrameRate, samplesToNextClock, flags;
};
enum { kVstTransportPlaying = 1 << 1, kVstPpqPosValid = 1 << 9, kVstTempoValid = 1 << 10, kVstBarsValid = 1 << 11,
       kVstTimeSigValid = 1 << 13 };

static double gFs = 48000.0;
static int32_t gBlock = 256;
static bool gQuiet = false, gPlaying = false, gHaveTransport = true;
static double gBpm = 120.0, gBeats = 0.0;
static int64_t gFrame = 0;
static VstTimeInfo gTime;

static intptr_t hostCallback(AEffect*, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt)
{
    switch (opcode) {
    case audioMasterAutomate:
        if (!gQuiet) printf("[out] param %d = %g\n", index, opt);
        return 1;
    case audioMasterVersion: return 2400;
    case audioMasterCurrentId: return 0;
    case audioMasterWantMidi: return 1;
    case audioMasterGetTime:
        if (!gHaveTransport) return 0;
        memset(&gTime, 0, sizeof gTime);
        gTime.samplePos = (double)gFrame; gTime.sampleRate = gFs;
        gTime.ppqPos = gBeats; gTime.tempo = gBpm; gTime.barStartPos = std::floor(gBeats / 4.0) * 4.0;
        gTime.timeSigNumerator = 4; gTime.timeSigDenominator = 4;
        gTime.flags = kVstPpqPosValid | kVstTempoValid | kVstBarsValid | kVstTimeSigValid | (gPlaying ? kVstTransportPlaying : 0);
        return (intptr_t)&gTime;
    case audioMasterProcessEvents: return 1;
    case audioMasterIOChanged: return 1;
    case audioMasterSizeWindow: printf("[host] size window %d x %ld\n", index, (long)value); return 1;
    case audioMasterGetSampleRate: return (intptr_t)gFs;
    case audioMasterGetBlockSize: return gBlock;
    case audioMasterGetCurrentProcessLevel: return 0;
    case audioMasterGetVendorString: strcpy((char*)ptr, "probe-test"); return 1;
    case audioMasterGetProductString: strcpy((char*)ptr, "host_vst2"); return 1;
    case audioMasterGetVendorVersion: return 1000;
    case audioMasterCanDo: {
        const char* s = (const char*)ptr;
        return s && (!strcmp(s, "sendVstEvents") || !strcmp(s, "sendVstMidiEvent") || !strcmp(s, "sendVstTimeInfo") ||
                     !strcmp(s, "receiveVstEvents") || !strcmp(s, "receiveVstMidiEvent") || !strcmp(s, "sizeWindow")) ? 1 : 0;
    }
    case audioMasterUpdateDisplay: case audioMasterBeginEdit: case audioMasterEndEdit: return 1;
    default: return 0;
    }
}

static std::string bundleBinary(const char* path)
{
    std::string binary = path;
    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
        const std::string dir = std::string(path) + "/Contents/MacOS";
        if (DIR* d = opendir(dir.c_str())) {
            while (dirent* e = readdir(d)) if (e->d_name[0] != '.') { binary = dir + "/" + e->d_name; break; }
            closedir(d);
        }
    }
    return binary;
}

static std::string base64(const unsigned char* d, size_t n)
{
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        const uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        o += t[v >> 18 & 63]; o += t[v >> 12 & 63];
        o += i + 1 < n ? t[v >> 6 & 63] : '='; o += i + 2 < n ? t[v & 63] : '=';
    }
    return o;
}

typedef AEffect* (*MainProc)(HostCallback);
static MainProc gMain = nullptr;

static AEffect* openInstance()
{
    AEffect* e = gMain(hostCallback);
    if (e == nullptr || e->magic != 0x56737450 /* 'VstP' */) return nullptr;
    e->dispatcher(e, effOpen, 0, 0, nullptr, 0.0f);
    e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, (float)gFs);
    e->dispatcher(e, effSetBlockSize, 0, gBlock, nullptr, 0.0f);
    e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0.0f);
    e->dispatcher(e, effStartProcess, 0, 0, nullptr, 0.0f);
    return e;
}

static void closeInstance(AEffect* e)
{
    e->dispatcher(e, effStopProcess, 0, 0, nullptr, 0.0f);
    e->dispatcher(e, effMainsChanged, 0, 0, nullptr, 0.0f);
    e->dispatcher(e, effClose, 0, 0, nullptr, 0.0f);
}

int main(int argc, char** argv)
{
    if (argc < 4) { fprintf(stderr, "usage: %s plugin script out.wav\n", argv[0]); return 1; }
    void* lib = dlopen(bundleBinary(argv[1]).c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
    gMain = (MainProc)dlsym(lib, "VSTPluginMain");
    if (!gMain) gMain = (MainProc)dlsym(lib, "main");
    if (!gMain) { fprintf(stderr, "no VSTPluginMain\n"); return 1; }
    if (getenv("PROBE_FS")) gFs = atof(getenv("PROBE_FS"));
    if (getenv("PROBE_BLOCK")) gBlock = atoi(getenv("PROBE_BLOCK"));

    AEffect* fx = openInstance();
    if (!fx) { fprintf(stderr, "cannot open the plugin\n"); return 1; }
    char name[256] = "", vendor[256] = "", product[256] = "";
    fx->dispatcher(fx, effGetEffectName, 0, 0, name, 0.0f);
    fx->dispatcher(fx, effGetVendorString, 0, 0, vendor, 0.0f);
    fx->dispatcher(fx, effGetProductString, 0, 0, product, 0.0f);
    printf("[host] %s / %s / %s: id %08x version %d, %d programs, %d params, %d in, %d out, flags %x, latency %d\n",
           name, vendor, product, (unsigned)fx->uniqueID, fx->version, fx->numPrograms, fx->numParams, fx->numInputs,
           fx->numOutputs, (unsigned)fx->flags, fx->initialDelay);
    if (fx->numOutputs != 2 || fx->processReplacing == nullptr) { fprintf(stderr, "unexpected outputs\n"); return 1; }

    std::vector<float> outL, outR, bufL(gBlock), bufR(gBlock), dummy(gBlock, 0.0f);
    std::vector<VstMidiEvent> midi;
    auto processOne = [&]() {
        if (!midi.empty()) {
            // VstEvents: int32 numEvents, intptr reserved, VstEvent* events[numEvents]
            std::vector<void*> evs(offsetof(VstEvents, events) / sizeof(void*) + midi.size() + 1, nullptr);
            VstEvents* const ve = (VstEvents*)evs.data();
            ve->numEvents = (int32_t)midi.size();
            for (size_t i = 0; i < midi.size(); i++) ve->events[i] = &midi[i];
            fx->dispatcher(fx, effProcessEvents, 0, 0, ve, 0.0f);
        }
        float* ins[2] = {dummy.data(), dummy.data()};
        float* outs[2] = {bufL.data(), bufR.data()};
        fx->processReplacing(fx, ins, outs, gBlock);
        midi.clear();
        outL.insert(outL.end(), bufL.begin(), bufL.end());
        outR.insert(outR.end(), bufR.begin(), bufR.end());
        gFrame += gBlock;
        if (gPlaying) gBeats += (double)gBlock * gBpm / (60.0 * gFs);
    };
    auto renderMs = [&](double ms) { const int64_t n = (int64_t)std::ceil(ms * gFs / 1000.0 / gBlock); for (int64_t i = 0; i < n; i++) processOne(); };

    std::ifstream sc(argv[2]);
    std::string line;
    while (std::getline(sc, line)) {
        std::istringstream ss(line);
        std::string cmd; ss >> cmd;
        if (cmd.empty() || cmd[0] == '#') continue;
        printf("[script %ld] %s\n", (long)gFrame, line.c_str());
        if (cmd == "render") { double ms; ss >> ms; renderMs(ms); }
        else if (cmd == "midi") {
            int a, b, c; ss >> std::hex >> a >> b >> c;
            VstMidiEvent m; memset(&m, 0, sizeof m);
            m.type = 1; m.byteSize = sizeof m; m.deltaFrames = 0;
            m.midiData[0] = (char)a; m.midiData[1] = (char)b; m.midiData[2] = (char)c;
            midi.push_back(m);
        }
        else if (cmd == "param") { int id; double v; ss >> id >> v; fx->setParameter(fx, id, (float)v); }
        else if (cmd == "getparam") {
            int id; ss >> id; char pn[256] = "", pd[256] = "";
            fx->dispatcher(fx, effGetParamName, id, 0, pn, 0.0f);
            fx->dispatcher(fx, effGetParamDisplay, id, 0, pd, 0.0f);
            printf("[param] %d %s = %g [%s]\n", id, pn, fx->getParameter(fx, id), pd);
        }
        else if (cmd == "listparams") {
            for (int i = 0; i < fx->numParams; i++) {
                char pn[256] = "", pd[256] = "";
                fx->dispatcher(fx, effGetParamName, i, 0, pn, 0.0f);
                fx->dispatcher(fx, effGetParamDisplay, i, 0, pd, 0.0f);
                printf("[p] %d %s = %g [%s]\n", i, pn, fx->getParameter(fx, i), pd);
            }
        }
        else if (cmd == "program") {
            int n; ss >> n;
            if (n < fx->numPrograms) {
                fx->dispatcher(fx, effSetProgram, 0, n, nullptr, 0.0f);
                printf("[host] program %d\n", n);
            } else if (n >= 1 && n <= probe::factorySoundCount()) {
                const probe::FactoryItem& it = probe::factorySound(n - 1);
                std::string chunk = "patch";
                chunk += '\0'; chunk += base64(it.data, it.size); chunk += '\0'; chunk += '\0';
                const intptr_t r = fx->dispatcher(fx, effSetChunk, 0, (intptr_t)chunk.size(), &chunk[0], 0.0f);
                printf("[host] program %d '%s' as a patch chunk (%zu bytes) -> %ld\n", n, it.name, chunk.size(), (long)r);
            } else printf("[host] no program %d\n", n);
        }
        else if (cmd == "play") { ss >> gBpm; double b; if (ss >> b) gBeats = b; gPlaying = true; }
        else if (cmd == "stop") gPlaying = false;
        else if (cmd == "locate") ss >> gBeats;
        else if (cmd == "notransport") gHaveTransport = false;
        else if (cmd == "quiet") gQuiet = true;
        else if (cmd == "save") {
            std::string f; ss >> f; void* data = nullptr;
            const intptr_t n = fx->dispatcher(fx, effGetChunk, 0, 0, &data, 0.0f);
            std::ofstream o(f, std::ios::binary);
            if (n > 0 && data) o.write((const char*)data, (std::streamsize)n);
            printf("[host] saved %ld bytes\n", (long)n);
        }
        else if (cmd == "load") {
            std::string f; ss >> f; std::ifstream i(f, std::ios::binary);
            std::vector<char> d((std::istreambuf_iterator<char>(i)), std::istreambuf_iterator<char>());
            const intptr_t r = fx->dispatcher(fx, effSetChunk, 0, (intptr_t)d.size(), d.data(), 0.0f);
            printf("[host] load %zu bytes -> %ld\n", d.size(), (long)r);
        }
        else if (cmd == "restart") {    // a new instance (settings file read again)
            closeInstance(fx);
            fx = openInstance();
            if (!fx) { fprintf(stderr, "re-open failed\n"); return 1; }
            printf("[host] new instance\n");
        }
        else if (cmd == "mark") { std::string l; std::getline(ss, l); printf("[mark] frame %ld beats %.4f%s\n", (long)outL.size(), gBeats, l.c_str()); }
        fflush(stdout);
    }
    closeInstance(fx);
    FILE* f = fopen(argv[3], "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", argv[3]); return 1; }
    const uint32_t n = (uint32_t)outL.size();
    auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + n * 8); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(3); w16(2); w32((uint32_t)gFs); w32((uint32_t)gFs * 8); w16(8); w16(32);
    fwrite("data", 1, 4, f); w32(n * 8);
    for (uint32_t i = 0; i < n; i++) { fwrite(&outL[i], 4, 1, f); fwrite(&outR[i], 4, 1, f); }
    fclose(f);
    printf("[host] wrote %u frames\n", n);
    return 0;
}
