// THROWAWAY SPIKE. The macOS half of the first-sound test: audio out, and drawing one shader.
// Blood decides what to play and what to draw; this file only talks to macOS.
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudio/CoreAudio.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <sys/resource.h>
#include <sys/sysctl.h>

static uint64_t to_ns(uint64_t t) {
    static mach_timebase_info_data_t tb;
    if (!tb.denom) mach_timebase_info(&tb);
    return (uint64_t)((__uint128_t)t * tb.numer / tb.denom);
}
static uint64_t now_ns(void) { return to_ns(mach_absolute_time()); }

// ------------------------------------------------------------------ audio

#define RING (1u << 17) // floats: 65,536 stereo frames, about 1.4 s
static float ring[RING];
static _Atomic uint64_t wr, rd; // floats written by Blood, floats read by the audio thread
static _Atomic float want_gain;
static _Atomic int playing;
static float user_gain = 1, gain;
static ExtAudioFileRef file;
static AudioUnit out;
static AudioDeviceID device;
static double rate;
static uint64_t latency_frames, file_frames, buffer_frames;
static char song[1024];

// What the audio thread last told us: frame `clk_pos` leaves for the speakers at `clk_ns`.
static _Atomic uint32_t clk_seq;
static _Atomic uint64_t clk_pos, clk_ns;

static _Atomic uint64_t callbacks, underruns, missing_frames, overloads, worst_cb_ns, first_sound_ns;
static float *tape; // every sample handed to macOS, before volume, for the gap check
static uint64_t tape_cap;
static _Atomic uint64_t tape_len;

static OSStatus render(void *ctx, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *ts, UInt32 bus, UInt32 n, AudioBufferList *io) {
    uint64_t t0 = mach_absolute_time();
    float *o = io->mBuffers[0].mData;
    float target = atomic_load_explicit(&want_gain, memory_order_relaxed);
    if (!atomic_load(&playing) && gain == 0) { // paused: silence, and the song does not move
        memset(o, 0, n * 8);
        *flags |= kAudioUnitRenderAction_OutputIsSilence;
        uint32_t s = atomic_load(&clk_seq);
        atomic_store(&clk_seq, s + 1);
        atomic_store(&clk_ns, 0);
        atomic_store(&clk_seq, s + 2);
        return noErr;
    }
    uint64_t r = atomic_load_explicit(&rd, memory_order_relaxed);
    uint64_t have = (atomic_load_explicit(&wr, memory_order_acquire) - r) / 2;
    uint32_t take = have < n ? (uint32_t)have : n;
    float step = 1.f / (0.005f * (float)rate); // 5 ms fades, so play and pause never click
    uint64_t tl = atomic_load_explicit(&tape_len, memory_order_relaxed);
    for (uint32_t i = 0; i < take; i++) {
        gain += gain < target ? fminf(step, target - gain) : -fminf(step, gain - target);
        float l = ring[(r + i * 2) % RING], rr = ring[(r + i * 2 + 1) % RING];
        o[i * 2] = l * gain;
        o[i * 2 + 1] = rr * gain;
        if (tl + 2 <= tape_cap) { tape[tl++] = l; tape[tl++] = rr; }
    }
    atomic_store_explicit(&tape_len, tl, memory_order_release);
    if (take < n) {
        memset(o + take * 2, 0, (n - take) * 8);
        atomic_fetch_add(&underruns, 1);
        atomic_fetch_add(&missing_frames, n - take);
    }
    atomic_store_explicit(&rd, r + take * 2, memory_order_release);
    uint32_t s = atomic_load(&clk_seq);
    atomic_store(&clk_seq, s + 1);
    atomic_store(&clk_pos, r / 2);
    atomic_store(&clk_ns, to_ns(ts->mHostTime));
    atomic_store(&clk_seq, s + 2);
    if (!atomic_load(&first_sound_ns)) atomic_store(&first_sound_ns, to_ns(ts->mHostTime));
    atomic_fetch_add(&callbacks, 1);
    uint64_t took = to_ns(mach_absolute_time() - t0);
    if (took > atomic_load(&worst_cb_ns)) atomic_store(&worst_cb_ns, took);
    return noErr;
}

static OSStatus on_overload(AudioObjectID o, UInt32 n, const AudioObjectPropertyAddress *a, void *c) {
    atomic_fetch_add(&overloads, 1);
    return noErr;
}

