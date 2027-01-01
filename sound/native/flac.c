// FLAC, as RFC 9639 describes it. Every frame carries its position and two checksums, so a damaged or lost one is
// noticed: it plays as silence and decoding goes on with the next.
#include "flac.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

struct Flac {
    FILE *file;
    FlacInfo info;
    uint32_t fixed;       // frames per block when all are the same size
    uint64_t first, end;  // where the frames start and the file ends
    uint64_t at;          // where the next frame should start
    int64_t *pcm;         // `block` samples for each channel
    uint8_t buf[65536];
    uint64_t buf_at;
    size_t buf_len, buf_pos;
    uint64_t cache;  // bits read from the file but not used yet, fewer than 8 between frames
    uint32_t held;
    uint16_t crc;  // over everything read since the frame began
    int over;      // ran past the end
};

static uint16_t crc16_table[256];
static uint8_t crc8_table[256];
static _Atomic int tables;  // made, and whole. Two threads may both make them: they write the same

static void make_tables(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t a = i << 8, b = i;
        for (int k = 0; k < 8; k++) {
            a = a & 0x8000 ? a << 1 ^ 0x8005 : a << 1;
            b = b & 0x80 ? b << 1 ^ 0x07 : b << 1;
        }
        crc16_table[i] = (uint16_t)a;
        crc8_table[i] = (uint8_t)b;
    }
}

static uint64_t tell(const Flac *f) { return f->buf_at + f->buf_pos; }

static void go(Flac *f, uint64_t at) {
    f->held = 0;
    f->cache = 0;
    f->crc = 0;
    f->over = 0;
    if (at >= f->buf_at && at <= f->buf_at + f->buf_len) {
        f->buf_pos = (size_t)(at - f->buf_at);
        return;
    }
#ifdef _WIN32
    int bad = _fseeki64(f->file, (int64_t)at, SEEK_SET);
#else
    int bad = fseeko(f->file, (off_t)at, SEEK_SET);
#endif
    f->buf_at = at;
    f->buf_pos = f->buf_len = 0;
    f->over = bad != 0;
}

static uint8_t byte(Flac *f) {
    if (f->buf_pos == f->buf_len) {
        f->buf_at += f->buf_len;
        f->buf_pos = 0;
        f->buf_len = f->over ? 0 : fread(f->buf, 1, sizeof f->buf, f->file);
        if (!f->buf_len) {
            f->over = 1;
            return 0;
        }
    }
    uint8_t b = f->buf[f->buf_pos++];
    f->crc = (uint16_t)(f->crc << 8 ^ crc16_table[f->crc >> 8 ^ b]);
    return b;
}

static uint64_t bits(Flac *f, uint32_t n) {  // n up to 56
    while (f->held < n) f->cache = f->cache << 8 | byte(f), f->held += 8;
    f->held -= n;
    return f->cache >> f->held & ((1ull << n) - 1);
}

static int64_t signed_bits(Flac *f, uint32_t n) {
    if (!n) return 0;
    uint64_t v = bits(f, n), top = 1ull << (n - 1);
    return (int64_t)((v ^ top) - top);
}

static uint32_t zeros(Flac *f) {  // counts zeros up to a one
    uint32_t n = 0;
    for (;;) {
        uint64_t left = f->cache & ((1ull << f->held) - 1);
        if (left) {
            uint32_t skip = (uint32_t)__builtin_clzll(left) - (64 - f->held);
            f->held -= skip + 1;
            return n + skip;
        }
        n += f->held;
        f->held = 0;
        if (f->over) return n;
        f->cache = byte(f);
        f->held = 8;
    }
}

typedef struct { uint32_t size, bits, mode; uint64_t pos; } Head;  // mode: channels - 1, or 8, 9, 10 for the stereo tricks

