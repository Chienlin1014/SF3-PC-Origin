// SF3-PC-Origin - the translation. The game's text routines are all in X003: one takes a message number, one hands out the
// message a code at a time, and one draws the character of a code. sh2_enter steps in there. The game's memory keeps the
// disc's text, and a save the disc's names, so the language can be changed at any time.
//
// Codes of ours are 0x4000 and up, which the disc's text never uses: both languages can be on the screen together.
#include "saturn/sh2.h"
#include "saturn.h"
#include "sf3.h"
#include "text.h"
#include "tune.h"
#include "state.h"
#include "ui.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <unordered_map>
#include <vector>

volatile int g_sf3_lang;
TextGlyph g_text_at[0x80000 / 8];

using Codes = std::vector<uint16_t>;                            // ends with 0
struct File { std::string name; uint32_t size, crc; std::unordered_map<uint32_t, Codes> own; };
static std::unordered_map<uint32_t, Codes> g_common;
static std::vector<Codes> g_own;                                // the talk that is ours and on no disc (blood.cpp): in Chinese, then in Japanese
static std::vector<File> g_files;
static std::vector<uint16_t> g_chars;                           // code - 0x4000 -> UTF-16
static std::vector<uint8_t> g_glyphs, g_strings;                // what the game reads at kLangGlyphs and kLangNames
static std::map<std::string, uint32_t> g_names;                 // a name as saves have it -> its string's address

static const size_t kRows = g_sf3_scenario == 1 ? 13 : 12;

// The discs' one-byte letters: katakana as in JIS X 0201, and hiragana at 0x86 to 0x9F and 0xE0 to 0xFD in the same order. A voice
// mark is a letter of its own behind the one it belongs to.
static const wchar_t kKana[] = L"。「」、・ヲァィゥェォャュョッーアイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワン゛゜";     // 0xA1 on
static wchar_t kana_of(uint32_t c) {                            // 0: it is none
    const bool hira = (c >= 0x86 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFD);
    if (hira) c = c < 0xA0 ? c + 0x20 : c - 0x20;
    if (c < 0xA1 || c > 0xDF) return 0;
    const wchar_t w = kKana[c - 0xA1];
    return hira && w >= L'ァ' && w <= L'ヶ' ? (wchar_t)(w - 0x60) : w;
}
static wchar_t voiced(wchar_t w, uint32_t mark) {               // 0xDE or 0xDF behind it
    const wchar_t k = w >= 0x3041 && w <= 0x3096 ? (wchar_t)(w + 0x60) : w;
    if (k == L'ウ' && mark == 0xDE) return (wchar_t)(w + (L'ヴ' - L'ウ'));
    if (k >= L'ハ' && k <= L'ホ' && (k - L'ハ') % 3 == 0) return (wchar_t)(w + (mark == 0xDE ? 1 : 2));
    if (mark == 0xDE && ((k >= L'カ' && k <= L'チ' && (k - L'カ') % 2 == 0) || k == L'ツ' || k == L'テ' || k == L'ト')) return (wchar_t)(w + 1);
    return 0;
}
static bool kana_codes(wchar_t w, Codes& out) {
    static const auto all = [] {
        std::unordered_map<wchar_t, Codes> m;
        for (uint32_t c = 0x86; c <= 0xFD; ++c) if (const wchar_t k = kana_of(c); k && c != 0x90) {        // the long mark is there twice
            m.emplace(k, Codes{(uint16_t)c});
            for (uint32_t v : {0xDEu, 0xDFu}) if (const wchar_t x = voiced(k, v)) m.emplace(x, Codes{(uint16_t)c, (uint16_t)v});
        }
        return m;
    }();
    const auto it = all.find(w);
    if (it == all.end()) return false;
    out.insert(out.end(), it->second.begin(), it->second.end());
    return true;
}
static Codes parse(const std::string& s, std::unordered_map<uint16_t, uint16_t>& code, bool japanese = false) {
    Codes out;
    for (size_t i = 0; i < s.size();) {
        uint8_t b = (uint8_t)s[i];
        if (b == '{') {
            size_t e = s.find('}', i);
            if (e == std::string::npos) break;
            for (size_t p = i + 1; p < e;) {
                size_t q = s.find(':', p);
                if (q == std::string::npos || q > e) q = e;
                out.push_back((uint16_t)std::strtoul(s.substr(p, q - p).c_str(), nullptr, 16));
                p = q + 1;
            }
            i = e + 1;
            continue;
        }
        uint32_t c = b;
        int more = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : b >= 0xC0 ? 1 : 0;
        if (more) c = b & (0x3F >> more);
        for (++i; more && i < s.size(); --more, ++i) c = c << 6 | ((uint8_t)s[i] & 0x3F);
        if (c < 0x20 || c > 0xFFFF) continue;
        if (c < 0x7F) { out.push_back((uint16_t)c); continue; }                 // the disc's code for it is the same
        if (japanese && kana_codes((wchar_t)c, out)) continue;                  // as the disc writes it
        auto it = code.find((uint16_t)c);
        if (it == code.end()) {
            if (g_chars.size() >= 0x3F00) continue;
            it = code.emplace((uint16_t)c, (uint16_t)(0x4000 + g_chars.size())).first;
            g_chars.push_back((uint16_t)c);
        }
        out.push_back(it->second);
    }
    out.push_back(0);
    return out;
}

