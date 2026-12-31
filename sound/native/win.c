// Windows: decoding with Media Foundation.
#define COBJMACROS
#include "engine.h"
#include "flac.h"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <mftransform.h>
#include <wmcodecdsp.h>
#include <mmreg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AUDIO ((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM)

struct Dec {
    IMFByteStream *bytes;
    IMFSourceReader *reader;
    uint32_t rate, channels, early;
    uint64_t pos;  // of the first frame in `buf`
    float *buf;
    size_t cap, at, have;
    int done;
    uint64_t frames;
    FILE *file;  // for FLAC and MP3
    Flac *flac;
    // MP3 only. Media Foundation guesses where to land in a file of varying bitrate, so we find the frames
    // ourselves and hand them to its decoder one by one.
    IMFTransform *mp3;
    uint64_t scan;             // where the next frame should start
    uint8_t kind[4];           // the first frame's header
    uint32_t *offsets;         // of every frame found so far
    size_t found, room, feed;  // `feed` is the next frame to decode
    int all_found;
    uint8_t win[65536];        // the part of the file last read
    uint64_t win_at;
    size_t win_len;
};

// UTF-8 to the \\?\ form, which has no limit of 260 characters. The caller frees it.
wchar_t *wide_path(const char *path) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *w = n ? malloc((size_t)n * sizeof *w) : NULL;
    if (!w) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, w, n);
    if (!wcsncmp(w, L"\\\\?\\", 4)) return w;
    DWORD m = GetFullPathNameW(w, 0, NULL, NULL);
    wchar_t *full = m ? malloc(((size_t)m + 8) * sizeof *full) : NULL;
    if (full) {
        wcscpy(full, L"\\\\?\\");
        GetFullPathNameW(w, m, full + 4, NULL);
        if (full[4] == L'\\' && full[5] == L'\\') {  // \\server\share
            memmove(full + 8, full + 6, (wcslen(full + 6) + 1) * sizeof *full);
            memcpy(full + 4, L"UNC\\", 4 * sizeof *full);
        }
    }
    free(w);
    return full;
}

void dec_close(Dec *d) {
    if (d->reader) IMFSourceReader_Release(d->reader);
    if (d->bytes) IMFByteStream_Release(d->bytes);
    if (d->mp3) IMFTransform_Release(d->mp3);
    flac_close(d->flac);
    if (d->file) fclose(d->file);
    free(d->offsets);
    free(d->buf);
    free(d);
}

// Reads the kind of sound the reader gives now. It may change along the way.
static int kind(Dec *d, uint32_t *rate, uint32_t *channels) {
    IMFMediaType *t = NULL;
    if (FAILED(IMFSourceReader_GetCurrentMediaType(d->reader, AUDIO, &t))) return 0;
    UINT32 r = 0, c = 0;
    IMFMediaType_GetUINT32(t, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &r);
    IMFMediaType_GetUINT32(t, &MF_MT_AUDIO_NUM_CHANNELS, &c);
    IMFMediaType_Release(t);
    *rate = r;
    *channels = c;
    return r && c;
}

// ------------------------------------------------------------------ MP3

// `n` bytes of the file, or NULL past its end. Valid until the next call.
static const uint8_t *bytes(Dec *d, uint64_t at, size_t n) {
    if (at < d->win_at || at + n > d->win_at + d->win_len) {
        if (_fseeki64(d->file, (int64_t)at, SEEK_SET)) return NULL;
        d->win_at = at;
        d->win_len = fread(d->win, 1, sizeof d->win, d->file);
        if (d->win_len < n) return NULL;
    }
    return d->win + (at - d->win_at);
}

