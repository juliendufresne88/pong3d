/* Intégration / cœur : Master-Bait — anneau audio, blips et musique procédurale (v2).
 *
 * Aucun fichier audio, aucun échantillon : tout est synthétisé ici.
 *
 * Effets (voix « voice ») déclenchés par les évènements du jeu :
 *   PG_EVT_HIT a = 0/1 : raquette (carré, panoramique selon le côté)
 *   PG_EVT_HIT a = 2   : mur / sol / plafond (triangle grave, court)
 *   PG_EVT_SCORE       : glissando montant (triangle)
 *   PG_EVT_GAMEOVER    : chute grave (dent de scie + carré)
 *
 * Musique (voix « mvoice ») : séquenceur à doubles-croches, un thème original
 * par monde (tempo, gamme, suite d'accords, rythmes de batterie, timbres).
 * Les mélodies sont générées par un hachage déterministe (monde, mesure, pas) :
 * aucune œuvre existante n'est reprise. Batterie : grosse caisse = sinus en
 * glissando, caisse claire / charleston = bruit filtré.
 * Musique coupée pendant l'intro, plus douce en pause ; volumes musique et
 * effets (0..10) et sourdine viennent des options.
 * Sons d'interface (pg_audio_ui) : clics de menu, compte à rebours de service,
 * feuilletage du briefing. Ils passent par les voix d'effet (donc SFX_VOL
 * et la sourdine) et n'entrent pas dans la file visuelle.
 * Lit de foule : bruit filtré, hors banque de voix, plafonné, lissé.
 * Sans voix active (intro, aucun évènement), le rendu est du silence exact.
 * pg_audio_trigger et pg_audio_render tournent sur le même fil ; seule
 * pg_audio_read peut tourner sur le fil audio. */
#include "internal.h"

#include <math.h>
#include <string.h>

enum { PG_WAVE_SINE = 0, PG_WAVE_SQUARE, PG_WAVE_TRI, PG_WAVE_SAW, PG_WAVE_NOISE, PG_WAVE_HNOISE, PG_WAVE_PULSE };
enum { PG_ENV_PERC = 0, PG_ENV_PAD = 1, PG_ENV_PLUCK = 2 };

/* ---------------------------------------------------------------- thèmes */

typedef struct PgTheme {
    int root;           /* note MIDI de la tonique */
    int scale[7];
    int prog[4];        /* degrés (0..6) des accords, une mesure chacun */
    uint16_t kick, snare, hat, ohat, bass; /* bit 15 = premier pas */
    int bass_wave, lead_wave, pad_wave;
    int bass_oct;       /* 1 : basse en octaves (disco) */
    float swing;        /* 0..0.3 */
    int density;        /* 0..255 : probabilité d'une note de mélodie par pas */
    float pad_gain, lead_gain, bass_gain, drum_gain;
} PgTheme;

static const PgTheme kTheme[PG_WORLD_COUNT] = {
    /* Néon : la mineur, synthwave, quatre temps. */
    {57, {0, 2, 3, 5, 7, 8, 10}, {0, 5, 2, 6},
     0x8888, 0x0808, 0x2222, 0x0000, 0xA2A2, PG_WAVE_SAW, PG_WAVE_PULSE, PG_WAVE_SAW, 0, 0.0f, 90,
     0.05f, 0.09f, 0.16f, 0.9f},
    /* Espace : ré lydien, nappes lentes, batterie clairsemée. */
    {50, {0, 2, 4, 6, 7, 9, 11}, {0, 1, 4, 3},
     0x8000, 0x0008, 0x0A0A, 0x0000, 0x8080, PG_WAVE_SINE, PG_WAVE_TRI, PG_WAVE_TRI, 0, 0.0f, 50,
     0.09f, 0.08f, 0.16f, 0.6f},
    /* Plage tropicale : fa majeur, notes pincées, rythme chaloupé. */
    {53, {0, 2, 4, 5, 7, 9, 11}, {0, 3, 4, 0},
     0x8280, 0x0808, 0xAAAA, 0x0000, 0x9292, PG_WAVE_TRI, PG_WAVE_TRI, PG_WAVE_SINE, 0, 0.16f, 120,
     0.04f, 0.11f, 0.17f, 0.75f},
    /* Rétro arcade : do majeur, ondes carrées 8 bits, rapide. */
    {60, {0, 2, 4, 5, 7, 9, 11}, {0, 5, 3, 4},
     0x8888, 0x0808, 0xAAAA, 0x0000, 0xAAAA, PG_WAVE_TRI, PG_WAVE_SQUARE, PG_WAVE_SQUARE, 0, 0.0f, 150,
     0.025f, 0.07f, 0.18f, 0.8f},
    /* Disco : sol dorien, basse en octaves, charleston ouvert à contretemps. */
    {55, {0, 2, 3, 5, 7, 9, 10}, {0, 3, 0, 4},
     0x8888, 0x0808, 0x5555, 0x2222, 0xFFFF, PG_WAVE_SQUARE, PG_WAVE_SAW, PG_WAVE_SAW, 1, 0.0f, 80,
     0.04f, 0.08f, 0.13f, 0.9f},
};

