// Each picture takes three steps. The visual draws light into a deep picture (16 bits a colour) and may read the one before
// it. The guard counts how bright that is on the whole, and holds back a fourth flash within a second; what it remembers stays
// on the chip. The finish turns light into what a screen shows. Up to three finished pictures are about: one on the screen, one that
// may still be, one in work. So nobody ever sees a picture that is not done, and nobody waits for one.
#include "visual.h"
#include "wgpu.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Compilers go down one step for each term of a sum, and the Mac's usual 512 KB end after about a thousand. Only what is used
// costs memory.
#define STACK ((size_t)64 << 20)

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
typedef HANDLE Thread;
#define RUNS DWORD WINAPI
static int thread_start(Thread *t, LPTHREAD_START_ROUTINE f) {
    return (*t = CreateThread(NULL, STACK, f, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL)) != NULL;
}
static void thread_join(Thread t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
static uint64_t now_ns(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint64_t)((double)c.QuadPart / (double)f.QuadPart * 1e9);
}
static void nap(void) { Sleep(1); }
#else
#include <pthread.h>
#include <signal.h>
#include <sys/resource.h>
#include <time.h>
#ifdef __APPLE__
#include <mach/mach.h>
#else
#include <sys/prctl.h>
#endif
typedef pthread_t Thread;
#define RUNS void *
static int thread_start(Thread *t, void *(*f)(void *)) {
    pthread_attr_t a;
    if (pthread_attr_init(&a)) return 0;
    int ok = !pthread_attr_setstacksize(&a, STACK) && !pthread_create(t, &a, f, NULL);
    pthread_attr_destroy(&a);
    return ok;
}
static void thread_join(Thread t) { pthread_join(t, NULL); }
static uint64_t now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
static void nap(void) { nanosleep(&(struct timespec){0, 1000000}, NULL); }
#endif

#define FRAME_ROOM 256
#define SOUND_ROOM 256
#define PARAMS_ROOM 4096
#define SCRIPT_ROOM (16 + 4 * ES_VIS_NUMBERS)
#define GUARD_ROOM 640
#define CELLS_WIDE 16 // the guard counts the picture in so many cells, as given.blood has it
#define CELLS_HIGH 12
#define CELLS_ROOM (16 * CELLS_WIDE * CELLS_HIGH)
#define DEEP WGPUTextureFormat_RGBA16Float
#define FLAT WGPUTextureFormat_RGBA8Unorm
// The finish writes screen colours, as they are. The Mac's window takes plain bytes for light, unless the texture says this.
#define SEEN WGPUTextureFormat_RGBA8UnormSrgb

// ------------------------------------------------------------------ a process that may crash

static int trial;
static uint64_t trial_ends, trial_room;

#ifdef _WIN32
static LONG WINAPI crashed(EXCEPTION_POINTERS *e) {
    (void)e;
    TerminateProcess(GetCurrentProcess(), 77);
    return EXCEPTION_EXECUTE_HANDLER;
}
static void trial_thread(void) { SetThreadStackGuarantee(&(ULONG){65536}); } // so that `crashed` can run with a full stack
static uint64_t memory(void) {
    PROCESS_MEMORY_COUNTERS_EX c = {.cb = sizeof c};
    return K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&c, sizeof c) ? c.PrivateUsage : 0;
}
static void hush(void) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetUnhandledExceptionFilter(crashed);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
}
#else
static void crashed(int s) { (void)s; _Exit(77); }
static void trial_thread(void) {
    size_t n = 65536;
    stack_t own = {.ss_sp = malloc(n), .ss_size = n}; // the thread's own is full when it runs over
    if (own.ss_sp) sigaltstack(&own, NULL);
}
static uint64_t memory(void) {
#ifdef __APPLE__
    task_vm_info_data_t i;
    mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    return task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&i, &n) == KERN_SUCCESS ? i.phys_footprint : 0;
#else
    unsigned long long all = 0, here = 0;
    FILE *f = fopen("/proc/self/statm", "r");
    if (f) { if (fscanf(f, "%llu %llu", &all, &here) != 2) here = 0; fclose(f); }
    return here * 4096;
#endif
}
static void hush(void) {
    struct sigaction sa = {.sa_handler = crashed, .sa_flags = SA_ONSTACK};
    int all[] = {SIGSEGV, SIGBUS, SIGILL, SIGABRT, SIGFPE, SIGTRAP};
    for (int i = 0; i < 6; i++) sigaction(all[i], &sa, NULL);
#ifdef __linux__
    prctl(PR_SET_DUMPABLE, 0); // no report of a crash either way
#endif
    setpriority(PRIO_PROCESS, 0, 10);
}
#endif

static void leave(int code) {
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), (UINT)code); // without waiting for the graphics driver
#else
    _Exit(code);
#endif
}
static RUNS trial_run(void *x) {
    (void)x;
    for (;;) {
        if (now_ns() > trial_ends) leave(78);
        if (memory() > trial_room) leave(79);
        nap();
    }
    return 0;
}
void es_vis_trial(uint32_t seconds, uint32_t megabytes) {
    static Thread t;
    trial = 1;
    trial_ends = now_ns() + (uint64_t)seconds * 1000000000u;
    trial_room = (uint64_t)megabytes << 20;
    hush();
    trial_thread();
    if (!thread_start(&t, trial_run)) leave(77);
}

enum { WORKING, DONE, FAILED };
enum { FREE, BUSY, READY, SHOWN, RETIRED };

