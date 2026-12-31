// Windows: an OLE drop target on Blood's window, and dialogs on a thread of their own.
#define COBJMACROS
#define UNICODE
#define _UNICODE
#include "desk.h"
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdlib.h>
#include <string.h>

static HWND window;
static double points = 1;  // pixels in a point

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
    if (!GetClassNameW(h, name, 32) || wcscmp(name, L"BloodUiWindowClass")) return TRUE;
    *(HWND *)out = h;
    return FALSE;
}

void *desk_window(void) { return window; }

uint32_t es_desk_attach(double scale) {
    if (scale > 0) points = scale;
    HWND h = NULL;
    EnumThreadWindows(GetCurrentThreadId(), look, (LPARAM)&h);
    if (!h) return 0;
    if (h == window) return 1;
    if (FAILED(OleInitialize(NULL))) return 0;
    window = h;
    return SUCCEEDED(RegisterDragDrop(h, &target));
}

// ------------------------------------------------------------------ dialogs

typedef struct { uint32_t kind; wchar_t name[260]; } Ask;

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

static HRESULT ask_save(const Ask *a, Texts *t) {
    IFileSaveDialog *d = NULL;
    IShellItem *item = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileSaveDialog, (void **)&d);
    if (FAILED(hr)) return hr;
    static const COMDLG_FILTERSPEC list[] = {{L"Playlist", L"*.m3u8"}};
    IFileSaveDialog_SetFileTypes(d, 1, list);
    IFileSaveDialog_SetDefaultExtension(d, L"m3u8");
    IFileSaveDialog_SetFileName(d, a->name);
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
    HRESULT hr = FAILED(com) ? com : a->kind == 2 ? ask_save(a, &t) : ask_open(a, &t);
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
        if (len) MultiByteToWideChar(CP_UTF8, 0, (const char *)name, (int)len, a->name, 259);
        HANDLE t = CreateThread(NULL, 0, run, a, 0, NULL);
        if (t) { CloseHandle(t); return 1; }
        free(a);
    }
    static const char why[] = "There is not enough memory for a file dialog.";
    desk_picked('N', why, sizeof why);
    return 1;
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
