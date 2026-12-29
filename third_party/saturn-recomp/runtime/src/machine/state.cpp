// saturn-recomp runtime — the machine dumped to a file and loaded back.
//
// Recompiled code keeps the SH-2's calls on the host's stack, so a dump is taken only where the
// host's stack can be thrown away: a safe moment (state_point), where everything the run needs to go
// on is in the Saturn's memory and the devices, and the run goes on from one address. A game's own
// task switch is one (tasks.cpp): every parked task is in its jmp_buf, and the switch goes to one
// PC. A loaded dump starts there on a fresh task, as a task resumed somewhere other than where it
// parked always does.
//
// The file: "SATSTATE", the format's version, then the parts (state.h), each its name and its size, in
// the order they load (the VBlank count before the pads, which go on from it),
// so a part this build reads differently is refused rather than read wrong. A dump is written from a
// copy on a thread of its own, beside the file and renamed over it.
#include "room.h"
#include "saturn.h"
#include "sf3.h"
#include "state.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <map>
#include <thread>

static const char kMagic[8] = {'S', 'A', 'T', 'S', 'T', 'A', 'T', 'E'};
static const uint32_t kVersion = 102;            // SF3-PC-Origin: our own parts
extern bool g_sh2_state_due;

// An optional part may be missing from a dump made before it existed; its fields keep their values.
static const struct { const char* name; void (*fn)(State&); bool optional; } kParts[] = {
    {"machine", machine_state}, {"video", video_state},     {"core", core_state},       {"mmio", mmio_state},
    {"bios", bios_state},       {"scu", scu_state},         {"scudsp", scudsp_state},   {"onchip", onchip_state},
    {"smpc", smpc_state},       {"cdblock", cdblock_state}, {"vdp1", vdp1_state},       {"vdp2", vdp2_state},
    {"sound", sound_state},     {"scsp", scsp_state},       {"tasks", tasks_state},     {"cddrive", cddrive_state, true},
    {"cdfs", cdfs_state, true},   {"clock", clock_state, true}, {"cdpos", cdpos_state, true},
    {"text", text_state, true},                     // SF3-PC-Origin: the translation (text.cpp)
    {"letters", letters_state, true}, {"cdmore", cdmore_state, true}, {"room", room_state, true},
};

static std::string g_loading_path;

void state_fail(const char* what) {
    sat_fatal("state %s: %s", g_loading_path.empty() ? "dump" : g_loading_path.c_str(), what);
}

void core_state(State& s) {
    s.raw(g_wram_l, 0x100000);
    s.raw(g_wram_h, 0x100000);
    for (int i = 0; i < sh2_active_slots(); ++i) {
        const SH2Module* m = sh2_active_slot(i);
        std::string name = m ? m->name : "";
        s.str(name);
        if (!s.loading) continue;
        m = nullptr;
        for (int k = 0; k < g_sh2_nmodules && !name.empty(); ++k)
            if (name == g_sh2_modules[k]->name) m = g_sh2_modules[k];
        if (!name.empty() && !m) state_fail(("no module " + name + " in this build").c_str());
        sh2_set_active_slot(i, m);
    }
}

// ---- writing --------------------------------------------------------------------------------
static std::atomic<bool> g_writing;
static std::thread g_writer;
static bool g_wanted;
static std::vector<uint64_t> g_at_list;         // SF3-PC-Origin: --state-at A,B,...; '%' in --state-out is the VBlank
static uint64_t g_at_vblank = ~0ull;            // --state-at: the first safe moment from this VBlank on
static std::chrono::steady_clock::time_point g_next;
static bool g_points;                           // the run has safe moments (state_enable)
static const char* g_stop_why;                  // the run stops once this dump is written
static uint64_t g_stop_by;                      // ... or at this VBlank without one

static std::thread g_quick_writer;
static bool g_quick_due;                        // SF3-PC-Origin: the player's quick save, below
static void quick_poll();
static void quick_point(SH2Context& c);

static void put(std::vector<uint8_t>& out, const void* p, size_t n) {
    auto* b = static_cast<const uint8_t*>(p);
    out.insert(out.end(), b, b + n);
}

