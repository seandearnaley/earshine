// Made songs for the tests: what sounds when is known exactly. Everything comes from the seed.
#include <math.h>
#include <stdint.h>
#include <stddef.h>

#define TAU 6.283185307179586

enum { FOUR, SLOW, FAST, SPEECH, QUIET };
enum { KICK = 1, SNARE = 2, HAT = 3 };

typedef struct { float *drums, *melody; int64_t n; double hz; uint32_t dice; double *at; uint32_t *what; size_t room, hits; } Song;

static uint32_t roll(Song *s) { s->dice ^= s->dice << 13; s->dice ^= s->dice >> 17; s->dice ^= s->dice << 5; return s->dice; }
static float noise(Song *s) { return (float)(int32_t)roll(s) / 2147483648.f; }
static double pick(Song *s, double from, double to) { return from + (to - from) * (roll(s) >> 8) / 16777216.0; }
static double tone(int note) { return 440.0 * pow(2, (note - 69) / 12.0); }
static float saw(double turns) { return (float)(2 * (turns - floor(turns)) - 1); }
static void add(Song *s, float *to, int64_t i, float l, float r) { if (i >= 0 && i < s->n) to[i * 2] += l, to[i * 2 + 1] += r; }

static void hit(Song *s, double t, uint32_t what) {
    if (t * s->hz >= (double)s->n || s->hits >= s->room) return;
    s->at[s->hits] = t;
    s->what[s->hits++] = what;
}

typedef struct { double low, drop, fall, body, crack; } Kit;

static void kick(Song *s, double t, Kit k, float loud) {
    hit(s, t, KICK);
    int64_t from = (int64_t)(t * s->hz);
    double turns = 0;
    for (int64_t i = 0; i < (int64_t)(0.35 * s->hz); i++) {
        double x = (double)i / s->hz;
        turns += (k.low + k.drop * exp(-x * 38)) / s->hz;
        float v = loud * (0.85f * (float)(sin(TAU * turns) * exp(-x * k.fall)) + 0.25f * noise(s) * (float)exp(-x * 300));
        add(s, s->drums, from + i, v, v);
    }
}
static void snare(Song *s, double t, Kit k, float loud) {
    hit(s, t, SNARE);
    int64_t from = (int64_t)(t * s->hz);
    for (int64_t i = 0; i < (int64_t)(0.2 * s->hz); i++) {
        double x = (double)i / s->hz;
        float v = loud * (0.32f * noise(s) + 0.2f * (float)sin(TAU * k.body * x)) * (float)exp(-x * k.crack);
        add(s, s->drums, from + i, v * 0.9f, v);
    }
}
static void hat(Song *s, double t, float loud, double fall, float side) {
    hit(s, t, HAT);
    int64_t from = (int64_t)(t * s->hz);
    float last = 0;
    for (int64_t i = 0; i < (int64_t)(0.07 * s->hz); i++) {
        float w = noise(s), v = loud * (w - last) * (float)exp(-(double)i / s->hz * fall);
        last = w;
        add(s, s->drums, from + i, v * (1 - side), v * (1 + side));
    }
}
// Brushes: a soft swish that swells and goes, not a stroke.
static void brush(Song *s, double t, float loud) {
    int64_t from = (int64_t)(t * s->hz), len = (int64_t)(0.25 * s->hz);
    float last = 0;
    for (int64_t i = 0; i < len; i++) {
        double x = (double)i / (double)len;
        last += 0.5f * (noise(s) - last);
        float v = loud * last * (float)(sin(3.14159265 * x) * (1 - x));
        add(s, s->drums, from + i, v, v * 0.8f);
    }
}

static const int CHORDS[4][4] = {{45, 57, 60, 64}, {41, 53, 57, 60}, {48, 55, 60, 64}, {43, 55, 59, 62}};