// One picture on its way out.
typedef struct {
    int state, waits; // `waits`: answers from the graphics chip that are still to come
    int orphan;       // nobody wants it any more; the last answer clears it away
    uint32_t w, h, stride;
    uint64_t tag, serial, sent, took;
    WGPUTexture tex;
    WGPUTextureView view;
    WGPUBuffer bytes;        // only with `pixels`
    WGPUQuerySet stamps;     // when the chip began and ended; NULL when it cannot tell
    WGPUBuffer stamps_there, stamps_here;
} Shot;

static atomic_int opening = -1, loading = -1; // -1: never asked
static atomic_int lost;
static atomic_int closing; // 1: at work, 2: done, and its thread is still to be joined
static atomic_int stuck;   // for tests: the chip never answers
static int is_open, with_pixels, none, close_threaded;
static Thread open_thread, load_thread, close_thread;
static int open_joined = 1, load_joined = 1;
static char err[4096];

static WGPUInstance inst;
static WGPUAdapter adapter;
static WGPUDevice dev;
static WGPUQueue queue;
static WGPUBindGroupLayout look_layout, guard_layout, finish_layout;
static WGPUPipelineLayout look_pipes, guard_pipes, finish_pipes;
static WGPUComputePipeline count_pipe, guard_pipe;
static WGPURenderPipeline finish_pipe;
static WGPUBuffer u_frame, u_sound, u_params, u_script, b_guard, b_cells;
static WGPUTexture t_heard, t_past;
static WGPUTextureView v_heard, v_past;
static WGPUSampler s_smooth;
static int can_time;
static float tick_ns;

static char *load_text;
static size_t load_n;
static char *guard_text;
static size_t guard_n;
static WGPURenderPipeline made, use;

static WGPUTexture deep[2];
static WGPUTextureView deep_view[2];
static WGPUBindGroup look_group[2], guard_group[2], finish_group[2]; // [i]: drawing into deep[i], and reading it
static WGPUTextureView carry; // the picture before the size changed
static int deep_at;
static int fresh; // another visual: it must not find what the one before it kept
static uint32_t deep_w, deep_h;
static Shot *shots[3];
static int sent_out; // answers from the chip that are still to come, for all of them
static uint64_t serial;

static WGPUStringView sv(const char *s) { return (WGPUStringView){s, strlen(s)}; }
static void say(WGPUStringView m) {
    size_t n = m.length == WGPU_STRLEN ? strlen(m.data) : m.length;
    if (n >= sizeof err) n = sizeof err - 1;
    if (n) memcpy(err, m.data, n);
    err[n] = 0;
}

// ------------------------------------------------------------------ opening

static void on_adapter(WGPURequestAdapterStatus st, WGPUAdapter a, WGPUStringView m, void *u, void *v) {
    (void)st; (void)m; (void)u; (void)v;
    adapter = a;
}
static void on_device(WGPURequestDeviceStatus st, WGPUDevice d, WGPUStringView m, void *u, void *v) {
    (void)st; (void)m; (void)u; (void)v;
    dev = d;
}
static void on_lost(WGPUDevice const *d, WGPUDeviceLostReason why, WGPUStringView m, void *u, void *v) {
    (void)d; (void)why; (void)m; (void)u; (void)v;
    atomic_store(&lost, 1);
}
// Nothing we do should end here. If it does (no memory left, say), start afresh rather than show nonsense.
static void on_error(WGPUDevice const *d, WGPUErrorType t, WGPUStringView m, void *u, void *v) {
    (void)d; (void)t; (void)u; (void)v;
    if (!atomic_exchange(&lost, 1)) fprintf(stderr, "earshine: the visual's graphics failed: %.*s\n", (int)m.length, m.data);
}

static WGPUBuffer buffer(uint64_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.size = size;
    d.usage = usage;
    return wgpuDeviceCreateBuffer(dev, &d);
}
static WGPUTexture texture(uint32_t w, uint32_t h, WGPUTextureFormat f, WGPUTextureUsage usage) {
    static const WGPUTextureFormat flat = FLAT;
    WGPUTextureDescriptor d = WGPU_TEXTURE_DESCRIPTOR_INIT;
    if (f == SEEN) { d.viewFormats = &flat; d.viewFormatCount = 1; }
    d.size = (WGPUExtent3D){w, h, 1};
    d.format = f;
    d.usage = usage;
    return wgpuDeviceCreateTexture(dev, &d);
}

static WGPUBindGroupLayoutEntry takes(uint32_t at) {
    WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
    e.binding = at;
    e.visibility = WGPUShaderStage_Fragment;
    return e;
}
static WGPUBindGroupLayoutEntry takes_values(uint32_t at) {
    WGPUBindGroupLayoutEntry e = takes(at);
    e.buffer.type = WGPUBufferBindingType_Uniform;
    return e;
}
static WGPUBindGroupLayoutEntry takes_picture(uint32_t at) {
    WGPUBindGroupLayoutEntry e = takes(at);
    e.texture.sampleType = WGPUTextureSampleType_Float;
    e.texture.viewDimension = WGPUTextureViewDimension_2D;
    return e;
}
static WGPUBindGroupLayout layout(const WGPUBindGroupLayoutEntry *e, size_t n) {
    WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    d.entries = e;
    d.entryCount = n;
    return wgpuDeviceCreateBindGroupLayout(dev, &d);
}
static WGPUPipelineLayout pipe_layout(WGPUBindGroupLayout l) {
    WGPUPipelineLayoutDescriptor d = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    d.bindGroupLayouts = &l;
    d.bindGroupLayoutCount = 1;
    return wgpuDeviceCreatePipelineLayout(dev, &d);
}