static void write_file(std::vector<uint8_t> bytes, std::string path, uint64_t vblank) {
    std::string part = path + ".part";
    FILE* f = std::fopen(part.c_str(), "wb");
    bool ok = f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (f) ok = std::fclose(f) == 0 && ok;
    std::error_code e;
    if (ok) std::filesystem::rename(part, path, e);
    if (!ok || e) sat_note("state: cannot write %s", path.c_str());
    else sat_note("state: VBlank %llu to %s, %zu KB", (unsigned long long)vblank, path.c_str(), bytes.size() >> 10);
    g_writing = false;
}

void state_enable() { g_points = true; }

void state_init() {
    if (!g_cfg.state_at.empty()) {
        for (size_t i = 0; i < g_cfg.state_at.size();) { size_t e = g_cfg.state_at.find(',', i); g_at_list.push_back(std::stoull(g_cfg.state_at.substr(i))); i = e == std::string::npos ? g_cfg.state_at.size() : e + 1; }
        g_at_vblank = g_at_list.front(); g_at_list.erase(g_at_list.begin());
    }
    g_points = true;
    if (g_cfg.state_every) g_next = std::chrono::steady_clock::now() + std::chrono::seconds(g_cfg.state_every);
}

// From the master's polls: a dump is due by the host's clock, or a stop has waited long enough.
void state_poll() {
    quick_poll();
    g_sh2_state_due = g_quick_due;
    if (g_cfg.state_out.empty()) return;
    if (sat_vblanks() >= g_at_vblank) g_wanted = true;
    if (g_cfg.state_every && std::chrono::steady_clock::now() >= g_next) {
        g_next = std::chrono::steady_clock::now() + std::chrono::seconds(g_cfg.state_every);
        g_wanted = true;
    }
    g_sh2_state_due = g_wanted || g_quick_due;
    if (g_stop_why && sat_vblanks() >= g_stop_by) {
        sat_note("state: no safe moment came, so none was written at the stop");
        sat_stop(g_stop_why);
    }
}

void state_stop(const char* why) {
    if (g_cfg.state_out.empty() || !g_points) sat_stop(why);
    if (g_stop_why) return;
    g_stop_why = why;
    g_stop_by = sat_vblanks() + 120;
    g_wanted = true;
}

static std::vector<uint8_t> dump() {
    std::vector<uint8_t> out;
    out.reserve(6 << 20);
    put(out, kMagic, sizeof kMagic);
    put(out, &kVersion, sizeof kVersion);
    for (auto& p : kParts) {
        State s;
        p.fn(s);
        uint8_t n = (uint8_t)std::strlen(p.name);
        uint64_t size = s.data.size();
        put(out, &n, 1);
        put(out, p.name, n);
        put(out, &size, sizeof size);
        put(out, s.data.data(), s.data.size());
    }
    return out;
}

void state_point(SH2Context& c) {
    if (&c != &g_master) return;                // SF3-PC-Origin: one of the game's routines run for the menu
    if (g_quick_due) quick_point(c);
    if (!g_wanted || g_writing || c.cpu != 0 || sat_in_interrupt() || state_slave_busy()) return;
    g_wanted = g_sh2_state_due = false;
    g_at_vblank = ~0ull;
    if (!g_at_list.empty()) { g_at_vblank = g_at_list.front(); g_at_list.erase(g_at_list.begin()); }
    std::vector<uint8_t> out = dump();
    if (g_writer.joinable()) g_writer.join();
    g_writing = true;
    std::string path = g_cfg.state_out;
    if (size_t at = path.find('%'); at != std::string::npos) path.replace(at, 1, std::to_string(sat_vblanks()));
    static int dumps;
    if (size_t at = path.find('#'); at != std::string::npos) path.replace(at, 1, std::to_string(dumps++));     // SF3-PC-Origin
    g_writer = std::thread(write_file, std::move(out), path, sat_vblanks());
    if (g_stop_why) {
        g_writer.join();
        sat_stop(g_stop_why);
    }
}

void sf3_state_point(SH2Context& c) { state_point(c); }

void state_finish() {
    if (g_writer.joinable()) g_writer.join();
    if (g_quick_writer.joinable()) g_quick_writer.join();
}

// ---- loading --------------------------------------------------------------------------------
using Parts = std::map<std::string, std::vector<uint8_t>>;
static const char kOther[] = "a dump in another format's version";

static const char* read_file(const std::string& path, std::vector<uint8_t>& bytes) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return "cannot open it";
    std::vector<uint8_t> buf(1 << 20);
    for (size_t n; (n = std::fread(buf.data(), 1, buf.size(), f)) > 0;) bytes.insert(bytes.end(), buf.data(), buf.data() + n);
    std::fclose(f);
    return nullptr;
}

