/* Intégration / cœur : Master-Bait — anneau audio, quatre bus, musique procédurale.
 *
 * Aucun fichier audio, aucun échantillon : tout est synthétisé ici.
 * L'intro « Krackhead Productions » est synthétisée ici pendant PG_PHASE_INTRO
 * (nappe 114 s, même contrat que AudioDirector.swift) pour que Windows et Linux
 * l'entendent aussi. Le Mac ne la rejoue pas une seconde fois.
 *
 * Quatre bus, sommés dans l'anneau stéréo :
 *   1. SFX — impacts de jeu. Raquette = cire concassée (choc sourd + bruit
 *      étouffé). Mur / sol / plafond = verre (bruit brillant + tintement).
 *      Les impacts HIT plafonnent vers 0,45.
 *   2. Musique — deux platines (deck A / B), crossfade equal-power au
 *      changement de monde, rampe de gain par échantillon. Le bus est
 *      atténué puis limité en douceur vers 0,40 : pas d'écrêtage plat.
 *      La sourdine retombe à zéro exact, sans traîne.
 *   3. Foule — plusieurs couches décorrélées, sans fichier :
 *      lit lointain (deux bruits indépendants, gauche et droite),
 *      syllabes à formants de voyelles, cris / claps / sifflets rares.
 *      Le pays change le rythme et les voyelles, pas une boucle.
 *      Le gain du lit plafonne à 0,16 ; le limiteur d'échantillons
 *      ne s'enclenche qu'au-dessus de 0,30, donc presque jamais.
 *   4. Voix — cris des 30 personnages (côté du frappeur) et répliques
 *      synthétiques de l'arbitre Ozzy (personnage du jeu, pas une voix réelle).
 *
 * A1 : en pause le séquenceur et l'horloge sont gelés ensemble. À la reprise
 * on recale la prochaine double-croche, sans rejouer le temps manqué.
 * A10 : pg_audio_capture lit rally / vitesse / balle de jeu / balle de match /
 * remontée avant que pg_rally_point remette le rallye à zéro.
 * A13 : le tempo passe par pg_audio_bpm.
 *
 * Effets historiques (voix « voice ») :
 *   PG_EVT_HIT a = 0/1 : raquette, panoramique selon le côté
 *   PG_EVT_HIT a = 2   : mur / sol / plafond
 *   PG_EVT_SCORE       : glissando montant (triangle)
 *   PG_EVT_GAMEOVER    : chute grave (dent de scie + carré)
 *
 * Musique coupée pendant l'intro, plus douce en pause ; volumes et sourdine
 * viennent des options. Sons d'interface : voix d'effet (SFX_VOL, sourdine).
 * Sans voix active (intro, aucun évènement), le rendu est du silence exact.
 * pg_audio_trigger et pg_audio_render : même fil. Seule pg_audio_read peut
 * tourner sur le fil audio.
 * Latence de lecture : le client macOS tient des tampons de 512 trames et
 * un anneau d'environ rate/20 (< 60 ms). Le cœur ne choisit pas ce tampon. */
#include "internal.h"

#include <math.h>
#include <string.h>

static float pg_soft_clip(float x, float knee, float ceiling);

static void (*g_sfx_event)(int type, int a, int b);
static void (*g_sfx_ui)(int kind);
static void (*g_sfx_nibbles)(int kind);
static unsigned g_sfx_replace;
static int g_intro_clip_playing;

void pg_audio_set_sfx_hooks(void (*event_fn)(int type, int a, int b),
                            void (*ui_fn)(int kind),
                            void (*nibbles_fn)(int kind)) {
    g_sfx_event = event_fn;
    g_sfx_ui = ui_fn;
    g_sfx_nibbles = nibbles_fn;
}

void pg_audio_set_sfx_replace(int slot, int on) {
    if (slot < 0 || slot >= PG_SFX_REP_COUNT) return;
    if (on) g_sfx_replace |= 1u << slot;
    else g_sfx_replace &= ~(1u << slot);
}

static int pg_sfx_replaced(int slot) {
    if (slot < 0 || slot >= PG_SFX_REP_COUNT) return 0;
    return (g_sfx_replace & (1u << slot)) != 0;
}

void pg_audio_set_intro_clip_playing(int on) {
    g_intro_clip_playing = on ? 1 : 0;
}

enum { PG_WAVE_SINE = 0, PG_WAVE_SQUARE, PG_WAVE_TRI, PG_WAVE_SAW, PG_WAVE_NOISE, PG_WAVE_HNOISE, PG_WAVE_PULSE };
enum { PG_ENV_PERC = 0, PG_ENV_PAD = 1, PG_ENV_PLUCK = 2 };
#define PG_DECK_N (PG_MVOICES / 2)
#define PG_CROWD_CAP 0.16f  /* plafond du gain lissé, pas le plafond d'échantillon */
#define PG_CROWD_KNEE 0.62f /* le lit vivant reste en dessous : limiteur au repos */
#define PG_CROWD_CEIL 0.74f
#define PG_CROWD_MAKEUP 14.5f /* lit plein (gain 0,08) vers −20 LUFS, sous le genou */
#define PG_MUSIC_TRIM 0.50f
#define PG_MUSIC_KNEE 0.30f
#define PG_MUSIC_CEIL 0.40f
#define PG_MASTER_KNEE 0.70f
#define PG_MASTER_CEIL 0.90f /* sous 0,95 : le test des lits exige |échantillon| <= 0,96 */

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
    /* Un bruit déjà en cours garde son pôle : le remettre à zéro fait un clic. */
    int keep_lp = vo->on &&
        (wave == PG_WAVE_NOISE || wave == PG_WAVE_HNOISE) &&
        (vo->wave == PG_WAVE_NOISE || vo->wave == PG_WAVE_HNOISE);
    float lp = keep_lp ? vo->lp : 0.0f;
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
    vo->lp = lp;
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

/* Sifflet d'arbitre (Ozzy) : deux sinus proches qui battent, côté filet à droite.
 * Gains modestes (0,10 / 0,08) pour rester sous le genou du limiteur (#80)
 * et sous le masterLimit d'AudioDirector.swift. */
static void pg_ozzy_whistle(PgGame *g, float dur) {
    if (!g || !pg_opt_get(g, PG_OPT_CAMEO_OZZY)) return;
    pg_voice_set(pg_pick(g->voice, PG_VOICES), PG_WAVE_SINE, PG_ENV_PAD, 2950.0f, 2900.0f, dur, 0.10f, 0.35f, 0.004f);
    pg_voice_set(pg_pick(g->voice, PG_VOICES), PG_WAVE_SINE, PG_ENV_PAD, 3010.0f, 2965.0f, dur, 0.08f, 0.35f, 0.004f);
    g->ozzy_whistle_n++;
}

static void pg_mus_bank(PgVoice *bank, int wave, int env, float f0, float f1, float dur, float gain, float pan, float attack) {
    pg_voice_set(pg_pick(bank, PG_DECK_N), wave, env, f0, f1, dur, gain, pan, attack);
}

static void pg_crowd_locals(const PgGame *g, int *local_l, int *local_r) {
    const char *host, *sl, *sr;
    int cl, cr, n, al, ar;
    *local_l = 0;
    *local_r = 0;
    if (!g) return;
    host = pg_arena_country_code(pg_arena_current(g));
    cl = pg_char_id(g, PG_SIDE_LEFT);
    cr = pg_char_id(g, PG_SIDE_RIGHT);
    n = pg_char_count();
    al = (cl >= 0 && cl < n) ? pg_arena_for_char(cl) : -1;
    ar = (cr >= 0 && cr < n) ? pg_arena_for_char(cr) : -1;
    sl = pg_arena_country_code(al);
    sr = pg_arena_country_code(ar);
    if (!host || !host[0]) return;
    if (sl && sl[0] && strcmp(host, sl) == 0) *local_l = 1;
    if (sr && sr[0] && strcmp(host, sr) == 0) *local_r = 1;
}

