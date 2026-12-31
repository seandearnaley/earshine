#!/usr/bin/env python3
"""Makes sound/testdata: short songs whose every sample is known. Needs ffmpeg, and afconvert (macOS)."""
import math, os, shutil, struct, subprocess, wave

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "sound", "testdata")
NOTES = [440, 550, 660, 330, 880, 495]  # one a second


def tune(rate, seconds, bits=16):
    """A sine at 0.4 of full level that changes note each second without a jump."""
    phase, out = 0.0, []
    for i in range(int(rate * seconds)):
        out.append(round(0.4 * (2 ** (bits - 1)) * math.sin(phase)))
        phase += 2 * math.pi * NOTES[i // rate % len(NOTES)] / rate
    return out


def wav(name, rate, frames, width=2):
    with wave.open(os.path.join(OUT, name), "wb") as w:
        w.setnchannels(len(frames[0]))
        w.setsampwidth(width)
        w.setframerate(rate)
        w.writeframes(b"".join(struct.pack("<i", s)[:width] for f in frames for s in f))


def ffmpeg(src, dst, *opts):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", src, "-bitexact", *opts, dst], cwd=OUT, check=True)


def lossy_and_flac(name):
    ffmpeg(name + ".wav", name + ".flac")
    ffmpeg(name + ".wav", name + ".mp3", "-c:a", "libmp3lame", "-q:a", "2")
    ffmpeg(name + ".wav", name + ".m4a", "-c:a", "aac", "-b:a", "192k")


shutil.rmtree(OUT, ignore_errors=True)
os.makedirs(OUT)
whole = [(s, s) for s in tune(44100, 6)]
wav("whole.wav", 44100, whole)
wav("a.wav", 44100, whole[:132300])
wav("b.wav", 44100, whole[132300:])
wav("odd.wav", 44100, whole[:100003])
for n in ("whole", "a", "b", "odd"):
    lossy_and_flac(n)
os.remove(os.path.join(OUT, "odd.wav"))
os.remove(os.path.join(OUT, "odd.flac"))
# What iTunes and Apple's own tools write.
subprocess.run(["afconvert", "-f", "m4af", "-d", "aac", "-b", "192000", "a.wav", "apple.m4a"], cwd=OUT, check=True)

wav("mono.wav", 44100, [(s,) for s in tune(44100, 1)])
wav("hires.wav", 96000, [(s, s) for s in tune(96000, 1, 24)], 3)
ffmpeg("hires.wav", "hires.flac")
os.remove(os.path.join(OUT, "hires.wav"))
# 5.1 with sound in the centre only, which is what a careless fold to stereo loses.
wav("centre.wav", 48000, [(0, 0, s, 0, 0, 0) for s in tune(48000, 1)])
ffmpeg("centre.wav", "surround.wav", "-af", "channelmap=channel_layout=5.1", "-c:a", "pcm_s16le")
os.remove(os.path.join(OUT, "centre.wav"))
# One file whose format changes halfway, as badly joined downloads do. No header, so no decoder can stop at its length.
ffmpeg("a.wav", "head.mp3", "-c:a", "libmp3lame", "-write_xing", "0", "-id3v2_version", "0")
ffmpeg("mono.wav", "tail.mp3", "-c:a", "libmp3lame", "-ar", "48000", "-write_xing", "0", "-id3v2_version", "0")
with open(os.path.join(OUT, "changes.mp3"), "wb") as f:
    for part in ("head.mp3", "tail.mp3"):
        f.write(open(os.path.join(OUT, part), "rb").read())
os.remove(os.path.join(OUT, "head.mp3"))
os.remove(os.path.join(OUT, "tail.mp3"))

open(os.path.join(OUT, "empty.mp3"), "wb").close()
flac = open(os.path.join(OUT, "whole.flac"), "rb").read()
open(os.path.join(OUT, "cut.flac"), "wb").write(flac[: len(flac) // 2])
open(os.path.join(OUT, "notes.mp3"), "w").write("Shopping: eggs, milk, new headphones.\n" * 40)
shutil.copy(os.path.join(OUT, "a.wav"), os.path.join(OUT, "Żółć – 日本 🎵.wav"))
