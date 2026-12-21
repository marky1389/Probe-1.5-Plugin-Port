// PROBE 1.5 plugin - the sequencer document (see SeqDoc.h)
#include "SeqDoc.h"
#include "FactoryData.h"
#include "Settings.h"

#include <cstring>
#include <map>
#include <mutex>

namespace probe {

namespace {
std::string lower(std::string s)
{
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}
std::string baseNameOf(const std::string& p)
{
    const size_t k = p.find_last_of("/\\");
    return k == std::string::npos ? p : p.substr(k + 1);
}

struct W {
    std::vector<uint8_t> b;
    void u8(uint8_t x) { b.push_back(x); }
    void u32(uint32_t x) { for (int i = 0; i < 4; i++) b.push_back((uint8_t)(x >> (8 * i))); }
    void bytes(const std::vector<uint8_t>& v) { u32((uint32_t)v.size()); b.insert(b.end(), v.begin(), v.end()); }
    void str(const std::string& s) { u32((uint32_t)s.size()); b.insert(b.end(), s.begin(), s.end()); }
};
struct R {
    const uint8_t* p; size_t n, pos = 0; bool ok = true;
    R(const uint8_t* d, size_t s) : p(d), n(s) {}
    bool need(size_t k) { if (!ok || k > n - pos) { ok = false; return false; } return true; }
    uint8_t u8() { return need(1) ? p[pos++] : 0; }
    uint32_t u32() { if (!need(4)) return 0; uint32_t x = 0; for (int i = 0; i < 4; i++) x |= (uint32_t)p[pos + i] << (8 * i); pos += 4; return x; }
    std::vector<uint8_t> bytes(size_t maxLen) {
        const uint32_t k = u32();
        if (k > maxLen || !need(k)) { ok = false; return {}; }
        std::vector<uint8_t> v(p + pos, p + pos + k); pos += k; return v;
    }
    std::string str(size_t maxLen) { const std::vector<uint8_t> v = bytes(maxLen); return std::string(v.begin(), v.end()); }
};
constexpr size_t kMaxEmbedded = (size_t)48 << 20;   // samples stored in a project, in total
} // namespace

bool SeqDoc::empty() const
{
    for (int t = 0; t < seq::kTracks; t++) if (!names[t].empty() || !sampleNames[t].empty() || !samplePaths[t].empty()) return false;
    const seq::Song def;
    const std::string none[seq::kTracks];
    if (seq::savePSQ(song, names) != seq::savePSQ(def, none)) return false;
    for (int k = 2; k <= seq::kTabs; k++) if (tabLoaded[k]) return false;
    return true;
}

void SeqDoc::clearAll()
{
    song.clearAll();
    for (int t = 0; t < seq::kTracks; t++) { names[t].clear(); sampleNames[t].clear(); samples[t].reset(); sampleFiles[t].reset(); samplePaths[t].clear(); }
    for (int k = 0; k <= seq::kTabs; k++) {
        if (tabLoaded[k]) tabGen[k]++;
        tabLoaded[k] = false;
        tabs[k].setDefault();
    }
    fileName.clear();
    pattern = 0;
    songStep = 1;
    armed = 0;
}

std::vector<uint8_t> SeqDoc::serialize() const
{
    W w;
    w.b.insert(w.b.end(), {'P', 'S', 'E', 'Q'});
    w.u32(1);
    w.bytes(seq::savePSQ(song, names));
    w.u32((uint32_t)pattern);
    w.u32((uint32_t)songStep);
    w.str(fileName);
    for (int k = 2; k <= seq::kTabs; k++) {
        w.u8(tabLoaded[k] ? 1 : 0);
        if (!tabLoaded[k]) continue;
        w.str(tabs[k].name);
        w.bytes(tabs[k].savePSF());
    }
    size_t embedded = 0;
    bool dormant = false;
    for (int t = 0; t < seq::kTracks; t++) {
        if (song.tracks[t].type != 1 && !sampleNames[t].empty()) dormant = true;
        if (!samples[t]) {
            if (!samplePaths[t].empty()) { w.u8(3); w.str(samplePaths[t]); }
            else w.u8(0);
            continue;
        }
        const std::shared_ptr<const std::vector<uint8_t>>& f = sampleFiles[t];
        if (f && embedded + f->size() <= kMaxEmbedded) {     // a file from disk: stored with the project
            embedded += f->size();
            w.u8(2);
            w.bytes(*f);
            w.str(samplePaths[t]);
        } else if (f) {                                       // beyond the budget: read again from its file
            w.u8(3);
            w.str(samplePaths[t].empty() ? names[t] : samplePaths[t]);
        } else {
            w.u8(1);                                          // built in: found by its name
        }
    }
    w.u8((uint8_t)(armed >= 0 && armed <= 2 ? armed : 0));
    // Optional v1 trailer. Older readers stop at the arm byte.
    if (dormant) {
        w.u32(0x454d414e); // NAME
        for (int t = 0; t < seq::kTracks; ++t) w.str(sampleNames[t]);
    }
    return w.b;
}

bool SeqDoc::deserialize(const uint8_t* data, size_t size, std::string* err)
{
    R r(data, size);
    if (size < 8 || memcmp(data, "PSEQ", 4) != 0) { if (err) *err = "not a sequence"; return false; }
    r.pos = 4;
    if (r.u32() != 1) { if (err) *err = "unknown sequence version"; return false; }
    SeqDoc d;
    const std::vector<uint8_t> psq = r.bytes((size_t)16 << 20);
    if (!r.ok || !seq::loadPSQ(psq.data(), psq.size(), d.song, d.names, err)) return false;
    d.pattern = (int)std::min<uint32_t>(r.u32(), seq::kPatterns - 1);
    d.songStep = (int)std::max<uint32_t>(1, std::min<uint32_t>(r.u32(), seq::kSongSteps));
    d.fileName = r.str(4096);
    for (int k = 2; k <= seq::kTabs && r.ok; k++) {
        if (r.u8() == 0) continue;
        const std::string name = r.str(4096);
        const std::vector<uint8_t> psf = r.bytes((size_t)1 << 20);
        if (!r.ok) break;
        Patch p;
        if (!p.loadPSF(psf.data(), psf.size(), err)) return false;
        p.name = name;
        d.tabs[k] = p;
        d.tabLoaded[k] = true;
    }
    size_t embedded = 0;
    bool kit[seq::kTracks] = {};
    for (int t = 0; t < seq::kTracks && r.ok; t++) {
        if (d.song.tracks[t].type == 1) d.sampleNames[t] = d.names[t];
        const uint8_t kind = r.u8();
        if (kind == 1) {
            kit[t] = true;
        } else if (kind == 2 || kind == 3) {
            std::vector<uint8_t> file;
            std::string path;
            if (kind == 2) {
                file = r.bytes(kMaxEmbedded - embedded);
                embedded += file.size();
                path = r.str(4096);
            } else {
                path = r.str(4096);
                if (r.ok && (isNetworkPath(path) || !readFile(path, file))) file.clear();   // (64 MB at most)
            }
            if (!r.ok) break;
            d.samplePaths[t] = path; // keep the reference even if the volume is offline
            std::shared_ptr<seq::Sample> s = std::make_shared<seq::Sample>();
            if (!file.empty() && seq::decodeWav(file.data(), file.size(), *s, nullptr)) {
                d.samples[t] = s;
                d.sampleFiles[t] = std::make_shared<const std::vector<uint8_t>>(std::move(file));
            } else if (kind == 2) {
                if (err) *err = "invalid embedded sample";
                return false;
            }
        } else if (kind != 0) {
            if (err) *err = "invalid sample type";
            return false;
        }
    }
    if (!r.ok) { if (err) *err = "truncated sequence"; return false; }
    if (r.pos < r.n) {
        const uint8_t a = r.u8();
        d.armed = a <= 2 ? a : 0;
    }
    if (r.pos < r.n && r.u32() == 0x454d414e) {
        for (int t = 0; t < seq::kTracks; ++t) {
            const std::string name = r.str(4096);
            if (d.song.tracks[t].type != 1) d.sampleNames[t] = name;
        }
    }
    if (!r.ok) { if (err) *err = "truncated sample names"; return false; }
    for (int t = 0; t < seq::kTracks; ++t)
        if (kit[t]) d.samples[t] = builtinSampleFor(d.sampleNames[t]);
    // keep the generations increasing so the audio side reloads every tab
    for (int k = 0; k <= seq::kTabs; k++) d.tabGen[k] = tabGen[k] + 1;
    *this = d;
    return true;
}

std::shared_ptr<const seq::Sample> builtinSampleFor(const std::string& name)
{
    if (name.empty()) return nullptr;
    const int i = seq::findBuiltinSample(name);
    if (i < 0) return nullptr;
    // decoded once per process; the documents share the data
    static std::mutex m;
    static std::map<int, std::weak_ptr<const seq::Sample>> cache;
    const std::lock_guard<std::mutex> lk(m);
    if (std::shared_ptr<const seq::Sample> s = cache[i].lock()) return s;
    const uint8_t* data = nullptr;
    size_t size = 0;
    if (!seq::builtinSampleData(i, data, size)) return nullptr;
    std::shared_ptr<seq::Sample> s = std::make_shared<seq::Sample>();
    if (!seq::decodeWav(data, size, *s, nullptr)) return nullptr;
    cache[i] = s;
    return s;
}

bool factorySoundFor(const std::string& name, Patch& out)
{
    std::string want = lower(baseNameOf(name));
    if (want.size() > 4 && want.compare(want.size() - 4, 4, ".psf") == 0) want.resize(want.size() - 4);
    for (int i = 0; i < factorySoundCount(); i++) {
        const FactoryItem& it = factorySound(i);
        if (lower(it.name) != want) continue;
        Patch p;
        if (!p.loadPSF(it.data, it.size, nullptr)) return false;
        p.name = it.name;
        out = p;
        return true;
    }
    return false;
}

} // namespace probe