static uint32_t pg_hash3(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

static float pg_midi_hz(int m) { return 440.0f * powf(2.0f, (float)(m - 69) / 12.0f); }

static int pg_scale_note(const PgTheme *t, int degree) {
    int oct = 0;
    while (degree < 0) { degree += 7; oct--; }
    oct += degree / 7;
    return t->root + 12 * oct + t->scale[degree % 7];
}

/* ---------------------------------------------------------------- voix */

static void pg_voice_set(PgVoice *vo, int wave, int env, float f0, float f1, float dur, float gain, float pan, float attack) {
    vo->on = 1;
    vo->wave = wave;
    vo->env = env;
    vo->f0 = f0;
    vo->f1 = f1;
    vo->dur = dur > 0.005f ? dur : 0.005f;
    vo->age = 0.0f;
    vo->gain = gain;
    vo->pan = pan;
    vo->attack = attack;
    vo->phase = 0.0;
    vo->lp = 0.0f;
    if (vo->ns == 0) vo->ns = 0x12345u + (uint32_t)(f0 * 7.0f);
}

static PgVoice *pg_pick(PgVoice *arr, int n) {
    int i, pick = 0;
    float worst = -1.0f;
    for (i = 0; i < n; i++) {
        float frac;
        if (!arr[i].on) return &arr[i];
        frac = arr[i].age / arr[i].dur;
        if (frac > worst) { worst = frac; pick = i; }
    }
    return &arr[pick];
}

static void pg_voice_start(PgGame *g, int wave, float f0, float f1, float dur, float gain, float pan) {
    pg_voice_set(pg_pick(g->voice, PG_VOICES), wave, PG_ENV_PERC, f0, f1, dur, gain, pan, 0.002f);
}

static void pg_mus(PgGame *g, int wave, int env, float f0, float f1, float dur, float gain, float pan, float attack) {
    pg_voice_set(pg_pick(g->mvoice, PG_MVOICES), wave, env, f0, f1, dur, gain, pan, attack);
}

void pg_audio_trigger(PgGame *g, int type, int a, int b) {
    (void)b;
    if (!g) return;
    switch (type) {
    case PG_EVT_HIT:
        if (a == PG_SIDE_LEFT)
            pg_voice_start(g, PG_WAVE_SQUARE, 560.0f, 600.0f, 0.09f, 0.20f, -0.5f);
        else if (a == PG_SIDE_RIGHT)
            pg_voice_start(g, PG_WAVE_SQUARE, 640.0f, 680.0f, 0.09f, 0.20f, 0.5f);
        else
            pg_voice_start(g, PG_WAVE_TRI, 300.0f, 250.0f, 0.06f, 0.28f, 0.0f);
        break;
    case PG_EVT_SCORE:
        pg_voice_start(g, PG_WAVE_TRI, 440.0f, 880.0f, 0.32f, 0.30f, a == PG_SIDE_LEFT ? -0.4f : 0.4f);
        break;
    case PG_EVT_GAMEOVER:
        pg_voice_start(g, PG_WAVE_SAW, 330.0f, 80.0f, 0.90f, 0.20f, 0.0f);
        pg_voice_start(g, PG_WAVE_SQUARE, 165.0f, 55.0f, 0.90f, 0.10f, 0.0f);
        break;
    default:
        break;
    }
}

void pg_audio_ui(PgGame *g, int kind) {
    if (!g) return;
    switch (kind) {
    case PG_AUD_MENU_MOVE:
        pg_voice_start(g, PG_WAVE_SINE, 880.0f, 880.0f, 0.040f, 0.10f, 0.0f);
        break;
    case PG_AUD_MENU_OK:
        pg_voice_start(g, PG_WAVE_SQUARE, 660.0f, 880.0f, 0.080f, 0.14f, 0.0f);
        break;
    case PG_AUD_MENU_BACK:
        pg_voice_start(g, PG_WAVE_TRI, 440.0f, 330.0f, 0.080f, 0.12f, 0.0f);
        break;
    case PG_AUD_SERVE_3:
        pg_voice_start(g, PG_WAVE_SINE, 523.25f, 523.25f, 0.12f, 0.16f, 0.0f);
        break;
    case PG_AUD_SERVE_2:
        pg_voice_start(g, PG_WAVE_SINE, 587.33f, 587.33f, 0.12f, 0.16f, 0.0f);
        break;
    case PG_AUD_SERVE_1:
        pg_voice_start(g, PG_WAVE_SINE, 659.25f, 659.25f, 0.12f, 0.16f, 0.0f);
        break;
    case PG_AUD_SERVE_GO:
        pg_voice_start(g, PG_WAVE_SQUARE, 783.99f, 783.99f, 0.22f, 0.18f, 0.0f);
        pg_voice_start(g, PG_WAVE_SINE, 1046.50f, 1046.50f, 0.22f, 0.10f, 0.0f);
        break;
    case PG_AUD_BRIEF:
        pg_voice_start(g, PG_WAVE_TRI, 700.0f, 700.0f, 0.060f, 0.10f, 0.0f);
        break;
    default:
        break;
    }
}

/* Paliers du compte à rebours pour un hold de 2000 ms.
 * L'armement (pg_phys_arm_serve) joue le 3. Ici : 2, 1, et GO.
 * Un pas qui tombe directement à 0 ne joue que GO. */
void pg_audio_serve_tick(PgGame *g, int prev_ms, int new_ms) {
    if (!g || prev_ms <= new_ms) return;
    if (new_ms <= 0) {
        pg_audio_ui(g, PG_AUD_SERVE_GO);
        return;
    }
    if (prev_ms > 1000 && new_ms <= 1000)
        pg_audio_ui(g, PG_AUD_SERVE_1);
    else if (prev_ms > 1500 && new_ms <= 1500)
        pg_audio_ui(g, PG_AUD_SERVE_2);
}

static float pg_wave(PgVoice *vo) {
    float x = (float)(vo->phase - floor(vo->phase));
    switch (vo->wave) {
    case PG_WAVE_SQUARE: return x < 0.5f ? 1.0f : -1.0f;
    case PG_WAVE_PULSE: return x < 0.25f ? 1.0f : -0.6f;
    case PG_WAVE_TRI: return 4.0f * fabsf(x - 0.5f) - 1.0f;
    case PG_WAVE_SAW: return 2.0f * x - 1.0f;
    case PG_WAVE_NOISE:
    case PG_WAVE_HNOISE: {
        float n;
        vo->ns ^= vo->ns << 13;
        vo->ns ^= vo->ns >> 17;
        vo->ns ^= vo->ns << 5;
        n = (float)(vo->ns & 0xFFFFu) / 32767.5f - 1.0f;
        vo->lp += 0.35f * (n - vo->lp);
        return vo->wave == PG_WAVE_HNOISE ? (n - vo->lp) : vo->lp * 1.6f;
    }
    default: return sinf(6.28318530718f * x);
    }
}

static float pg_env(const PgVoice *vo, float t) {
    float e;
    switch (vo->env) {
    case PG_ENV_PAD:
        e = t < 0.25f ? t / 0.25f : (t > 0.7f ? (1.0f - t) / 0.3f : 1.0f);
        break;
    case PG_ENV_PLUCK:
        e = expf(-5.0f * t) * (1.0f - t);
        break;
    default:
        e = (1.0f - t);
        e *= e;
        break;
    }
    if (vo->age < vo->attack) e *= vo->age / vo->attack; /* attaque : pas de clic */
    return e;
}

/* Une voix -> échantillon ; renvoie 0 et s'éteint si terminée. */
static void pg_voice_mix(PgVoice *vo, float inv_sr, float gain, float *l, float *r) {
    float t, f, s;
    if (!vo->on) return;
    t = vo->age / vo->dur;
    if (t >= 1.0f) { vo->on = 0; return; }
    f = vo->f0 + (vo->f1 - vo->f0) * (vo->env == PG_ENV_PERC && vo->wave == PG_WAVE_SINE ? sqrtf(t) : t);
    vo->phase += (double)f * (double)inv_sr;
    s = pg_wave(vo) * pg_env(vo, t) * vo->gain * gain;
    *l += s * (vo->pan > 0.0f ? 1.0f - vo->pan : 1.0f);
    *r += s * (vo->pan < 0.0f ? 1.0f + vo->pan : 1.0f);
    vo->age += inv_sr;
}

/* ---------------------------------------------------------------- séquenceur */

int pg_audio_music_on(const PgGame *g) {
    if (!g) return 0;
    if (pg_opt_get(g, PG_OPT_MUTE)) return 0;
    return pg_opt_get(g, PG_OPT_MUSIC_VOL) > 0;
}

static int pg_world_cur(const PgGame *g) {
    int w = pg_opt_get(g, PG_OPT_WORLD);
    return (w >= 0 && w < PG_WORLD_COUNT) ? w : 0;
}

static float pg_cur_bpm(const PgGame *g) {
    return (g->phase == PG_PHASE_INTRO) ? pg_intro_bpm(g) : pg_world_bpm(pg_world_cur(g));
}

static double pg_step_len(const PgGame *g, int sr) {
    return (double)sr * 60.0 / (double)pg_cur_bpm(g) / 4.0;
}

/* Musique procédurale multi-actes de l'intro : D mineur / dorien -> ré majeur au titre. */
static void pg_intro_mus_step(PgGame *g, int sr) {
    static const PgTheme kIntroTheme = {
        50, {0, 2, 3, 5, 7, 9, 10}, {0, 5, 6, 4},
        0x8888, 0x0808, 0x2222, 0x0000, 0xA2A2,
        PG_WAVE_SAW, PG_WAVE_TRI, PG_WAVE_TRI, 0, 0.0f, 110,
        0.07f, 0.08f, 0.14f, 0.72f
    };
    int act = pg_intro_act(g);
    int s = g->mus_step & 15, bar = g->mus_step >> 4;
    int deg = kIntroTheme.prog[bar & 3];
    uint16_t bit = (uint16_t)(0x8000u >> s);
    float step_s = (float)(pg_step_len(g, sr) / (double)sr);

    /* Acte 0 : monument de cire — sous-basse profonde, nappes cristallines et tintements minéraux. */
    if (act == PG_INTRO_ACT_STUDIO) {
        if (s == 0) {
            int k;
            pg_mus(g, PG_WAVE_SINE, PG_ENV_PAD, pg_midi_hz(38), pg_midi_hz(38), step_s * 16.0f, 0.14f, 0.0f, 0.04f);
            for (k = 0; k < 3; k++) {
                static const int chord[3] = {50, 57, 65};
                pg_mus(g, PG_WAVE_TRI, PG_ENV_PAD, pg_midi_hz(chord[k]), pg_midi_hz(chord[k]), step_s * 16.0f, 0.055f,
                       (float)(k - 1) * 0.45f, 0.05f);
            }
        }
        if ((s & 3) == 0) {
            static const int bell[4] = {74, 81, 84, 79};
            int n = bell[(bar + (s >> 2)) & 3];
            pg_mus(g, PG_WAVE_SINE, PG_ENV_PLUCK, pg_midi_hz(n), pg_midi_hz(n), step_s * 4.5f, 0.065f,
                   ((s & 4) ? 0.35f : -0.35f), 0.008f);
        }
        return;
    }

    /* Acte 5 : accord final en ré majeur vers le menu. */
    if (act == PG_INTRO_ACT_TITLE) {
        if (s == 0) {
            static const int fin[4] = {50, 57, 66, 73};
            int k;
            pg_mus(g, PG_WAVE_SINE, PG_ENV_PAD, pg_midi_hz(38), pg_midi_hz(38), step_s * 16.0f, 0.15f, 0.0f, 0.04f);
            for (k = 0; k < 4; k++) {
                pg_mus(g, PG_WAVE_TRI, PG_ENV_PAD, pg_midi_hz(fin[k]), pg_midi_hz(fin[k]), step_s * 16.0f, 0.055f,
                       ((float)k - 1.5f) * 0.28f, 0.04f);
            }
        }
        if (s == 0 || s == 6 || s == 12) {
            int n = (s == 0) ? 74 : (s == 6 ? 78 : 81);
            pg_mus(g, PG_WAVE_SINE, PG_ENV_PLUCK, pg_midi_hz(n), pg_midi_hz(n), step_s * 4.0f, 0.08f, 0.0f, 0.004f);
        }
        if (s == 0) pg_mus(g, PG_WAVE_SINE, PG_ENV_PERC, 130.0f, 40.0f, 0.28f, 0.38f, 0.0f, 0.002f);
        return;
    }

    /* Actes 1..4 : montée cybernétique, portails, échanges rythmés, résonance des 5 mondes. */
    {
        uint16_t kick_mask = (act == PG_INTRO_ACT_CITY) ? 0x8080 : (act >= PG_INTRO_ACT_LEAGUE ? 0x8888 : 0x8280);
        uint16_t snare_mask = (act >= PG_INTRO_ACT_ARENAS) ? 0x0808 : 0x0008;
        uint16_t hat_mask = (act >= PG_INTRO_ACT_WORLDS) ? 0xAAAA : 0x2222;
        uint16_t bass_mask = (act >= PG_INTRO_ACT_LEAGUE) ? 0xAAAA : 0x8282;
        float dg = 0.55f + 0.10f * (float)act;

        if (kick_mask & bit) pg_mus(g, PG_WAVE_SINE, PG_ENV_PERC, 145.0f, 40.0f, 0.22f, 0.45f * dg, 0.0f, 0.001f);
        if (snare_mask & bit) {
            pg_mus(g, PG_WAVE_NOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.14f, 0.16f * dg, 0.05f, 0.001f);
            pg_mus(g, PG_WAVE_TRI, PG_ENV_PERC, 200.0f, 150.0f, 0.07f, 0.12f * dg, 0.0f, 0.001f);
        }
        if (hat_mask & bit) pg_mus(g, PG_WAVE_HNOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.03f, 0.10f * dg, 0.25f, 0.001f);
        if (bass_mask & bit) {
            int n = pg_scale_note(&kIntroTheme, deg) - 12;
            if (act >= PG_INTRO_ACT_WORLDS && (s & 2)) n += 12;
            pg_mus(g, PG_WAVE_SAW, PG_ENV_PLUCK, pg_midi_hz(n), pg_midi_hz(n), step_s * 1.7f, 0.13f, 0.0f, 0.003f);
        }
        if (s == 0) {
            int k;
            for (k = 0; k < 3; k++) {
                int n = pg_scale_note(&kIntroTheme, deg + 2 * k) + 12;
                pg_mus(g, PG_WAVE_TRI, PG_ENV_PAD, pg_midi_hz(n), pg_midi_hz(n), step_s * 16.0f, 0.05f,
                       (float)(k - 1) * 0.4f, 0.03f);
            }
        }
        /* Acte 3 : claquements stéréo d'échanges de balle en rythme. */
        if (act == PG_INTRO_ACT_LEAGUE && (s == 2 || s == 6 || s == 10 || s == 14)) {
            int left = (s == 2 || s == 10);
            float f = left ? 580.0f : 690.0f;
            pg_mus(g, PG_WAVE_SQUARE, PG_ENV_PERC, f, f * 1.08f, 0.065f, 0.085f, left ? -0.55f : 0.55f, 0.001f);
        }
        {
            uint32_t h = pg_hash3(99u + (uint32_t)act, (uint32_t)(bar & 7), (uint32_t)s);
            if ((int)(h & 0xFFu) < (70 + act * 22)) {
                static const int tones[5] = {0, 2, 4, 5, 7};
                int n = pg_scale_note(&kIntroTheme, deg + tones[(h >> 8) % 5]) + 12;
                int wave = (act >= PG_INTRO_ACT_WORLDS) ? PG_WAVE_PULSE : PG_WAVE_TRI;
                pg_mus(g, wave, PG_ENV_PLUCK, pg_midi_hz(n), pg_midi_hz(n), step_s * 2.0f, 0.075f,
                       ((float)((h >> 16) % 5) - 2.0f) * 0.18f, 0.004f);
            }
        }
    }
}

static void pg_audio_intro_cue(PgGame *g, int act) {
    switch (act) {
    case PG_INTRO_ACT_STUDIO:
        /* Impact minéral de cire + scintillement cristallin à la frame 1. */
        pg_voice_start(g, PG_WAVE_SINE, 108.0f, 38.0f, 0.34f, 0.22f, 0.0f);
        pg_voice_start(g, PG_WAVE_TRI, 1174.66f, 1760.0f, 0.24f, 0.09f, 0.25f);
        pg_voice_start(g, PG_WAVE_HNOISE, 1.0f, 1.0f, 0.16f, 0.06f, -0.2f);
        break;
    case PG_INTRO_ACT_CITY:
        pg_voice_start(g, PG_WAVE_NOISE, 1.0f, 1.0f, 0.28f, 0.11f, 0.0f);
        pg_voice_start(g, PG_WAVE_TRI, 220.0f, 587.33f, 0.30f, 0.12f, 0.0f);
        break;
    case PG_INTRO_ACT_ARENAS:
        pg_voice_start(g, PG_WAVE_SINE, 587.33f, 880.0f, 0.24f, 0.12f, -0.25f);
        pg_voice_start(g, PG_WAVE_PULSE, 440.0f, 659.25f, 0.20f, 0.07f, 0.25f);
        break;
    case PG_INTRO_ACT_LEAGUE:
        pg_voice_start(g, PG_WAVE_SQUARE, 560.0f, 620.0f, 0.08f, 0.14f, -0.45f);
        pg_voice_start(g, PG_WAVE_SQUARE, 680.0f, 740.0f, 0.10f, 0.14f, 0.45f);
        break;
    case PG_INTRO_ACT_WORLDS:
        pg_voice_start(g, PG_WAVE_SAW, 220.0f, 440.0f, 0.32f, 0.10f, 0.0f);
        break;
    case PG_INTRO_ACT_TITLE:
        pg_voice_start(g, PG_WAVE_SINE, 110.0f, 55.0f, 0.36f, 0.22f, 0.0f);
        pg_voice_start(g, PG_WAVE_TRI, 587.33f, 880.0f, 0.32f, 0.12f, 0.0f);
        break;
    default:
        break;
    }
}

static void pg_mus_step(PgGame *g, int sr) {
    int w = pg_world_cur(g);
    const PgTheme *t = &kTheme[w];
    int s = g->mus_step & 15, bar = g->mus_step >> 4;
    int deg = t->prog[bar & 3];
    uint16_t bit = (uint16_t)(0x8000u >> s);
    float step_s = (float)(pg_step_len(g, sr) / (double)sr);
    float dg = t->drum_gain;

    if (t->kick & bit) pg_mus(g, PG_WAVE_SINE, PG_ENV_PERC, 150.0f, 42.0f, 0.24f, 0.55f * dg, 0.0f, 0.001f);
    if (t->snare & bit) {
        pg_mus(g, PG_WAVE_NOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.16f, 0.22f * dg, 0.05f, 0.001f);
        pg_mus(g, PG_WAVE_TRI, PG_ENV_PERC, 210.0f, 160.0f, 0.08f, 0.16f * dg, 0.0f, 0.001f);
    }
    if (t->hat & bit) pg_mus(g, PG_WAVE_HNOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.035f, 0.14f * dg, 0.25f, 0.001f);
    if (t->ohat & bit) pg_mus(g, PG_WAVE_HNOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.20f, 0.10f * dg, -0.25f, 0.001f);

    /* Basse */
    if (t->bass & bit) {
        int n = pg_scale_note(t, deg) - 24;
        if (t->bass_oct && (s & 1)) n += 12;
        pg_mus(g, t->bass_wave, PG_ENV_PLUCK, pg_midi_hz(n), pg_midi_hz(n), step_s * 1.8f, t->bass_gain, 0.0f, 0.003f);
    }
    /* Nappe : accord (fondamentale, tierce, quinte) sur toute la mesure. */
    if (s == 0) {
        int k;
        for (k = 0; k < 3; k++) {
            int n = pg_scale_note(t, deg + 2 * k) - 12 + (k == 2 ? 0 : 0);
            pg_mus(g, t->pad_wave, PG_ENV_PAD, pg_midi_hz(n), pg_midi_hz(n), step_s * 16.0f, t->pad_gain,
                   (float)(k - 1) * 0.4f, 0.02f);
        }
    }
    /* Mélodie / arpège : hachage déterministe, phrase de 8 mesures. */
    {
        uint32_t h = pg_hash3((uint32_t)w + 1u, (uint32_t)(bar & 7), (uint32_t)s);
        int strong = (s % 4) == 0;
        int dens = t->density + (strong ? 60 : 0);
        if ((int)(h & 0xFFu) < dens) {
            static const int tones[6] = {0, 2, 4, 7, 9, 4};
            int n = pg_scale_note(t, deg + tones[(h >> 8) % 6]) + ((h >> 12) % 4 == 0 ? 12 : 0);
            float len = step_s * (float)(1 + (int)((h >> 16) % 3));
            pg_mus(g, t->lead_wave, PG_ENV_PLUCK, pg_midi_hz(n), pg_midi_hz(n), len, t->lead_gain,
                   ((float)((h >> 20) % 5) - 2.0f) * 0.15f, 0.004f);
        }
    }
}

/* ---------------------------------------------------------------- foule */

void pg_audio_set_crowd(PgGame *g, const PgCrowdOut *out) {
    if (!g) return;
    if (!out) {
        g->crowd_have = 0;
        return;
    }
    g->crowd_ext = *out;
    if (g->crowd_ext.intensity < 0.0f) g->crowd_ext.intensity = 0.0f;
    if (g->crowd_ext.intensity > 1.0f) g->crowd_ext.intensity = 1.0f;
    if (g->crowd_ext.share_l < 0.0f) g->crowd_ext.share_l = 0.0f;
    if (g->crowd_ext.share_l > 1.0f) g->crowd_ext.share_l = 1.0f;
    g->crowd_have = 1;
}

/* Intensité cible du lit, déjà multipliée par le volume d'effets et le plafond.
 * Hors jeu : 0. Pause et fin de manche : moitié, comme le visuel. */
static void pg_crowd_level(PgGame *g, float sfx_gain, float *target, float *pan) {
    float t = 0.0f, share = 0.5f;
    int series_n;
    const float kCrowdCeil = 0.08f;
    if (g->crowd_have) {
        t = g->crowd_ext.intensity;
        share = g->crowd_ext.share_l;
    } else {
        PgCrowdIn in;
        PgCrowdOut out;
        int cl = pg_char_id(g, PG_SIDE_LEFT);
        int cr = pg_char_id(g, PG_SIDE_RIGHT);
        int n = pg_char_count();
        memset(&in, 0, sizeof(in));
        in.host_arena = pg_arena_current(g);
        in.discipline = pg_crowd_discipline_for_model(pg_opt_get(g, PG_OPT_PADDLE_MODEL));
        in.arena_l = (cl >= 0 && cl < n) ? pg_arena_for_char(cl) : -1;
        in.arena_r = (cr >= 0 && cr < n) ? pg_arena_for_char(cr) : -1;
        in.round = 0;
        in.rounds = 1;
        in.series_l = g->games_l;
        in.series_r = g->games_r;
        series_n = pg_opt_get(g, PG_OPT_SERIES);
        in.wins_needed = (series_n > 1) ? (series_n + 1) / 2 : 0;
        in.score_l = g->score_l;
        in.score_r = g->score_r;
        pg_crowd_compute(&in, &out);
        t = out.intensity;
        share = out.share_l;
    }
    if (g->phase == PG_PHASE_PAUSE || g->phase == PG_PHASE_OVER) t *= 0.5f;
    else if (g->phase != PG_PHASE_PLAY) t = 0.0f;
    if (sfx_gain <= 0.0f) {
        t = 0.0f;
        g->crowd_gain = 0.0f;
    } else {
        t *= sfx_gain * kCrowdCeil;
    }
    /* share_l élevé : un peu plus à gauche. Écart plafonné à ±0,15. */
    share = (0.5f - share) * 0.30f;
    if (share > 0.15f) share = 0.15f;
    if (share < -0.15f) share = -0.15f;
    *target = t;
    *pan = share;
}

/* ---------------------------------------------------------------- rendu */

void pg_audio_render(PgGame *g, int sample_rate, int frames) {
    unsigned wr, rd, used, room, i, idx;
    int v, on;
    float inv_sr, sfx_gain, mus_gain, crowd_target, crowd_pan, crowd_coeff;
    if (!g || frames <= 0) return;
    if (sample_rate < 8000) sample_rate = 48000;
    inv_sr = 1.0f / (float)sample_rate;
    g->mus_sr = sample_rate;
    wr = atomic_load(&g->audio_wr);
    rd = atomic_load(&g->audio_rd);
    used = (wr - rd) & PG_RING_MASK;
    room = (PG_RING_FRAMES - 1u) - used;
    if ((unsigned)frames > room) frames = (int)room;

    sfx_gain = pg_opt_get(g, PG_OPT_MUTE) ? 0.0f : (float)pg_opt_get(g, PG_OPT_SFX_VOL) / 10.0f;
    on = pg_audio_music_on(g);
    mus_gain = on ? (float)pg_opt_get(g, PG_OPT_MUSIC_VOL) / 10.0f * 0.45f : 0.0f;
    if (g->phase == PG_PHASE_PAUSE) mus_gain *= 0.35f;
    {
        int mus_mode = (g->phase == PG_PHASE_INTRO) ? -2 : pg_world_cur(g);
        if (on && g->mus_world != mus_mode) {
            g->mus_world = mus_mode;
            g->mus_step = 0;
            g->mus_next = g->mus_clock;
        }
    }
    if (g->phase == PG_PHASE_INTRO) {
        int act = pg_intro_act(g);
        if (sfx_gain > 0.0f && g->intro_cue_act != act) {
            g->intro_cue_act = act;
            pg_audio_intro_cue(g, act);
        }
    } else {
        g->intro_cue_act = -1;
    }
    if (!on) {
        for (v = 0; v < PG_MVOICES; v++) g->mvoice[v].on = 0;
        g->mus_world = -1;
    }
    pg_crowd_level(g, sfx_gain, &crowd_target, &crowd_pan);
    crowd_coeff = 1.0f - expf(-inv_sr / 0.10f);

    for (i = 0; i < (unsigned)frames; i++) {
        float l = 0.0f, r = 0.0f;
        if (on && g->phase != PG_PHASE_PAUSE) {
            while (g->mus_clock >= g->mus_next) {
                double len = pg_step_len(g, sample_rate);
                float sw = (g->phase == PG_PHASE_INTRO) ? 0.0f : kTheme[pg_world_cur(g)].swing;
                if (g->phase == PG_PHASE_INTRO) pg_intro_mus_step(g, sample_rate);
                else pg_mus_step(g, sample_rate);
                g->mus_next += len * ((g->mus_step & 1) ? (1.0 - sw) : (1.0 + sw));
                g->mus_step = (g->mus_step + 1) & 0xFFFF;
            }
        }
        if (on) {
            g->mus_clock += 1.0;
            for (v = 0; v < PG_MVOICES; v++) pg_voice_mix(&g->mvoice[v], inv_sr, mus_gain, &l, &r);
        }
        for (v = 0; v < PG_VOICES; v++) pg_voice_mix(&g->voice[v], inv_sr, sfx_gain, &l, &r);
        /* Lit continu. Gain et cible à 0 : on n'ajoute rien (silence exact). */
        if (!(g->crowd_gain == 0.0f && crowd_target == 0.0f)) {
            float n, s, lp;
            if (g->crowd_ns == 0u) g->crowd_ns = 0xC0A0D001u;
            g->crowd_ns ^= g->crowd_ns << 13;
            g->crowd_ns ^= g->crowd_ns >> 17;
            g->crowd_ns ^= g->crowd_ns << 5;
            n = (float)(g->crowd_ns & 0xFFFFu) / 32767.5f - 1.0f;
            g->crowd_lp += 0.12f * (n - g->crowd_lp);
            lp = g->crowd_lp;
            g->crowd_hp += inv_sr * 1.7f;
            if (g->crowd_hp >= 1.0f) g->crowd_hp -= 1.0f;
            g->crowd_gain += (crowd_target - g->crowd_gain) * crowd_coeff;
            if (g->crowd_gain < 1.0e-6f && crowd_target < 1.0e-6f) g->crowd_gain = 0.0f;
            s = lp * 1.35f;
            s *= 0.82f + 0.18f * sinf(6.28318530718f * g->crowd_hp);
            s *= g->crowd_gain;
            l += s * (crowd_pan > 0.0f ? 1.0f - crowd_pan : 1.0f);
            r += s * (crowd_pan < 0.0f ? 1.0f + crowd_pan : 1.0f);
        }
        if (l > 1.0f) l = 1.0f;
        if (l < -1.0f) l = -1.0f;
        if (r > 1.0f) r = 1.0f;
        if (r < -1.0f) r = -1.0f;
        idx = ((wr + i) & PG_RING_MASK) * 2u;
        g->ring[idx] = l;
        g->ring[idx + 1u] = r;
    }
    atomic_store(&g->audio_wr, wr + (unsigned)frames);
}

float pg_audio_beat(PgGame *g) {
    double spb, played, ph;
    if (!g || g->mus_sr < 8000 || !pg_audio_music_on(g)) return 0.0f;
    spb = (double)g->mus_sr * 60.0 / (double)pg_cur_bpm(g);
    played = g->mus_clock - (double)pg_audio_queued(g);
    if (played < 0.0) played = 0.0;
    ph = fmod(played, spb) / spb;
    ph = 1.0 - ph;
    return (float)(ph * ph * ph);
}

int pg_audio_read(PgGame *g, float *interleaved_stereo, int frames) {
    unsigned wr, rd, have, i, idx, got;
    if (!interleaved_stereo || frames <= 0) return 0;
    if (!g) {
        for (i = 0; i < (unsigned)frames * 2u; i++) interleaved_stereo[i] = 0.0f;
        return frames;
    }
    wr = atomic_load(&g->audio_wr);
    rd = atomic_load(&g->audio_rd);
    have = (wr - rd) & PG_RING_MASK;
    got = have;
    if (got > (unsigned)frames) got = (unsigned)frames;
    for (i = 0; i < got; i++) {
        idx = ((rd + i) & PG_RING_MASK) * 2u;
        interleaved_stereo[i * 2u] = g->ring[idx];
        interleaved_stereo[i * 2u + 1u] = g->ring[idx + 1u];
    }
    for (i = got; i < (unsigned)frames; i++) {
        interleaved_stereo[i * 2u] = 0.0f;
        interleaved_stereo[i * 2u + 1u] = 0.0f;
    }
    atomic_store(&g->audio_rd, rd + got);
    return (int)got;
}

int pg_audio_queued(PgGame *g) {
    unsigned wr, rd;
    if (!g) return 0;
    wr = atomic_load(&g->audio_wr);
    rd = atomic_load(&g->audio_rd);
    return (int)((wr - rd) & PG_RING_MASK);
}
