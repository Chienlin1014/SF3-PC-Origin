// SF3-PC-Origin - the newer version from this project's release page. Only the version is asked for, nothing about the player is sent.
// The release is checked against the SHA-256 GitHub gives for it, opened into update/new, and its files change places with the
// present ones, which stay in update/old. If the new program does not come up, everything is put back.
// A release's text can say what an update brings with it, to every version before the one named:
//   <!-- sf3:reconvert 1.5.0 -->   the discs must be converted again      <!-- sf3:quicksaves 1.5.0 -->   quick saves cannot be read any more
#include "update.h"
#include "config.h"
#include "version.h"
#include "ui.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <io.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>
namespace fs = std::filesystem;
std::atomic<int> g_update_state{UPDATE_NONE};
std::atomic<bool> g_update_swapping{false};
Release g_release;
namespace {
const wchar_t* kPage = L"https://github.com/Chienlin1014/SF3-PC-Origin/releases/latest";
const char* kLatest = "https://api.github.com/repos/Chienlin1014/SF3-PC-Origin/releases/latest";
const char* kFiles = "https://github.com/Chienlin1014/SF3-PC-Origin/releases/download/";
const char* kExe = "SF3-PC-Origin.exe";
const uint64_t kMost = 200u << 20;
std::wstring wide(const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
std::string narrow(const std::wstring& w) { std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr); return s; }

// For tests: another place to ask, on this computer alone.
std::string test_place() { const char* s = std::getenv("SF3_UPDATE_URL"); return s && !std::strncmp(s, "http://127.0.0.1:", 17) ? s : ""; }

// ---- the network --------------------------------------------------------------------------------------------------
struct Net { HINTERNET h = nullptr; ~Net() { if (h) WinHttpCloseHandle(h); } };
bool get(const std::string& url, const std::function<bool(const char*, size_t)>& take) {
    const std::wstring u = wide(url);
    URL_COMPONENTS c{sizeof c};
    wchar_t host[256], path[2048];
    c.lpszHostName = host; c.dwHostNameLength = 256; c.lpszUrlPath = path; c.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(u.c_str(), 0, 0, &c)) return false;
    Net s, n, r;                                // closed the other way round
    s.h = WinHttpOpen(L"SF3-PC-Origin", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    if (!s.h) return false;
    WinHttpSetTimeouts(s.h, 8000, 8000, 10000, 20000);
    n.h = WinHttpConnect(s.h, host, c.nPort, 0);
    if (n.h) r.h = WinHttpOpenRequest(n.h, L"GET", path, nullptr, nullptr, nullptr, c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!r.h || !WinHttpSendRequest(r.h, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r.h, nullptr)) return false;
    DWORD code = 0, z = sizeof code;
    if (!WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &z, nullptr) || code != 200) return false;
    std::vector<char> b(65536);
    for (DWORD got;;) {
        if (!WinHttpReadData(r.h, b.data(), (DWORD)b.size(), &got)) return false;
        if (!got) return true;
        if (!take(b.data(), got)) return false;
    }
}

