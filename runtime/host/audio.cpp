// SF3-PC-Origin - the sound to Windows (XAudio2). The game makes 44 100 samples a second of its own clock and the
// device plays by another, so the voice is played a little faster or slower to keep the queue at one length. All of it in
// 32-bit floating point, as Windows mixes; the volume comes before the limiter, so that most of what is loud fits as it is.
#include "saturn.h"
#include "host.h"
#include "config.h"
#include "limiter.h"
#include <windows.h>
#include <xaudio2.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

static IXAudio2* g_xa;
static IXAudio2MasteringVoice* g_master_voice;
static IXAudio2SourceVoice* g_voice;
static const int kBlock = 441, kRing = 64;          // 10 ms blocks
static const int kLeast = 5, kMost = 9;
static int g_target = kLeast;                       // blocks waiting: 50 ms, and more where the computer has fallen behind
static bool g_paused;
static Limiter g_limit(0.94f);
static float g_ring[kRing][kBlock * 2];
static int g_at, g_fill;
static bool g_running;
static uint64_t g_blocks, g_starved, g_dropped;
static double g_level = kLeast;

bool host_audio_open() {
    if (g_cfg.headless) return false;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(XAudio2Create(&g_xa)) || FAILED(g_xa->CreateMasteringVoice(&g_master_voice))) {
        std::fprintf(stderr, "no sound device: the game runs without sound\n");
        return false;
    }
    WAVEFORMATEX f{WAVE_FORMAT_IEEE_FLOAT, 2, 44100, 44100 * 8, 8, 32, 0};
    return SUCCEEDED(g_xa->CreateSourceVoice(&g_voice, &f, 0, 1.05f));
}

static void submit() {
    XAUDIO2_VOICE_STATE s;
    g_voice->GetState(&s, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    int queued = (int)s.BuffersQueued;
    if (g_running && queued == 0) {
        if (!g_paused) { ++g_starved; g_target = std::min(g_target + 1, kMost); }
        g_running = false; g_voice->Stop(); g_level = g_target;
        for (int i = 0; i < 132; ++i) for (int k = 0; k < 2; ++k) g_ring[g_at][i * 2 + k] *= i / 132.f;      // not from nothing at once
    }
    g_paused = false;
    if (queued >= kLeast * 3) { ++g_dropped; return; }      // the game ran ahead (a menu closed, a slow device)
    XAUDIO2_BUFFER b{};
    b.AudioBytes = sizeof g_ring[0];
    b.pAudioData = (const BYTE*)g_ring[g_at];
    g_voice->SubmitSourceBuffer(&b);
    g_at = (g_at + 1) % kRing;
    ++g_blocks;
    if (!g_running && queued + 1 >= g_target) { g_voice->Start(); g_running = true; }
    if (g_running) {
        g_level += (queued - g_level) * 0.02;
        g_voice->SetFrequencyRatio((float)std::clamp(1.0 + (g_level - g_target) * 0.002, 0.99, 1.01));
    }
}

void host_audio_paused() { g_paused = true; }
void host_audio_push(const float* lr, int n) {
    if (!g_voice) return;
    static float volume = g_conf.volume / 100.f * g_conf.volume / 100.f;
    float want = g_conf.volume / 100.f * g_conf.volume / 100.f;
    for (; n > 0; --n, lr += 2) {
        volume = std::fabs(want - volume) < 1e-5f ? want : volume + (want - volume) * .002f;     // no step in it when it is turned
        float* to = &g_ring[g_at][g_fill * 2];
        to[0] = lr[0] * volume; to[1] = lr[1] * volume;
        g_limit.run(to[0], to[1]);
        if (++g_fill == kBlock) { g_fill = 0; submit(); }
    }
}
void host_audio_report() {
    if (g_voice) std::fprintf(stderr, "  sound device: %llu blocks of 10 ms, %llu gaps, %llu dropped, turned down to %.2f at the loudest\n",
                              (unsigned long long)g_blocks, (unsigned long long)g_starved, (unsigned long long)g_dropped, g_limit.least());
}
