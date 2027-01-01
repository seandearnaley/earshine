// Linux: MPRIS. The desktop finds the player on the session bus, shows its music and passes the media keys on.
#define _GNU_SOURCE  // pthread_timedjoin_np
#include "desk.h"
#include <dbus/dbus.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>

#define NAME "org.mpris.MediaPlayer2.earshine"
#define PATH "/org/mpris/MediaPlayer2"
#define ROOT "org.mpris.MediaPlayer2"
#define PLAYER "org.mpris.MediaPlayer2.Player"
#define PROPS "org.freedesktop.DBus.Properties"

typedef struct { char *title, *artist, *album; double seconds, at, since; int runs, some; uint64_t track; } Now;

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static Now now;            // behind the gate
static int over;           // behind the gate
static uint64_t version;   // behind the gate
static uintptr_t serving;  // behind the gate: the number of the thread that may go on
static int bell = -1;      // wakes the thread
static int runs_already;   // the window's thread only
static pthread_t thread;
static char *own_bus;      // a test's

static double clock_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static double place(const Now *n) {
    double at = n->at + (n->runs ? clock_now() - n->since : 0);
    return n->seconds > 0 && at > n->seconds ? n->seconds : at;
}

// ------------------------------------------------------------------ properties

static void basic(DBusMessageIter *to, int type, const void *value) {
    DBusMessageIter v;
    char sig[2] = {(char)type, 0};
    dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, sig, &v);
    dbus_message_iter_append_basic(&v, type, value);
    dbus_message_iter_close_container(to, &v);
}
static void yes_no(DBusMessageIter *to, int is) {
    dbus_bool_t b = is != 0;
    basic(to, DBUS_TYPE_BOOLEAN, &b);
}
static void text(DBusMessageIter *to, const char *s) { basic(to, DBUS_TYPE_STRING, &s); }
static void number(DBusMessageIter *to, double d) { basic(to, DBUS_TYPE_DOUBLE, &d); }
static void whole(DBusMessageIter *to, double seconds) {
    dbus_int64_t i = (dbus_int64_t)(seconds * 1e6 + 0.5);
    basic(to, DBUS_TYPE_INT64, &i);
}
static void texts(DBusMessageIter *to, const char *one) {
    DBusMessageIter v, a;
    dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, "as", &v);
    dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "s", &a);
    if (one) dbus_message_iter_append_basic(&a, DBUS_TYPE_STRING, &one);
    dbus_message_iter_close_container(&v, &a);
    dbus_message_iter_close_container(to, &v);
}

static void track_path(const Now *n, char *out, size_t cap) {
    if (n->some) snprintf(out, cap, "/org/earshine/track/%llu", (unsigned long long)n->track);
    else snprintf(out, cap, "/org/mpris/MediaPlayer2/TrackList/NoTrack");
}

enum { M_ID, M_LENGTH, M_TITLE, M_ALBUM, M_ARTIST };
static void metadata(DBusMessageIter *to, const Now *n) {
    static const char *const keys[] = {"mpris:trackid", "mpris:length", "xesam:title", "xesam:album", "xesam:artist"};
    char path[64];
    const char *p = path;
    track_path(n, path, sizeof path);
    DBusMessageIter v, all, e;
    dbus_message_iter_open_container(to, DBUS_TYPE_VARIANT, "a{sv}", &v);
    dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "{sv}", &all);
    for (int i = M_ID; i <= (n->some ? M_ARTIST : M_ID); i++) {
        if ((i == M_LENGTH && n->seconds <= 0) || (i == M_ALBUM && !*n->album) || (i == M_ARTIST && !*n->artist)) continue;
        dbus_message_iter_open_container(&all, DBUS_TYPE_DICT_ENTRY, NULL, &e);
        dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &keys[i]);
        if (i == M_ID) basic(&e, DBUS_TYPE_OBJECT_PATH, &p);
        else if (i == M_LENGTH) whole(&e, n->seconds);
        else if (i == M_TITLE) text(&e, n->title);
        else if (i == M_ALBUM) text(&e, n->album);
        else texts(&e, n->artist);
        dbus_message_iter_close_container(&all, &e);
    }
    dbus_message_iter_close_container(&v, &all);
    dbus_message_iter_close_container(to, &v);
}

static const char *const root_props[] = {"CanQuit", "CanRaise", "HasTrackList", "Identity", "SupportedUriSchemes", "SupportedMimeTypes", NULL};
// The first seven change with the music, and are told when they do.
static const char *const player_props[] = {"PlaybackStatus", "Metadata", "CanGoNext", "CanGoPrevious", "CanPlay", "CanPause",
    "CanSeek", "CanControl", "Rate", "MinimumRate", "MaximumRate", "Volume", "Position", NULL};
