#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include "../src/atomic_save.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Échec ligne %d : %s\n", __LINE__, #x); return 1; } } while (0)

static bool content(const std::wstring &path, const char *expected) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    char b[64] = {};
    DWORD n = 0;
    BOOL ok = ReadFile(f, b, sizeof(b), &n, nullptr);
    CloseHandle(f);
    return ok && n == std::strlen(expected) && std::memcmp(b, expected, n) == 0;
}

static int entries(const std::wstring &dir) {
    WIN32_FIND_DATAW d;
    std::wstring pat = dir + L"\\*";
    HANDLE f = FindFirstFileW(pat.c_str(), &d);
    if (f == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do {
        if (wcscmp(d.cFileName, L".") && wcscmp(d.cFileName, L"..")) n++;
    } while (FindNextFileW(f, &d));
    FindClose(f);
    return n;
}

int main() {
    wchar_t base[MAX_PATH], dirbuf[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, base) > 0);
    CHECK(GetTempFileNameW(base, L"pg", 0, dirbuf) != 0);
    CHECK(DeleteFileW(dirbuf));
    CHECK(CreateDirectoryW(dirbuf, nullptr));
    std::wstring dir = dirbuf;
    std::wstring path = dir + L"\\classement.json";

    CHECK(pg_win_write_atomic(path.c_str(), "ancien", 6));
    CHECK(content(path, "ancien"));
    CHECK(pg_win_write_atomic(path.c_str(), "nouveau", 7));
    CHECK(content(path, "nouveau"));
    CHECK(entries(dir) == 1);

    /* Destination verrouillée : l'ancien contenu reste intact et le temporaire disparaît. */
    HANDLE lock = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(lock != INVALID_HANDLE_VALUE);
    CHECK(!pg_win_write_atomic(path.c_str(), "perdu", 5));
    CloseHandle(lock);
    CHECK(content(path, "nouveau"));
    CHECK(entries(dir) == 1);

    std::wstring missing = dir + L"\\absent\\classement.json";
    CHECK(!pg_win_write_atomic(missing.c_str(), "x", 1));
    CHECK(!pg_win_write_atomic(path.c_str(), "x", -1));
    CHECK(content(path, "nouveau"));
    CHECK(pg_win_write_atomic(path.c_str(), "", 0));
    CHECK(content(path, ""));
    CHECK(entries(dir) == 1);

    CHECK(DeleteFileW(path.c_str()));
    CHECK(RemoveDirectoryW(dir.c_str()));
    std::puts("Sauvegarde atomique Windows : OK");
    return 0;
}
