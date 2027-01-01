/* Intégration / cœur : Master-Bait — lecture XAudio2 de l'anneau procédural.
 *
 * Même contrat que SpeakerAudio (macOS) : PCM float32 stéréo 48 kHz,
 * tampons de 2048 images, au plus 3 en file. Aucun fichier audio.
 *
 * pg_audio_render et pg_audio_read sont appelés ici, sur le fil principal
 * (pompe), jamais depuis un callback XAudio2. Le fil interne du moteur
 * ne touche pas au jeu : pas de IXAudio2VoiceCallback.
 *
 * CoInitializeEx / CoUninitialize restent dans wWinMain.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xaudio2.h>
#include <mmreg.h>
#include <mmsystem.h>

#include <cmath>
#include <cstring>

#include "platform.h"
#include "pong3d.h"
#include "pg_clip.h"
#include "pg_sfx.h"
#include "pg_limiter.h"

#if defined(_MSC_VER)
#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace {

constexpr int kRate = 48000;
constexpr int kChannels = 2;
constexpr int kFrames = 2048;       /* 42,7 ms ; 3 tampons ≈ 128 ms */
constexpr int kSlots = 4;           /* un de plus que le maximum en file */
constexpr int kMaxQueued = 3;
constexpr int kPumpTarget = kRate / 6; /* 8000 images, comme SpeakerAudio.pump */
constexpr int kPumpSlack = 64;