void pg_audio_capture(PgGame *g, int type, int a, int b) {
    int prev_l, prev_r, need, win_l, win_r;
    float sp;
    if (!g) return;
    prev_l = g->score_l;
    prev_r = g->score_r;
    /* Le score du point est déjà compté : on décrit l'échange qui vient de se jouer. */
    if ((type == PG_EVT_SCORE || type == PG_EVT_GAMEOVER) && b > 0) {
        if (a == PG_SIDE_LEFT) prev_l = b - 1;
        else if (a == PG_SIDE_RIGHT) prev_r = b - 1;
    }
    sp = sqrtf(g->ball_vel[0] * g->ball_vel[0] + g->ball_vel[1] * g->ball_vel[1] + g->ball_vel[2] * g->ball_vel[2]);
    if (!isfinite(sp)) sp = 0.0f;
    win_l = pg_rules_is_win(g, prev_l + 1, prev_r);
    win_r = pg_rules_is_win(g, prev_r + 1, prev_l);
    need = pg_series_needed(g);
    if (need < 1) need = 1;
    g->aud_rally = g->rally;
    g->aud_speed = sp;
    g->aud_game_point = (win_l || win_r) ? 1 : 0;
    g->aud_match_point = ((win_l && g->games_l + 1 >= need) || (win_r && g->games_r + 1 >= need)) ? 1 : 0;
    g->aud_comeback = (prev_r - prev_l >= 3 || prev_l - prev_r >= 3) ? 1 : 0;
    g->aud_have = 1;
}

/* Cri du personnage qui frappe. Court, panoramiqué, sous le choc de 0,45. */
static void pg_cry(PgGame *g, int side) {
    int id, n;
    float pan, f, g0;
    const PgCharInfo *info;
    if (!g || (side != PG_SIDE_LEFT && side != PG_SIDE_RIGHT)) return;
    id = pg_char_id(g, side);
    n = pg_char_count();
    if (id < 0 || id >= n) id = 0;
    info = pg_char_get(id);
    pan = side == PG_SIDE_LEFT ? -0.62f : 0.62f;
    f = 196.0f + (float)((id * 53) % 280);
    if (info && info->body.height > 1.02f) f *= 0.82f;
    g0 = (g->aud_have && g->aud_rally >= 6) ? 0.15f : 0.11f;
    pg_voice_set(pg_pick(g->vvoice, 4), PG_WAVE_SAW, PG_ENV_PERC, f, f * 0.55f, 0.16f, g0, pan, 0.003f);
    pg_voice_set(pg_pick(g->vvoice, 4), PG_WAVE_SINE, PG_ENV_PERC, f * 2.02f, f * 1.40f, 0.12f, g0 * 0.45f, pan, 0.003f);
}

/* Arbitre Ozzy (personnage du jeu) : aboiement synthétique, pas une voix réelle. */
static void pg_ozzy(PgGame *g, float gain) {
    float f, g2;
    if (!g || gain <= 0.0f || !pg_opt_get(g, PG_OPT_CAMEO_OZZY)) return;
    f = 110.0f;
    if (g->aud_have) {
        if (g->aud_match_point) f = 90.0f;
        else if (g->aud_game_point) f = 128.0f;
        else if (g->aud_comeback) f = 146.0f;
        else if (g->aud_rally >= 8) f = 136.0f;
    }
    g2 = gain;
    if (g->aud_have && g->aud_match_point) g2 *= 1.15f;
    if (g2 > 0.14f) g2 = 0.14f;
    pg_voice_set(pg_pick(g->vvoice, 4), PG_WAVE_SAW, PG_ENV_PERC, f, f * 0.72f, 0.32f, g2, 0.0f, 0.006f);
    pg_voice_set(pg_pick(g->vvoice, 4), PG_WAVE_NOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.10f, g2 * 0.30f, 0.0f, 0.003f);
}

static void pg_crowd_mouth(PgGame *g, int kind, float pan, float gain, float sr);

/* Réaction de foule : une bouche (cri + clap), pas un bruit blanc brillant.
 * Deux créneaux suffisaient à se voler la voix et à recommencer le même souffle. */
static void pg_crowd_react(PgGame *g, int side) {
    float inten, gain, pan;
    int ll, lr;
    float sr;
    if (!g || g->phase != PG_PHASE_PLAY) return;
    inten = g->crowd_have ? g->crowd_ext.intensity : 0.0f;
    if (inten < 0.02f) return;
    pg_crowd_locals(g, &ll, &lr);
    pan = (side == PG_SIDE_LEFT) ? -0.55f : 0.55f;
    gain = 0.42f * inten;
    if ((side == PG_SIDE_LEFT && ll) || (side == PG_SIDE_RIGHT && lr)) gain *= 1.20f;
    if (gain > 1.4f) gain = 1.4f;
    sr = (g->mus_sr >= 8000) ? (float)g->mus_sr : 48000.0f;
    pg_crowd_mouth(g, 1, pan, gain, sr);
    pg_crowd_mouth(g, 2, pan * 0.65f, gain * 0.55f, sr);
}

void pg_audio_trigger(PgGame *g, int type, int a, int b) {
    float dur;
    if (!g) return;
    if (g_sfx_event) g_sfx_event(type, a, b);
    switch (type) {
    case PG_EVT_HIT:
        dur = (g->aud_have && g->aud_speed > 16.0f) ? 0.055f : 0.075f;
        if (a == PG_SIDE_LEFT || a == PG_SIDE_RIGHT) {
            float pan = a == PG_SIDE_LEFT ? -0.55f : 0.55f;
            float f0 = a == PG_SIDE_LEFT ? 210.0f : 240.0f;
            /* Cire concassée : choc sourd + bruit étouffé. Gain d'impact ~0,45. */
            if (!pg_sfx_replaced(PG_SFX_REP_HIT_PAD)) {
                pg_voice_start(g, PG_WAVE_TRI, f0, f0 * 0.45f, dur, 0.45f, pan);
                pg_voice_start(g, PG_WAVE_NOISE, 1.0f, 1.0f, dur * 0.7f, 0.16f, pan);
            }
            if (b > 0) {
                /* Accent Coup Smash : impact grave supplémentaire, borné sous le limiteur. */
                pg_voice_start(g, PG_WAVE_SAW, f0 * 1.45f, f0 * 0.35f, dur * 1.4f, 0.22f, pan);
            }
            pg_cry(g, a);
        } else if (!(b == 1 ? pg_sfx_replaced(PG_SFX_REP_HIT_TABLE) : pg_sfx_replaced(PG_SFX_REP_HIT_WALL))) {
            /* Fracas sur les côtés de l'arène : impact grave + craquement + résonance panoramique. */
            float pan = (g->court_wid > 0.1f) ? (g->ball[0] / (g->court_wid * 0.5f)) : 0.0f;
            if (pan < -0.9f) pan = -0.9f;
            if (pan > 0.9f) pan = 0.9f;
            pg_voice_start(g, PG_WAVE_TRI, 160.0f, 64.0f, 0.13f, 0.44f, pan);
            pg_voice_start(g, PG_WAVE_HNOISE, 1.0f, 1.0f, 0.10f, 0.34f, pan);
            pg_voice_start(g, PG_WAVE_TRI, 940.0f, 420.0f, 0.10f, 0.24f, pan);
        }
        break;
    case PG_EVT_SCORE:
        if (!pg_sfx_replaced(PG_SFX_REP_SCORE))
            pg_voice_start(g, PG_WAVE_TRI, 440.0f, 880.0f, 0.32f, 0.30f, a == PG_SIDE_LEFT ? -0.4f : 0.4f);
        if (g->aud_have && g->aud_match_point) {
            if (g->crowd_cheer < 0.95f) g->crowd_cheer = 0.95f;
        } else if (g->aud_have && g->aud_game_point) {
            if (g->crowd_cheer < 0.82f) g->crowd_cheer = 0.82f;
        } else if (g->crowd_cheer < 0.65f) {
            g->crowd_cheer = 0.65f;
        }
        pg_ozzy(g, 0.10f);
        pg_crowd_react(g, a);
        break;
    case PG_EVT_GAMEOVER:
        if (!pg_sfx_replaced(PG_SFX_REP_GAMEOVER)) {
            pg_voice_start(g, PG_WAVE_SAW, 330.0f, 80.0f, 0.90f, 0.20f, 0.0f);
            pg_voice_start(g, PG_WAVE_SQUARE, 165.0f, 55.0f, 0.90f, 0.10f, 0.0f);
        }
        g->crowd_cheer = 1.0f;
        pg_ozzy(g, 0.12f);
        pg_crowd_react(g, a);
        /* Fin de match : un sifflet, via le même crochet UI que les clients. */
        pg_audio_ui(g, PG_AUD_OZZY_WHISTLE);
        break;
    default:
        break;
    }
}