// The length of the Layer III frame that starts with `h`, or 0 when it is none.
static uint32_t mp3_frame(const uint8_t *h, uint32_t *rate) {
    static const uint16_t kbit[2][16] = {{0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160},
                                         {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}};
    static const uint32_t hz[3] = {44100, 48000, 32000};
    int version = h[1] >> 3 & 3, r = h[2] >> 2 & 3;  // 3 is MPEG-1, 2 is MPEG-2, 0 is MPEG-2.5
    if (h[0] != 0xff || (h[1] & 0xe6) != 0xe2 || version == 1 || r == 3) return 0;
    uint32_t k = kbit[version == 3][h[2] >> 4];
    *rate = hz[r] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
    return k ? (version == 3 ? 144000u : 72000u) * k / *rate + (h[2] >> 1 & 1) : 0;
}

// Same version, rate and mono or not: what the decoder was set up for.
static int same_kind(const uint8_t *a, const uint8_t *b) {
    return a[0] == b[0] && (a[1] & 0xfe) == (b[1] & 0xfe) && (a[2] & 0x0c) == (b[2] & 0x0c) && ((a[3] & 0xc0) == 0xc0) == ((b[3] & 0xc0) == 0xc0);
}

// Finds frames until number `k` is known. 0 when the file has fewer.
static int mp3_find(Dec *d, size_t k) {
    uint32_t rate;
    while (d->found <= k && !d->all_found) {
        const uint8_t *h = bytes(d, d->scan, 4);
        uint32_t len = h && same_kind(h, d->kind) ? mp3_frame(h, &rate) : 0;
        for (uint64_t from = d->scan; !len && from + (1 << 20) > d->scan; d->scan++) {
            // Damage or a tag. Go on at the next place where two frames follow each other.
            if (!(h = bytes(d, d->scan, 4))) break;
            uint32_t n = same_kind(h, d->kind) ? mp3_frame(h, &rate) : 0;
            const uint8_t *after = n ? bytes(d, d->scan + n, 4) : NULL;
            if (after && same_kind(after, d->kind)) {
                len = n;
                break;
            }
        }
        if (!len || d->scan > UINT32_MAX || !bytes(d, d->scan + len - 1, 1)) {
            d->all_found = 1;
            break;
        }
        if (d->found == d->room) {
            size_t room = d->room ? d->room * 2 : 4096;
            uint32_t *more = realloc(d->offsets, room * sizeof *more);
            if (!more) {
                d->all_found = 1;
                break;
            }
            d->offsets = more;
            d->room = room;
        }
        d->offsets[d->found++] = (uint32_t)d->scan;
        d->scan += len;
    }
    return d->found > k;
}

static uint32_t mp3_size(const Dec *d) { return (d->kind[1] >> 3 & 3) == 3 ? 1152 : 576; }