/* KSDATAFORMAT_SUBTYPE_IEEE_FLOAT (00000003-0000-0010-8000-00aa00389b71). */
const GUID kSubFormatIeeeFloat = {
    0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

struct AudioState {
    IXAudio2 *xa = nullptr;
    IXAudio2MasteringVoice *master = nullptr;
    IXAudio2SourceVoice *source = nullptr;
    float storage[kSlots][kFrames * kChannels] = {};
    int slot = 0;
    PgGame *game = nullptr;
    bool ok = false;
    bool suspended = false;
#if defined(PG_XAUDIO2_DYNAMIC)
    HMODULE dll = nullptr;
#endif
};

AudioState g_audio;

/* Repli procédural Nibbles (utilisé seulement si le cœur n'a pas pg_audio_nibbles). */
enum { kNibVoices = 8 };
struct NibVoice {
    int on;
    int wave; /* 0 sine, 1 square, 2 tri, 3 saw, 4 noise */
    float t, dur, f0, f1, gain, pan, phase;
};
NibVoice g_nib_sfx[kNibVoices];
uint32_t g_nib_rng = 0xC0FFEEu;

float nib_osc(int wave, float phase, uint32_t *rng) {
    float p = phase - floorf(phase);
    if (wave == 1) return p < 0.5f ? 1.f : -1.f;
    if (wave == 2) return 1.f - 4.f * fabsf(p - 0.5f);
    if (wave == 3) return 2.f * p - 1.f;
    if (wave == 4) {
        uint32_t x = *rng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        *rng = x;
        return (float)((int)(x & 0xffff) - 32768) / 32768.f;
    }
    return sinf(p * 6.2831853f);
}

void nib_voice(int wave, float f0, float f1, float dur, float gain, float pan) {
    int i, pick = 0;
    float worst = -1.f;
    for (i = 0; i < kNibVoices; i++) {
        if (!g_nib_sfx[i].on) {
            pick = i;
            worst = 99.f;
            break;
        }
        {
            float frac = g_nib_sfx[i].dur > 0.001f ? g_nib_sfx[i].t / g_nib_sfx[i].dur : 1.f;
            if (frac > worst) {
                worst = frac;
                pick = i;
            }
        }
    }
    g_nib_sfx[pick].on = 1;
    g_nib_sfx[pick].wave = wave;
    g_nib_sfx[pick].t = 0.f;
    g_nib_sfx[pick].dur = dur;
    g_nib_sfx[pick].f0 = f0;
    g_nib_sfx[pick].f1 = f1;
    g_nib_sfx[pick].gain = gain;
    g_nib_sfx[pick].pan = pan;
    g_nib_sfx[pick].phase = 0.f;
}

void mix_nibbles(float *stereo, int frames, PgGame *game) {
    int i, v;
    float vol = 1.f;
    if (!stereo || frames <= 0) return;
    if (game) {
        if (pg_opt_get(game, PG_OPT_MUTE)) return;
        vol = (float)pg_opt_get(game, PG_OPT_SFX_VOL) / 10.f;
        if (vol < 0.f) vol = 0.f;
        if (vol > 1.f) vol = 1.f;
    }
    if (vol <= 0.f) return;
    for (i = 0; i < frames; i++) {
        float mixL = 0.f, mixR = 0.f;
        for (v = 0; v < kNibVoices; v++) {
            NibVoice *nv = &g_nib_sfx[v];
            float u, env, freq, s, panL, panR;
            if (!nv->on) continue;
            u = nv->dur > 0.001f ? nv->t / nv->dur : 1.f;
            if (u >= 1.f) {
                nv->on = 0;
                continue;
            }
            env = (1.f - u) * (1.f - u);
            freq = nv->f0 + (nv->f1 - nv->f0) * u;
            nv->phase += freq / (float)kRate;
            s = nib_osc(nv->wave, nv->phase, &g_nib_rng) * nv->gain * env * vol;
            panL = 0.5f * (1.f - nv->pan);
            panR = 0.5f * (1.f + nv->pan);
            mixL += s * panL * 1.4f;
            mixR += s * panR * 1.4f;
            nv->t += 1.f / (float)kRate;
        }
        stereo[i * 2] += mixL;
        stereo[i * 2 + 1] += mixR;
    }
}

using PFN_XAudio2Create = HRESULT (WINAPI *)(IXAudio2 **, UINT32, XAUDIO2_PROCESSOR);

HRESULT xaudio2_create(IXAudio2 **out) {
#if defined(PG_XAUDIO2_DYNAMIC)
    PFN_XAudio2Create create;
    if (!g_audio.dll) {
        g_audio.dll = LoadLibraryW(L"xaudio2_9.dll");
        if (!g_audio.dll) return E_FAIL;
    }
    {
        FARPROC proc = GetProcAddress(g_audio.dll, "XAudio2Create");
        if (!proc) return E_FAIL;
        std::memcpy(&create, &proc, sizeof(create));
    }
    return create(out, 0, XAUDIO2_DEFAULT_PROCESSOR);
#else
    return XAudio2Create(out, 0, XAUDIO2_DEFAULT_PROCESSOR);
#endif
}

void xaudio2_unload(void) {
#if defined(PG_XAUDIO2_DYNAMIC)
    if (g_audio.dll) {
        FreeLibrary(g_audio.dll);
        g_audio.dll = nullptr;
    }
#endif
}

void submit_one(void) {
    XAUDIO2_VOICE_STATE st;
    int have;
    float *buf;
    XAUDIO2_BUFFER xb;
    if (!g_audio.ok || !g_audio.game || !g_audio.source || g_audio.suspended) return;
    std::memset(&st, 0, sizeof(st));
    g_audio.source->GetState(&st);
    if (st.BuffersQueued >= (UINT32)kMaxQueued) return;

    have = pg_audio_queued(g_audio.game);
    if (have < kPumpTarget)
        pg_audio_render(g_audio.game, kRate, (kPumpTarget - have) + kPumpSlack);

    buf = g_audio.storage[g_audio.slot];
    g_audio.slot = (g_audio.slot + 1) % kSlots;
    /* Underrun : pg_audio_read complète par du silence. On soumet toujours 2048 images. */
    (void)pg_audio_read(g_audio.game, buf, kFrames);
    pg_clip_mix(buf, kFrames, kRate, g_audio.game);
    pg_sfx_mix(buf, kFrames, kRate, g_audio.game);
    pg_dust_hiss_mix(g_audio.game, buf, kFrames, kRate);
    pg_limiter_mix(buf, kFrames);

    std::memset(&xb, 0, sizeof(xb));
    xb.AudioBytes = (UINT32)(kFrames * kChannels * (int)sizeof(float));
    xb.pAudioData = (const BYTE *)buf;
    (void)g_audio.source->SubmitSourceBuffer(&xb);
}

bool create_source(void) {
    WAVEFORMATEXTENSIBLE ext;
    WAVEFORMATEX pcm;
    HRESULT hr;

    std::memset(&ext, 0, sizeof(ext));
    ext.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    ext.Format.nChannels = (WORD)kChannels;
    ext.Format.nSamplesPerSec = (DWORD)kRate;
    ext.Format.wBitsPerSample = 32;
    ext.Format.nBlockAlign = (WORD)(kChannels * 4);
    ext.Format.nAvgBytesPerSec = (DWORD)(kRate * kChannels * 4);
    ext.Format.cbSize = (WORD)(sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX));
    ext.Samples.wValidBitsPerSample = 32;
    ext.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    ext.SubFormat = kSubFormatIeeeFloat;

    hr = g_audio.xa->CreateSourceVoice(&g_audio.source, &ext.Format);
    if (SUCCEEDED(hr) && g_audio.source) return true;
    g_audio.source = nullptr;

    /* Repli éprouvé : WAVEFORMATEX / IEEE float, mêmes 48 kHz, 2 canaux, 32 bits. */
    std::memset(&pcm, 0, sizeof(pcm));
    pcm.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    pcm.nChannels = (WORD)kChannels;
    pcm.nSamplesPerSec = (DWORD)kRate;
    pcm.wBitsPerSample = 32;
    pcm.nBlockAlign = (WORD)(kChannels * 4);
    pcm.nAvgBytesPerSec = (DWORD)(kRate * kChannels * 4);
    hr = g_audio.xa->CreateSourceVoice(&g_audio.source, &pcm);
    return SUCCEEDED(hr) && g_audio.source != nullptr;
}

} /* namespace */

