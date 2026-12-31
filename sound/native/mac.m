// macOS: decoding with AudioToolbox.
#include "engine.h"
#include <AudioToolbox/AudioToolbox.h>
#include <stdlib.h>
#include <string.h>

struct Dec { ExtAudioFileRef file; uint32_t channels; };

void dec_close(Dec *d) {
    if (d->file) ExtAudioFileDispose(d->file);
    free(d);
}

Dec *dec_open(const char *path, int all, DecInfo *info) {
    Dec *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    OSStatus st = url ? ExtAudioFileOpenURL(url, &d->file) : -1;
    if (url) CFRelease(url);
    AudioStreamBasicDescription in;
    UInt32 size = sizeof in;
    if (st || ExtAudioFileGetProperty(d->file, kExtAudioFileProperty_FileDataFormat, &size, &in) || !in.mChannelsPerFrame) goto bad;
    // Apple cuts MP3 exactly, but M4A by the edit list, whose length is rounded. So there we ask for everything.
    AudioFilePacketTableInfo cut;
    size = sizeof cut;
    int whole = 0;
    if (all && in.mFormatID != kAudioFormatMPEGLayer3 && !ExtAudioFileGetProperty(d->file, kExtAudioFileProperty_PacketTable, &size, &cut)) {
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
    *info = (DecInfo){(uint32_t)in.mSampleRate, d->channels, frames > 0 ? (uint64_t)frames : 0, !whole};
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
