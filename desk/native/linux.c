// Linux: the window goes through X11, where GNOME gives it a title bar and Blood's connection can be listened to for
// dropped files. Dialogs come from the desktop's portal. See "Linux" in spikes/first-sound/README.md.
#include "desk.h"
#include <dbus/dbus.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xcb/xcb.h>

__attribute__((constructor)) static void prepare(void) {
    // Blood 0.0.28 asks for FIFO frames, and with Mesa on GNOME's compositor the window then freezes within a second.
    setenv("MESA_VK_WSI_PRESENT_MODE", "mailbox", 0);
    // On Wayland the window would have no title bar, could not be moved, and nothing could be dropped on it.
    const char *x = getenv("DISPLAY"), *wayland = getenv("EARSHINE_WAYLAND");
    if (x && *x && !(wayland && !strcmp(wayland, "1"))) unsetenv("WAYLAND_DISPLAY");
}

void es_desk_leave_folder(void) { if (chdir("/")) return; }
void es_desk_sorry(const uint8_t *text, size_t len) { (void)text, (void)len; }  // release/earshine.sh says it
uint64_t es_desk_asked(uint8_t *paths, size_t cap) { (void)paths, (void)cap; return 0; }

// ------------------------------------------------------------------ dropped files (XDND 5)
// Its messages come to the connection that made the window, so they are taken out of Blood's events. All the rest runs
// on a connection of our own.

enum { AWARE, ENTER, POSITION, STATUS, LEAVE, DROP, FINISHED, SELECTION, TYPE_LIST, COPY, URI_LIST, INCR, DATA, ATOMS };
static const char *const names[ATOMS] = {
    "XdndAware", "XdndEnter", "XdndPosition", "XdndStatus", "XdndLeave", "XdndDrop", "XdndFinished", "XdndSelection",
    "XdndTypeList", "XdndActionCopy", "text/uri-list", "INCR", "EARSHINE_DROP"};

static xcb_window_t window;  // the player's, made by Blood
static xcb_window_t own;     // the visual's, the last one there was
static xcb_connection_t *mine;
static xcb_window_t inbox, root;
static xcb_atom_t atoms[ATOMS];
static double points = 1;    // pixels in a point
static int wanted, at_x, at_y;
static _Atomic xcb_window_t dropper;  // who waits to hear that the drop is done

static void answer(xcb_window_t to, int which, uint32_t a, uint32_t b, uint32_t d) {
    xcb_client_message_event_t m = {.response_type = XCB_CLIENT_MESSAGE, .format = 32, .window = to, .type = atoms[which]};
    m.data.data32[0] = window;
    m.data.data32[1] = a;
    m.data.data32[2] = b;
    m.data.data32[4] = d;
    xcb_send_event(mine, 0, to, 0, (const char *)&m);
    xcb_flush(mine);
}

static int has_files(const xcb_client_message_event_t *m) {
    if (!(m->data.data32[1] & 1)) {
        for (int i = 2; i < 5; i++) if (m->data.data32[i] == atoms[URI_LIST]) return 1;
        return 0;
    }
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        mine, xcb_get_property(mine, 0, m->data.data32[0], atoms[TYPE_LIST], XCB_ATOM_ATOM, 0, 1024), NULL);
    if (!r) return 0;
    const xcb_atom_t *t = xcb_get_property_value(r);
    int n = r->format == 32 ? xcb_get_property_value_length(r) / 4 : 0, found = 0;
    for (int i = 0; i < n; i++) found |= t[i] == atoms[URI_LIST];
    free(r);
    return found;
}

