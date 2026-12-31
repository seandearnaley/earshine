// THROWAWAY SPIKE. Linux and Windows: the sound buffer and clock, the shader through wgpu, the report.
#include "port.h"
#include <math.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

// ES_BACKEND=dx12|vulkan|gl picks how wgpu draws; ES_NO_PICTURE=1 leaves the visual out.
static struct { const char *what; Mem m; } mems[16];
static int mem_n;
static void mem_mark(const char *what) { if (mem_n < 16) { mems[mem_n].what = what; mems[mem_n++].m = mem_now(); } }

// ------------------------------------------------------------------ sound

#define RING (1u << 17) // floats: 65,536 stereo frames, about 1.4 s
static float ring[RING];
static _Atomic uint64_t wr, rd;
static _Atomic int playing;
static float volume = 1, gain;
static uint32_t rate;
static void *song;
static char song_path[1024];
static uint64_t song_frames;

static _Atomic uint32_t clk_seq;
static _Atomic uint64_t clk_pos, clk_ns;
static _Atomic uint64_t callbacks, underruns, missing_frames, worst_cb_ns, first_sound_ns, tape_len;
static uint64_t lead_min = UINT64_MAX, lead_max, smallest, largest;
static float *tape; // every sample handed to the system, before volume
static uint64_t tape_cap;

static void set_clock(uint64_t pos, uint64_t ns) {
    uint32_t s = atomic_load(&clk_seq);
    atomic_store(&clk_seq, s + 1);
    atomic_store(&clk_pos, pos);
    atomic_store(&clk_ns, ns);
    atomic_store(&clk_seq, s + 2);
}

void core_render(float *o, uint32_t n, uint64_t heard_ns) {
    uint64_t t0 = now_ns();
    float target = atomic_load_explicit(&playing, memory_order_relaxed) ? 1.f : 0.f;
    if (target == 0 && gain == 0) {
        memset(o, 0, n * 8);
        set_clock(0, 0);
        return;
    }
    uint64_t r = atomic_load_explicit(&rd, memory_order_relaxed);
    uint64_t have = (atomic_load_explicit(&wr, memory_order_acquire) - r) / 2;
    uint32_t take = have < n ? (uint32_t)have : n;
    float step = 1.f / (0.005f * (float)rate);
    uint64_t tl = atomic_load_explicit(&tape_len, memory_order_relaxed);
    for (uint32_t i = 0; i < take; i++) {
        gain += gain < target ? fminf(step, target - gain) : -fminf(step, gain - target);
        float l = ring[(r + i * 2) % RING], rr = ring[(r + i * 2 + 1) % RING];
        o[i * 2] = l * gain * volume;
        o[i * 2 + 1] = rr * gain * volume;
        if (tl + 2 <= tape_cap) { tape[tl++] = l; tape[tl++] = rr; }
    }
    atomic_store_explicit(&tape_len, tl, memory_order_release);
    if (take < n) {
        memset(o + take * 2, 0, (n - take) * 8);
        atomic_fetch_add(&underruns, 1);
        atomic_fetch_add(&missing_frames, n - take);
    }
    atomic_store_explicit(&rd, r + take * 2, memory_order_release);
    set_clock(r / 2, heard_ns);
    uint64_t lead = heard_ns > t0 ? heard_ns - t0 : 0;
    if (atomic_load(&callbacks) > 20) { // let the stream settle first
        if (lead < lead_min) lead_min = lead;
        if (lead > lead_max) lead_max = lead;
        if (!smallest || n < smallest) smallest = n;
        if (n > largest) largest = n;
    }
    if (!atomic_load(&first_sound_ns)) atomic_store(&first_sound_ns, heard_ns);
    atomic_fetch_add(&callbacks, 1);
    uint64_t took = now_ns() - t0;
    if (took > atomic_load(&worst_cb_ns)) atomic_store(&worst_cb_ns, took);
}

