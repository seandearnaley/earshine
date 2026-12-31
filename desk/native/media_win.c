// Windows: the media keys and the panel beside the volume, through SystemMediaTransportControls.
#define COBJMACROS
#define UNICODE
#define _UNICODE
#include "desk.h"
#include <windows.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.media.h>
#include <systemmediatransportcontrolsinterop.h>

void *desk_window(void);

typedef __x_ABI_CWindows_CMedia_CISystemMediaTransportControls Controls;
typedef __x_ABI_CWindows_CMedia_CISystemMediaTransportControls2 Controls2;
typedef __x_ABI_CWindows_CMedia_CISystemMediaTransportControlsDisplayUpdater Display;
typedef __x_ABI_CWindows_CMedia_CIMusicDisplayProperties Names;
typedef __x_ABI_CWindows_CMedia_CIMusicDisplayProperties2 Names2;
typedef __x_ABI_CWindows_CMedia_CISystemMediaTransportControlsTimelineProperties Line;
typedef __FITypedEventHandler_2_Windows__CMedia__CSystemMediaTransportControls_Windows__CMedia__CSystemMediaTransportControlsButtonPressedEventArgs OnKey;
typedef __FITypedEventHandler_2_Windows__CMedia__CSystemMediaTransportControls_Windows__CMedia__CSystemMediaTransportControlsButtonPressedEventArgsVtbl OnKeyCalls;
typedef __x_ABI_CWindows_CMedia_CISystemMediaTransportControlsButtonPressedEventArgs KeyArgs;
typedef __FITypedEventHandler_2_Windows__CMedia__CSystemMediaTransportControls_Windows__CMedia__CPlaybackPositionChangeRequestedEventArgs OnSeek;
typedef __FITypedEventHandler_2_Windows__CMedia__CSystemMediaTransportControls_Windows__CMedia__CPlaybackPositionChangeRequestedEventArgsVtbl OnSeekCalls;
typedef __x_ABI_CWindows_CMedia_CIPlaybackPositionChangeRequestedEventArgs SeekArgs;

// The headers name these but no library has them for C.
static const IID CONTROLS = {0x99fa3ff4, 0x1742, 0x42a6, {0x90, 0x2e, 0x08, 0x7d, 0x41, 0xf9, 0x65, 0xec}};
static const IID CONTROLS2 = {0xea98d2f6, 0x7f3c, 0x4af2, {0xa5, 0x86, 0x72, 0x88, 0x98, 0x08, 0xef, 0xb1}};
static const IID NAMES2 = {0x00368462, 0x97d3, 0x44b9, {0xb0, 0x0f, 0x00, 0x8a, 0xfc, 0xef, 0xaf, 0x18}};
static const IID LINE = {0x5125316a, 0xc3a2, 0x475b, {0x85, 0x07, 0x93, 0x53, 0x4d, 0xc8, 0x8f, 0x15}};
static const IID INTEROP = {0xddb0472d, 0xc911, 0x4a1f, {0x86, 0xd9, 0xdc, 0x3d, 0x71, 0xa9, 0x5f, 0x5a}};
static const IID ON_KEY = {0x0557e996, 0x7b23, 0x5bae, {0xaa, 0x81, 0xea, 0x0d, 0x67, 0x11, 0x43, 0xa4}};
static const IID ON_SEEK = {0x44e34f15, 0xbdc0, 0x50a7, {0xac, 0xe4, 0x39, 0xe9, 0x1f, 0xb7, 0x53, 0xf1}};
static const IID AGILE = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};

static Controls *controls;
static Controls2 *controls2;
static EventRegistrationToken key_token, seek_token;

static HSTRING hstring(const char *s) {
    HSTRING h = NULL;
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = n > 0 ? malloc((size_t)n * sizeof *w) : NULL;
    if (w && MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n)) WindowsCreateString(w, (UINT32)n - 1, &h);
    free(w);
    return h;
}

