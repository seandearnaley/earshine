// macOS: decoding with AudioToolbox, output through Core Audio.
#include "engine.h"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <libproc.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

struct Dec { ExtAudioFileRef file; uint32_t channels; };

void dec_close(Dec *d) {
    if (d->file) ExtAudioFileDispose(d->file);
    free(d);
}

const char *dec_lacks(void) { return NULL; }

Dec *dec_open(const char *path, int all, DecInfo *info) {
    Dec *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    OSStatus st = url ? ExtAudioFileOpenURL(url, &d->file) : -1;
    if (url) CFRelease(url);
    AudioStreamBasicDescription in;
    UInt32 size = sizeof in;
    if (st || ExtAudioFileGetProperty(d->file, kExtAudioFileProperty_FileDataFormat, &size, &in) || !in.mChannelsPerFrame) goto bad;
    // Apple cuts a stereo MP3 exactly and a mono one not at all; then it has no table. M4A it cuts by the edit list, whose
    // length is rounded, so there we ask for everything.
    AudioFilePacketTableInfo cut;
    size = sizeof cut;
    int table = !ExtAudioFileGetProperty(d->file, kExtAudioFileProperty_PacketTable, &size, &cut);
    int whole = in.mFormatID == kAudioFormatMPEGLayer3 && !table;
    if (all && in.mFormatID != kAudioFormatMPEGLayer3 && table) {
        cut.mNumberValidFrames += cut.mPrimingFrames + cut.mRemainderFrames;
        cut.mPrimingFrames = cut.mRemainderFrames = 0;
        whole = !ExtAudioFileSetProperty(d->file, kExtAudioFileProperty_PacketTable, sizeof cut, &cut);
    }
    d->channels = in.mChannelsPerFrame < 8 ? in.mChannelsPerFrame : 8;
    UInt32 bytes = 4 * d->channels;
    AudioStreamBasicDescription out = {in.mSampleRate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, bytes, 1, bytes, d->channels, 32, 0};
    if (ExtAudioFileSetProperty(d->file, kExtAudioFileProperty_ClientDataFormat, sizeof out, &out)) goto bad;
    if (d->channels > 2) {
        static const AudioChannelLayoutTag order[] = {[3] = kAudioChannelLayoutTag_MPEG_3_0_A, [4] = kAudioChannelLayoutTag_Quadraphonic,
            [5] = kAudioChannelLayoutTag_WAVE_5_0_B, [6] = kAudioChannelLayoutTag_WAVE_5_1_B, [7] = kAudioChannelLayoutTag_WAVE_6_1, [8] = kAudioChannelLayoutTag_WAVE_7_1};
        AudioChannelLayout layout = {.mChannelLayoutTag = order[d->channels]};
        // Refused when the file does not say what its channels are; then its own order stands.
        ExtAudioFileSetProperty(d->file, kExtAudioFileProperty_ClientChannelLayout, sizeof layout, &layout);
    }
    SInt64 frames = 0;
    size = sizeof frames;
    ExtAudioFileGetProperty(d->file, kExtAudioFileProperty_FileLengthFrames, &size, &frames);
    // The 529 frames every MP3 decoder is late by are gone either way.
    *info = (DecInfo){(uint32_t)in.mSampleRate, d->channels, frames > 0 ? (uint64_t)frames : 0, !whole, in.mFormatID == kAudioFormatMPEGLayer3 ? 529 : 0};
    return d;
bad:
    dec_close(d);
    return NULL;
}

size_t dec_read(Dec *d, float *dst, size_t frames) {
    AudioBufferList list = {1, {{d->channels, (UInt32)(frames * d->channels * 4), dst}}};
    UInt32 n = (UInt32)frames;
    return ExtAudioFileRead(d->file, &n, &list) ? 0 : n;
}

int dec_seek(Dec *d, uint64_t frame) { return ExtAudioFileSeek(d->file, (SInt64)frame) == 0; }

// ------------------------------------------------------------------ output

static AudioUnit out;
static AudioDeviceID device;
static double device_rate;
static uint64_t delay_ns;  // from the moment macOS hands sound to the device until it is heard
static mach_timebase_info_data_t ticks;

