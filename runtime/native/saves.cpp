#include "saves.h"
#include "ui.h"
#include "save_names.inc"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

namespace {
const size_t kSize[4] = {0, 12904, 16248, 24344}, kUnits[4] = {0, 9208, 9208, 13784};
const int kPeople[4] = {0, 21, 40, 60}, kHero[4] = {0, 0, 20, 7}, kUnitSize = 176, kNameSize = 12;      // the units go on to the end of the save
const char* const kFile[4] = {"", "SFORCE31", "SFORCE32", "SFORCE33"};

uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint32_t le32(const uint8_t* p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
void put_be(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (24 - 8 * i)); }
void add_le(Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(v >> (8 * i))); }
std::string trimmed(const uint8_t* p, size_t n) { return std::string((const char*)p, strnlen((const char*)p, n)); }
std::string padded(std::string s, size_t n, char c) { s.resize(n, c); return s; }

Bytes whole(const fs::path& p, bool* ok = nullptr) {
    std::ifstream f(p, std::ios::binary);
    if (ok) *ok = f.good();
    return {std::istreambuf_iterator<char>(f), {}};
}
// Written beside the file, read back, then put in its place, so that nothing can be left half written.
bool replace(const fs::path& p, const Bytes& b) {
    std::error_code ec;
    fs::path tmp = p; tmp += ".new";
    { std::ofstream f(tmp, std::ios::binary); f.write((const char*)b.data(), (std::streamsize)b.size()); if (!f.flush()) { f.close(); fs::remove(tmp, ec); return false; } }
    if (whole(tmp) != b) { fs::remove(tmp, ec); return false; }
    fs::rename(tmp, p, ec);
    if (ec) { std::error_code e2; fs::remove(tmp, e2); }
    return !ec;
}
std::string file_name(int scenario, int n) { char s[16]; std::snprintf(s, sizeof s, "%s_%02d", kFile[scenario], n); return s; }
std::string free_name(int scenario, std::set<std::string>& taken) {
    for (int n = 1; n < 100; ++n) if (taken.insert(file_name(scenario, n)).second) return file_name(scenario, n);
    return "";
}

// ---- dates --------------------------------------------------------------------------------------------------------
int days_in(int y, int m) { static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; return m == 2 && y % 4 == 0 && (y % 100 || y % 400 == 0) ? 29 : d[m - 1]; }
int year_days(int y) { return days_in(y, 2) + 337; }
uint32_t from_ssf(uint32_t v) {             // SSF's: year, month, day, hour and minute, a field of bits each
    int y = 1980 + (int)(v >> 23), m = v >> 19 & 15, d = v >> 14 & 31, h = v >> 9 & 31, n = v >> 3 & 63;
    if (!v || m < 1 || m > 12 || d < 1 || d > days_in(y, m) || h > 23 || n > 59) return 0;
    uint32_t days = d - 1;
    for (int k = 1; k < m; ++k) days += days_in(y, k);
    for (int k = 1980; k < y; ++k) days += year_days(k);
    return (days * 24 + h) * 60 + n;
}

// ---- the kinds of file ----------------------------------------------------------------------------------------------
bool game_data(const uint8_t* p, size_t n) { return std::count(kSize + 1, kSize + 4, n) && be32(p) == n - 8; }

std::vector<Save> read_own(const Bytes& b) {
    std::vector<Save> out;
    for (size_t i = 0; i < b.size();) {
        if (b.size() - i < 32) return {};
        const size_t n = le32(&b[i + 28]);
        if (n > b.size() - i - 32 || !b[i]) return {};
        out.push_back({trimmed(&b[i], 12), std::string((const char*)&b[i + 12], 10), b[i + 23], le32(&b[i + 24]), Bytes(b.begin() + i + 32, b.begin() + i + 32 + n), {}});
        i += 32 + n;
    }
    return out;
}
Bytes write_own(const std::vector<Save>& v) {
    Bytes b;
    for (auto& s : v) {
        std::string h = padded(s.name, 12, 0) + padded(s.comment, 10, ' ') + '\0' + (char)s.language;
        b.insert(b.end(), h.begin(), h.end());
        add_le(b, s.date); add_le(b, (uint32_t)s.data.size());
        b.insert(b.end(), s.data.begin(), s.data.end());
    }
    return b;
}

