// Linux: decoding with FFmpeg, output through PipeWire.
#include "engine.h"
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

struct Dec {
    char *path;
    AVFormatContext *fmt;
    AVCodecContext *dec;
    AVPacket *pkt;
    AVFrame *frm;
    int stream;
    uint32_t rate, channels;
    int64_t first_ts;
    // The converter, and the kind of frame it was set up for. Any frame may differ from the one before.
    SwrContext *swr;
    int in_format, in_rate;
    AVChannelLayout in_layout;
    float *buf;  // one decoded frame, as much of it as is not yet asked for
    size_t cap, at, have;
};

static void shut(Dec *d) {
    swr_free(&d->swr);
    av_channel_layout_uninit(&d->in_layout);
    av_packet_free(&d->pkt);
    av_frame_free(&d->frm);
    avcodec_free_context(&d->dec);
    avformat_close_input(&d->fmt);
    d->have = 0;
}

void dec_close(Dec *d) {
    shut(d);
    free(d->buf);
    free(d->path);
    free(d);
}

// Turns the decoder's frame into floats, `channels` wide at `rate`, in `buf`.
static int convert(Dec *d) {
    AVFrame *f = d->frm;
    if (!d->swr || f->format != d->in_format || f->sample_rate != d->in_rate || av_channel_layout_compare(&f->ch_layout, &d->in_layout)) {
        static const uint64_t order[] = {[1] = AV_CH_LAYOUT_MONO, [2] = AV_CH_LAYOUT_STEREO, [3] = AV_CH_LAYOUT_SURROUND, [4] = AV_CH_LAYOUT_QUAD,
            [5] = AV_CH_LAYOUT_5POINT0_BACK, [6] = AV_CH_LAYOUT_5POINT1_BACK, [7] = AV_CH_LAYOUT_6POINT1, [8] = AV_CH_LAYOUT_7POINT1};
        AVChannelLayout in = {0}, out = {0};
        swr_free(&d->swr);
        av_channel_layout_uninit(&d->in_layout);
        if (av_channel_layout_copy(&d->in_layout, &f->ch_layout) < 0) return 0;
        d->in_format = f->format;
        d->in_rate = f->sample_rate;
        int n = f->ch_layout.nb_channels;
        av_channel_layout_from_mask(&out, order[d->channels]);
        if (f->ch_layout.order != AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_copy(&in, &f->ch_layout);
        else if (n <= 8) av_channel_layout_from_mask(&in, order[n]);
        int ok = swr_alloc_set_opts2(&d->swr, &out, AV_SAMPLE_FMT_FLT, (int)d->rate, &in, f->format, f->sample_rate, 0, NULL) >= 0 && swr_init(d->swr) >= 0;
        av_channel_layout_uninit(&in);
        if (!ok) {
            swr_free(&d->swr);
            return 0;
        }
    }
    int room = swr_get_out_samples(d->swr, f->nb_samples);
    if (room <= 0) return 0;
    if ((size_t)room > d->cap) {
        float *b = realloc(d->buf, (size_t)room * d->channels * sizeof *b);
        if (!b) return 0;
        d->buf = b;
        d->cap = (size_t)room;
    }
    int n = swr_convert(d->swr, (uint8_t *[]){(uint8_t *)d->buf}, room, (const uint8_t **)f->extended_data, f->nb_samples);
    d->at = 0;
    d->have = n > 0 ? (size_t)n : 0;
    return n > 0;
}

// Decodes until one frame gives sound. 0 at the end.
static int next(Dec *d) {
    if (!d->dec) return 0;  // the file could not be opened again
    for (;;) {
        int r = avcodec_receive_frame(d->dec, d->frm);
        if (r == 0) {
            if (!d->rate) {
                d->rate = (uint32_t)d->frm->sample_rate;
                d->channels = (uint32_t)(d->frm->ch_layout.nb_channels < 8 ? d->frm->ch_layout.nb_channels : 8);
                if (!d->rate || !d->channels) return 0;
            }
            if (convert(d)) return 1;
        } else if (r == AVERROR_EOF) {
            return 0;
        } else {
            r = av_read_frame(d->fmt, d->pkt);
            if (r < 0) {
                avcodec_send_packet(d->dec, NULL);
                continue;
            }
            if (d->pkt->stream_index == d->stream) avcodec_send_packet(d->dec, d->pkt);  // a damaged packet is skipped
            av_packet_unref(d->pkt);
        }
    }
}

static int start(Dec *d) {
    AVDictionary *o = NULL;
    av_dict_set(&o, "ignore_editlist", "1", 0);  // source.c cuts the padding, on every system alike
    int r = avformat_open_input(&d->fmt, d->path, NULL, &o);
    av_dict_free(&o);
    if (r < 0 || avformat_find_stream_info(d->fmt, NULL) < 0) return 0;
    const AVCodec *c = NULL;
    d->stream = av_find_best_stream(d->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &c, 0);
    if (d->stream < 0 || !c) return 0;
    for (unsigned i = 0; i < d->fmt->nb_streams; i++) if ((int)i != d->stream) d->fmt->streams[i]->discard = AVDISCARD_ALL;
    d->dec = avcodec_alloc_context3(c);
    d->pkt = av_packet_alloc();
    d->frm = av_frame_alloc();
    if (!d->dec || !d->pkt || !d->frm || avcodec_parameters_to_context(d->dec, d->fmt->streams[d->stream]->codecpar) < 0) return 0;
    d->dec->pkt_timebase = d->fmt->streams[d->stream]->time_base;
    d->dec->flags2 |= AV_CODEC_FLAG2_SKIP_MANUAL;
    if (avcodec_open2(d->dec, c, NULL) < 0 || !next(d)) return 0;
    d->first_ts = d->frm->best_effort_timestamp;
    return 1;
}

const char *dec_lacks(void) { return NULL; }

Dec *dec_open(const char *path, int all, DecInfo *info) {
    (void)all;  // FFmpeg is always asked for everything
    av_log_set_level(AV_LOG_QUIET);
    Dec *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->path = malloc(strlen(path) + 6);
    if (d->path) strcat(strcpy(d->path, "file:"), path);  // a name such as "a:b.mp3" is not an address
    if (!d->path || !start(d)) {
        dec_close(d);
        return NULL;
    }
    AVStream *st = d->fmt->streams[d->stream];
    int64_t frames = st->duration > 0 ? av_rescale_q(st->duration, st->time_base, (AVRational){1, (int)d->rate}) : 0;
    *info = (DecInfo){d->rate, d->channels, (uint64_t)frames, 0};
    return d;
}

size_t dec_read(Dec *d, float *dst, size_t frames) {
    if (!d->have && !next(d)) return 0;
    size_t n = d->have < frames ? d->have : frames;
    memcpy(dst, d->buf + d->at * d->channels, n * d->channels * sizeof *dst);
    d->at += n;
    d->have -= n;
    return n;
}

int dec_seek(Dec *d, uint64_t frame) {
    if (!d->dec) return 0;
    AVRational tb = d->fmt->streams[d->stream]->time_base, frames = {1, (int)d->rate};
    // MP3 and AAC frames lean on the ones before, so start early and throw that part away.
    enum AVCodecID id = d->dec->codec_id;
    uint64_t early = id == AV_CODEC_ID_MP3 ? 12 * 1152 : id == AV_CODEC_ID_AAC ? 4 * 1024 : 0;
    int64_t to = d->first_ts + av_rescale_q((int64_t)(frame > early ? frame - early : 0), frames, tb);
    uint64_t at = UINT64_MAX;
    d->have = 0;
    if (av_seek_frame(d->fmt, d->stream, to, AVSEEK_FLAG_BACKWARD) >= 0) {
        avcodec_flush_buffers(d->dec);
        swr_free(&d->swr);
        if (next(d) && d->frm->best_effort_timestamp != AV_NOPTS_VALUE)
            at = (uint64_t)av_rescale_q(d->frm->best_effort_timestamp - d->first_ts, tb, frames);
    }
    if (at > frame) {  // lost: walk there from the start
        shut(d);
        if (!start(d)) {
            shut(d);
            return 0;
        }
        at = 0;
    }
    while (at + d->have <= frame) {
        at += d->have;
        d->have = 0;
        if (!next(d)) return 1;  // at or past the end: reads give nothing
    }
    d->at += frame - at;
    d->have -= frame - at;
    return 1;
}

// ------------------------------------------------------------------ output

#define PW_RATE 48000u  // PipeWire converts to what the device wants, and moves us to another device by itself

static struct pw_thread_loop *loop;
static struct pw_stream *stream;
static _Atomic int broken;
static int closing;

static void process(void *u) {
    (void)u;
    struct pw_buffer *b = pw_stream_dequeue_buffer(stream);
    if (!b) return;
    struct spa_data *d = &b->buffer->datas[0];
    uint32_t n = d->data ? d->maxsize / 8 : 0;
    if (b->requested && b->requested < n) n = (uint32_t)b->requested;
    struct pw_time t = {0};
    pw_stream_get_time_n(stream, &t, sizeof t);
    // This block comes after everything already queued, and then there is the way to the device.
    double ahead = t.rate.denom ? (double)t.delay * t.rate.num / t.rate.denom : 0;
    ahead += (double)(t.queued / 8 + t.buffered) / PW_RATE;
    if (n) render(d->data, n, (t.now > 0 ? (uint64_t)t.now : now_ns()) + (uint64_t)(ahead > 0 ? ahead * 1e9 : 0));
    d->chunk->offset = 0;
    d->chunk->stride = 8;
    d->chunk->size = n * 8;
    pw_stream_queue_buffer(stream, b);
}

static void state_changed(void *u, enum pw_stream_state old, enum pw_stream_state now, const char *error) {
    (void)u, (void)old, (void)error;
    if (!closing && (now == PW_STREAM_STATE_ERROR || now == PW_STREAM_STATE_UNCONNECTED)) {
        atomic_store(&broken, 1);
        out_changed();
    }
    pw_thread_loop_signal(loop, false);
}

uint32_t sys_open(void) {
    static const struct pw_stream_events events = {PW_VERSION_STREAM_EVENTS, .state_changed = state_changed, .process = process};
    pw_init(NULL, NULL);
    atomic_store(&broken, 0);
    loop = pw_thread_loop_new("earshine-sound", NULL);
    if (!loop) return 0;
    stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), "Earshine",
        pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback", PW_KEY_MEDIA_ROLE, "Music",
            PW_KEY_APP_NAME, "Earshine", PW_KEY_NODE_LATENCY, "512/48000", NULL), &events, NULL);
    return stream ? PW_RATE : 0;
}

