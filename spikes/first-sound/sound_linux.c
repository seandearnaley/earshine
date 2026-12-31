// THROWAWAY SPIKE. Linux sound: PipeWire out, FFmpeg's libraries to decode.
#include "port.h"
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#define RATE 48000

// Blood 0.0.28 asks for FIFO frames, and with Mesa on GNOME's compositor the window then freezes
// within a second (Blood's own ui.smoke does too). Mailbox does not. Blood still waits for each refresh.
__attribute__((constructor)) static void avoid_fifo_freeze(void) { setenv("MESA_VK_WSI_PRESENT_MODE", "mailbox", 0); }

uint64_t now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
void nap_ms(uint32_t ms) { usleep(ms * 1000); }

typedef struct {
    AVFormatContext *fmt;
    AVCodecContext *dec;
    SwrContext *swr;
    AVPacket *pkt;
    AVFrame *frm;
    int stream, flushed;
    int format, rate; // what the converter was set up for
    AVChannelLayout layout;
} Song;

void song_close(void *p) {
    Song *s = p;
    if (!s) return;
    swr_free(&s->swr);
    av_channel_layout_uninit(&s->layout);
    av_packet_free(&s->pkt);
    av_frame_free(&s->frm);
    avcodec_free_context(&s->dec);
    avformat_close_input(&s->fmt);
    free(s);
}
void *song_open(const char *path, uint32_t rate, uint64_t *frames) {
    av_log_set_level(AV_LOG_FATAL);
    Song *s = calloc(1, sizeof *s);
    const AVCodec *c = NULL;
    if (avformat_open_input(&s->fmt, path, NULL, NULL) < 0 || avformat_find_stream_info(s->fmt, NULL) < 0) goto bad;
    s->stream = av_find_best_stream(s->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &c, 0);
    if (s->stream < 0) goto bad;
    s->dec = avcodec_alloc_context3(c);
    avcodec_parameters_to_context(s->dec, s->fmt->streams[s->stream]->codecpar);
    s->dec->pkt_timebase = s->fmt->streams[s->stream]->time_base; // lets the decoder trim encoder padding
    if (avcodec_open2(s->dec, c, NULL) < 0) goto bad;
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    if (swr_alloc_set_opts2(&s->swr, &stereo, AV_SAMPLE_FMT_FLT, (int)rate, &s->dec->ch_layout, s->dec->sample_fmt, s->dec->sample_rate, 0, NULL) < 0 || swr_init(s->swr) < 0) goto bad;
    s->format = s->dec->sample_fmt;
    s->rate = s->dec->sample_rate;
    if (av_channel_layout_copy(&s->layout, &s->dec->ch_layout) < 0) goto bad;
    s->pkt = av_packet_alloc();
    s->frm = av_frame_alloc();
    *frames = s->fmt->duration > 0 ? (uint64_t)((double)s->fmt->duration / AV_TIME_BASE * rate) : 0;
    return s;
bad:
    song_close(s);
    return NULL;
}
uint64_t song_read(void *p, float *dst, uint32_t want) {
    Song *s = p;
    uint32_t got = 0;
    while (got < want) {
        uint8_t *o = (uint8_t *)(dst + got * 2);
        int n = swr_convert(s->swr, &o, (int)(want - got), NULL, 0); // what is already waiting
        if (n < 0) break;
        got += (uint32_t)n;
        if (got == want || s->flushed) break;
        int r = avcodec_receive_frame(s->dec, s->frm);
        if (r == 0) {
            // The converter reads as many channels and bytes as it was set up for, so any other frame is skipped.
            if (s->frm->format != s->format || s->frm->sample_rate != s->rate || av_channel_layout_compare(&s->frm->ch_layout, &s->layout)) continue;
            o = (uint8_t *)(dst + got * 2);
            n = swr_convert(s->swr, &o, (int)(want - got), (const uint8_t **)s->frm->extended_data, s->frm->nb_samples);
            if (n > 0) got += (uint32_t)n;
        } else if (r == AVERROR_EOF) {
            o = (uint8_t *)(dst + got * 2);
            n = swr_convert(s->swr, &o, (int)(want - got), NULL, 0);
            if (n > 0) got += (uint32_t)n;
            s->flushed = 1;
        } else if (av_read_frame(s->fmt, s->pkt) >= 0) {
            if (s->pkt->stream_index == s->stream) avcodec_send_packet(s->dec, s->pkt);
            av_packet_unref(s->pkt);
        } else {
            avcodec_send_packet(s->dec, NULL);
        }
    }
    return got;
}

