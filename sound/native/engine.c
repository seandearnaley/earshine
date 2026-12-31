#include "engine.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif

#define FRAMES 65536u  // about 1.4 s
#define BLOCKS 512u

static float ring[FRAMES * 2];
static _Atomic uint64_t wr, rd;    // positions: the next frame to push, the next to play
static _Atomic uint64_t drop_to;   // everything before this is to be forgotten
static _Atomic uint32_t playing, finished;
static _Atomic float volume = 1;
static _Atomic uint64_t gaps;
static uint32_t rate;

// Only the callback touches these.
static float gain, loudness;  // the play/pause fade and the smoothed volume
static uint32_t flowing;      // sound is coming out of the buffer
static uint32_t starved;      // it ran dry while something was still to come

// What was played when, newest last. A slot is written, then published by raising block_n.
static struct { _Atomic uint64_t pos, ns, len; } blocks[BLOCKS];
static _Atomic uint64_t block_n;

static void note(uint64_t pos, uint64_t ns, uint64_t len) {
    uint64_t n = atomic_load_explicit(&block_n, memory_order_relaxed);
    if (n == 0 && len == 0) return;  // nothing has been heard yet
    atomic_store_explicit(&blocks[n % BLOCKS].pos, pos, memory_order_relaxed);
    atomic_store_explicit(&blocks[n % BLOCKS].ns, ns, memory_order_relaxed);
    atomic_store_explicit(&blocks[n % BLOCKS].len, len, memory_order_relaxed);
    atomic_store_explicit(&block_n, n + 1, memory_order_release);
}

static float toward(float from, float to, float step) {
    if (from < to) return to - from <= step ? to : from + step;
    return from - to <= step ? to : from - step;
}

// Keeps the gain low enough at frame `r` for a smooth fade to silence at `end`. If it is far too loud for that
// already, the song's own end is near: a sudden fade would only add a click to it.
static float ending(float g, uint64_t end, uint64_t r, float step) {
    float left = (float)(end - r - 1) * step;
    return g < left || g > left + 4 * step ? g : left;
}

static void put(float *dst, uint64_t frame, float g) {
    uint64_t at = frame % FRAMES * 2;
    dst[0] = ring[at] * g * loudness;
    dst[1] = ring[at + 1] * g * loudness;
}

void render(float *dst, uint32_t n, uint64_t heard_ns) {
    // In this order: whoever sees `finished` or `drop_to` also sees everything pushed before it.
    uint32_t last = atomic_load_explicit(&finished, memory_order_acquire);
    uint64_t drop = atomic_load_explicit(&drop_to, memory_order_acquire);
    uint64_t w = atomic_load_explicit(&wr, memory_order_acquire);
    uint64_t r = atomic_load_explicit(&rd, memory_order_relaxed);
    uint32_t on = atomic_load_explicit(&playing, memory_order_relaxed);
    float loud = atomic_load_explicit(&volume, memory_order_relaxed);
    float step = 1.f / (0.005f * (float)rate);
    uint32_t i = 0;

    if (gain == 0) loudness = loud;  // nothing sounds, so nothing can click
    if (r < drop) {
        uint64_t from = r;
        for (; i < n && r < drop && gain > 0; i++, r++) {
            gain = ending(toward(gain, 0, step), drop, r, step);
            put(dst + i * 2, r, gain);
        }
        if (i) note(from, heard_ns, i);
        if (gain == 0 || r == drop) {
            r = drop;
            gain = 0;
            flowing = starved = 0;
        }
    }
    if (r >= drop) {
        uint64_t from = r, have = w - r;
        uint32_t start = i, want = n - i;
        // Not before there is enough to go on, or it would run dry again at once.
        if (!flowing && have && (have >= want + rate * 3 / 100 || last)) flowing = 1, starved = 0;
        uint32_t take = !flowing ? 0 : have < want ? (uint32_t)have : want;
        uint32_t dry = flowing && have <= want && !last;
        for (; i < start + take && (on || gain > 0); i++, r++) {
            gain = toward(gain, on ? 1.f : 0.f, step);
            // Always ready to run dry: the last 5 ms in the buffer are a fade, unless more comes in time.
            if (!last) gain = ending(gain, w, r, step);
            loudness = toward(loudness, loud, step);
            put(dst + i * 2, r, gain);
        }
        if (r == w && flowing) {
            flowing = 0;
            starved = dry;
            if (dry) gain = 0;
        }
        if (last) starved = 0;
        if (on && starved) atomic_fetch_add_explicit(&gaps, n - i, memory_order_relaxed);
        note(from, heard_ns + (uint64_t)start * 1000000000u / rate, i - start);
    }
    memset(dst + i * 2, 0, (size_t)(n - i) * 2 * sizeof *dst);
    atomic_store_explicit(&rd, r, memory_order_release);
}