void pg_audio_nibbles(PgGame *g, int kind) {
    if (!g) return;
    if (g_sfx_nibbles) g_sfx_nibbles(kind);
    switch (kind) {
    case PG_AUD_NIB_EAT:
        if (pg_sfx_replaced(PG_SFX_REP_NIB_EAT)) break;
        /* Cri aigu de chauve-souris + petit claquement. */
        pg_voice_start(g, PG_WAVE_SQUARE, 1480.0f, 2360.0f, 0.070f, 0.16f, 0.12f);
        pg_voice_start(g, PG_WAVE_SINE, 2960.0f, 1880.0f, 0.055f, 0.09f, -0.08f);
        pg_voice_start(g, PG_WAVE_HNOISE, 1.0f, 1.0f, 0.040f, 0.10f, 0.0f);
        break;
    case PG_AUD_NIB_DIE:
        if (pg_sfx_replaced(PG_SFX_REP_NIB_DIE)) break;
        /* Choc sourd, chute, verre du plexiglas. */
        pg_voice_start(g, PG_WAVE_SAW, 220.0f, 48.0f, 0.42f, 0.22f, 0.0f);
        pg_voice_start(g, PG_WAVE_TRI, 140.0f, 36.0f, 0.38f, 0.16f, 0.0f);
        pg_voice_start(g, PG_WAVE_HNOISE, 1.0f, 1.0f, 0.16f, 0.18f, 0.18f);
        pg_voice_start(g, PG_WAVE_SQUARE, 90.0f, 40.0f, 0.28f, 0.08f, -0.12f);
        break;
    case PG_AUD_NIB_LEVEL:
        if (pg_sfx_replaced(PG_SFX_REP_NIB_LEVEL)) break;
        /* Arpège montant, trois notes, puis octave. */
        pg_voice_start(g, PG_WAVE_TRI, 523.25f, 523.25f, 0.14f, 0.16f, -0.20f);
        pg_voice_start(g, PG_WAVE_TRI, 659.25f, 659.25f, 0.16f, 0.15f, 0.00f);
        pg_voice_start(g, PG_WAVE_TRI, 783.99f, 783.99f, 0.18f, 0.15f, 0.20f);
        pg_voice_start(g, PG_WAVE_SINE, 1046.50f, 1046.50f, 0.28f, 0.12f, 0.0f);
        break;
    case PG_AUD_NIB_INTRO:
        /* Jingle d'intro : quinte grave, tierce, octave, souffle court. */
        pg_voice_start(g, PG_WAVE_SAW, 110.00f, 146.83f, 0.55f, 0.14f, 0.0f);
        pg_voice_start(g, PG_WAVE_TRI, 220.00f, 329.63f, 0.48f, 0.13f, -0.18f);
        pg_voice_start(g, PG_WAVE_SQUARE, 440.00f, 659.25f, 0.36f, 0.10f, 0.18f);
        pg_voice_start(g, PG_WAVE_SINE, 880.00f, 1174.66f, 0.42f, 0.09f, 0.0f);
        pg_voice_start(g, PG_WAVE_NOISE, 1.0f, 1.0f, 0.12f, 0.07f, 0.0f);
        break;
    default:
        break;
    }
}

void pg_audio_ui(PgGame *g, int kind) {
    if (!g) return;
    if (g_sfx_ui) g_sfx_ui(kind);
    switch (kind) {
    case PG_AUD_MENU_MOVE:
        /* Bip d'accent (880 Hz, 40 ms) coupé. Les autres sons d'interface restent. */
        break;
    case PG_AUD_MENU_OK:
        if (!pg_sfx_replaced(PG_SFX_REP_MENU_OK))
            pg_voice_start(g, PG_WAVE_SQUARE, 660.0f, 880.0f, 0.080f, 0.14f, 0.0f);
        break;
    case PG_AUD_MENU_BACK:
        if (!pg_sfx_replaced(PG_SFX_REP_MENU_BACK))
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
        if (!pg_sfx_replaced(PG_SFX_REP_SERVE_GO)) {
            pg_voice_start(g, PG_WAVE_SQUARE, 783.99f, 783.99f, 0.22f, 0.18f, 0.0f);
            pg_voice_start(g, PG_WAVE_SINE, 1046.50f, 1046.50f, 0.22f, 0.10f, 0.0f);
        }
        break;
    case PG_AUD_BRIEF:
        pg_voice_start(g, PG_WAVE_TRI, 700.0f, 700.0f, 0.060f, 0.10f, 0.0f);
        break;
    case PG_AUD_OZZY_WHISTLE:
        pg_ozzy_whistle(g, 0.85f);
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
        /* Coup d'envoi du match seulement : un sifflet, pas à chaque service suivant. */
        if (g->ozzy_kick_pending) {
            g->ozzy_kick_pending = 0;
            pg_audio_ui(g, PG_AUD_OZZY_WHISTLE);
        }
        return;
    }
    if (prev_ms > 1000 && new_ms <= 1000)
        pg_audio_ui(g, PG_AUD_SERVE_1);
    else if (prev_ms > 1500 && new_ms <= 1500)
        pg_audio_ui(g, PG_AUD_SERVE_2);
}

/* Bruit blanc sur 24 bits de mantisse. Le masque 16 bits ancien sonnait granuleux. */
static float pg_white(uint32_t *ns, uint32_t seed) {
    uint32_t x = *ns;
    if (x == 0u) x = seed ? seed : 0xC0FFEE01u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0u) x = seed ? seed : 0xC0FFEE01u;
    *ns = x;
    return ((float)(x >> 8) * (1.0f / 8388608.0f)) - 1.0f;
}