static void on_scope(WGPUPopErrorScopeStatus st, WGPUErrorType type, WGPUStringView m, void *u, void *v) {
    (void)st; (void)v;
    if (type == WGPUErrorType_NoError) return;
    *(int *)u = 1;
    say(m);
}
static void watch(void) { wgpuDevicePushErrorScope(dev, WGPUErrorFilter_Validation); }
// Sets `bad` and keeps the message if anything since `watch` was wrong. The answer is there when this returns.
static void judge(int *bad) {
    WGPUPopErrorScopeCallbackInfo done = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
    done.mode = WGPUCallbackMode_AllowSpontaneous;
    done.callback = on_scope;
    done.userdata1 = bad;
    wgpuDevicePopErrorScope(dev, done);
}
static WGPUShaderModule module(const char *text, size_t n) {
    WGPUShaderSourceWGSL src = WGPU_SHADER_SOURCE_WGSL_INIT;
    src.code = (WGPUStringView){text, n};
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &src.chain;
    return wgpuDeviceCreateShaderModule(dev, &md);
}
static WGPURenderPipeline render_pipe(WGPUShaderModule m, WGPUPipelineLayout l, const char *entry, WGPUTextureFormat f) {
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = f;
    WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
    fs.module = m;
    fs.entryPoint = sv(entry);
    fs.targetCount = 1;
    fs.targets = &ct;
    WGPURenderPipelineDescriptor d = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    d.layout = l;
    d.vertex.module = m;
    d.vertex.entryPoint = sv("visual_vs");
    d.fragment = &fs;
    return wgpuDeviceCreateRenderPipeline(dev, &d);
}
static WGPUComputePipeline compute_pipe(WGPUShaderModule m, const char *entry) {
    WGPUComputePipelineDescriptor d = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
    d.layout = guard_pipes;
    d.compute.module = m;
    d.compute.entryPoint = sv(entry);
    return wgpuDeviceCreateComputePipeline(dev, &d);
}
static void drop_pipe(WGPURenderPipeline *p) {
    if (*p) { wgpuRenderPipelineRelease(*p); *p = NULL; }
}
// What every picture goes through stands in a text of its own, where no visual can reach it.
static int make_guard(void) {
    int bad = 0;
    watch();
    WGPUShaderModule m = module(guard_text, guard_n);
    judge(&bad);
    if (!bad) {
        watch();
        count_pipe = compute_pipe(m, "count_cs");
        guard_pipe = compute_pipe(m, "guard_cs");
        finish_pipe = render_pipe(m, finish_pipes, "finish_fs", FLAT);
        judge(&bad);
    }
    if (m) wgpuShaderModuleRelease(m);
    if (bad) fprintf(stderr, "earshine: the visuals' guard failed: %s\n", err);
    return !bad;
}

#ifdef _WIN32
static wchar_t library[1024];
// By its whole path: by name alone Windows would go on looking in the current folder and in PATH, where anyone may have put
// one. The calls into it then use the one that is loaded.
static int load_library(void) {
    wchar_t beside[1024];
    if (!library[0]) {
        DWORD n = GetModuleFileNameW(NULL, beside, 1000);
        if (!n || n >= 1000) return 0;
        while (n && beside[n - 1] != L'\\') n--;
        wcscpy(beside + n, L"wgpu_native.dll");
    }
    return LoadLibraryExW(library[0] ? library : beside, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32) != NULL;
}
#endif

