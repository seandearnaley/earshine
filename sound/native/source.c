// What all systems share about files: handles, reasons, folding to stereo, and the silence that MP3 and AAC
// encoders add at both ends, which must go for tracks to join without a gap.
#include "engine.h"
#include "flac.h"
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
wchar_t *wide_path(const char *path);  // win.c
#else
#include <sys/stat.h>
#endif

#define SLOTS 32
#define CHUNK 1024

typedef struct {
    Dec *dec;
    uint32_t channels;
    uint64_t start, len, at;  // the song within what the decoder gives
} Slot;

// Several threads may read, each its own files. A slot belongs to the thread that took it, until it gives it back.
static Slot slots[SLOTS];
static _Atomic int taken[SLOTS];
static _Thread_local const char *why = "";  // of this thread's last open

static Slot *slot(uint64_t src) { return src >= 1 && src <= SLOTS && slots[src - 1].dec ? &slots[src - 1] : NULL; }

// ------------------------------------------------------------------ encoder padding

typedef struct {
    uint64_t start, len;  // in units of `rate`, or of the decoder's rate when that is 0
    uint32_t rate;
} Pad;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint64_t be64(const uint8_t *p) { return (uint64_t)be32(p) << 32 | be32(p + 4); }

// LAME and its kin write the padding into a first, silent frame.
static int mp3_pad(FILE *f, Pad *pad) {
    uint8_t h[10], b[4096];
    long at = 0;
    while (fseek(f, at, SEEK_SET) == 0 && fread(h, 1, 10, f) == 10 && !memcmp(h, "ID3", 3))
        at += 10 + ((long)(h[6] & 127) << 21 | (long)(h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127)) + (h[5] & 16 ? 10 : 0);
    if (fseek(f, at, SEEK_SET)) return 0;
    size_t n = fread(b, 1, sizeof b, f), i = 0;
    while (i + 4 <= n && !(b[i] == 0xff && (b[i + 1] & 0xe6) == 0xe2 && (b[i + 1] & 0x18) != 8 && (b[i + 2] & 0xf0) != 0xf0)) i++;
    if (i + 4 > n) return 0;
    int v1 = (b[i + 1] & 0x18) == 0x18, mono = (b[i + 3] & 0xc0) == 0xc0;
    size_t x = i + 4 + (v1 ? mono ? 17 : 32 : mono ? 9 : 17);
    if (x + 8 > n || (memcmp(b + x, "Xing", 4) && memcmp(b + x, "Info", 4))) return 0;
    uint32_t flags = be32(b + x + 4);
    if (!(flags & 1)) return 0;
    size_t lame = x + 8 + 4 + (flags & 2 ? 4 : 0) + (flags & 4 ? 100 : 0) + (flags & 8 ? 4 : 0);
    if (lame + 24 > n) return 0;
    uint64_t total = (uint64_t)be32(b + x + 8) * (v1 ? 1152 : 576);
    uint32_t before = (uint32_t)b[lame + 21] << 4 | b[lame + 22] >> 4, after = (uint32_t)(b[lame + 22] & 15) << 8 | b[lame + 23];
    if (!before || total <= before + after) return 0;
    *pad = (Pad){before + 529, total - before - after, 0};  // every MP3 decoder is itself 529 frames late
    return 1;
}

typedef struct { const uint8_t *p, *end; } Box;

// The first box named `name` directly inside `in`, without its header.
static Box find_box(Box in, const char *name) {
    while (in.end - in.p >= 8) {
        uint64_t size = be32(in.p), head = 8;
        if (size == 1 && in.end - in.p >= 16) size = be64(in.p + 8), head = 16;
        if (size == 0) size = (uint64_t)(in.end - in.p);
        if (size < head || size > (uint64_t)(in.end - in.p)) break;
        if (!memcmp(in.p + 4, name, 4)) return (Box){in.p + head, in.p + size};
        in.p += size;
    }
    return (Box){NULL, NULL};
}
static size_t size_of(Box b) { return (size_t)(b.end - b.p); }

// Durations stand in a version 0 (32-bit) or version 1 (64-bit) header.
static int read_times(Box b, uint32_t *scale, uint64_t *length) {
    if (!b.p || size_of(b) < 20 || (b.p[0] == 1 && size_of(b) < 32)) return 0;
    int long_form = b.p[0] == 1;
    *scale = be32(b.p + (long_form ? 20 : 12));
    *length = long_form ? be64(b.p + 24) : be32(b.p + 16);
    return *scale != 0;
}

