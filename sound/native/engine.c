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

#define ROOM 65536u          // frames to come: about 1.4 s
#define FRAMES (2 * ROOM)    // and as many that were played, for es_out_peek
#define BLOCKS 512u

static float ring[FRAMES * 2];
static _Atomic uint64_t wr, rd;    // positions: the next frame to push, the next to play
static _Atomic uint64_t drop_to;   // everything before this is to be forgotten
static _Atomic uint64_t redone = UINT64_MAX;  // from here on pushed sound was replaced, for es_out_redone
static _Atomic uint32_t playing, finished;
static _Atomic float volume = 1;
static _Atomic uint64_t gaps;
static _Atomic uint32_t rate;
static _Atomic uint64_t first_ns;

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
    if (len && !atomic_load_explicit(&first_ns, memory_order_relaxed)) atomic_store_explicit(&first_ns, ns, memory_order_relaxed);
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
    uint32_t hz = atomic_load_explicit(&rate, memory_order_relaxed);
    // In this order: whoever sees `finished` or `drop_to` also sees everything pushed before it.
    uint32_t last = atomic_load_explicit(&finished, memory_order_acquire);
    uint64_t drop = atomic_load_explicit(&drop_to, memory_order_acquire);
    uint64_t w = atomic_load_explicit(&wr, memory_order_acquire);
    uint64_t r = atomic_load_explicit(&rd, memory_order_relaxed);
    uint32_t on = atomic_load_explicit(&playing, memory_order_relaxed);
    float loud = atomic_load_explicit(&volume, memory_order_relaxed);
    float step = 1.f / (0.005f * (float)hz);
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
        uint64_t from = r, have = w > r ? w - r : 0;  // less than none: some was taken back at the last moment
        uint32_t start = i, want = n - i;
        // Not before there is enough to go on, or it would run dry again at once.
        if (!flowing && have && (have >= want + hz * 3 / 100 || last)) flowing = 1, starved = 0;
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
        note(from, heard_ns + (uint64_t)start * 1000000000u / hz, i - start);
    }
    memset(dst + i * 2, 0, (size_t)(n - i) * 2 * sizeof *dst);
    atomic_store_explicit(&rd, r, memory_order_release);
}

// ------------------------------------------------------------------ null output

#define NULL_LEAD_NS 30000000u  // rendered this long before it is "heard", like a real device
#define TAPE_FRAMES (48000u * 60u)

static float *tape;
static _Atomic uint64_t tape_wr, tape_rd;
static _Atomic uint32_t null_run, null_rate;  // a rate of 0: no device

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
uint64_t es_use_cpu(void) {
    FILETIME made, ended, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user)) return 0;
    return (((uint64_t)kernel.dwHighDateTime << 32 | kernel.dwLowDateTime) + ((uint64_t)user.dwHighDateTime << 32 | user.dwLowDateTime)) * 100;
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
uint64_t es_use_cpu(void) {
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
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
    uint32_t hz = atomic_load(&null_rate), block = hz / 100;
    while (atomic_load(&null_run)) {
        if (now_ns() < due) {
            nap_ms(1);
            continue;
        }
        due += 10000000;
        if (atomic_load(&null_rate) == 0) continue;
        float out[4096];
        render(out, block, due - 10000000 + NULL_LEAD_NS);
        uint64_t w = atomic_load_explicit(&tape_wr, memory_order_relaxed);
        if (w + block - atomic_load_explicit(&tape_rd, memory_order_acquire) > TAPE_FRAMES) continue;
        for (uint32_t i = 0; i < block; i++) memcpy(tape + (w + i) % TAPE_FRAMES * 2, out + i * 2, 2 * sizeof *out);
        atomic_store_explicit(&tape_wr, w + block, memory_order_release);
    }
    return 0;
}

static int null_start(void) {
    if (!tape && !(tape = malloc((size_t)TAPE_FRAMES * 2 * sizeof *tape))) return 0;
    atomic_store(&null_run, 1);
#ifdef _WIN32
    null_thread = CreateThread(NULL, 0, null_loop, NULL, 0, NULL);
    if (null_thread) return 1;
#else
    if (pthread_create(&null_thread, NULL, null_loop, NULL) == 0) return 1;
#endif
    atomic_store(&null_run, 0);
    return 0;
}