static int open_device(void) {
    if (none) return 0;
#ifdef _WIN32
    if (!load_library()) return 0; // the file beside the program is missing; the first call would end us
#endif
    WGPUInstanceExtras ex = {.chain = {.sType = (WGPUSType)WGPUSType_InstanceExtras}};
#ifdef __APPLE__
    ex.backends = WGPUInstanceBackend_Metal;
#else
    ex.backends = WGPUInstanceBackend_Vulkan;
#endif
    WGPUInstanceDescriptor id = WGPU_INSTANCE_DESCRIPTOR_INIT;
    id.nextInChain = &ex.chain;
    if (!inst) inst = wgpuCreateInstance(&id);
    if (!inst) return 0;
    WGPURequestAdapterOptions ao = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    ao.powerPreference = WGPUPowerPreference_HighPerformance;
    WGPURequestAdapterCallbackInfo ac = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    ac.mode = WGPUCallbackMode_AllowSpontaneous;
    ac.callback = on_adapter;
    wgpuInstanceRequestAdapter(inst, &ao, ac);
    for (int i = 0; i < 5000 && !adapter; i++) { wgpuInstanceProcessEvents(inst); nap(); }
    if (!adapter) return 0;
    WGPUAdapterInfo ai = WGPU_ADAPTER_INFO_INIT;
    wgpuAdapterGetInfo(adapter, &ai);
    int soft = ai.adapterType == WGPUAdapterType_CPU;
    wgpuAdapterInfoFreeMembers(ai);
    // Drawn by the processor, it would take the time the sound needs. Only tests may, where nothing plays (release/Containerfile).
    if (soft && !getenv("ES_SOFT_CHIP")) return 0;
    WGPULimits can = WGPU_LIMITS_INIT;
    wgpuAdapterGetLimits(adapter, &can);
    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    WGPUFeatureName timing = WGPUFeatureName_TimestampQuery;
    can_time = wgpuAdapterHasFeature(adapter, timing);
    if (can_time) {
        dd.requiredFeatures = &timing;
        dd.requiredFeatureCount = 1;
    }
    dd.uncapturedErrorCallbackInfo.callback = on_error;
    dd.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
    dd.deviceLostCallbackInfo.callback = on_lost;
    WGPURequestDeviceCallbackInfo dc = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dc.mode = WGPUCallbackMode_AllowSpontaneous;
    dc.callback = on_device;
    wgpuAdapterRequestDevice(adapter, &dd, dc);
    for (int i = 0; i < 5000 && !dev; i++) { wgpuInstanceProcessEvents(inst); nap(); }
    if (!dev) return 0;
    queue = wgpuDeviceGetQueue(dev);
    tick_ns = can_time ? wgpuQueueGetTimestampPeriod(queue) : 0;

    WGPUBindGroupLayoutEntry look[8] = {takes_values(0), takes_values(1), takes_values(2), takes_picture(3), takes_picture(4), takes_picture(5), takes(6), takes_values(9)};
    look[6].sampler.type = WGPUSamplerBindingType_Filtering;
    look_layout = layout(look, 8);
    WGPUBindGroupLayoutEntry guard[4] = {takes_values(2), takes_picture(7), takes(8), takes(10)};
    guard[2].buffer.type = guard[3].buffer.type = WGPUBufferBindingType_Storage;
    for (int i = 0; i < 4; i++) guard[i].visibility = WGPUShaderStage_Compute;
    guard_layout = layout(guard, 4);
    WGPUBindGroupLayoutEntry finish[3] = {takes_values(0), takes_picture(7), takes(8)};
    finish[2].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    finish_layout = layout(finish, 3);
    look_pipes = pipe_layout(look_layout);
    guard_pipes = pipe_layout(guard_layout);
    finish_pipes = pipe_layout(finish_layout);
    if (!make_guard()) return 0;

    WGPUBufferUsage u = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    u_frame = buffer(FRAME_ROOM, u);
    u_sound = buffer(SOUND_ROOM, u);
    u_params = buffer(PARAMS_ROOM, u);
    u_script = buffer(SCRIPT_ROOM, u); // all 0: no numbers
    b_guard = buffer(GUARD_ROOM, WGPUBufferUsage_Storage); // all 0: dark, and no flash yet
    b_cells = buffer(CELLS_ROOM, WGPUBufferUsage_Storage);
    WGPUTextureUsage tu = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    t_heard = texture(ES_VIS_WIDE, ES_VIS_ROWS, WGPUTextureFormat_R16Float, tu);
    t_past = texture(ES_VIS_BANDS, ES_VIS_PAST, WGPUTextureFormat_R16Float, tu);
    v_heard = wgpuTextureCreateView(t_heard, NULL);
    v_past = wgpuTextureCreateView(t_past, NULL);
    WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sd.addressModeU = sd.addressModeV = sd.addressModeW = WGPUAddressMode_ClampToEdge;
    sd.magFilter = sd.minFilter = WGPUFilterMode_Linear;
    s_smooth = wgpuDeviceCreateSampler(dev, &sd);
    return 1;
}

static RUNS open_run(void *x) {
    (void)x;
    int ok = open_device();
    if (!ok) strcpy(err, "Visuals need a graphics card that Earshine can use.");
    atomic_store(&opening, ok ? DONE : FAILED);
    return 0;
}

uint32_t es_vis_open(uint32_t pixels, const char *guard, size_t bytes) {
    if (!es_vis_gone()) return WORKING;
    if (atomic_load(&opening) < 0) {
        err[0] = 0;
        with_pixels = pixels != 0;
        open_joined = 0;
        free(guard_text);
        guard_text = malloc(bytes ? bytes : 1);
        guard_n = guard_text ? bytes : 0;
        if (guard_n) memcpy(guard_text, guard, guard_n);
        atomic_store(&opening, WORKING);
        if (!thread_start(&open_thread, open_run)) { open_joined = 1; atomic_store(&opening, FAILED); }
    }
    int is = atomic_load(&opening);
    if (is != WORKING && !open_joined) { thread_join(open_thread); open_joined = 1; }
    is_open = is == DONE;
    return (uint32_t)is;
}

uint64_t es_vis_error(char *text, size_t room) {
    size_t n = strlen(err);
    if (n > room) n = room;
    memcpy(text, err, n);
    return n;
}

// ------------------------------------------------------------------ making a visual ready

static RUNS load_run(void *x) {
    (void)x;
    if (trial) trial_thread();
    int bad = 0;
    watch();
    WGPUShaderModule m = module(load_text, load_n);
    judge(&bad);
    if (!bad) {
        watch();
        made = render_pipe(m, look_pipes, "visual_fs", DEEP);
        judge(&bad);
        if (bad) drop_pipe(&made);
    }
    if (m) wgpuShaderModuleRelease(m);
    atomic_store(&loading, bad ? FAILED : DONE);
    return 0;
}

uint32_t es_vis_loaded(void) {
    if (atomic_load(&closing)) return 0;
    int is = atomic_load(&loading);
    if (is == WORKING || is < 0) return 0;
    if (!load_joined) {
        thread_join(load_thread);
        load_joined = 1;
        free(load_text);
        load_text = NULL;
        if (is == DONE) { drop_pipe(&use); use = made; made = NULL; fresh = 1; }
    }
    return (uint32_t)is;
}

uint32_t es_vis_load(const char *wgsl, size_t bytes) {
    if (atomic_load(&closing) || atomic_load(&loading) == WORKING) return 0;
    es_vis_loaded(); // take over the one before
    load_joined = 1;
    if (!is_open || !(load_text = malloc(bytes ? bytes : 1))) { atomic_store(&loading, FAILED); return 1; }
    memcpy(load_text, wgsl, bytes);
    load_n = bytes;
    load_joined = 0;
    atomic_store(&loading, WORKING);
    if (!thread_start(&load_thread, load_run)) { load_joined = 1; atomic_store(&loading, FAILED); }
    return 1;
}