static uint32_t dev_u32(AudioObjectID o, AudioObjectPropertySelector sel, AudioObjectPropertyScope scope) {
    AudioObjectPropertyAddress a = {sel, scope, kAudioObjectPropertyElementMain};
    UInt32 v = 0, sz = sizeof v;
    return AudioObjectGetPropertyData(o, &a, 0, NULL, &sz, &v) == noErr ? v : 0;
}

static ExtAudioFileRef open_song(const char *path, uint64_t *frames) {
    ExtAudioFileRef f = NULL;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    OSStatus st = ExtAudioFileOpenURL(url, &f);
    CFRelease(url);
    if (st != noErr) return NULL;
    AudioStreamBasicDescription in, want = {rate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, 8, 1, 8, 2, 32, 0};
    UInt32 sz = sizeof in;
    ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileDataFormat, &sz, &in);
    SInt64 len = 0;
    sz = sizeof len;
    ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileLengthFrames, &sz, &len);
    *frames = (uint64_t)((double)len * rate / in.mSampleRate);
    if (ExtAudioFileSetProperty(f, kExtAudioFileProperty_ClientDataFormat, sizeof want, &want) != noErr) return NULL;
    return f;
}

static uint64_t read_song(ExtAudioFileRef f, float *dst, uint32_t frames) {
    AudioBufferList bl = {1, {{2, frames * 8, dst}}};
    UInt32 n = frames;
    return ExtAudioFileRead(f, &n, &bl) == noErr ? n : 0;
}

// Opens the song and the default output. Returns the output's sample rate, or 0.
uint64_t ear_open(const uint8_t *path, size_t len, double volume, uint64_t tape_seconds) {
    if (len >= sizeof song) return 0;
    memcpy(song, path, len);
    user_gain = (float)volume;
    AudioObjectPropertyAddress a = {kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    UInt32 sz = sizeof device;
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &sz, &device) != noErr) return 0;
    Float64 r = 0;
    sz = sizeof r;
    a.mSelector = kAudioDevicePropertyNominalSampleRate;
    if (AudioObjectGetPropertyData(device, &a, 0, NULL, &sz, &r) != noErr || r <= 0) return 0;
    rate = r;
    latency_frames = dev_u32(device, kAudioDevicePropertyLatency, kAudioObjectPropertyScopeOutput);
    a = (AudioObjectPropertyAddress){kAudioDevicePropertyStreams, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
    AudioStreamID streams[8];
    sz = sizeof streams;
    if (AudioObjectGetPropertyData(device, &a, 0, NULL, &sz, streams) == noErr && sz >= sizeof streams[0])
        latency_frames += dev_u32(streams[0], kAudioStreamPropertyLatency, kAudioObjectPropertyScopeGlobal);
    buffer_frames = dev_u32(device, kAudioDevicePropertyBufferFrameSize, kAudioObjectPropertyScopeGlobal);
    a = (AudioObjectPropertyAddress){kAudioDeviceProcessorOverload, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    AudioObjectAddPropertyListener(device, &a, on_overload, NULL);

    file = open_song(song, &file_frames);
    if (!file) return 0;
    tape_cap = (uint64_t)(rate * 2) * tape_seconds;
    if (tape_cap) { tape = malloc(tape_cap * 4); memset(tape, 0, tape_cap * 4); }

    AudioComponentDescription d = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0};
    if (AudioComponentInstanceNew(AudioComponentFindNext(NULL, &d), &out) != noErr) return 0;
    AudioStreamBasicDescription f = {rate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, 8, 1, 8, 2, 32, 0};
    AURenderCallbackStruct cb = {render, NULL};
    if (AudioUnitSetProperty(out, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f) != noErr) return 0;
    if (AudioUnitSetProperty(out, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb) != noErr) return 0;
    if (AudioUnitInitialize(out) != noErr) return 0;
    return (uint64_t)rate;
}

uint64_t ear_length(void) { return file_frames; }

// Decodes the next stretch of the song; starts over at the end. Returns frames decoded.
uint64_t ear_read(float *dst, size_t floats) {
    uint64_t n = read_song(file, dst, (uint32_t)(floats / 2));
    if (n == 0) { ExtAudioFileSeek(file, 0); n = read_song(file, dst, (uint32_t)(floats / 2)); }
    return n;
}