// 1 when the message was ours.
static int dragged(const xcb_client_message_event_t *m) {
    const uint32_t *d = m->data.data32;
    if (m->format != 32) return 0;
    if (m->type == atoms[ENTER]) {
        wanted = has_files(m);
    } else if (m->type == atoms[POSITION]) {
        xcb_translate_coordinates_reply_t *r = xcb_translate_coordinates_reply(
            mine, xcb_translate_coordinates(mine, root, window, (int16_t)(d[2] >> 16), (int16_t)d[2]), NULL);
        if (r) at_x = (int)(r->dst_x / points), at_y = (int)(r->dst_y / points);
        free(r);
        answer(d[0], STATUS, wanted ? 3 : 2, 0, wanted ? atoms[COPY] : 0);
        if (wanted) desk_event('H', at_x, at_y, NULL, 0);
    } else if (m->type == atoms[LEAVE]) {
        if (wanted) desk_event('L', 0, 0, NULL, 0);
        wanted = 0;
    } else if (m->type == atoms[DROP]) {
        if (wanted) {
            atomic_store(&dropper, d[0]);
            xcb_convert_selection(mine, inbox, atoms[SELECTION], atoms[URI_LIST], atoms[DATA], d[2]);
            xcb_flush(mine);
        } else answer(d[0], FINISHED, 0, 0, 0);
        wanted = 0;
    } else return 0;
    return 1;
}

typedef struct { char *data; size_t len; int whole, parts; } Got;

// Takes what the other program has put down for us.
static void fetch(Got *g) {
    uint32_t from = 0, left = 1;
    size_t before = g->len;
    while (left) {
        xcb_get_property_reply_t *r = xcb_get_property_reply(
            mine, xcb_get_property(mine, 0, inbox, atoms[DATA], XCB_GET_PROPERTY_TYPE_ANY, from, 65536), NULL);
        if (!r) break;
        if (r->type == atoms[INCR]) {  // it comes in parts, each when the last is gone
            g->parts = 1;
            free(r);
            break;
        }
        size_t n = (size_t)xcb_get_property_value_length(r);
        char *d = n ? realloc(g->data, g->len + n) : NULL;
        if (d) {
            memcpy(d + g->len, xcb_get_property_value(r), n);
            g->data = d;
            g->len += n;
        }
        left = n ? r->bytes_after : 0;
        from += (uint32_t)n / 4;
        free(r);
    }
    xcb_delete_property(mine, inbox, atoms[DATA]);
    xcb_flush(mine);
    g->whole = !g->parts || g->len == before;
}

static void *receive(void *unused) {
    Got g = {0};
    xcb_generic_event_t *e;
    while ((e = xcb_wait_for_event(mine))) {
        int type = e->response_type & 0x7f, ours = 0;
        if (type == XCB_SELECTION_NOTIFY) {
            free(g.data);
            g = (Got){0};
            ours = 1;
            if (((xcb_selection_notify_event_t *)e)->property) fetch(&g);
            else g.whole = 1;
            if (g.parts) g.whole = 0;
        } else if (type == XCB_PROPERTY_NOTIFY && g.parts) {
            const xcb_property_notify_event_t *p = (const xcb_property_notify_event_t *)e;
            if (p->atom == atoms[DATA] && p->state == XCB_PROPERTY_NEW_VALUE) {
                ours = 1;
                fetch(&g);
            }
        }
        free(e);
        if (!ours || !g.whole) continue;
        size_t n = g.len ? strnlen(g.data, g.len) : 0;
        char *text = n ? strndup(g.data, n) : NULL;
        if (text) desk_event('U', at_x, at_y, text, n + 1);
        else desk_event('L', 0, 0, NULL, 0);
        xcb_window_t to = atomic_exchange(&dropper, 0);
        if (to) answer(to, FINISHED, text != NULL, text ? atoms[COPY] : 0, 0);
        free(text);
        free(g.data);
        g = (Got){0};
    }
    return unused;
}

// Blood calls this one, as the program's own comes before the library's.
xcb_generic_event_t *xcb_poll_for_event(xcb_connection_t *c) {
    static xcb_generic_event_t *(*real)(xcb_connection_t *);
    if (!real) *(void **)&real = dlsym(RTLD_NEXT, "xcb_poll_for_event");
    if (!real) return NULL;
    for (;;) {
        xcb_generic_event_t *e = real(c);
        if (!e) return NULL;
        int type = e->response_type & 0x7f;
        xcb_window_t w = type == XCB_CONFIGURE_NOTIFY ? ((xcb_configure_notify_event_t *)e)->window
                       : type == XCB_EXPOSE ? ((xcb_expose_event_t *)e)->window : 0;
        if (!window) window = w;
        else if (w && w != window) own = w;
        if (!mine || type != XCB_CLIENT_MESSAGE || !dragged((const xcb_client_message_event_t *)e)) return e;
        free(e);
    }
}

