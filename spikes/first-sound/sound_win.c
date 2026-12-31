// THROWAWAY SPIKE. Windows sound: WASAPI out, Media Foundation to decode.
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <audioclient.h>
#include <avrt.h>
#include <dxgi1_4.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmdeviceapi.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port.h"

#define RATE 48000

static const GUID kEnumClass = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID kEnum = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const GUID kClient = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const GUID kRender = {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};
static const GUID kClock = {0xCD63314F, 0x3FBA, 0x4A1B, {0x81, 0x2C, 0xEF, 0x96, 0x35, 0x87, 0x28, 0xE7}};

uint64_t now_ns(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    uint64_t q = (uint64_t)c.QuadPart, hz = (uint64_t)f.QuadPart;
    return q / hz * 1000000000u + q % hz * 1000000000u / hz;
}
void nap_ms(uint32_t ms) { Sleep(ms); }

typedef struct {
    IMFSourceReader *reader;
    float *left; // decoded but not yet asked for
    uint32_t have, at, cap;
    int done;
} Song;

void song_close(void *p) {
    Song *s = p;
    if (!s) return;
    if (s->reader) IMFSourceReader_Release(s->reader);
    free(s->left);
    free(s);
}
void *song_open(const char *path, uint32_t rate, uint64_t *frames) {
    static int started;
    if (!started++) { CoInitializeEx(NULL, COINIT_MULTITHREADED); MFStartup(MF_VERSION, MFSTARTUP_LITE); }
    wchar_t wide[1024];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024)) return NULL;
    Song *s = calloc(1, sizeof *s);
    IMFMediaType *t = NULL;
    if (FAILED(MFCreateSourceReaderFromURL(wide, NULL, &s->reader))) goto bad;
    const DWORD one = (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    IMFSourceReader_SetStreamSelection(s->reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    IMFSourceReader_SetStreamSelection(s->reader, one, TRUE);
    if (FAILED(MFCreateMediaType(&t))) goto bad;
    IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFAudioFormat_Float);
    IMFMediaType_SetUINT32(t, &MF_MT_AUDIO_NUM_CHANNELS, 2);
    IMFMediaType_SetUINT32(t, &MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
    IMFMediaType_SetUINT32(t, &MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
    IMFMediaType_SetUINT32(t, &MF_MT_AUDIO_BLOCK_ALIGNMENT, 8);
    IMFMediaType_SetUINT32(t, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * 8);
    HRESULT hr = IMFSourceReader_SetCurrentMediaType(s->reader, one, NULL, t);
    IMFMediaType_Release(t);
    if (FAILED(hr)) goto bad;
    PROPVARIANT v;
    PropVariantInit(&v);
    *frames = 0;
    if (SUCCEEDED(IMFSourceReader_GetPresentationAttribute(s->reader, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &v)))
        *frames = (uint64_t)((double)v.uhVal.QuadPart / 1e7 * rate);
    return s;
bad:
    song_close(s);
    return NULL;
}
uint64_t song_read(void *p, float *dst, uint32_t want) {
    Song *s = p;
    uint32_t got = 0;
    while (got < want) {
        if (s->have) {
            uint32_t n = s->have < want - got ? s->have : want - got;
            memcpy(dst + got * 2, s->left + s->at * 2, n * 8);
            s->at += n; s->have -= n; got += n;
            continue;
        }
        if (s->done) break;
        DWORD flags = 0;
        IMFSample *smp = NULL;
        if (FAILED(IMFSourceReader_ReadSample(s->reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, NULL, &flags, NULL, &smp))) break;
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) s->done = 1;
        if (!smp) continue;
        IMFMediaBuffer *b = NULL;
        if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(smp, &b))) {
            BYTE *data;
            DWORD len;
            if (SUCCEEDED(IMFMediaBuffer_Lock(b, &data, NULL, &len))) {
                if (len / 8 > s->cap) { s->cap = len / 8; free(s->left); s->left = malloc((size_t)s->cap * 8); }
                memcpy(s->left, data, len / 8 * 8);
                s->have = len / 8;
                s->at = 0;
                IMFMediaBuffer_Unlock(b);
            }
            IMFMediaBuffer_Release(b);
        }
        IMFSample_Release(smp);
    }
    return got;
}

static IAudioClient *client;
static IAudioRenderClient *render;
static IAudioClock *audio_clock;
static HANDLE wake, thread;
static volatile LONG stopping;
static UINT32 room;
static UINT64 clock_hz;