uint64_t ear_space(void) { return (RING - (atomic_load_explicit(&wr, memory_order_relaxed) - atomic_load_explicit(&rd, memory_order_acquire))) / 2; }

void ear_push(const float *src, size_t floats) {
    uint64_t w = atomic_load_explicit(&wr, memory_order_relaxed);
    for (size_t i = 0; i < floats; i++) ring[(w + i) % RING] = src[i];
    atomic_store_explicit(&wr, w + floats, memory_order_release);
}

uint64_t ear_start(void) { return AudioOutputUnitStart(out) == noErr; }
void ear_play(uint32_t on) { atomic_store(&playing, on); atomic_store(&want_gain, on ? user_gain : 0.f); }

// The song frame reaching the listener at host time `at`; -1 when nothing is playing.
int64_t ear_heard(uint64_t at) {
    uint32_t a, b;
    uint64_t pos, ns;
    do {
        a = atomic_load(&clk_seq);
        pos = atomic_load(&clk_pos);
        ns = atomic_load(&clk_ns);
        b = atomic_load(&clk_seq);
    } while (a != b || (a & 1));
    if (!ns) return -1;
    double f = (double)pos + ((double)at - (double)ns) * rate / 1e9 - (double)latency_frames;
    return f < 0 ? 0 : (int64_t)f;
}

// ------------------------------------------------------------------ picture

static id<MTLDevice> gpu;
static id<MTLCommandQueue> own_queue, window_queue;
static id<MTLRenderPipelineState> pso;
static id<MTLTexture> pic[3], pic_srgb[3];
static uint32_t pic_i;
static char vis_err[2048];

#define MAXF 40000
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static double shown[MAXF], aim_err[MAXF], gpu_ms[MAXF];
static uint32_t shown_n, gpu_n, dropped;
static _Atomic uint64_t aimed_tick, aimed_at; // the frame being built: its tick, and the moment its sound was read for
static double lag_ns;
static uint64_t first_frame_ns;

// Measurement only: ask macOS when each window frame really reached the screen.
static IMP real_next;
static id my_next(id self, SEL sel) {
    id<CAMetalDrawable> d = ((id(*)(id, SEL))real_next)(self, sel);
    uint64_t tick = atomic_exchange(&aimed_tick, 0), at = atomic_load(&aimed_at);
    if (d && tick) [d addPresentedHandler:^(id<MTLDrawable> x) {
        double t = x.presentedTime * 1e9;
        pthread_mutex_lock(&mu);
        if (t <= 0) dropped++;
        else {
            double l = t - (double)tick;
            if (l > -50e6 && l < 100e6) lag_ns = shown_n ? lag_ns + 0.05 * (l - lag_ns) : l;
            if (!first_frame_ns) first_frame_ns = (uint64_t)t;
            if (shown_n < MAXF) { shown[shown_n] = t; aim_err[shown_n++] = (t - (double)at) / 1e6; }
        }
        pthread_mutex_unlock(&mu);
    }];
    return d;
}

uint64_t vis_open(const uint8_t *msl, size_t len) {
    gpu = MTLCreateSystemDefaultDevice();
    own_queue = [gpu newCommandQueue];
    MTLCompileOptions *o = [MTLCompileOptions new];
    o.mathMode = MTLMathModeSafe;
    NSError *e = nil;
    NSString *src = [[NSString alloc] initWithBytes:msl length:len encoding:NSUTF8StringEncoding];
    id<MTLLibrary> lib = [gpu newLibraryWithSource:src options:o error:&e];
    if (!lib) { strlcpy(vis_err, e.localizedDescription.UTF8String, sizeof vis_err); return 0; }
    MTLRenderPipelineDescriptor *p = [MTLRenderPipelineDescriptor new];
    p.vertexFunction = [lib newFunctionWithName:@"shader_vs"];
    p.fragmentFunction = [lib newFunctionWithName:@"shader_fs"];
    p.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    pso = [gpu newRenderPipelineStateWithDescriptor:p error:&e];
    if (!pso) { strlcpy(vis_err, e.localizedDescription.UTF8String, sizeof vis_err); return 0; }
    Method m = class_getInstanceMethod([CAMetalLayer class], @selector(nextDrawable));
    real_next = method_setImplementation(m, (IMP)my_next);
    return 1;
}