void es_desk_give_front(void) {}
void es_desk_to_front(void) {
    if (!mine || !window) return;
    static const char name[] = "_NET_ACTIVE_WINDOW";
    xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(mine, xcb_intern_atom(mine, 0, sizeof name - 1, name), NULL);
    if (!r) return;
    xcb_client_message_event_t m = {.response_type = XCB_CLIENT_MESSAGE, .format = 32, .window = window, .type = r->atom};
    m.data.data32[0] = 2;  // the person asked for it. As an ordinary program it would only be announced
    free(r);
    xcb_send_event(mine, 0, root, XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY, (const char *)&m);
    xcb_flush(mine);
}

uint32_t es_desk_attach(double scale) {
    if (scale > 0) points = scale;
    if (mine) return 1;
    if (!window) return 0;  // on Wayland, or not open yet
    int n = 0;
    xcb_connection_t *c = xcb_connect(NULL, &n);
    if (!c || xcb_connection_has_error(c)) {
        if (c) xcb_disconnect(c);
        return 0;
    }
    xcb_intern_atom_cookie_t asked[ATOMS];
    for (int i = 0; i < ATOMS; i++) asked[i] = xcb_intern_atom(c, 0, (uint16_t)strlen(names[i]), names[i]);
    int all = 1;
    for (int i = 0; i < ATOMS; i++) {
        xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, asked[i], NULL);
        atoms[i] = r ? r->atom : 0;
        all &= atoms[i] != 0;
        free(r);
    }
    xcb_screen_iterator_t s = xcb_setup_roots_iterator(xcb_get_setup(c));
    for (int i = 0; i < n && s.rem > 1; i++) xcb_screen_next(&s);
    pthread_t t;
    if (!all || !s.rem) {
        xcb_disconnect(c);
        return 0;
    }
    root = s.data->root;
    inbox = xcb_generate_id(c);
    uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_create_window(c, 0, inbox, root, -1, -1, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, 0, XCB_CW_EVENT_MASK, &events);
    mine = c;
    if (pthread_create(&t, NULL, receive, NULL)) {
        mine = NULL;
        xcb_disconnect(c);
        return 0;
    }
    pthread_detach(t);
    uint32_t version = 5;
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, window, atoms[AWARE], XCB_ATOM_ATOM, 32, 1, &version);
    xcb_flush(c);
    return 1;
}

xcb_connection_t *desk_x(xcb_window_t *root_window) {
    *root_window = root;
    return mine;
}
xcb_window_t desk_x_window(int of_visual) { return of_visual ? own : window; }

// ------------------------------------------------------------------ dialogs

#define PORTAL "org.freedesktop.portal.Desktop"
static const char no_dialog[] = "This desktop offers no file dialog.";

typedef struct { uint32_t kind; char name[4096]; } Ask;

static void option(DBusMessageIter *all, const char *key, int type, const void *value) {
    DBusMessageIter e, v;
    char sig[2] = {(char)type, 0};
    dbus_message_iter_open_container(all, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, sig, &v);
    dbus_message_iter_append_basic(&v, type, value);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(all, &e);
}

// As bytes with a zero at the end, as a folder need not be text.
static void folder(DBusMessageIter *all, const char *path, size_t len) {
    DBusMessageIter e, v, b;
    const char *key = "current_folder", zero = 0;
    dbus_message_iter_open_container(all, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "ay", &v);
    dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "y", &b);
    for (size_t i = 0; i < len; i++) dbus_message_iter_append_basic(&b, DBUS_TYPE_BYTE, &path[i]);
    dbus_message_iter_append_basic(&b, DBUS_TYPE_BYTE, &zero);
    dbus_message_iter_close_container(&v, &b);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(all, &e);
}