#define TOLD 7

// 0 when there is no such property.
static int property(DBusMessageIter *to, const char *face, const char *name, const Now *n) {
#define IS(x) (!strcmp(name, x))
    if (!strcmp(face, ROOT)) {
        if (IS("CanQuit") || IS("CanRaise") || IS("HasTrackList")) yes_no(to, 0);
        else if (IS("Identity")) text(to, "Earshine");
        else if (IS("SupportedUriSchemes") || IS("SupportedMimeTypes")) texts(to, NULL);
        else return 0;
        return 1;
    }
    if (strcmp(face, PLAYER)) return 0;
    if (IS("PlaybackStatus")) text(to, !n->some ? "Stopped" : n->runs ? "Playing" : "Paused");
    else if (IS("Metadata")) metadata(to, n);
    else if (IS("CanGoNext") || IS("CanGoPrevious") || IS("CanPlay") || IS("CanPause")) yes_no(to, n->some);
    else if (IS("CanSeek")) yes_no(to, n->some && n->seconds > 0);
    else if (IS("CanControl")) yes_no(to, 1);
    else if (IS("Rate") || IS("MinimumRate") || IS("MaximumRate") || IS("Volume")) number(to, 1);
    else if (IS("Position")) whole(to, place(n));
    else return 0;
    return 1;
#undef IS
}

static void dict(DBusMessageIter *to, const char *face, const Now *n, int most) {
    const char *const *names = !strcmp(face, ROOT) ? root_props : !strcmp(face, PLAYER) ? player_props : NULL;
    DBusMessageIter all, e;
    dbus_message_iter_open_container(to, DBUS_TYPE_ARRAY, "{sv}", &all);
    for (int i = 0; names && names[i] && i < most; i++) {
        dbus_message_iter_open_container(&all, DBUS_TYPE_DICT_ENTRY, NULL, &e);
        dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &names[i]);
        property(&e, face, names[i], n);
        dbus_message_iter_close_container(&all, &e);
    }
    dbus_message_iter_close_container(to, &all);
}

// ------------------------------------------------------------------ the bus

static const char face_text[] =
    "<!DOCTYPE node PUBLIC \"-//freedesktop//DTD D-BUS Object Introspection 1.0//EN\" "
    "\"http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd\"><node>"
    "<interface name=\"" PROPS "\"><method name=\"Get\"><arg type=\"s\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/>"
    "<arg type=\"v\" direction=\"out\"/></method><method name=\"GetAll\"><arg type=\"s\" direction=\"in\"/>"
    "<arg type=\"a{sv}\" direction=\"out\"/></method><signal name=\"PropertiesChanged\"><arg type=\"s\"/><arg type=\"a{sv}\"/>"
    "<arg type=\"as\"/></signal></interface>"
    "<interface name=\"" ROOT "\"><method name=\"Raise\"/><method name=\"Quit\"/>"
    "<property name=\"CanQuit\" type=\"b\" access=\"read\"/><property name=\"CanRaise\" type=\"b\" access=\"read\"/>"
    "<property name=\"HasTrackList\" type=\"b\" access=\"read\"/><property name=\"Identity\" type=\"s\" access=\"read\"/>"
    "<property name=\"SupportedUriSchemes\" type=\"as\" access=\"read\"/><property name=\"SupportedMimeTypes\" type=\"as\" access=\"read\"/>"
    "</interface><interface name=\"" PLAYER "\"><method name=\"Next\"/><method name=\"Previous\"/><method name=\"Pause\"/>"
    "<method name=\"PlayPause\"/><method name=\"Stop\"/><method name=\"Play\"/>"
    "<method name=\"Seek\"><arg type=\"x\" direction=\"in\"/></method>"
    "<method name=\"SetPosition\"><arg type=\"o\" direction=\"in\"/><arg type=\"x\" direction=\"in\"/></method>"
    "<signal name=\"Seeked\"><arg type=\"x\"/></signal>"
    "<property name=\"PlaybackStatus\" type=\"s\" access=\"read\"/><property name=\"Metadata\" type=\"a{sv}\" access=\"read\"/>"
    "<property name=\"Rate\" type=\"d\" access=\"read\"/><property name=\"MinimumRate\" type=\"d\" access=\"read\"/>"
    "<property name=\"MaximumRate\" type=\"d\" access=\"read\"/><property name=\"Volume\" type=\"d\" access=\"read\"/>"
    "<property name=\"Position\" type=\"x\" access=\"read\"/><property name=\"CanGoNext\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanGoPrevious\" type=\"b\" access=\"read\"/><property name=\"CanPlay\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanPause\" type=\"b\" access=\"read\"/><property name=\"CanSeek\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanControl\" type=\"b\" access=\"read\"/></interface></node>";