static const char* take_apart(const std::vector<uint8_t>& bytes, size_t from, Parts& parts) {
    size_t at = from + sizeof kMagic + sizeof kVersion;
    uint32_t version;
    if (bytes.size() < at || std::memcmp(bytes.data() + from, kMagic, sizeof kMagic)) return "not a dump";
    std::memcpy(&version, bytes.data() + from + sizeof kMagic, sizeof version);
    if (version != kVersion) return kOther;
    while (at < bytes.size()) {
        uint8_t n = bytes[at++];
        uint64_t size;
        if (bytes.size() - at < n + sizeof size) return "cut short";
        std::string name(reinterpret_cast<const char*>(bytes.data() + at), n);
        std::memcpy(&size, bytes.data() + at + n, sizeof size);
        at += n + sizeof size;
        if (bytes.size() - at < size) return "cut short";
        parts[name].assign(bytes.begin() + (std::ptrdiff_t)at, bytes.begin() + (std::ptrdiff_t)(at + size));
        at += size;
    }
    return nullptr;
}

static void apply(Parts& parts) {
    for (auto& p : kParts) {
        auto it = parts.find(p.name);
        if (it == parts.end() && p.fn == room_state) room_none();
        if (it == parts.end() && p.optional) continue;
        if (it == parts.end()) state_fail((std::string("no part ") + p.name).c_str());
        State s;
        s.loading = true;
        s.data = std::move(it->second);
        p.fn(s);
        if (s.pos != s.data.size()) state_fail((std::string("the part ") + p.name + " is longer than this build reads").c_str());
    }
    sh2_forget();       // SF3-PC-Origin
    sf3_video_loaded();
}

void state_load(const std::string& path) {
    g_loading_path = path;
    std::vector<uint8_t> bytes;
    Parts parts;
    if (const char* e = read_file(path, bytes)) state_fail(e);
    if (const char* e = take_apart(bytes, 0, parts)) state_fail(e);
    apply(parts);
    sat_note("state: loaded %s at VBlank %llu, going on at %08X", path.c_str(), (unsigned long long)sat_vblanks(), g_master.pc);
    g_loading_path.clear();
}

// ---- SF3-PC-Origin: the player's quick save ----------------------------------------------------
// A dump in saves/quick/GAME.state, behind a mark and a sum over all of it. A load is refused before anything is changed
// when the file is not whole, or is another disc's or another version's. The run is then at any place of the program, both
// CPUs with calls of their own: the slave's are given up (state_drop_slave), the master's by throwing StateLoaded.
extern bool g_state_keep_saves;                 // bios.cpp
static const char kQuick[8] = {'S', 'F', '3', 'Q', 'U', 'I', 'C', 'K'};
static const size_t kQuickHead = sizeof kQuick + 4;
static std::atomic<int> g_quick_ask, g_quick_said;
static int g_quick_now;
static uint64_t g_quick_by;                     // no safe moment until this VBlank: it cannot be done now

void sf3_quick(int what) { g_quick_ask = what; }
int sf3_quick_said() { return g_quick_said.exchange(0); }
std::string sf3_quick_file(bool last) {
    std::filesystem::path dir = std::filesystem::path(g_cfg.save).parent_path();
    if (dir.empty()) dir = exe_dir() + "saves";
    return (dir / "quick" / (std::string(g_sf3_game) + (last ? ".last.state" : ".state"))).generic_string();
}

// For tests, SF3_QUICK="VBLANK:WHAT ...", one after the other: S, L, P (the last but one), D (a dump to --state-out)
static void quick_script() {
    static const char* at = std::getenv("SF3_QUICK");
    if (!at || !*at || g_quick_due || g_wanted || g_writing) return;
    char* e;
    uint64_t v = std::strtoull(at, &e, 10);
    if (*e != ':') { at = nullptr; return; }
    if (sat_vblanks() < v) return;
    if (e[1] == 'D') g_wanted = true; else g_quick_ask = e[1] == 'S' ? QUICK_SAVE : e[1] == 'L' ? QUICK_LOAD : QUICK_LOAD_LAST;
    at = e[2] ? e + 3 : e + 2;
}