static void filter(DBusMessageIter *all, const char *name, const char *const *patterns, int n) {
    const char *key = "filters";
    DBusMessageIter e, v, list, f, ps, p;
    dbus_message_iter_open_container(all, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "a(sa(us))", &v);
    dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "(sa(us))", &list);
    dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, NULL, &f);
    dbus_message_iter_append_basic(&f, DBUS_TYPE_STRING, &name);
    dbus_message_iter_open_container(&f, DBUS_TYPE_ARRAY, "(us)", &ps);
    for (int i = 0; i < n; i++) {
        dbus_uint32_t glob = 0;
        dbus_message_iter_open_container(&ps, DBUS_TYPE_STRUCT, NULL, &p);
        dbus_message_iter_append_basic(&p, DBUS_TYPE_UINT32, &glob);
        dbus_message_iter_append_basic(&p, DBUS_TYPE_STRING, &patterns[i]);
        dbus_message_iter_close_container(&ps, &p);
    }
    dbus_message_iter_close_container(&f, &ps);
    dbus_message_iter_close_container(&list, &f);
    dbus_message_iter_close_container(&v, &list);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(all, &e);
}

static DBusMessage *question(const Ask *a) {
    // The endings are matched as written, so both ways.
    static const char *const music[] = {"*.mp3", "*.MP3", "*.m4a", "*.M4A", "*.flac", "*.FLAC", "*.wav", "*.WAV",
                                        "*.m3u", "*.M3U", "*.m3u8", "*.M3U8"};
    static const char *const lists[] = {"*.m3u8"}, *const songs[] = {"*.flac", "*.FLAC", "*.wav", "*.WAV"};
    DBusMessage *m = dbus_message_new_method_call(PORTAL, "/org/freedesktop/portal/desktop",
        "org.freedesktop.portal.FileChooser", a->kind >= 2 ? "SaveFile" : "OpenFile");
    if (!m) return NULL;
    char parent[32] = "";
    if (window) snprintf(parent, sizeof parent, "x11:%x", window);
    const char *p = parent, *add = "Add", *name = a->name;
    const char *title = a->kind == 0 ? "Add music" : a->kind == 1 ? "Add a folder" : a->kind == 2 ? "Save the playlist" : "Save the song";
    dbus_bool_t yes = 1;
    DBusMessageIter it, all;
    dbus_message_iter_init_append(m, &it);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &p);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &title);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &all);
    if (a->kind == 3) {
        const char *slash = strrchr(name, '/');
        if (slash && slash > name) folder(&all, name, (size_t)(slash - name));
        if (slash) name = slash + 1;
        option(&all, "current_name", DBUS_TYPE_STRING, &name);
        filter(&all, "FLAC and WAV", songs, 4);
    } else if (a->kind == 2) {
        option(&all, "current_name", DBUS_TYPE_STRING, &name);
        filter(&all, "Playlist", lists, 1);
    } else {
        option(&all, "accept_label", DBUS_TYPE_STRING, &add);
        option(&all, "multiple", DBUS_TYPE_BOOLEAN, &yes);
        if (a->kind == 1) option(&all, "directory", DBUS_TYPE_BOOLEAN, &yes);
        else filter(&all, "Music and playlists", music, 12);
    }
    dbus_message_iter_close_container(&it, &all);
    return m;
}

// The answer's addresses, one a line. NULL when there are none.
static char *addresses(DBusMessage *m) {
    DBusMessageIter it, all, e, v, u;
    dbus_uint32_t how = 2;
    if (!dbus_message_iter_init(m, &it) || dbus_message_iter_get_arg_type(&it) != DBUS_TYPE_UINT32) return NULL;
    dbus_message_iter_get_basic(&it, &how);
    if (how != 0 || !dbus_message_iter_next(&it) || dbus_message_iter_get_arg_type(&it) != DBUS_TYPE_ARRAY) return NULL;
    char *out = NULL;
    size_t len = 0;
    for (dbus_message_iter_recurse(&it, &all); dbus_message_iter_get_arg_type(&all) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&all)) {
        const char *key;
        dbus_message_iter_recurse(&all, &e);
        dbus_message_iter_get_basic(&e, &key);
        dbus_message_iter_next(&e);
        dbus_message_iter_recurse(&e, &v);
        if (strcmp(key, "uris") || dbus_message_iter_get_arg_type(&v) != DBUS_TYPE_ARRAY) continue;
        for (dbus_message_iter_recurse(&v, &u); dbus_message_iter_get_arg_type(&u) == DBUS_TYPE_STRING; dbus_message_iter_next(&u)) {
            const char *s;
            dbus_message_iter_get_basic(&u, &s);
            size_t n = strlen(s);
            char *o = realloc(out, len + n + 2);
            if (!o) break;
            out = o;
            memcpy(out + len, s, n);
            memcpy(out + len + n, "\n", 2);
            len += n + 1;
        }
    }
    return out;
}