static const AudioObjectPropertyAddress default_device = {kAudioHardwarePropertyDefaultOutputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
static const AudioObjectPropertyAddress nominal_rate = {kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};

static OSStatus fill(void *u, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *ts, UInt32 bus, UInt32 n, AudioBufferList *io) {
    (void)u, (void)flags, (void)bus;
    uint64_t at = ts->mFlags & kAudioTimeStampHostTimeValid ? ts->mHostTime * ticks.numer / ticks.denom : now_ns();
    render(io->mBuffers[0].mData, n, at + delay_ns);
    return noErr;
}

static OSStatus on_change(AudioObjectID o, UInt32 n, const AudioObjectPropertyAddress *a, void *u) {
    (void)o, (void)n, (void)a, (void)u;
    out_changed();
    return noErr;
}

static AudioDeviceID current_device(double *hz) {
    AudioDeviceID d = kAudioObjectUnknown;
    UInt32 size = sizeof d;
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &default_device, 0, NULL, &size, &d) != noErr) return kAudioObjectUnknown;
    size = sizeof *hz;
    *hz = 0;
    if (d != kAudioObjectUnknown) AudioObjectGetPropertyData(d, &nominal_rate, 0, NULL, &size, hz);
    return *hz >= 1 ? d : kAudioObjectUnknown;
}

static uint32_t number(AudioObjectID o, AudioObjectPropertySelector what, AudioObjectPropertyScope scope) {
    AudioObjectPropertyAddress a = {what, scope, kAudioObjectPropertyElementMain};
    UInt32 v = 0, size = sizeof v;
    return AudioObjectGetPropertyData(o, &a, 0, NULL, &size, &v) == noErr ? v : 0;
}

uint32_t sys_open(void) {
    static int listening;
    mach_timebase_info(&ticks);
    if (!listening) listening = AudioObjectAddPropertyListener(kAudioObjectSystemObject, &default_device, on_change, NULL) == noErr;
    device = current_device(&device_rate);
    if (device == kAudioObjectUnknown) return 0;
    AudioObjectAddPropertyListener(device, &nominal_rate, on_change, NULL);
    double delay = number(device, kAudioDevicePropertyLatency, kAudioObjectPropertyScopeOutput);
    AudioObjectPropertyAddress a = {kAudioDevicePropertyStreams, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
    AudioStreamID stream;
    UInt32 size = sizeof stream;  // the first is enough
    AudioObjectGetPropertyData(device, &a, 0, NULL, &size, &stream);
    if (size == sizeof stream) delay += number(stream, kAudioStreamPropertyLatency, kAudioObjectPropertyScopeGlobal);
    delay_ns = (uint64_t)(delay * 1e9 / device_rate);

    AudioComponentDescription kind = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent c = AudioComponentFindNext(NULL, &kind);
    if (!c || AudioComponentInstanceNew(c, &out) != noErr) return 0;
    AudioStreamBasicDescription f = {device_rate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, 8, 1, 8, 2, 32, 0};
    AURenderCallbackStruct cb = {fill, NULL};
    if (AudioUnitSetProperty(out, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof f) != noErr) return 0;
    if (AudioUnitSetProperty(out, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &cb, sizeof cb) != noErr) return 0;
    return AudioUnitInitialize(out) == noErr ? (uint32_t)(device_rate + 0.5) : 0;
}

int sys_start(void) { return AudioOutputUnitStart(out) == noErr; }

void sys_close(void) {
    if (device != kAudioObjectUnknown) AudioObjectRemovePropertyListener(device, &nominal_rate, on_change, NULL);
    device = kAudioObjectUnknown;
    if (!out) return;
    AudioOutputUnitStop(out);
    AudioComponentInstanceDispose(out);
    out = NULL;
}

int sys_same(void) {
    double hz;
    return out && current_device(&hz) == device && hz == device_rate;
}

// ------------------------------------------------------------------ what it costs

uint64_t es_use_memory(void) {
    task_vm_info_data_t v;
    mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    return task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&v, &n) == KERN_SUCCESS ? v.phys_footprint : 0;
}

uint64_t es_use_age(void) {
    struct proc_bsdinfo p;
    if (proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, &p, sizeof p) != sizeof p) return 0;
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return ((uint64_t)t.tv_sec - p.pbi_start_tvsec) * 1000000000u + (uint64_t)t.tv_nsec - p.pbi_start_tvusec * 1000u;
}
