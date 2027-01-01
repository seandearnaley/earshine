// Runs a visual's shader on the graphics chip. Everything here belongs to the window's thread, and nothing waits.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define ES_VIS_WIDE 512 // how many values each row of `heard` has
#define ES_VIS_ROWS 3
#define ES_VIS_BANDS 96 // and each row of `past`
#define ES_VIS_PAST 256
#define ES_VIS_NUMBERS 1024 // of a visual's script

// Opening takes about half a second, on a thread of its own. Call it until it is not 0: 1 when a graphics chip is ready,
// 2 when there is none. With `pixels` the pictures come back as bytes; without, as textures the Mac's window can show. `guard`
// is the text with `count_cs`, `guard_cs` and `finish_fs`, which every picture goes through; given.blood has it.
uint32_t es_vis_open(uint32_t pixels, const char *guard, size_t bytes);
// Gives all the memory back as soon as the chip has answered what it was asked. Until then `open` says 0, and everything else
// does nothing.
void es_vis_close(void);
uint32_t es_vis_gone(void); // 1 when that is done, or nothing was open
void es_vis_leave(uint32_t code); // ends the program at once, for when the chip does not answer
uint64_t es_vis_error(char *text, size_t room);

// Starts making a visual ready, which takes about 0.2 s. 0 when the one before is still being made: ask again. The text has
// `visual_vs` and `visual_fs`; given.blood says what they may read.
uint32_t es_vis_load(const char *wgsl, size_t bytes);
// 0 while it is made, 1 when it is there, 2 when it was refused. Then the visual before stays, and `error` says why.
// Until this said 1, pictures are still of the visual before: its settings must not meet the new one.
uint32_t es_vis_loaded(void);

// `heard`: ES_VIS_ROWS rows of ES_VIS_WIDE. `past`: ES_VIS_PAST rows of ES_VIS_BANDS.
void es_vis_sound(const float *heard, size_t heard_n, const float *past, size_t past_n);
// What `script(i)` is for the next pictures, at most ES_VIS_NUMBERS. It stays until other ones come.
void es_vis_script(const float *numbers, size_t n);
// 1 when the picture is on its way, 0 when none can be started now.
uint32_t es_vis_draw(uint32_t w, uint32_t h, const uint8_t *frame, size_t frame_n, const uint8_t *sound, size_t sound_n,
                     const uint8_t *params, size_t params_n, uint64_t tag);
// The newest finished picture: its Metal texture, or 1 when its bytes can be fetched. 0 when there is none newer than the
// last. It stays as it is until two more were handed out. `took_ns` is what the graphics chip needed for it.
uint64_t es_vis_newest(uint64_t *tag, uint32_t *w, uint32_t *h, uint64_t *took_ns);
uint64_t es_vis_pixels(uint8_t *rgba, size_t bytes); // that picture's bytes, once
uint32_t es_vis_lost(void); // 1 when the graphics chip is gone. Close, then open again

// For a process that only tries a visual. From now on it ends itself, quietly: with 77 when anything in it crashes, 78 after so
// many seconds, 79 with more memory than that. It also lets others have the processor first.
void es_vis_trial(uint32_t seconds, uint32_t megabytes);

// For tests.
void es_vis_library(const uint8_t *path, size_t bytes); // Windows: where the graphics library is, when not beside the program
void es_vis_fake_none(uint32_t on);
void es_vis_fake_lost(void);
void es_vis_fake_stuck(uint32_t on); // from now on it does not answer
void es_vis_fake_reset(void); // the chip is gone, and nobody has said so yet