// Pictures on the disc with writing in them: what the translation changes, put in as the drive reads. In the same way the
// portraits that were made from the player's own Premium Disc (converter/faces.py), which stand apart from the language.
volatile int g_sf3_faces;
static bool g_have_faces;
bool faces_there() { return g_have_faces; }
bool cdrom_set_size(const char* path, uint32_t size);            // cdrom.cpp
struct Picture { std::string path; uint32_t size, crc, fad = 0, now = 0; bool face = false; struct Piece { uint32_t at, n; size_t from; }; std::vector<Piece> pieces; };
static std::vector<Picture> g_pictures;
static std::vector<uint8_t> g_picture_data;
static void pictures_load(const std::string& path, bool faces = false) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t>& d = g_picture_data;
    size_t o = d.size();
    d.insert(d.end(), std::istreambuf_iterator<char>(in), {});
    if (faces) g_have_faces = d.size() > o;
    auto word = [&] { uint32_t v = 0; if (o + 4 <= d.size()) std::memcpy(&v, &d[o], 4); o += 4; return v; };
    while (o < d.size()) {
        Picture p;
        uint32_t n = word();
        if (n > 200 || o + n > d.size()) return;
        p.path.assign((const char*)&d[o], n); o += n;
        p.size = p.now = word(); if (faces) p.now = word(); p.crc = word(); n = word(); p.face = faces;
        while (n-- && o < d.size()) { uint32_t at = word(), len = word(); if (o + len > d.size()) return; p.pieces.push_back({at, len, o}); o += len; }
        g_pictures.push_back(std::move(p));
    }
}
void lang_sector(uint32_t fad, uint8_t* data) {
    for (Picture& p : g_pictures) {
        if (!p.fad) {                                           // only if the disc's file is the one that was translated
            p.fad = ~0u;
            uint32_t at, size, crc = 0;
            if (!cdrom_find(p.path.c_str(), &at, &size) || size != p.size) continue;
            std::vector<uint8_t> file, raw(2352);
            for (uint32_t i = 0; i < (size + 2047) / 2048; ++i) { if (!cdrom_read_disc(at + i, raw.data())) break; file.insert(file.end(), &raw[16], &raw[16] + 2048); }
            if (file.size() < size || (crc = sh2_crc32(file.data(), size)) != p.crc) continue;
            if (p.now > size) cdrom_set_size(p.path.c_str(), p.now);         // longer within its last sector; the disc's own has nothing there
            p.fad = at;
        }
        if (!(p.face ? g_sf3_faces : g_sf3_lang)) continue;
        if (fad < p.fad || fad - p.fad >= (p.size + 2047) / 2048) continue;
        uint32_t lo = (fad - p.fad) * 2048, hi = lo + 2048;
        if (!lo || p.face) sat_trace("%s: ours from +%X", p.path.c_str(), lo);
        for (const Picture::Piece& q : p.pieces) {
            uint32_t a = std::max(lo, q.at), b = std::min(hi, q.at + q.n);
            if (a < b) std::memcpy(data + (a - lo), &g_picture_data[q.from + (a - q.at)], b - a);
        }
    }
}