static int read_head(Flac *f, Head *h) {
    uint8_t b[16];
    size_t n = 0;
    for (; n < 4; n++) b[n] = byte(f);
    if (b[0] != 0xff || (b[1] & 0xfe) != 0xf8 || b[3] & 1) return 0;
    uint32_t size = b[2] >> 4, rate = b[2] & 15, mode = b[3] >> 4, depth = b[3] >> 1 & 7;
    static const uint8_t depths[8] = {0, 8, 12, 0, 16, 20, 24, 32};
    static const uint32_t rates[12] = {0, 88200, 176400, 192000, 8000, 16000, 22050, 24000, 32000, 44100, 48000, 96000};
    if (size == 0 || rate == 15 || mode > 10 || depth == 3) return 0;

    // The frame's number, or its position, written the way UTF-8 writes letters.
    uint64_t number = b[n++] = byte(f);
    uint32_t more = 0;
    if (number >= 0x80) {
        while (more < 7 && number & (0x40u >> more)) more++;
        if (more == 0 || more > 6) return 0;
        number &= 0x3fu >> more;
        for (uint32_t i = 0; i < more; i++) {
            b[n] = byte(f);
            if ((b[n] & 0xc0) != 0x80) return 0;
            number = number << 6 | (b[n++] & 0x3f);
        }
    }
    if (size == 6) h->size = (b[n++] = byte(f)) + 1u;
    else if (size == 7) h->size = (b[n] = byte(f)) * 256u, h->size += (b[n + 1] = byte(f)) + 1u, n += 2;
    else h->size = size == 1 ? 192 : size < 6 ? 576u << (size - 2) : 256u << (size - 8);
    uint32_t hz = rate < 12 ? rates[rate] : 0;
    if (rate == 12) hz = (b[n++] = byte(f)) * 1000u;
    if (rate > 12) hz = (b[n] = byte(f)) * 256u, hz += b[n + 1] = byte(f), hz *= rate == 14 ? 10 : 1, n += 2;
    uint8_t crc = 0;
    for (size_t i = 0; i < n; i++) crc = crc8_table[crc ^ b[i]];
    if (byte(f) != crc || f->over) return 0;

    h->mode = mode;
    h->bits = depth ? depths[depth] : f->info.bits;
    h->pos = b[1] & 1 ? number : number * f->fixed;
    return h->size <= f->info.block && (!hz || hz == f->info.rate) && h->bits == f->info.bits && (mode < 8 ? mode + 1 : 2) == f->info.channels;
}

static int read_residual(Flac *f, int64_t *s, uint32_t size, uint32_t order) {
    uint32_t kind = (uint32_t)bits(f, 2), parts = 1u << bits(f, 4), i = order;
    if (kind > 1 || size % parts || size / parts < order) return 0;
    for (uint32_t p = 0; p < parts; p++) {
        uint32_t end = size / parts * (p + 1), wide = kind ? 5 : 4, k = (uint32_t)bits(f, wide);
        if (k == (1u << wide) - 1) {
            for (k = (uint32_t)bits(f, 5); i < end; i++) s[i] = signed_bits(f, k);
        } else {
            for (; i < end; i++) {
                uint64_t v = (uint64_t)zeros(f) << k | bits(f, k);
                s[i] = (int64_t)(v >> 1) ^ -(int64_t)(v & 1);
            }
        }
        if (f->over) return 0;
    }
    return 1;
}

static int read_channel(Flac *f, int64_t *s, uint32_t size, uint32_t depth) {
    if (bits(f, 1)) return 0;
    uint32_t type = (uint32_t)bits(f, 6), wasted = bits(f, 1) ? zeros(f) + 1 : 0;
    if (wasted >= depth) return 0;
    depth -= wasted;
    if (type == 0) {
        int64_t v = signed_bits(f, depth);
        for (uint32_t i = 0; i < size; i++) s[i] = v;
    } else if (type == 1) {
        for (uint32_t i = 0; i < size; i++) s[i] = signed_bits(f, depth);
    } else {
        // Each sample is foretold from the ones before it; the file holds only by how much that was wrong.
        static const int8_t fixed[5][4] = {{0}, {1}, {2, -1}, {3, -3, 1}, {4, -6, 4, -1}};
        uint32_t order = type >= 32 ? type - 31 : type - 8, shift = 0;
        int64_t c[32] = {0};
        if ((type < 32 && (type < 8 || type > 12)) || order > size) return 0;
        for (uint32_t i = 0; i < order; i++) s[i] = signed_bits(f, depth);
        if (type >= 32) {
            uint32_t wide = (uint32_t)bits(f, 4) + 1;
            shift = (uint32_t)bits(f, 5);
            if (wide == 16 || shift > 15) return 0;
            for (uint32_t i = 0; i < order; i++) c[i] = signed_bits(f, wide);
        } else {
            for (uint32_t i = 0; i < order; i++) c[i] = fixed[order][i];
        }
        if (!read_residual(f, s, size, order)) return 0;
        for (uint32_t i = order; i < size; i++) {
            uint64_t sum = 0;  // unsigned: a damaged file may overflow it
            for (uint32_t k = 0; k < order; k++) sum += (uint64_t)c[k] * (uint64_t)s[i - 1 - k];
            s[i] = (int64_t)((uint64_t)s[i] + (uint64_t)((int64_t)sum >> shift));
        }
    }
    if (wasted) for (uint32_t i = 0; i < size; i++) s[i] = (int64_t)((uint64_t)s[i] << wasted);
    return !f->over;
}