static void *ask(void *arg) {
    Ask *a = arg;
    char *got = NULL;
    const char *why = no_dialog;
    DBusConnection *c = desk_alone() ? NULL : desk_own_bus() ? desk_bus() : dbus_bus_get_private(DBUS_BUS_SESSION, NULL);
    if (c) {
        dbus_connection_set_exit_on_disconnect(c, 0);
        // Before the question, as the answer could be faster than the reply that names it.
        dbus_bus_add_match(c, "type='signal',interface='org.freedesktop.portal.Request',member='Response'", NULL);
        dbus_bus_add_match(c, "type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',arg0='" PORTAL "'", NULL);
        DBusMessage *m = question(a), *r = m ? dbus_connection_send_with_reply_and_block(c, m, -1, NULL) : NULL;
        const char *path = NULL;
        if (r) dbus_message_get_args(r, NULL, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID);
        if (path) why = "The file dialog went away.";
        while (path) {
            DBusMessage *s = dbus_connection_pop_message(c);
            if (!s) {
                if (dbus_connection_read_write(c, -1)) continue;
                break;
            }
            // The portal has crashed or was stopped, and its dialog with it.
            const char *n, *before = "", *now = "";
            int gone = dbus_message_is_signal(s, "org.freedesktop.DBus", "NameOwnerChanged") &&
                dbus_message_get_args(s, NULL, DBUS_TYPE_STRING, &n, DBUS_TYPE_STRING, &before, DBUS_TYPE_STRING, &now, DBUS_TYPE_INVALID) &&
                *before && !*now;
            int ours = dbus_message_is_signal(s, "org.freedesktop.portal.Request", "Response") && dbus_message_has_path(s, path);
            if (ours) {
                got = addresses(s);
                why = "";
            }
            dbus_message_unref(s);
            if (ours || gone) break;
        }
        if (r) dbus_message_unref(r);
        if (m) dbus_message_unref(m);
        dbus_connection_close(c);
        dbus_connection_unref(c);
    }
    if (got) desk_picked('V', got, strlen(got) + 1);
    else desk_picked('N', why, strlen(why) + 1);
    free(got);
    free(a);
    return NULL;
}

uint32_t es_desk_pick(uint32_t kind, const uint8_t *name, size_t len) {
    if (!desk_open_dialog()) return 0;
    dbus_threads_init_default();
    Ask *a = calloc(1, sizeof *a);
    pthread_t t;
    if (a) {
        a->kind = kind;
        if (len < sizeof a->name) memcpy(a->name, name, len);
        if (!pthread_create(&t, NULL, ask, a)) {
            pthread_detach(t);
            return 1;
        }
        free(a);
    }
    desk_picked('N', no_dialog, sizeof no_dialog);
    return 1;
}