void faces_load(const std::string& path) { pictures_load(path, true); }
bool lang_there() { return !g_common.empty(); }
bool lang_load(const std::string& dir, const std::string& game) {
    std::ifstream in(dir + game + ".zh-TW.txt", std::ios::binary);
    if (!in) return false;
    pictures_load(dir + game + ".pic");
    std::unordered_map<uint16_t, uint16_t> code;
    std::unordered_map<uint32_t, Codes>* to = nullptr;
    bool names = false;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == ';') continue;
        if (line[0] == '[') {
            std::istringstream s(line.substr(1, line.find(']') - 1));
            std::string n, crc;
            uint32_t size = 0;
            s >> n >> size >> crc;
            names = n == "names";
            to = names ? nullptr : &g_common;
            if (n != "*" && !names) { g_files.push_back({n, size, (uint32_t)std::strtoul(crc.c_str(), nullptr, 16), {}}); to = &g_files.back().own; }
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        if (to) { (*to)[(uint32_t)std::strtoul(line.c_str(), nullptr, 16)] = parse(line.substr(eq + 1), code); continue; }
        if (!names) continue;
        std::string key;
        for (size_t i = 0; i + 1 < eq; i += 2) key += (char)std::strtoul(line.substr(i, 2).c_str(), nullptr, 16);
        g_names[key] = kLangNames + (uint32_t)g_strings.size();
        for (uint16_t c : parse(line.substr(eq + 1), code)) { g_strings.push_back((uint8_t)(c >> 8)); g_strings.push_back((uint8_t)c); }
    }
    if (g_sf3_scenario == 2) for (int l : {0, 1}) for (const char* t : kBloodTalk[l]) g_own.push_back(parse(t, code, l));
    // the characters: 12 rows of 16 dots, as the disc's own are (scenario 1 reads an empty one more)
    g_glyphs.assign(g_chars.size() * kRows * 2, 0);
    std::unordered_map<uint16_t, size_t> at;
    for (size_t i = 0; i < g_chars.size(); ++i) at[g_chars[i]] = i;
    std::ifstream f(dir + "font12.bin", std::ios::binary);
    uint8_t r[26];
    size_t have = 0;
    while (f.read((char*)r, 26))
        if (auto it = at.find((uint16_t)(r[0] << 8 | r[1])); it != at.end()) { std::memcpy(&g_glyphs[it->second * kRows * 2], r + 2, 24); ++have; }
    std::fprintf(stderr, "language: %zu files, %zu characters (%zu with a pixel form), %zu names\n", g_files.size(), g_chars.size(), have, g_names.size());
    return lang_there();
}

uint32_t lang_io_read(uint32_t a, int size) {
    const std::vector<uint8_t>& v = a >= kLangNames ? g_strings : g_glyphs;
    uint32_t o = a - (a >= kLangNames ? kLangNames : kLangGlyphs), x = 0;
    for (int i = 0; i < size; ++i) x = x << 8 | (o + i < v.size() ? v[o + i] : 0);
    return x;
}

std::wstring lang_name(const std::string& kept) {
    std::wstring w;
    auto it = g_names.find(kept);
    if (!g_ui && it != g_names.end()) {
        for (uint32_t a = it->second;; a += 2) {
            uint32_t c = lang_io_read(a, 2);
            if (!c) return w;
            w += (wchar_t)(c >= 0x4000 && c - 0x4000 < g_chars.size() ? g_chars[c - 0x4000] : c);
        }
    }
    for (uint8_t b : kept) {
        const wchar_t v = b >= 0xDE && b <= 0xDF && !w.empty() ? voiced(w.back(), b) : 0;
        if (v) w.back() = v; else w += kana_of(b) ? kana_of(b) : (wchar_t)b;
    }
    return w;
}

