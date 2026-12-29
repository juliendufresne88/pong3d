/* WAV malformés : le lecteur SFX doit refuser sans fuite ni boucle. */
#define _POSIX_C_SOURCE 200809L
#include "pg_sfx.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_fails;

static void wr_u16(unsigned char *p, unsigned v) {
    p[0] = (unsigned char)(v & 255u);
    p[1] = (unsigned char)((v >> 8) & 255u);
}
static void wr_u32(unsigned char *p, unsigned v) {
    p[0] = (unsigned char)(v & 255u);
    p[1] = (unsigned char)((v >> 8) & 255u);
    p[2] = (unsigned char)((v >> 16) & 255u);
    p[3] = (unsigned char)((v >> 24) & 255u);
}

static int write_file(const char *path, const unsigned char *buf, unsigned n) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    if (fwrite(buf, 1, n, f) != n) {
        fclose(f);
        return 0;
    }
    fclose(f);
    return 1;
}

static unsigned make_pcm_wav(unsigned char *out, unsigned cap, unsigned fmt_bytes, int two_data, unsigned junk_sz,
                             int junk_huge) {
    unsigned data_bytes = 8;
    unsigned fmt_pad = fmt_bytes & 1u;
    unsigned n = 12 + 8 + fmt_bytes + fmt_pad + 8 + data_bytes;
    unsigned char *p;
    if (two_data) n += 8 + data_bytes;
    if (junk_sz || junk_huge) n += 8; /* en-tête seulement si taille énorme */
    if (!junk_huge && junk_sz) n += junk_sz + (junk_sz & 1u);
    if (n > cap) return 0;
    memset(out, 0, n);
    memcpy(out, "RIFF", 4);
    wr_u32(out + 4, n - 8);
    memcpy(out + 8, "WAVE", 4);
    p = out + 12;
    memcpy(p, "fmt ", 4);
    wr_u32(p + 4, fmt_bytes);
    if (fmt_bytes >= 16) {
        wr_u16(p + 8, 1);
        wr_u16(p + 10, 1);
        wr_u32(p + 12, 22050);
        wr_u32(p + 16, 44100);
        wr_u16(p + 20, 2);
        wr_u16(p + 22, 16);
    }
    p += 8 + fmt_bytes + fmt_pad;
    if (junk_sz || junk_huge) {
        memcpy(p, "JUNK", 4);
        wr_u32(p + 4, junk_huge ? 0xFFFFFFFFu : junk_sz);
        p += 8;
        if (!junk_huge) p += junk_sz + (junk_sz & 1u);
    }
    memcpy(p, "data", 4);
    wr_u32(p + 4, data_bytes);
    p[8] = 0x00;
    p[9] = 0x10;
    p[10] = 0x00;
    p[11] = 0x20;
    p += 8 + data_bytes;
    if (two_data) {
        memcpy(p, "data", 4);
        wr_u32(p + 4, data_bytes);
        p[8] = 0x00;
        p[9] = 0x30;
        p[10] = 0x00;
        p[11] = 0x40;
        p += 8 + data_bytes;
    }
    return (unsigned)(p - out);
}

static void expect_load(const char *path, int want, const char *label) {
    int got = pg_sfx_try_load_wav(path);
    if (got != want) {
        fprintf(stderr, "échec : %s (chargé=%d, attendu=%d)\n", label, got, want);
        g_fails++;
    }
}

int main(void) {
    char dir[] = "/tmp/pong3d-wav-XXXXXX";
    char path[256];
    unsigned char buf[256];
    unsigned n;
    if (!mkdtemp(dir)) {
        fprintf(stderr, "échec : mkdtemp\n");
        return 1;
    }
    alarm(8);

    n = make_pcm_wav(buf, sizeof(buf), 16, 0, 0, 0);
    snprintf(path, sizeof(path), "%s/ok.wav", dir);
    if (!n || !write_file(path, buf, n)) return 1;
    expect_load(path, 1, "WAV PCM valide");

    n = make_pcm_wav(buf, sizeof(buf), 8, 0, 0, 0);
    snprintf(path, sizeof(path), "%s/fmt-court.wav", dir);
    if (!n || !write_file(path, buf, n)) return 1;
    expect_load(path, 0, "fmt < 16 octets");

    n = make_pcm_wav(buf, sizeof(buf), 16, 1, 0, 0);
    snprintf(path, sizeof(path), "%s/deux-data.wav", dir);
    if (!n || !write_file(path, buf, n)) return 1;
    expect_load(path, 1, "second chunk data");

    n = make_pcm_wav(buf, sizeof(buf), 16, 0, 0, 1);
    snprintf(path, sizeof(path), "%s/junk-enorme.wav", dir);
    if (!n || !write_file(path, buf, n)) return 1;
    expect_load(path, 0, "chunk 0xFFFFFFFF");

    snprintf(path, sizeof(path), "%s/ok.wav", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/fmt-court.wav", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/deux-data.wav", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/junk-enorme.wav", dir);
    unlink(path);
    rmdir(dir);

    if (g_fails) return 1;
    printf("wav malformés : OK\n");
    return 0;
}
