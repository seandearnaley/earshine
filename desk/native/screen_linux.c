// Linux: what X11 knows of the windows, and what the desktop is asked for over D-Bus.
#include "desk.h"
#include <dbus/dbus.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <xcb/randr.h>
#include <xcb/xcb.h>

xcb_connection_t *desk_x(xcb_window_t *root);  // our own connection, or NULL
xcb_window_t desk_x_window(int of_visual);

enum { STATE, FULL, HIDDEN, STACKING, OPAQUE, OPACITY, ATOMS };
static const char *const names[ATOMS] = {"_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN", "_NET_WM_STATE_HIDDEN",
    "_NET_CLIENT_LIST_STACKING", "_NET_WM_OPAQUE_REGION", "_NET_WM_WINDOW_OPACITY"};
static xcb_atom_t atoms[ATOMS];

static uint32_t *numbers(xcb_connection_t *c, xcb_window_t w, int which, int *n) {
    xcb_get_property_reply_t *r = xcb_get_property_reply(c, xcb_get_property(c, 0, w, atoms[which], XCB_GET_PROPERTY_TYPE_ANY, 0, 4096), NULL);
    uint32_t *out = NULL;
    *n = r && r->format == 32 ? xcb_get_property_value_length(r) / 4 : 0;
    if (*n && (out = malloc((size_t)*n * 4))) memcpy(out, xcb_get_property_value(r), (size_t)*n * 4);
    if (!out) *n = 0;
    free(r);
    return out;
}

static int has(const uint32_t *list, int n, uint32_t it) {
    for (int i = 0; i < n; i++) if (list[i] == it) return 1;
    return 0;
}

typedef struct { int x, y, w, h, depth, seen; } Place;

static Place place(xcb_connection_t *c, xcb_window_t root, xcb_window_t w) {
    Place p = {0};
    xcb_get_geometry_cookie_t g = xcb_get_geometry(c, w);
    xcb_translate_coordinates_cookie_t t = xcb_translate_coordinates(c, w, root, 0, 0);
    xcb_get_window_attributes_cookie_t a = xcb_get_window_attributes(c, w);
    xcb_get_geometry_reply_t *gr = xcb_get_geometry_reply(c, g, NULL);
    xcb_translate_coordinates_reply_t *tr = xcb_translate_coordinates_reply(c, t, NULL);
    xcb_get_window_attributes_reply_t *ar = xcb_get_window_attributes_reply(c, a, NULL);
    if (gr && tr && ar) p = (Place){tr->dst_x, tr->dst_y, gr->width, gr->height, gr->depth, ar->map_state == XCB_MAP_STATE_VIEWABLE};
    free(gr), free(tr), free(ar);
    return p;
}

static int inside(Place a, int x, int y, int w, int h) { return a.x >= x && a.y >= y && a.x + a.w <= x + w && a.y + a.h <= y + h; }

// One window that hides ours whole. Several that do it together, and those of Wayland programs, are not seen from here.
static int covered(xcb_connection_t *c, xcb_window_t root, xcb_window_t ours, Place at) {
    int n, found = 0;
    uint32_t *all = numbers(c, root, STACKING, &n);  // the highest is the last
    for (int i = n - 1; i >= 0 && all[i] != ours && !found; i--) {
        Place p = place(c, root, all[i]);
        if (!p.seen || !inside(at, p.x, p.y, p.w, p.h)) continue;
        int m;
        uint32_t *s = numbers(c, all[i], STATE, &m);
        int away = has(s, m, atoms[HIDDEN]);
        free(s);
        s = numbers(c, all[i], OPACITY, &m);
        int thin = m && s[0] != UINT32_MAX;
        free(s);
        if (away || thin) continue;
        if (p.depth < 32) { found = 1; break; }
        // It may let something through, but says where it does not.
        s = numbers(c, all[i], OPAQUE, &m);
        for (int k = 0; k + 3 < m; k += 4) found |= inside(at, p.x + (int)s[k], p.y + (int)s[k + 1], (int)s[k + 2], (int)s[k + 3]);
        free(s);
    }
    free(all);
    return found;
}

