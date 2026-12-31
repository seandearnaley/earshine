// A file that one program holds at a time. The system lets go of it when the program ends, also when it crashes.
#include "desk.h"
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>

int64_t es_desk_hold(const uint8_t *path, size_t len) {
    int n = len ? MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)len, NULL, 0) : 0;
    wchar_t *w = n > 0 ? calloc((size_t)n + 1, sizeof *w) : NULL;
    if (!w) return -1;
    MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)len, w, n);
    HANDLE h = CreateFileW(w, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD why = GetLastError();
    free(w);
    if (h != INVALID_HANDLE_VALUE) return (int64_t)(intptr_t)h;
    return why == ERROR_SHARING_VIOLATION ? 0 : -1;
}

void es_desk_let_go(int64_t hold) { CloseHandle((HANDLE)(intptr_t)hold); }

#else
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

// The number is the file's plus one, so that it is never 0.
int64_t es_desk_hold(const uint8_t *path, size_t len) {
    char *p = malloc(len + 1);
    if (!p) return -1;
    if (len) memcpy(p, path, len);
    p[len] = 0;
    int f = open(p, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    free(p);
    if (f < 0) return -1;
    if (!flock(f, LOCK_EX | LOCK_NB)) return (int64_t)f + 1;
    int why = errno;
    close(f);
    return why == EWOULDBLOCK ? 0 : -1;
}

void es_desk_let_go(int64_t hold) { close((int)(hold - 1)); }
#endif