// ---- GitHub's answer ----------------------------------------------------------------------------------------------
struct Json {
    std::string s;                              // a string's text, or a number's or a word's as it stands
    std::vector<std::pair<std::string, Json>> in;
    const Json& operator[](const char* k) const { static const Json none; for (auto& p : in) if (p.first == k) return p.second; return none; }
};
struct Reader {
    const char *p, *e;
    bool ok = true;
    void space() { while (p < e && std::strchr(" \t\r\n", *p)) ++p; }
    bool is(char c) { space(); if (p < e && *p == c) { ++p; return true; } return false; }
    unsigned hex() { unsigned v = 0; for (int i = 0; i < 4; ++i) { if (p >= e || !std::isxdigit((unsigned char)*p)) { ok = false; return 0; } v = v * 16 + (*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10); ++p; } return v; }
    std::string text() {
        std::string o;
        while (p < e && *p != '"') {
            if (*p != '\\') { o += *p++; continue; }
            if (++p >= e) break;
            char c = *p++;
            if (c == 'u') { std::wstring w(1, (wchar_t)hex()); if (w[0] >= 0xD800 && w[0] < 0xDC00 && e - p > 6 && p[0] == '\\' && p[1] == 'u') { p += 2; w += (wchar_t)hex(); } o += narrow(w); }
            else o += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' || c == 'f' ? ' ' : c;
        }
        if (p >= e) ok = false; else ++p;
        return o;
    }
    Json value(int deep = 0) {
        Json j;
        if (deep > 32) { ok = false; return j; }
        if (is('"')) { j.s = text(); return j; }
        const bool object = is('{');
        if (object || is('[')) {
            const char end = object ? '}' : ']';
            if (is(end)) return j;
            do {
                std::string k;
                if (object) { if (!is('"')) { ok = false; break; } k = text(); if (!is(':')) { ok = false; break; } }
                j.in.emplace_back(k, value(deep + 1));
            } while (ok && is(','));
            if (!is(end)) ok = false;
            return j;
        }
        while (p < e && (std::isalnum((unsigned char)*p) || std::strchr("+-.", *p))) j.s += *p++;
        if (j.s.empty()) ok = false;
        return j;
    }
};
std::vector<int> numbers(const std::string& v) {        // 1.10.2; empty: not a version
    int a, b, c, n = 0;
    if (std::sscanf(v.c_str(), "%d.%d.%d%n", &a, &b, &c, &n) != 3 || n != (int)v.size()) return {};
    return {a, b, c};
}
bool for_us(const std::string& body, const char* mark) {
    size_t i = body.find(std::string("<!-- sf3:") + mark + " ");
    int a, b, c;
    return i != std::string::npos && std::sscanf(body.c_str() + body.find(' ', i + 9), "%d.%d.%d", &a, &b, &c) == 3 && numbers(SF3_VERSION) < std::vector<int>{a, b, c};
}
std::wstring notes_of(std::string t) {                  // the part about what is new, as plain text
    t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());
    for (size_t i; (i = t.find("<!--")) != std::string::npos;) { size_t e = t.find("-->", i); t.erase(i, e == std::string::npos ? e : e + 3 - i); }
    const std::string old = reinterpret_cast<const char*>(g_ui ? u8"旧バージョンからの更新" : u8"從舊版更新");
    auto part = [&](const char8_t* w) {                 // its heading says so in one language or the other
        size_t a = t.find("## ");
        while (a != std::string::npos && t.substr(a, t.find('\n', a) - a).find(reinterpret_cast<const char*>(w)) == std::string::npos) a = t.find("\n## ", a + 1) == std::string::npos ? std::string::npos : t.find("\n## ", a + 1) + 1;
        return a;
    };
    size_t a = g_ui ? part(u8"更新内容") : std::string::npos;
    if (a == std::string::npos) a = part(u8"更新內容");
    if (a != std::string::npos) { a = t.find('\n', a); a = a == std::string::npos ? t.size() : a + 1; t = t.substr(a, t.find("\n## ", a) - a); }
    std::string o, l;
    for (size_t i = 0; i <= t.size(); ++i) {
        if (i < t.size() && t[i] != '\n') { l += t[i]; continue; }
        for (const char* x : {"**", "`"}) for (size_t k; (k = l.find(x)) != std::string::npos;) l.erase(k, std::strlen(x));
        size_t k = l.find_first_not_of(' ');
        if (k != std::string::npos && l.compare(k, old.size(), old) != 0) {
            if (l.compare(k, 2, "- ") == 0) l = std::string(k ? reinterpret_cast<const char*>(u8"　　") : "") + reinterpret_cast<const char*>(u8"・") + l.substr(k + 2);
            o += l + "\r\n";
        }
        l.clear();
    }
    return wide(o.substr(0, 20000));
}
int look() {
    std::string t;
    const std::string test = test_place();
    if (!get(test.empty() ? kLatest : test, [&](const char* b, size_t n) { t.append(b, n); return t.size() < (4u << 20); })) return UPDATE_FAILED;
    Reader r{t.data(), t.data() + t.size()};
    const Json j = r.value();
    const std::string tag = j["tag_name"].s, body = j["body"].s;
    if (!r.ok || tag.size() < 2 || tag[0] != 'v' || numbers(tag.substr(1)).empty()) return UPDATE_FAILED;
    Release n;
    n.version = tag.substr(1);
    if (numbers(n.version) <= numbers(SF3_VERSION)) return UPDATE_NEWEST;
    const std::string from = test.empty() ? kFiles : "http://127.0.0.1:";
    for (auto& a : j["assets"].in) {
        const std::string name = a.second["name"].s, url = a.second["browser_download_url"].s, sum = a.second["digest"].s;
        if (name != "SF3-PC-Origin_" + tag + ".zip" || url.rfind(from, 0) != 0 || sum.rfind("sha256:", 0) != 0 || sum.size() != 71) continue;
        n.url = url; n.sha256 = sum.substr(7); n.size = std::strtoull(a.second["size"].s.c_str(), nullptr, 10);
    }
    if (n.url.empty() || !n.size || n.size > kMost) return UPDATE_FAILED;
    n.notes = notes_of(body); n.reconvert = for_us(body, "reconvert"); n.quicksaves = for_us(body, "quicksaves");
    g_release = n;
    return UPDATE_NEW;
}

