#ifndef PG_LINUX_ATOMIC_SAVE_H
#define PG_LINUX_ATOMIC_SAVE_H
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Sauvegarde atomique : le fichier précédent reste intact jusqu'au renommage. */
static int write_local_file(const char *path, const char *buf, int n) {
    size_t len;
    char *tmp;
    FILE *f;
    struct stat st;
    int fd, ok = 1;
    if (!path || !path[0] || n < 0) return 0;
    len = strlen(path) + sizeof(".tmpXXXXXX");
    tmp = (char *)malloc(len);
    if (!tmp) return 0;
    snprintf(tmp, len, "%s.tmpXXXXXX", path);
    fd = mkstemp(tmp);
    if (fd < 0) { free(tmp); return 0; }
    if (stat(path, &st) == 0 && fchmod(fd, st.st_mode & 0777) != 0) ok = 0;
    f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        unlink(tmp);
        free(tmp);
        return 0;
    }
    if (n > 0 && fwrite(buf, 1, (size_t)n, f) != (size_t)n) ok = 0;
    if (fflush(f) != 0) ok = 0;
    if (ok) {
        while (fsync(fd) != 0) {
            if (errno != EINTR) { ok = 0; break; }
        }
    }
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, path) != 0) ok = 0;
    if (!ok) unlink(tmp);
    free(tmp);
    return ok;
}
#endif
