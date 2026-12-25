#include "input.h"
#include "host.h"
#include <windows.h>
#include <xinput.h>
#include <atomic>
#include <cstring>
#include <mutex>

static std::atomic<bool> g_key[256];
static std::atomic<ULONGLONG> g_hit[256];   // when it went down, until the game has asked
static std::mutex g_pad_lock;               // the game's and the window's threads both ask
static ULONGLONG g_retry[XUSER_MAX_COUNT];
static bool g_there[XUSER_MAX_COUNT];

uint32_t pad_bits(const XINPUT_GAMEPAD& g, int deadzone) {
    uint32_t b = g.wButtons;                // PadCode's first 16 are in XInput's order
    if (g.bLeftTrigger > 60) b |= 1u << PAD_LT;
    if (g.bRightTrigger > 60) b |= 1u << PAD_RT;
    return b | (uint32_t)(stick_codes(g.sThumbLX / 32767.f, g.sThumbLY / 32767.f, deadzone, PAD_LS_UP) | stick_codes(g.sThumbRX / 32767.f, g.sThumbRY / 32767.f, deadzone, PAD_RS_UP));
}

std::vector<PadNow> input_pads() {
    std::vector<PadNow> v;
    if (pads_xinput()) {
        std::lock_guard<std::mutex> l(g_pad_lock);
        ULONGLONG now = GetTickCount64();
        for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
            if (!g_there[i] && now < g_retry[i]) continue;      // asking an empty slot is slow: once in two seconds
            XINPUT_STATE s{};
            g_there[i] = XInputGetState(i, &s) == ERROR_SUCCESS;
            if (!g_there[i]) { g_retry[i] = now + 2000; continue; }
            const auto& g = s.Gamepad;
            v.push_back({&g_conf.xbox, pad_bits(g, g_conf.deadzone), {g.sThumbLX / 32767.f, g.sThumbLY / 32767.f, g.sThumbRX / 32767.f, g.sThumbRY / 32767.f}, true});
        }
    }
    pads_now(v);
    return v;
}
void input_look() { pads_look(); }

void input_key(int vk, bool down) { if (vk > 0 && vk < 256 && !g_key[vk].exchange(down) && down) g_hit[vk] = GetTickCount64(); }
void input_clear() { for (auto& k : g_key) k = false; for (auto& k : g_hit) k = 0; }

uint32_t actions_of(const int (&bind)[ACT_COUNT][kBinds], uint64_t bits) {
    uint32_t a = 0;
    for (int i = 0; i < ACT_COUNT; ++i) for (int c : bind[i]) if (c >= 0 && (bits >> c & 1)) a |= 1u << i;
    return a;
}
uint32_t actions_of_keys(const bool* keys) {
    uint32_t a = 0;
    for (int i = 0; i < ACT_COUNT; ++i) for (int k : g_conf.key[i]) if (k > 0 && k < 256 && keys[k]) a |= 1u << i;
    return a;
}
uint32_t input_actions(const std::vector<PadNow>& pads, bool hits) {
    bool keys[256];
    const ULONGLONG old = GetTickCount64() - 100;       // from before the game was loading something: no longer meant
    for (int i = 0; i < 256; ++i) keys[i] = g_key[i] || (hits && g_hit[i] > old);
    uint32_t a = actions_of_keys(keys);
    for (const PadNow& p : pads) a |= actions_of(p.conf->bind, p.bits);
    return a;
}
void input_taken() { for (auto& k : g_hit) k = 0; }

uint16_t saturn_buttons(uint32_t a) {
    static const uint16_t bit[ACT_START + 1] = {B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_C, B_X, B_Y, B_Z, B_L, B_R, B_START};
    uint16_t v = 0;
    for (int i = 0; i <= ACT_START; ++i) if (a >> i & 1) v |= bit[i];
    if ((v & (B_UP | B_DOWN)) == (B_UP | B_DOWN)) v &= ~(B_UP | B_DOWN);            // a real pad cannot press both
    if ((v & (B_LEFT | B_RIGHT)) == (B_LEFT | B_RIGHT)) v &= ~(B_LEFT | B_RIGHT);
    return v;
}