// ---- changing the files --------------------------------------------------------------------------------------------
struct Sha {
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
    Sha() { if (!BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0); }
    ~Sha() { if (h) BCryptDestroyHash(h); if (a) BCryptCloseAlgorithmProvider(a, 0); }
    void add(const char* p, size_t n) { if (h) BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0); }
    std::string end() { UCHAR d[32]; std::string s; if (!h || BCryptFinishHash(h, d, 32, 0)) return ""; char t[3]; for (UCHAR c : d) { std::snprintf(t, 3, "%02x", c); s += t; } return s; }
};
fs::path here() { return fs::path(wide(exe_dir())); }
std::wstring me() { wchar_t p[4096]; GetModuleFileNameW(nullptr, p, 4096); return p; }
bool move(const fs::path& a, const fs::path& b) {       // a virus scanner may hold a new file for a moment
    std::error_code ec;
    fs::create_directories(b.parent_path(), ec);
    for (int i = 0; i < 20; ++i) { if (MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true; Sleep(100); }
    return false;
}
bool same(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec) return false;
    std::ifstream f(a, std::ios::binary), g(b, std::ios::binary);
    std::vector<char> x(1 << 16), y(1 << 16);
    while (f && g) { f.read(x.data(), x.size()); g.read(y.data(), y.size()); if (f.gcount() != g.gcount() || std::memcmp(x.data(), y.data(), (size_t)f.gcount())) return false; if (!f.gcount()) return true; }
    return f.eof() && g.eof();
}
// update/swapping: which files are changing places. It is there from before the first one moves until the new program is up.
struct Step { bool had; fs::path name; };
bool read_steps(std::string& version, std::vector<Step>& steps) {
    std::ifstream f(here() / "update" / "swapping", std::ios::binary);
    std::string l;
    if (!std::getline(f, version)) return false;
    while (std::getline(f, l)) if (l.size() > 2) steps.push_back({l[0] == 'R', fs::path(wide(l.substr(2)))});
    return true;
}
bool take_back(const std::vector<Step>& steps) {
    const fs::path d = here(), u = d / "update";
    std::error_code ec;
    bool all = true;
    for (size_t i = steps.size(); i--;) {
        const Step& s = steps[i];
        if (s.had) { if (fs::exists(u / "old" / s.name, ec)) all &= move(u / "old" / s.name, d / s.name); }
        else if (!fs::exists(u / "new" / s.name, ec)) fs::remove(d / s.name, ec);
    }
    if (all) fs::remove(u / "swapping", ec);
    return all;
}
bool start_new(HANDLE event, const std::wstring& name) {
    SetEnvironmentVariableW(L"SF3_UPDATED", name.c_str());
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    const std::wstring exe = me();
    std::wstring c = L"\"" + exe + L"\"";
    const BOOL ok = CreateProcessW(exe.c_str(), c.data(), nullptr, nullptr, FALSE, 0, nullptr, here().c_str(), &si, &pi);
    SetEnvironmentVariableW(L"SF3_UPDATED", nullptr);
    if (!ok) return false;
    AllowSetForegroundWindow(pi.dwProcessId);
    HANDLE w[2] = {event, pi.hProcess};
    const bool up = WaitForMultipleObjects(2, w, FALSE, 30000) == WAIT_OBJECT_0;
    if (!up) { TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, 5000); }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return up;
}
const wchar_t* kMutex = L"SF3-PC-OriginUpdating";
}

