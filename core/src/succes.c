/* Succès québécois : déblocage, toast, sauvegarde texte. */
#include "internal.h"
#include "pg_succes.h"
#include "pg_joual.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t g_bits;
static int g_dirty;
static char g_toast[160];
static float g_toast_t;
static float g_lan_toast_t;
static float g_smash_toast_t;
static int g_prev_phase;
static int g_prev_score_l, g_prev_score_r;
static int g_trail_h; /* retard max du joueur humain / gauche */
static int g_nib_phase;
static int g_nib_score;
static int g_nib_level;
static int g_nib_lives;
static int g_deuce; /* les deux camps ont atteint cible-1 */

/* Le ralenti remet phase à PLAY ; la manche finie reste dans replay_hold_phase. */
static int pong_manche_finie(const PgGame *g) {
    return g->phase == PG_PHASE_OVER ||
           (g->replay_on && g->replay_hold_phase == PG_PHASE_OVER);
}

static const char *const kNom[PG_SUC_COUNT] = {
    "Blanchissage de cabane à sucre",
    "Mur de brique",
    "Remontée de fin de 3e période",
    "Serpent glouton",
    "Queue fantôme",
    "5 clics sur Ozzy",
    "Smash de taverne",
    "Joual en feu",
    "Serpent en feu",
    "Champion de la série",
    "Face contre le plexiglas",
    "Balle de match convertie",
    "Point éclair",
    "Encore une vie, sacrament",
    "Échange de cuisine",
    "Victoire d'un cheveu",
    "Remontée de cinq points",
    "Marathon de sous-sol",
    "Sorti de l'égalité",
    "Série sans cadeau",
    "Panier de chauves-souris",
    "Serpent de ruelle",
    "Dernière vie, encore debout",
    "Palier 3 du plexiglas",
    "Une minute sur la table",
    "Une bouchée du palier",
};

static const char *const kDesc[PG_SUC_COUNT] = {
    "Gagner une manche sans encaisser un point.",
    "Tenir un échange de 16 renvois ou plus.",
    "Gagner après avoir été mené de 3 points.",
    "Manger les 9 chauves-souris d'un niveau Nibbles.",
    "Croiser sa propre queue sans perdre de vie.",
    "Réveiller Nibbles 3D en tapant Ozzy cinq fois.",
    "Marquer sur une balle vraiment trop vite.",
    "Activer le commentateur de taverne.",
    "Passer un niveau de Nibbles 3D.",
    "Gagner une série de manches.",
    "Le serpent se pète la face dans le mur.",
    "Convertir une balle de match.",
    "Marquer en deux renvois ou moins.",
    "Perdre une vie Nibbles et continuer quand même.",
    "Tenir un échange de 20 renvois ou plus.",
    "Gagner une manche d'un seul point.",
    "Gagner après avoir été mené de 5 points.",
    "Finir une manche d'au moins 18 points au total.",
    "Gagner après une égalité à un point de la cible.",
    "Gagner une série sans perdre une manche.",
    "Atteindre 500 points dans une run Nibbles 3D.",
    "Allonger le serpent à 20 segments ou plus.",
    "Continuer une run Nibbles avec une seule vie.",
    "Atteindre le palier 3 de Nibbles 3D.",
    "Tenir 60 secondes sur le plexiglas.",
    "Manger 8 chauves-souris dans le même palier.",
};

void pg_succes_reset(void) {
    g_lan_toast_t = 0;
    g_smash_toast_t = 0;
    g_bits = 0;
    g_dirty = 0;
    g_toast[0] = 0;
    g_toast_t = 0;
    g_prev_phase = -1;
    g_prev_score_l = g_prev_score_r = 0;
    g_trail_h = 0;
    g_nib_phase = PG_NIB_OFF;
    g_nib_score = 0;
    g_nib_level = 1;
    g_nib_lives = 3;
    g_deuce = 0;
}

int pg_succes_count(void) { return PG_SUC_COUNT; }

int pg_succes_debloque(int id) {
    if (id < 0 || id >= PG_SUC_COUNT) return 0;
    return (g_bits & (1u << (unsigned)id)) != 0;
}

const char *pg_succes_nom(int id) {
    return (id >= 0 && id < PG_SUC_COUNT) ? kNom[id] : "";
}

const char *pg_succes_desc(int id) {
    return (id >= 0 && id < PG_SUC_COUNT) ? kDesc[id] : "";
}

int pg_succes_total(void) {
    int i, n = 0;
    for (i = 0; i < PG_SUC_COUNT; i++)
        if (g_bits & (1u << (unsigned)i)) n++;
    return n;
}

int pg_succes_unlock(int id) {
    if (id < 0 || id >= PG_SUC_COUNT) return 0;
    if (g_bits & (1u << (unsigned)id)) return 0;
    g_bits |= 1u << (unsigned)id;
    g_dirty = 1;
    snprintf(g_toast, sizeof g_toast, "Trophée : %s", kNom[id]);
    g_toast_t = 3.6f;
    return 1;
}