// 1 when `name` was one of the player's own calls.
static int pressed(DBusMessage *m, const char *name, const Now *n) {
    static const struct { const char *name; enum key key; } keys[] = {{"Play", KEY_PLAY}, {"Pause", KEY_PAUSE},
        {"PlayPause", KEY_TOGGLE}, {"Stop", KEY_STOP}, {"Next", KEY_NEXT}, {"Previous", KEY_PREVIOUS}};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        if (strcmp(name, keys[i].name)) continue;
        desk_key(keys[i].key);
        return 1;
    }
    dbus_int64_t x = 0;
    const char *track = "";
    char path[64];
    if (!strcmp(name, "Seek") && dbus_message_get_args(m, NULL, DBUS_TYPE_INT64, &x, DBUS_TYPE_INVALID)) {
        double to = place(n) + (double)x / 1e6;
        if (n->seconds > 0 && to >= n->seconds) desk_key(KEY_NEXT);  // as the standard wants it
        else if (n->seconds > 0) desk_seek(to > 0 ? to : 0);
        return 1;
    }
    if (!strcmp(name, "SetPosition") &&
        dbus_message_get_args(m, NULL, DBUS_TYPE_OBJECT_PATH, &track, DBUS_TYPE_INT64, &x, DBUS_TYPE_INVALID)) {
        track_path(n, path, sizeof path);
        double to = (double)x / 1e6;
        if (n->some && !strcmp(track, path) && to >= 0 && to <= n->seconds) desk_seek(to);
        return 1;
    }
    return 0;
}

static void answer(DBusConnection *c, DBusMessage *m, const Now *n) {
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL) return;
    const char *name = dbus_message_get_member(m), *face = dbus_message_get_interface(m), *about, *which;
    DBusMessage *r = dbus_message_new_method_return(m);
    DBusMessageIter it;
    int known = 0;
    if (!r) return;
    dbus_message_iter_init_append(r, &it);
    if (!name || !dbus_message_has_path(m, PATH)) known = 0;
    else if (dbus_message_is_method_call(m, PROPS, "Get"))
        known = dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &about, DBUS_TYPE_STRING, &which, DBUS_TYPE_INVALID) &&
            property(&it, about, which, n);
    else if (dbus_message_is_method_call(m, PROPS, "GetAll")) {
        known = dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &about, DBUS_TYPE_INVALID);
        if (known) dict(&it, about, n, 100);
    } else if (dbus_message_is_method_call(m, "org.freedesktop.DBus.Introspectable", "Introspect")) {
        const char *t = face_text;
        known = dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &t);
    } else if (face && !strcmp(face, ROOT)) known = !strcmp(name, "Raise") || !strcmp(name, "Quit");
    else if (!face || !strcmp(face, PLAYER)) known = pressed(m, name, n);
    if (!known) {
        dbus_message_unref(r);
        r = dbus_message_new_error(m, DBUS_ERROR_NOT_SUPPORTED, "Earshine does not know this.");
    }
    if (r && !dbus_message_get_no_reply(m)) dbus_connection_send(c, r, NULL);
    if (r) dbus_message_unref(r);
}

static void tell(DBusConnection *c, const Now *n) {
    const char *face = PLAYER;
    DBusMessageIter it, none;
    DBusMessage *m = dbus_message_new_signal(PATH, PROPS, "PropertiesChanged");
    if (m) {
        dbus_message_iter_init_append(m, &it);
        dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &face);
        dict(&it, PLAYER, n, TOLD);
        dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &none);
        dbus_message_iter_close_container(&it, &none);
        dbus_connection_send(c, m, NULL);
        dbus_message_unref(m);
    }
    if ((m = dbus_message_new_signal(PATH, PLAYER, "Seeked"))) {
        dbus_int64_t at = (dbus_int64_t)(place(n) * 1e6);
        dbus_message_append_args(m, DBUS_TYPE_INT64, &at, DBUS_TYPE_INVALID);
        dbus_connection_send(c, m, NULL);
        dbus_message_unref(m);
    }
}

int desk_own_bus(void) { return own_bus != NULL; }

