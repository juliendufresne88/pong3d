/* Lecteur PCM WAV ponctuel. Ne touche pas aux boucles sfx-hit / crowd-bed / vocal-bus. */
#include "pg_sfx.h"
#include "pg_audio_fs.h"
#include "pg_clip.h"

#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

enum { PG_SFX_MAX = 24, PG_SFX_VOICES = 8 };

typedef struct {
    char id[48];
    float *pcm; /* stéréo entrelacé */
    int frames;
    int rate;
} PgSfxClip;

typedef struct {
    const PgSfxClip *clip;
    double pos;
    float gain;
    int on;
} PgSfxVoice;

static PgSfxClip g_clips[PG_SFX_MAX];
static int g_nclips;
static atomic_int g_booted;
static PgSfxVoice g_voices[PG_SFX_VOICES];
static int g_last_phase = -1;
static int g_last_best = -1;
static int g_intro_played;
static const PgGame *g_game;
static unsigned g_snake_gate;

#ifdef _WIN32
static CRITICAL_SECTION g_lock;
static INIT_ONCE g_lock_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK sfx_lock_init(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;
    InitializeCriticalSection(&g_lock);
    return TRUE;
}
static void sfx_lock(void) {
    InitOnceExecuteOnce(&g_lock_once, sfx_lock_init, NULL, NULL);
    EnterCriticalSection(&g_lock);
}
static void sfx_unlock(void) { LeaveCriticalSection(&g_lock); }
#else
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static void sfx_lock(void) { pthread_mutex_lock(&g_lock); }
static void sfx_unlock(void) { pthread_mutex_unlock(&g_lock); }
#endif

enum { PG_WAV_MAX_CHUNK = 32u * 1024u * 1024u };

static const char *kIds[] = {
    "pong3d/frappe_raquette",
    "pong3d/rebond_mur_bande",
    "pong3d/rebond_table",
    "pong3d/filet",
    "pong3d/but_point",
    "pong3d/service",
    "pong3d/foule_ovation",
    "pong3d/victoire_match",
    "pong3d/intro_pong",
    "nibbles3d/pomme_collecte",
    "nibbles3d/collision_mort",
    "nibbles3d/niveau_nibbles",
    "nibbles3d/bonus_apparition",
    "nibbles3d/deplacement_serpent",
    "commun/menu_clic",
    "commun/menu_selection",
    "commun/pause",
    "commun/game_over",
    "commun/record_nouveau",
    "commun/victoire",
    "commun/intro_cinematique_impact"
};

static unsigned rd_u16(const unsigned char *p) {
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}
static unsigned rd_u32(const unsigned char *p) {
    return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

static int wav_skip(FILE *f, unsigned n) {
    if (n == 0) return 1;
    if (n > PG_WAV_MAX_CHUNK + 1u) return 0;
    return fseek(f, (long)n, SEEK_CUR) == 0;
}

static int load_pcm_wav(const char *path, PgSfxClip *c) {
    FILE *f;
    unsigned char hdr[12];
    unsigned char chunk[8];
    unsigned audio_fmt = 0, channels = 0, rate = 0, bits = 0;
    unsigned char *data = NULL;
    unsigned data_bytes = 0;
    int got_fmt = 0, got_data = 0;
    int frames, i;
    int bad = 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        fclose(f);
        return 0;
    }
    while (fread(chunk, 1, 8, f) == 8) {
        unsigned sz = rd_u32(chunk + 4);
        unsigned pad = sz & 1u;
        /* 0xFFFFFFFF + pad déborde et fseek(0) ferait boucler la lecture. */
        if (sz > PG_WAV_MAX_CHUNK) {
            bad = 1;
            break;
        }
        if (memcmp(chunk, "fmt ", 4) == 0) {
            unsigned char fmt[40];
            unsigned n = sz < sizeof(fmt) ? sz : (unsigned)sizeof(fmt);
            memset(fmt, 0, sizeof(fmt));
            if (sz < 16) {
                bad = 1;
                break;
            }
            if (fread(fmt, 1, n, f) != n) {
                bad = 1;
                break;
            }
            if (sz > n && !wav_skip(f, sz - n)) {
                bad = 1;
                break;
            }
            if (pad && !wav_skip(f, 1)) {
                bad = 1;
                break;
            }
            audio_fmt = rd_u16(fmt);
            channels = rd_u16(fmt + 2);
            rate = rd_u32(fmt + 4);
            bits = rd_u16(fmt + 14);
            got_fmt = 1;
            continue;
        }
        if (memcmp(chunk, "data", 4) == 0) {
            unsigned char *next;
            if (sz == 0) {
                bad = 1;
                break;
            }
            next = (unsigned char *)malloc(sz);
            if (!next || fread(next, 1, sz, f) != sz) {
                free(next);
                bad = 1;
                break;
            }
            if (pad && !wav_skip(f, 1)) {
                free(next);
                bad = 1;
                break;
            }
            free(data);
            data = next;
            data_bytes = sz;
            got_data = 1;
            continue;
        }
        if (!wav_skip(f, sz + pad)) {
            bad = 1;
            break;
        }
    }
    fclose(f);
    if (bad || !got_fmt || !got_data || !data || audio_fmt != 1 || bits != 16 || channels < 1 || channels > 2 || rate < 8000) {
        free(data);
        return 0;
    }
    frames = (int)(data_bytes / (channels * 2u));
    if (frames <= 0 || frames > 8000000) {
        free(data);
        return 0;
    }
    c->pcm = (float *)malloc((size_t)frames * 2u * sizeof(float));
    if (!c->pcm) {
        free(data);
        return 0;
    }
    for (i = 0; i < frames; i++) {
        int16_t l = (int16_t)rd_u16(data + (unsigned)i * channels * 2u);
        int16_t r = channels == 2 ? (int16_t)rd_u16(data + (unsigned)i * channels * 2u + 2u) : l;
        c->pcm[i * 2] = (float)l / 32768.0f;
        c->pcm[i * 2 + 1] = (float)r / 32768.0f;
    }
    free(data);
    c->frames = frames;
    c->rate = (int)rate;
    return 1;
}