static void null_stop(void) {
    if (!atomic_load(&null_run)) return;
    atomic_store(&null_run, 0);
#ifdef _WIN32
    WaitForSingleObject(null_thread, INFINITE);
    CloseHandle(null_thread);
#else
    pthread_join(null_thread, NULL);
#endif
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

// ------------------------------------------------------------------ opening, and device changes

static uint32_t kind;
static _Atomic uint32_t changed, open_rate;  // open_rate: 0 while no device is open
static _Atomic uint64_t look_at;  // when to act on it: changes come in bursts

// An open device keeps the computer awake, so after a while with nothing to play it is closed.
#define REST_NS 3000000000u
static uint32_t resting;
static uint64_t busy_at;  // when the device was last needed

static void halt(void) {
    if (kind == 1) null_stop();
    else sys_close();
}

static uint32_t begin(void) {
    uint32_t hz = kind == 1 ? atomic_load(&null_rate) : sys_open();
    if (hz && hz != atomic_load(&rate)) {
        es_out_drop();  // before it can be played at the wrong speed
        atomic_store(&rate, hz);
    }
    gain = 0;
    flowing = starved = 0;
    if (hz && !(kind == 1 ? null_start() : sys_start())) hz = 0;
    if (!hz) halt();
    atomic_store(&open_rate, hz);
    return hz;
}

uint32_t es_out_open(uint32_t k) {
    es_out_close();
    atomic_store(&wr, 0);
    atomic_store(&rd, 0);
    atomic_store(&drop_to, 0);
    atomic_store(&redone, UINT64_MAX);
    atomic_store(&playing, 0);
    atomic_store(&finished, 0);
    atomic_store(&gaps, 0);
    atomic_store(&block_n, 0);
    atomic_store(&first_ns, 0);
    atomic_store(&tape_wr, 0);
    atomic_store(&tape_rd, 0);
    atomic_store(&changed, 0);
    atomic_store(&null_rate, 48000);
    resting = 0;
    busy_at = now_ns();
    kind = k;
    uint32_t hz = begin();
    if (!hz) out_changed();  // es_out_changed() keeps trying
    return hz;
}

void es_out_close(void) {
    halt();
    atomic_store(&open_rate, 0);
    free(tape);
    tape = NULL;
}

void out_changed(void) {
    atomic_store(&look_at, now_ns() + 50000000);
    atomic_store(&changed, 1);
}

void es_out_fake_change(uint32_t hz) {
    atomic_store(&null_rate, hz);
    out_changed();
}

// Something is to be played, or to be forgotten: that too shows only once the output has run.
static int needed(void) {
    uint64_t r = atomic_load(&rd);
    return r < atomic_load(&drop_to) || (atomic_load(&playing) && r < atomic_load(&wr));
}

uint32_t es_out_changed(void) {
    uint64_t now = now_ns();
    uint32_t hz;
    if (resting) {
        if (!needed()) return 0;
        uint32_t before = atomic_load(&rate);
        resting = 0;
        busy_at = now;
        atomic_store(&changed, 0);
        hz = begin();
        if (hz) return hz == before ? 0 : hz;
        es_out_drop();
    } else {
        if (needed()) busy_at = now;
        if (!atomic_load(&changed) || now < atomic_load(&look_at)) {
            if (atomic_load(&open_rate) && now - busy_at > REST_NS) {
                halt();
                resting = 1;
            }
            return 0;
        }
        atomic_store(&changed, 0);
        if (kind != 1 && sys_same()) return 0;
        halt();
        es_out_drop();
        hz = begin();
    }
    if (!hz) {
        atomic_store(&look_at, now_ns() + 500000000);
        atomic_store(&changed, 1);
    }
    return hz;
}

// ------------------------------------------------------------------ called by Blood

void es_out_play(uint32_t on) { atomic_store(&playing, on != 0); }
void es_out_volume(double v) { atomic_store(&volume, (float)(v > 0 ? v < 1 ? v : 1 : 0)); }
uint64_t es_out_pushed(void) { return atomic_load_explicit(&wr, memory_order_acquire); }
uint64_t es_out_gaps(void) { return atomic_load(&gaps); }
uint64_t es_out_now(void) { return now_ns(); }
uint32_t es_out_rate(void) { return atomic_load(&open_rate); }
uint64_t es_out_first(void) { return atomic_load(&first_ns); }
void es_out_finish(void) { atomic_store_explicit(&finished, 1, memory_order_release); }

uint64_t es_out_space(void) {
    uint64_t w = atomic_load_explicit(&wr, memory_order_relaxed), r = atomic_load_explicit(&rd, memory_order_acquire);
    return ROOM - (w > r ? w - r : 0);
}

uint64_t es_out_push(const float *stereo, size_t floats) {
    uint64_t n = floats / 2, room = es_out_space(), w = atomic_load_explicit(&wr, memory_order_relaxed);
    if (n > room) n = room;
    for (uint64_t i = 0; i < n; i++) memcpy(ring + (w + i) % FRAMES * 2, stereo + i * 2, 2 * sizeof *ring);
    atomic_store_explicit(&wr, w + n, memory_order_release);
    if (n) atomic_store_explicit(&finished, 0, memory_order_release);
    return n;
}

// Far enough ahead of what is being played, so that `render` cannot be reading it. Should this thread be held up right
// in here for all that time, some of it is still heard, and the first of what is pushed next is not.
uint32_t es_out_unpush(uint64_t from) {
    if (from >= atomic_load_explicit(&wr, memory_order_relaxed)) return 1;
    uint64_t due = atomic_load_explicit(&rd, memory_order_acquire), drop = atomic_load_explicit(&drop_to, memory_order_relaxed);
    if (from < (due > drop ? due : drop) + atomic_load(&rate) / 10) return 0;
    atomic_store_explicit(&finished, 0, memory_order_release);
    atomic_store_explicit(&wr, from, memory_order_release);
    // Told only now: whoever hears of it earlier could read the old sound once more and keep it.
    uint64_t was = atomic_load(&redone);
    while (from < was && !atomic_compare_exchange_weak(&redone, &was, from)) {}
    return 1;
}

uint64_t es_out_redone(void) { return atomic_exchange(&redone, UINT64_MAX); }
uint64_t es_out_dropped(void) { return atomic_load_explicit(&drop_to, memory_order_acquire); }

uint64_t es_out_ahead(uint64_t from, float *stereo, size_t floats) {
    uint64_t n = floats / 2, w = atomic_load_explicit(&wr, memory_order_acquire);
    if (from >= w || w - from > FRAMES) return 0;
    if (n > w - from) n = w - from;
    for (uint64_t i = 0; i < n; i++) memcpy(stereo + i * 2, ring + (from + i) % FRAMES * 2, 2 * sizeof *ring);
    // Written over meanwhile? A push may be under way: it writes first and raises `wr` after.
    atomic_thread_fence(memory_order_acquire);
    w = atomic_load_explicit(&wr, memory_order_relaxed);
    uint64_t r = atomic_load_explicit(&rd, memory_order_relaxed), top = (w < r ? w : r) + ROOM;
    return (top > w ? top : w) <= from + FRAMES ? n : 0;
}

uint32_t es_out_peek(float *stereo, size_t floats) {
    int64_t heard = es_out_heard(now_ns());
    uint64_t n = floats / 2;
    if (heard < 0) return 0;
    uint64_t end = (uint64_t)heard, skipped = atomic_load_explicit(&drop_to, memory_order_acquire);
    for (uint64_t i = 0; i < n; i++) {
        uint64_t back = n - i;
        // Before the start there was nothing, and what was dropped was never heard.
        if (back > end || (end >= skipped && end - back < skipped)) stereo[i * 2] = stereo[i * 2 + 1] = 0;
        else memcpy(stereo + i * 2, ring + (end - back) % FRAMES * 2, 2 * sizeof *ring);
    }
    // Written over meanwhile? Only if this thread was held up for a second.
    return atomic_load_explicit(&wr, memory_order_acquire) + n <= end + FRAMES;
}

void es_out_drop(void) {
    atomic_store_explicit(&finished, 0, memory_order_release);
    atomic_store_explicit(&drop_to, atomic_load_explicit(&wr, memory_order_relaxed), memory_order_release);
}

static int64_t clock_at(uint64_t at_ns, int beyond) {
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
            double played = (double)(at_ns - ns) * atomic_load_explicit(&rate, memory_order_relaxed) / 1e9;
            if (played < (double)len) return (int64_t)(p + (uint64_t)played);
            // An empty block: it is paused, or there was nothing just then. If there is by now, it goes on with the next one.
            if (!beyond || i < n || (!len && !atomic_load_explicit(&playing, memory_order_relaxed))) return (int64_t)(p + len);
            // The device goes on where the sound does: after a drop that is not where it stopped.
            uint64_t end = p + len, drop = atomic_load_explicit(&drop_to, memory_order_acquire), w = atomic_load_explicit(&wr, memory_order_acquire);
            if (end < drop) end = drop;
            uint64_t to = end + (uint64_t)(played - (double)len);
            return (int64_t)(to < w ? to : w > end ? w : end);
        }
        if (i == 1) return -1;  // the first sound is still on its way
    }
    return (int64_t)pos;
}

int64_t es_out_heard(uint64_t at_ns) { return clock_at(at_ns, 0); }
int64_t es_out_will(uint64_t at_ns) { return clock_at(at_ns, 1); }