DBusConnection *desk_bus(void) {
    DBusConnection *c = NULL;
    if (own_bus) {
        c = dbus_connection_open_private(own_bus, NULL);
        if (c && !dbus_bus_register(c, NULL)) {
            dbus_connection_close(c);
            dbus_connection_unref(c);
            c = NULL;
        }
    } else {
        // Without an address libdbus would start a bus of its own, which nobody listens to.
        const char *a = getenv("DBUS_SESSION_BUS_ADDRESS");
        if (a && *a) c = dbus_bus_get_private(DBUS_BUS_SESSION, NULL);
    }
    if (c) dbus_connection_set_exit_on_disconnect(c, 0);
    return c;
}

static DBusConnection *join(void) {
    DBusConnection *c = desk_bus();
    if (!c) return NULL;
    // A second Earshine gets a name of its own.
    if (dbus_bus_request_name(c, NAME, DBUS_NAME_FLAG_DO_NOT_QUEUE, NULL) != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
        char name[80];
        snprintf(name, sizeof name, NAME ".instance%d", (int)getpid());
        dbus_bus_request_name(c, name, DBUS_NAME_FLAG_DO_NOT_QUEUE, NULL);
    }
    return c;
}

static void *serve(void *number) {
    DBusConnection *c = join();
    if (!c) return NULL;
    uint64_t told = 0;
    for (;;) {
        DBusMessage *m;
        int alive = dbus_connection_read_write(c, 0);
        pthread_mutex_lock(&gate);
        int stop = over || serving != (uintptr_t)number;
        if (!stop) {
            // Told before the calls are answered, so that nobody hears an old state after a new one.
            if (told != version) tell(c, &now);
            told = version;
            while ((m = dbus_connection_pop_message(c))) {
                answer(c, m, &now);
                dbus_message_unref(m);
            }
        }
        pthread_mutex_unlock(&gate);
        dbus_connection_flush(c);
        if (stop || !alive) break;
        struct pollfd on[2] = {{bell, POLLIN, 0}, {-1, POLLIN, 0}};
        if (!dbus_connection_get_unix_fd(c, &on[1].fd)) break;
        if (dbus_connection_get_dispatch_status(c) != DBUS_DISPATCH_DATA_REMAINS) poll(on, 2, -1);
        uint64_t rung;
        if (on[0].revents) (void)!read(bell, &rung, sizeof rung);
    }
    dbus_connection_close(c);
    dbus_connection_unref(c);
    return NULL;
}

static void ring(void) {
    uint64_t one = 1;
    (void)!write(bell, &one, sizeof one);
}

static int same(const char *a, const char *b) { return a && b && !strcmp(a, b); }

void desk_show(const Music *m) {
    pthread_mutex_lock(&gate);
    if (m && !(now.some && same(now.title, m->title) && same(now.artist, m->artist) && same(now.album, m->album) && now.seconds == m->seconds)) {
        char *t = strdup(m->title), *a = strdup(m->artist), *b = strdup(m->album);
        if (!t || !a || !b) {
            free(t), free(a), free(b);
            pthread_mutex_unlock(&gate);
            return;
        }
        free(now.title), free(now.artist), free(now.album);
        now.title = t, now.artist = a, now.album = b;
        now.track++;
    }
    now.some = m != NULL;
    now.runs = m && m->runs;
    now.seconds = m ? m->seconds : 0;
    now.at = m ? m->at : 0;
    now.since = clock_now();
    version++;
    pthread_mutex_unlock(&gate);
    if (!runs_already && m) {
        dbus_threads_init_default();
        if (bell < 0) bell = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        pthread_mutex_lock(&gate);
        over = 0;
        uintptr_t number = ++serving;
        pthread_mutex_unlock(&gate);
        runs_already = bell >= 0 && !pthread_create(&thread, NULL, serve, (void *)number);
    }
    if (runs_already) ring();
}

void desk_end(void) {
    if (!runs_already) return;
    pthread_mutex_lock(&gate);
    over = 1;
    now.some = now.runs = 0;
    pthread_mutex_unlock(&gate);
    ring();
    // A bus that does not answer can hold the thread for 25 seconds. The window does not wait for that.
    struct timespec end;
    clock_gettime(CLOCK_REALTIME, &end);
    end.tv_nsec += 300000000;
    if (end.tv_nsec >= 1000000000) end.tv_sec++, end.tv_nsec -= 1000000000;
    if (pthread_timedjoin_np(thread, NULL, &end)) pthread_detach(thread);
    runs_already = 0;
}

void es_desk_fake_bus(const uint8_t *address, size_t len) {
    free(own_bus);
    own_bus = strndup((const char *)address, len);
}