uint64_t ear_open(const uint8_t *path, size_t len, double vol, uint64_t tape_seconds) {
    if (len >= sizeof song_path) return 0;
    memcpy(song_path, path, len);
    volume = (float)vol;
    rate = dev_open();
    if (!rate) return 0;
    mem_mark("sound output");
    song = song_open(song_path, rate, &song_frames);
    if (!song) return 0;
    mem_mark("song decoder");
    tape_cap = (uint64_t)rate * 2 * tape_seconds;
    if (tape_cap) { tape = malloc(tape_cap * 4); memset(tape, 0, tape_cap * 4); }
    return rate;
}
uint64_t ear_length(void) { return song_frames; }
uint64_t ear_read(float *dst, size_t floats) {
    uint64_t n = song_read(song, dst, (uint32_t)(floats / 2));
    if (n) return n;
    song_close(song);
    song = song_open(song_path, rate, &song_frames);
    return song ? song_read(song, dst, (uint32_t)(floats / 2)) : 0;
}
uint64_t ear_space(void) { return (RING - (atomic_load_explicit(&wr, memory_order_relaxed) - atomic_load_explicit(&rd, memory_order_acquire))) / 2; }
void ear_push(const float *src, size_t floats) {
    uint64_t w = atomic_load_explicit(&wr, memory_order_relaxed);
    for (size_t i = 0; i < floats; i++) ring[(w + i) % RING] = src[i];
    atomic_store_explicit(&wr, w + floats, memory_order_release);
}
uint64_t ear_start(void) { return dev_start(); }
void ear_play(uint32_t on) { atomic_store(&playing, on != 0); }
void ear_stall(uint32_t ms) { nap_ms(ms); }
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
    double f = (double)pos + ((double)at - (double)ns) * rate / 1e9;
    return f < 0 ? 0 : (int64_t)f;
}

// ------------------------------------------------------------------ picture
// Blood's window cannot borrow our texture on these systems, so each picture is drawn on our own
// device, copied back to memory, and handed to the window as pixels.

static char vis_err[2048], gpu_name[256];
static WGPUInstance inst;
static WGPUAdapter adapter;
static WGPUDevice dev;
static WGPUQueue queue;
static WGPURenderPipeline pipe;
static WGPUBindGroup bind;
static WGPUBuffer ubo_frame, ubo_params;
static WGPUTexture tex;
static WGPUTextureView view;
static uint32_t tw, th, stride;
enum { FREE, BUSY, READY };
typedef struct { WGPUBuffer buf; int state; uint64_t sent, at, serial; } Shot;
static Shot shots[3];
static uint64_t serial, shown_serial, skipped;

#define MAXF 40000
static double turn_ms[MAXF], drawn_at[MAXF], age_ms[MAXF], copy_ms[MAXF];
static uint32_t turn_n, drawn_n;
static uint64_t first_picture_ns;

static WGPUStringView sv(const char *s) { return (WGPUStringView){s, strlen(s)}; }
static void on_adapter(WGPURequestAdapterStatus st, WGPUAdapter a, WGPUStringView m, void *u, void *v) { adapter = a; }
static void on_device(WGPURequestDeviceStatus st, WGPUDevice d, WGPUStringView m, void *u, void *v) { dev = d; }
static void on_error(WGPUDevice const *d, WGPUErrorType t, WGPUStringView m, void *u, void *v) {
    if (!vis_err[0]) snprintf(vis_err, sizeof vis_err, "%.*s", (int)m.length, m.data);
    fprintf(stderr, "wgpu: %.*s\n", (int)m.length, m.data);
}
static void on_map(WGPUMapAsyncStatus st, WGPUStringView m, void *u, void *v) {
    Shot *s = u;
    s->state = st == WGPUMapAsyncStatus_Success ? READY : FREE;
    if (turn_n < MAXF) turn_ms[turn_n++] = (double)(now_ns() - s->sent) / 1e6;
}
static WGPUBuffer buffer(uint64_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.size = size;
    d.usage = usage;
    return wgpuDeviceCreateBuffer(dev, &d);
}