static int m4a_pad_in(Box moov, Pad *pad) {
    uint32_t movie_scale, scale;
    uint64_t unused, length;
    if (!read_times(find_box(moov, "mvhd"), &movie_scale, &unused)) return 0;
    Box trak = {NULL, moov.end}, mdia = {NULL, NULL}, rest = moov;
    for (;;) {
        trak = find_box(rest, "trak");
        if (!trak.p) return 0;
        mdia = find_box(trak, "mdia");
        Box hdlr = mdia.p ? find_box(mdia, "hdlr") : mdia;
        if (hdlr.p && size_of(hdlr) >= 12 && !memcmp(hdlr.p + 8, "soun", 4)) break;
        rest.p = trak.end;
    }
    if (!read_times(find_box(mdia, "mdhd"), &scale, &length)) return 0;

    // iTunes and Apple's tools: " 00000000 00000840 0000007C 00000000000204CC ..." is before, after, length.
    for (const uint8_t *p = moov.p; p + 8 <= moov.end; p++) {
        if (memcmp(p, "iTunSMPB", 8)) continue;
        char text[64] = "";
        for (p += 8; p + 12 <= moov.end && memcmp(p, "data", 4); p++) {}
        if (p + 12 > moov.end) break;
        p += 12;
        size_t n = (size_t)(moov.end - p) < sizeof text - 1 ? (size_t)(moov.end - p) : sizeof text - 1;
        memcpy(text, p, n);
        unsigned zero, before, after;
        unsigned long long len;
        if (sscanf(text, " %x %x %x %llx", &zero, &before, &after, &len) == 4 && len && len <= length && before <= length - len) {
            *pad = (Pad){before, len, scale};
            return 1;
        }
        break;
    }

    // Everyone else: an edit list says where the song starts. Its length is rounded to the movie's own, coarser
    // clock, so the track's exact length counts unless the list clearly ends sooner.
    Box edts = find_box(trak, "edts"), elst = edts.p ? find_box(edts, "elst") : edts;
    if (!elst.p || size_of(elst) < 8) return 0;
    int long_form = elst.p[0] == 1;
    size_t entry = long_form ? 20 : 12;
    uint32_t count = be32(elst.p + 4);
    const uint8_t *e = elst.p + 8;
    for (; count && (size_t)(elst.end - e) >= entry; count--, e += entry) {
        uint64_t lasts = long_form ? be64(e) : be32(e);
        int64_t from = long_form ? (int64_t)be64(e + 8) : (int32_t)be32(e + 4);
        if (from < 0) continue;  // a pause before the song
        if ((uint64_t)from >= length) return 0;
        uint64_t left = length - (uint64_t)from, says = (uint64_t)((double)lasts * scale / movie_scale + 0.5);
        if (says && says + scale / movie_scale + 1 < left) left = says;
        *pad = (Pad){(uint64_t)from, left, scale};
        return 1;
    }
    return 0;
}

static int m4a_pad(FILE *f, Pad *pad) {
    uint8_t h[16];
    int64_t at = 0;
    for (int guard = 0; guard < 1000; guard++) {
#ifdef _WIN32
        if (_fseeki64(f, at, SEEK_SET)) return 0;
#else
        if (fseeko(f, (off_t)at, SEEK_SET)) return 0;
#endif
        if (fread(h, 1, 8, f) != 8) return 0;
        uint64_t size = be32(h), head = 8;
        if (size == 1) {
            if (fread(h + 8, 1, 8, f) != 8) return 0;
            size = be64(h + 8), head = 16;
        }
        if (size < head || size > INT64_MAX / 2) return 0;
        if (!memcmp(h + 4, "moov", 4)) {
            if (size > 256u << 20) return 0;
            uint8_t *moov = malloc(size - head);
            int ok = moov && fread(moov, 1, size - head, f) == size - head && m4a_pad_in((Box){moov, moov + size - head}, pad);
            free(moov);
            return ok;
        }
        at += (int64_t)size;
    }
    return 0;
}

// ------------------------------------------------------------------ opening

// NULL, or why the file cannot even be opened.
static const char *look(const char *path, FILE **f) {
    static const char *gone = "The file is not there any more.", *folder = "This is a folder, not a file.",
                      *locked = "Earshine is not allowed to open this file.";
#ifdef _WIN32
    wchar_t *w = wide_path(path);
    if (!w) return gone;
    DWORD a = GetFileAttributesW(w);
    int denied = a == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_ACCESS_DENIED;
    *f = a == INVALID_FILE_ATTRIBUTES || a & FILE_ATTRIBUTE_DIRECTORY ? NULL : _wfopen(w, L"rb");
    free(w);
    if (denied) return locked;
    if (a == INVALID_FILE_ATTRIBUTES) return gone;
    if (a & FILE_ATTRIBUTE_DIRECTORY) return folder;
#else
    struct stat st;
    if (stat(path, &st)) return errno == EACCES || errno == EPERM ? locked : gone;
    if (S_ISDIR(st.st_mode)) return folder;
    if (!S_ISREG(st.st_mode)) return "This is not a sound file Earshine can read.";
    *f = fopen(path, "rb");
#endif
    return *f ? NULL : locked;
}

// How long a FLAC is that does not say it, or 0.
static uint64_t flac_frames(const char *path, uint32_t rate) {
    FILE *f = NULL;
    FlacInfo info = {0};
    if (look(path, &f)) return 0;
    Flac *flac = flac_open(f, &info);
    flac_close(flac);
    fclose(f);
    return flac && info.rate == rate ? info.frames : 0;
}

_Atomic uint32_t bare;
void es_src_bare(uint32_t on) { atomic_store(&bare, on); }

