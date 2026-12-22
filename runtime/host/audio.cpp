// SF3-PC-Origin - the sound to Windows (XAudio2). The game makes 44 100 samples a second of its own clock and the
// device plays by another, so the voice is played a little faster or slower to keep the queue at one length.
#include "saturn.h"
#include "host.h"
#include "config.h"
#include <windows.h>
#include <xaudio2.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

static IXAudio2* g_xa;
static IXAudio2MasteringVoice* g_master_voice;
static IXAudio2SourceVoice* g_voice;
static const int kBlock = 441, kRing = 64;          // 10 ms blocks
static const int kTarget = 5;                       // blocks waiting: 50 ms
static int16_t g_ring[kRing][kBlock * 2];
static int g_at, g_fill;
static bool g_running;
static uint64_t g_blocks, g_starved, g_dropped;
static double g_level = kTarget;

bool host_audio_open() {
    if (g_cfg.headless) return false;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(XAudio2Create(&g_xa)) || FAILED(g_xa->CreateMasteringVoice(&g_master_voice))) {
        std::fprintf(stderr, "no sound device: the game runs without sound\n");
        return false;
    }
    WAVEFORMATEX f{WAVE_FORMAT_PCM, 2, 44100, 44100 * 4, 4, 16, 0};
    return SUCCEEDED(g_xa->CreateSourceVoice(&g_voice, &f, 0, 1.05f));
}

static void submit() {
    XAUDIO2_VOICE_STATE s;
    g_voice->GetState(&s, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    int queued = (int)s.BuffersQueued;
    if (g_running && queued == 0) { ++g_starved; g_running = false; g_voice->Stop(); g_level = kTarget; }
    if (queued >= kTarget * 3) { ++g_dropped; return; }      // the game ran ahead (a menu closed, a slow device)
    XAUDIO2_BUFFER b{};
    b.AudioBytes = sizeof g_ring[0];
    b.pAudioData = (const BYTE*)g_ring[g_at];
    g_voice->SubmitSourceBuffer(&b);
    g_at = (g_at + 1) % kRing;
    ++g_blocks;
    if (!g_running && queued + 1 >= kTarget) { g_voice->Start(); g_running = true; }
    if (g_running) {
        g_level += (queued - g_level) * 0.02;
        g_voice->SetFrequencyRatio((float)std::clamp(1.0 + (g_level - kTarget) * 0.002, 0.99, 1.01));
    }
}

void host_audio_push(const int16_t* lr, int n) {
    if (!g_voice) return;
    static int volume = -1;
    if (volume != g_conf.volume) { volume = g_conf.volume; float v = volume / 100.f; g_master_voice->SetVolume(v * v); }
    while (n > 0) {
        int k = std::min(n, kBlock - g_fill);
        std::memcpy(&g_ring[g_at][g_fill * 2], lr, (size_t)k * 4);
        lr += k * 2; n -= k; g_fill += k;
        if (g_fill == kBlock) { g_fill = 0; submit(); }
    }
}
void host_audio_report() {
    if (g_voice) std::fprintf(stderr, "  sound device: %llu blocks of 10 ms, %llu gaps, %llu dropped\n",
                              (unsigned long long)g_blocks, (unsigned long long)g_starved, (unsigned long long)g_dropped);
}