extern "C" void pg_win_audio_stop(void) {
    g_audio.ok = false;
    g_audio.suspended = false;
    if (g_audio.source) {
        g_audio.source->Stop(0);
        g_audio.source->FlushSourceBuffers();
        g_audio.source->DestroyVoice();
        g_audio.source = nullptr;
    }
    if (g_audio.master) {
        g_audio.master->DestroyVoice();
        g_audio.master = nullptr;
    }
    if (g_audio.xa) {
        g_audio.xa->Release();
        g_audio.xa = nullptr;
    }
    g_audio.game = nullptr;
    g_audio.slot = 0;
    pg_clip_shutdown();
    pg_sfx_shutdown();
    xaudio2_unload();
}

extern "C" int pg_win_audio_start(PgGame *game) {
    HRESULT hr;
    int i;
    pg_win_audio_stop();
    if (!game) return 0;
    /* Pas de périphérique de lecture (machine sans carte, Wine sans ALSA) :
     * on reste muet plutôt que d'ouvrir XAudio2, qui peut planter. */
    if (waveOutGetNumDevs() == 0) return 0;
    g_audio.game = game;
    pg_clip_boot();
    pg_sfx_attach(game);
    pg_sfx_boot();

    hr = xaudio2_create(&g_audio.xa);
    if (FAILED(hr) || !g_audio.xa) {
        pg_win_audio_stop();
        return 0;
    }
    hr = g_audio.xa->CreateMasteringVoice(&g_audio.master);
    if (FAILED(hr) || !g_audio.master) {
        /* Aucune sortie XAudio2 : le jeu continue en silence. */
        pg_win_audio_stop();
        return 0;
    }
    if (!create_source()) {
        pg_win_audio_stop();
        return 0;
    }

    g_audio.ok = true;
    /* Même amorçage que SpeakerAudio : 3 tampons, puis on remplit la file. */
    pg_audio_render(game, kRate, kFrames * 3);
    for (i = 0; i < kMaxQueued; i++) submit_one();
    if (!g_audio.source) {
        pg_win_audio_stop();
        return 0;
    }
    hr = g_audio.source->Start(0);
    if (FAILED(hr)) {
        pg_win_audio_stop();
        return 0;
    }
    return 1;
}

extern "C" void pg_win_audio_pump(void) {
    if (!g_audio.ok || !g_audio.source || !g_audio.game) return;
    pg_sfx_tick(g_audio.game);
    submit_one();
    submit_one();
}

extern "C" void pg_win_audio_nibbles(int kind) {
    /* Le cœur synthétise déjà les sons Nibbles via pg_audio_nibbles. */
    (void)kind;
    return;
#if 0
    switch (kind) {
    case 0: /* cible mangée */
        nib_voice(1, 1480.f, 2360.f, 0.070f, 0.16f, 0.12f);
        nib_voice(0, 2960.f, 1880.f, 0.055f, 0.09f, -0.08f);
        nib_voice(4, 1.f, 1.f, 0.040f, 0.10f, 0.0f);
        break;
    case 1: /* collision */
        nib_voice(3, 220.f, 48.f, 0.42f, 0.22f, 0.0f);
        nib_voice(2, 140.f, 36.f, 0.38f, 0.16f, 0.0f);
        nib_voice(4, 1.f, 1.f, 0.16f, 0.18f, 0.18f);
        nib_voice(1, 90.f, 40.f, 0.28f, 0.08f, -0.12f);
        break;
    case 2: /* niveau terminé */
        nib_voice(2, 523.25f, 523.25f, 0.14f, 0.16f, -0.20f);
        nib_voice(2, 659.25f, 659.25f, 0.16f, 0.15f, 0.00f);
        nib_voice(2, 783.99f, 783.99f, 0.18f, 0.15f, 0.20f);
        nib_voice(0, 1046.50f, 1046.50f, 0.28f, 0.12f, 0.0f);
        break;
    case 3: /* intro */
        nib_voice(3, 110.00f, 146.83f, 0.55f, 0.14f, 0.0f);
        nib_voice(2, 220.00f, 329.63f, 0.48f, 0.13f, -0.18f);
        nib_voice(1, 440.00f, 659.25f, 0.36f, 0.10f, 0.18f);
        nib_voice(0, 880.00f, 1174.66f, 0.42f, 0.09f, 0.0f);
        nib_voice(4, 1.f, 1.f, 0.12f, 0.07f, 0.0f);
        break;
    default:
        break;
    }
#endif
}

extern "C" void pg_win_audio_set_suspended(int suspended) {
    if (!g_audio.ok || !g_audio.source) return;
    if (suspended) {
        if (!g_audio.suspended) {
            g_audio.source->Stop(0);
            g_audio.suspended = true;
        }
        return;
    }
    if (!g_audio.suspended) return;
    if (FAILED(g_audio.source->Start(0))) return;
    g_audio.suspended = false;
}
