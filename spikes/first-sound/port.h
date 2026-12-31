// THROWAWAY SPIKE. Shared by port.c and one sound file per system (sound_linux.c, sound_win.c).
#pragma once
#include <stddef.h>
#include <stdint.h>

// Supplied by the system's sound file.
uint64_t now_ns(void);
void nap_ms(uint32_t ms);
void *song_open(const char *path, uint32_t rate, uint64_t *frames); // decodes to stereo float at `rate`
uint64_t song_read(void *song, float *dst, uint32_t frames);         // 0 at the end
void song_close(void *song);
uint32_t dev_open(void); // the output's sample rate, or 0
int dev_start(void);
void dev_stop(void);
void dev_describe(char *dst, size_t cap);
typedef struct { double used, reserved, gpu, gpu_shared; } Mem; // MB: really in use, promised by the system, on the graphics card, lent to it
Mem mem_now(void);
void usage(double *cpu_s, double *mem_mb, double *up_s);

// Called from the system's audio thread: fills `n` stereo frames, the first of which will be heard at `heard_ns`.
void core_render(float *dst, uint32_t n, uint64_t heard_ns);