// ---- the menu's keys, and asking for an input ------------------------------------------------------------------
int nav_code(const PadConf& c, int nav) {
    static const int known[N_COUNT] = {PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_A, PAD_B, PAD_X, PAD_LB, PAD_RB};
    if (c.type != PT_OTHER) return known[nav];
    if (nav <= N_RIGHT) return HID_HAT + nav;
    static const int act[] = {ACT_C, ACT_B, ACT_A, ACT_L, ACT_R};
    const int* b = c.bind[act[nav - N_OK]];
    if (b[0] >= 0 || b[1] >= 0) return b[0] >= 0 ? b[0] : b[1];
    if (nav > N_BACK) return -1;
    auto used = [&](int k) { for (int a : {ACT_A, ACT_B, ACT_C}) if (c.bind[a][0] == k || c.bind[a][1] == k) return true; return nav == N_BACK && k == nav_code(c, N_OK); };
    for (int k = 0; k < 32; ++k) if (!used(k)) return k;    // C or B taken away: the first button that is free
    return -1;
}
uint32_t pad_nav(const PadConf& c, uint64_t bits) {
    uint32_t n = 0;
    for (int i = 0; i < N_COUNT; ++i) if (const int k = nav_code(c, i); k >= 0 && bits >> k & 1) n |= 1u << i;
    if (c.type != PT_OTHER) return n | (uint32_t)(bits >> PAD_LS_UP & 15);
    for (int d = 0; d < 4; ++d) for (int b : c.bind[ACT_UP + d]) if (b >= 0 && bits >> b & 1) n |= 1u << d;
    // the X and Y axes, unless the player has given them something else to do
    static const int axis[4] = {2, 3, 0, 1};
    bool other = false;
    for (int a = ACT_A; a < ACT_COUNT; ++a) for (int b : c.bind[a]) other |= b >= HID_AXIS && b < HID_AXIS + 4;
    if (!other) for (int d = 0; d < 4; ++d) if (bits >> (HID_AXIS + axis[d]) & 1) n |= 1u << d;
    if (n >> N_OK & 1) n &= ~(1u << N_BACK);
    return n;
}

int Catch::feed(uint64_t bits, uint64_t now) {
    held &= bits;
    bits &= ~held;
    if (code < 0) {
        if (!bits) return -1;
        for (code = 0; !(bits >> code & 1); ++code) {}
        since = now;
        return -1;
    }
    // Many pads send a trigger as an axis and as a button: the button is the better one
    if (code >= HID_AXIS && (bits & 0xFFFFFFFFull)) for (code = 0; !(bits >> code & 1); ++code) {}
    if (bits) return -1;
    const int c = code;
    code = -1;
    return c;
}
void Guide::start(int (&b)[ACT_COUNT][kBinds], int nothing) { bind = &b; none = nothing; step = 0; std::memcpy(was[0], b, sizeof b); in.start(); }
Guide::Said Guide::skip() {
    if (++step < kSteps) { std::memcpy(was[step], *bind, sizeof *bind); return SKIPPED; }
    step = -1;
    return DONE;
}
Guide::Said Guide::take(int code) {
    // One already given in this round stays where it is asked for last, as everywhere; the second place keeps what it has
    config_bind(*bind, none, step, 0, code);
    return skip() == DONE ? DONE : NEXT;
}
Guide::Said Guide::back() {
    if (step > 0) --step;
    std::memcpy(*bind, was[step], sizeof *bind);
    return WENT_BACK;
}
Guide::Said Guide::cancel() { std::memcpy(*bind, was[0], sizeof *bind); step = -1; return CANCELLED; }
Guide::Said Guide::feed(uint64_t bits, uint64_t now) {
    const uint64_t since = in.since;
    const int c = in.feed(bits, now);
    if (c < 0) return NOTHING;
    const uint64_t ms = now - since;
    return ms >= CANCEL_MS ? cancel() : ms >= BACK_MS ? back() : ms >= SKIP_MS ? skip() : take(c);
}