bool update_worth_saying() { return g_update_state == UPDATE_NEW && g_release.version != g_conf.update_skip; }
void update_look(HWND tell, UINT message) {
    if (g_update_state == UPDATE_LOOKING) return;
    g_update_state = UPDATE_LOOKING;
    std::thread([=] { g_update_state = look(); PostMessageW(tell, message, 0, 0); }).detach();
}
void update_page() { ShellExecuteW(nullptr, L"open", kPage, nullptr, nullptr, SW_SHOWNORMAL); }

bool update_do(const UpdateWork& work, std::wstring& error) {
    const Release r = g_release;
    const fs::path d = here(), u = d / "update", zip = u / "release.zip";
    std::error_code ec;
    struct Lock { HANDLE h = CreateMutexW(nullptr, TRUE, kMutex); bool ours = GetLastError() != ERROR_ALREADY_EXISTS; ~Lock() { if (h) CloseHandle(h); } } lock;
    if (!lock.ours) { error = T(L"另一個視窗正在更新"); return false; }
    if (FindWindowW(L"SF3-PC-Origin", nullptr)) { error = T(L"請先關閉正在進行的遊戲，再更新"); return false; }
    if (fs::exists(u / "swapping", ec)) { error = T(L"上次的更新沒有還原完成，請重新解壓縮完整的檔案（保留 saves 資料夾與 settings.ini）"); return false; }
    struct Tidy { fs::path u; ~Tidy() { std::error_code ec; fs::remove(u / "release.zip", ec); if (!fs::exists(u / "swapping", ec)) fs::remove_all(u / "new", ec); } } tidy{u};
    fs::remove_all(u / "new", ec);
    fs::create_directories(u / "new", ec);
    if (const auto room = fs::space(d, ec); !ec && room.available < r.size + (100u << 20)) { error = T(L"硬碟空間不足，更新約需要 100 MB"); return false; }

    work.say(0, (T(L"正在下載 v") + wide(r.version) + L" …").c_str());
    FILE* f = _wfopen(zip.c_str(), L"wb");
    if (!f) { error = T(L"無法在程式資料夾裡建立檔案，請把整個資料夾放在可以寫入的位置"); return false; }
    Sha sha;
    uint64_t got = 0;
    bool written = true;
    const bool ok = get(r.url, [&](const char* p, size_t n) {
        if (work.cancelled() || got + n > r.size) return false;
        written = std::fwrite(p, 1, n, f) == n;
        sha.add(p, n); got += n;
        work.say((int)(got * 80 / r.size), nullptr);
        return written;
    });
    written = !std::fclose(f) && written;
    if (work.cancelled()) return false;
    if (!written) { error = T(L"寫入檔案失敗，請確認硬碟空間"); return false; }
    if (!ok || got != r.size) { error = T(L"下載沒有完成，請確認網路後再試一次"); return false; }
    if (_stricmp(sha.end().c_str(), r.sha256.c_str())) { error = T(L"下載的檔案與發布的不一致，沒有更新"); return false; }

    work.say(80, T(L"正在解開更新檔…"));
    const std::string root = exe_dir();
    if (!work.python("\"" + root + "converter/update.py\" \"" + root + "update/release.zip\" \"" + root + "update/new\"", error)) return false;
    if (work.cancelled()) return false;

    // What differs, the program itself last: until then the old one can still start and put things right.
    const fs::path mine = fs::path(me()).filename();
    std::vector<std::pair<fs::path, Step>> all;         // the name in update/new, and here
    for (auto& e : fs::recursive_directory_iterator(u / "new", ec)) {
        if (!e.is_regular_file()) continue;
        const fs::path n = fs::relative(e.path(), u / "new", ec), to = n == fs::path(kExe) ? mine : n;
        const bool had = fs::exists(d / to, ec);
        if (had && same(e.path(), d / to)) continue;
        all.push_back({n, {had, to}});
    }
    if (ec) { error = T(L"無法讀取解開的更新檔"); return false; }
    auto exe = std::find_if(all.begin(), all.end(), [](auto& x) { return x.first == fs::path(kExe); });
    if (exe == all.end()) { error = T(L"更新檔裡沒有新的程式"); return false; }
    std::rotate(exe, exe + 1, all.end());
    if (mine != fs::path(kExe)) { if (!move(u / "new" / kExe, u / "new" / mine)) { error = T(L"無法更換檔案，沒有更新"); return false; } all.back().first = mine; }     // the player's own name for it
    std::vector<Step> steps;
    std::string text = r.version + "\n";
    for (auto& x : all) { steps.push_back(x.second); text += (x.second.had ? "R " : "N ") + narrow(x.second.name.wstring()) + "\n"; }
    fs::remove_all(u / "old", ec);
    if (fs::exists(u / "old", ec)) { error = T(L"無法清除上次更新留下的舊檔，請確認 update 資料夾裡的檔案沒有被開啟"); return false; }   // or they would be put back as the present ones
    f = _wfopen((u / "swapping.new").c_str(), L"wb");
    bool put = f && std::fwrite(text.data(), 1, text.size(), f) == text.size() && !std::fflush(f) && !_commit(_fileno(f));
    if (f) put = !std::fclose(f) && put;
    if (!put || !move(u / "swapping.new", u / "swapping")) { error = T(L"寫入檔案失敗，請確認硬碟空間"); return false; }

    g_update_swapping = true;
    work.say(98, T(L"正在更換檔案…"));
    bool in = true;
    const char* stop = test_place().empty() ? nullptr : std::getenv("SF3_UPDATE_STOP");     // for tests: cut off after so many files
    int left = stop ? std::atoi(stop) : -1;
    for (auto& x : all) {
        if (left-- == 0) TerminateProcess(GetCurrentProcess(), 9);
        if (!(in = (!x.second.had || move(d / x.second.name, u / "old" / x.second.name)) && move(u / "new" / x.first, d / x.second.name))) break;
    }
    if (!in) error = T(L"無法更換檔案");
    else {
        work.say(99, T(L"正在啟動新版…"));
        const std::wstring name = L"SF3-PC-OriginUpdated" + std::to_wstring(GetCurrentProcessId());
        HANDLE event = CreateEventW(nullptr, TRUE, FALSE, name.c_str());
        in = event && start_new(event, name);
        if (event) CloseHandle(event);
        if (in) { fs::remove(u / "swapping", ec); g_update_swapping = false; return true; }
        error = T(L"新版無法啟動");
    }
    error += take_back(steps) ? T(L"，已還原成原本的版本") : T(L"，而且沒有完全還原。請重新解壓縮完整的檔案（保留 saves 資料夾與 settings.ini）");
    g_update_swapping = false;
    return false;
}

