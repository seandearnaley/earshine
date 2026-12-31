// The C side of Earshine's sound: a buffer the feeder fills and the system's sound callback empties.
// Frames are stereo pairs of 32-bit floats. Positions count frames pushed since the output opened.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Called by Blood. One thread pushes, drops and finishes; any thread may call the rest.
uint32_t es_out_open(uint32_t kind);  // 0 system, 1 null. The sample rate, or 0 on failure
void es_out_close(void);
void es_out_play(uint32_t on);  // 5 ms fade either way
void es_out_volume(double v);   // 0..1, smoothed over 5 ms
uint64_t es_out_space(void);    // frames that fit now
uint64_t es_out_push(const float *stereo, size_t floats);  // frames taken
uint64_t es_out_pushed(void);        // position the next pushed frame will get
void es_out_drop(void);              // fade 5 ms, then forget everything not yet heard
void es_out_finish(void);            // nothing follows, so running empty is the end and not a gap
int64_t es_out_heard(uint64_t at_ns);  // position heard at that time; holds while paused; -1 before the first sound
uint64_t es_out_gaps(void);          // frames that were missing while playing
uint64_t es_out_now(void);           // the clock used by es_out_heard
uint64_t es_out_tape(float *stereo, size_t floats);  // null output: frames "heard" since the last call, in order

// Shared by the C files.
uint64_t now_ns(void);  // the clock Blood's window uses for frame times
// Fills `n` frames for the system's sound callback. The first one will be heard at `heard_ns`.
// Takes no locks, requests no memory, touches no files.
void render(float *dst, uint32_t n, uint64_t heard_ns);