// What the file managers of most desktops listen to. 0 when none does.
static int by_bus(const char *path) {
    char *uri = malloc(strlen(path) * 3 + 8), *o = uri;
    DBusConnection *c = uri ? desk_bus() : NULL;
    DBusMessage *m = NULL, *r = NULL;
    if (c) {
        o += sprintf(o, "file://");
        for (const unsigned char *p = (const unsigned char *)path; *p; p++)
            o += sprintf(o, *p > ' ' && *p < 127 && !strchr("%#?", *p) ? "%c" : "%%%02X", *p);
        m = dbus_message_new_method_call("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1", "ShowFolders");
        const char *none = "", *one[] = {uri}, **all = one;
        if (m && dbus_message_append_args(m, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &all, 1, DBUS_TYPE_STRING, &none, DBUS_TYPE_INVALID))
            r = dbus_connection_send_with_reply_and_block(c, m, 10000, NULL);
        if (m) dbus_message_unref(m);
        dbus_connection_close(c);
        dbus_connection_unref(c);
    }
    int shown = r && dbus_message_get_type(r) == DBUS_MESSAGE_TYPE_METHOD_RETURN;
    if (r) dbus_message_unref(r);
    free(uri);
    return shown;
}

static int by_program(char *path) {
    extern char **environ;
    if (desk_own_bus()) return 0;  // a test does not reach the person's desktop
    char *args[] = {"xdg-open", path, NULL};
    pid_t id;
    int how;
    return !posix_spawnp(&id, args[0], NULL, NULL, args, environ) && waitpid(id, &how, 0) == id && how == 0;
}

static void *show(void *arg) {
    struct stat st;
    // A whole path only: `xdg-open` would take anything else for an option.
    if (*(char *)arg != '/' || stat(arg, &st) || !S_ISDIR(st.st_mode) || desk_alone() || (!by_bus(arg) && !by_program(arg))) desk_no_folder();
    free(arg);
    return NULL;
}

void es_desk_show_folder(const uint8_t *path, size_t len) {
    dbus_threads_init_default();
    char *p = strndup((const char *)path, len);
    pthread_t t;
    if (p && !pthread_create(&t, NULL, show, p)) pthread_detach(t);
    else free(p), desk_no_folder();
}

// The desktop does it, and knows where: each drive has a wastebasket of its own. It takes an open file, not a path.
int64_t es_desk_throw_away(const uint8_t *path, size_t len, uint8_t *place, size_t cap) {
    (void)place, (void)cap;
    char *p = strndup((const char *)path, len);
    struct stat st;
    int file = p && !lstat(p, &st) && S_ISREG(st.st_mode) ? open(p, O_RDWR | O_CLOEXEC | O_NOFOLLOW) : -1;
    dbus_threads_init_default();
    DBusConnection *c = file >= 0 && !desk_alone() ? desk_bus() : NULL;
    dbus_uint32_t done = 0;
    if (c) {
        DBusMessage *m = dbus_message_new_method_call(PORTAL, "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Trash", "TrashFile"), *r = NULL;
        if (m && dbus_connection_can_send_type(c, DBUS_TYPE_UNIX_FD) && dbus_message_append_args(m, DBUS_TYPE_UNIX_FD, &file, DBUS_TYPE_INVALID))
            r = dbus_connection_send_with_reply_and_block(c, m, 30000, NULL);
        if (r && !dbus_message_get_args(r, NULL, DBUS_TYPE_UINT32, &done, DBUS_TYPE_INVALID)) done = 0;
        if (r) dbus_message_unref(r);
        if (m) dbus_message_unref(m);
        dbus_connection_close(c);
        dbus_connection_unref(c);
    }
    if (file >= 0) close(file);
    // What counts is that it is not there any more.
    int gone = done == 1 && lstat(p, &st);
    free(p);
    return gone ? 0 : -1;
}

// ------------------------------------------------------------------ tests

void es_desk_fake_drop(const uint8_t *paths, size_t len) {
    char *out = malloc(len * 3 + len * 9 + 1), *o = out;
    if (!out) return;
    for (size_t i = 0, start = 1; i < len; i++) {
        if (start) o += sprintf(o, "file://");
        start = paths[i] == 0;
        if (start) o += sprintf(o, "\r\n");
        else if (paths[i] > ' ' && paths[i] < 127 && paths[i] != '%' && paths[i] != '#' && paths[i] != '?') *o++ = (char)paths[i];
        else o += sprintf(o, "%%%02X", paths[i]);
    }
    *o = 0;
    desk_event('U', 0, 0, out, (size_t)(o - out) + 1);
    free(out);
}