static DWORD WINAPI pump(void *u) {
    (void)u;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    DWORD task = 0;
    HANDLE pro = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task);
    uint64_t written = 0;
    while (!stopping) {
        UINT32 pad;
        if (SUCCEEDED(IAudioClient_GetCurrentPadding(client, &pad)) && pad < room) {
            UINT32 n = room - pad;
            BYTE *out;
            if (SUCCEEDED(IAudioRenderClient_GetBuffer(render, n, &out))) {
                UINT64 pos = 0, qpc = 0; // qpc is in 100 ns units, on the same counter as now_ns
                double heard = (double)now_ns() + (double)pad * 1e9 / RATE;
                if (IAudioClock_GetPosition(audio_clock, &pos, &qpc) == S_OK && pos)
                    heard = (double)qpc * 100 + ((double)written / RATE - (double)pos / (double)clock_hz) * 1e9;
                core_render((float *)out, n, (uint64_t)heard);
                IAudioRenderClient_ReleaseBuffer(render, n, 0);
                written += n;
            }
        }
        WaitForSingleObject(wake, 200);
    }
    if (pro) AvRevertMmThreadCharacteristics(pro);
    CoUninitialize();
    return 0;
}

uint32_t dev_open(void) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMMDeviceEnumerator *all = NULL;
    IMMDevice *dev = NULL;
    if (FAILED(CoCreateInstance(&kEnumClass, NULL, CLSCTX_ALL, &kEnum, (void **)&all))) return 0;
    HRESULT hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(all, eRender, eConsole, &dev);
    IMMDeviceEnumerator_Release(all);
    if (FAILED(hr)) return 0;
    hr = IMMDevice_Activate(dev, &kClient, CLSCTX_ALL, NULL, (void **)&client);
    IMMDevice_Release(dev);
    if (FAILED(hr)) return 0;
    WAVEFORMATEX f = {WAVE_FORMAT_IEEE_FLOAT, 2, RATE, RATE * 8, 8, 32, 0};
    DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if (FAILED(IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &f, NULL))) return 0;
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (FAILED(IAudioClient_SetEventHandle(client, wake)) || FAILED(IAudioClient_GetBufferSize(client, &room))) return 0;
    if (FAILED(IAudioClient_GetService(client, &kRender, (void **)&render)) || FAILED(IAudioClient_GetService(client, &kClock, (void **)&audio_clock))) return 0;
    return SUCCEEDED(IAudioClock_GetFrequency(audio_clock, &clock_hz)) ? RATE : 0;
}
int dev_start(void) {
    thread = CreateThread(NULL, 0, pump, NULL, 0, NULL);
    return thread && SUCCEEDED(IAudioClient_Start(client));
}
void dev_stop(void) {
    InterlockedExchange(&stopping, 1);
    SetEvent(wake);
    WaitForSingleObject(thread, 1000);
    IAudioClient_Stop(client);
}
void dev_describe(char *dst, size_t cap) { snprintf(dst, cap, "WASAPI shared, buffer %u frames", room); }

Mem mem_now(void) {
    Mem r = {0};
    PROCESS_MEMORY_COUNTERS_EX2 m = {.cb = sizeof m};
    K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&m, sizeof m);
    r.used = (double)m.PrivateWorkingSetSize / 1048576; // what Task Manager shows
    r.reserved = (double)m.PrivateUsage / 1048576;
    IDXGIFactory4 *f = NULL;
    IDXGIAdapter1 *a = NULL;
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory4, (void **)&f))) return r;
    for (UINT i = 0; IDXGIFactory4_EnumAdapters1(f, i, &a) == S_OK; i++) {
        IDXGIAdapter3 *a3 = NULL;
        if (SUCCEEDED(IDXGIAdapter1_QueryInterface(a, &IID_IDXGIAdapter3, (void **)&a3))) {
            DXGI_QUERY_VIDEO_MEMORY_INFO v;
            if (SUCCEEDED(IDXGIAdapter3_QueryVideoMemoryInfo(a3, 0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &v))) r.gpu += (double)v.CurrentUsage / 1048576;
            if (SUCCEEDED(IDXGIAdapter3_QueryVideoMemoryInfo(a3, 0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &v))) r.gpu_shared += (double)v.CurrentUsage / 1048576;
            IDXGIAdapter3_Release(a3);
        }
        IDXGIAdapter1_Release(a);
    }
    IDXGIFactory4_Release(f);
    return r;
}

static double seconds(FILETIME t) { return (double)(((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime) / 1e7; }
void usage(double *cpu_s, double *mem_mb, double *up_s) {
    FILETIME born, gone, kernel, user, now;
    GetProcessTimes(GetCurrentProcess(), &born, &gone, &kernel, &user);
    GetSystemTimePreciseAsFileTime(&now);
    *cpu_s = seconds(kernel) + seconds(user);
    *mem_mb = mem_now().used;
    *up_s = seconds(now) - seconds(born);
}