uint64_t vis_error(uint8_t *dst, size_t cap) {
    size_t n = strlen(vis_err);
    if (n > cap) n = cap;
    memcpy(dst, vis_err, n);
    return n;
}

// Blood's window has its own GPU queue. Drawing on that same queue keeps our picture in the same
// frame; on another queue the window can show the previous one (anomalyco/blood#10734).
extern void blood_mac_set_post_pass(uint64_t host, void (*fn)(void *, void *, void *, void *, uint32_t, uint32_t, float), void *ctx);
static void take_queue(void *ctx, void *dev, void *cb, void *target, uint32_t w, uint32_t h, float scale) {
    if (!window_queue) window_queue = ((__bridge id<MTLCommandBuffer>)cb).commandQueue;
}
void vis_hook(uint64_t host) { blood_mac_set_post_pass(host, take_queue, NULL); }

// How long after its tick a frame reaches the screen, learned from the frames so far.
uint64_t vis_lag(void) {
    pthread_mutex_lock(&mu);
    double l = lag_ns;
    pthread_mutex_unlock(&mu);
    return l > 0 ? (uint64_t)l : 0;
}

// Draws one picture and returns the texture for the window to show.
uint64_t vis_draw(const uint8_t *frame, size_t frame_len, const uint8_t *params, size_t params_len, uint32_t w, uint32_t h, uint64_t tick, uint64_t at) {
    @autoreleasepool {
        if (!pic[0] || pic[0].width != w || pic[0].height != h) {
            MTLTextureDescriptor *t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:w height:h mipmapped:NO];
            t.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead | MTLTextureUsagePixelFormatView;
            t.storageMode = MTLStorageModePrivate;
            for (int i = 0; i < 3; i++) {
                pic[i] = [gpu newTextureWithDescriptor:t];
                pic_srgb[i] = [pic[i] newTextureViewWithPixelFormat:MTLPixelFormatBGRA8Unorm_sRGB];
            }
        }
        uint32_t i = pic_i++ % 3;
        id<MTLCommandBuffer> cb = [window_queue ?: own_queue commandBuffer];
        MTLRenderPassDescriptor *d = [MTLRenderPassDescriptor renderPassDescriptor];
        d.colorAttachments[0].texture = pic[i];
        d.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        d.colorAttachments[0].storeAction = MTLStoreActionStore;
        id<MTLRenderCommandEncoder> e = [cb renderCommandEncoderWithDescriptor:d];
        [e setRenderPipelineState:pso];
        [e setFragmentBytes:frame length:frame_len atIndex:0];
        [e setFragmentBytes:params length:params_len atIndex:1];
        [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [e endEncoding];
        [cb addCompletedHandler:^(id<MTLCommandBuffer> c) {
            pthread_mutex_lock(&mu);
            if (gpu_n < MAXF) gpu_ms[gpu_n++] = (c.GPUEndTime - c.GPUStartTime) * 1e3;
            pthread_mutex_unlock(&mu);
        }];
        [cb commit];
        if (!window_queue) [cb waitUntilCompleted];
        atomic_store(&aimed_at, at);
        atomic_store(&aimed_tick, tick);
        return (uint64_t)(uintptr_t)(__bridge void *)pic_srgb[i];
    }
}

// Linux and Windows copy pictures through memory; here the window borrows the texture instead.
uint64_t vis_read(uint8_t *dst, size_t cap) { return 0; }

// ------------------------------------------------------------------ report

static int cmp(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return (x > y) - (x < y); }
static double pct(double *v, uint32_t n, double p) { return n ? v[(uint32_t)(p * (n - 1))] : 0; }

void ear_stall(uint32_t ms) { usleep(ms * 1000); }