void pg_succes_note_ozzy(void) { (void)pg_succes_unlock(PG_SUC_OZZY); }
void pg_succes_note_joual(void) { (void)pg_succes_unlock(PG_SUC_JOUAL); }

void pg_lan_physics_notice(int show) { g_lan_toast_t = show ? 4.0f : 0.0f; }
void pg_lan_smash_notice(int show) { g_smash_toast_t = show ? 4.0f : 0.0f; }

const char *pg_succes_toast(void) {
    if (g_lan_toast_t > 0.0f && g_smash_toast_t > 0.0f)
        return "Adversaire en ancienne version : physique ping-pong, Smash désactivé";
    if (g_lan_toast_t > 0.0f) return PG_LAN_LEGACY_MESSAGE;
    if (g_smash_toast_t > 0.0f) return PG_LAN_SMASH_MESSAGE;
    return g_toast_t > 0.0f ? g_toast : "";
}

void pg_succes_toast_tick(float dt) {
    if (dt < 0.0f) dt = 0.0f;
    pg_joual_tick(dt);
    if (g_lan_toast_t > 0.0f) {
        g_lan_toast_t -= dt;
        if (g_lan_toast_t <= 0.0f) g_lan_toast_t = 0.0f;
    }
    if (g_smash_toast_t > 0.0f) {
        g_smash_toast_t -= dt;
        if (g_smash_toast_t <= 0.0f) g_smash_toast_t = 0.0f;
    }
    if (g_toast_t > 0.0f) {
        g_toast_t -= dt;
        if (g_toast_t <= 0.0f) {
            g_toast_t = 0.0f;
            g_toast[0] = 0;
        }
    }
}

int pg_succes_dirty(void) { return g_dirty; }
void pg_succes_clear_dirty(void) { g_dirty = 0; }

int pg_succes_save(char *buf, int cap) {
    int n;
    if (!buf || cap <= 0) return -1;
    n = snprintf(buf, (size_t)cap, "succes=%u;joual=%d;", (unsigned)g_bits, pg_joual_actif());
    if (n < 0 || n >= cap) return -1;
    return n;
}

int pg_succes_load(const char *text) {
    unsigned bits = 0;
    uint32_t mask;
    int joual = 0, got = 0;
    const char *p;
    if (!text) return 0;
    p = strstr(text, "succes=");
    if (p) {
        if (sscanf(p, "succes=%u", &bits) == 1) {
            mask = (PG_SUC_COUNT >= 32) ? 0xffffffffu : ((1u << PG_SUC_COUNT) - 1u);
            g_bits = (uint32_t)bits & mask;
            got++;
        }
    }
    p = strstr(text, "joual=");
    if (p && sscanf(p, "joual=%d", &joual) == 1) {
        pg_joual_set(joual);
        got++;
    }
    g_dirty = 0;
    return got;
}