// ------------------------------------------------------------------ drawing

// Good for what we store here: -65504 to 65504, tiny numbers become 0.
static uint16_t half(float f) {
    uint32_t b;
    if (!(f == f)) f = 0;
    if (f > 65504.f) f = 65504.f;
    if (f < -65504.f) f = -65504.f;
    memcpy(&b, &f, 4);
    int32_t e = (int32_t)((b >> 23) & 255) - 112;
    if (e <= 0) return 0;
    return (uint16_t)((b >> 16 & 0x8000) | ((uint32_t)e << 10) | (b >> 13 & 0x3ff));
}
static void put(WGPUTexture t, const float *from, size_t n, uint32_t w, uint32_t h) {
    static uint16_t to[ES_VIS_BANDS * ES_VIS_PAST + ES_VIS_WIDE * ES_VIS_ROWS];
    if (n != (size_t)w * h) return;
    for (size_t i = 0; i < n; i++) to[i] = half(from[i]);
    WGPUTexelCopyTextureInfo into = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    into.texture = t;
    WGPUTexelCopyBufferLayout l = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    l.bytesPerRow = w * 2;
    l.rowsPerImage = h;
    WGPUExtent3D size = {w, h, 1};
    wgpuQueueWriteTexture(queue, &into, to, n * 2, &l, &size);
}
void es_vis_sound(const float *heard, size_t heard_n, const float *past, size_t past_n) {
    if (!is_open || atomic_load(&lost)) return;
    put(t_heard, heard, heard_n, ES_VIS_WIDE, ES_VIS_ROWS);
    put(t_past, past, past_n, ES_VIS_BANDS, ES_VIS_PAST);
}

void es_vis_script(const float *numbers, size_t n) {
    if (!is_open || atomic_load(&lost)) return;
    if (n > ES_VIS_NUMBERS) n = ES_VIS_NUMBERS;
    int32_t size[4] = {(int32_t)n, 0, 0, 0};
    wgpuQueueWriteBuffer(queue, u_script, 0, size, sizeof size);
    if (n) wgpuQueueWriteBuffer(queue, u_script, sizeof size, numbers, n * sizeof *numbers);
}

static void drop_buffer(WGPUBuffer *b) {
    if (*b) { wgpuBufferDestroy(*b); wgpuBufferRelease(*b); *b = NULL; }
}
static void drop_view(WGPUTextureView *v) {
    if (*v) { wgpuTextureViewRelease(*v); *v = NULL; }
}
static void drop_texture(WGPUTexture *t) {
    if (*t) { wgpuTextureRelease(*t); *t = NULL; } // not destroyed: the window or a picture in work may still read it
}
static void drop_group(WGPUBindGroup *g) {
    if (*g) { wgpuBindGroupRelease(*g); *g = NULL; }
}

static void shot_free(Shot *s) {
    drop_view(&s->view);
    drop_texture(&s->tex);
    drop_buffer(&s->bytes);
    drop_buffer(&s->stamps_there);
    drop_buffer(&s->stamps_here);
    if (s->stamps) wgpuQuerySetRelease(s->stamps);
    free(s);
}
static Shot *shot_new(uint32_t w, uint32_t h) {
    Shot *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->w = w;
    s->h = h;
    s->stride = (w * 4 + 255) & ~255u;
    s->tex = texture(w, h, SEEN, WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding | (with_pixels ? WGPUTextureUsage_CopySrc : 0));
    WGPUTextureViewDescriptor as = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    as.format = FLAT;
    s->view = wgpuTextureCreateView(s->tex, &as);
    if (with_pixels) s->bytes = buffer((uint64_t)s->stride * h, WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead);
    if (can_time) {
        WGPUQuerySetDescriptor q = WGPU_QUERY_SET_DESCRIPTOR_INIT;
        q.type = WGPUQueryType_Timestamp;
        q.count = 2;
        s->stamps = wgpuDeviceCreateQuerySet(dev, &q);
        s->stamps_there = buffer(16, WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc);
        s->stamps_here = buffer(16, WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead);
    }
    return s;
}
static void shot_leave(Shot **at) {
    Shot *s = *at;
    *at = NULL;
    if (!s) return;
    if (s->waits) s->orphan = 1;
    else shot_free(s);
}

static void answered(Shot *s) {
    sent_out--;
    if (--s->waits) return;
    if (s->orphan) { shot_free(s); return; }
    s->state = READY;
}
static void on_done(WGPUQueueWorkDoneStatus st, WGPUStringView m, void *u, void *v) {
    (void)st; (void)m; (void)v;
    Shot *s = u;
    if (!s->took) s->took = now_ns() - s->sent; // the chip's own word, when it comes, is better
    answered(s);
}
static void on_stamps(WGPUMapAsyncStatus st, WGPUStringView m, void *u, void *v) {
    (void)m; (void)v;
    Shot *s = u;
    if (st == WGPUMapAsyncStatus_Success) {
        const uint64_t *t = wgpuBufferGetConstMappedRange(s->stamps_here, 0, 16);
        if (t && t[0] && t[1] > t[0]) s->took = (uint64_t)((double)(t[1] - t[0]) * (double)tick_ns);
        wgpuBufferUnmap(s->stamps_here);
    }
    answered(s);
}
static void on_bytes(WGPUMapAsyncStatus st, WGPUStringView m, void *u, void *v) {
    (void)m; (void)v;
    Shot *s = u;
    if (st != WGPUMapAsyncStatus_Success) atomic_store(&lost, 1);
    answered(s);
}
static void read_back(Shot *s, WGPUBuffer b, uint64_t n, WGPUBufferMapCallback then) {
    WGPUBufferMapCallbackInfo i = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    i.mode = WGPUCallbackMode_AllowSpontaneous;
    i.callback = then;
    i.userdata1 = s;
    s->waits++;
    sent_out++;
    wgpuBufferMapAsync(b, WGPUMapMode_Read, 0, n, i);
}

