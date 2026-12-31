// Writes the made song FOUR as a WAV file, and where its kicks are: one line each, in seconds.
// cc -O2 -I. tools/beat_song.c -lm -o beat_song && ./beat_song SECONDS OUT.wav KICKS.txt
#include "songs/native/songs.c"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    size_t n = (size_t)(atof(argv[1]) * 48000) * 2, most = (size_t)atof(argv[1]) * 40 + 40;
    float *all = calloc(n, 4), *drums = calloc(n, 4), *melody = calloc(n, 4);
    double *at = calloc(most, 8);
    uint32_t *what = calloc(most, 4);
    uint64_t hits = es_song_make(0, 1, 48000, all, n, drums, n, melody, n, at, most, what, most);
    FILE *w = fopen(argv[2], "wb"), *k = fopen(argv[3], "w");
    if (!w || !k) return 1;
    uint32_t bytes = (uint32_t)n * 2, head[11] = {0x46464952, bytes + 36, 0x45564157, 0x20746d66, 16, 2 << 16 | 1, 48000, 192000, 16 << 16 | 4, 0x61746164, bytes};
    fwrite(head, 4, 11, w);
    for (size_t i = 0; i < n; i++) {
        float v = all[i] < -1 ? -1 : all[i] > 1 ? 1 : all[i];
        fwrite(&(int16_t){(int16_t)(v * 32767)}, 2, 1, w);
    }
    for (uint64_t i = 0; i < hits; i++) if (what[i] == 1) fprintf(k, "%.6f\n", at[i]);
    return fclose(w) | fclose(k);
}
