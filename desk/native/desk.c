// The queue between the system and the window.
#include "desk.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Event { struct Event *next; size_t len; uint8_t data[]; } Event;

static Event *first, *last;
static atomic_flag busy = ATOMIC_FLAG_INIT;
static atomic_int dialog;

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

int desk_open_dialog(void) { return !atomic_exchange(&dialog, 1); }

void desk_picked(char kind, const char *texts, size_t len) {
    desk_event(kind, 0, 0, texts, len);
    atomic_store(&dialog, 0);
}