static WGPUBindGroup look_reading(WGPUTextureView before) {
    WGPUBindGroupEntry e[8];
    for (uint32_t i = 0; i < 8; i++) { e[i] = (WGPUBindGroupEntry)WGPU_BIND_GROUP_ENTRY_INIT; e[i].binding = i; }
    e[0].buffer = u_frame; e[0].size = FRAME_ROOM;
    e[1].buffer = u_params; e[1].size = PARAMS_ROOM;
    e[2].buffer = u_sound; e[2].size = SOUND_ROOM;
    e[3].textureView = v_heard;
    e[4].textureView = v_past;
    e[5].textureView = before;
    e[6].sampler = s_smooth;
    e[7].binding = 9; e[7].buffer = u_script; e[7].size = SCRIPT_ROOM;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = look_layout;
    d.entries = e;
    d.entryCount = 8;
    return wgpuDeviceCreateBindGroup(dev, &d);
}
static WGPUBindGroupEntry gives(uint32_t at) {
    WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
    e.binding = at;
    return e;
}
static WGPUBindGroup guard_reading(WGPUTextureView picture) {
    WGPUBindGroupEntry e[4] = {gives(2), gives(7), gives(8), gives(10)};
    e[0].buffer = u_sound; e[0].size = SOUND_ROOM;
    e[1].textureView = picture;
    e[2].buffer = b_guard; e[2].size = GUARD_ROOM;
    e[3].buffer = b_cells; e[3].size = CELLS_ROOM;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = guard_layout;
    d.entries = e;
    d.entryCount = 4;
    return wgpuDeviceCreateBindGroup(dev, &d);
}
static WGPUBindGroup finish_reading(WGPUTextureView picture) {
    WGPUBindGroupEntry e[3] = {gives(0), gives(7), gives(8)};
    e[0].buffer = u_frame; e[0].size = FRAME_ROOM;
    e[1].textureView = picture;
    e[2].buffer = b_guard; e[2].size = GUARD_ROOM;
    WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    d.layout = finish_layout;
    d.entries = e;
    d.entryCount = 3;
    return wgpuDeviceCreateBindGroup(dev, &d);
}

static void drop_deep(void) {
    for (int i = 0; i < 2; i++) {
        drop_group(&look_group[i]);
        drop_group(&guard_group[i]);
        drop_group(&finish_group[i]);
        drop_view(&deep_view[i]);
        drop_texture(&deep[i]);
    }
}
static void resize(uint32_t w, uint32_t h) {
    drop_view(&carry);
    if (deep_view[deep_at]) { carry = deep_view[deep_at]; deep_view[deep_at] = NULL; } // the new size goes on from the old picture
    drop_deep();
    for (int i = 0; i < 2; i++) {
        deep[i] = texture(w, h, DEEP, WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding);
        deep_view[i] = wgpuTextureCreateView(deep[i], NULL);
    }
    for (int i = 0; i < 2; i++) {
        look_group[i] = look_reading(deep_view[1 - i]);
        guard_group[i] = guard_reading(deep_view[i]);
        finish_group[i] = finish_reading(deep_view[i]);
    }
    deep_w = w;
    deep_h = h;
    for (int i = 0; i < 3; i++) { shot_leave(&shots[i]); shots[i] = shot_new(w, h); }
}

static void pass(WGPUCommandEncoder ce, WGPUTextureView into, WGPURenderPipeline p, WGPUBindGroup g, WGPUPassTimestampWrites *stamps) {
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = into;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = (WGPUColor){0, 0, 0, 1};
    WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    d.colorAttachmentCount = 1;
    d.colorAttachments = &ca;
    d.timestampWrites = stamps;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(ce, &d);
    wgpuRenderPassEncoderSetPipeline(rp, p);
    wgpuRenderPassEncoderSetBindGroup(rp, 0, g, 0, NULL);
    wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
}
static void wipe(WGPUCommandEncoder ce, WGPUTextureView it) {
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = it;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = (WGPUColor){0, 0, 0, 0};
    WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    d.colorAttachmentCount = 1;
    d.colorAttachments = &ca;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(ce, &d);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
}
static void guard(WGPUCommandEncoder ce, WGPUBindGroup g) {
    WGPUComputePassEncoder cp = wgpuCommandEncoderBeginComputePass(ce, NULL);
    wgpuComputePassEncoderSetBindGroup(cp, 0, g, 0, NULL);
    wgpuComputePassEncoderSetPipeline(cp, count_pipe);
    wgpuComputePassEncoderDispatchWorkgroups(cp, CELLS_WIDE, CELLS_HIGH, 1);
    wgpuComputePassEncoderSetPipeline(cp, guard_pipe);
    wgpuComputePassEncoderDispatchWorkgroups(cp, 1, 1, 1);
    wgpuComputePassEncoderEnd(cp);
    wgpuComputePassEncoderRelease(cp);
}
static void values(WGPUBuffer b, const uint8_t *from, size_t n, size_t room) {
    if (n > room) n = room;
    if (n) wgpuQueueWriteBuffer(queue, b, 0, from, n & ~(size_t)3);
}