uint64_t es_src_open(const uint8_t *path, size_t len, uint32_t *rate, uint64_t *frames) {
    char *p = malloc(len + 1);
    uint64_t id = p ? 0 : SLOTS;
    while (id < SLOTS && atomic_exchange(&taken[id], 1)) id++;
    if (id == SLOTS) {
        free(p);
        why = "Too many files are open.";
        return 0;
    }
    memcpy(p, path, len);
    p[len] = 0;
    FILE *f = NULL;
    Dec *dec = NULL;
    DecInfo info = {0};
    Pad pad = {0};
    int padded = 0;
    uint8_t h[12] = {0};
    why = memchr(path, 0, len) ? "The file is not there any more." : look(p, &f);
    if (!why) {
        size_t n = fread(h, 1, sizeof h, f);
        if (n == 0) why = "The file is empty.";
        else padded = !memcmp(h + 4, "ftyp", 4) ? m4a_pad(f, &pad) : mp3_pad(f, &pad);
    }
    if (f) fclose(f);
    if (!why) {
        dec = dec_open(p, padded, &info);
        if (!dec || info.rate < 1000 || info.rate > 1000000 || !info.channels || info.channels > 8) {
            if (dec) dec_close(dec);
            dec = NULL;
            why = dec_lacks();
            if (!why) why = "This is not a sound file Earshine can read.";
        } else if (!info.frames) info.frames = flac_frames(p, info.rate);
    }
    free(p);
    if (!dec) {
        atomic_store(&taken[id], 0);
        return 0;
    }
    why = "";
    Slot *s = &slots[id];
    *s = (Slot){.dec = dec, .channels = info.channels, .len = UINT64_MAX};
    *rate = info.rate;
    *frames = info.frames;
    if (padded && !info.trimmed) {
        double scale = pad.rate ? (double)info.rate / pad.rate : 1;
        s->start = (uint64_t)((double)pad.start * scale + 0.5);
        s->start -= info.dropped < s->start ? info.dropped : s->start;
        *frames = s->len = (uint64_t)((double)pad.len * scale + 0.5);
        if (!dec_seek(dec, s->start)) {
            s->start = 0;
            s->len = UINT64_MAX;
            *frames = info.frames;
            if (!dec_seek(dec, 0)) {
                es_src_close(id + 1);
                why = "This is not a sound file Earshine can read.";
                return 0;
            }
        }
    }
    return id + 1;
}

uint64_t es_src_error(uint8_t *text, size_t cap) {
    size_t n = strlen(why) < cap ? strlen(why) : cap;
    memcpy(text, why, n);
    return n;
}

void es_src_close(uint64_t src) {
    Slot *s = slot(src);
    if (!s) return;
    dec_close(s->dec);
    s->dec = NULL;
    atomic_store(&taken[src - 1], 0);
}

// ------------------------------------------------------------------ reading

static void fold(const float *in, uint32_t ch, float *out, size_t frames) {
    // How much of L R C LFE BL BR SL SR goes to the left and to the right, scaled so that it cannot clip.
    static const float half = 0.70710678f;
    float l[8] = {1, 0, half, 0, half, 0, half, 0}, r[8] = {0, 1, half, 0, 0, half, 0, half};
    if (ch == 4) l[2] = half, r[2] = 0, l[3] = 0, r[3] = half;             // L R BL BR
    if (ch == 5) l[3] = half, r[3] = 0, l[4] = 0, r[4] = half;             // L R C BL BR
    if (ch == 7) l[4] = r[4] = half, l[5] = half, r[5] = 0, l[6] = 0, r[6] = half;  // L R C LFE BC SL SR
    float sum = 0;
    for (uint32_t c = 0; c < ch; c++) sum += l[c];
    for (size_t i = 0; i < frames; i++) {
        float a = 0, b = 0;
        for (uint32_t c = 0; c < ch; c++) a += in[i * ch + c] * l[c], b += in[i * ch + c] * r[c];
        out[i * 2] = a / sum;
        out[i * 2 + 1] = b / sum;
    }
}

uint64_t es_src_read(uint64_t src, float *stereo, size_t floats) {
    static _Thread_local float in[CHUNK * 8];
    Slot *s = slot(src);
    uint64_t want = floats / 2, got = 0;
    if (!s) return 0;
    if (want > s->len - s->at) want = s->len - s->at;
    while (got < want) {
        size_t n = want - got < CHUNK ? (size_t)(want - got) : CHUNK;
        float *out = stereo + got * 2;
        n = dec_read(s->dec, s->channels == 2 ? out : in, n);
        if (n == 0) break;
        if (s->channels == 1) for (size_t i = 0; i < n; i++) out[i * 2] = out[i * 2 + 1] = in[i];
        else if (s->channels > 2) fold(in, s->channels, out, n);
        got += n;
    }
    s->at += got;
    return got;
}

uint32_t es_src_seek(uint64_t src, uint64_t frame) {
    Slot *s = slot(src);
    if (!s) return 0;
    if (frame > s->len) frame = s->len;
    if (!dec_seek(s->dec, s->start + frame)) return 0;
    s->at = frame;
    return 1;
}