int sys_start(void) {
    uint8_t room[1024];
    struct spa_pod_builder pb = SPA_POD_BUILDER_INIT(room, sizeof room);
    const struct spa_pod *p = spa_format_audio_raw_build(&pb, SPA_PARAM_EnumFormat,
        &SPA_AUDIO_INFO_RAW_INIT(.format = SPA_AUDIO_FORMAT_F32, .channels = 2, .rate = PW_RATE, .position = {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR}));
    enum pw_stream_flags flags = PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS;
    if (pw_stream_connect(stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, flags, &p, 1) < 0 || pw_thread_loop_start(loop) < 0) return 0;
    // Whether there is a device shows only later.
    pw_thread_loop_lock(loop);
    enum pw_stream_state now;
    for (int i = 0; i < 2 && (now = pw_stream_get_state(stream, NULL)) == PW_STREAM_STATE_CONNECTING; i++) pw_thread_loop_timed_wait(loop, 1);
    now = pw_stream_get_state(stream, NULL);
    pw_thread_loop_unlock(loop);
    return now == PW_STREAM_STATE_PAUSED || now == PW_STREAM_STATE_STREAMING;
}

void sys_close(void) {
    if (!loop) return;
    closing = 1;
    pw_thread_loop_stop(loop);
    if (stream) pw_stream_destroy(stream);
    pw_thread_loop_destroy(loop);
    stream = NULL;
    loop = NULL;
    closing = 0;
}

int sys_same(void) { return loop && !atomic_load(&broken); }

// ------------------------------------------------------------------ what it costs

uint64_t es_use_memory(void) {  // our own pages, without those shared with other programs
    FILE *f = fopen("/proc/self/smaps_rollup", "r");
    char line[256];
    unsigned long long kb, sum = 0;
    while (f && fgets(line, sizeof line, f)) if (sscanf(line, "Private_%*[^:]: %llu", &kb) == 1) sum += kb;
    if (f) fclose(f);
    return sum * 1024;
}

uint64_t es_use_age(void) {
    FILE *f = fopen("/proc/self/stat", "r");
    char line[1024];
    unsigned long long began = 0;  // in ticks since the machine started
    // The program's name comes second, in brackets, and may hold anything. The start time is field 22.
    char *p = f && fgets(line, sizeof line, f) ? strrchr(line, ')') : NULL;
    if (p) sscanf(p + 2, "%*c %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %llu", &began);
    if (f) fclose(f);
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME, &t);
    return !began ? 0 : (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec - began * (1000000000u / (uint64_t)sysconf(_SC_CLK_TCK));
}
