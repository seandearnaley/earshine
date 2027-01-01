// Windows: an OLE drop target on Blood's window, and dialogs on a thread of their own.
#define COBJMACROS
#define UNICODE
#define _UNICODE
#include "desk.h"
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HWND window;  // the player's
static double points = 1;  // pixels in a point

// Earshine is a window program, so a console it was started from does not show what it says. Only who wrote an option wants to
// read something, and Ctrl+C there would end us.
static void use_console(void) {
    if (!wcsstr(GetCommandLineW(), L" --") || GetStdHandle(STD_OUTPUT_HANDLE) || !AttachConsole(ATTACH_PARENT_PROCESS)) return;
    HANDLE out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (out == INVALID_HANDLE_VALUE) return;
    SetStdHandle(STD_OUTPUT_HANDLE, out);
    SetStdHandle(STD_ERROR_HANDLE, out);
    if (!freopen("CONOUT$", "w", stderr)) return;
    setvbuf(stderr, NULL, _IONBF, 0);
}

__attribute__((constructor)) static void prepare(void) {
    // Explorer starts us in the folder of the song. A library that the system lacks would be looked for there.
    SetDllDirectoryW(L"");
    // For release/earshine.iss: it cannot remove a program that runs. The handle goes with us.
    CreateMutexW(NULL, FALSE, L"Earshine");
    use_console();
    // Blood's coloured letters need 32 MB of memory, and it only draws the list with them: the same window then has two kinds.
    if (!GetEnvironmentVariableA("BLOOD_UI_CLEARTYPE", NULL, 0)) SetEnvironmentVariableA("BLOOD_UI_CLEARTYPE", "0");
}

static char *utf8(const wchar_t *w, size_t *len) {  // with its zero
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = n > 0 ? malloc((size_t)n) : NULL;
    if (s) WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    *len = s ? (size_t)n : 0;
    return s;
}

typedef struct { char *data; size_t len, cap; } Texts;

static void add(Texts *t, const wchar_t *w) {
    size_t n;
    char *s = utf8(w, &n);
    if (s && t->len + n > t->cap) {
        size_t cap = (t->len + n) * 2;
        char *d = realloc(t->data, cap);
        if (d) t->data = d, t->cap = cap;
        else n = 0;
    }
    if (s && n) memcpy(t->data + t->len, s, n), t->len += n;
    free(s);
}

static int take(HDROP drop, int x, int y) {
    Texts t = {0};
    UINT n = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
    for (UINT i = 0; i < n; i++) {
        UINT len = DragQueryFileW(drop, i, NULL, 0) + 1;
        wchar_t *w = malloc(len * sizeof *w);
        if (w && DragQueryFileW(drop, i, w, len)) add(&t, w);
        free(w);
    }
    if (t.len) desk_event('D', x, y, t.data, t.len);
    else desk_event('L', 0, 0, NULL, 0);
    int any = t.len > 0;
    free(t.data);
    return any;
}

// ------------------------------------------------------------------ dropped files

