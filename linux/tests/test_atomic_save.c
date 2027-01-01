#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#define _POSIX_C_SOURCE 200809L
#include "../src/atomic_save.h"
#include <assert.h>
#include <dirent.h>
#include <fcntl.h>

static int entries(const char *dir) {
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;
    assert(d);
    while ((e = readdir(d)) != NULL)
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
    closedir(d);
    return n;
}

int main(void) {
    char dir[] = "/tmp/pong3d-save-XXXXXX";
    char path[128], missing[128], sub[128], buf[32] = {0};
    struct stat before, after;
    int fd;
    assert(mkdtemp(dir));
    snprintf(path, sizeof(path), "%s/classement.json", dir);
    snprintf(missing, sizeof(missing), "%s/absent/classement.json", dir);
    snprintf(sub, sizeof(sub), "%s/dossier", dir);

    assert(write_local_file(path, "ancien", 6));
    assert(chmod(path, 0640) == 0);
    fd = open(path, O_RDONLY);
    assert(fd >= 0);
    assert(stat(path, &before) == 0);
    assert(write_local_file(path, "nouveau", 7));
    assert(stat(path, &after) == 0);
    assert(before.st_ino != after.st_ino); /* remplacement par renommage */
    assert((after.st_mode & 0777) == 0640);
    assert(read(fd, buf, sizeof(buf)) == 6 && memcmp(buf, "ancien", 6) == 0);
    close(fd);
    fd = open(path, O_RDONLY);
    assert(fd >= 0);
    assert(read(fd, buf, sizeof(buf)) == 7 && memcmp(buf, "nouveau", 7) == 0);
    close(fd);
    assert(entries(dir) == 1);

    /* Un échec de renommage ou de création ne laisse aucun fichier temporaire. */
    assert(mkdir(sub, 0700) == 0);
    assert(!write_local_file(sub, "x", 1));
    assert(stat(sub, &after) == 0 && S_ISDIR(after.st_mode));
    assert(entries(dir) == 2);
    assert(!write_local_file(missing, "x", 1));
    assert(!write_local_file(path, "x", -1));
    assert(write_local_file(path, "", 0));
    assert(stat(path, &after) == 0 && after.st_size == 0);
    assert(entries(dir) == 2);

    assert(rmdir(sub) == 0);
    assert(unlink(path) == 0);
    assert(rmdir(dir) == 0);
    puts("Sauvegarde atomique Linux : OK");
    return 0;
}