// 1 when the file is an MP3 and the decoder is ready.
static int mp3_open(Dec *d) {
    const uint8_t *h;
    uint32_t len = 0, rate = 0;
    // Sound samples can look like an MP3 header by chance, so leave the other formats alone.
    if ((h = bytes(d, 0, 12)) && (!memcmp(h, "RIFF", 4) || !memcmp(h, "RF64", 4) || !memcmp(h + 4, "ftyp", 4))) return 0;
    while ((h = bytes(d, d->scan, 10)) && !memcmp(h, "ID3", 3))
        d->scan += 10 + ((h[6] & 127u) << 21 | (h[7] & 127u) << 14 | (h[8] & 127u) << 7 | (h[9] & 127u)) + (h[5] & 16 ? 10 : 0);
    for (uint64_t from = d->scan; d->scan < from + 65536; d->scan++) {
        if (!(h = bytes(d, d->scan, 4))) return 0;
        if (!(len = mp3_frame(h, &rate))) continue;
        memcpy(d->kind, h, 4);
        if ((h = bytes(d, d->scan + len, 4)) && same_kind(h, d->kind)) break;
        len = 0;
    }
    if (!len) return 0;
    d->rate = rate;
    d->channels = (d->kind[3] & 0xc0) == 0xc0 ? 1 : 2;
    int v1 = mp3_size(d) == 1152;
    uint32_t info = 4 + (v1 ? d->channels == 1 ? 17 : 32 : d->channels == 1 ? 9 : 17);
    h = len > info + 12 ? bytes(d, d->scan, info + 12) : NULL;
    if (h && (!memcmp(h + info, "Xing", 4) || !memcmp(h + info, "Info", 4))) {
        if (h[info + 7] & 1) d->frames = (uint64_t)((uint32_t)h[info + 8] << 24 | h[info + 9] << 16 | h[info + 10] << 8 | h[info + 11]) * mp3_size(d);
        d->scan += len;  // a frame of notes, not of sound
    }
    if (!d->frames) {  // no notes: as if the bitrate never changed
        _fseeki64(d->file, 0, SEEK_END);
        d->frames = ((uint64_t)_ftelli64(d->file) - d->scan) / len * mp3_size(d);
    }

    MPEGLAYER3WAVEFORMAT w = {{WAVE_FORMAT_MPEGLAYER3, (WORD)d->channels, rate, 16000, 1, 0, MPEGLAYER3_WFX_EXTRA_BYTES}, MPEGLAYER3_ID_MPEG, MPEGLAYER3_FLAG_PADDING_OFF, (WORD)len, 1, 0};
    IMFMediaType *t = NULL;
    if (FAILED(CoCreateInstance(&CLSID_CMP3DecMediaObject, NULL, CLSCTX_INPROC_SERVER, &IID_IMFTransform, (void **)&d->mp3))) return 0;
    if (FAILED(MFCreateMediaType(&t))) return 0;
    HRESULT hr = MFInitMediaTypeFromWaveFormatEx(t, &w.wfx, sizeof w);
    if (SUCCEEDED(hr)) hr = IMFTransform_SetInputType(d->mp3, 0, t, 0);
    IMFMediaType_Release(t);
    for (DWORD i = 0; SUCCEEDED(hr); i++) {
        GUID sub = {0};
        if (FAILED(hr = IMFTransform_GetOutputAvailableType(d->mp3, 0, i, &t))) break;
        IMFMediaType_GetGUID(t, &MF_MT_SUBTYPE, &sub);
        int fits = IsEqualGUID(&sub, &MFAudioFormat_Float);
        if (fits) hr = IMFTransform_SetOutputType(d->mp3, 0, t, 0);
        IMFMediaType_Release(t);
        if (fits) break;
    }
    return SUCCEEDED(hr);
}

// Room in `buf` for `n` frames in all.
static int grow(Dec *d, size_t n) {
    if (n <= d->cap) return 1;
    float *more = realloc(d->buf, n * 4 * d->channels);
    if (!more) return 0;
    d->buf = more;
    d->cap = n;
    return 1;
}

static IMFSample *sample_of(DWORD size) {
    IMFSample *s = NULL;
    IMFMediaBuffer *b = NULL;
    if (FAILED(MFCreateSample(&s))) return NULL;
    if (FAILED(MFCreateMemoryBuffer(size, &b)) || FAILED(IMFSample_AddBuffer(s, b))) {
        IMFSample_Release(s);
        s = NULL;
    }
    if (b) IMFMediaBuffer_Release(b);
    return s;
}