static FORMATETC files = {CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
static int wanted;

static void place(POINTL at, int *x, int *y) {
    POINT p = {at.x, at.y};
    ScreenToClient(window, &p);
    *x = (int)(p.x / points);
    *y = (int)(p.y / points);
}

static HRESULT STDMETHODCALLTYPE query(IDropTarget *t, REFIID id, void **out) {
    if (IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IDropTarget)) { *out = t; return S_OK; }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE hold(IDropTarget *t) { (void)t; return 1; }  // it is never freed

static HRESULT STDMETHODCALLTYPE over(IDropTarget *t, DWORD keys, POINTL at, DWORD *effect) {
    (void)t, (void)keys;
    int x, y;
    place(at, &x, &y);
    if (wanted) desk_event('H', x, y, NULL, 0);
    *effect = wanted ? *effect & DROPEFFECT_COPY : DROPEFFECT_NONE;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE enter(IDropTarget *t, IDataObject *data, DWORD keys, POINTL at, DWORD *effect) {
    wanted = IDataObject_QueryGetData(data, &files) == S_OK;
    return over(t, keys, at, effect);
}
static HRESULT STDMETHODCALLTYPE leave(IDropTarget *t) {
    (void)t;
    if (wanted) desk_event('L', 0, 0, NULL, 0);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE drop(IDropTarget *t, IDataObject *data, DWORD keys, POINTL at, DWORD *effect) {
    (void)t, (void)keys;
    int x, y, any = 0;
    place(at, &x, &y);
    STGMEDIUM m;
    if (wanted && IDataObject_GetData(data, &files, &m) == S_OK) {
        any = take((HDROP)m.hGlobal, x, y);
        ReleaseStgMedium(&m);
    } else if (wanted) desk_event('L', 0, 0, NULL, 0);
    *effect = any ? *effect & DROPEFFECT_COPY : DROPEFFECT_NONE;
    return S_OK;
}

static IDropTargetVtbl calls = {query, hold, hold, enter, over, leave, drop};
static IDropTarget target = {&calls};

static BOOL CALLBACK look(HWND h, LPARAM out) {
    wchar_t name[32];
    if (h == window || !GetClassNameW(h, name, 32) || wcscmp(name, L"BloodUiWindowClass")) return TRUE;
    *(HWND *)out = h;
    return FALSE;
}

void *desk_window(void) { return window; }

// Otherwise the folder of the first song could not be moved, and its stick not be taken out.
void es_desk_leave_folder(void) {
    wchar_t to[MAX_PATH];
    UINT n = GetSystemDirectoryW(to, MAX_PATH);
    if (n && n < MAX_PATH) SetCurrentDirectoryW(to);
}

void es_desk_sorry(const uint8_t *text, size_t len) {
    if (GetStdHandle(STD_ERROR_HANDLE)) return;  // it was read there
    wchar_t w[512];
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, w, 511);
    w[n > 0 ? n : 0] = 0;
    MessageBoxW(NULL, w, L"Earshine", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

uint64_t es_desk_asked(uint8_t *paths, size_t cap) { (void)paths, (void)cap; return 0; }

void es_desk_give_front(void) { AllowSetForegroundWindow(ASFW_ANY); }
void es_desk_to_front(void) {
    if (!window || !IsWindow(window)) return;
    if (IsIconic(window)) ShowWindow(window, SW_RESTORE);
    SetForegroundWindow(window);
}

uint32_t es_desk_attach(double scale) {
    if (scale > 0) points = scale;
    if (window && IsWindow(window)) return 1;
    HWND h = NULL;
    EnumThreadWindows(GetCurrentThreadId(), look, (LPARAM)&h);
    if (!h) return 0;
    if (FAILED(OleInitialize(NULL))) return 0;
    window = h;
    return SUCCEEDED(RegisterDragDrop(h, &target));
}

// ------------------------------------------------------------------ dialogs

typedef struct { uint32_t kind; wchar_t name[4096]; } Ask;

static void keep(IShellItem *item, Texts *t) {
    wchar_t *w = NULL;
    if (SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &w))) add(t, w);
    CoTaskMemFree(w);
}

static HRESULT ask_open(const Ask *a, Texts *t) {
    IFileOpenDialog *d = NULL;
    IShellItemArray *items = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d);
    if (FAILED(hr)) return hr;
    static const COMDLG_FILTERSPEC music[] = {
        {L"Music and playlists", L"*.mp3;*.m4a;*.flac;*.wav;*.m3u;*.m3u8"}, {L"All files", L"*.*"}};
    FILEOPENDIALOGOPTIONS o = 0;
    IFileOpenDialog_GetOptions(d, &o);
    IFileOpenDialog_SetOptions(d, o | FOS_FORCEFILESYSTEM | FOS_ALLOWMULTISELECT | (a->kind == 1 ? FOS_PICKFOLDERS : 0));
    if (a->kind == 0) IFileOpenDialog_SetFileTypes(d, 2, music);
    IFileOpenDialog_SetOkButtonLabel(d, L"Add");
    hr = IFileOpenDialog_Show(d, window);
    if (SUCCEEDED(hr)) hr = IFileOpenDialog_GetResults(d, &items);
    DWORD n = 0;
    if (SUCCEEDED(hr)) IShellItemArray_GetCount(items, &n);
    for (DWORD i = 0; i < n; i++) {
        IShellItem *item;
        if (FAILED(IShellItemArray_GetItemAt(items, i, &item))) continue;
        keep(item, t);
        IShellItem_Release(item);
    }
    if (items) IShellItemArray_Release(items);
    IFileOpenDialog_Release(d);
    return hr;
}

static HRESULT ask_save(Ask *a, Texts *t) {
    IFileSaveDialog *d = NULL;
    IShellItem *item = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileSaveDialog, (void **)&d);
    if (FAILED(hr)) return hr;
    static const COMDLG_FILTERSPEC list[] = {{L"Playlist", L"*.m3u8"}}, song[] = {{L"FLAC", L"*.flac"}, {L"WAV", L"*.wav"}};
    wchar_t *name = a->name, *slash = wcsrchr(a->name, L'\\'), *dot = wcsrchr(a->name, L'.');
    if (a->kind == 3) {
        IFileSaveDialog_SetFileTypes(d, 2, song);
        // The ending follows the kind that is chosen.
        int wav = dot && !_wcsicmp(dot, L".wav");
        IFileSaveDialog_SetFileTypeIndex(d, wav ? 2 : 1);
        IFileSaveDialog_SetDefaultExtension(d, wav ? L"wav" : L"flac");
        if (slash) {
            IShellItem *folder = NULL;
            name = slash + 1;
            wchar_t first = *name;
            *name = 0;
            if (SUCCEEDED(SHCreateItemFromParsingName(a->name, NULL, &IID_IShellItem, (void **)&folder))) {
                IFileSaveDialog_SetFolder(d, folder);
                IShellItem_Release(folder);
            }
            *name = first;
        }
    } else {
        IFileSaveDialog_SetFileTypes(d, 1, list);
        IFileSaveDialog_SetDefaultExtension(d, L"m3u8");
    }
    IFileSaveDialog_SetFileName(d, name);
    hr = IFileSaveDialog_Show(d, window);
    if (SUCCEEDED(hr)) hr = IFileSaveDialog_GetResult(d, &item);
    if (SUCCEEDED(hr)) {
        keep(item, t);
        IShellItem_Release(item);
    }
    IFileSaveDialog_Release(d);
    return hr;
}

