#ifndef PG_WIN_ATOMIC_SAVE_H
#define PG_WIN_ATOMIC_SAVE_H
#include <windows.h>
#include <string>

/* Fichier temporaire exclusif dans le même dossier, puis remplacement atomique. */
static int pg_win_write_atomic(const wchar_t *path, const char *buf, int n) {
    if (!path || !path[0] || n < 0 || (!buf && n > 0)) return 0;
    static volatile LONG sequence = 0;
    std::wstring tmp;
    HANDLE f = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 32; attempt++) {
        wchar_t suffix[80];
        LONG seq = InterlockedIncrement(&sequence);
        _snwprintf(suffix, 80, L".%lu-%lu-%ld.tmp",
                   (unsigned long)GetCurrentProcessId(),
                   (unsigned long)GetTickCount(), (long)seq);
        suffix[79] = 0;
        tmp = std::wstring(path) + suffix;
        f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) break;
        DWORD err = GetLastError();
        if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) return 0;
    }
    if (f == INVALID_HANDLE_VALUE) return 0;

    DWORD wrote = 0;
    BOOL ok = WriteFile(f, buf, (DWORD)n, &wrote, nullptr);
    if (ok && wrote != (DWORD)n) ok = FALSE;
    if (ok && !FlushFileBuffers(f)) ok = FALSE;
    if (!CloseHandle(f)) ok = FALSE;
    if (ok && !MoveFileExW(tmp.c_str(), path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        ok = FALSE;
    if (!ok) DeleteFileW(tmp.c_str());
    return ok ? 1 : 0;
}
#endif