// Both are called on threads of the system's own, and live as long as the program.
static HRESULT query(void *self, REFIID id, void **out, const IID *own) {
    *out = IsEqualIID(id, &IID_IUnknown) || IsEqualIID(id, &AGILE) || IsEqualIID(id, own) ? self : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE key_query(OnKey *t, REFIID id, void **out) { return query(t, id, out, &ON_KEY); }
static ULONG STDMETHODCALLTYPE key_hold(OnKey *t) { (void)t; return 1; }
static HRESULT STDMETHODCALLTYPE key_pressed(OnKey *t, Controls *c, KeyArgs *a) {
    (void)t, (void)c;
    enum __x_ABI_CWindows_CMedia_CSystemMediaTransportControlsButton b;
    if (FAILED(a->lpVtbl->get_Button(a, &b))) return S_OK;
    switch (b) {
        case SystemMediaTransportControlsButton_Play: desk_key(KEY_PLAY); break;
        case SystemMediaTransportControlsButton_Pause: desk_key(KEY_PAUSE); break;
        case SystemMediaTransportControlsButton_Stop: desk_key(KEY_STOP); break;
        case SystemMediaTransportControlsButton_Next: desk_key(KEY_NEXT); break;
        case SystemMediaTransportControlsButton_Previous: desk_key(KEY_PREVIOUS); break;
        default: break;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE seek_query(OnSeek *t, REFIID id, void **out) { return query(t, id, out, &ON_SEEK); }
static ULONG STDMETHODCALLTYPE seek_hold(OnSeek *t) { (void)t; return 1; }
static HRESULT STDMETHODCALLTYPE seek_wanted(OnSeek *t, Controls *c, SeekArgs *a) {
    (void)t, (void)c;
    struct __x_ABI_CWindows_CFoundation_CTimeSpan to;
    if (SUCCEEDED(a->lpVtbl->get_RequestedPlaybackPosition(a, &to))) desk_seek((double)to.Duration / 1e7);
    return S_OK;
}
static OnKeyCalls key_calls = {key_query, key_hold, key_hold, key_pressed};
static OnSeekCalls seek_calls = {seek_query, seek_hold, seek_hold, seek_wanted};
static OnKey on_key = {&key_calls};
static OnSeek on_seek = {&seek_calls};

static int begin(void) {
    HWND h = desk_window();
    if (!h) return 0;
    HSTRING name = hstring("Windows.Media.SystemMediaTransportControls");
    ISystemMediaTransportControlsInterop *i = NULL;
    if (SUCCEEDED(RoGetActivationFactory(name, &INTEROP, (void **)&i))) {
        if (FAILED(i->lpVtbl->GetForWindow(i, h, &CONTROLS, (void **)&controls))) controls = NULL;
        i->lpVtbl->Release(i);
    }
    WindowsDeleteString(name);
    if (!controls) return 0;
    Controls *c = controls;
    c->lpVtbl->put_IsPlayEnabled(c, TRUE);
    c->lpVtbl->put_IsPauseEnabled(c, TRUE);
    c->lpVtbl->put_IsStopEnabled(c, TRUE);
    c->lpVtbl->put_IsNextEnabled(c, TRUE);
    c->lpVtbl->put_IsPreviousEnabled(c, TRUE);
    c->lpVtbl->add_ButtonPressed(c, &on_key, &key_token);
    if (SUCCEEDED(c->lpVtbl->QueryInterface(c, &CONTROLS2, (void **)&controls2)))
        controls2->lpVtbl->add_PlaybackPositionChangeRequested(controls2, &on_seek, &seek_token);
    else controls2 = NULL;
    return 1;
}

static void show_names(const Music *m) {
    Display *d = NULL;
    Names *n = NULL;
    Names2 *n2 = NULL;
    if (FAILED(controls->lpVtbl->get_DisplayUpdater(controls, &d))) return;
    d->lpVtbl->put_Type(d, MediaPlaybackType_Music);
    if (SUCCEEDED(d->lpVtbl->get_MusicProperties(d, &n))) {
        HSTRING title = hstring(m->title), artist = hstring(m->artist), album = hstring(m->album);
        n->lpVtbl->put_Title(n, title);
        n->lpVtbl->put_Artist(n, artist);
        if (SUCCEEDED(n->lpVtbl->QueryInterface(n, &NAMES2, (void **)&n2))) {
            n2->lpVtbl->put_AlbumTitle(n2, album);
            n2->lpVtbl->Release(n2);
        }
        WindowsDeleteString(title);
        WindowsDeleteString(artist);
        WindowsDeleteString(album);
        n->lpVtbl->Release(n);
    }
    d->lpVtbl->Update(d);
    d->lpVtbl->Release(d);
}

static void show_place(const Music *m) {
    HSTRING name = hstring("Windows.Media.SystemMediaTransportControlsTimelineProperties");
    IInspectable *made = NULL;
    Line *l = NULL;
    if (controls2 && SUCCEEDED(RoActivateInstance(name, &made))) {
        if (SUCCEEDED(made->lpVtbl->QueryInterface(made, &LINE, (void **)&l))) {
            struct __x_ABI_CWindows_CFoundation_CTimeSpan none = {0}, end = {(INT64)(m->seconds * 1e7)}, at = {(INT64)(m->at * 1e7)};
            l->lpVtbl->put_StartTime(l, none);
            l->lpVtbl->put_MinSeekTime(l, none);
            l->lpVtbl->put_EndTime(l, end);
            l->lpVtbl->put_MaxSeekTime(l, end);
            l->lpVtbl->put_Position(l, at);
            controls2->lpVtbl->UpdateTimelineProperties(controls2, l);
            l->lpVtbl->Release(l);
        }
        made->lpVtbl->Release(made);
    }
    WindowsDeleteString(name);
}

void desk_show(const Music *m) {
    if (!controls && (!m || !begin())) return;
    controls->lpVtbl->put_IsEnabled(controls, m != NULL);
    controls->lpVtbl->put_PlaybackStatus(controls, !m ? MediaPlaybackStatus_Closed : m->runs ? MediaPlaybackStatus_Playing : MediaPlaybackStatus_Paused);
    if (!m) return;
    show_names(m);
    show_place(m);
}

void desk_end(void) {
    if (!controls) return;
    desk_show(NULL);
    controls->lpVtbl->remove_ButtonPressed(controls, key_token);
    if (controls2) {
        controls2->lpVtbl->remove_PlaybackPositionChangeRequested(controls2, seek_token);
        controls2->lpVtbl->Release(controls2);
    }
    controls->lpVtbl->Release(controls);
    controls = NULL;
    controls2 = NULL;
}

void es_desk_fake_bus(const uint8_t *address, size_t len) { (void)address, (void)len; }
