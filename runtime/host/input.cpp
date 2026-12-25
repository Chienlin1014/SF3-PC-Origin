#include "input.h"
#include "host.h"
#include <windows.h>
#include <xinput.h>
#include <atomic>
#include <cmath>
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
    auto stick = [&](int x, int y, int up) {
        double dx = x / 32767.0, dy = y / 32767.0, r = std::sqrt(dx * dx + dy * dy);
        if (r < deadzone / 100.0) return;
        // eight directions of the same width: a direction counts within 67.5 degrees of it
        if (dy > r * 0.3827) b |= 1u << up;
        if (dy < -r * 0.3827) b |= 1u << (up + 1);
        if (dx < -r * 0.3827) b |= 1u << (up + 2);
        if (dx > r * 0.3827) b |= 1u << (up + 3);
    };
    stick(g.sThumbLX, g.sThumbLY, PAD_LS_UP);
    stick(g.sThumbRX, g.sThumbRY, PAD_RS_UP);
    return b;
}

uint32_t input_pads() {
    std::lock_guard<std::mutex> l(g_pad_lock);
    uint32_t b = 0;
    ULONGLONG now = GetTickCount64();
    for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
        if (!g_there[i] && now < g_retry[i]) continue;      // asking an empty slot is slow: once in two seconds
        XINPUT_STATE s{};
        g_there[i] = XInputGetState(i, &s) == ERROR_SUCCESS;
        if (g_there[i]) b |= pad_bits(s.Gamepad, g_conf.deadzone);
        else g_retry[i] = now + 2000;
    }
    return b;
}
int input_pad_count() { std::lock_guard<std::mutex> l(g_pad_lock); int n = 0; for (bool t : g_there) n += t; return n; }

void input_key(int vk, bool down) { if (vk > 0 && vk < 256 && !g_key[vk].exchange(down) && down) g_hit[vk] = GetTickCount64(); }
void input_clear() { for (auto& k : g_key) k = false; for (auto& k : g_hit) k = 0; }

uint32_t actions_of(uint32_t pads, const bool* keys) {
    uint32_t a = 0;
    for (int i = 0; i < ACT_COUNT; ++i)
        for (int b = 0; b < kBinds; ++b) {
            int k = g_conf.key[i][b], p = g_conf.pad[i][b];
            if ((k > 0 && k < 256 && keys[k]) || (p >= 0 && (pads >> p & 1))) a |= 1u << i;
        }
    return a;
}
uint32_t input_actions(bool hits) {
    bool keys[256];
    const ULONGLONG old = GetTickCount64() - 100;       // from before the game was loading something: no longer meant
    for (int i = 0; i < 256; ++i) keys[i] = g_key[i] || (hits && g_hit[i] > old);
    return actions_of(input_pads(), keys);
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
