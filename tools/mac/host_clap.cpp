// Headless synchronous CLAP test host for PROBE: transport, MIDI, params, state; writes a float WAV.
// Runs the same scripts as host_au.cpp, so a render can be compared between formats and machines.
// Linux: host_clap PROBE.clap script out.wav      macOS: host_clap PROBE.clap (the bundle) script out.wav
#include "clap/entry.h"
#include "clap/plugin-factory.h"
#include "clap/plugin.h"
#include "clap/host.h"
#include "clap/process.h"
#include "clap/events.h"
#include "clap/ext/params.h"
#include "clap/ext/state.h"
#include "clap/ext/latency.h"
#include <dlfcn.h>
#include <dirent.h>
#include <sys/stat.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

static void paramsRescan(const clap_host_t*, clap_param_rescan_flags) {}
static void paramsClear(const clap_host_t*, clap_id, clap_param_clear_flags) {}
static void paramsRequestFlush(const clap_host_t*) {}
static const clap_host_params_t kParams = {paramsRescan, paramsClear, paramsRequestFlush};
static void stateMarkDirty(const clap_host_t*) {}
static const clap_host_state_t kState = {stateMarkDirty};
static void latencyChanged(const clap_host_t*) { printf("[host] latency changed\n"); }
static const clap_host_latency_t kLatency = {latencyChanged};
static const void* hostGetExtension(const clap_host_t*, const char* id)
{
    if (!strcmp(id, CLAP_EXT_PARAMS)) return &kParams;
    if (!strcmp(id, CLAP_EXT_STATE)) return &kState;
    if (!strcmp(id, CLAP_EXT_LATENCY)) return &kLatency;
    return nullptr;
}
static void hostRequestRestart(const clap_host_t*) {}
static void hostRequestProcess(const clap_host_t*) {}
static void hostRequestCallback(const clap_host_t*) {}
static clap_host_t gHost = {CLAP_VERSION, nullptr, "probe-test-host5", "test", "", "1.0",
                            hostGetExtension, hostRequestRestart, hostRequestProcess, hostRequestCallback};

struct EventList { std::vector<std::vector<uint8_t>> evs; void add(const void* e, size_t n) { evs.emplace_back((const uint8_t*)e, (const uint8_t*)e + n); } };
static EventList gIn;
static uint32_t inSize(const clap_input_events_t* l) { return (uint32_t)((EventList*)l->ctx)->evs.size(); }
static const clap_event_header_t* inGet(const clap_input_events_t* l, uint32_t i) { return (const clap_event_header_t*)((EventList*)l->ctx)->evs[i].data(); }
static bool gQuietOut = false;
static bool outPush(const clap_output_events_t*, const clap_event_header_t* e)
{
    if (!gQuietOut && e->space_id == CLAP_CORE_EVENT_SPACE_ID && e->type == CLAP_EVENT_PARAM_VALUE) {
        const clap_event_param_value_t* p = (const clap_event_param_value_t*)e;
        printf("[out] param %u = %g\n", p->param_id, p->value);
    }
    return true;
}
struct Buf { std::vector<uint8_t> d; size_t pos = 0; };
static int64_t ostreamWrite(const clap_ostream_t* s, const void* b, uint64_t n) { Buf* bf = (Buf*)s->ctx; bf->d.insert(bf->d.end(), (const uint8_t*)b, (const uint8_t*)b + n); return (int64_t)n; }
static int64_t istreamRead(const clap_istream_t* s, void* b, uint64_t n) { Buf* bf = (Buf*)s->ctx; uint64_t k = std::min<uint64_t>(n, bf->d.size() - bf->pos); memcpy(b, bf->d.data() + bf->pos, k); bf->pos += k; return (int64_t)k; }