// ------------------------------------------------------------------ null output

#define NULL_RATE 48000u
#define NULL_BLOCK 480u
#define NULL_LEAD_NS 30000000u  // rendered this long before it is "heard", like a real device
#define TAPE_FRAMES (NULL_RATE * 60u)

static float *tape;
static _Atomic uint64_t tape_wr, tape_rd;
static _Atomic uint32_t null_run;

#ifdef _WIN32
static HANDLE null_thread;
uint64_t now_ns(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    uint64_t t = (uint64_t)c.QuadPart, hz = (uint64_t)f.QuadPart;
    return t / hz * 1000000000u + t % hz * 1000000000u / hz;
}
static void nap_ms(uint32_t ms) { Sleep(ms); }
#else
static pthread_t null_thread;
uint64_t now_ns(void) {
#ifdef __APPLE__
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
#endif
}
static void nap_ms(uint32_t ms) { nanosleep(&(struct timespec){0, (long)ms * 1000000}, NULL); }
#endif

#ifdef _WIN32
static DWORD WINAPI null_loop(void *unused) {
#else
static void *null_loop(void *unused) {
#endif
    (void)unused;
    uint64_t due = now_ns();
    while (atomic_load(&null_run)) {
        if (now_ns() < due) {
            nap_ms(1);
            continue;
        }
        float out[NULL_BLOCK * 2];
        render(out, NULL_BLOCK, due + NULL_LEAD_NS);
        due += NULL_BLOCK * 1000000000ull / NULL_RATE;
        uint64_t w = atomic_load_explicit(&tape_wr, memory_order_relaxed);
        if (w + NULL_BLOCK - atomic_load_explicit(&tape_rd, memory_order_acquire) > TAPE_FRAMES) continue;
        for (uint32_t i = 0; i < NULL_BLOCK; i++) memcpy(tape + (w + i) % TAPE_FRAMES * 2, out + i * 2, 2 * sizeof *out);
        atomic_store_explicit(&tape_wr, w + NULL_BLOCK, memory_order_release);
    }
    return 0;
}

static uint32_t null_open(void) {
    tape = malloc((size_t)TAPE_FRAMES * 2 * sizeof *tape);
    if (!tape) return 0;
    rate = NULL_RATE;
    atomic_store(&null_run, 1);
#ifdef _WIN32
    null_thread = CreateThread(NULL, 0, null_loop, NULL, 0, NULL);
    if (null_thread) return rate;
#else
    if (pthread_create(&null_thread, NULL, null_loop, NULL) == 0) return rate;
#endif
    atomic_store(&null_run, 0);
    free(tape);
    tape = NULL;
    return 0;
}

static void null_close(void) {
    if (!atomic_load(&null_run)) return;
    atomic_store(&null_run, 0);
#ifdef _WIN32
    WaitForSingleObject(null_thread, INFINITE);
    CloseHandle(null_thread);
#else
    pthread_join(null_thread, NULL);
#endif
    free(tape);
    tape = NULL;
}

uint64_t es_out_tape(float *stereo, size_t floats) {
    if (!tape) return 0;
    uint64_t r = atomic_load_explicit(&tape_rd, memory_order_relaxed);
    uint64_t n = atomic_load_explicit(&tape_wr, memory_order_acquire) - r;
    if (n > floats / 2) n = floats / 2;
    for (uint64_t i = 0; i < n; i++) memcpy(stereo + i * 2, tape + (r + i) % TAPE_FRAMES * 2, 2 * sizeof *tape);
    atomic_store_explicit(&tape_rd, r + n, memory_order_release);
    return n;
}

// ------------------------------------------------------------------ called by Blood

uint32_t es_out_open(uint32_t kind) {
    es_out_close();
    atomic_store(&wr, 0);
    atomic_store(&rd, 0);
    atomic_store(&drop_to, 0);
    atomic_store(&playing, 0);
    atomic_store(&finished, 0);
    atomic_store(&gaps, 0);
    atomic_store(&block_n, 0);
    atomic_store(&tape_wr, 0);
    atomic_store(&tape_rd, 0);
    gain = 0;
    flowing = starved = 0;
    return kind == 1 ? null_open() : 0;
}

void es_out_close(void) { null_close(); }
void es_out_play(uint32_t on) { atomic_store(&playing, on != 0); }
void es_out_volume(double v) { atomic_store(&volume, (float)(v > 0 ? v < 1 ? v : 1 : 0)); }
uint64_t es_out_pushed(void) { return atomic_load_explicit(&wr, memory_order_acquire); }
uint64_t es_out_gaps(void) { return atomic_load(&gaps); }
uint64_t es_out_now(void) { return now_ns(); }
void es_out_finish(void) { atomic_store_explicit(&finished, 1, memory_order_release); }

uint64_t es_out_space(void) {
    return FRAMES - (atomic_load_explicit(&wr, memory_order_relaxed) - atomic_load_explicit(&rd, memory_order_acquire));
}

uint64_t es_out_push(const float *stereo, size_t floats) {
    uint64_t n = floats / 2, room = es_out_space(), w = atomic_load_explicit(&wr, memory_order_relaxed);
    if (n > room) n = room;
    for (uint64_t i = 0; i < n; i++) memcpy(ring + (w + i) % FRAMES * 2, stereo + i * 2, 2 * sizeof *ring);
    atomic_store_explicit(&wr, w + n, memory_order_release);
    if (n) atomic_store_explicit(&finished, 0, memory_order_release);
    return n;
}

void es_out_drop(void) {
    atomic_store_explicit(&finished, 0, memory_order_release);
    atomic_store_explicit(&drop_to, atomic_load_explicit(&wr, memory_order_relaxed), memory_order_release);
}

int64_t es_out_heard(uint64_t at_ns) {
    uint64_t n = atomic_load_explicit(&block_n, memory_order_acquire), pos = 0;
    if (!n) return -1;
    for (uint64_t i = n; i > 0 && n - i < BLOCKS - 1; i--) {
        uint64_t p = atomic_load_explicit(&blocks[(i - 1) % BLOCKS].pos, memory_order_relaxed);
        uint64_t ns = atomic_load_explicit(&blocks[(i - 1) % BLOCKS].ns, memory_order_relaxed);
        uint64_t len = atomic_load_explicit(&blocks[(i - 1) % BLOCKS].len, memory_order_relaxed);
        atomic_thread_fence(memory_order_acquire);
        if (atomic_load_explicit(&block_n, memory_order_relaxed) - (i - 1) >= BLOCKS) break;  // overwritten meanwhile
        pos = p;
        if (ns <= at_ns) {
            double played = (double)(at_ns - ns) * rate / 1e9;
            return (int64_t)(p + (played < (double)len ? (uint64_t)played : len));
        }
        if (i == 1) return -1;  // the first sound is still on its way
    }
    return (int64_t)pos;
}
