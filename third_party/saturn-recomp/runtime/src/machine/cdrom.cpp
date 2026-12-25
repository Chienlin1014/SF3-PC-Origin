// saturn-recomp runtime — the disc: a .cue with its .bin files (one per track or
// one for all), sectors by FAD, the TOC, and ISO 9660 lookups for the boot.
//
// FADs are absolute: the first track's INDEX 01 is FAD 150. A file's first
// sector follows the previous file's last; a track starts at its INDEX 01,
// so a pregap stored in the file (INDEX 00) sits before it. Data tracks are
// MODE1/2352 (raw) or MODE1/2048 (the header is made up).
//
// Files and audio tracks can be borrowed from another disc (cdrom_borrow): a borrowed file's directory
// record is rewritten to point past this disc's lead-out, where its sectors are the other disc's, and a
// borrowed track's sectors are the other disc's track, sector for sector, silent past its end.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "saturn.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <thread>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <vector>

struct CueFile { std::string path; uint32_t fad, sectors; int secsize; bool audio; FILE* f; uint32_t first = 0; };   // first: the sector of the file at `fad`
struct CueTrack { int num; uint32_t fad; bool audio; };
struct Image { std::vector<CueFile> files; std::vector<CueTrack> tracks; uint32_t leadout = 0; };
static Image g_disc, g_other;

struct Borrowed { uint32_t fad, sectors, other_fad; };      // a file's sectors past the lead-out
static std::vector<Borrowed> g_borrowed;
static std::map<uint32_t, std::array<uint8_t, 2352>> g_rewritten;   // directory sectors as served
static std::vector<int> g_borrowed_tracks;

static uint32_t msf(const std::string& s) {
    int m = 0, sec = 0, fr = 0;
    std::sscanf(s.c_str(), "%d:%d:%d", &m, &sec, &fr);
    return (uint32_t)((m * 60 + sec) * 75 + fr);
}

static bool open_image(const std::string& cue, Image& im) {
    for (size_t i = 0; i < im.files.size(); ++i)     // the parts of one file share its handle
        if (!i || im.files[i].f != im.files[i - 1].f) std::fclose(im.files[i].f);
    im = Image{};
    std::vector<CueFile>& files = im.files;
    std::vector<CueTrack>& tracks = im.tracks;
    std::ifstream in(cue);
    if (!in) return false;
    std::string dir = cue.substr(0, cue.find_last_of("/\\") + 1), line;
    uint32_t fad = 150;
    int cur_track = 0;
    bool cur_audio = false, first_file = true;
    uint32_t pregap = 0;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string kw;
        ss >> kw;
        if (kw == "FILE") {
            size_t q1 = line.find('"'), q2 = line.rfind('"');
            std::string name = q1 != std::string::npos && q2 > q1 ? line.substr(q1 + 1, q2 - q1 - 1) : "";
            if (!first_file) {
                CueFile& p = files.back();
                fad = p.fad + p.sectors;
            }
            first_file = false;
            bool absolute = name.size() > 2 && (name[0] == '/' || name[0] == '\\' || name[1] == ':');
            std::string path = absolute ? name : dir + name;
            FILE* f = std::fopen(path.c_str(), "rb");
            if (!f) { std::fprintf(stderr, "cannot open %s\n", path.c_str()); return false; }
            std::fseek(f, 0, SEEK_END);
            long size = std::ftell(f);
            files.push_back({path, fad, 0, 2352, false, f});
            files.back().sectors = (uint32_t)(size / 2352);   // fixed below for 2048-byte files
        } else if (kw == "TRACK") {
            std::string mode;
            ss >> cur_track >> mode;
            cur_audio = mode == "AUDIO";
            CueFile& f = files.back();
            f.audio = cur_audio;
            if (mode == "MODE1/2048") {
                f.secsize = 2048;
                std::fseek(f.f, 0, SEEK_END);
                f.sectors = (uint32_t)(std::ftell(f.f) / 2048);
            }
        } else if (kw == "PREGAP") {            // SF3-PC-Origin: silence that is on the disc and not in the file
            std::string len;
            ss >> len;
            pregap = msf(len);
        } else if (kw == "INDEX") {
            int idx;
            std::string pos;
            ss >> idx >> pos;
            if (idx == 1 && pregap) {
                CueFile whole = files.back();
                uint32_t at = msf(pos);
                if (at && at > whole.first && at - whole.first < whole.sectors) {   // the file goes on behind the gap
                    uint32_t in = at - whole.first;
                    files.back().sectors = in;
                    whole.first = at; whole.fad += in + pregap; whole.sectors -= in;
                    files.push_back(whole);
                    tracks.push_back({cur_track, whole.fad, cur_audio});
                    pregap = 0;
                    continue;
                }
                pregap = 0;
            }
            if (idx == 1) tracks.push_back({cur_track, files.back().fad + msf(pos) - files.back().first, cur_audio});
        }
    }
    if (files.empty() || tracks.empty()) return false;
    im.leadout = files.back().fad + files.back().sectors;
    return true;
}