int main(int argc, char** argv)
{
    if (argc < 4) { fprintf(stderr, "usage: %s plugin.clap script out.wav\n", argv[0]); return 1; }
    // a macOS bundle (PROBE.clap/Contents/MacOS/PROBE) or a plain shared object
    std::string binary = argv[1];
    struct stat st;
    if (stat(argv[1], &st) == 0 && S_ISDIR(st.st_mode)) {
        const std::string dir = std::string(argv[1]) + "/Contents/MacOS";
        if (DIR* d = opendir(dir.c_str())) {
            while (dirent* e = readdir(d)) if (e->d_name[0] != '.') { binary = dir + "/" + e->d_name; break; }
            closedir(d);
        }
    }
    void* lib = dlopen(binary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
    const clap_plugin_entry_t* entry = (const clap_plugin_entry_t*)dlsym(lib, "clap_entry");
    if (!entry || !entry->init(argv[1])) { fprintf(stderr, "no entry\n"); return 1; }
    const clap_plugin_factory_t* fac = (const clap_plugin_factory_t*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    const clap_plugin_descriptor_t* desc = fac->get_plugin_descriptor(fac, 0);
    const clap_plugin_t* pl = fac->create_plugin(fac, &gHost, desc->id);
    if (!pl || !pl->init(pl)) { fprintf(stderr, "create failed\n"); return 1; }
    const double fs = getenv("PROBE_FS") ? atof(getenv("PROBE_FS")) : 48000.0;
    const uint32_t block = getenv("PROBE_BLOCK") ? (uint32_t)atoi(getenv("PROBE_BLOCK")) : 256;
    pl->activate(pl, fs, 1, 4096);
    const clap_plugin_latency_t* lat = (const clap_plugin_latency_t*)pl->get_extension(pl, CLAP_EXT_LATENCY);
    const clap_plugin_params_t* params = (const clap_plugin_params_t*)pl->get_extension(pl, CLAP_EXT_PARAMS);
    const clap_plugin_state_t* state = (const clap_plugin_state_t*)pl->get_extension(pl, CLAP_EXT_STATE);
    printf("[host] %s latency %u params %u\n", desc->name, lat ? lat->get(pl) : 0, params ? params->count(pl) : 0);
    pl->start_processing(pl);

    std::vector<float> outL, outR, bufL(block), bufR(block);
    float* chans[2] = {bufL.data(), bufR.data()};
    clap_audio_buffer_t outBuf = {}; outBuf.data32 = chans; outBuf.channel_count = 2;
    clap_input_events_t inEv = {&gIn, inSize, inGet};
    clap_output_events_t outEv = {nullptr, outPush};
    int64_t steady = 0;
    bool playing = false, haveTransport = true; double bpm = 120.0, beats = 0.0;

    auto processOne = [&]() {
        clap_process_t pr = {};
        clap_event_transport_t tr = {};
        tr.header.size = sizeof(tr); tr.header.space_id = CLAP_CORE_EVENT_SPACE_ID; tr.header.type = CLAP_EVENT_TRANSPORT;
        tr.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_SECONDS_TIMELINE |
                   CLAP_TRANSPORT_HAS_TIME_SIGNATURE | (playing ? CLAP_TRANSPORT_IS_PLAYING : 0);
        tr.song_pos_beats = (clap_beattime)std::llround(beats * (double)CLAP_BEATTIME_FACTOR);
        tr.song_pos_seconds = (clap_sectime)std::llround(beats * 60.0 / bpm * (double)CLAP_SECTIME_FACTOR);
        tr.tempo = bpm; tr.tsig_num = 4; tr.tsig_denom = 4;
        tr.bar_number = (int32_t)(beats / 4.0); tr.bar_start = (clap_beattime)std::llround(std::floor(beats / 4.0) * 4.0 * (double)CLAP_BEATTIME_FACTOR);
        pr.transport = haveTransport ? &tr : nullptr;
        pr.steady_time = steady; pr.frames_count = block;
        pr.audio_outputs = &outBuf; pr.audio_outputs_count = 1;
        pr.in_events = &inEv; pr.out_events = &outEv;
        pl->process(pl, &pr);
        gIn.evs.clear();
        outL.insert(outL.end(), bufL.begin(), bufL.end());
        outR.insert(outR.end(), bufR.begin(), bufR.end());
        steady += block;
        if (playing) beats += (double)block * bpm / (60.0 * fs);
    };
    auto renderMs = [&](double ms) { const int64_t n = (int64_t)std::ceil(ms * fs / 1000.0 / block); for (int64_t i = 0; i < n; i++) processOne(); };

    std::ifstream sc(argv[2]);
    std::string line;
    while (std::getline(sc, line)) {
        std::istringstream ss(line);
        std::string cmd; ss >> cmd;
        if (cmd.empty() || cmd[0] == '#') continue;
        printf("[script %ld] %s\n", (long)steady, line.c_str());
        if (cmd == "render") { double ms; ss >> ms; renderMs(ms); }
        else if (cmd == "midi") {
            int a, b, c; ss >> std::hex >> a >> b >> c;
            clap_event_midi_t m = {}; m.header.size = sizeof(m); m.header.space_id = CLAP_CORE_EVENT_SPACE_ID; m.header.type = CLAP_EVENT_MIDI;
            m.data[0] = (uint8_t)a; m.data[1] = (uint8_t)b; m.data[2] = (uint8_t)c; gIn.add(&m, sizeof(m));
        }
        else if (cmd == "param") {
            uint32_t id; double v; ss >> id >> v;
            clap_event_param_value_t p = {}; p.header.size = sizeof(p); p.header.space_id = CLAP_CORE_EVENT_SPACE_ID; p.header.type = CLAP_EVENT_PARAM_VALUE;
            ss >> p.header.time; // optional offset for automation tests
            p.param_id = id; p.note_id = -1; p.port_index = -1; p.channel = -1; p.key = -1; p.value = v; gIn.add(&p, sizeof(p));
        }
        else if (cmd == "getparam") {
            uint32_t id; ss >> id; double v = 0; params->get_value(pl, id, &v);
            clap_param_info_t info; params->get_info(pl, id, &info);
            printf("[param] %u %s = %g (def %g, %g..%g)\n", id, info.name, v, info.default_value, info.min_value, info.max_value);
        }
        else if (cmd == "listparams") {
            for (uint32_t i = 0; i < params->count(pl); i++) {
                clap_param_info_t info; params->get_info(pl, i, &info); double v = 0; params->get_value(pl, info.id, &v);
                char txt[64] = ""; params->value_to_text(pl, info.id, v, txt, sizeof txt);
                printf("[p] %u %s = %g [%s] (def %g, %g..%g) flags %x\n", info.id, info.name, v, txt, info.default_value, info.min_value, info.max_value, info.flags);
            }
        }
        else if (cmd == "play") { ss >> bpm; double b; if (ss >> b) beats = b; playing = true; }
        else if (cmd == "stop") playing = false;
        else if (cmd == "locate") ss >> beats;
        else if (cmd == "notransport") haveTransport = false;
        else if (cmd == "quiet") gQuietOut = true;
        else if (cmd == "save") {
            std::string f; ss >> f; Buf b; clap_ostream_t os = {&b, ostreamWrite};
            const bool ok = state->save(pl, &os);
            std::ofstream o(f, std::ios::binary); o.write((const char*)b.d.data(), (std::streamsize)b.d.size());
            printf("[host] saved %zu bytes (%s)\n", b.d.size(), ok ? "ok" : "FAILED");
        }
        else if (cmd == "load") {
            std::string f; ss >> f; Buf b; std::ifstream i(f, std::ios::binary);
            b.d.assign(std::istreambuf_iterator<char>(i), std::istreambuf_iterator<char>());
            clap_istream_t is = {&b, istreamRead};
            printf("[host] load %s\n", state->load(pl, &is) ? "ok" : "FAILED");
        }
        else if (cmd == "seqstate") {   // a state with only the "sequence" key, base64 text from a file
            std::string f; ss >> f; std::ifstream i(f); std::string b64((std::istreambuf_iterator<char>(i)), std::istreambuf_iterator<char>());
            while (!b64.empty() && (b64.back() == '\n' || b64.back() == '\r')) b64.pop_back();
            Buf b; auto put = [&](const std::string& s) { b.d.insert(b.d.end(), s.begin(), s.end()); b.d.push_back(0); };
            put("__dpf_state_begin__"); put("sequence"); put(b64); put("__dpf_state_end__"); b.d.push_back(0xfe); b.d.push_back(0);
            clap_istream_t is = {&b, istreamRead};
            printf("[host] seqstate %s\n", state->load(pl, &is) ? "ok" : "FAILED");
        }
        else if (cmd == "program") {    // a state with only the program number (DPF's "__dpf_program__")
            std::string n; ss >> n;
            Buf b; auto put = [&](const std::string& x) { b.d.insert(b.d.end(), x.begin(), x.end()); b.d.push_back(0); };
            put("__dpf_program__"); put(n); b.d.push_back(0xfe); b.d.push_back(0);
            clap_istream_t is = {&b, istreamRead};
            printf("[host] program %s %s\n", n.c_str(), state->load(pl, &is) ? "ok" : "FAILED");
        }
        else if (cmd == "reset") { pl->reset(pl); }
        else if (cmd == "restart") {    // a new instance (settings file read again)
            pl->stop_processing(pl); pl->deactivate(pl); pl->destroy(pl);
            pl = fac->create_plugin(fac, &gHost, desc->id);
            if (!pl || !pl->init(pl)) { fprintf(stderr, "re-create failed\n"); return 1; }
            pl->activate(pl, fs, 1, 4096);
            params = (const clap_plugin_params_t*)pl->get_extension(pl, CLAP_EXT_PARAMS);
            state = (const clap_plugin_state_t*)pl->get_extension(pl, CLAP_EXT_STATE);
            lat = (const clap_plugin_latency_t*)pl->get_extension(pl, CLAP_EXT_LATENCY);
            pl->start_processing(pl);
            printf("[host] new instance\n");
        }
        else if (cmd == "mark") { std::string l; std::getline(ss, l); printf("[mark] frame %ld beats %.4f%s\n", (long)outL.size(), beats, l.c_str()); }
        fflush(stdout);
    }
    pl->stop_processing(pl); pl->deactivate(pl); pl->destroy(pl); entry->deinit();
    FILE* f = fopen(argv[3], "wb");
    const uint32_t n = (uint32_t)outL.size();
    auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + n * 8); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(3); w16(2); w32((uint32_t)fs); w32((uint32_t)fs * 8); w16(8); w16(32);
    fwrite("data", 1, 4, f); w32(n * 8);
    for (uint32_t i = 0; i < n; i++) { fwrite(&outL[i], 4, 1, f); fwrite(&outR[i], 4, 1, f); }
    fclose(f);
    printf("[host] wrote %u frames\n", n);
    return 0;
}