static std::wstring g_event;
std::wstring update_begin() {
    if (const wchar_t* e = _wgetenv(L"SF3_UPDATED")) { g_event = e; SetEnvironmentVariableW(L"SF3_UPDATED", nullptr); _wputenv(L"SF3_UPDATED="); return T(L"已更新到 v") + wide(SF3_VERSION); }
    if (HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, kMutex)) { CloseHandle(h); return L""; }     // another one is at it
    std::string version;
    std::vector<Step> steps;
    if (!read_steps(version, steps)) return L"";
    std::error_code ec;
    if (version == SF3_VERSION) { fs::remove(here() / "update" / "swapping", ec); return T(L"已更新到 v") + wide(SF3_VERSION); }    // the program moves last: all is in place
    return take_back(steps) ? T(L"上次的更新中斷了，已還原成原本的版本") : T(L"上次的更新中斷了，而且沒有完全還原，請重新解壓縮完整的檔案（保留 saves 資料夾與 settings.ini）");
}
void update_started() {
    if (g_event.empty()) return;
    if (HANDLE h = OpenEventW(EVENT_MODIFY_STATE, FALSE, g_event.c_str())) { SetEvent(h); CloseHandle(h); }
    g_event.clear();
}

// ---- the window ---------------------------------------------------------------------------------------------------
namespace {
HWND g_w;
HFONT g_f, g_b;
UINT g_go, g_heard;
int g_d = 96;
enum { U_HEAD = 101, U_NOTES, U_AUTO, U_DO, U_SKIP, U_PAGE };
int S(int v) { return MulDiv(v, g_d, 96); }
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_COMMAND:
        if (HIWORD(a) != BN_CLICKED) return 0;
        switch (LOWORD(a)) {
        case U_AUTO: g_conf.update_check = IsDlgButtonChecked(w, U_AUTO) == BST_CHECKED; config_save(); break;
        case U_DO:
            if (g_update_state == UPDATE_NEW) { HWND o = GetWindow(w, GW_OWNER); SendMessageW(w, WM_CLOSE, 0, 0); PostMessageW(o, WM_COMMAND, g_go, 0); }
            else { update_look(GetWindow(w, GW_OWNER), g_heard); update_window_fill(); }
            break;
        case U_SKIP: g_conf.update_skip = g_release.version; config_save(); SendMessageW(w, WM_CLOSE, 0, 0); break;
        case U_PAGE: update_page(); break;
        case IDCANCEL: SendMessageW(w, WM_CLOSE, 0, 0); break;
        }
        return 0;
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)a, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_CLOSE: {
        HWND o = GetWindow(w, GW_OWNER);
        EnableWindow(o, TRUE); SetForegroundWindow(o);
        DestroyWindow(w); g_w = nullptr;
        PostMessageW(o, g_heard, 0, 0);         // what it says may have changed
        return 0;
    }
    }
    return DefWindowProcW(w, m, a, b);
}
}
HWND update_window() { return g_w; }
void update_window_fill() {
    if (!g_w) return;
    const int s = g_update_state;
    const std::wstring now = T(L"目前的版本是 v") + wide(SF3_VERSION);
    std::wstring head = s == UPDATE_LOOKING ? T(L"正在檢查…") : s == UPDATE_NEWEST ? T(L"已經是最新版") : s == UPDATE_NEW ? T(L"有新版 v") + wide(g_release.version) : s == UPDATE_FAILED ? T(L"無法取得版本資訊") : T(L"尚未檢查");
    std::wstring t;
    if (s == UPDATE_NEW) {
        if (g_release.reconvert) t += T(L"【注意】更新後需要把每一片光碟重新轉換一次，映像檔請先準備好。\r\n");
        if (g_release.quicksaves) t += T(L"【注意】更新後無法再讀取現在的即時存檔（F1），請先在遊戲裡正常存檔。\r\n");
        if (!t.empty()) t += L"\r\n";
        t += g_release.notes + L"\r\n" + now + T(L"。下載約 ") + std::to_wstring((g_release.size + (1 << 20) - 1) >> 20) + T(L" MB，存檔、設定與轉換好的遊戲都會保留。");
    } else t = now + (s == UPDATE_FAILED ? T(L"。\r\n請確認網路後再檢查一次，或開啟發布頁查看。") : L"。");
    SetDlgItemTextW(g_w, U_HEAD, head.c_str()); SetDlgItemTextW(g_w, U_NOTES, t.c_str());
    SetDlgItemTextW(g_w, U_DO, s == UPDATE_NEW ? T(L"立即更新") : T(L"再檢查一次"));
    EnableWindow(GetDlgItem(g_w, U_DO), s != UPDATE_LOOKING);
    ShowWindow(GetDlgItem(g_w, U_SKIP), s == UPDATE_NEW ? SW_SHOW : SW_HIDE);
    SetDlgItemTextW(g_w, IDCANCEL, s == UPDATE_NEW ? T(L"稍後") : T(L"關閉"));
    InvalidateRect(g_w, nullptr, TRUE);
}
void update_window_open(HWND owner, UINT go, UINT heard) {
    if (g_w) { SetForegroundWindow(g_w); return; }
    g_go = go; g_heard = heard;
    HINSTANCE in = GetModuleHandleW(nullptr);
    static bool once;
    if (!once) {
        once = true;
        WNDCLASSW c{};
        c.lpfnWndProc = proc; c.hInstance = in; c.lpszClassName = L"SF3-PC-OriginUpdate"; c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        c.hIcon = LoadIconW(in, MAKEINTRESOURCEW(1)); c.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        RegisterClassW(&c);
    }
    g_d = (int)GetDpiForWindow(owner);
    {
        if (g_f) { DeleteObject(g_f); DeleteObject(g_b); }
        auto font = [](int size, int weight) { return CreateFontW(-S(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, ui_font()); };
        g_f = font(14, 400); g_b = font(20, 700);
    }
    const int W = 580, H = 400;
    RECT r{0, 0, S(W), S(H)}, o;
    const DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&r, st, FALSE, 0, g_d);
    GetWindowRect(owner, &o);
    const int ww = r.right - r.left, wh = r.bottom - r.top;
    g_w = CreateWindowW(L"SF3-PC-OriginUpdate", T(L"更新"), st, (o.left + o.right - ww) / 2, (o.top + o.bottom - wh) / 2, ww, wh, owner, nullptr, in, nullptr);
    auto make = [&](const wchar_t* cls, const wchar_t* s, DWORD style, int id, int x, int y, int w, int h, HFONT f, DWORD ex = 0) {
        HWND c = CreateWindowExW(ex, cls, s, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), g_w, (HMENU)(INT_PTR)id, in, nullptr);
        SendMessageW(c, WM_SETFONT, (WPARAM)f, FALSE);
        return c;
    };
    make(L"STATIC", L"", 0, U_HEAD, 20, 16, W - 40, 30, g_b);
    make(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_TABSTOP, U_NOTES, 20, 54, W - 40, 248, g_f, WS_EX_CLIENTEDGE);
    make(L"BUTTON", T(L"開啟程式時自動檢查新版（只查版本，不傳送任何個人資料）"), BS_AUTOCHECKBOX | WS_TABSTOP, U_AUTO, 20, 312, W - 40, 24, g_f);
    make(L"BUTTON", T(L"開啟發布頁"), WS_TABSTOP, U_PAGE, 20, 352, 110, 32, g_f);
    make(L"BUTTON", T(L"這版不再提醒"), WS_TABSTOP, U_SKIP, W - 372, 352, 126, 32, g_f);
    make(L"BUTTON", T(L"稍後"), WS_TABSTOP, IDCANCEL, W - 238, 352, 100, 32, g_f);
    make(L"BUTTON", T(L"立即更新"), WS_TABSTOP | BS_DEFPUSHBUTTON, U_DO, W - 130, 352, 110, 32, g_f);
    CheckDlgButton(g_w, U_AUTO, g_conf.update_check ? BST_CHECKED : BST_UNCHECKED);
    update_window_fill();
    EnableWindow(owner, FALSE);
    ShowWindow(g_w, SW_SHOW);
    SetFocus(GetDlgItem(g_w, U_DO));
}
