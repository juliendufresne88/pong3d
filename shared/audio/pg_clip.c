/* Chargeur WAV/MP3 + manifeste. Voir pg_clip.h. */
#include "pg_clip.h"
#include "pg_audio_fs.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DR_WAV_IMPLEMENTATION
#include "third_party/dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "third_party/dr_mp3.h"

enum { PG_CLIP_MAX = 16 };

typedef struct {
    char name[32];
    char bus[16];
    float gain;
    int loop;
    float *mono;
    int frames;
    int src_rate;
    _Atomic double pos; /* écrit seulement par pg_clip_mix */
} PgClip;

static PgClip g_clips[PG_CLIP_MAX];
static int g_nclips;
static atomic_int g_booted;
static int g_intro_on;
/* Demande de retour au début : le fil principal la pose, le mix la consomme. */
static atomic_int g_intro_rewind;

static int ends_with(const char *s, const char *suf) {
    size_t n, m;
    if (!s || !suf) return 0;
    n = strlen(s);
    m = strlen(suf);
    if (m > n) return 0;
    return strcmp(s + n - m, suf) == 0;
}

static int file_exists(const char *path) {
    return pg_audio_file_exists(path);
}

static int find_manifest(char *out, int cap) {
    if (pg_audio_find("manifest.txt", out, cap)) return 1;
    return 0;
}

static void clip_dir(const char *manifest, char *out, int cap) {
    const char *slash = strrchr(manifest, '/');
    if (!slash) {
        snprintf(out, (size_t)cap, ".");
        return;
    }
    snprintf(out, (size_t)cap, "%.*s", (int)(slash - manifest), manifest);
}

static int load_wav(const char *path, PgClip *c) {
    unsigned channels = 0, rate = 0;
    drwav_uint64 frames = 0;
    float *pcm = drwav_open_file_and_read_pcm_frames_f32(path, &channels, &rate, &frames, NULL);
    drwav_uint64 i;
    if (!pcm || frames == 0 || frames > 8000000 || channels == 0) {
        if (pcm) drwav_free(pcm, NULL);
        return 0;
    }
    c->mono = (float *)malloc((size_t)frames * sizeof(float));
    if (!c->mono) {
        drwav_free(pcm, NULL);
        return 0;
    }
    for (i = 0; i < frames; i++) {
        float s = 0.0f;
        unsigned ch;
        for (ch = 0; ch < channels; ch++) s += pcm[i * channels + ch];
        c->mono[i] = s / (float)channels;
    }
    drwav_free(pcm, NULL);
    c->frames = (int)frames;
    c->src_rate = (int)rate;
    return 1;
}

static int load_mp3(const char *path, PgClip *c) {
    drmp3_config cfg;
    drmp3_uint64 frames = 0;
    float *pcm;
    drmp3_uint64 i;
    memset(&cfg, 0, sizeof(cfg));
    pcm = drmp3_open_file_and_read_pcm_frames_f32(path, &cfg, &frames, NULL);
    if (!pcm || frames == 0 || frames > 8000000 || cfg.channels == 0) {
        if (pcm) drmp3_free(pcm, NULL);
        return 0;
    }
    c->mono = (float *)malloc((size_t)frames * sizeof(float));
    if (!c->mono) {
        drmp3_free(pcm, NULL);
        return 0;
    }
    for (i = 0; i < frames; i++) {
        float s = 0.0f;
        drmp3_uint32 ch;
        for (ch = 0; ch < cfg.channels; ch++) s += pcm[i * cfg.channels + ch];
        c->mono[i] = s / (float)cfg.channels;
    }
    drmp3_free(pcm, NULL);
    c->frames = (int)frames;
    c->src_rate = (int)cfg.sampleRate;
    return 1;
}

static int load_clip_file(const char *dir, const char *file, PgClip *c) {
    char path[512];
    char alt[512];
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    if (ends_with(file, ".wav") || ends_with(file, ".WAV")) {
        if (file_exists(path) && load_wav(path, c)) return 1;
        /* Même nom en .mp3 si le wav manque. */
        snprintf(alt, sizeof(alt), "%s/%.*s.mp3", dir, (int)(strrchr(file, '.') - file), file);
        if (file_exists(alt) && load_mp3(alt, c)) return 1;
        return 0;
    }
    if (ends_with(file, ".mp3") || ends_with(file, ".MP3")) {
        if (file_exists(path) && load_mp3(path, c)) return 1;
        return 0;
    }
    return 0;
}

static float clip_next(PgClip *c, int out_rate) {
    double step, pos;
    int i0, i1;
    float f, s;
    if (!c->mono || c->frames <= 0) return 0.0f;
    pos = atomic_load(&c->pos);
    if (pos >= (double)c->frames) {
        if (!c->loop) return 0.0f;
        pos = fmod(pos, (double)c->frames);
    }
    i0 = (int)pos;
    i1 = i0 + 1;
    if (i1 >= c->frames) i1 = c->loop ? 0 : i0;
    f = (float)(pos - (double)i0);
    s = c->mono[i0] * (1.0f - f) + c->mono[i1] * f;
    step = (c->src_rate > 1000 ? (double)c->src_rate : (double)out_rate) / (double)(out_rate > 1000 ? out_rate : 48000);
    atomic_store(&c->pos, pos + step);
    return s;
}

