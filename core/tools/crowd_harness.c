/* Rendu hors-ligne du bus foule (et des bus voisins) pour mesurer le mix.
 * Aucune allocation dans le fil audio : on appelle pg_audio_render / pg_audio_read
 * par tampons de 512, comme le callback macOS. Sortie : WAV float32 stéréo.
 *
 *   crowd_harness <dossier> <before|after>
 */
#include "internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SR = 48000, CHUNK = 512 };

static void die(const char *m) {
    fprintf(stderr, "crowd_harness: %s\n", m);
    exit(1);
}

static void write_wav(const char *path, const float *interleaved, int frames, int sr) {
    FILE *f;
    unsigned n = (unsigned)frames * 2u;
    unsigned data = n * 4u;
    unsigned riff = 36u + data;
    unsigned short ch = 2, bits = 32, fmt = 3; /* IEEE float */
    unsigned block = 8, rate = (unsigned)sr, bps = rate * block;
    unsigned char h[44];
    f = fopen(path, "wb");
    if (!f) die(path);
    memcpy(h + 0, "RIFF", 4);
    memcpy(h + 4, &riff, 4);
    memcpy(h + 8, "WAVE", 4);
    memcpy(h + 12, "fmt ", 4);
    h[16] = 16; h[17] = h[18] = h[19] = 0;
    memcpy(h + 20, &fmt, 2);
    memcpy(h + 22, &ch, 2);
    memcpy(h + 24, &rate, 4);
    memcpy(h + 28, &bps, 4);
    memcpy(h + 32, &block, 2);
    memcpy(h + 34, &bits, 2);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &data, 4);
    if (fwrite(h, 1, 44, f) != 44) die("entete");
    if (fwrite(interleaved, 4, n, f) != n) die("donnees");
    fclose(f);
}

static float *alloc_buf(int frames) {
    float *p = (float *)calloc((size_t)frames * 2u, sizeof(float));
    if (!p) die("memoire");
    return p;
}

/* Rend `frames` images. `mark` reçoit l'échantillon où `mark_at` est appelé,
 * ou -1. Le rappel est invoqué une fois, juste avant le tampon qui contient
 * cet échantillon. */
typedef void (*MarkFn)(PgGame *g, void *user);

static void render(PgGame *g, int sr, float *dst, int frames, int mark_at, MarkFn fn, void *user) {
    int done = 0;
    int marked = 0;
    while (done < frames) {
        float tmp[CHUNK * 2];
        int n = frames - done;
        int i;
        if (n > CHUNK) n = CHUNK;
        if (!marked && mark_at >= 0 && done + n > mark_at) {
            if (fn) fn(g, user);
            marked = 1;
        }
        pg_audio_render(g, sr, n);
        if (pg_audio_read(g, tmp, n) != n) die("lecture courte");
        for (i = 0; i < n * 2; i++) dst[(done * 2) + i] = tmp[i];
        done += n;
    }
}

static void prep(PgGame *g) {
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    pg_opt_set(g, PG_OPT_SFX_VOL, 10);
    pg_opt_set(g, PG_OPT_MUTE, 0);
    pg_debug_begin_play(g);
}

static void set_crowd(PgGame *g, float intensity, float share) {
    PgCrowdOut c;
    memset(&c, 0, sizeof(c));
    c.intensity = intensity;
    c.share_l = share;
    c.base_l = share;
    c.popularity = 0.7f;
    pg_audio_set_crowd(g, &c);
}

static void save(const char *dir, const char *name, const float *buf, int frames, int sr) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.wav", dir, name);
    write_wav(path, buf, frames, sr);
    fprintf(stderr, "ecrit %s (%d images, %d Hz)\n", path, frames, sr);
}

static void on_score(PgGame *g, void *user) {
    int side = user ? *(int *)user : PG_SIDE_LEFT;
    pg_audio_trigger(g, PG_EVT_SCORE, side, 1);
}

static void on_setpoint(PgGame *g, void *user) {
    (void)user;
    /* 6-5, le point suivant gagne la manche (cible par défaut : 7). */
    g->score_l = 6;
    g->score_r = 5;
    pg_audio_capture(g, PG_EVT_SCORE, PG_SIDE_LEFT, 7);
    pg_audio_trigger(g, PG_EVT_SCORE, PG_SIDE_LEFT, 7);
}

static void on_match(PgGame *g, void *user) {
    (void)user;
    g->games_l = 0;
    g->games_r = 0;
    g->score_l = 6;
    g->score_r = 6;
    pg_opt_set(g, PG_OPT_SERIES, 3);
    pg_audio_capture(g, PG_EVT_SCORE, PG_SIDE_RIGHT, 7);
    pg_audio_trigger(g, PG_EVT_GAMEOVER, PG_SIDE_RIGHT, 7);
}

static void fill_replay(PgGame *g) {
    int i;
    pg_debug_begin_play(g);
    for (i = 0; i < 40; i++) pg_game_tick(g, 0, 8);
}