uint32_t es_desk_window(uint32_t own) {
    xcb_window_t root, w = desk_x_window(own != 0);
    xcb_connection_t *c = desk_x(&root);
    if (!c || !w) return 0;
    if (!atoms[0]) {
        xcb_intern_atom_cookie_t asked[ATOMS];
        for (int i = 0; i < ATOMS; i++) asked[i] = xcb_intern_atom(c, 0, (uint16_t)strlen(names[i]), names[i]);
        for (int i = 0; i < ATOMS; i++) {
            xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, asked[i], NULL);
            atoms[i] = r ? r->atom : 0;
            free(r);
        }
    }
    Place at = place(c, root, w);
    if (!at.w) return 0;  // it is gone
    int n;
    uint32_t *s = numbers(c, w, STATE, &n);
    uint32_t out = 1 | (has(s, n, atoms[FULL]) ? 2 : 0) | (has(s, n, atoms[HIDDEN]) ? 4 : 0);
    free(s);
    if (!(out & 4) && at.seen && covered(c, root, w, at)) out |= 4;
    return out;
}

// Nobody tells here when a picture was on the screen.
void es_desk_carry(uint32_t own, uint64_t asked_ns) { (void)own, (void)asked_ns; }
uint32_t es_desk_seen(uint64_t *asked_ns, uint64_t *seen_ns) { (void)asked_ns, (void)seen_ns; return 0; }

static uint64_t frame_of(const xcb_randr_get_screen_resources_current_reply_t *all, xcb_randr_mode_t mode) {
    const xcb_randr_mode_info_t *m = xcb_randr_get_screen_resources_current_modes(all);
    for (int i = 0; i < xcb_randr_get_screen_resources_current_modes_length(all); i++)
        if (m[i].id == mode && m[i].dot_clock) return (uint64_t)m[i].htotal * m[i].vtotal * 1000000000u / m[i].dot_clock;
    return 0;
}

uint64_t es_desk_frame_ns(uint32_t own) {
    xcb_window_t root, w = desk_x_window(own != 0);
    xcb_connection_t *c = desk_x(&root);
    if (!c || !w) return 0;
    const xcb_query_extension_reply_t *there = xcb_get_extension_data(c, &xcb_randr_id);
    if (!there || !there->present) return 0;
    Place at = place(c, root, w);
    int x = at.x + at.w / 2, y = at.y + at.h / 2;
    xcb_randr_get_screen_resources_current_reply_t *all =
        xcb_randr_get_screen_resources_current_reply(c, xcb_randr_get_screen_resources_current(c, root), NULL);
    uint64_t ns = 0;
    const xcb_randr_crtc_t *screens = all ? xcb_randr_get_screen_resources_current_crtcs(all) : NULL;
    for (int i = 0; all && !ns && i < xcb_randr_get_screen_resources_current_crtcs_length(all); i++) {
        xcb_randr_get_crtc_info_reply_t *s = xcb_randr_get_crtc_info_reply(c, xcb_randr_get_crtc_info(c, screens[i], all->config_timestamp), NULL);
        if (s && s->mode && x >= s->x && x < s->x + s->width && y >= s->y && y < s->y + s->height) ns = frame_of(all, s->mode);
        free(s);
    }
    free(all);
    return ns;
}

void es_desk_pointer(uint32_t show) {
    static xcb_cursor_t none;
    xcb_window_t root, w = desk_x_window(1);
    xcb_connection_t *c = desk_x(&root);
    if (!c || !w) return;
    if (!none) {
        xcb_pixmap_t p = xcb_generate_id(c);
        xcb_create_pixmap(c, 1, p, root, 1, 1);
        xcb_gcontext_t g = xcb_generate_id(c);
        xcb_create_gc(c, g, p, 0, NULL);  // draws with 0 at first
        xcb_poly_fill_rectangle(c, p, g, 1, &(xcb_rectangle_t){0, 0, 1, 1});
        none = xcb_generate_id(c);
        xcb_create_cursor(c, none, p, p, 0, 0, 0, 0, 0, 0, 0, 0);
        xcb_free_gc(c, g);
        xcb_free_pixmap(c, p);
    }
    uint32_t cursor = show ? XCB_CURSOR_NONE : none;
    xcb_change_window_attributes(c, w, XCB_CW_CURSOR, &cursor);
    xcb_flush(c);
}

// ------------------------------------------------------------------ over D-Bus, each on a thread, as a bus may not answer

