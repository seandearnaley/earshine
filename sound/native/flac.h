// A small FLAC decoder. Windows plays with it: after a seek, Media Foundation's own reports made-up positions and skips
// blocks. All systems use it to find how long a file is that does not say so.
#pragma once
#include <stdint.h>
#include <stdio.h>

typedef struct Flac Flac;
typedef struct { uint32_t rate, channels, bits, block; uint64_t frames; } FlacInfo;  // `block`: the most frames at once

Flac *flac_open(FILE *file, FlacInfo *info);  // NULL when it is not FLAC. The caller keeps and closes the file
// Decodes one block to interleaved floats and tells the position of its first frame. 0 at the end.
uint32_t flac_next(Flac *f, float *dst, uint64_t *pos);
void flac_seek(Flac *f, uint64_t frame);  // the next block starts at or a little before `frame`
void flac_close(Flac *f);