int main(int argc, char **argv) {
    const char *dir;
    PgGame *g;
    float *buf;
    int frames;
    int side;
    if (argc < 2) die("usage: crowd_harness <dossier>");
    dir = argv[1];

    /* 1. Ambiance au repos : réglages d'une partie qui vient de démarrer,
     * foule calculée par le cœur (pas d'intensité forcée), musique coupée. */
    g = pg_game_create(14);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    pg_debug_begin_play(g);
    frames = SR * 6;
    buf = alloc_buf(frames);
    render(g, SR, buf, frames, -1, NULL, NULL);
    save(dir, "idle", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 2. Lit continu, intensité haute, salle neutre. */
    g = pg_game_create(21);
    prep(g);
    set_crowd(g, 1.0f, 0.5f);
    frames = SR * 6;
    buf = alloc_buf(frames);
    render(g, SR, buf, frames, -1, NULL, NULL);
    save(dir, "bed", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 3. Agitation locale : Québec reçoit, camp gauche québécois. */
    g = pg_game_create(22);
    prep(g);
    set_crowd(g, 0.85f, 0.72f);
    pg_audio_set_crowd_sides(g, 18, 18, 0);
    frames = SR * 5;
    buf = alloc_buf(frames);
    render(g, SR, buf, frames, -1, NULL, NULL);
    save(dir, "local", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 4. Couleur par pays, même intensité. */
    {
        static const struct { const char *name; int host; } lands[] = {
            {"country_us", 0}, {"country_mx", 8}, {"country_ru", 13}, {"country_ca", 18}
        };
        size_t li;
        for (li = 0; li < 4; li++) {
            g = pg_game_create(30 + (uint32_t)li);
            prep(g);
            set_crowd(g, 0.9f, 0.62f);
            pg_audio_set_crowd_sides(g, lands[li].host, lands[li].host, 3);
            frames = SR * 4;
            buf = alloc_buf(frames);
            render(g, SR, buf, frames, -1, NULL, NULL);
            save(dir, lands[li].name, buf, frames, SR);
            free(buf);
            pg_game_destroy(g);
        }
    }

    /* 5. Point marqué à 1,5 s. */
    g = pg_game_create(40);
    prep(g);
    set_crowd(g, 0.75f, 0.5f);
    frames = SR * 4;
    buf = alloc_buf(frames);
    side = PG_SIDE_LEFT;
    render(g, SR, buf, frames, (int)(SR * 1.5), on_score, &side);
    save(dir, "point", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 6. Balle de set. */
    g = pg_game_create(41);
    prep(g);
    set_crowd(g, 0.75f, 0.5f);
    frames = SR * 4;
    buf = alloc_buf(frames);
    render(g, SR, buf, frames, (int)(SR * 1.5), on_setpoint, NULL);
    save(dir, "setpoint", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 7. Balle de match (fin de rencontre) : clameur pleine. */
    g = pg_game_create(42);
    prep(g);
    set_crowd(g, 0.8f, 0.5f);
    frames = SR * 4;
    buf = alloc_buf(frames);
    render(g, SR, buf, frames, (int)(SR * 1.5), on_match, NULL);
    save(dir, "matchpoint", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 8. Replay : on remplit l'anneau, on marque, le ralenti reste actif,
     * puis on rend 3 s sans nouveau choc. */
    g = pg_game_create(43);
    prep(g);
    set_crowd(g, 0.8f, 0.55f);
    fill_replay(g);
    set_crowd(g, 0.8f, 0.55f);
    pg_debug_force_score(g, PG_SIDE_LEFT);
    fprintf(stderr, "replay_actif=%d\n", pg_replay_active(g));
    frames = SR * 3;
    buf = alloc_buf(frames);
    render(g, SR, buf, frames, -1, NULL, NULL);
    save(dir, "replay", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 9. Cris locaux rapprochés : plusieurs points d'affilée. */
    g = pg_game_create(44);
    prep(g);
    set_crowd(g, 0.9f, 0.7f);
    pg_audio_set_crowd_sides(g, 18, 18, 4);
    frames = SR * 4;
    buf = alloc_buf(frames);
    {
        int done = 0;
        int nscore = 0;
        while (done < frames) {
            float tmp[CHUNK * 2];
            int n = frames - done;
            int i;
            if (n > CHUNK) n = CHUNK;
            if ((done <= SR / 2 && done + n > SR / 2) ||
                (done <= SR && done + n > SR) ||
                (done <= (SR * 3) / 2 && done + n > (SR * 3) / 2) ||
                (done <= SR * 2 && done + n > SR * 2)) {
                pg_audio_trigger(g, PG_EVT_SCORE, (nscore & 1) ? PG_SIDE_RIGHT : PG_SIDE_LEFT, 1);
                nscore++;
            }
            pg_audio_render(g, SR, n);
            pg_audio_read(g, tmp, n);
            for (i = 0; i < n * 2; i++) buf[done * 2 + i] = tmp[i];
            done += n;
        }
    }
    save(dir, "shouts", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 10. Musique seule, foule à zéro. */
    g = pg_game_create(50);
    prep(g);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 10);
    pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_NEON);
    set_crowd(g, 0.0f, 0.5f);
    frames = SR * 6;
    buf = alloc_buf(frames);
    render(g, SR, buf, frames, -1, NULL, NULL);
    save(dir, "music", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 11. Effets seuls (raquette), foule muette, hors clameur. */
    g = pg_game_create(51);
    prep(g);
    set_crowd(g, 0.0f, 0.5f);
    frames = SR * 3;
    buf = alloc_buf(frames);
    {
        int done = 0;
        while (done < frames) {
            float tmp[CHUNK * 2];
            int n = frames - done;
            int i;
            if (n > CHUNK) n = CHUNK;
            if ((done <= SR / 4 && done + n > SR / 4) ||
                (done <= SR && done + n > SR) ||
                (done <= SR * 2 && done + n > SR * 2))
                pg_audio_trigger(g, PG_EVT_HIT, (done >= SR && done < SR * 2) ? PG_SIDE_RIGHT : PG_SIDE_LEFT, 0);
            pg_audio_render(g, SR, n);
            pg_audio_read(g, tmp, n);
            for (i = 0; i < n * 2; i++) buf[done * 2 + i] = tmp[i];
            done += n;
        }
    }
    save(dir, "sfx", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 12. Mix : musique + foule + quelques impacts. Niveaux relatifs. */
    g = pg_game_create(52);
    prep(g);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 10);
    pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_NEON);
    set_crowd(g, 0.85f, 0.5f);
    frames = SR * 6;
    buf = alloc_buf(frames);
    {
        int done = 0;
        int hit = 0;
        while (done < frames) {
            float tmp[CHUNK * 2];
            int n = frames - done;
            int i;
            if (n > CHUNK) n = CHUNK;
            if (done >= SR && ((done / SR) != ((done + n) / SR) || (done / (SR / 2) != (done + n) / (SR / 2)))) {
                pg_audio_trigger(g, PG_EVT_HIT, (hit & 1) ? PG_SIDE_RIGHT : PG_SIDE_LEFT, 0);
                hit++;
            }
            pg_audio_render(g, SR, n);
            pg_audio_read(g, tmp, n);
            for (i = 0; i < n * 2; i++) buf[done * 2 + i] = tmp[i];
            done += n;
        }
    }
    save(dir, "mix", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 13. Sauts d'intensité : zipper. */
    g = pg_game_create(60);
    prep(g);
    set_crowd(g, 0.2f, 0.5f);
    frames = SR * 3;
    buf = alloc_buf(frames);
    {
        int done = 0;
        while (done < frames) {
            float tmp[CHUNK * 2];
            int n = frames - done;
            int i;
            if (n > CHUNK) n = CHUNK;
            if (done <= SR && done + n > SR) set_crowd(g, 1.0f, 0.15f);
            if (done <= SR * 2 && done + n > SR * 2) set_crowd(g, 0.25f, 0.85f);
            pg_audio_render(g, SR, n);
            pg_audio_read(g, tmp, n);
            for (i = 0; i < n * 2; i++) buf[done * 2 + i] = tmp[i];
            done += n;
        }
    }
    save(dir, "zipper", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 14. Même lit à 44,1 et 48 kHz, 4 s. */
    g = pg_game_create(70);
    prep(g);
    set_crowd(g, 1.0f, 0.5f);
    frames = 44100 * 4;
    buf = alloc_buf(frames);
    render(g, 44100, buf, frames, -1, NULL, NULL);
    save(dir, "bed_441", buf, frames, 44100);
    free(buf);
    pg_game_destroy(g);

    g = pg_game_create(71);
    prep(g);
    set_crowd(g, 1.0f, 0.5f);
    frames = SR * 4;
    buf = alloc_buf(frames);
    render(g, SR, buf, frames, -1, NULL, NULL);
    save(dir, "bed_480", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    /* 15. Volée de réactions : vol de voix (2 slots avant le correctif). */
    g = pg_game_create(80);
    prep(g);
    set_crowd(g, 1.0f, 0.5f);
    frames = SR * 2;
    buf = alloc_buf(frames);
    {
        int done = 0;
        int k = 0;
        while (done < frames) {
            float tmp[CHUNK * 2];
            int n = frames - done;
            int i;
            if (n > CHUNK) n = CHUNK;
            if ((done / CHUNK) % 2 == 0) {
                pg_audio_trigger(g, PG_EVT_SCORE, (k & 1) ? PG_SIDE_RIGHT : PG_SIDE_LEFT, 1);
                k++;
            }
            pg_audio_render(g, SR, n);
            pg_audio_read(g, tmp, n);
            for (i = 0; i < n * 2; i++) buf[done * 2 + i] = tmp[i];
            done += n;
        }
        fprintf(stderr, "vol_de_voix declenchements=%d\n", k);
    }
    save(dir, "steal", buf, frames, SR);
    free(buf);
    pg_game_destroy(g);

    return 0;
}