void pg_succes_observe_pong(PgGame *g) {
    int hs, mine, theirs, winner, scored;
    float maxsp;
    if (!g) return;
    hs = g->players == 1 ? pg_opt_get(g, PG_OPT_SIDE) : PG_SIDE_LEFT;
    mine = hs == PG_SIDE_LEFT ? g->score_l : g->score_r;
    theirs = hs == PG_SIDE_LEFT ? g->score_r : g->score_l;
    if (theirs - mine > g_trail_h) g_trail_h = theirs - mine;

    if (g->rally >= 16) (void)pg_succes_unlock(PG_SUC_MUR);
    if (g->rally >= 20) (void)pg_succes_unlock(PG_SUC_RALLY20);
    {
        int t = pg_rules_target(g);
        if (t > 1 && g->score_l >= t - 1 && g->score_r >= t - 1) g_deuce = 1;
    }

    scored = (g->score_l != g_prev_score_l) || (g->score_r != g_prev_score_r);
    if (scored) {
        winner = (g->score_l > g_prev_score_l) ? PG_SIDE_LEFT : PG_SIDE_RIGHT;
        maxsp = pg_rules_max_speed(g);
        if (g->pt_speed >= maxsp * 0.72f) (void)pg_succes_unlock(PG_SUC_SMASH);
        if (g->pt_rally <= 2) (void)pg_succes_unlock(PG_SUC_ECLAIR);
        if (g->pt_rally >= 16) (void)pg_succes_unlock(PG_SUC_MUR);
        if (g->pt_rally >= 20) (void)pg_succes_unlock(PG_SUC_RALLY20);
        if (g->players == 1 && winner == hs && g_trail_h >= 3 && mine >= theirs)
            (void)pg_succes_unlock(PG_SUC_REMONTEE);
        /* Solo, comme la remontée de 3 points : vrai retard de 5, puis victoire. */
        if (g->players == 1 && winner == hs && g_trail_h >= 5 &&
            pong_manche_finie(g) && mine > theirs)
            (void)pg_succes_unlock(PG_SUC_REMONT5);
        if (pong_manche_finie(g) && g->pt_match) (void)pg_succes_unlock(PG_SUC_BALLE);
        if (pong_manche_finie(g)) {
            int lose = winner == PG_SIDE_LEFT ? g->score_r : g->score_l;
            if (lose == 0) (void)pg_succes_unlock(PG_SUC_CABANE);
            if (g->players != 1 || winner == hs) {
                int win_pts = winner == PG_SIDE_LEFT ? g->score_l : g->score_r;
                int lose_pts = winner == PG_SIDE_LEFT ? g->score_r : g->score_l;
                if (win_pts == lose_pts + 1) (void)pg_succes_unlock(PG_SUC_SERRE);
                if (win_pts + lose_pts >= 18) (void)pg_succes_unlock(PG_SUC_MARATHON);
                if (g_deuce) (void)pg_succes_unlock(PG_SUC_EGALITE);
            }
            if (g->series_done) {
                int human_won = g->players == 1 && winner == hs;
                if (g->players != 1 || human_won) (void)pg_succes_unlock(PG_SUC_SERIE);
                if ((g->players != 1 || human_won) &&
                    ((winner == PG_SIDE_LEFT && g->games_r == 0) ||
                     (winner == PG_SIDE_RIGHT && g->games_l == 0)))
                    (void)pg_succes_unlock(PG_SUC_BLANC_SERIE);
            } else if (pg_opt_get(g, PG_OPT_SERIES) <= 1) {
                int human_won = g->players == 1 && winner == hs;
                if (g->players != 1 || human_won) (void)pg_succes_unlock(PG_SUC_SERIE);
            }
        }
    }

    if (g->phase == PG_PHASE_PLAY && g_prev_phase != PG_PHASE_PLAY && g_prev_phase != PG_PHASE_PAUSE) {
        g_trail_h = 0;
        g_deuce = 0;
        g_prev_score_l = g->score_l;
        g_prev_score_r = g->score_r;
        g_prev_phase = g->phase;
        return;
    }

    g_prev_score_l = g->score_l;
    g_prev_score_r = g->score_r;
    g_prev_phase = g->phase;
}

static int nib_tete_croise_corps(const PgNibbles *n) {
    int i;
    if (!n || n->len < 2) return 0;
    for (i = 1; i < n->len && i < PG_NIBBLES_MAX_LEN; i++) {
        if (n->sx[i] == n->sx[0] && n->sy[i] == n->sy[0]) return 1;
    }
    return 0;
}

void pg_succes_observe_nibbles(const PgNibbles *n) {
    if (!n) return;
    if (n->phase == PG_NIB_OFF) {
        g_nib_phase = PG_NIB_OFF;
        return;
    }
    if (n->phase == PG_NIB_PLAY && n->bats_eaten >= PG_NIBBLES_BATS_PER_LEVEL)
        (void)pg_succes_unlock(PG_SUC_GLOUTON);
    /* Plus de mort par la queue : le trophée se gagne en croisant son corps. */
    if (n->phase == PG_NIB_PLAY && nib_tete_croise_corps(n))
        (void)pg_succes_unlock(PG_SUC_QUEUE);
    if (n->phase == PG_NIB_PLAY || n->phase == PG_NIB_LEVEL_CLEAR) {
        if (n->score >= 500) (void)pg_succes_unlock(PG_SUC_GROS_SCORE);
        if (n->len >= 20) (void)pg_succes_unlock(PG_SUC_LONG);
        if (n->lives == 1) (void)pg_succes_unlock(PG_SUC_DERNIERE);
        if (n->level >= 3) (void)pg_succes_unlock(PG_SUC_PALIER3);
        if (n->time_sec >= 60.0f) (void)pg_succes_unlock(PG_SUC_MINUTE);
        if (n->bats_eaten >= 8) (void)pg_succes_unlock(PG_SUC_PRESQUE);
    }
    if (n->phase == PG_NIB_LEVEL_CLEAR && g_nib_phase != PG_NIB_LEVEL_CLEAR) {
        (void)pg_succes_unlock(PG_SUC_NIVEAU);
        (void)pg_succes_unlock(PG_SUC_GLOUTON);
    }
    if ((n->phase == PG_NIB_DEAD || n->phase == PG_NIB_GAME_OVER) &&
        g_nib_phase != PG_NIB_DEAD && g_nib_phase != PG_NIB_GAME_OVER) {
        if (n->death_cause == PG_NIB_DIE_MUR || n->death_cause == PG_NIB_DIE_OBSTACLE)
            (void)pg_succes_unlock(PG_SUC_PLEXI);
        if (n->phase == PG_NIB_DEAD) (void)pg_succes_unlock(PG_SUC_SURVIE);
    }
    g_nib_phase = n->phase;
    g_nib_score = n->score;
    g_nib_level = n->level;
    g_nib_lives = n->lives;
    (void)g_nib_score;
    (void)g_nib_level;
    (void)g_nib_lives;
}