static PgSfxClip *find_clip(const char *id) {
    int i;
    if (!id) return NULL;
    for (i = 0; i < g_nclips; i++) {
        if (strcmp(g_clips[i].id, id) == 0) return &g_clips[i];
    }
    return NULL;
}

int pg_sfx_have(const char *id) { return find_clip(id) != NULL; }

int pg_sfx_try_load_wav(const char *path) {
    PgSfxClip c;
    int ok;
    if (!path) return 0;
    memset(&c, 0, sizeof(c));
    ok = load_pcm_wav(path, &c);
    free(c.pcm);
    return ok;
}

static void play_locked(const char *id, float gain) {
    PgSfxClip *clip = find_clip(id);
    int i, pick = 0;
    double worst = -1.0;
    if (!clip) return;
    for (i = 0; i < PG_SFX_VOICES; i++) {
        if (!g_voices[i].on) {
            pick = i;
            worst = 1e9;
            break;
        }
        if (g_voices[i].pos > worst) {
            worst = g_voices[i].pos;
            pick = i;
        }
    }
    g_voices[pick].clip = clip;
    g_voices[pick].pos = 0.0;
    g_voices[pick].gain = gain;
    g_voices[pick].on = 1;
}

void pg_sfx_play(const char *id, float gain) {
    if (!atomic_load(&g_booted)) pg_sfx_boot();
    sfx_lock();
    play_locked(id, gain);
    sfx_unlock();
}

static void hook_event(int type, int a, int b) {
    pg_sfx_event(g_game, type, a, b);
}
static void hook_ui(int kind) { pg_sfx_ui(kind); }
static void hook_nibbles(int kind) { pg_sfx_nibbles(kind); }

static void apply_replace(void) {
    pg_audio_set_sfx_replace(PG_SFX_REP_HIT_PAD, pg_sfx_have("pong3d/frappe_raquette"));
    pg_audio_set_sfx_replace(PG_SFX_REP_HIT_WALL, pg_sfx_have("pong3d/rebond_mur_bande"));
    pg_audio_set_sfx_replace(PG_SFX_REP_HIT_TABLE, pg_sfx_have("pong3d/rebond_table"));
    pg_audio_set_sfx_replace(PG_SFX_REP_SCORE, pg_sfx_have("pong3d/but_point"));
    pg_audio_set_sfx_replace(PG_SFX_REP_GAMEOVER,
                             pg_sfx_have("pong3d/victoire_match") || pg_sfx_have("commun/game_over"));
    pg_audio_set_sfx_replace(PG_SFX_REP_MENU_OK, pg_sfx_have("commun/menu_selection"));
    pg_audio_set_sfx_replace(PG_SFX_REP_MENU_BACK, pg_sfx_have("commun/menu_clic"));
    pg_audio_set_sfx_replace(PG_SFX_REP_SERVE_GO, pg_sfx_have("pong3d/service"));
    pg_audio_set_sfx_replace(PG_SFX_REP_NIB_EAT, pg_sfx_have("nibbles3d/pomme_collecte"));
    pg_audio_set_sfx_replace(PG_SFX_REP_NIB_DIE, pg_sfx_have("nibbles3d/collision_mort"));
    pg_audio_set_sfx_replace(PG_SFX_REP_NIB_LEVEL, pg_sfx_have("nibbles3d/niveau_nibbles"));
}

