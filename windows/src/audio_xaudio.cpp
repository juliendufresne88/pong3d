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

#include <cstring>

#include "platform.h"
#include "pong3d.h"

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

    hr = xaudio2_create(&g_audio.xa);
    if (FAILED(hr) || !g_audio.xa) {
        pg_win_audio_stop();
        return 0;
    }
    hr = g_audio.xa->CreateMasteringVoice(&g_audio.master);
    if (FAILED(hr) || !g_audio.master) {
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
    hr = g_audio.source->Start(0);
    if (FAILED(hr)) {
        pg_win_audio_stop();
        return 0;
    }
    return 1;
}

extern "C" void pg_win_audio_pump(void) {
    if (!g_audio.ok) return;
    submit_one();
    submit_one();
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