static void quick_poll() {
    quick_script();
    if (int q = g_quick_ask.exchange(0)) { g_quick_now = q; g_quick_due = true; g_quick_by = sat_vblanks() + 180; }
    if (g_quick_due && sat_vblanks() >= g_quick_by) { g_quick_due = false; sat_note("quick: no safe moment came"); g_quick_said = QUICK_NOT_NOW; }
}

static void quick_write(std::vector<uint8_t> bytes, std::string path, std::string last) {
    namespace fs = std::filesystem;
    uint32_t sum = sh2_crc32(bytes.data() + kQuickHead, bytes.size() - kQuickHead);
    std::memcpy(bytes.data() + sizeof kQuick, &sum, 4);
    std::error_code e, none;
    fs::create_directories(fs::path(path).parent_path(), none);
    std::string part = path + ".part";
    FILE* f = std::fopen(part.c_str(), "wb");
    bool ok = f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (f) ok = std::fclose(f) == 0 && ok;
    if (ok) {
        if (fs::exists(path, none)) fs::rename(path, last, none);
        fs::rename(part, path, e);
    }
    if (!ok || e) { fs::remove(part, none); sat_note("quick: cannot write %s", path.c_str()); }
    else sat_note("quick: %s, %zu KB", path.c_str(), bytes.size() >> 10);
    g_quick_said = ok && !e ? QUICK_SAVED : QUICK_NOT_WRITTEN;
}

// The parts of a file, or why it cannot be loaded
static int quick_read(const std::string& path, Parts& parts) {
    std::vector<uint8_t> b;
    if (read_file(path, b)) return QUICK_NONE;
    uint32_t sum;
    if (b.size() < kQuickHead || std::memcmp(b.data(), kQuick, sizeof kQuick)) return QUICK_BROKEN;
    std::memcpy(&sum, b.data() + sizeof kQuick, 4);
    if (sum != sh2_crc32(b.data() + kQuickHead, b.size() - kQuickHead)) return QUICK_BROKEN;
    if (const char* e = take_apart(b, kQuickHead, parts)) return e == kOther ? QUICK_OTHER : QUICK_BROKEN;
    static const char* const changing[] = {"bios", "smpc", "cdblock", "vdp1", "text", "letters", "cdmore"};      // of no fixed size
    for (auto& p : kParts) {
        auto it = parts.find(p.name);
        if (it == parts.end() && (p.fn == cdmore_state || p.fn == room_state)) continue;     // versions before 1.11.4 and 1.15.0 had none
        if (it == parts.end()) return QUICK_OTHER;
        if (std::any_of(std::begin(changing), std::end(changing), [&](const char* c) { return !std::strcmp(c, p.name); })) continue;
        State s;
        p.fn(s);
        if (s.data.size() != it->second.size()) return QUICK_OTHER;
        if (p.fn == machine_state && std::memcmp(s.data.data(), it->second.data(), 32)) return QUICK_OTHER;       // the disc
    }
    return 0;
}

static void quick_point(SH2Context&) {
    if (sat_in_interrupt()) return;
    if (g_quick_now == QUICK_SAVE) {
        if (state_slave_busy()) return;
        g_quick_due = false;
        std::vector<uint8_t> d = dump(), out(kQuickHead);
        std::memcpy(out.data(), kQuick, sizeof kQuick);
        put(out, d.data(), d.size());
        if (g_quick_writer.joinable()) g_quick_writer.join();
        sat_note("quick: saved at VBlank %llu, %08X", (unsigned long long)sat_vblanks(), g_master.pc);
        g_quick_writer = std::thread(quick_write, std::move(out), sf3_quick_file(false), sf3_quick_file(true));
        return;
    }
    g_quick_due = false;
    if (g_quick_writer.joinable()) g_quick_writer.join();
    Parts parts;
    std::string path = sf3_quick_file(g_quick_now == QUICK_LOAD_LAST);
    if (int why = quick_read(path, parts)) { sat_note("quick: %s cannot be loaded (%d)", path.c_str(), why); g_quick_said = why; return; }
    state_drop_slave();
    g_loading_path = path;
    g_state_keep_saves = true;
    apply(parts);
    g_state_keep_saves = false;
    g_loading_path.clear();
    sat_note("quick: loaded %s, VBlank %llu, going on at %08X", path.c_str(), (unsigned long long)sat_vblanks(), g_master.pc);
    g_quick_said = QUICK_LOADED;
    throw StateLoaded{};
}