void pg_sfx_bind_core(void) {
    pg_audio_set_sfx_hooks(hook_event, hook_ui, hook_nibbles);
    apply_replace();
}

void pg_sfx_attach(const PgGame *g) { g_game = g; }

int pg_sfx_boot(void) {
    int i, n;
    sfx_lock();
    if (atomic_load(&g_booted)) {
        n = g_nclips;
        sfx_unlock();
        return n;
    }
    for (i = 0; i < (int)(sizeof(kIds) / sizeof(kIds[0])) && g_nclips < PG_SFX_MAX; i++) {
        char rel[96];
        char path[768];
        PgSfxClip *c;
        snprintf(rel, sizeof(rel), "sfx/%s.wav", kIds[i]);
        if (!pg_audio_find(rel, path, (int)sizeof(path))) continue;
        c = &g_clips[g_nclips];
        memset(c, 0, sizeof(*c));
        snprintf(c->id, sizeof(c->id), "%s", kIds[i]);
        if (load_pcm_wav(path, c)) g_nclips++;
    }
    atomic_store(&g_booted, 1);
    n = g_nclips;
    sfx_unlock();
    pg_sfx_bind_core();
    return n;
}

void pg_sfx_shutdown(void) {
    int i;
    pg_audio_set_sfx_hooks(NULL, NULL, NULL);
    for (i = 0; i < PG_SFX_REP_COUNT; i++) pg_audio_set_sfx_replace(i, 0);
    sfx_lock();
    for (i = 0; i < g_nclips; i++) {
        free(g_clips[i].pcm);
        g_clips[i].pcm = NULL;
    }
    memset(g_voices, 0, sizeof(g_voices));
    g_nclips = 0;
    atomic_store(&g_booted, 0);
    g_last_phase = -1;
    g_last_best = -1;
    g_intro_played = 0;
    g_game = NULL;
    g_snake_gate = 0;
    sfx_unlock();
    pg_audio_set_intro_clip_playing(0);
}

int pg_sfx_count(void) { return g_nclips; }

void pg_sfx_event(const PgGame *g, int type, int a, int b) {
    PgView v;
    int human;
    if (!atomic_load(&g_booted)) pg_sfx_boot();
    if (type == PG_EVT_HIT) {
        if (a == PG_SIDE_LEFT || a == PG_SIDE_RIGHT)
            pg_sfx_play("pong3d/frappe_raquette", 0.90f);
        else if (b == 1)
            pg_sfx_play("pong3d/rebond_table", 0.72f);
        else
            pg_sfx_play("pong3d/rebond_mur_bande", 0.80f);
        return;
    }
    if (type == PG_EVT_SCORE) {
        pg_sfx_play("pong3d/but_point", 0.85f);
        pg_sfx_play("pong3d/foule_ovation", 0.55f);
        return;
    }
    if (type == PG_EVT_GAMEOVER) {
        if (!g) g = g_game;
        human = 0;
        if (g) {
            pg_view(g, &v);
            human = (v.winner == pg_human_side(g));
        }
        /* Un seul son de résultat : victoire_match ou game_over.
         * Sans partie, on ne suppose pas une victoire humaine. */
        if (human) pg_sfx_play("pong3d/victoire_match", 0.90f);
        else pg_sfx_play("commun/game_over", 0.85f);
    }
}

void pg_sfx_ui(int kind) {
    if (kind == PG_AUD_MENU_OK) pg_sfx_play("commun/menu_selection", 0.70f);
    else if (kind == PG_AUD_MENU_BACK) pg_sfx_play("commun/menu_clic", 0.65f);
    else if (kind == PG_AUD_SERVE_GO) pg_sfx_play("pong3d/service", 0.80f);
    else if (kind == PG_AUD_OZZY_WHISTLE) {
        /* Pas de WAV dédié : le cœur synthétise déjà le sifflet. Un clip
         * optionnel s'ajoute s'il est livré plus tard, sans remplacer le cœur. */
        if (pg_sfx_have("pong3d/sifflet_ozzy"))
            pg_sfx_play("pong3d/sifflet_ozzy", 0.55f);
    }
}