static int bus_active(const char *bus, const PgGame *g) {
    int phase;
    PgView v;
    if (!g) return 0;
    pg_view(g, &v);
    phase = v.phase;
    if (pg_opt_get(g, PG_OPT_MUTE)) return 0;
    if (strcmp(bus, "intro") == 0) return phase == PG_PHASE_INTRO;
    if (strcmp(bus, "crowd") == 0) return phase != PG_PHASE_INTRO;
    if (strcmp(bus, "music") == 0) return phase != PG_PHASE_INTRO && pg_opt_get(g, PG_OPT_MUSIC_VOL) > 0;
    return 1;
}

int pg_clip_boot(void) {
    char manifest[256], dir[256], line[256];
    FILE *f;
    if (atomic_load(&g_booted)) return g_nclips;
    if (!find_manifest(manifest, (int)sizeof(manifest))) {
        atomic_store(&g_booted, 1);
        return 0;
    }
    clip_dir(manifest, dir, (int)sizeof(dir));
    f = fopen(manifest, "r");
    if (!f) {
        atomic_store(&g_booted, 1);
        return 0;
    }
    while (fgets(line, (int)sizeof(line), f) && g_nclips < PG_CLIP_MAX) {
        char name[32], file[64], bus[16];
        float gain = 1.0f;
        int loop = 1;
        PgClip *c;
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (sscanf(line, "%31s %63s %15s %f %d", name, file, bus, &gain, &loop) < 3) continue;
        c = &g_clips[g_nclips];
        memset(c, 0, sizeof(*c));
        snprintf(c->name, sizeof(c->name), "%s", name);
        snprintf(c->bus, sizeof(c->bus), "%s", bus);
        c->gain = gain;
        c->loop = loop;
        if (load_clip_file(dir, file, c)) g_nclips++;
    }
    fclose(f);
    atomic_store(&g_booted, 1);
    return g_nclips;
}

void pg_clip_intro_rewind(void) {
    atomic_store(&g_intro_rewind, 1);
}

static void clip_apply_intro_rewind(void) {
    int i;
    if (!atomic_exchange(&g_intro_rewind, 0)) return;
    for (i = 0; i < g_nclips; i++) {
        if (strcmp(g_clips[i].bus, "intro") == 0) atomic_store(&g_clips[i].pos, 0.0);
    }
}

void pg_clip_shutdown(void) {
    int i;
    for (i = 0; i < g_nclips; i++) {
        free(g_clips[i].mono);
        g_clips[i].mono = NULL;
    }
    g_nclips = 0;
    atomic_store(&g_booted, 0);
    g_intro_on = 0;
    atomic_store(&g_intro_rewind, 0);
}

int pg_clip_count(void) { return g_nclips; }

int pg_clip_intro_playing(void) {
    int i;
    for (i = 0; i < g_nclips; i++) {
        if (strcmp(g_clips[i].bus, "intro") == 0 && g_clips[i].mono && g_clips[i].frames > 0) {
            if (g_clips[i].loop) return 1;
            return atomic_load(&g_clips[i].pos) < (double)g_clips[i].frames;
        }
    }
    return 0;
}

void pg_clip_mix(float *stereo, int frames, int rate, const PgGame *g) {
    int i, k;
    int intro_now;
    PgView v;
    if (!stereo || frames <= 0 || !g) return;
    /* Le callback audio ne charge aucun fichier : silence tant que boot n'a pas eu lieu. */
    if (!atomic_load(&g_booted)) return;
    pg_view(g, &v);
    intro_now = v.phase == PG_PHASE_INTRO;
    /* pg_clip ne remet pas pos à zéro tout seul : sans ça, un second
     * passage en intro dans la même session reprend en fin de piste.
     * Seul le mix écrit pos : le fil principal ne pose que le drapeau. */
    if (intro_now && !g_intro_on) atomic_store(&g_intro_rewind, 1);
    g_intro_on = intro_now;
    clip_apply_intro_rewind();
    for (i = 0; i < frames; i++) {
        for (k = 0; k < g_nclips; k++) {
            float s;
            if (!bus_active(g_clips[k].bus, g)) continue;
            s = clip_next(&g_clips[k], rate) * g_clips[k].gain;
            if (strcmp(g_clips[k].bus, "music") == 0 || strcmp(g_clips[k].bus, "intro") == 0)
                s *= (float)pg_opt_get(g, PG_OPT_MUSIC_VOL) / 10.0f;
            else
                s *= (float)pg_opt_get(g, PG_OPT_SFX_VOL) / 10.0f;
            stereo[i * 2] += s;
            stereo[i * 2 + 1] += s;
        }
    }
}