// SF3-PC-Origin: files with more room than on the disc. Their places are past the lead-out; what is read there is another
// content when `other` says so at that moment, and else the disc's own, with nothing behind it.
struct Roomy { uint32_t fad, sectors, own_fad, own_sectors; std::vector<uint8_t> other; };
static std::vector<Roomy> g_roomy;
static bool (*g_roomy_other)();
void blood_disc();                                  // blood.cpp
bool cdrom_open(const std::string& cue) {
    static std::string last;
    if (cue != last) g_rewritten.clear();           // the window opens it to look, and the machine again
    last = cue;
    g_roomy.clear();
    if (!open_image(cue, g_disc)) return false;
    blood_disc();
    return true;
}

static const CueFile* file_of(const Image& im, uint32_t fad) {
    for (const CueFile& f : im.files)
        if (fad >= f.fad && fad < f.fad + f.sectors) return &f;
    return nullptr;
}

// The track holding `fad`, and where the next begins.
static const CueTrack* track_at(const Image& im, uint32_t fad, uint32_t& end) {
    for (size_t i = 0; i < im.tracks.size(); ++i) {
        end = i + 1 < im.tracks.size() ? im.tracks[i + 1].fad : im.leadout;
        if (fad >= im.tracks[i].fad && fad < end) return &im.tracks[i];
    }
    return nullptr;
}

// SF3-PC-Origin: by track, since one file may hold a data track and audio tracks.
bool cdrom_is_audio(uint32_t fad) {
    bool audio = false;
    for (const CueTrack& t : g_disc.tracks) if (t.fad <= fad) audio = t.audio;         // they come in order
    return audio && fad < g_disc.leadout;
}

// SF3-PC-Origin: the disc in memory. A thread of its own reads the image from the start, or from where the game last
// had to go to the file itself; the game never waits for it. Where memory is short nothing is kept: the thread only
// reads on a little behind each place the game reads, so that Windows has it at hand.
static const uint32_t kChunk = 1 << 20;
struct Kept {
    FILE* key; std::string path; uint64_t size; uint32_t chunks;
    uint8_t* data;                                  // null: memory is short
    std::atomic<uint8_t>* done; std::atomic<int64_t> want{-1};
};
static std::vector<Kept*> g_kept;                   // stays until the program ends: the thread uses it
static std::atomic<uint64_t> g_kept_bytes;

static const uint64_t kSpare = 2048, kShort = 1024;  // MB: left over after the whole disc, and what gives it all back

// MB that programs can still have. SF3_FREE_MB=BEFORE,LATER,MB is for the tests: the second number once so much is kept.
static uint64_t free_mb() {
    static const char* const said = std::getenv("SF3_FREE_MB");
    unsigned long long a = 0, b = 0, at = 0;
    if (said && std::sscanf(said, "%llu,%llu,%llu", &a, &b, &at) == 3) return g_kept_bytes >> 20 >= at ? b : a;
    MEMORYSTATUSEX m{sizeof m};
    GlobalMemoryStatusEx(&m);
    return std::min(m.ullAvailPhys, m.ullAvailPageFile) >> 20;
}