// Dance music: a kick on every beat, everything else ducks under it.
static void four(Song *s, Kit k) {
    double beat = 60.0 / 128, end = (double)s->n / s->hz;
    int shift = (int)(roll(s) % 7) - 3, turn = (int)(roll(s) % 4), step = 3 + 2 * (int)(roll(s) % 3);
    for (int b = 0; b * beat < end; b++) {
        double t = b * beat;
        int bar = b / 4;
        if (bar >= 2 && bar % 16 != 14 && bar % 16 != 15) kick(s, t, k, 1);
        if (bar >= 4 && b % 2 == 1) snare(s, t, k, 1);
        if (bar >= 3) for (int h = 0; h < 4; h++) hat(s, t + h * beat / 4, h == 2 ? 0.17f : 0.07f, h == 2 ? 32 : 80, h % 2 ? 0.25f : -0.25f);
    }
    double bass = 0;
    float low = 0;
    for (int64_t i = 0; i < s->n; i++) {
        double t = (double)i / s->hz;
        int six = (int)(t / (beat / 4)), b = six / 4, bar = six / 16;
        const int *c = CHORDS[(bar / 2 + turn) % 4];
        double into = t - six * beat / 4, since = t - b * beat;
        float duck = bar >= 2 && bar % 16 != 14 && bar % 16 != 15 ? 0.3f + 0.7f * (float)fmin(1, since / (beat * 0.6)) : 1;
        float l = 0, r = 0;
        for (int n = 1; n < 4; n++) {
            double f = tone(c[n] + shift);
            l += (float)(sin(TAU * f * 1.003 * t) + 0.4 * sin(TAU * f * 2.004 * t));
            r += (float)(sin(TAU * f * 0.997 * t) + 0.4 * sin(TAU * f * 1.996 * t));
        }
        float swell = (float)fmin(1, t / 3);
        l *= 0.055f * duck * swell, r *= 0.055f * duck * swell;
        if (bar >= 4) {
            bass += tone(c[0] + shift - 12 + (six % 8 == 6 ? 12 : 0)) / s->hz;
            low += (float)((0.04 + 0.10 * exp(-into * 18)) * 44100 / s->hz) * (saw(bass) - low);
            l += 0.5f * low * duck, r += 0.5f * low * duck;
        }
        if (bar >= 8) {
            double f = tone(c[1 + (six * step) % 3] + shift + 12 + 12 * ((six / 3) % 2));
            float a = 0.13f * (float)(exp(-into * 14) * fmin(1, into * 500) * sin(TAU * f * t + 1.5 * exp(-into * 20) * sin(TAU * 2 * f * t)));
            float side = 0.4f * sinf((float)six * 0.7f);
            l += a * (1 - 2 * side), r += a * (1 + 2 * side);
        }
        add(s, s->melody, i, l, r);
    }
}

static void piano(Song *s, double t, int note, float loud, double lasts) {
    int64_t from = (int64_t)(t * s->hz);
    double f = tone(note);
    for (int64_t i = 0; i < (int64_t)(lasts * s->hz); i++) {
        double x = (double)i / s->hz, v = 0;
        for (int h = 1; h <= 5; h++) v += sin(TAU * f * h * (1 + 0.0004 * h * h) * x) * exp(-x * (1.2 + 0.9 * h)) / (h * h * 0.7 + 0.3);
        v *= loud * fmin(1, x * 250) * fmin(1, (lasts - x) * 20);
        add(s, s->melody, from + i, (float)v * (note < 60 ? 1 : 0.8f), (float)v * (note < 60 ? 0.8f : 1));
    }
}

// A slow piano with brushes: a soft kick on the first beat, a light snare on the third.
static void slow(Song *s, Kit k) {
    double beat = 60.0 / 76, end = (double)s->n / s->hz;
    int shift = (int)(roll(s) % 5) - 2, turn = (int)(roll(s) % 4);
    for (int b = 0; b * beat < end; b++) {
        double t = b * beat;
        const int *c = CHORDS[(b / 4 + turn) % 4];
        if (b % 4 == 0) kick(s, t, k, 0.45f);
        if (b % 4 == 2) snare(s, t, k, 0.4f);
        brush(s, t, 0.25f);
        hat(s, t + beat / 2, 0.05f, 60, 0.2f);
        if (b % 2 == 0) for (int n = 0; n < 4; n++) piano(s, t, c[n] + shift, 0.10f, beat * 2);
        piano(s, t + (roll(s) % 3 ? 0 : beat / 2), c[1 + roll(s) % 3] + shift + 12, 0.16f, beat * 1.5);
    }
}