static DWORD WINAPI run(void *arg) {
    Ask *a = arg;
    Texts t = {0};
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    HRESULT hr = FAILED(com) ? com : a->kind >= 2 ? ask_save(a, &t) : ask_open(a, &t);
    static const char why[] = "Windows could not open its file dialog.";
    if (t.len) desk_picked('P', t.data, t.len);
    else if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED) || SUCCEEDED(hr)) desk_picked('N', "", 1);
    else desk_picked('N', why, sizeof why);
    if (SUCCEEDED(com)) CoUninitialize();
    free(t.data);
    free(a);
    return 0;
}

uint32_t es_desk_pick(uint32_t kind, const uint8_t *name, size_t len) {
    if (!desk_open_dialog()) return 0;
    Ask *a = calloc(1, sizeof *a);
    if (a) {
        a->kind = kind;
        if (len) MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, a->name, 4095);
        HANDLE t = CreateThread(NULL, 0, run, a, 0, NULL);
        if (t) { CloseHandle(t); return 1; }
        free(a);
    }
    static const char why[] = "There is not enough memory for a file dialog.";
    desk_picked('N', why, sizeof why);
    return 1;
}

static DWORD WINAPI show(void *arg) {
    wchar_t *path = arg;
    DWORD is = GetFileAttributesW(path);
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (is == INVALID_FILE_ATTRIBUTES || !(is & FILE_ATTRIBUTE_DIRECTORY) || desk_alone() ||
        (INT_PTR)ShellExecuteW(NULL, L"explore", path, NULL, NULL, SW_SHOWNORMAL) <= 32) desk_no_folder();
    if (SUCCEEDED(com)) CoUninitialize();
    free(path);
    return 0;
}

void es_desk_show_folder(const uint8_t *path, size_t len) {
    wchar_t *w = calloc(len + 1, sizeof *w);
    HANDLE t = NULL;
    if (w) {
        if (len) MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)len, w, (int)len);
        for (wchar_t *c = w; *c; c++) if (*c == L'/') *c = L'\\';
        t = CreateThread(NULL, 0, show, w, 0, NULL);
    }
    if (t) CloseHandle(t);
    else free(w), desk_no_folder();
}

// ------------------------------------------------------------------ the Recycle Bin
// Where a drive has none, Windows would delete the file for good without a word. It says so just before, and is stopped there.

typedef struct { IFileOperationProgressSink sink; int recycled; wchar_t *path, *place; } Bin;

static HRESULT STDMETHODCALLTYPE bin_query(IFileOperationProgressSink *s, REFIID id, void **out) {
    int ours = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &IID_IFileOperationProgressSink);
    *out = ours ? s : NULL;
    return ours ? S_OK : E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE bin_hold(IFileOperationProgressSink *s) { (void)s; return 1; }  // it lives on the stack
