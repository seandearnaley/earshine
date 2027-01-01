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
# Apple's decoder leaves the encoder's silence in mono MP3s, and only there.
for name, rate in (("single", 44100), ("single48", 48000)):
    wav(name + ".wav", rate, [(s,) for s in tune(rate, 3)[:100003]])
    ffmpeg(name + ".wav", name + ".mp3", "-c:a", "libmp3lame", "-q:a", "2")
os.remove(os.path.join(OUT, "single.wav"))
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
ffmpeg("a.wav", "alac.m4a", "-c:a", "alac", "-sample_fmt", "s32p", "-bits_per_raw_sample", "24")
flac = open(os.path.join(OUT, "whole.flac"), "rb").read()
open(os.path.join(OUT, "cut.flac"), "wb").write(flac[: len(flac) // 2])
open(os.path.join(OUT, "notes.mp3"), "w").write("Shopping: eggs, milk, new headphones.\n" * 40)
wav("tiny.wav", 44100, whole[:882])  # 20 ms: shorter than what the output wants before it starts
open(os.path.join(OUT, "hollow.wav"), "wb").write(open(os.path.join(OUT, "tiny.wav"), "rb").read()[:44])  # promises sound, has none
shutil.copy(os.path.join(OUT, "a.wav"), os.path.join(OUT, "Żółć – 日本 🎵.wav"))

# FLAC that is sound in itself but odd as a whole: a piece missing, the start missing, a sample rate of 5 Hz.
probe = ["ffprobe", "-v", "error", "-show_entries", "packet=pos", "-of", "csv=p=0", "whole.flac"]
starts = [int(line.strip(",")) for line in subprocess.check_output(probe, cwd=OUT, text=True).split()]
late = flac[: starts[0]] + flac[starts[20] :]
open(os.path.join(OUT, "stub.flac"), "wb").write(flac[: starts[0] + 300])  # a download that broke off in the first block
open(os.path.join(OUT, "hole.flac"), "wb").write(flac[: starts[15]] + flac[starts[35] :])
open(os.path.join(OUT, "late.flac"), "wb").write(late)
# What a program writes that sends its FLAC on before it knows how long it will be.
open(os.path.join(OUT, "unsaid.flac"), "wb").write(flac[:21] + bytes([flac[21] & 0xF0, 0, 0, 0, 0]) + flac[26:])


def crc(data, poly, bits):
    c = 0
    for byte in data:
        c ^= byte << (bits - 8)
        for _ in range(8):
            c = (c << 1 ^ (poly if c >> (bits - 1) else 0)) & ((1 << bits) - 1)
    return c


slow = late[:18] + bytes([0, 0, 5 << 4 | late[20] & 15]) + late[21 : starts[0]]
for at, end in zip(starts[20:], starts[21:] + [len(flac)]):
    f = bytearray(flac[at:end])
    f[2] &= 0xF0  # the rate: "see the file's header"
    n = 5 + (f[2] >> 4 == 6) + 2 * (f[2] >> 4 == 7)  # frame numbers here are below 128, so one byte
    f[n] = crc(f[:n], 0x07, 8)
    f[-2:] = crc(f[:-2], 0x8005, 16).to_bytes(2, "big")
    slow += f
open(os.path.join(OUT, "slow.flac"), "wb").write(slow)