// The disc's own text, out of a file of an ordinary scene, which has all the names of things: a message is a bit stream, each byte coded by the one before
// it. Kanji are numbered anew in every file, and are known by their dots.
static const struct { uint32_t dots; uint16_t ch; } kKanji[] = {
#include "kanji.inc"
};
bool cdrom_find(const char* path, uint32_t* fad, uint32_t* size);
std::wstring disc_message(uint32_t msg) {
    static const std::vector<uint8_t> file = [] {
        static const char* const from[4] = {"/X5BTL101.BIN", "/X5BTL202.BIN", "/X5BTL305.BIN", "/X5BTL99.BIN"};
        std::vector<uint8_t> f, raw(2352);
        uint32_t at, size;
        if (cdrom_find(from[g_sf3_scenario - 1], &at, &size))
            for (uint32_t i = 0; i < (size + 2047) / 2048 && cdrom_read_disc(at + i, raw.data()); ++i) f.insert(f.end(), &raw[16], &raw[16] + 2048);
        return f;
    }();
    const uint32_t kEnd = (uint32_t)file.size();
    if (!kEnd) return L"";
    auto b = [&](uint32_t a) -> uint32_t { return a < kEnd ? file[a] : 0; };
    auto at = [&](uint32_t a) { return (b(a) << 24 | b(a + 1) << 16 | b(a + 2) << 8 | b(a + 3)) - 0x00200000u; };
    const bool first = g_sf3_scenario == 1;
    const uint32_t trees = at(first ? 12 : 24), banks = at(first ? 24 : 36), glyphs = first ? at(0) + 224 * 28 : at(12), bytes = first ? 28 : 24;
    uint32_t p = at(banks + (msg >> 8) * 4);
    for (uint32_t i = msg & 0xFF; i--; p += 1 + b(p)) if (p >= kEnd || !b(p)) return L"";
    if (p >= kEnd || !b(p)) return L"";
    uint32_t bit = ++p * 8, before = 0;
    std::wstring w;
    for (int n = 0; n < 512; ++n) {
        uint32_t code = 0;
        for (int half = 0; half < 2; ++half) {
            uint32_t leaf = at(trees + before * 8), t = at(trees + before * 8 + 4) * 8;
            auto next = [&](uint32_t& q) { const uint32_t v = b(q >> 3) >> (7 - (q & 7)) & 1; ++q; return v; };
            // the tree in the order root, left, right; 1 is a leaf, whose bytes stand apart. To go right, the left one is passed over
            for (int deep = 0; !next(t); ++deep) {
                if (deep > 64 || t >= kEnd * 8) return L"";
                if (next(bit)) for (int open = 1; open && t < kEnd * 8;) if (next(t)) { --open; ++leaf; } else ++open;
            }
            before = b(leaf);
            code = code << 8 | before;
        }
        if (!code) return w;
        if (code >= 0x100) {
            uint32_t h = 2166136261u;
            for (uint32_t i = 0; i < bytes; ++i) h = (h ^ b(glyphs + (code - 0x100) * bytes + i)) * 16777619u;
            const auto* k = std::lower_bound(std::begin(kKanji), std::end(kKanji), h, [](auto& x, uint32_t v) { return x.dots < v; });
            w += k != std::end(kKanji) && k->dots == h ? (wchar_t)k->ch : L'?';
        } else if (const wchar_t v = code >= 0xDE && code <= 0xDF && !w.empty() ? voiced(w.back(), code) : 0) w.back() = v;
        else if (const wchar_t v2 = kana_of(code)) w += v2;
        else if (code >= 0x20 && code < 0x7F) w += (wchar_t)code;
    }
    return L"";
}

std::wstring lang_message(uint32_t msg) {
    std::wstring w;
    if (auto it = g_common.find(msg); it != g_common.end())
        for (uint16_t c : it->second) if (c) w += (wchar_t)(c >= 0x4000 && c - 0x4000u < g_chars.size() ? g_chars[c - 0x4000] : c);
    return w;
}