static HRESULT STDMETHODCALLTYPE bin_start(IFileOperationProgressSink *s) { (void)s; return S_OK; }
static HRESULT STDMETHODCALLTYPE bin_finish(IFileOperationProgressSink *s, HRESULT hr) { (void)s, (void)hr; return S_OK; }
static HRESULT STDMETHODCALLTYPE bin_pre_rename(IFileOperationProgressSink *s, DWORD f, IShellItem *i, LPCWSTR n) { (void)s, (void)f, (void)i, (void)n; return E_ABORT; }
static HRESULT STDMETHODCALLTYPE bin_post_rename(IFileOperationProgressSink *s, DWORD f, IShellItem *i, LPCWSTR n, HRESULT hr, IShellItem *o) { (void)s, (void)f, (void)i, (void)n, (void)hr, (void)o; return S_OK; }
static HRESULT STDMETHODCALLTYPE bin_pre_to(IFileOperationProgressSink *s, DWORD f, IShellItem *i, IShellItem *to, LPCWSTR n) { (void)s, (void)f, (void)i, (void)to, (void)n; return S_OK; }
static HRESULT STDMETHODCALLTYPE bin_post_to(IFileOperationProgressSink *s, DWORD f, IShellItem *i, IShellItem *to, LPCWSTR n, HRESULT hr, IShellItem *o) { (void)s, (void)f, (void)i, (void)to, (void)n, (void)hr, (void)o; return S_OK; }
static HRESULT STDMETHODCALLTYPE bin_pre_delete(IFileOperationProgressSink *s, DWORD flags, IShellItem *i) {
    (void)s, (void)i;
    return flags & TSF_DELETE_RECYCLE_IF_POSSIBLE ? S_OK : E_ABORT;
}
static HRESULT STDMETHODCALLTYPE bin_post_delete(IFileOperationProgressSink *s, DWORD flags, IShellItem *i, HRESULT hr, IShellItem *now) {
    (void)flags, (void)i;
    Bin *b = (Bin *)s;
    b->recycled = SUCCEEDED(hr) && now;
    if (b->recycled) IShellItem_GetDisplayName(now, SIGDN_FILESYSPATH, &b->place);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE bin_pre_new(IFileOperationProgressSink *s, DWORD f, IShellItem *to, LPCWSTR n) { (void)s, (void)f, (void)to, (void)n; return E_ABORT; }
static HRESULT STDMETHODCALLTYPE bin_post_new(IFileOperationProgressSink *s, DWORD f, IShellItem *to, LPCWSTR n, LPCWSTR t, DWORD a, HRESULT hr, IShellItem *o) { (void)s, (void)f, (void)to, (void)n, (void)t, (void)a, (void)hr, (void)o; return S_OK; }
static HRESULT STDMETHODCALLTYPE bin_progress(IFileOperationProgressSink *s, UINT all, UINT done) { (void)s, (void)all, (void)done; return S_OK; }

static IFileOperationProgressSinkVtbl bin_calls = {
    bin_query, bin_hold, bin_hold, bin_start, bin_finish, bin_pre_rename, bin_post_rename, bin_pre_to, bin_post_to, bin_pre_to, bin_post_to,
    bin_pre_delete, bin_post_delete, bin_pre_new, bin_post_new, bin_progress, bin_start, bin_start, bin_start};

static DWORD WINAPI recycle(void *arg) {
    Bin *b = arg;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOperation *o = NULL;
    IShellItem *item = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_FileOperation, NULL, CLSCTX_ALL, &IID_IFileOperation, (void **)&o)) &&
        SUCCEEDED(SHCreateItemFromParsingName(b->path, NULL, &IID_IShellItem, (void **)&item)) &&
        SUCCEEDED(IFileOperation_SetOperationFlags(o, FOF_NO_UI | FOF_ALLOWUNDO | FOFX_RECYCLEONDELETE | FOFX_EARLYFAILURE)) &&
        SUCCEEDED(IFileOperation_DeleteItem(o, item, &b->sink))) IFileOperation_PerformOperations(o);
    if (item) IShellItem_Release(item);
    if (o) IFileOperation_Release(o);
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

int64_t es_desk_throw_away(const uint8_t *path, size_t len, uint8_t *place, size_t cap) {
    Bin b = {.sink = {&bin_calls}, .path = calloc(len + 1, sizeof(wchar_t))};
    if (!b.path) return -1;
    if (len) MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)len, b.path, (int)len);
    for (wchar_t *c = b.path; *c; c++) if (*c == L'/') *c = L'\\';
    DWORD is = GetFileAttributesW(b.path);
    // On a thread of its own: the caller's may be set up in another way.
    HANDLE t = is != INVALID_FILE_ATTRIBUTES && !(is & FILE_ATTRIBUTE_DIRECTORY) ? CreateThread(NULL, 0, recycle, &b, 0, NULL) : NULL;
    if (t) {
        WaitForSingleObject(t, INFINITE);
        CloseHandle(t);
    }
    size_t n = 0;
    char *s = b.place ? utf8(b.place, &n) : NULL;
    if (n) n--;  // its zero
    if (n > cap) n = 0;
    if (s && n) memcpy(place, s, n);
    free(s);
    CoTaskMemFree(b.place);
    free(b.path);
    return b.recycled ? (int64_t)n : -1;
}