static DBusConnection *bus(void) {
    // Without an address libdbus would start a bus of its own, which nobody listens to.
    const char *a = getenv("DBUS_SESSION_BUS_ADDRESS");
    DBusConnection *c = a && *a && !desk_alone() ? dbus_bus_get_private(DBUS_BUS_SESSION, NULL) : NULL;
    if (c) dbus_connection_set_exit_on_disconnect(c, 0);
    return c;
}

static void leave(DBusConnection *c) {
    dbus_connection_close(c);
    dbus_connection_unref(c);
}

static DBusMessage *call(DBusConnection *c, DBusMessage *m) {
    DBusMessage *r = m ? dbus_connection_send_with_reply_and_block(c, m, 5000, NULL) : NULL;
    if (m) dbus_message_unref(m);
    return r;
}

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int wanted, holder;  // behind the gate

#define SAVER "org.freedesktop.ScreenSaver"

// Holds the display for as long as it is wanted. The desktop also lets go when the connection ends.
static void *hold(void *unused) {
    DBusConnection *c = bus();
    dbus_uint32_t cookie = 0;
    const char *app = "Earshine", *why = "Showing a visual in full screen";
    DBusMessage *r = NULL, *m = c ? dbus_message_new_method_call(SAVER, "/org/freedesktop/ScreenSaver", SAVER, "Inhibit") : NULL;
    if (m) {
        dbus_message_append_args(m, DBUS_TYPE_STRING, &app, DBUS_TYPE_STRING, &why, DBUS_TYPE_INVALID);
        r = call(c, m);
    }
    int held = r && dbus_message_get_args(r, NULL, DBUS_TYPE_UINT32, &cookie, DBUS_TYPE_INVALID);
    if (r) dbus_message_unref(r);
    pthread_mutex_lock(&gate);
    while (wanted) pthread_cond_wait(&changed, &gate);
    holder = 0;
    pthread_mutex_unlock(&gate);
    if (held && (m = dbus_message_new_method_call(SAVER, "/org/freedesktop/ScreenSaver", SAVER, "UnInhibit"))) {
        dbus_message_append_args(m, DBUS_TYPE_UINT32, &cookie, DBUS_TYPE_INVALID);
        if ((r = call(c, m))) dbus_message_unref(r);
    }
    if (c) leave(c);
    return unused;
}

void desk_awake(int on) {
    dbus_threads_init_default();
    pthread_mutex_lock(&gate);
    wanted = on;
    pthread_t t;
    if (on && !holder && !pthread_create(&t, NULL, hold, NULL)) {
        holder = 1;
        pthread_detach(t);
    }
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&gate);
}

static atomic_int little;

// One of the desktop's settings as a number, or -1.
static int setting(DBusConnection *c, const char *space, const char *key) {
    DBusMessage *m = dbus_message_new_method_call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                                  "org.freedesktop.portal.Settings", "Read");
    if (m) dbus_message_append_args(m, DBUS_TYPE_STRING, &space, DBUS_TYPE_STRING, &key, DBUS_TYPE_INVALID);
    DBusMessage *r = call(c, m);
    DBusMessageIter it, in;
    int out = -1;
    if (r && dbus_message_iter_init(r, &it)) {
        while (dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT) {
            dbus_message_iter_recurse(&it, &in);
            it = in;
        }
        dbus_uint32_t v = 0;  // both kinds are this large
        int type = dbus_message_iter_get_arg_type(&it);
        if (type == DBUS_TYPE_BOOLEAN || type == DBUS_TYPE_UINT32) {
            dbus_message_iter_get_basic(&it, &v);
            out = (int)v;
        }
    }
    if (r) dbus_message_unref(r);
    return out;
}

static void *look(void *unused) {
    DBusConnection *c = bus();
    if (!c) return unused;
    atomic_store(&little, setting(c, "org.freedesktop.appearance", "reduced-motion") == 1 ||
                          setting(c, "org.gnome.desktop.interface", "enable-animations") == 0);
    leave(c);
    return unused;
}

uint32_t es_desk_still(void) {
    static atomic_int asked;
    pthread_t t;
    if (!atomic_exchange(&asked, 1)) {
        dbus_threads_init_default();
        if (!pthread_create(&t, NULL, look, NULL)) pthread_detach(t);
    }
    return (uint32_t)atomic_load(&little);
}