// Decodes the frame that starts at `at` into `pcm`. 1 when both checksums agree, -1 when only the header's does.
static int read_frame(Flac *f, uint64_t at, Head *h) {
    go(f, at);
    if (!read_head(f, h)) return 0;
    for (uint32_t c = 0; c < f->info.channels; c++) {
        uint32_t side = (h->mode == 8 && c == 1) || (h->mode == 9 && c == 0) || (h->mode == 10 && c == 1);
        if (!read_channel(f, f->pcm + (size_t)c * f->info.block, h->size, h->bits + side)) return -1;
    }
    f->held = 0;
    uint16_t want = f->crc;
    uint32_t hi = byte(f), lo = byte(f);
    return !f->over && want == (hi << 8 | lo) ? 1 : -1;
}

// Moves to the first place from `at` on, before `end`, where a header fits.
static int find_head(Flac *f, uint64_t at, uint64_t end, uint64_t *found, Head *h) {
    for (; at < end; at++) {
        go(f, at);
        if (byte(f) != 0xff) {
            if (f->over) return 0;
            continue;
        }
        go(f, at);
        if (read_head(f, h)) {
            *found = at;
            return 1;
        }
    }
    return 0;
}

uint32_t flac_next(Flac *f, float *dst, uint64_t *pos) {
    Head h;
    int r = read_frame(f, f->at, &h);
    if (r == 0) {
        if (!find_head(f, f->at + 1, f->end, &f->at, &h)) return 0;
        r = read_frame(f, f->at, &h);
    }
    if (r < 0 && f->over) return 0;  // cut off in the middle
    uint32_t ch = f->info.channels;
    if (r < 0) {
        memset(dst, 0, (size_t)h.size * ch * sizeof *dst);
        if (!find_head(f, f->at + 1, f->end, &f->at, &(Head){0})) f->at = f->end;
    } else {
        f->at = tell(f);
        int64_t *a = f->pcm, *b = f->pcm + f->info.block;
        float scale = 1.f / (float)(1ull << (f->info.bits - 1));
        if (h.mode == 8) for (uint32_t i = 0; i < h.size; i++) b[i] = a[i] - b[i];
        if (h.mode == 9) for (uint32_t i = 0; i < h.size; i++) a[i] += b[i];
        if (h.mode == 10) for (uint32_t i = 0; i < h.size; i++) {
            int64_t mid = a[i] * 2 | (b[i] & 1), side = b[i];
            a[i] = (mid + side) >> 1;
            b[i] = (mid - side) >> 1;
        }
        for (uint32_t c = 0; c < ch; c++) for (uint32_t i = 0; i < h.size; i++) dst[(size_t)i * ch + c] = (float)f->pcm[(size_t)c * f->info.block + i] * scale;
    }
    *pos = h.pos;
    return h.size;
}

// Reads the frame at `at` like `read_frame`. One that proves wrong is taken off `left`: a file made of false headers
// must not keep us busy. The limit is about half a minute of damaged sound.
static int try_frame(Flac *f, uint64_t at, Head *h, int64_t *left) {
    int good = read_frame(f, at, h) == 1;
    if (!good) *left -= 4096 + (int64_t)(tell(f) - at) + (int64_t)h->size * f->info.channels;
    return good;
}

enum { WASTE = 4 << 20 };