static struct pw_thread_loop *loop;
static struct pw_stream *stream;
static struct spa_io_position *where;
static uint64_t xrun_first, xrun_last;
static int seen;

static void process(void *u) {
    struct pw_buffer *b = pw_stream_dequeue_buffer(stream);
    if (!b) return;
    struct spa_data *d = &b->buffer->datas[0];
    uint32_t n = d->maxsize / 8;
    if (b->requested && b->requested < n) n = (uint32_t)b->requested;
    struct pw_time t = {0};
    pw_stream_get_time_n(stream, &t, sizeof t);
    // This block follows everything already queued, then the delay to the device.
    double ahead = t.rate.denom ? (double)t.delay * t.rate.num / t.rate.denom : 0;
    ahead += (double)(t.queued / 8 + t.buffered) / RATE;
    core_render(d->data, n, (uint64_t)t.now + (uint64_t)(ahead * 1e9));
    d->chunk->offset = 0;
    d->chunk->stride = 8;
    d->chunk->size = n * 8;
    if (where) { if (!seen++) xrun_first = where->clock.xrun; xrun_last = where->clock.xrun; }
    pw_stream_queue_buffer(stream, b);
}
static void io_changed(void *u, uint32_t id, void *area, uint32_t size) { if (id == SPA_IO_Position) where = area; }
static const struct pw_stream_events events = {PW_VERSION_STREAM_EVENTS, .process = process, .io_changed = io_changed};

uint32_t dev_open(void) {
    pw_init(NULL, NULL);
    loop = pw_thread_loop_new("earshine-test", NULL);
    stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), "first sound (throwaway test)",
        pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback", PW_KEY_MEDIA_ROLE, "Music", PW_KEY_NODE_LATENCY, "512/48000", NULL), &events, NULL);
    return stream ? RATE : 0;
}
int dev_start(void) {
    uint8_t room[1024];
    struct spa_pod_builder pb = SPA_POD_BUILDER_INIT(room, sizeof room);
    const struct spa_pod *p = spa_format_audio_raw_build(&pb, SPA_PARAM_EnumFormat, &SPA_AUDIO_INFO_RAW_INIT(.format = SPA_AUDIO_FORMAT_F32, .channels = 2, .rate = RATE));
    if (pw_stream_connect(stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS, &p, 1) < 0) return 0;
    return pw_thread_loop_start(loop) == 0;
}
void dev_stop(void) { pw_thread_loop_stop(loop); }
void dev_describe(char *dst, size_t cap) {
    snprintf(dst, cap, "PipeWire %s, xrun time %llu", pw_get_library_version(), (unsigned long long)(xrun_last - xrun_first));
}

Mem mem_now(void) {
    Mem r = {0};
    char line[256];
    long kb;
    FILE *f = fopen("/proc/self/smaps_rollup", "r");
    while (f && fgets(line, sizeof line, f)) if (sscanf(line, "Pss: %ld kB", &kb) == 1) r.used = (double)kb / 1024;
    if (f) fclose(f);
    f = fopen("/proc/self/status", "r");
    while (f && fgets(line, sizeof line, f)) if (sscanf(line, "VmData: %ld kB", &kb) == 1) r.reserved = (double)kb / 1024;
    if (f) fclose(f);
    return r;
}

void usage(double *cpu_s, double *mem_mb, double *up_s) {
    struct rusage r;
    getrusage(RUSAGE_SELF, &r);
    *cpu_s = (double)(r.ru_utime.tv_sec + r.ru_stime.tv_sec) + (double)(r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6;
    *mem_mb = mem_now().used;
    char line[1024];
    FILE *f;
    unsigned long long start = 0;
    f = fopen("/proc/self/stat", "r");
    if (f && fgets(line, sizeof line, f)) {
        char *q = strrchr(line, ')');
        if (q) sscanf(q + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %*u %*u %*d %*d %*d %*d %*d %*d %llu", &start);
    }
    if (f) fclose(f);
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME, &t);
    *up_s = (double)t.tv_sec + (double)t.tv_nsec / 1e9 - (double)start / (double)sysconf(_SC_CLK_TCK);
}