// A broken beat at 174: kicks on steps 0 and 10 of 16, snares on 4 and 12.
static void fast(Song *s, Kit k) {
    double beat = 60.0 / 174, end = (double)s->n / s->hz, sub = 0;
    int shift = (int)(roll(s) % 7) - 3, turn = (int)(roll(s) % 4);
    for (int six = 0; six * beat / 4 < end; six++) {
        double t = six * beat / 4;
        int at = six % 16;
        if (at == 0 || at == 10) kick(s, t, k, 0.9f);
        if (at == 4 || at == 12) snare(s, t, k, 1.1f);
        if (at % 2 == 0) hat(s, t, at % 4 ? 0.12f : 0.08f, 50, 0);
    }
    float low = 0;
    for (int64_t i = 0; i < s->n; i++) {
        double t = (double)i / s->hz;
        int bar = (int)(t / (beat * 4));
        const int *c = CHORDS[(bar / 4 + turn) % 4];
        double f = tone(c[0] + shift - 12), l = 0, r = 0;
        sub += f / s->hz;
        low += (float)((0.05 + 0.03 * sin(TAU * t * 0.7)) * 44100 / s->hz) * (saw(sub) + saw(sub * 1.007) - low);
        for (int n = 1; n < 4; n++) l += sin(TAU * tone(c[n] + shift + 12) * 1.002 * t), r += sin(TAU * tone(c[n] + shift + 12) * 0.998 * t);
        add(s, s->melody, i, (float)(0.2 * low + 0.04 * l), (float)(0.2 * low + 0.04 * r));
    }
}

// Syllables of uneven length and pitch, with hisses and pauses. Nothing in it repeats evenly.
static void speech(Song *s) {
    double t = 0.2, end = (double)s->n / s->hz, turns = 0;
    while (t < end) {
        double len = pick(s, 0.07, 0.32), f = pick(s, 95, 190), bend = pick(s, -0.25, 0.15), colour = pick(s, 400, 1800);
        float loud = (float)pick(s, 0.1, 0.3), hiss = roll(s) % 3 ? 0 : (float)pick(s, 0.02, 0.08), last = 0;
        int64_t from = (int64_t)(t * s->hz), n = (int64_t)(len * s->hz);
        for (int64_t i = 0; i < n; i++) {
            double x = (double)i / (double)n, v = 0;
            turns += f * (1 + bend * x) / s->hz;
            for (int h = 1; h <= 16; h++) { double off = (f * h - colour) / 350; v += sin(TAU * turns * h) * (0.25 / h + 0.5 * exp(-off * off)); }
            float w = noise(s), a = (float)(sin(3.14159265 * pow(x, 0.7)) * loud * v * 0.5) + (x < 0.35 ? hiss * (w - last) : 0);
            last = w;
            add(s, s->melody, from + i, a, a);
        }
        t += len + (roll(s) % 6 ? pick(s, 0.01, 0.09) : pick(s, 0.25, 0.8));
    }
}

// Interleaved stereo. `all` is both parts together, and never louder than 1. Gives the number of hits, sorted by time.
size_t es_song_make(uint32_t kind, uint32_t seed, uint32_t rate, float *all, size_t floats, float *drums, size_t dn, float *melody, size_t mn,
                    double *at, size_t an, uint32_t *what, size_t wn) {
    if (dn < floats) floats = dn;
    if (mn < floats) floats = mn;
    Song s = {.drums = drums, .melody = melody, .n = (int64_t)(floats / 2), .hz = rate, .dice = seed * 2654435761u + 77, .at = at, .what = what, .room = an < wn ? an : wn};
    for (size_t i = 0; i < floats; i++) drums[i] = melody[i] = 0;
    for (int i = 0; i < 8; i++) roll(&s);
    Kit k = {pick(&s, 42, 58), pick(&s, 90, 170), pick(&s, 7, 13), pick(&s, 165, 230), pick(&s, 16, 26)};
    if (kind == FOUR || kind == QUIET) four(&s, k);
    if (kind == SLOW) slow(&s, k);
    if (kind == FAST) fast(&s, k);
    if (kind == SPEECH) speech(&s);
    float level = kind == QUIET ? 0.01f : 1;
    for (size_t i = 0; i < floats; i++) all[i] = level * tanhf(drums[i] + melody[i]);
    for (size_t i = 1; i < s.hits; i++) for (size_t j = i; j && at[j] < at[j - 1]; j--) {
        double t = at[j]; at[j] = at[j - 1]; at[j - 1] = t;
        uint32_t w = what[j]; what[j] = what[j - 1]; what[j - 1] = w;
    }
    return s.hits;
}
