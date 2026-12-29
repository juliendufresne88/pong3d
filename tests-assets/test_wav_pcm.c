/* Charge les WAV PCM du pack et refuse les noms de boucles de bus. */
#include "pg_sfx.h"
#include "pg_audio_fs.h"

#include <stdio.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "échec : %s\n", msg);
    return 1;
}

int main(void) {
    char path[768];
    int n;
    if (pg_audio_find("sfx-hit.wav", path, (int)sizeof(path)))
        return fail("sfx-hit.wav ne doit pas être livré");
    if (pg_audio_find("crowd-bed.wav", path, (int)sizeof(path)))
        return fail("crowd-bed.wav ne doit pas être livré");
    if (!pg_audio_find("sfx/pong3d/frappe_raquette.wav", path, (int)sizeof(path)))
        return fail("frappe_raquette.wav introuvable");
    if (!pg_audio_find("manifest.txt", path, (int)sizeof(path)))
        return fail("manifest.txt introuvable");
    n = pg_sfx_boot();
    if (n != 21) {
        fprintf(stderr, "échec : %d clips chargés, 21 attendus\n", n);
        pg_sfx_shutdown();
        return 1;
    }
    if (!pg_sfx_have("pong3d/frappe_raquette") || !pg_sfx_have("commun/pause")) {
        pg_sfx_shutdown();
        return fail("clips attendus absents après boot");
    }
    pg_sfx_play("pong3d/frappe_raquette", 0.5f);
    pg_sfx_shutdown();
    printf("wav pcm : OK (%d clips)\n", n);
    return 0;
}