// ------------------------------------------------------------------ the windows and the display

static int cloaked(HWND h) {  // on another desktop, say
    DWORD c = 0;
    return SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &c, sizeof c)) && c;
}

// One window that hides ours whole. Several that do it together are not looked for.
static int covered(HWND h) {
    RECT ours, theirs, both;
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &ours, sizeof ours))) return 0;
    for (HWND o = GetWindow(h, GW_HWNDPREV); o; o = GetWindow(o, GW_HWNDPREV)) {
        if (!IsWindowVisible(o) || IsIconic(o) || cloaked(o)) continue;
        // Something may shine through these. Not through ours, though they have such a style too.
        DWORD whose = 0;
        GetWindowThreadProcessId(o, &whose);
        if (whose != GetCurrentProcessId() && GetWindowLongPtrW(o, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOREDIRECTIONBITMAP)) continue;
        if (FAILED(DwmGetWindowAttribute(o, DWMWA_EXTENDED_FRAME_BOUNDS, &theirs, sizeof theirs))) continue;
        if (IntersectRect(&both, &ours, &theirs) && EqualRect(&both, &ours)) return 1;
    }
    return 0;
}

static HWND own_window(void) {
    HWND h = NULL;
    if (window) EnumThreadWindows(GetCurrentThreadId(), look, (LPARAM)&h);
    return h;
}

uint32_t es_desk_window(uint32_t own) {
    HWND h = own ? own_window() : window;
    if (!h || !IsWindow(h)) return 0;
    // Full is a window without a frame, as large as its screen.
    RECT r;
    MONITORINFO m = {.cbSize = sizeof m};
    int full = !(GetWindowLongPtrW(h, GWL_STYLE) & WS_THICKFRAME) && GetWindowRect(h, &r) &&
        GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m) && EqualRect(&r, &m.rcMonitor);
    return 1 | (full ? 2 : 0) | (IsIconic(h) || cloaked(h) || covered(h) ? 4 : 0);
}

// Nobody tells here when a picture was on the screen.
void es_desk_carry(uint32_t own, uint64_t asked_ns) { (void)own, (void)asked_ns; }
uint32_t es_desk_seen(uint64_t *asked_ns, uint64_t *seen_ns) { (void)asked_ns, (void)seen_ns; return 0; }

uint64_t es_desk_frame_ns(uint32_t own) {
    HWND h = own ? own_window() : window;
    MONITORINFOEXW m = {.cbSize = sizeof m};
    DEVMODEW d = {.dmSize = sizeof d};
    if (!h || !IsWindow(h) || !GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), (MONITORINFO *)&m)) return 0;
    // 0 and 1 stand for whatever the screen does by itself.
    return EnumDisplaySettingsW(m.szDevice, ENUM_CURRENT_SETTINGS, &d) && d.dmDisplayFrequency > 1 ? 1000000000u / d.dmDisplayFrequency : 0;
}

// The system counts, so each time only once.
void es_desk_pointer(uint32_t show) {
    static int gone;
    if (gone == !show) return;
    gone = !show;
    ShowCursor(show != 0);
}

void desk_awake(int on) { SetThreadExecutionState(on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED : ES_CONTINUOUS); }

uint32_t es_desk_still(void) {
    BOOL moves = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moves, 0) && !moves;
}

// ------------------------------------------------------------------ tests

void es_desk_fake_drop(const uint8_t *paths, size_t len) {
    int n = len ? MultiByteToWideChar(CP_UTF8, 0, (const char *)paths, (int)len, NULL, 0) : 0;
    HGLOBAL g = GlobalAlloc(GHND, sizeof(DROPFILES) + (size_t)(n + 1) * sizeof(wchar_t));
    DROPFILES *d = g ? GlobalLock(g) : NULL;
    if (!d) return;
    d->pFiles = sizeof *d;
    d->fWide = TRUE;
    if (n) MultiByteToWideChar(CP_UTF8, 0, (const char *)paths, (int)len, (wchar_t *)(d + 1), n);
    GlobalUnlock(g);
    take((HDROP)g, 0, 0);
    GlobalFree(g);
}
