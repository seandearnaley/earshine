// Watches only Earshine's own window (its largest), as Windows composes it: when it changed and how bright it was.
// cc -O2 tools/win_watch.c -lgdi32 -luser32 -o win_watch.exe
// usage: win_watch SECONDS OUT.txt    each line: time ns (same clock as the app), the same again, brightness
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static HWND found;
static LONG most;
static uint64_t now_ns(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint64_t)c.QuadPart / f.QuadPart * 1000000000u + (uint64_t)c.QuadPart % f.QuadPart * 1000000000u / f.QuadPart;
}
static BOOL CALLBACK look(HWND h, LPARAM u) {
    DWORD pid;
    char name[MAX_PATH] = "";
    DWORD n = sizeof name;
    if (!IsWindowVisible(h)) return TRUE;
    GetWindowThreadProcessId(h, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) { QueryFullProcessImageNameA(p, 0, name, &n); CloseHandle(p); }
    RECT r;
    if (strstr(name, "earshine.exe") && GetClientRect(h, &r) && r.right * r.bottom > most) { found = h; most = r.right * r.bottom; }
    return TRUE;
}
int main(int argc, char **argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    uint64_t end = now_ns() + (uint64_t)(atof(argv[1]) * 1e9);
    while (!found && now_ns() < end) { EnumWindows(look, 0); Sleep(20); }
    Sleep(3000);  // until it is as large as it is going to be
    EnumWindows(look, 0);
    if (!found) return 1;
    RECT r;
    GetClientRect(found, &r);
    int w = r.right, h = r.bottom;
    BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
    uint32_t *px;
    HDC dc = CreateCompatibleDC(NULL);
    SelectObject(dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0));
    FILE *f = fopen(argv[2], "w");
    double last = -1;
    int polls = 0;
    while (now_ns() < end && IsWindow(found)) {
        if (!PrintWindow(found, dc, 1 | 2)) break; // client area only, full content
        GdiFlush();
        uint64_t t = now_ns(), sum = 0, n = 0;
        for (int i = 0; i < w * h; i += 7) { uint32_t p = px[i]; sum += (p & 255) + (p >> 8 & 255) + (p >> 16 & 255); n += 3; }
        double v = (double)sum / (double)n;
        polls++;
        if (v != last) { fprintf(f, "%llu %llu %.3f\n", (unsigned long long)t, (unsigned long long)t, v); last = v; }
        Sleep(1);
    }
    fclose(f);
    printf("%dx%d, %d looks\n", w, h, polls);
    return 0;
}