void flac_seek(Flac *f, uint64_t frame) {
    uint64_t lo = f->first, hi = f->end;
    while (hi - lo > 32768) {
        uint64_t mid = lo + (hi - lo) / 2, at = mid;
        Head h;
        int good = 0;
        // A header can turn up by chance inside the sound, so the whole frame has to be right.
        for (int64_t left = WASTE; left > 0 && at < hi && find_head(f, at, hi, &at, &h); at++) {
            if ((good = try_frame(f, at, &h, &left))) break;
        }
        if (good && h.pos <= frame) lo = at;
        else hi = mid;
    }
    f->at = lo;
}

// For a file that does not say how long it is: where its last whole frame ends, or 0. One frame can take 2 MB.
static uint64_t length(Flac *f) {
    uint64_t least = f->end - f->first > 4194304 ? f->end - 4194304 : f->first, frames = 0, at = f->end;
    int64_t left = WASTE;
    while (!frames && left > 0 && at > least) {  // backwards, half a buffer at a time
        uint64_t from = at - least > sizeof f->buf / 2 ? at - sizeof f->buf / 2 : least;
        while (!frames && left > 0 && at > from) {
            if (f->buf_at != from || !f->buf_len) {  // the first time, and after a try has moved the buffer on
                f->buf_at = UINT64_MAX;
                f->buf_len = 0;
                go(f, from);
                byte(f);
            }
            go(f, --at);
            if (byte(f) != 0xff) continue;
            Head h;
            go(f, at);
            if (!read_head(f, &h)) continue;
            if (try_frame(f, at, &h, &left)) frames = h.pos + h.size;
        }
    }
    go(f, f->first);
    return frames;
}

Flac *flac_open(FILE *file, FlacInfo *info) {
    uint8_t h[42];
    Flac *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    if (!atomic_load(&tables)) {
        make_tables();
        atomic_store(&tables, 1);
    }
    f->file = file;
    uint64_t at = 0;
    for (;;) {  // a tag some programs put in front
        go(f, at);
        for (int i = 0; i < 10; i++) h[i] = byte(f);
        if (f->over || memcmp(h, "ID3", 3)) break;
        at += 10 + ((h[6] & 127u) << 21 | (h[7] & 127u) << 14 | (h[8] & 127u) << 7 | (h[9] & 127u));
    }
    go(f, at);
    for (int i = 0; i < 42; i++) h[i] = byte(f);
    if (f->over || memcmp(h, "fLaC", 4) || (h[4] & 127) || (h[5] << 16 | h[6] << 8 | h[7]) < 34) goto bad;
    uint32_t smallest = h[8] * 256u + h[9];
    f->info.block = h[10] * 256u + h[11];
    f->fixed = smallest;
    f->info.rate = (uint32_t)h[18] << 12 | h[19] << 4 | h[20] >> 4;
    f->info.channels = (h[20] >> 1 & 7) + 1u;
    f->info.bits = ((h[20] & 1u) << 4 | h[21] >> 4) + 1;
    f->info.frames = (uint64_t)(h[21] & 15) << 32 | (uint64_t)h[22] << 24 | h[23] << 16 | h[24] << 8 | h[25];
    if (!f->info.block || !f->info.rate || f->info.bits < 4) goto bad;
    at += 4;
    for (;;) {  // skip the notes and pictures
        go(f, at);
        uint32_t kind = byte(f), size = (uint32_t)bits(f, 24);
        if (f->over) goto bad;
        at += 4 + (uint64_t)size;
        if (kind & 128) break;
    }
    f->first = f->at = at;
#ifdef _WIN32
    _fseeki64(file, 0, SEEK_END);
    f->end = (uint64_t)_ftelli64(file);
#else
    fseeko(file, 0, SEEK_END);
    f->end = (uint64_t)ftello(file);
#endif
    f->buf_at = f->buf_len = f->buf_pos = 0;  // the file moved under the buffer
    if (f->end <= f->first) goto bad;
    go(f, f->first);
    f->pcm = malloc((size_t)f->info.block * f->info.channels * sizeof *f->pcm);
    if (!f->pcm) goto bad;
    if (!f->info.frames) f->info.frames = length(f);
    *info = f->info;
    return f;
bad:
    flac_close(f);
    return NULL;
}

void flac_close(Flac *f) {
    if (!f) return;
    free(f->pcm);
    free(f);
}