// Takes in what the chip has answered. 0 when there is nothing to go on with.
static int listen(void) {
    if (atomic_load(&stuck)) return 0;
    wgpuDevicePoll(dev, 0, NULL);
    return !atomic_load(&lost);
}

uint32_t es_vis_draw(uint32_t w, uint32_t h, const uint8_t *frame, size_t frame_n, const uint8_t *sound, size_t sound_n,
                     const uint8_t *params, size_t params_n, uint64_t tag) {
    if (!is_open || atomic_load(&lost) || !w || !h || w > 8192 || h > 8192) return 0;
    if (!use) return 0;
    if (!listen()) return 0;
    if (w != deep_w || h != deep_h) resize(w, h);
    Shot *s = NULL;
    for (int i = 0; i < 3 && !s; i++) if (shots[i] && shots[i]->state == FREE) s = shots[i];
    if (!s) return 0;
    values(u_frame, frame, frame_n, FRAME_ROOM);
    values(u_sound, sound, sound_n, SOUND_ROOM);
    values(u_params, params, params_n, PARAMS_ROOM);

    int into = 1 - deep_at;
    if (fresh) drop_view(&carry);
    WGPUBindGroup first = carry ? look_reading(carry) : NULL;
    WGPUPassTimestampWrites begin = WGPU_PASS_TIMESTAMP_WRITES_INIT, end = WGPU_PASS_TIMESTAMP_WRITES_INIT;
    begin.querySet = end.querySet = s->stamps;
    begin.beginningOfPassWriteIndex = 0;
    end.endOfPassWriteIndex = 1;
    WGPUCommandEncoder ce = wgpuDeviceCreateCommandEncoder(dev, NULL);
    if (fresh) wipe(ce, deep_view[deep_at]);
    fresh = 0;
    pass(ce, deep_view[into], use, first ? first : look_group[into], s->stamps ? &begin : NULL);
    guard(ce, guard_group[into]);
    pass(ce, s->view, finish_pipe, finish_group[into], s->stamps ? &end : NULL);
    if (s->stamps) {
        wgpuCommandEncoderResolveQuerySet(ce, s->stamps, 0, 2, s->stamps_there, 0);
        wgpuCommandEncoderCopyBufferToBuffer(ce, s->stamps_there, 0, s->stamps_here, 0, 16);
    }
    if (with_pixels) {
        WGPUTexelCopyTextureInfo from = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        from.texture = s->tex;
        WGPUTexelCopyBufferInfo to = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        to.buffer = s->bytes;
        to.layout.bytesPerRow = s->stride;
        to.layout.rowsPerImage = h;
        WGPUExtent3D size = {w, h, 1};
        wgpuCommandEncoderCopyTextureToBuffer(ce, &from, &to, &size);
    }
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(ce, NULL);
    wgpuCommandEncoderRelease(ce);
    s->tag = tag;
    s->serial = ++serial;
    s->sent = now_ns();
    s->took = 0;
    s->state = BUSY;
    sent_out++;
    s->waits = 1; // so that an answer that comes at once does not finish it too early
    wgpuQueueSubmit(queue, 1, &cb);
    wgpuCommandBufferRelease(cb);
    WGPUQueueWorkDoneCallbackInfo di = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    di.mode = WGPUCallbackMode_AllowSpontaneous;
    di.callback = on_done;
    di.userdata1 = s;
    s->waits++;
    sent_out++;
    wgpuQueueOnSubmittedWorkDone(queue, di);
    if (s->stamps) read_back(s, s->stamps_here, 16, on_stamps);
    if (with_pixels) read_back(s, s->bytes, (uint64_t)s->stride * h, on_bytes);
    answered(s);
    drop_group(&first);
    drop_view(&carry);
    deep_at = into;
    return 1;
}

static void hand_back(Shot *s) {
    if (s->bytes && s->state >= READY && s->state != RETIRED) wgpuBufferUnmap(s->bytes);
    s->state = FREE;
}

uint64_t es_vis_newest(uint64_t *tag, uint32_t *w, uint32_t *h, uint64_t *took_ns) {
    if (!is_open || atomic_load(&lost)) return 0;
    if (!listen()) return 0;
    Shot *best = NULL;
    for (int i = 0; i < 3; i++) if (shots[i] && shots[i]->state == READY && (!best || shots[i]->serial > best->serial)) best = shots[i];
    if (!best) return 0;
    for (int i = 0; i < 3; i++) {
        Shot *s = shots[i];
        if (!s || s == best) continue;
        if (s->state == READY || s->state == RETIRED) hand_back(s); // overtaken, or off the screen for long enough
        else if (s->state == SHOWN && with_pixels) hand_back(s);    // its bytes were never fetched
        else if (s->state == SHOWN) s->state = RETIRED;
    }
    best->state = SHOWN;
    *tag = best->tag;
    *w = best->w;
    *h = best->h;
    *took_ns = best->took;
#ifdef __APPLE__
    if (!with_pixels) return (uint64_t)(uintptr_t)wgpuTextureGetNativeMetalTexture(best->tex);
#endif
    return 1;
}