/* PolyBLEP : adoucit le saut d'une dent de scie / carré (repliement = bourdonnement). */
static float pg_polyblep(float t, float dt) {
    if (!(dt > 0.0f)) return 0.0f;
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static float pg_wave(PgVoice *vo, float dt) {
    float x = (float)(vo->phase - floor(vo->phase));
    if (dt > 0.5f) dt = 0.5f;
    switch (vo->wave) {
    case PG_WAVE_SQUARE: {
        float t2 = x + 0.5f;
        if (t2 >= 1.0f) t2 -= 1.0f;
        return (x < 0.5f ? 1.0f : -1.0f) + pg_polyblep(x, dt) - pg_polyblep(t2, dt);
    }
    case PG_WAVE_PULSE: {
        float edge = x - 0.25f;
        if (edge < 0.0f) edge += 1.0f;
        return (x < 0.25f ? 1.0f : -0.6f) + pg_polyblep(x, dt) * 0.8f - pg_polyblep(edge, dt) * 0.8f;
    }
    case PG_WAVE_TRI: return 4.0f * fabsf(x - 0.5f) - 1.0f;
    case PG_WAVE_SAW: return (2.0f * x - 1.0f) - pg_polyblep(x, dt);
    case PG_WAVE_NOISE:
    case PG_WAVE_HNOISE: {
        float n = pg_white(&vo->ns, 0x12345u);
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
    float t, f, dt, s;
    if (!vo->on) return;
    t = vo->age / vo->dur;
    if (t >= 1.0f) { vo->on = 0; return; }
    f = vo->f0 + (vo->f1 - vo->f0) * (vo->env == PG_ENV_PERC && vo->wave == PG_WAVE_SINE ? sqrtf(t) : t);
    dt = f * inv_sr;
    vo->phase += (double)dt;
    if (vo->phase >= 1.0) vo->phase -= floor(vo->phase);
    s = pg_wave(vo, dt) * pg_env(vo, t) * vo->gain * gain;
    *l += s * (vo->pan > 0.0f ? 1.0f - vo->pan : 1.0f);
    *r += s * (vo->pan < 0.0f ? 1.0f + vo->pan : 1.0f);
    vo->age += inv_sr;
}

/* Nappe d'intro 114 s : même formule que AudioDirector.introBed. */
static float pg_intro_bed(float t) {
    const float tau = 6.2831853f;
    float fade_in = t / 0.8f;
    float rise = t / 90.0f;
    float body, pad, breathe, s;
    if (fade_in < 0.0f) fade_in = 0.0f;
    if (fade_in > 1.0f) fade_in = 1.0f;
    if (rise > 1.0f) rise = 1.0f;
    body = 0.040f + 0.028f * rise;
    pad = sinf(t * 36.71f * tau) * 0.62f
        + sinf(t * 55.00f * tau + 0.35f) * 0.28f
        + sinf(t * 73.42f * tau + 1.1f) * 0.12f;
    breathe = 0.82f + 0.18f * sinf(t * 0.11f * tau);
    s = pad * breathe * body;
    if (t > 111.5f) {
        float u = (114.0f - t) / 2.5f;
        if (u < 0.0f) u = 0.0f;
        s *= 0.35f + 0.65f * u;
    }
    s = pg_soft_clip(s, 0.07f, 0.09f);
    return s * fade_in;
}

static void pg_intro_mix(const PgGame *g, float t, float *l, float *r) {
    float vol, bed;
    if (!g || pg_opt_get(g, PG_OPT_MUTE)) return;
    vol = (float)pg_opt_get(g, PG_OPT_MUSIC_VOL) / 10.0f;
    if (!(vol > 0.0f)) return;
    bed = pg_intro_bed(t) * vol;
    *l += bed;
    *r += bed * 0.94f;
    if (pg_intro_line(g) == 0) {
        float u = pg_intro_shot_unit(g);
        if (u >= 0.34f && u < 0.58f) {
            float k = (u - 0.34f) / 0.24f;
            float env = (1.0f - k) * (1.0f - k);
            float n1 = sinf(t * 14200.0f) * sinf(t * 6100.0f);
            float n2 = sinf(t * 9800.0f + 1.1f) * cosf(t * 4300.0f);
            float crack = (n1 * 0.55f + n2 * 0.45f) * 0.38f * env * vol;
            *l += crack;
            *r += crack * 0.95f;
        }
        if (u >= 0.38f && u < 0.66f) {
            float w = (u - 0.38f) / 0.28f;
            float bell = sinf(w * 3.14159265f);
            float freq = 2600.0f - 1500.0f * w;
            float whistle = sinf(t * freq * 6.2831853f) * 0.22f * bell;
            float air = sinf(t * 5300.0f) * cosf(t * 2100.0f) * 0.28f * bell;
            float s = (whistle + air) * vol;
            *l += s * 0.08f;
            *r += s * 0.85f;
        }
    }
}

/* ---------------------------------------------------------------- séquenceur */

int pg_audio_music_on(const PgGame *g) {
    if (!g) return 0;
    /* La musique de menu reste coupée pendant l'intro : la nappe d'intro
     * est mixée à part, calée sur pg_intro_elapsed_ms. */
    if (g->phase == PG_PHASE_INTRO) return 0;
    if (pg_opt_get(g, PG_OPT_MUTE)) return 0;
    return pg_opt_get(g, PG_OPT_MUSIC_VOL) > 0;
}

static int pg_world_cur(const PgGame *g) {
    int w = pg_opt_get(g, PG_OPT_WORLD);
    return (w >= 0 && w < PG_WORLD_COUNT) ? w : 0;
}

float pg_audio_bpm(const PgGame *g) {
    if (!g) return 120.0f;
    return pg_world_bpm(pg_world_cur(g));
}

void pg_audio_set_external_music(PgGame *g, int on) {
    if (!g) return;
    g->music_ext = on ? 1 : 0;
    if (g->music_ext) g->mus_smooth = 0.0f;
}

static double pg_step_len_w(int world, int sr) {
    float bpm = pg_world_bpm(world);
    if (!(bpm >= 30.0f)) bpm = pg_audio_bpm(NULL);
    return (double)sr * 60.0 / (double)bpm / 4.0;
}

static void pg_mus_step_deck(PgGame *g, int sr, int deck) {
    int w = g->deck_world[deck];
    const PgTheme *t;
    int s, bar, deg;
    uint16_t bit;
    float step_s, dg;
    PgVoice *bank;
    if (w < 0 || w >= PG_WORLD_COUNT) return;
    t = &kTheme[w];
    bank = g->mvoice + deck * PG_DECK_N;
    s = g->deck_step[deck] & 15;
    bar = g->deck_step[deck] >> 4;
    deg = t->prog[bar & 3];
    bit = (uint16_t)(0x8000u >> s);
    step_s = (float)(pg_step_len_w(w, sr) / (double)sr);
    dg = t->drum_gain;

    if (t->kick & bit) pg_mus_bank(bank, PG_WAVE_SINE, PG_ENV_PERC, 150.0f, 42.0f, 0.24f, 0.55f * dg, 0.0f, 0.001f);
    if (t->snare & bit) {
        pg_mus_bank(bank, PG_WAVE_NOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.16f, 0.22f * dg, 0.05f, 0.001f);
        pg_mus_bank(bank, PG_WAVE_TRI, PG_ENV_PERC, 210.0f, 160.0f, 0.08f, 0.16f * dg, 0.0f, 0.001f);
    }
    if (t->hat & bit) pg_mus_bank(bank, PG_WAVE_HNOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.035f, 0.14f * dg, 0.25f, 0.001f);
    if (t->ohat & bit) pg_mus_bank(bank, PG_WAVE_HNOISE, PG_ENV_PERC, 1.0f, 1.0f, 0.20f, 0.10f * dg, -0.25f, 0.001f);

    /* Basse */
    if (t->bass & bit) {
        int n = pg_scale_note(t, deg) - 24;
        if (t->bass_oct && (s & 1)) n += 12;
        pg_mus_bank(bank, t->bass_wave, PG_ENV_PLUCK, pg_midi_hz(n), pg_midi_hz(n), step_s * 1.8f, t->bass_gain, 0.0f, 0.003f);
    }
    /* Nappe : accord (fondamentale, tierce, quinte) sur toute la mesure. */
    if (s == 0) {
        int k;
        for (k = 0; k < 3; k++) {
            int n = pg_scale_note(t, deg + 2 * k) - 12 + (k == 2 ? 0 : 0);
            pg_mus_bank(bank, t->pad_wave, PG_ENV_PAD, pg_midi_hz(n), pg_midi_hz(n), step_s * 16.0f, t->pad_gain,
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
            pg_mus_bank(bank, t->lead_wave, PG_ENV_PLUCK, pg_midi_hz(n), pg_midi_hz(n), len, t->lead_gain,
                   ((float)((h >> 20) % 5) - 2.0f) * 0.15f, 0.004f);
        }
    }
}

static float pg_eq_gain(float xf, int deck) {
    float t = xf;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    t *= 1.57079632679f;
    return deck == 0 ? cosf(t) : sinf(t);
}

static void pg_deck_follow(PgGame *g) {
    int w = pg_world_cur(g);
    int cur = g->deck_tgt & 1;
    int other;
    g->deck_tgt = cur;
    if (g->deck_world[cur] < 0) {
        g->deck_world[cur] = w;
        g->deck_step[cur] = 0;
        g->deck_next[cur] = g->mus_clock;
        g->deck_xf = (float)cur;
        return;
    }
    if (g->deck_world[cur] == w) return;
    other = 1 - cur;
    g->deck_world[other] = w;
    g->deck_step[other] = 0;
    g->deck_next[other] = g->mus_clock;
    memset(g->mvoice + other * PG_DECK_N, 0, sizeof(PgVoice) * (size_t)PG_DECK_N);
    g->deck_tgt = other;
}

/* Au plus deux doubles-croches par échantillon, puis on jette le retard (A1). */
static void pg_deck_run(PgGame *g, int deck, int sr) {
    int guard = 0;
    int w;
    if (deck < 0 || deck > 1) return;
    w = g->deck_world[deck];
    if (w < 0 || w >= PG_WORLD_COUNT) return;
    while (g->mus_clock >= g->deck_next[deck] && guard < 2) {
        double len = pg_step_len_w(w, sr);
        float sw = kTheme[w].swing;
        pg_mus_step_deck(g, sr, deck);
        g->deck_next[deck] += len * ((g->deck_step[deck] & 1) ? (1.0 - (double)sw) : (1.0 + (double)sw));
        g->deck_step[deck] = (g->deck_step[deck] + 1) & 0xFFFF;
        guard++;
    }
    if (guard == 2 && g->mus_clock > g->deck_next[deck]) g->deck_next[deck] = g->mus_clock;
}

/* ---------------------------------------------------------------- foule */

void pg_audio_set_crowd_sides(PgGame *g, int host, int arena_l, int arena_r) {
    if (!g) return;
    g->crowd_sides = 1;
    g->crowd_host = host;
    g->crowd_al = arena_l;
    g->crowd_ar = arena_r;
}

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

static void pg_crowd_fill_in(PgGame *g, PgCrowdIn *in) {
    int cl, cr, n, series_n;
    memset(in, 0, sizeof(*in));
    if (!g) return;
    cl = pg_char_id(g, PG_SIDE_LEFT);
    cr = pg_char_id(g, PG_SIDE_RIGHT);
    n = pg_char_count();
    in->host_arena = pg_arena_current(g);
    in->discipline = pg_crowd_discipline_for_model(pg_opt_get(g, PG_OPT_PADDLE_MODEL));
    in->arena_l = (cl >= 0 && cl < n) ? pg_arena_for_char(cl) : -1;
    in->arena_r = (cr >= 0 && cr < n) ? pg_arena_for_char(cr) : -1;
    in->round = 0;
    in->rounds = 1;
    in->series_l = g->games_l;
    in->series_r = g->games_r;
    series_n = pg_opt_get(g, PG_OPT_SERIES);
    in->wins_needed = (series_n > 1) ? (series_n + 1) / 2 : 0;
    in->score_l = g->score_l;
    in->score_r = g->score_r;
}

/* Intensité cible du lit, déjà multipliée par le volume d'effets et le plafond.
 * Hors jeu : 0. Pause : moitié. Fin de manche : ovation (×1,6).
 * Le camp local pèse 1,35× plus fort que l'adversaire.
 * Clameur des points en plus, à la mesure de la ferveur : une salle muette reste muette. */
static void pg_crowd_level(PgGame *g, float sfx_gain, float *target, float *pan) {
    float t = 0.0f, share = 0.5f, fervor, loud = 1.0f, panShare = 0.5f;
    int host, al, ar;
    PgCrowdIn in;
    const float kCrowdCeil = 0.03f;
    pg_crowd_fill_in(g, &in);
    if (g->crowd_have) {
        t = g->crowd_ext.intensity;
        share = g->crowd_ext.share_l;
    } else {
        PgCrowdOut out;
        pg_crowd_compute(&in, &out);
        t = out.intensity;
        share = out.share_l;
    }
    fervor = t;
    if (g->crowd_sides) {
        host = g->crowd_host;
        al = g->crowd_al;
        ar = g->crowd_ar;
    } else {
        host = in.host_arena;
        al = in.arena_l;
        ar = in.arena_r;
    }
    pg_crowd_local_mix(host, al, ar, share, &loud, &panShare);
    t *= loud;
    share = panShare;
    if (g->phase == PG_PHASE_PAUSE) t *= 0.5f;
    else if (g->phase == PG_PHASE_OVER) t = fminf(1.0f, t * 1.6f);
    else if (g->phase != PG_PHASE_PLAY) t = 0.0f;
    if (g->phase == PG_PHASE_PLAY || g->phase == PG_PHASE_OVER) t += g->crowd_cheer * fervor * 1.4f;
    if (sfx_gain <= 0.0f) {
        t = 0.0f;
        g->crowd_gain = 0.0f;
    } else {
        t *= sfx_gain * kCrowdCeil;
    }
    if (t > PG_CROWD_CAP) t = PG_CROWD_CAP;
    /* share_l élevé : un peu plus à gauche. Écart plafonné à ±0,15. */
    share = (0.5f - share) * 0.30f;
    if (share > 0.15f) share = 0.15f;
    if (share < -0.15f) share = -0.15f;
    *target = t;
    *pan = share;
}

/* ---------------------------------------------------------------- rendu */

/* Pôle unique. a est calculé une fois par tampon ; z traverse les tampons. */
static float pg_pole_a(float fc, float inv_sr) {
    float a = 1.0f - expf(-6.28318530718f * fc * inv_sr);
    if (a < 1.0e-5f) a = 1.0e-5f;
    if (a > 0.45f) a = 0.45f;
    return a;
}

static float pg_onepole(float *z, float x, float a) {
    float y = *z + a * (x - *z);
    *z = y;
    return y;
}

/* Linéaire sous le genou, puis tangente hyperbolique vers le plafond.
 * Dérivée continue : pas de palier plat, donc pas de fuzz numérique. */
static float pg_soft_clip(float x, float knee, float ceiling) {
    float ax, span, y;
    if (!(ceiling > knee)) ceiling = knee + 1.0e-3f;
    ax = fabsf(x);
    if (ax <= knee || ax == 0.0f) return x;
    span = ceiling - knee;
    y = knee + span * tanhf((ax - knee) / span);
    if (y > ceiling) y = ceiling;
    return copysignf(y, x);
}

static float pg_dc_block(float x, float *x1, float *y1, float r) {
    float y = x - *x1 + r * (*y1);
    if (!isfinite(y)) y = 0.0f;
    *x1 = x;
    *y1 = y;
    return y;
}

static float pg_urand(uint32_t *s) {
    uint32_t x = *s;
    if (x == 0u) x = 0xC0FFEEu;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0u) x = 0xC0FFEEu;
    *s = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static void pg_flush(float *z) {
    if (*z > -1.0e-20f && *z < 1.0e-20f) *z = 0.0f;
}

/* Passe-bande RBJ. b1 = 0, b2 = -b0. Coefficients figés au départ du grain. */
static void pg_bp_coeff(float fc, float q, float sr, float *a1, float *a2, float *b0) {
    float w, s, c, alpha, a0;
    if (!(sr >= 8000.0f)) sr = 48000.0f;
    if (fc < 80.0f) fc = 80.0f;
    if (fc > sr * 0.45f) fc = sr * 0.45f;
    if (q < 0.4f) q = 0.4f;
    w = 6.28318530718f * fc / sr;
    s = sinf(w);
    c = cosf(w);
    alpha = s / (2.0f * q);
    a0 = 1.0f + alpha;
    *b0 = alpha / a0;
    *a1 = (-2.0f * c) / a0;
    *a2 = (1.0f - alpha) / a0;
}

static float pg_bp_tick(float x, float b0, float a1, float a2, float *z1, float *z2) {
    float y = b0 * x + *z1;
    *z1 = -a1 * y + *z2;
    *z2 = -b0 * x - a2 * y;
    pg_flush(z1);
    pg_flush(z2);
    return y;
}

static int pg_crowd_flavor_of(const PgGame *g) {
    int host;
    const char *cc;
    if (!g) return 0;
    host = g->crowd_sides ? g->crowd_host : pg_arena_current(g);
    cc = pg_arena_country_code(host);
    if (!cc || !cc[0]) return 0;
    if (cc[0] == 'M') return 1;
    if (cc[0] == 'R') return 2;
    if (cc[0] == 'C') return 3;
    return 0;
}

static void pg_crowd_vowel(int flavor, float u, float v, float *f1, float *f2) {
    static const float f1t[5] = {700.0f, 500.0f, 380.0f, 540.0f, 400.0f};
    static const float f2t[5] = {1150.0f, 1760.0f, 2100.0f, 900.0f, 980.0f};
    static const int map[4][4] = {
        {0, 1, 0, 1},
        {0, 0, 3, 0},
        {3, 4, 3, 4},
        {1, 0, 4, 2}
    };
    int k = map[flavor & 3][(int)(u * 3.999f) & 3];
    float scatter = 0.94f + 0.12f * v;
    *f1 = f1t[k] * scatter;
    *f2 = f2t[k] * scatter;
    if (*f2 > 2200.0f) *f2 = 2200.0f;
}

static void pg_mouth_coeff(PgCrowdMouth *m, float sr) {
    float q1 = (m->kind == 2) ? 0.85f : 6.2f;
    float q2 = (m->kind == 1) ? 4.4f : 5.4f;
    pg_bp_coeff(m->f1, q1, sr, &m->a1, &m->a2, &m->b0);
    pg_bp_coeff(m->f2, q2, sr, &m->c1, &m->c2, &m->d0);
}

/* Démarre une bouche, ou refuse si toutes parlent encore fort (pas de coupure sèche). */
static void pg_crowd_mouth(PgGame *g, int kind, float pan, float gain, float sr) {
    PgCrowdMouth *m;
    int i, quiet = -1;
    float worst = 2.0f;
    float u, v;
    if (!g) return;
    if (pan < -1.0f) pan = -1.0f;
    if (pan > 1.0f) pan = 1.0f;
    for (i = 0; i < 8; i++) {
        if (!g->mouth[i].on) { quiet = i; break; }
        if (g->mouth[i].age / g->mouth[i].dur > worst) {
            worst = g->mouth[i].age / g->mouth[i].dur;
            quiet = i;
        }
    }
    if (quiet < 0) return;
    m = &g->mouth[quiet];
    if (m->on && (m->age / m->dur) < 0.45f) return;
    u = pg_urand(&g->crowd_rng);
    v = pg_urand(&g->crowd_rng);
    memset(m, 0, sizeof(*m));
    m->on = 1;
    m->kind = kind;
    m->pan = pan;
    m->gain = gain;
    m->ns = 0x1000u + (uint32_t)(u * 100000.0f) + (uint32_t)kind * 17u;
    if (kind == 2) {
        m->f1 = 1400.0f + 500.0f * u;
        m->f2 = 2200.0f;
        m->dur = 0.045f + 0.02f * v;
        m->attack = 0.004f;
        m->gain *= 0.40f;
    } else if (kind == 3) {
        m->freq = 1650.0f + 420.0f * u;
        m->dur = 0.16f + 0.10f * v;
        m->attack = 0.020f;
        m->gain *= 0.18f;
    } else if (kind == 1) {
        pg_crowd_vowel(g->crowd_flavor, u, v, &m->f1, &m->f2);
        m->f1 *= 0.92f + 0.16f * v;
        m->dur = 0.18f + 0.12f * u;
        m->attack = 0.016f;
        m->gain *= 0.48f;
    } else {
        pg_crowd_vowel(g->crowd_flavor, u, v, &m->f1, &m->f2);
        m->dur = 0.11f + 0.08f * u;
        m->attack = 0.016f;
        m->gain *= 0.34f;
    }
    pg_mouth_coeff(m, sr);
}

static float pg_mouth_sample(PgCrowdMouth *m, float inv_sr) {
    float t, e, n, s, ang;
    if (!m->on) return 0.0f;
    m->age += inv_sr;
    t = m->age / m->dur;
    if (t >= 1.0f) { m->on = 0; return 0.0f; }
    if (m->age < m->attack) e = m->age / m->attack;
    else {
        float u = (m->age - m->attack) / (m->dur - m->attack);
        e = (1.0f - u);
        e *= e;
    }
    if (m->kind == 3) {
        m->phase += (double)m->freq * (double)inv_sr;
        if (m->phase >= 1.0f) m->phase -= 1.0f;
        ang = 6.28318530718f * m->phase;
        s = sinf(ang) * (0.85f + 0.15f * sinf(ang * 0.07f + m->f1));
        return s * e * m->gain;
    }
    n = pg_white(&m->ns, 0xA11CEu);
    if (m->kind == 2) {
        s = pg_bp_tick(n, m->b0, m->a1, m->a2, &m->z1, &m->z2);
        return s * e * m->gain * 1.1f;
    }
    m->lp += 0.18f * (n - m->lp);
    pg_flush(&m->lp);
    s = pg_bp_tick(m->lp, m->b0, m->a1, m->a2, &m->z1, &m->z2) * 1.7f;
    s += pg_bp_tick(n, m->d0, m->c1, m->c2, &m->z3, &m->z4) * 0.85f;
    return s * e * m->gain;
}

static void pg_crowd_refresh_coeff(PgGame *g, float sr) {
    int i;
    if (g->crowd_coeff_sr == sr) return;
    g->crowd_coeff_sr = sr;
    for (i = 0; i < 8; i++) if (g->mouth[i].on) pg_mouth_coeff(&g->mouth[i], sr);
}

void pg_audio_render(PgGame *g, int sample_rate, int frames) {
    unsigned wr, rd, used, room, i, idx;
    int v, on, paused, local_l, local_r;
    float inv_sr, sfx_gain, mus_gain, crowd_target, crowd_pan, crowd_rise, crowd_fall, cheer;
    float a_pink, a_brown, a_f1s, a_f1f, a_f2s, a_f2f, a_room, a_rs, a_rf, dc_r;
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
    if (g->phase == PG_PHASE_INTRO) g->mus_from_intro = 1;
    on = pg_audio_music_on(g);
    /* Bus musique : curseur × 0,42. music_ext le coupe (le client ne l'arme plus). */
    mus_gain = on ? (float)pg_opt_get(g, PG_OPT_MUSIC_VOL) / 10.0f * 0.42f : 0.0f;
    if (g->phase == PG_PHASE_PAUSE) mus_gain *= 0.35f;
    if (g->music_ext) mus_gain = 0.0f;
    paused = (g->phase == PG_PHASE_PAUSE);
    if (paused) {
        g->mus_paused = 1;
    } else if (g->mus_paused) {
        /* A1 : le temps gelé ne se rattrape pas en rafale à la reprise. */
        if (g->mus_clock > g->deck_next[0]) g->deck_next[0] = g->mus_clock;
        if (g->mus_clock > g->deck_next[1]) g->deck_next[1] = g->mus_clock;
        g->mus_paused = 0;
    }
    if (!on) {
        for (v = 0; v < PG_MVOICES; v++) g->mvoice[v].on = 0;
        g->deck_world[0] = g->deck_world[1] = -1;
        g->deck_tgt = 0;
        g->deck_xf = 0.0f;
        g->mus_smooth = 0.0f;
        g->mus_world = -1;
    } else {
        pg_deck_follow(g);
        g->mus_world = pg_world_cur(g);
    }
    pg_crowd_level(g, sfx_gain, &crowd_target, &crowd_pan);
    /* Montée en 30 ms (la clameur suit le point), retombée en 100 ms. */
    crowd_rise = 1.0f - expf(-inv_sr / 0.03f);
    crowd_fall = 1.0f - expf(-inv_sr / 0.10f);
    cheer = g->crowd_cheer;
    pg_crowd_locals(g, &local_l, &local_r);
    g->crowd_flavor = pg_crowd_flavor_of(g);
    pg_crowd_refresh_coeff(g, (float)sample_rate);
    if (g->crowd_mod_l == 0.0f && g->crowd_mod_lt == 0.0f) {
        g->crowd_mod_l = g->crowd_mod_r = 0.90f;
        g->crowd_mod_lt = g->crowd_mod_rt = 0.90f;
        g->crowd_mod_tl = 0.70f;
        g->crowd_mod_tr = 1.10f;
    }
    /* Lit : couleur, distance. Passe-haut 60 Hz et creux 3–5 kHz sur le bus. */
    a_pink = pg_pole_a(760.0f, inv_sr);
    a_brown = pg_pole_a(380.0f, inv_sr);
    a_f1s = pg_pole_a(90.0f, inv_sr);
    a_f2s = pg_pole_a(55.0f, inv_sr);
    a_f2f = pg_pole_a(2400.0f, inv_sr);
    a_room = 1.0f - expf(-inv_sr / 0.45f); /* souffle lent, indépendant par côté */
    a_rs = 1.0f - expf(-inv_sr / 0.06f);   /* panoramique */
    a_rf = 1.0f - expf(-inv_sr / 0.20f);   /* pulsation de pays, très légère */
    a_f1f = 1.0f - expf(-inv_sr / 0.25f);  /* fondu de replay */
    dc_r = expf(-6.28318530718f * 4.0f * inv_sr);

    for (i = 0; i < (unsigned)frames; i++) {
        float l = 0.0f, r = 0.0f;
        float mus_l = 0.0f, mus_r = 0.0f;
        if (on && !paused) {
            float target = (float)g->deck_tgt;
            float step = inv_sr / 0.60f;
            if (g->deck_xf < target) {
                g->deck_xf += step;
                if (g->deck_xf > target) g->deck_xf = target;
            } else if (g->deck_xf > target) {
                g->deck_xf -= step;
                if (g->deck_xf < target) g->deck_xf = target;
            }
            pg_deck_run(g, 0, sample_rate);
            pg_deck_run(g, 1, sample_rate);
            g->mus_clock += 1.0;
        }
        if (on && !g->music_ext) {
            /* Après l'intro, le menu entre en ~1,4 s. Ensuite le lissage reste court. */
            float tau = (g->mus_from_intro) ? 1.4f : 0.05f;
            float k = 1.0f - expf(-inv_sr / tau);
            g->mus_smooth += (mus_gain - g->mus_smooth) * k;
            if (g->mus_from_intro && mus_gain > 0.0f && g->mus_smooth > mus_gain * 0.92f)
                g->mus_from_intro = 0;
        } else if (!on || g->music_ext) {
            g->mus_smooth = 0.0f;
        }
        if (on) {
            float a0 = pg_eq_gain(g->deck_xf, 0) * g->mus_smooth;
            float a1 = pg_eq_gain(g->deck_xf, 1) * g->mus_smooth;
            for (v = 0; v < PG_DECK_N; v++) pg_voice_mix(&g->mvoice[v], inv_sr, a0, &mus_l, &mus_r);
            for (v = 0; v < PG_DECK_N; v++) pg_voice_mix(&g->mvoice[PG_DECK_N + v], inv_sr, a1, &mus_l, &mus_r);
            /* Tête avant le genou : la somme des voix ne s'écrase plus à plat. */
            mus_l = pg_soft_clip(mus_l * PG_MUSIC_TRIM, PG_MUSIC_KNEE, PG_MUSIC_CEIL);
            mus_r = pg_soft_clip(mus_r * PG_MUSIC_TRIM, PG_MUSIC_KNEE, PG_MUSIC_CEIL);
            l += mus_l;
            r += mus_r;
        }
        if (g->phase == PG_PHASE_INTRO && !g_intro_clip_playing) {
            float t = (float)pg_intro_elapsed_ms(g) * 0.001f + (float)i * inv_sr;
            pg_intro_mix(g, t, &l, &r);
        }
        for (v = 0; v < PG_VOICES; v++) pg_voice_mix(&g->voice[v], inv_sr, sfx_gain, &l, &r);
        for (v = 0; v < 4; v++) pg_voice_mix(&g->vvoice[v], inv_sr, sfx_gain, &l, &r);
        for (v = 0; v < 2; v++) pg_voice_mix(&g->creact[v], inv_sr, sfx_gain, &l, &r);
        /* Foule. Gain et cible à 0 : silence exact (MUTE compris).
         * Les pôles ne sont pas remis à zéro : un reset entre deux tampons crépite. */
        if (!(g->crowd_gain == 0.0f && crowd_target == 0.0f)) {
            float nL, nR, bedL, bedR, preL, preR, gl, gr, ang, s;
            float drive, gap, pan_tgt, kmod;
            int mi;
            drive = (sfx_gain > 0.0f) ? crowd_target / (sfx_gain * 0.08f) : 0.0f;
            if (drive < 0.0f) drive = 0.0f;
            if (drive > 1.8f) drive = 1.8f;
            drive += cheer * 0.25f;
            g->crowd_replay += ((pg_replay_active(g) ? 1.0f : 0.0f) - g->crowd_replay) * a_f1f;
            if (g->crowd_replay > 0.55f) drive *= 0.72f;
            /* Syllabes : rythme selon le pays, intervalle jamais fixe. */
            g->crowd_gap -= inv_sr;
            if (g->crowd_gap <= 0.0f) {
                float u = pg_urand(&g->crowd_rng);
                float base = (g->crowd_flavor == 2) ? 0.042f : (g->crowd_flavor == 1) ? 0.026f : 0.030f;
                float d = drive > 0.20f ? drive : 0.20f;
                gap = base * (0.62f + 0.75f * u) / d;
                pg_crowd_mouth(g, 0, (pg_urand(&g->crowd_rng) * 2.0f - 1.0f) * 0.85f, 1.0f, (float)sample_rate);
                g->crowd_gap = gap;
            }
            g->crowd_near_gap -= inv_sr;
            if (g->crowd_near_gap <= 0.0f) {
                float u = pg_urand(&g->crowd_rng);
                int kind = 2;
                float wait = 1.15f + 1.40f * pg_urand(&g->crowd_rng);
                if (g->crowd_flavor == 0) kind = (u < 0.55f) ? 2 : (u < 0.85f) ? 1 : 3;
                else if (g->crowd_flavor == 1) kind = (u < 0.25f) ? 2 : (u < 0.80f) ? 1 : 3;
                else if (g->crowd_flavor == 2) kind = (u < 0.20f) ? 2 : 1;
                else kind = (u < 0.30f) ? 2 : (u < 0.62f) ? 1 : 3;
                if (g->crowd_replay > 0.55f) kind = 0;
                if (drive > 0.25f)
                    pg_crowd_mouth(g, kind, (pg_urand(&g->crowd_rng) * 2.0f - 1.0f), 0.45f, (float)sample_rate);
                g->crowd_near_gap = wait * ((g->crowd_replay > 0.55f) ? 2.4f : 1.0f);
            }
            /* Pulsation douce, période rejouée au hasard : pas une boucle. */
            g->crowd_pulse_p -= inv_sr;
            if (g->crowd_pulse_p <= 0.0f) {
                float per = 0.50f;
                if (g->crowd_flavor == 1) per = 0.38f;
                else if (g->crowd_flavor == 2) per = 0.64f;
                else if (g->crowd_flavor == 3) per = 0.52f;
                g->crowd_pulse_t = (pg_urand(&g->crowd_rng) < 0.62f) ? 1.0f : 0.0f;
                g->crowd_pulse_p = per * (0.84f + 0.36f * pg_urand(&g->crowd_rng));
            }
            g->crowd_pulse += (g->crowd_pulse_t - g->crowd_pulse) * a_rf;
            if (g->crowd_mod_tl <= 0.0f) {
                g->crowd_mod_lt = 0.78f + 0.22f * pg_urand(&g->crowd_rng);
                g->crowd_mod_tl = 0.55f + 1.30f * pg_urand(&g->crowd_rng);
            }
            if (g->crowd_mod_tr <= 0.0f) {
                g->crowd_mod_rt = 0.78f + 0.22f * pg_urand(&g->crowd_rng);
                g->crowd_mod_tr = 0.55f + 1.30f * pg_urand(&g->crowd_rng);
            }
            g->crowd_mod_tl -= inv_sr;
            g->crowd_mod_tr -= inv_sr;
            g->crowd_mod_l += (g->crowd_mod_lt - g->crowd_mod_l) * a_room;
            g->crowd_mod_r += (g->crowd_mod_rt - g->crowd_mod_r) * a_room;
            pan_tgt = crowd_pan;
            if (local_l && !local_r) pan_tgt -= 0.10f;
            if (local_r && !local_l) pan_tgt += 0.10f;
            if (pan_tgt < -0.35f) pan_tgt = -0.35f;
            if (pan_tgt > 0.35f) pan_tgt = 0.35f;
            g->crowd_pan_sm += (pan_tgt - g->crowd_pan_sm) * a_rs;
            g->crowd_gain += (crowd_target - g->crowd_gain) * (crowd_target > g->crowd_gain ? crowd_rise : crowd_fall);
            if (g->crowd_gain < 1.0e-6f && crowd_target < 1.0e-6f) g->crowd_gain = 0.0f;
            nL = pg_white(&g->crowd_ns, 0xC0A0D001u);
            nR = pg_white(&g->room_ns, 0x51A11A0Du);
            bedL = pg_onepole(&g->crowd_pink, nL, a_pink);
            bedL = pg_onepole(&g->crowd_f1s, bedL, a_brown);
            bedR = pg_onepole(&g->crowd_brown, nR, a_pink);
            bedR = pg_onepole(&g->crowd_f1f, bedR, a_brown);
            preL = bedL * g->crowd_mod_l * 2.4f;
            preR = bedR * g->crowd_mod_r * 2.4f;
            for (mi = 0; mi < 8; mi++) {
                float ms = pg_mouth_sample(&g->mouth[mi], inv_sr);
                float p = g->mouth[mi].pan;
                if (ms == 0.0f) continue;
                ang = (p + 1.0f) * 0.5f * 1.57079632679f;
                preL += ms * cosf(ang);
                preR += ms * sinf(ang);
            }
            kmod = 1.0f + 0.045f * g->crowd_pulse;
            preL *= kmod;
            preR *= kmod;
            /* Passe-haut 60 Hz, puis on retire une partie du haut (3–5 kHz). */
            preL = preL - pg_onepole(&g->crowd_f2s, preL, a_f1s);
            preR = preR - pg_onepole(&g->crowd_f2f, preR, a_f1s);
            preL = preL - pg_onepole(&g->crowd_hp, preL, a_f2s);
            preR = preR - pg_onepole(&g->room_f, preR, a_f2s);
            {
                float hiL = preL - pg_onepole(&g->room_brown, preL, a_f2f);
                float hiR = preR - pg_onepole(&g->room_s, preR, a_f2f);
                preL -= hiL * 0.68f;
                preR -= hiR * 0.68f;
            }
            /* Un peu de signal commun : une salle, pas deux bruits séparés. */
            {
                float xL = preL * 0.84f + preR * 0.16f;
                float xR = preR * 0.84f + preL * 0.16f;
                preL = xL;
                preR = xR;
            }
            gl = g->crowd_pan_sm > 0.0f ? 1.0f - g->crowd_pan_sm : 1.0f;
            gr = g->crowd_pan_sm < 0.0f ? 1.0f + g->crowd_pan_sm : 1.0f;
            s = g->crowd_gain * PG_CROWD_MAKEUP;
            preL = pg_soft_clip(preL * s * gl, PG_CROWD_KNEE, PG_CROWD_CEIL);
            preR = pg_soft_clip(preR * s * gr, PG_CROWD_KNEE, PG_CROWD_CEIL);
            if (!isfinite(preL)) preL = 0.0f;
            if (!isfinite(preR)) preR = 0.0f;
            l += preL;
            r += preR;
        } else {
            g->crowd_f2s = g->crowd_f2f = g->crowd_hp = g->room_f = 0.0f;
            g->room_brown = g->room_s = 0.0f;
        }
        if (l == 0.0f && r == 0.0f) {
            /* Silence exact : le bloqueur ne doit pas laisser une traîne. */
            g->dc_x[0] = g->dc_x[1] = g->dc_y[0] = g->dc_y[1] = 0.0f;
        } else {
            l = pg_dc_block(l, &g->dc_x[0], &g->dc_y[0], dc_r);
            r = pg_dc_block(r, &g->dc_x[1], &g->dc_y[1], dc_r);
            l = pg_soft_clip(l, PG_MASTER_KNEE, PG_MASTER_CEIL);
            r = pg_soft_clip(r, PG_MASTER_KNEE, PG_MASTER_CEIL);
        }
        if (!isfinite(l)) l = 0.0f;
        if (!isfinite(r)) r = 0.0f;
        idx = ((wr + i) & PG_RING_MASK) * 2u;
        g->ring[idx] = l;
        g->ring[idx + 1u] = r;
    }
    g->crowd_cheer *= expf(-(float)frames * inv_sr / 0.9f);
    if (g->crowd_cheer < 1.0e-3f) g->crowd_cheer = 0.0f;
    atomic_store(&g->audio_wr, wr + (unsigned)frames);
}

float pg_audio_beat(PgGame *g) {
    double spb, played, ph;
    if (!g || g->mus_sr < 8000 || !pg_audio_music_on(g)) return 0.0f;
    spb = (double)g->mus_sr * 60.0 / (double)pg_audio_bpm(g);
    played = g->mus_clock - (double)pg_audio_queued(g);
    if (played < 0.0) played = 0.0;
    ph = fmod(played, spb) / spb;
    ph = 1.0 - ph;
    return (float)(ph * ph * ph);
}

/* KrackheadDustHiss : hors de l'anneau du cœur, pour garder le silence exact
 * des tests (foule coupée, voix éteintes). Les clients l'ajoutent après la lecture. */
void pg_dust_hiss_mix(PgGame *g, float *stereo, int frames, int rate) {
    int i;
    float hiss;
    (void)rate;
    if (!g || !stereo || frames <= 0) return;
    hiss = pg_dust_hiss_gain(g);
    if (hiss <= 0.0f) return;
    for (i = 0; i < frames; i++) {
        float n = pg_white(&g->dust_ns, 0xD057A11u);
        float air;
        g->dust_hp = g->dust_hp * 0.86f + n * 0.14f;
        air = (n - g->dust_hp) * hiss;
        stereo[i * 2] += air;
        stereo[i * 2 + 1] += air * 0.92f;
    }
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