// A Saturn's backup memory: blocks, of which the first says "BackUpRam Format" over and over and the second is empty.  A save's first
// block has bit 7 set; after what describes it comes the list of its other blocks, up to a 0, and then the data, both going on from
// block to block.  The first four bytes of a block are not used for either.
struct Image {
    Bytes b;                                // the memory alone; in the file it is on every other byte perhaps
    size_t block = 0, blocks = 0;
    bool open(const Bytes& f) {
        static const char kMark[] = "BackUpRam Format";
        for (size_t step = 1; step <= 2; ++step) {
            b.clear();
            for (size_t i = step - 1; i < f.size(); i += step) b.push_back(f[i]);
            for (block = 0; block + 16 <= b.size() && !std::memcmp(&b[block], kMark, 16);) block += 16;
            if (block >= 64 && !(block & (block - 1))) { blocks = std::min<size_t>(b.size() / block, 0x10000); return blocks > 2; }
        }
        return false;
    }
    bool start(size_t i) const { return b[i * block] & 0x80; }
    // The blocks of the save that starts at i, itself first; empty: the list is damaged.  data: where the data begins, in block and byte.
    std::vector<size_t> list(size_t i, size_t* in = nullptr, size_t* byte = nullptr) const {
        std::vector<size_t> v{i};
        size_t k = 0, p = 34;
        auto next = [&]() -> int { if (p == block) { if (++k >= v.size()) return -1; p = 4; } return b[v[k] * block + p++]; };
        for (;;) {
            int h = next(), l = next();
            if (h < 0 || l < 0) return {};
            const size_t n = (size_t)h << 8 | l;
            if (!n) break;
            if (n < 2 || n >= blocks || v.size() >= blocks) return {};
            v.push_back(n);
        }
        if (in) *in = k;
        if (byte) *byte = p;
        return v;
    }
    std::vector<Save> read() const {
        std::vector<Save> out;
        for (size_t i = 2; i < blocks; ++i) {
            if (!start(i)) continue;
            const uint8_t* h = &b[i * block];
            Save s{trimmed(h + 4, 11), std::string((const char*)h + 16, 10), h[15], be32(h + 26), {}, {}};
            size_t n = be32(h + 30), k = 0, p = 0;
            auto v = list(i, &k, &p);
            if (v.empty() || n > blocks * block) continue;
            while (s.data.size() < n) {
                if (p == block) { if (++k >= v.size()) break; p = 4; }
                s.data.push_back(b[v[k] * block + p++]);
            }
            if (s.data.size() == n) out.push_back(std::move(s));
        }
        return out;
    }
};

std::vector<Save> read_file(const fs::path& p) {
    std::error_code ec;
    const auto size = fs::file_size(p, ec);
    if (ec || size < 64 || size > 0x2000000) return {};
    Bytes b = whole(p);
    std::vector<Save> out;
    Image m;
    if (b.size() > 16 && game_data(&b[16], b.size() - 16))                                      // SSF's: a file for each
        out.push_back({"", std::string((const char*)b.data(), 10), b[11], from_ssf(le32(&b[12])), Bytes(b.begin() + 16, b.end()), {}});
    else if (game_data(b.data(), b.size())) out.push_back({"", std::string(10, ' '), 0, 0, b, {}});     // or the data alone
    else if (m.open(b)) out = m.read();
    else out = read_own(b);
    out.erase(std::remove_if(out.begin(), out.end(), [](auto& s) { return !save_scenario(s); }), out.end());
    for (auto& s : out) {
        s.from = p;
        if (s.name.empty()) { s.name = p.stem().string().substr(0, 11); if (s.name.rfind("SFORCE3", 0)) s.name = file_name(save_scenario(s), 1); }
    }
    return out;
}

// ---- names --------------------------------------------------------------------------------------------------------
std::string bytes(const char* hex) { std::string s; for (; *hex; hex += 2) { auto v = [](char c) { return c > '9' ? c - 'A' + 10 : c - '0'; }; s += (char)(v(hex[0]) << 4 | v(hex[1])); } return s; }
std::string unit_name(const Save& s, int i) { return trimmed(&s.data[kUnits[save_scenario(s)] + i * kUnitSize], kNameSize); }
bool plain(const std::string& n) {          // digits and Latin letters have the same numbers in every version that has them
    return !n.empty() && std::all_of(n.begin(), n.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); });
}
}

int save_scenario(const Save& s) { for (int i = 1; i <= 3; ++i) if (s.data.size() == kSize[i] && be32(s.data.data()) == kSize[i] - 8) return i; return 0; }
static uint32_t sum(const Save& s) { uint32_t n = 0; for (size_t i = 8; i < s.data.size(); ++i) n += s.data[i]; return n; }
bool save_whole(const Save& s) { return save_scenario(s) && be32(&s.data[4]) == sum(s); }
int save_level(const Save& s) { const int n = save_scenario(s); return n ? s.data[kUnits[n] + kHero[n] * kUnitSize + 19] : 0; }
uint32_t save_gold(const Save& s) { return be32(&s.data[24]); }
uint32_t save_seconds(const Save& s) { return be32(&s.data[16]) / 60; }