uint64_t vis_open(const uint8_t *wgsl, size_t len) {
    mem_mark("window");
    if (getenv("ES_NO_PICTURE")) { strcpy(gpu_name, "none"); return 1; }
    const char *want = getenv("ES_BACKEND");
    WGPUInstanceExtras ex = {.chain = {.sType = (WGPUSType)WGPUSType_InstanceExtras}};
    if (want) ex.backends = !strcmp(want, "dx12") ? WGPUInstanceBackend_DX12 : !strcmp(want, "gl") ? WGPUInstanceBackend_GL : WGPUInstanceBackend_Vulkan;
    WGPUInstanceDescriptor id = WGPU_INSTANCE_DESCRIPTOR_INIT;
    id.nextInChain = &ex.chain;
    inst = wgpuCreateInstance(want ? &id : NULL);
    mem_mark("wgpu instance");
    WGPURequestAdapterOptions ao = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    ao.powerPreference = WGPUPowerPreference_HighPerformance;
    WGPURequestAdapterCallbackInfo ac = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    ac.mode = WGPUCallbackMode_AllowSpontaneous;
    ac.callback = on_adapter;
    wgpuInstanceRequestAdapter(inst, &ao, ac);
    for (int i = 0; i < 1000 && !adapter; i++) { wgpuInstanceProcessEvents(inst); nap_ms(1); }
    if (!adapter) { strcpy(vis_err, "no graphics adapter"); return 0; }
    WGPUAdapterInfo ai = WGPU_ADAPTER_INFO_INIT;
    wgpuAdapterGetInfo(adapter, &ai);
    const char *how = ai.backendType == WGPUBackendType_D3D12 ? "D3D12" : ai.backendType == WGPUBackendType_Vulkan ? "Vulkan" : "OpenGL";
    snprintf(gpu_name, sizeof gpu_name, "%.*s by %s%s", (int)ai.device.length, ai.device.data, how, ai.adapterType == WGPUAdapterType_CPU ? " (SOFTWARE)" : "");
    mem_mark("wgpu adapter");
    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    dd.uncapturedErrorCallbackInfo.callback = on_error;
    WGPURequestDeviceCallbackInfo dc = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dc.mode = WGPUCallbackMode_AllowSpontaneous;
    dc.callback = on_device;
    wgpuAdapterRequestDevice(adapter, &dd, dc);
    for (int i = 0; i < 1000 && !dev; i++) { wgpuInstanceProcessEvents(inst); nap_ms(1); }
    if (!dev) { strcpy(vis_err, "no graphics device"); return 0; }
    queue = wgpuDeviceGetQueue(dev);
    mem_mark("wgpu device");

    WGPUShaderSourceWGSL src = WGPU_SHADER_SOURCE_WGSL_INIT;
    src.code = (WGPUStringView){(const char *)wgsl, len};
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &src.chain;
    WGPUShaderModule mod = wgpuDeviceCreateShaderModule(dev, &md);
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = WGPUTextureFormat_RGBA8Unorm;
    WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
    fs.module = mod;
    fs.entryPoint = sv("shader_fs");
    fs.targetCount = 1;
    fs.targets = &ct;
    WGPURenderPipelineDescriptor pd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    pd.vertex.module = mod;
    pd.vertex.entryPoint = sv("shader_vs");
    pd.fragment = &fs;
    pipe = wgpuDeviceCreateRenderPipeline(dev, &pd);
    if (!pipe || vis_err[0]) return 0;
    ubo_frame = buffer(256, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    ubo_params = buffer(4096, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    WGPUBindGroupEntry e[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
    e[0].binding = 0; e[0].buffer = ubo_frame; e[0].size = 256;
    e[1].binding = 1; e[1].buffer = ubo_params; e[1].size = 4096;
    WGPUBindGroupDescriptor bd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bd.layout = wgpuRenderPipelineGetBindGroupLayout(pipe, 0);
    bd.entryCount = 2;
    bd.entries = e;
    bind = wgpuDeviceCreateBindGroup(dev, &bd);
    mem_mark("shader");
    return bind && !vis_err[0];
}
uint64_t vis_error(uint8_t *dst, size_t cap) {
    size_t n = strlen(vis_err);
    if (n > cap) n = cap;
    memcpy(dst, vis_err, n);
    return n;
}
void vis_hook(uint64_t host) { (void)host; }

// A picture is shown about one turnaround after its sound is read; aim that far ahead.
static double turn_avg;
uint64_t vis_lag(void) { return (uint64_t)(turn_avg * 1e6); }

uint64_t vis_draw(const uint8_t *frame, size_t frame_len, const uint8_t *params, size_t params_len, uint32_t w, uint32_t h, uint64_t tick, uint64_t at) {
    if (!dev) return 0;
    if (w != tw || h != th) {
        for (int i = 0; i < 3; i++) while (shots[i].state == BUSY) wgpuDevicePoll(dev, 1, NULL);
        for (int i = 0; i < 3; i++) if (shots[i].buf) { wgpuBufferDestroy(shots[i].buf); wgpuBufferRelease(shots[i].buf); }
        if (tex) { wgpuTextureViewRelease(view); wgpuTextureDestroy(tex); wgpuTextureRelease(tex); }
        tw = w; th = h; stride = (w * 4 + 255) & ~255u;
        WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
        td.size = (WGPUExtent3D){w, h, 1};
        td.format = WGPUTextureFormat_RGBA8Unorm;
        tex = wgpuDeviceCreateTexture(dev, &td);
        view = wgpuTextureCreateView(tex, NULL);
        for (int i = 0; i < 3; i++) shots[i] = (Shot){buffer((uint64_t)stride * h, WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead), FREE, 0, 0, 0};
    }
    wgpuDevicePoll(dev, 0, NULL);
    Shot *s = NULL;
    for (int i = 0; i < 3; i++) if (shots[i].state == FREE) { s = &shots[i]; break; }
    if (!s) { skipped++; return 0; } // the graphics chip is behind; do not pile up more
    wgpuQueueWriteBuffer(queue, ubo_frame, 0, frame, frame_len);
    wgpuQueueWriteBuffer(queue, ubo_params, 0, params, params_len);
    WGPUCommandEncoder ce = wgpuDeviceCreateCommandEncoder(dev, NULL);
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = view;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = (WGPUColor){0, 0, 0, 1};
    WGPURenderPassDescriptor rd_ = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rd_.colorAttachmentCount = 1;
    rd_.colorAttachments = &ca;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(ce, &rd_);
    wgpuRenderPassEncoderSetPipeline(rp, pipe);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, bind, 0, NULL);
    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
    WGPUTexelCopyTextureInfo from = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    from.texture = tex;
    WGPUTexelCopyBufferInfo to = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    to.buffer = s->buf;
    to.layout.bytesPerRow = stride;
    to.layout.rowsPerImage = h;
    WGPUExtent3D size = {w, h, 1};
    wgpuCommandEncoderCopyTextureToBuffer(ce, &from, &to, &size);
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(ce, NULL);
    wgpuCommandEncoderRelease(ce);
    s->sent = now_ns();
    s->at = at;
    s->serial = ++serial;
    s->state = BUSY;
    wgpuQueueSubmit(queue, 1, &cb);
    wgpuCommandBufferRelease(cb);
    WGPUBufferMapCallbackInfo mi = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    mi.mode = WGPUCallbackMode_AllowSpontaneous;
    mi.callback = on_map;
    mi.userdata1 = s;
    wgpuBufferMapAsync(s->buf, WGPUMapMode_Read, 0, (uint64_t)stride * h, mi);
    return 1;
}

// Copies the newest finished picture out as tight RGBA rows. Returns 0 when there is no new one.
uint64_t vis_read(uint8_t *dst, size_t cap) {
    if (!dev) return 0;
    wgpuDevicePoll(dev, 0, NULL);
    Shot *best = NULL;
    for (int i = 0; i < 3; i++) if (shots[i].state == READY && (!best || shots[i].serial > best->serial)) best = &shots[i];
    if (!best) return 0;
    uint64_t t0 = now_ns(), done = 0;
    if (best->serial > shown_serial && cap >= (size_t)tw * th * 4) {
        const uint8_t *src = wgpuBufferGetConstMappedRange(best->buf, 0, (size_t)stride * th);
        for (uint32_t y = 0; src && y < th; y++) memcpy(dst + (size_t)y * tw * 4, src + (size_t)y * stride, tw * 4);
        done = src != NULL;
        shown_serial = best->serial;
        double turn = (double)(t0 - best->sent) / 1e6;
        turn_avg = turn_avg ? turn_avg + 0.05 * (turn - turn_avg) : turn;
        if (!first_picture_ns) first_picture_ns = t0;
        if (drawn_n == 2) mem_mark("first pictures");
        if (drawn_n < MAXF) {
            drawn_at[drawn_n] = (double)t0;
            age_ms[drawn_n] = ((double)t0 - (double)best->at) / 1e6;
            copy_ms[drawn_n++] = (double)(now_ns() - t0) / 1e6;
        }
    }
    for (int i = 0; i < 3; i++) if (shots[i].state == READY) { wgpuBufferUnmap(shots[i].buf); shots[i].state = FREE; }
    return done;
}

// ------------------------------------------------------------------ report

static int cmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static double pct(double *v, uint32_t n, double p) { return n ? v[(uint32_t)(p * (n - 1))] : 0; }
static size_t say(uint8_t *dst, size_t cap, size_t at, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf((char *)dst + at, cap - at, fmt, ap);
    va_end(ap);
    return n > 0 && at + (size_t)n < cap ? at + (size_t)n : at;
}

uint64_t ear_report(uint8_t *dst, size_t cap) {
    mem_mark("end of run");
    uint64_t last_pos = atomic_load(&clk_pos), last_ns = atomic_load(&clk_ns);
    dev_stop();
    double cpu, mem, up;
    usage(&cpu, &mem, &up);
    double born = (double)now_ns() - up * 1e9;
    uint64_t tl = atomic_load(&tape_len), bad = 0, at = 0, frames;
    void *f = tl ? song_open(song_path, rate, &frames) : NULL;
    float *buf = malloc(4096 * 8);
    while (f && at < tl) {
        uint64_t n = song_read(f, buf, 4096);
        if (!n) { song_close(f); f = song_open(song_path, rate, &frames); if (!f || !(n = song_read(f, buf, 4096))) break; }
        for (uint64_t i = 0; i < n * 2 && at < tl; i++, at++) if (fabsf(tape[at] - buf[i]) > 1e-6f) bad++;
    }
    static double iv[MAXF];
    uint32_t skip = drawn_n > 60 ? 30 : 0, m = 0, late = 0;
    for (uint32_t i = skip + 1; i < drawn_n; i++) iv[m++] = (drawn_at[i] - drawn_at[i - 1]) / 1e6;
    double span = m ? (drawn_at[drawn_n - 1] - drawn_at[skip]) / 1e9 : 0;
    qsort(iv, m, 8, cmp);
    double med = pct(iv, m, .5);
    for (uint32_t i = 0; i < m; i++) if (iv[i] > med * 1.5) late++;
    uint32_t k = drawn_n - skip;
    qsort(age_ms + skip, k, 8, cmp);
    qsort(copy_ms, drawn_n, 8, cmp);
    qsort(turn_ms, turn_n, 8, cmp);
    char about[256];
    dev_describe(about, sizeof about);
    size_t n = 0;
    n = say(dst, cap, n, "audio      %u Hz, blocks of %llu to %llu frames, heard %.1f to %.1f ms after handing over; %s\n", rate, (unsigned long long)smallest, (unsigned long long)largest, lead_min == UINT64_MAX ? 0 : lead_min / 1e6, lead_max / 1e6, about);
    n = say(dst, cap, n, "zero       %lld (system clock, ns, when the song's first sample was heard)\n", (long long)last_ns - (long long)((double)last_pos * 1e9 / rate));
    n = say(dst, cap, n, "callbacks  %llu, slowest %.3f ms\n", (unsigned long long)atomic_load(&callbacks), atomic_load(&worst_cb_ns) / 1e6);
    n = say(dst, cap, n, "gaps       %llu buffer run-outs (%llu frames)\n", (unsigned long long)atomic_load(&underruns), (unsigned long long)atomic_load(&missing_frames));
    n = say(dst, cap, n, "samples    %llu of %llu differ from a fresh decode (%.1f s checked of %.1f)\n", (unsigned long long)bad, (unsigned long long)at, at / 2.0 / rate, tl / 2.0 / rate);
    n = say(dst, cap, n, "pictures   %u handed to the window, %.1f a second, usual gap %.2f ms, 99%% under %.2f ms, longest %.2f ms, %u late, %llu skipped\n", drawn_n, span ? m / span : 0, med, pct(iv, m, .99), pct(iv, m, 1), late, (unsigned long long)skipped);
    n = say(dst, cap, n, "aim        handed over vs moment aimed for: median %+.2f ms, 1%% %+.2f, 99%% %+.2f (the screen itself is not measured)\n", pct(age_ms + skip, k, .5), pct(age_ms + skip, k, .01), pct(age_ms + skip, k, .99));
    n = say(dst, cap, n, "shader     %s, %ux%u: draw and read back median %.2f ms, 99%% %.2f ms; copy %.2f ms\n", gpu_name, tw, th, pct(turn_ms, turn_n, .5), pct(turn_ms, turn_n, .99), pct(copy_ms, drawn_n, .5));
    n = say(dst, cap, n, "start-up   first picture %.0f ms, first sound %.0f ms after launch\n", first_picture_ns ? (first_picture_ns - born) / 1e6 : -1, atomic_load(&first_sound_ns) ? (atomic_load(&first_sound_ns) - born) / 1e6 : -1);
    n = say(dst, cap, n, "cost       %.1f MB memory (%.1f MB of it the test's own recording), CPU %.1f%% of one core over %.1f s\n", mem, tl * 4 / 1048576.0, 100 * cpu / up, up);
    n = say(dst, cap, n, "memory     %-16s %8s %9s %8s %8s\n", "MB after", "in use", "reserved", "on GPU", "lent");
    for (int i = 0; i < mem_n; i++) n = say(dst, cap, n, "           %-16s %8.0f %9.0f %8.0f %8.0f\n", mems[i].what, mems[i].m.used, mems[i].m.reserved, mems[i].m.gpu, mems[i].m.gpu_shared);
    return n;
}