uint64_t ear_report(uint8_t *dst, size_t cap) {
    @autoreleasepool {
        AudioOutputUnitStop(out);
        NSMutableString *s = [NSMutableString string];
        struct kinfo_proc kp;
        size_t kl = sizeof kp;
        int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid()};
        sysctl(mib, 4, &kp, &kl, NULL, 0);
        struct timeval tv;
        gettimeofday(&tv, NULL);
        double up = (tv.tv_sec - kp.kp_proc.p_starttime.tv_sec) + (tv.tv_usec - kp.kp_proc.p_starttime.tv_usec) / 1e6;
        double born = (double)now_ns() - up * 1e9;
        struct rusage ru;
        getrusage(RUSAGE_SELF, &ru);
        double cpu = ru.ru_utime.tv_sec + ru.ru_stime.tv_sec + (ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1e6;
        task_vm_info_data_t vm;
        mach_msg_type_number_t c = TASK_VM_INFO_COUNT;
        task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&vm, &c);

        // Decode the song again and compare it with every sample macOS was given.
        uint64_t tl = atomic_load(&tape_len), bad = 0, at = 0, frames;
        ExtAudioFileRef f = tl ? open_song(song, &frames) : NULL;
        if (f) {
            float *buf = malloc(4096 * 8);
            while (at < tl) {
                uint64_t n = read_song(f, buf, 4096);
                if (!n) { ExtAudioFileSeek(f, 0); n = read_song(f, buf, 4096); if (!n) break; }
                for (uint64_t i = 0; i < n * 2 && at < tl; i++, at++) if (fabsf(tape[at] - buf[i]) > 1e-6f) bad++;
            }
            free(buf);
        }
        [s appendFormat:@"audio      %.0f Hz, %llu-frame blocks, %llu frames device latency (%.1f ms)\n", rate, buffer_frames, latency_frames, latency_frames * 1e3 / rate];
        [s appendFormat:@"callbacks  %llu, slowest %.3f ms\n", atomic_load(&callbacks), atomic_load(&worst_cb_ns) / 1e6];
        [s appendFormat:@"gaps       %llu buffer run-outs (%llu frames), %llu macOS overloads\n", atomic_load(&underruns), atomic_load(&missing_frames), atomic_load(&overloads)];
        [s appendFormat:@"samples    %llu of %llu differ from a fresh decode (%.1f s checked)\n", bad, tl, tl / 2 / rate];

        pthread_mutex_lock(&mu);
        uint32_t n = shown_n, skip = n > 60 ? 30 : 0; // leave out start-up
        static double iv[MAXF], er[MAXF];
        uint32_t m = 0, k = 0, slow = 0;
        for (uint32_t i = skip + 1; i < n; i++) iv[m++] = (shown[i] - shown[i - 1]) / 1e6;
        for (uint32_t i = skip; i < n; i++) er[k++] = aim_err[i];
        double span = n > skip + 1 ? (shown[n - 1] - shown[skip]) / 1e9 : 0;
        qsort(iv, m, 8, cmp);
        qsort(er, k, 8, cmp);
        qsort(gpu_ms, gpu_n, 8, cmp);
        double med = pct(iv, m, .5);
        for (uint32_t i = 0; i < m; i++) if (iv[i] > med * 1.5) slow++;
        [s appendFormat:@"frames     %u shown, %.1f a second, usual gap %.2f ms, 99%% under %.2f ms, longest %.2f ms, %u late, %u never shown\n", n, span ? m / span : 0, med, pct(iv, m, .99), pct(iv, m, 1), slow, dropped];
        [s appendFormat:@"in step    picture minus sound: median %+.2f ms, 1%% %+.2f, 99%% %+.2f, worst %+.2f / %+.2f\n", pct(er, k, .5), pct(er, k, .01), pct(er, k, .99), pct(er, k, 0), pct(er, k, 1)];
        [s appendFormat:@"shader     GPU median %.2f ms, 99%% %.2f ms, at %lux%lu, window queue %s\n", pct(gpu_ms, gpu_n, .5), pct(gpu_ms, gpu_n, .99), (unsigned long)pic[0].width, (unsigned long)pic[0].height, window_queue ? "shared" : "NOT shared"];
        [s appendFormat:@"start-up   first frame %.0f ms, first sound %.0f ms after launch\n", (first_frame_ns - born) / 1e6, (atomic_load(&first_sound_ns) - born) / 1e6];
        [s appendFormat:@"cost       %.1f MB memory (%.1f MB of it the test's own recording), CPU %.1f%% of one core over %.1f s\n", vm.phys_footprint / 1048576.0, tl * 4 / 1048576.0, 100 * cpu / up, up];
        pthread_mutex_unlock(&mu);
        NSData *data = [s dataUsingEncoding:NSUTF8StringEncoding];
        size_t len = data.length < cap ? data.length : cap;
        memcpy(dst, data.bytes, len);
        return len;
    }
}
