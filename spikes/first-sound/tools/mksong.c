// Writes an original 60 s test song (128 BPM) or, with "clicks", one click every half second.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SR 44100
static float L[SR * 61], R[SR * 61];
static uint32_t seed = 7;
static float noise(void) { seed = seed * 1664525u + 1013904223u; return (float)(int32_t)seed / 2147483648.f; }
static void add(int i, float l, float r) { if (i >= 0 && i < SR * 60) { L[i] += l; R[i] += r; } }
static float mtof(int m) { return 440.f * powf(2.f, (m - 69) / 12.f); }
static float duck[SR * 61];
static float saw(float p) { return 2.f * (p - floorf(p)) - 1.f; }

int main(int argc, char **argv) {
    const char *path = argv[1];
    int clicks = argc > 2 && !strcmp(argv[2], "clicks");
    int n = SR * 60;
    if (clicks) {
        for (int k = 1; k < 120; k++) for (int i = 0; i < 400; i++) {
            float v = 0.8f * expf(-i / 60.f) * sinf(2 * M_PI * 1000 * i / SR);
            add(k * SR / 2 + i, v, v);
        }
    } else {
        double beat = 60.0 / 128 * SR;
        for (int i = 0; i < n; i++) duck[i] = 1;
        int chords[4][4] = {{45, 57, 60, 64}, {41, 53, 57, 60}, {48, 55, 60, 64}, {43, 55, 59, 62}};
        for (int b = 0; b * beat < n; b++) {
            int s = (int)(b * beat), bar = b / 4;
            int kick = bar >= 2 && !(bar >= 14 && bar < 16);
            if (kick) {
                double ph = 0;
                for (int i = 0; i < SR * 0.35; i++) {
                    float t = (float)i / SR; ph += (48 + 130 * expf(-t * 38)) / SR;
                    float v = 0.85f * sinf(2 * M_PI * ph) * expf(-t * 9) + 0.25f * noise() * expf(-t * 300);
                    add(s + i, v, v);
                }
                for (int i = 0; i < beat && s + i < n; i++) duck[s + i] = 0.3f + 0.7f * fminf(1, i / (float)(beat * 0.6));
            }
            if (bar >= 4 && b % 2 == 1) for (int i = 0; i < SR * 0.2; i++) {
                float t = (float)i / SR, v = (0.32f * noise() + 0.2f * sinf(2 * M_PI * 190 * t)) * expf(-t * 20);
                add(s + i, v * 0.9f, v);
            }
            if (bar >= 3) for (int h = 0; h < 4; h++) {
                int o = s + (int)(h * beat / 4); float last = 0, g = h == 2 ? 0.17f : 0.07f;
                for (int i = 0; i < SR * 0.07; i++) {
                    float w = noise(), v = g * (w - last) * expf(-(float)i / SR * (h == 2 ? 32 : 80)); last = w;
                    add(o + i, v * (h % 2 ? 0.6f : 1), v * (h % 2 ? 1 : 0.6f));
                }
            }
        }
        double bp = 0; float lp = 0;
        for (int i = 0; i < n; i++) {   // bass, pad and arpeggio, ducked by the kick
            int six = (int)(i / (beat / 4)), bar = six / 16; int *c = chords[(bar / 2) % 4];
            float into = (float)(fmod(i, beat / 4) / SR);
            if (bar >= 4) {
                bp += mtof(c[0] - 12 + (six % 8 == 6 ? 12 : 0)) / SR;
                float cut = 0.04f + 0.10f * expf(-into * 18);
                lp += cut * (saw(bp) - lp);
                add(i, 0.5f * lp * duck[i], 0.5f * lp * duck[i]);
            }
            float l = 0, r = 0;
            for (int k = 1; k < 4; k++) {
                double t = (double)i / SR, f = mtof(c[k]);
                l += sinf(2 * M_PI * fmod(f * 1.003 * t, 1)) + 0.4f * sinf(2 * M_PI * fmod(f * 2.004 * t, 1));
                r += sinf(2 * M_PI * fmod(f * 0.997 * t, 1)) + 0.4f * sinf(2 * M_PI * fmod(f * 1.996 * t, 1));
            }
            float swell = fminf(1, i / (SR * 3.f));
            add(i, 0.055f * l * duck[i] * swell, 0.055f * r * duck[i] * swell);
            if (bar >= 8) {
                int note = c[1 + (six * 5) % 3] + 12 + 12 * ((six / 3) % 2);
                float a = 0.13f * expf(-into * 14) * sinf(2 * M_PI * fmod(mtof(note) * (double)i / SR, 1) + 1.5f * expf(-into * 20) * sinf(2 * M_PI * fmod(2 * mtof(note) * (double)i / SR, 1)));
                float pan = 0.5f + 0.4f * sinf(six * 0.7f);
                add(i, a * (1 - pan) * 2, a * pan * 2);
            }
        }
    }
    FILE *f = fopen(path, "wb"); uint32_t bytes = n * 4, riff = 36 + bytes, sr = SR, br = SR * 4, sixteen = 16;
    uint16_t fmt[2] = {1, 2}, al[2] = {4, 16};
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&sixteen, 4, 1, f);
    fwrite(fmt, 2, 2, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(al, 2, 2, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (int i = 0; i < n; i++) {
        int16_t s[2] = {(int16_t)(32000 * tanhf(L[i])), (int16_t)(32000 * tanhf(R[i]))};
        fwrite(s, 2, 2, f);
    }
    fclose(f);
}
