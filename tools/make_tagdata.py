#!/usr/bin/env python3
"""Makes tags/testdata: one-second songs with names and covers, written by ffmpeg rather than by us. Needs ffmpeg."""
import os, shutil, struct, subprocess, zlib

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tags", "testdata")
NAMES = {"title": "Żółć – 日本 🎵", "artist": "Zoë & the Ferrymen", "album": "Ünder Wasser", "track": "7/12"}


def ffmpeg(*args):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *args], cwd=OUT, check=True)


def png(name, colour):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = b"".join(b"\0" + bytes(colour) * 8 for _ in range(8))
    head = struct.pack(">IIBBBBB", 8, 8, 8, 2, 0, 0, 0)
    with open(os.path.join(OUT, name), "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def riff(kind, data):
    return kind + struct.pack("<I", len(data)) + data + b"\0" * (len(data) % 2)


shutil.rmtree(OUT, ignore_errors=True)
os.makedirs(OUT)
png("back.png", (200, 40, 40))
png("front.png", (40, 200, 40))
ffmpeg("-f", "lavfi", "-i", "sine=440:duration=1:sample_rate=44100", "-bitexact", "plain.wav")

names = [x for k, v in NAMES.items() for x in ("-metadata", f"{k}={v}")]
pictures = ["-i", "back.png", "-i", "front.png", "-map", "0:a", "-map", "1", "-map", "2", "-c:v", "copy",
            "-metadata:s:v:0", "comment=Cover (back)", "-metadata:s:v:1", "comment=Cover (front)"]
ffmpeg("-i", "plain.wav", *pictures, *names, "-c:a", "libmp3lame", "-b:a", "32k", "-id3v2_version", "3", "tagged.mp3")
ffmpeg("-i", "plain.wav", *names, "-c:a", "libmp3lame", "-b:a", "32k", "-id3v2_version", "4", "-write_id3v1", "1", "v24.mp3")
ffmpeg("-i", "plain.wav", *pictures, *names, "-c:a", "flac", "-disposition:v", "attached_pic", "tagged.flac")
ffmpeg("-i", "plain.wav", "-i", "front.png", "-map", "0:a", "-map", "1", "-c:v", "copy", *names, "-c:a", "aac", "-b:a", "32k",
       "-disposition:v", "attached_pic", "tagged.m4a")

# WAV: ffmpeg writes only the short LIST names, so this one is ours: names in LIST, the title again in an ID3 chunk.
wav = open(os.path.join(OUT, "plain.wav"), "rb").read()
info = b"INFO" + b"".join(riff(k, v.encode() + b"\0") for k, v in
                          ((b"INAM", "short"), (b"IART", NAMES["artist"]), (b"IPRD", NAMES["album"]), (b"ITRK", "7")))
title = b"\x01" + NAMES["title"].encode("utf-16")
frame = b"TIT2" + struct.pack(">IH", len(title), 0) + title
tag = b"ID3\x03\0\0" + bytes([0, 0, len(frame) >> 7, len(frame) & 127]) + frame
body = wav[8:] + riff(b"LIST", info) + riff(b"id3 ", tag)
open(os.path.join(OUT, "tagged.wav"), "wb").write(b"RIFF" + struct.pack("<I", len(body)) + body)

# Twenty seconds, half of them near silence, with varying bit rate and nothing that says how long it is.
ffmpeg("-f", "lavfi", "-i", "anoisesrc=d=10:a=0.5:seed=1:r=44100", "-f", "lavfi", "-i", "sine=440:duration=10:sample_rate=44100",
       "-filter_complex", "[0][1]concat=n=2:v=0:a=1", "-c:a", "libmp3lame", "-q:a", "5", "-write_xing", "0", "-id3v2_version", "0", "varying.mp3")
