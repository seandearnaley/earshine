// The queue between the system and the window.
#include "desk.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Event { struct Event *next; size_t len; uint8_t data[]; } Event;

static Event *first, *last;
static atomic_flag busy = ATOMIC_FLAG_INIT;
static atomic_int dialog, listens, alone, awake;

static void lock(void) { while (atomic_flag_test_and_set_explicit(&busy, memory_order_acquire)) {} }
static void unlock(void) { atomic_flag_clear_explicit(&busy, memory_order_release); }

static void add(Event *e) {
    e->next = NULL;
    lock();
    // Of a drag only the last place matters.
    if (last && last->data[0] == 'H' && e->data[0] == 'H') {
        Event **at = &first;
        while (*at != last) at = &(*at)->next;
        free(last);
        *at = NULL;
        last = NULL;
        for (Event *k = first; k; k = k->next) last = k;
    }
    if (last) last->next = e;
    else first = e;
    last = e;
    unlock();
}

void es_desk_push(const uint8_t *event, size_t len) {
    Event *e = len ? malloc(sizeof *e + len) : NULL;
    if (!e) return;
    e->len = len;
    memcpy(e->data, event, len);
    add(e);
}

void desk_event(char kind, int x, int y, const char *texts, size_t len) {
    char head[32];
    size_t n = (size_t)snprintf(head, sizeof head, "%c%c%d%c%d", kind, 0, x, 0, y) + 1;
    Event *e = malloc(sizeof *e + n + len);
    if (!e) return;
    e->len = n + len;
    memcpy(e->data, head, n);
    if (len) memcpy(e->data + n, texts, len);
    add(e);
}

uint64_t es_desk_next(uint8_t *event, size_t cap) {
    lock();
    Event *e = first;
    uint64_t len = e ? e->len : 0;
    if (e && len <= cap) {
        first = e->next;
        if (!first) last = NULL;
    } else e = NULL;
    unlock();
    if (e) memcpy(event, e->data, len);
    free(e);
    return len;
}

void desk_no_folder(void) {
    static const char why[] = "The folder could not be opened.";
    desk_event('X', 0, 0, why, sizeof why);
}

int desk_open_dialog(void) { return !atomic_exchange(&dialog, 1); }

void desk_picked(char kind, const char *texts, size_t len) {
    desk_event(kind, 0, 0, texts, len);
    atomic_store(&dialog, 0);
}

// ------------------------------------------------------------------ media keys

void desk_key(enum key key) { if (atomic_load(&listens)) desk_event('K', (int)key, 0, NULL, 0); }

void desk_seek(double seconds) {
    if (atomic_load(&listens) && seconds >= 0 && seconds < 2e6) desk_event('S', (int)(seconds * 1000 + 0.5), 0, NULL, 0);
}

static char *text(const uint8_t *s, size_t len) {
    char *t = malloc(len + 1);
    if (!t) return NULL;
    if (len) memcpy(t, s, len);
    t[len] = 0;
    return t;
}

void es_desk_playing(const uint8_t *title, size_t title_len, const uint8_t *artist, size_t artist_len,
                     const uint8_t *album, size_t album_len, double seconds, double at, uint32_t runs) {
    char *t = text(title, title_len), *a = text(artist, artist_len), *b = text(album, album_len);
    if (t && a && b) {
        atomic_store(&listens, 1);
        if (!atomic_load(&alone)) desk_show(&(Music){t, a, b, seconds, at, runs != 0});
    }
    free(t);
    free(a);
    free(b);
}

void es_desk_nothing(void) {
    if (atomic_exchange(&listens, 0) && !atomic_load(&alone)) desk_show(NULL);
}

void es_desk_awake(uint32_t on) {
    if (atomic_exchange(&awake, on != 0) != (on != 0) && !atomic_load(&alone)) desk_awake(on != 0);
}

void es_desk_close(void) {
    es_desk_awake(0);
    atomic_store(&listens, 0);
    if (!atomic_load(&alone)) desk_end();
}

void es_desk_fake_no_bus(void) { atomic_store(&alone, 1); }
int desk_alone(void) { return atomic_load(&alone); }
void es_desk_fake_key(uint32_t key) { desk_key((enum key)key); }
void es_desk_fake_seek(double seconds) { desk_seek(seconds); }