// The text file in memory: the game loads one a scene, always to the same place.
static const File* file_now() {
    static const File* now;
    static uint8_t head[64], none = 1;
    if (!none && !std::memcmp(head, g_wram_l, 64)) return now;
    std::memcpy(head, g_wram_l, 64);
    none = 0;
    now = nullptr;
    for (const File& f : g_files) if (f.size <= 0x10000 && sh2_crc32(g_wram_l, f.size) == f.crc) { now = &f; break; }
    if (!now) none = 1;                                         // still loading, perhaps
    return now;
}

struct Stream { const uint16_t* p; };                           // null: the disc's own text
static Stream g_stream[2];                                      // the message being shown; a name or an item inside one
static const uint16_t kNothing = 0;
static const uint32_t kAnyTalk = 0x907;                         // what the disc's routine opens while a line of ours is handed out
static bool g_plain;                                            // the next name is not to be shown but kept: the disc's own, in its one-byte letters

static void start(int which, uint32_t msg) {
    g_stream[which].p = nullptr;
    bool plain = which && g_plain;
    if (which) g_plain = false;
    if (const size_t own = (size_t)blood_talk(msg) + (g_sf3_lang ? 0 : std::size(kBloodTalk[0])); blood_talk(msg) >= 0 && own < g_own.size()) { g_stream[which].p = g_own[own].data(); return; }
    if (!g_sf3_lang || plain) return;
    const File* f = file_now();
    if (!f) return;
    int32_t n = (int32_t)msg;
    msg = (uint32_t)((n < 0 ? n + 255 : n) >> 8 << 8 | (n & 255));             // as the game takes it apart
    if (auto it = f->own.find(msg); it != f->own.end()) g_stream[which].p = it->second.data();
    else if (auto at = g_common.find(msg); at != g_common.end()) g_stream[which].p = at->second.data();
}
static bool next(SH2Context& c, int which) {
    const uint16_t*& p = g_stream[which].p;
    if (!p) return false;
    c.r[0] = *p;
    p = *p ? p + 1 : &kNothing;
    c.pc = c.pr;
    SH2_COST(300);                                              // about what the disc's own takes
    return true;
}

// In a state file: the rest of each message
static Codes rest[2];
void text_state(State& s) {
    for (int i = 0; i < 2; ++i) {
        if (!s.loading) { rest[i].clear(); if (const uint16_t* p = g_stream[i].p) { while (*p) rest[i].push_back(*p++); rest[i].push_back(0); } }
        s.vec(rest[i]);
        if (s.loading) g_stream[i].p = rest[i].empty() || rest[i].back() ? nullptr : rest[i].data();
    }
}

// Before the instruction at a place listed under "enter" in games/*.json. True: c.pc says where to go on.
bool sh2_enter(SH2Context& c, uint32_t at) {
    if (at >> 24 == 0x0B) return blood_enter(c, at);
    if (!lang_there()) return false;
    switch (at) {
    case 0x060392F0u: start(0, c.r[4]); if (blood_talk(c.r[4]) >= 0) c.r[4] = kAnyTalk; return false;
    case 0x06036974u: g_plain = true; return false;             // other programs' way in: they fill in the names of who joins
    case 0x06039494u: start(1, c.r[4]); return false;
    case 0x060392CCu: return next(c, 0);
    case 0x06039470u: return next(c, 1);
    case 0x06039078u: {                                         // draw a string of one-byte letters: often a name
        if (!g_sf3_lang) return false;
        std::string s;
        for (uint32_t a = c.r[4], b; s.size() < 16 && (b = ld8(a)); ++a) s += (char)b;
        auto it = g_names.find(s);
        if (it == g_names.end()) return false;
        c.r[4] = it->second;
        c.pc = sf3_at(0x06038F88u);                                     // the same for two-byte ones, with the same arguments
        return true;
    }
    case 0x06039C60u: {                                         // put a string into the message: a name, a number, an item
        if (!g_sf3_lang) return false;
        std::string s;
        for (uint32_t a = c.r[4], b; s.size() < 16 && (b = ld16(a)); a += 2) { if (b > 0xFF) return false; s += (char)b; }
        auto it = g_names.find(s);
        if (it != g_names.end()) c.r[4] = it->second;
        return false;
    }
    }
    return false;
}