static void give_back() {
    for (Kept* k : g_kept)
        for (uint32_t i = 0; k->data && i < k->chunks; ++i) k->done[i] = 0;
    Sleep(1000);                                    // the game may just be copying a sector
    for (Kept* k : g_kept)
        if (k->data) VirtualFree(k->data, 0, MEM_RELEASE);
    g_kept_bytes = 0;
    sat_note("the disc: memory became short, all of it given back");
}

static bool load(Kept* k) {                         // false: memory is short
    FILE* f = std::fopen(k->path.c_str(), "rb");
    if (!f) return true;
    std::setvbuf(f, nullptr, _IONBF, 0);
    bool room = true;
    for (uint32_t left = k->chunks, at = 0; left; --left) {
        if (!(room = free_mb() >= kShort)) break;
        if (int64_t w = k->want.exchange(-1); w >= 0) at = (uint32_t)w;
        while (k->done[at]) at = (at + 1) % k->chunks;
        uint64_t from = (uint64_t)at * kChunk;
        size_t n = (size_t)std::min<uint64_t>(kChunk, k->size - from);
        _fseeki64(f, (long long)from, SEEK_SET);
        if (std::fread(k->data + from, 1, n, f) != n) break;       // a bad place: the game reads the file itself
        k->done[at].store(1, std::memory_order_release);
        g_kept_bytes += n;
    }
    std::fclose(f);
    return room;
}

static void keep_reading() {
    if (g_kept[0]->data) {
        bool room = true;
        for (Kept* k : g_kept) if (room) room = load(k);
        while (room) { Sleep(2000); room = free_mb() >= kShort; }
        give_back();
    }
    Kept* k = g_kept[0];                            // the data track
    FILE* f = std::fopen(k->path.c_str(), "rb");
    if (!f) return;
    std::setvbuf(f, nullptr, _IONBF, 0);
    std::vector<uint8_t> scrap(kChunk);
    for (int64_t from = 0, end = 0;;) {
        int64_t w = k->want;
        if (w >= 0 && (w < from || w > end)) from = end = w;
        if (w < 0 || end >= w + 8 || end >= k->chunks) { Sleep(5); continue; }
        _fseeki64(f, end * (long long)kChunk, SEEK_SET);
        (void)!std::fread(scrap.data(), 1, kChunk, f);
        ++end;
    }
}

