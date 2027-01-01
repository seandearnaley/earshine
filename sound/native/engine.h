// The C side of Earshine's sound: a buffer the feeder fills and the system's sound callback empties.
// Frames are stereo pairs of 32-bit floats. Positions count frames pushed since the output opened.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Called by Blood. One thread pushes, drops, finishes and asks for changes; any thread may call the rest.
uint32_t es_out_open(uint32_t kind);  // 0 system, 1 null. The sample rate, or 0 on failure
void es_out_close(void);
void es_out_play(uint32_t on);  // 5 ms fade either way
void es_out_volume(double v);   // 0..1, smoothed over 5 ms
uint64_t es_out_space(void);    // frames that fit now
uint64_t es_out_push(const float *stereo, size_t floats);  // frames taken
uint64_t es_out_pushed(void);        // position the next pushed frame will get
uint32_t es_out_unpush(uint64_t from);  // takes back frames from position `from` on. 0 when they are due too soon for that
uint64_t es_out_ahead(uint64_t from, float *stereo, size_t floats);  // copies pushed frames, heard or not; how many. 0: not there
uint64_t es_out_redone(void);        // from where on pushed frames were replaced since the last question, or UINT64_MAX
uint64_t es_out_dropped(void);       // where the sound goes on after the last drop
void es_out_drop(void);              // fade 5 ms, then forget everything not yet heard
void es_out_finish(void);            // nothing follows, so running empty is the end and not a gap
int64_t es_out_heard(uint64_t at_ns);  // position heard at that time; holds while paused; -1 before the first sound
int64_t es_out_will(uint64_t at_ns);   // the same for a time to come: goes on beyond what the device has asked for so far
uint32_t es_out_peek(float *stereo, size_t floats);  // the last frames heard, before volume and fades. 0 when there are none
uint64_t es_out_gaps(void);          // frames that were missing while playing
uint64_t es_out_now(void);           // the clock used by es_out_heard
uint64_t es_out_tape(float *stereo, size_t floats);  // null output: frames "heard" since the last call, in order

// After a device change: opens the new one, forgets everything not yet heard, and gives the new rate once. Else 0.
// With no device to open it keeps trying.
uint32_t es_out_changed(void);
void es_out_fake_change(uint32_t rate);  // null output: as if the device was replaced by one with this rate, or by none
uint32_t es_out_rate(void);   // of the open device, or 0 while there is none
uint64_t es_out_first(void);  // when the first sound was heard, or 0

// What the whole program uses.
uint64_t es_use_memory(void);  // bytes that are ours alone
uint64_t es_use_cpu(void);     // nanoseconds, all threads
uint64_t es_use_age(void);     // nanoseconds since the system started the program

// Files, decoded to stereo at their own rate. Any thread may open some, and then only that one uses them. 32 at a time.
uint64_t es_src_open(const uint8_t *path, size_t len, uint32_t *rate, uint64_t *frames);  // 0 on failure; no `frames`: not known
uint64_t es_src_error(uint8_t *text, size_t cap);  // why this thread's last open failed, as a sentence
uint64_t es_src_read(uint64_t src, float *stereo, size_t floats);  // frames; 0 at the end
uint32_t es_src_seek(uint64_t src, uint64_t frame);  // exact; 1 on success
void es_src_close(uint64_t src);

// Shared by the C files.
uint64_t now_ns(void);  // the clock Blood's window uses for frame times
// Fills `n` frames for the system's sound callback. The first one will be heard at `heard_ns`.
// Takes no locks, requests no memory, touches no files.
void render(float *dst, uint32_t n, uint64_t heard_ns);

// One output per system: the default device. `sys_close` is also called after a failure, and may be called twice.
uint32_t sys_open(void);  // its sample rate, or 0
int sys_start(void);      // from here on it calls render(). 1 on success
void sys_close(void);     // render() is not called any more
int sys_same(void);       // the open device is still the right one, at the same rate
void out_changed(void);   // called by the output, from any thread, when the device may have changed

// One decoder per system. With `all` it gives the encoder padding too, unless it cannot and says `trimmed`;
// without, it does whatever the system thinks best. Frames count from the first one it gives.
typedef struct Dec Dec;
typedef struct {
    uint32_t rate, channels;  // interleaved; from three channels on in the order L R C LFE BL BR SL SR, less any missing
    uint64_t frames;          // as the file tells it, or 0
    uint32_t trimmed;
    uint32_t dropped;         // frames of decoder delay it has already left out
} DecInfo;
Dec *dec_open(const char *path, int all, DecInfo *info);
const char *dec_lacks(void);  // NULL, or the sentence about what the system lacks to open more than FLAC
extern _Atomic uint32_t bare;  // a test pretends that it does
size_t dec_read(Dec *d, float *dst, size_t frames);
int dec_seek(Dec *d, uint64_t frame);  // the next read starts exactly there
void dec_close(Dec *d);