static uint16_t g_drawing;                                      // the character being drawn
static uint8_t g_drawing_width;

// ... and which characters are in VDP1's memory, and what our codes stood for: another version's lang/ numbers them another way
void letters_state(State& s) {
    std::vector<uint16_t> chars = g_chars;
    s.vec(chars);
    if (s.loading && chars != g_chars) {
        std::unordered_map<uint16_t, uint16_t> code;
        for (size_t i = 0; i < g_chars.size(); ++i) code[g_chars[i]] = (uint16_t)(0x4000 + i);
        for (Codes& r : rest) for (uint16_t& c : r) if (c >= 0x4000) { auto it = c - 0x4000u < chars.size() ? code.find(chars[c - 0x4000]) : code.end(); c = it == code.end() ? '?' : it->second; }
    }
    s(g_plain), s(g_drawing), s(g_drawing_width);
    struct Kept { uint32_t at; TextGlyph g; };
    std::vector<Kept> kept;
    if (!s.loading) for (uint32_t i = 0; i < 0x80000 / 8; ++i) if (g_text_at[i].ch) kept.push_back({i, g_text_at[i]});
    s.vec(kept);
    if (!s.loading) return;
    std::memset(g_text_at, 0, sizeof g_text_at);
    for (const Kept& k : kept) if (k.at < 0x80000 / 8) g_text_at[k.at] = k.g;
}
uint32_t text_sum(const uint8_t* p) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 128; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}
bool text_hook(SH2Context& c, uint32_t at) {
    switch (at) {
    case 0x06038A16u: {                                         // r8 the code, r3 its 12 rows, r5 how wide it is
        uint32_t code = c.r[8];
        g_drawing = 0;
        if (code >= 0x4000 && code - 0x4000 < g_chars.size()) { c.r[3] = kLangGlyphs + (code - 0x4000) * kRows * 2; g_drawing = g_sf3_lang ? g_chars[code - 0x4000] : 0; }
        else if (g_sf3_lang && code > 0x20 && code < 0x7F) g_drawing = (uint16_t)code;
        g_drawing_width = (uint8_t)c.r[5];
        return true;
    }
    case 0x06038A17u: {                                         // scenario 1: r8 the code, r4 its 13 rows, r2 how wide it is
        uint32_t code = c.r[8];
        g_drawing = 0;
        if (code >= 0x4000 && code - 0x4000 < g_chars.size()) { c.r[4] = kLangGlyphs + (code - 0x4000) * kRows * 2; c.r[2] = 14; g_drawing = g_sf3_lang ? g_chars[code - 0x4000] : 0; }
        else if (g_sf3_lang && code > 0x20 && code < 0x7F) g_drawing = (uint16_t)code;
        g_drawing_width = (uint8_t)c.r[2];
        return true;
    }
    case 0x06039775u:                                           // scenario 1, measuring a line: r3 how wide the character r7 is
        if (c.r[7] >= 0x4000 && c.r[7] - 0x4000 < g_chars.size()) c.r[3] = 14;
        return true;
    case 0x06038AE4u: case 0x06038AE5u: {                                         // r4 where it goes in VDP1's memory, r2 its 16 x 16 dots
        uint32_t v = c.r[4] & 0x7FFFFu;
        uint8_t dots[128];
        if (!sh2_mem_read(c.r[2], dots, 128)) return true;
        bool shadow = false;                                    // the game's colours: 1 the letter, 3 the same a dot lower and to the right, 2 and 4 their softened corners
        for (uint8_t d : dots) shadow |= (d >> 4) == 3 || (d & 15) == 3;
        g_text_at[v / 8] = {g_drawing, g_drawing_width, (uint8_t)((c.r[at & 1 ? 13 : 14] & 1) | (shadow ? 2 : 0)), text_sum(dots)};
        return true;
    }
    }
    return false;
}