uint64_t es_vis_pixels(uint8_t *rgba, size_t bytes) {
    if (!is_open || !with_pixels) return 0;
    for (int i = 0; i < 3; i++) {
        Shot *s = shots[i];
        if (!s || s->state != SHOWN) continue;
        size_t row = (size_t)s->w * 4;
        const uint8_t *from = bytes >= row * s->h ? wgpuBufferGetConstMappedRange(s->bytes, 0, (size_t)s->stride * s->h) : NULL;
        if (from) for (uint32_t y = 0; y < s->h; y++) memcpy(rgba + y * row, from + (size_t)y * s->stride, row);
        hand_back(s);
        return from ? row * s->h : 0;
    }
    return 0;
}

uint32_t es_vis_lost(void) { return !atomic_load(&closing) && atomic_load(&lost); }

#define GIVE_UP_NS 10000000000u
#define GONE_NS 1000000000u // a chip that is lost answers soon, or never

// What the chip still has to answer is waited for here, on a thread of its own: a picture can take seconds, and some never come.
static RUNS close_run(void *x) {
    (void)x;
    if (!open_joined) { thread_join(open_thread); open_joined = 1; }
    if (!load_joined) { thread_join(load_thread); load_joined = 1; }
    free(load_text);
    load_text = NULL;
    int back = 1;
    if (dev) {
        uint64_t began = now_ns();
        while (atomic_load(&stuck) || sent_out > 0) {
            if (!atomic_load(&stuck)) wgpuDevicePoll(dev, 0, NULL);
            uint64_t took = now_ns() - began;
            if (took > (atomic_load(&lost) ? GONE_NS : GIVE_UP_NS)) { back = 0; break; }
            nap();
        }
    }
    // What the chip may still be working on must not be taken from it: the library would end the program. Then all of it stays
    // where it is, and the next one is opened beside it.
    if (dev && back) {
        for (int i = 0; i < 3; i++) shot_leave(&shots[i]);
        drop_pipe(&use);
        drop_pipe(&made);
        drop_pipe(&finish_pipe);
        if (count_pipe) wgpuComputePipelineRelease(count_pipe);
        if (guard_pipe) wgpuComputePipelineRelease(guard_pipe);
        drop_view(&carry);
        drop_deep();
        drop_view(&v_heard);
        drop_view(&v_past);
        drop_texture(&t_heard);
        drop_texture(&t_past);
        if (s_smooth) wgpuSamplerRelease(s_smooth);
        drop_buffer(&u_frame);
        drop_buffer(&u_sound);
        drop_buffer(&u_params);
        drop_buffer(&u_script);
        drop_buffer(&b_guard);
        drop_buffer(&b_cells);
        if (look_pipes) wgpuPipelineLayoutRelease(look_pipes);
        if (guard_pipes) wgpuPipelineLayoutRelease(guard_pipes);
        if (finish_pipes) wgpuPipelineLayoutRelease(finish_pipes);
        if (look_layout) wgpuBindGroupLayoutRelease(look_layout);
        if (guard_layout) wgpuBindGroupLayoutRelease(guard_layout);
        if (finish_layout) wgpuBindGroupLayoutRelease(finish_layout);
        wgpuQueueRelease(queue);
        wgpuDeviceRelease(dev);
    }
    // The way to the driver stays open, and the next one takes it. When it is closed while the computer is busy, NVIDIA's driver on
    // Windows still begins a thread of its own, finds nothing there any more, and ends the program.
    // One that led to no graphics card, or to one that never answers, is left where it is: the next one looks afresh.
    if (back && adapter) wgpuAdapterRelease(adapter); else inst = NULL;
    for (int i = 0; i < 3; i++) shots[i] = NULL;
    for (int i = 0; i < 2; i++) { deep[i] = NULL; deep_view[i] = NULL; look_group[i] = guard_group[i] = finish_group[i] = NULL; }
    use = made = finish_pipe = NULL;
    count_pipe = guard_pipe = NULL;
    carry = v_heard = v_past = NULL;
    t_heard = t_past = NULL;
    u_frame = u_sound = u_params = u_script = b_guard = b_cells = NULL;
    s_smooth = NULL;
    look_pipes = guard_pipes = finish_pipes = NULL;
    look_layout = guard_layout = finish_layout = NULL;
    queue = NULL;
    dev = NULL;
    adapter = NULL;
    sent_out = 0;
    deep_w = deep_h = 0;
    deep_at = 0;
    atomic_store(&closing, 2);
    return 0;
}

uint32_t es_vis_gone(void) {
    if (atomic_load(&closing) == 1) return 0;
    if (atomic_load(&closing) == 2) {
        if (close_threaded) thread_join(close_thread);
        atomic_store(&opening, -1);
        atomic_store(&loading, -1);
        atomic_store(&lost, 0);
        atomic_store(&closing, 0);
    }
    return 1;
}

void es_vis_close(void) {
    if (!es_vis_gone() || atomic_load(&opening) < 0) return;
    is_open = 0;
    atomic_store(&closing, 1);
    close_threaded = thread_start(&close_thread, close_run);
    if (!close_threaded) close_run(NULL);
}

void es_vis_leave(uint32_t code) {
    fflush(NULL);
    leave((int)code);
}

void es_vis_library(const uint8_t *path, size_t bytes) {
#ifdef _WIN32
    int n = bytes && bytes < 1000 ? MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)bytes, library, 1000) : 0;
    library[n] = 0;
#else
    (void)path, (void)bytes;
#endif
}
void es_vis_fake_none(uint32_t on) { none = on != 0; }
void es_vis_fake_lost(void) { atomic_store(&lost, 1); }
void es_vis_fake_stuck(uint32_t on) { atomic_store(&stuck, on != 0); }
void es_vis_fake_reset(void) { if (is_open) wgpuDeviceDestroy(dev); }
