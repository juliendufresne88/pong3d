/* Recherche de assets/audio : dossier courant, à côté du binaire, préfixe installé. */
#ifndef PONG3D_PG_AUDIO_FS_H
#define PONG3D_PG_AUDIO_FS_H

#ifdef __cplusplus
extern "C" {
#endif

int pg_audio_file_exists(const char *path);
/* Remplit `out` avec le dossier de l'exécutable (sans slash final). 1 si trouvé. */
int pg_audio_exe_dir(char *out, int cap);
/* Cherche `rel` (ex. "manifest.txt" ou "sfx/pong3d/frappe_raquette.wav") sous assets/audio. */
int pg_audio_find(const char *rel, char *out, int cap);
int pg_audio_have_intro_bed(void);

#ifdef __cplusplus
}
#endif

#endif