Letters save_letters(const Save& s) {
    const int n = save_scenario(s);
    int all = 0, same[3] = {};
    for (int i = 0; i < kPeople[n]; ++i) {
        std::string x = unit_name(s, i);
        if (x.empty()) continue;
        ++all;
        for (int k = 0; k < 3; ++k) same[k] += x == bytes(kNames[n - 1][k][i]);
    }
    const int k = (int)(std::max_element(same, same + 3) - same);
    return same[k] * 2 > all ? (Letters)k : L_UNKNOWN;
}
int save_usual_names(Save& s) {
    const int n = save_scenario(s);
    const Letters is = save_letters(s);
    if (n && s.comment.find_first_not_of(' ') == std::string::npos) s.comment = padded(unit_name(s, kHero[n]), 10, ' ');      // it came without
    if (!n || is == L_JAPANESE) return 0;
    int lost = 0;
    for (int i = 0; i < kPeople[n]; ++i) {
        const std::string x = unit_name(s, i), usual = bytes(kNames[n - 1][L_JAPANESE][i]);
        if (x.empty() || usual.empty()) continue;
        const bool own = is == L_UNKNOWN || x != bytes(kNames[n - 1][is][i]);
        const std::string y = own && is != L_UNKNOWN && plain(x) ? x : usual;
        if (own && y != x) ++lost;
        std::memcpy(&s.data[kUnits[n] + i * kUnitSize], padded(y, kNameSize, 0).data(), kNameSize);
        if (i == kHero[n]) s.comment = padded(y, 10, ' ');
    }
    put_be(&s.data[4], sum(s));
    return lost;
}

std::vector<Save> saves_read(const fs::path& p) {
    std::error_code ec;
    if (!fs::is_directory(p, ec)) return read_file(p);
    std::vector<fs::path> files;
    int seen = 0;
    for (fs::recursive_directory_iterator it(p, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end && ++seen < 20000; it.increment(ec)) {
        std::error_code e2;
        if (it->is_directory(e2)) { if (it.depth() >= 3) it.disable_recursion_pending(); continue; }
        std::wstring x = it->path().extension().wstring();
        for (auto& c : x) c = (wchar_t)towlower(c);
        const auto size = it->file_size(e2);
        if (x == L".bin" && (std::count(kSize + 1, kSize + 4, size - 16) || std::count(kSize + 1, kSize + 4, size) || size == 0x8000 || size == 0x10000)) files.push_back(it->path());
    }
    std::sort(files.begin(), files.end());
    std::vector<Save> out;
    for (auto& f : files) for (auto& s : read_file(f)) out.push_back(s);
    return out;
}

// ---- writing ------------------------------------------------------------------------------------------------------
std::wstring saves_to_own(const fs::path& bup, bool cartridge, std::vector<Save>& saves) {
    const fs::path cart = bup.parent_path() / (bup.stem().wstring() + L"-cart" + bup.extension().wstring()), to = cartridge ? cart : bup;
    std::error_code ec;
    std::set<std::string> taken;                    // in both, so that one can be copied to the other later
    std::vector<Save> have;
    for (auto& p : {bup, cart}) {
        if (!fs::exists(p, ec)) continue;
        bool ok;
        Bytes b = whole(p, &ok);
        auto v = read_own(b);
        if (!ok || (v.empty() && !b.empty())) return T(L"無法讀取目前的存檔：") + p.wstring();
        for (auto& s : v) taken.insert(s.name);
        if (p == to) have = v;
    }
    // the room there is, as the machine counts it (third_party/saturn-recomp, bios.cpp)
    const size_t size = cartridge ? 0x80000 : 0x20000, block = cartridge ? 512 : 64;
    for (auto& s : saves) { s.name = free_name(save_scenario(s), taken); if (s.name.empty()) return T(L"這一部的存檔編號已經用完"); have.push_back(s); }
    size_t used = 0;
    for (auto& s : have) used += (s.data.size() + 34 + block - 1) / block + 1;
    if (used > size / block - 2) return cartridge ? T(L"記憶卡匣的空間不足，請少選幾筆") : T(L"主機記憶體的空間不足，請少選幾筆，或改存到記憶卡匣");
    std::sort(have.begin(), have.end(), [](auto& a, auto& b) { return a.name < b.name; });
    fs::create_directories(to.parent_path(), ec);
    return replace(to, write_own(have)) ? L"" : T(L"無法寫入存檔：") + to.wstring();
}