// Decodes frames until sound comes out.
static int mp3_next(Dec *d) {
    BYTE *p;
    DWORD len = 0;
    IMFMediaBuffer *b;
    while (!d->have) {
        IMFSample *out = sample_of(1152 * 8 * 4);
        if (!out) return 0;
        MFT_OUTPUT_DATA_BUFFER o = {0, out, 0, NULL};
        DWORD status;
        HRESULT hr = IMFTransform_ProcessOutput(d->mp3, 0, 1, &o, &status);
        if (o.pEvents) IMFCollection_Release(o.pEvents);
        if (SUCCEEDED(hr) && SUCCEEDED(IMFSample_ConvertToContiguousBuffer(out, &b))) {
            if (SUCCEEDED(IMFMediaBuffer_Lock(b, &p, NULL, &len))) {
                size_t n = len / (4 * d->channels);
                if (n && grow(d, n)) memcpy(d->buf, p, n * 4 * d->channels), d->have = n;
                IMFMediaBuffer_Unlock(b);
            }
            IMFMediaBuffer_Release(b);
        }
        IMFSample_Release(out);
        if (SUCCEEDED(hr)) continue;
        if (hr != MF_E_TRANSFORM_NEED_MORE_INPUT || !mp3_find(d, d->feed)) return 0;
        uint32_t rate;
        const uint8_t *h = bytes(d, d->offsets[d->feed++], 4);
        uint32_t size = h ? mp3_frame(h, &rate) : 0;
        if (!size || !(h = bytes(d, d->offsets[d->feed - 1], size))) return 0;
        IMFSample *in = sample_of(size);
        if (!in) return 0;
        if (SUCCEEDED(IMFSample_GetBufferByIndex(in, 0, &b))) {
            if (SUCCEEDED(IMFMediaBuffer_Lock(b, &p, NULL, NULL))) {
                memcpy(p, h, size);
                IMFMediaBuffer_Unlock(b);
                IMFMediaBuffer_SetCurrentLength(b, size);
            }
            IMFMediaBuffer_Release(b);
        }
        IMFTransform_ProcessInput(d->mp3, 0, in, 0);  // a damaged frame is skipped
        IMFSample_Release(in);
    }
    return 1;
}

// ------------------------------------------------------------------ everything else

// Fetches the next piece of sound. 0 at the end.
static int next(Dec *d) {
    d->pos += d->at;
    d->at = d->have = 0;
    if (d->flac) {
        d->have = flac_next(d->flac, d->buf, &d->pos);
        return d->have > 0;
    }
    if (d->mp3) return mp3_next(d);
    while (!d->done) {
        DWORD flags = 0;
        LONGLONG when = 0;
        IMFSample *s = NULL;
        IMFMediaBuffer *b = NULL;
        BYTE *data;
        DWORD len;
        if (FAILED(IMFSourceReader_ReadSample(d->reader, AUDIO, 0, NULL, &flags, &when, &s))) flags = MF_SOURCE_READERF_ENDOFSTREAM;
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) d->done = 1;
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
            uint32_t r, c;
            if (!kind(d, &r, &c) || r != d->rate || c != d->channels) d->done = 1;
        }
        if (s && !d->done && SUCCEEDED(IMFSample_ConvertToContiguousBuffer(s, &b))) {
            if (SUCCEEDED(IMFMediaBuffer_Lock(b, &data, NULL, &len))) {
                size_t n = len / (4 * d->channels);
                if (!grow(d, n)) n = 0;
                if (n) memcpy(d->buf, data, n * 4 * d->channels);
                d->have = n;
                d->pos = when > 0 ? (uint64_t)((double)when * d->rate / 1e7 + 0.5) : 0;
                IMFMediaBuffer_Unlock(b);
            }
            IMFMediaBuffer_Release(b);
        }
        if (s) IMFSample_Release(s);
        if (d->have) return 1;
    }
    return 0;
}