void pg_sfx_nibbles(int kind) {
    if (kind == PG_AUD_NIB_EAT) pg_sfx_play("nibbles3d/pomme_collecte", 0.80f);
    else if (kind == PG_AUD_NIB_DIE) pg_sfx_play("nibbles3d/collision_mort", 0.85f);
    else if (kind == PG_AUD_NIB_LEVEL) pg_sfx_play("nibbles3d/niveau_nibbles", 0.85f);
}

void pg_sfx_snake_step(void) {
    /* Discret, et pas à chaque case si le serpent accélère. */
    if (g_snake_gate > 0) {
        g_snake_gate--;
        return;
    }
    g_snake_gate = 2;
    pg_sfx_play("nibbles3d/deplacement_serpent", 0.22f);
}

void pg_sfx_pause(void) { pg_sfx_play("commun/pause", 0.75f); }
void pg_sfx_record(void) { pg_sfx_play("commun/record_nouveau", 0.85f); }
void pg_sfx_victory(void) { pg_sfx_play("commun/victoire", 0.90f); }

void pg_sfx_tick(const PgGame *g) {
    PgView v;
    if (!g) return;
    if (!atomic_load(&g_booted)) pg_sfx_boot();
    g_game = g;
    pg_view(g, &v);
    if (g_last_phase != PG_PHASE_PAUSE && v.phase == PG_PHASE_PAUSE) pg_sfx_pause();
    if (v.phase == PG_PHASE_INTRO && g_last_phase != PG_PHASE_INTRO) pg_clip_intro_rewind();
    if (v.phase == PG_PHASE_INTRO && !g_intro_played) {
        /* intro-bed.wav (copie de intro_pong) est lu par pg_clip, sans boucle.
         * Le sting commun part une fois, à gain modéré, sur Windows et Linux. */
        pg_sfx_play("commun/intro_cinematique_impact", 0.55f);
        g_intro_played = 1;
    }
    if (v.phase != PG_PHASE_INTRO) g_intro_played = 0;
    pg_audio_set_intro_clip_playing(v.phase == PG_PHASE_INTRO && pg_clip_intro_playing());
    if (g_last_best >= 0 && v.best > g_last_best && v.best > 0) pg_sfx_record();
    g_last_best = v.best;
    g_last_phase = v.phase;
}

void pg_sfx_mix(float *stereo, int frames, int rate, const PgGame *g) {
    int i, v;
    float vol = 1.0f;
    if (!stereo || frames <= 0) return;
    /* Le mix tourne souvent sur le fil audio : ne pas charger les WAV ici. */
    if (!atomic_load(&g_booted)) return;
    if (g) {
        if (pg_opt_get(g, PG_OPT_MUTE)) vol = 0.0f;
        else {
            vol = (float)pg_opt_get(g, PG_OPT_SFX_VOL) / 10.0f;
            if (vol < 0.0f) vol = 0.0f;
            if (vol > 1.0f) vol = 1.0f;
        }
    }
    sfx_lock();
    for (i = 0; i < frames; i++) {
        float ml = 0.0f, mr = 0.0f;
        for (v = 0; v < PG_SFX_VOICES; v++) {
            PgSfxVoice *vc = &g_voices[v];
            const PgSfxClip *c;
            double step;
            int i0, i1;
            float f, s0, s1;
            if (!vc->on || !vc->clip || !vc->clip->pcm) continue;
            c = vc->clip;
            if (vc->pos >= (double)c->frames) {
                vc->on = 0;
                continue;
            }
            i0 = (int)vc->pos;
            i1 = i0 + 1;
            if (i1 >= c->frames) i1 = i0;
            f = (float)(vc->pos - (double)i0);
            s0 = c->pcm[i0 * 2] * (1.0f - f) + c->pcm[i1 * 2] * f;
            s1 = c->pcm[i0 * 2 + 1] * (1.0f - f) + c->pcm[i1 * 2 + 1] * f;
            if (vol > 0.0f) {
                ml += s0 * vc->gain * vol;
                mr += s1 * vc->gain * vol;
            }
            step = (c->rate > 1000 ? (double)c->rate : 44100.0) / (double)(rate > 1000 ? rate : 48000);
            vc->pos += step;
        }
        if (vol > 0.0f) {
            stereo[i * 2] += ml;
            stereo[i * 2 + 1] += mr;
        }
    }
    sfx_unlock();
}