void cdrom_keep() {
    if (!g_kept.empty()) return;
    uint64_t all = 0;
    for (const CueFile& f : g_disc.files) {
        if (!g_kept.empty() && g_kept.back()->key == f.f) continue;
        _fseeki64(f.f, 0, SEEK_END);
        uint64_t size = (uint64_t)_ftelli64(f.f);
        if (!size) continue;
        Kept* k = new Kept{f.f, f.path, size, (uint32_t)((size + kChunk - 1) / kChunk), nullptr, nullptr};
        all += size;
        g_kept.push_back(k);
    }
    if (g_kept.empty()) return;
    if (free_mb() >= (all >> 20) + kSpare)
        for (Kept* k : g_kept) {
            k->done = new std::atomic<uint8_t>[k->chunks]();
            k->data = (uint8_t*)VirtualAlloc(nullptr, (size_t)k->size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (k->data) continue;
            for (Kept* o : g_kept) { if (o->data) VirtualFree(o->data, 0, MEM_RELEASE); o->data = nullptr; }
            break;
        }
    sat_note("the disc: %llu MB, %s", (unsigned long long)(all >> 20), g_kept[0]->data ? "kept in memory" : "read ahead (memory is short)");
    std::thread(keep_reading).detach();
}
uint64_t cdrom_kept() { return g_kept_bytes; }

static bool read_file(FILE* f, uint64_t at, uint8_t* to, uint32_t n) {
    for (Kept* k : g_kept)
        if (k->key == f) {
            uint32_t a = (uint32_t)(at / kChunk), b = (uint32_t)((at + n - 1) / kChunk);
            if (b >= k->chunks || at + n > k->size) break;
            if (k->data && k->done[a].load(std::memory_order_acquire) && k->done[b].load(std::memory_order_acquire)) {
                std::memcpy(to, k->data + at, n);
                return true;
            }
            k->want = k->data && k->done[a] ? b : a;
            break;
        }
    _fseeki64(f, (long long)at, SEEK_SET);
    return std::fread(to, 1, n, f) == n;
}

static bool read_image(const Image& im, uint32_t fad, uint8_t* raw) {
    const CueFile* f = file_of(im, fad);
    if (!f) return false;
    const uint64_t at = (uint64_t)(fad - f->fad + f->first) * f->secsize;
    if (f->secsize == 2352) return read_file(f->f, at, raw, 2352);
    // MODE1/2048: sync, header (BCD MSF, mode 1), data; EDC/ECC left zero
    std::memset(raw, 0, 2352);
    std::memset(raw + 1, 0xFF, 10);
    auto bcd = [](uint32_t v) { return (uint8_t)((v / 10) << 4 | (v % 10)); };
    raw[12] = bcd(fad / 75 / 60); raw[13] = bcd(fad / 75 % 60); raw[14] = bcd(fad % 75); raw[15] = 1;
    return read_file(f->f, at, raw + 16, 2048);
}

bool cdrom_read_disc(uint32_t fad, uint8_t* raw);
void lang_sector(uint32_t fad, uint8_t* data);      // SF3-PC-Origin: the translation's pictures
bool cdrom_read(uint32_t fad, uint8_t* raw) {
    if (!cdrom_read_disc(fad, raw)) return false;
    lang_sector(fad, raw + 16);
    return true;
}
static bool read_image(const Image& im, uint32_t fad, uint8_t* raw);
static bool read_roomy(const Roomy& r, uint32_t fad, uint8_t* raw) {
    const uint32_t i = fad - r.fad;
    const bool other = !r.other.empty() && g_roomy_other && g_roomy_other();
    if (other || i >= r.own_sectors) {
        if (!read_image(g_disc, r.own_fad, raw)) return false;          // for what is around the data
        std::memset(raw + 16, 0, 2048);
        if (other && (size_t)i * 2048 < r.other.size()) std::memcpy(raw + 16, &r.other[(size_t)i * 2048], std::min<size_t>(2048, r.other.size() - (size_t)i * 2048));
    } else if (!read_image(g_disc, r.own_fad + i, raw)) return false;
    auto bcd = [](uint32_t v) { return (uint8_t)((v / 10) << 4 | (v % 10)); };
    raw[12] = bcd(fad / 75 / 60); raw[13] = bcd(fad / 75 % 60); raw[14] = bcd(fad % 75);
    return true;
}
bool cdrom_read_disc(uint32_t fad, uint8_t* raw) {
    for (const Roomy& r : g_roomy) if (fad - r.fad < r.sectors) return read_roomy(r, fad, raw);
    if (auto it = g_rewritten.find(fad); it != g_rewritten.end()) {
        std::memcpy(raw, it->second.data(), 2352);
        return true;
    }
    for (const Borrowed& b : g_borrowed)
        if (fad >= b.fad && fad < b.fad + b.sectors) {
            if (!read_image(g_other, b.other_fad + (fad - b.fad), raw)) return false;
            auto bcd = [](uint32_t v) { return (uint8_t)((v / 10) << 4 | (v % 10)); };
            raw[12] = bcd(fad / 75 / 60); raw[13] = bcd(fad / 75 % 60); raw[14] = bcd(fad % 75);
            return true;
        }
    uint32_t end, other_end;
    const CueTrack* t = g_borrowed_tracks.empty() ? nullptr : track_at(g_disc, fad, end);
    if (t && std::find(g_borrowed_tracks.begin(), g_borrowed_tracks.end(), t->num) != g_borrowed_tracks.end())
        for (const CueTrack& o : g_other.tracks)
            if (o.num == t->num) {
                track_at(g_other, o.fad, other_end);
                uint32_t at = o.fad + (fad - t->fad);
                if (at < other_end) return read_image(g_other, at, raw);
                std::memset(raw, 0, 2352);
                return true;
            }
    return read_image(g_disc, fad, raw);
}

int cdrom_tracks(CdTrack* out, int max) {
    int n = 0;
    for (const CueTrack& t : g_disc.tracks)
        if (n < max) out[n++] = {t.fad, t.audio ? 0x01u : 0x41u};
    return n;
}

uint32_t cdrom_leadout() { return g_disc.leadout; }

// ---- ISO 9660 ----------------------------------------------------------------------------
using Reader = std::function<bool(uint32_t fad, uint8_t* raw)>;
static const Reader kServed = cdrom_read;

static std::vector<uint8_t> read_user(uint32_t lba, uint32_t size, const Reader& read = kServed) {
    std::vector<uint8_t> out(size);
    uint8_t raw[2352];
    for (uint32_t o = 0; o < size; o += 2048)
        if (read(150 + lba + o / 2048, raw))
            std::memcpy(out.data() + o, raw + 16, size - o < 2048 ? size - o : 2048);
    return out;
}

// A directory record: its file, and where the record itself sits (FAD and offset in the sector's data).
struct Rec { std::string name; uint32_t lba, size; bool dir; uint32_t at_fad, at_off; };

static std::vector<Rec> list(uint32_t lba, uint32_t size, const Reader& read = kServed) {
    std::vector<Rec> out;
    std::vector<uint8_t> d = read_user(lba, size, read);
    for (uint32_t o = 0; o < size;) {
        uint8_t len = d[o];
        if (!len) { o = (o / 2048 + 1) * 2048; continue; }
        uint32_t l = (uint32_t)d[o + 2] | d[o + 3] << 8 | d[o + 4] << 16 | (uint32_t)d[o + 5] << 24;
        uint32_t s = (uint32_t)d[o + 10] | d[o + 11] << 8 | d[o + 12] << 16 | (uint32_t)d[o + 13] << 24;
        uint8_t nlen = d[o + 32];
        std::string name((const char*)&d[o + 33], nlen);
        if (!(nlen == 1 && (name[0] == 0 || name[0] == 1))) {
            size_t semi = name.find(';');
            if (semi != std::string::npos) name.resize(semi);
            if (!name.empty() && name.back() == '.') name.pop_back();
            out.push_back({name, l, s, (d[o + 25] & 2) != 0, 150 + lba + o / 2048, o % 2048});
        }
        o += len;
    }
    return out;
}

static bool root(uint32_t& lba, uint32_t& size, const Reader& read = kServed) {
    std::vector<uint8_t> pvd = read_user(16, 2048, read);
    if (pvd[0] != 1 || std::memcmp(&pvd[1], "CD001", 5)) return false;
    const uint8_t* r = &pvd[156];
    lba = (uint32_t)r[2] | r[3] << 8 | r[4] << 16 | (uint32_t)r[5] << 24;
    size = (uint32_t)r[10] | r[11] << 8 | r[12] << 16 | (uint32_t)r[13] << 24;
    return true;
}

// The record of the file at `path` ("DIR/FILE.EXT", a leading slash allowed).
static bool find_rec(const char* path, Rec& out, const Reader& read = kServed) {
    uint32_t lba, sz;
    if (!root(lba, sz, read)) return false;
    std::string p = path[0] == '/' ? path + 1 : path;
    size_t start = 0;
    for (;;) {
        size_t slash = p.find('/', start);
        std::string part = p.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        bool found = false;
        for (const Rec& r : list(lba, sz, read))
            if (r.name == part) { out = r; lba = r.lba; sz = r.size; found = true; break; }
        if (!found) return false;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

bool cdrom_find(const char* path, uint32_t* fad, uint32_t* size) {
    Rec r;
    if (!find_rec(path, r)) return false;
    *fad = 150 + r.lba;
    *size = r.size;
    return true;
}

// SF3-PC-Origin: every file of the disc's first directory, FAD and size
void cdrom_files(const std::function<void(const std::string& name, uint32_t fad, uint32_t size)>& each) {
    uint32_t lba, sz;
    if (root(lba, sz)) for (const Rec& r : list(lba, sz)) if (!r.dir) each(r.name, 150 + r.lba, r.size);
}

static void put_both_endian(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; ++i) { p[i] = (uint8_t)(v >> 8 * i); p[7 - i] = (uint8_t)(v >> 8 * i); }
}

// SF3-PC-Origin: a file that has become longer, but not past its last sector.
bool cdrom_set_size(const char* path, uint32_t size) {
    Rec r;
    if (!find_rec(path, r, cdrom_read_disc) || (size + 2047) / 2048 != (r.size + 2047) / 2048) return false;
    auto it = g_rewritten.find(r.at_fad);
    if (it == g_rewritten.end()) {
        std::array<uint8_t, 2352> raw{};
        read_image(g_disc, r.at_fad, raw.data());
        it = g_rewritten.emplace(r.at_fad, raw).first;
    }
    put_both_endian(it->second.data() + 16 + r.at_off + 10, size);
    return true;
}

// The place depends on nothing but the disc and what was given room before, for a saved state remembers it.
bool cdrom_give_room(const char* path, uint32_t size, std::vector<uint8_t> other, bool (*when)()) {
    Rec r;
    if (!find_rec(path, r, [](uint32_t fad, uint8_t* raw) { return read_image(g_disc, fad, raw); }) || size < r.size) return false;
    const uint32_t at = g_roomy.empty() ? g_disc.leadout + 150 : g_roomy.back().fad + g_roomy.back().sectors;
    auto it = g_rewritten.find(r.at_fad);
    if (it == g_rewritten.end()) {
        std::array<uint8_t, 2352> raw{};
        read_image(g_disc, r.at_fad, raw.data());
        it = g_rewritten.emplace(r.at_fad, raw).first;
    }
    put_both_endian(it->second.data() + 16 + r.at_off + 2, at - 150);
    put_both_endian(it->second.data() + 16 + r.at_off + 10, size);
    g_roomy.push_back({at, (size + 2047) / 2048, 150 + r.lba, (r.size + 2047) / 2048, std::move(other)});
    g_roomy_other = when;
    return true;
}

bool cdrom_borrow(const std::string& other_cue, const std::string& files, const std::string& tracks, std::string& error) {
    for (CueFile& f : g_other.files) std::fclose(f.f);
    g_other = Image{};
    g_borrowed.clear();
    g_rewritten.clear();
    g_borrowed_tracks.clear();
    if (!open_image(other_cue, g_other)) { error = "cannot open " + other_cue; return false; }
    Reader own = [](uint32_t fad, uint8_t* raw) { return read_image(g_disc, fad, raw); };
    Reader other = [](uint32_t fad, uint8_t* raw) { return read_image(g_other, fad, raw); };
    uint32_t next = g_disc.leadout + 150;
    std::stringstream list_of(files);
    std::string item;
    while (std::getline(list_of, item, ',')) {
        if (item.empty()) continue;
        size_t eq = item.find('=');
        std::string mine = item.substr(0, eq), theirs = eq == std::string::npos ? mine : item.substr(eq + 1);
        Rec m, o;
        if (!find_rec(mine.c_str(), m, own)) { error = mine + " is not on this disc"; return false; }
        if (!find_rec(theirs.c_str(), o, other)) { error = theirs + " is not on " + other_cue; return false; }
        uint32_t sectors = (o.size + 2047) / 2048;
        g_borrowed.push_back({next, sectors, 150 + o.lba});
        auto it = g_rewritten.find(m.at_fad);
        if (it == g_rewritten.end()) {
            std::array<uint8_t, 2352> raw{};
            read_image(g_disc, m.at_fad, raw.data());
            it = g_rewritten.emplace(m.at_fad, raw).first;
        }
        uint8_t* rec = it->second.data() + 16 + m.at_off;
        put_both_endian(rec + 2, next - 150);
        put_both_endian(rec + 10, o.size);
        next += sectors;
    }
    std::stringstream track_list(tracks);
    while (std::getline(track_list, item, ','))
        if (!item.empty()) g_borrowed_tracks.push_back(std::atoi(item.c_str()));
    return true;
}

std::string cdrom_first_file() {
    uint32_t lba, sz;
    if (!root(lba, sz)) return "";
    for (const Rec& r : list(lba, sz))
        if (!r.dir) return r.name;
    return "";
}