Dec *dec_open(const char *path, int all, DecInfo *info) {
    (void)all;
    static int started;
    if (!started) {
        CO_MTA_USAGE_COOKIE cookie;  // Blood may call from any of its threads
        if (FAILED(CoIncrementMTAUsage(&cookie)) || FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) return NULL;
        started = 1;
    }
    Dec *d = calloc(1, sizeof *d);
    wchar_t *w = wide_path(path);
    IMFMediaType *t = NULL;
    GUID sub = {0};
    if (!d || !w) goto bad;
    if (!(d->file = _wfopen(w, L"rb"))) goto bad;
    FlacInfo fi;
    if ((d->flac = flac_open(d->file, &fi))) {
        d->rate = fi.rate;
        d->channels = fi.channels;
        d->frames = fi.frames;
        if (!grow(d, fi.block)) goto bad;
    }
    if (d->flac || mp3_open(d)) {
        if (!next(d)) goto bad;
        *info = (DecInfo){d->rate, d->channels, d->frames, 0, d->mp3 ? 528 : 0};
        free(w);
        return d;
    }
    if (d->mp3) goto bad;
    if (FAILED(MFCreateFile(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE, w, &d->bytes))) goto bad;
    if (FAILED(MFCreateSourceReaderFromByteStream(d->bytes, NULL, &d->reader))) goto bad;
    IMFSourceReader_SetStreamSelection(d->reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (FAILED(IMFSourceReader_SetStreamSelection(d->reader, AUDIO, TRUE))) goto bad;
    if (FAILED(IMFSourceReader_GetNativeMediaType(d->reader, AUDIO, 0, &t))) goto bad;
    IMFMediaType_GetGUID(t, &MF_MT_SUBTYPE, &sub);
    IMFMediaType_Release(t);
    d->early = IsEqualGUID(&sub, &MFAudioFormat_AAC) ? 4 * 1024 : 0;
    if (FAILED(MFCreateMediaType(&t))) goto bad;
    IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFAudioFormat_Float);
    HRESULT hr = IMFSourceReader_SetCurrentMediaType(d->reader, AUDIO, NULL, t);
    IMFMediaType_Release(t);
    if (FAILED(hr) || !kind(d, &d->rate, &d->channels) || d->channels > 8) goto bad;
    PROPVARIANT v;
    PropVariantInit(&v);
    if (SUCCEEDED(IMFSourceReader_GetPresentationAttribute(d->reader, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &v)))
        d->frames = (uint64_t)((double)v.uhVal.QuadPart * d->rate / 1e7 + 0.5);
    if (!next(d)) goto bad;
    *info = (DecInfo){d->rate, d->channels, d->frames, 0, 0};
    free(w);
    return d;
bad:
    free(w);
    if (d) dec_close(d);
    return NULL;
}

size_t dec_read(Dec *d, float *dst, size_t frames) {
    if (!d->have && !next(d)) return 0;
    size_t n = d->have < frames ? d->have : frames;
    memcpy(dst, d->buf + d->at * d->channels, n * d->channels * 4);
    d->at += n;
    d->have -= n;
    return n;
}

int dec_seek(Dec *d, uint64_t frame) {
    for (uint64_t early = d->early;; early = early * 4 + d->rate / 10 + 1) {
        uint64_t from = frame > early ? frame - early : 0;
        d->done = 0;
        d->at = d->have = 0;
        if (d->flac) {
            flac_seek(d->flac, frame);
        } else if (d->mp3) {
            size_t k = (size_t)(frame / mp3_size(d));
            k = k > 12 ? k - 12 : 0;  // the bit reservoir reaches that far back
            IMFTransform_ProcessMessage(d->mp3, MFT_MESSAGE_COMMAND_FLUSH, 0);
            mp3_find(d, k);
            d->feed = k;
            d->pos = (uint64_t)k * mp3_size(d);
        } else {
            PROPVARIANT v = {.vt = VT_I8};
            v.hVal.QuadPart = (LONGLONG)((double)from * 1e7 / d->rate);
            if (FAILED(IMFSourceReader_SetCurrentPosition(d->reader, &GUID_NULL, &v))) {
                d->done = 1;
                return frame >= d->frames;  // nothing to read past the end
            }
        }
        if (!next(d)) return 1;
        if (d->pos <= frame) break;
        if (d->flac || !from) return 1;  // that part is missing: go on with what comes after it
        // Some files land late; try from further back.
    }
    while (d->pos + d->have <= frame) {
        d->at = d->have;
        if (!next(d)) return 1;  // at or past the end: reads give nothing
    }
    if (d->pos > frame) return 1;  // missing, too
    d->at = frame - d->pos;
    d->have -= d->at;
    return 1;
}
