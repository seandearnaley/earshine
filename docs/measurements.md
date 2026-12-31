# Measurements

What Earshine costs, measured with `--report`. Every number comes from a real run.

## Stage 1, 2026-12-31

The plain window (560x204), playing four 6-second files (WAV, MP3, FLAC, M4A) in a row, volume zero, release build.

| | macOS | Linux | Windows | Limit |
|---|---|---|---|---|
| Machine | M1 Pro, macOS 27.2.1 | Intel UHD 630, Ubuntu 26.04 | i7-7700K, GTX 1060, Windows 11 | |
| Gaps in 60 s | 0 | 0 | 0 | 0 |
| Launch to first sound, middle of 5 | 0.20 s | 0.08 s | 0.15 s | 1 s |
| Slowest of the 5 | 0.44 s | 0.09 s | 0.17 s | |
| Play after a long pause | 0.05 s | 0.05 s | 0.05 s | |
| Memory after 60 s | 30 MB | 52 MB | 60 MB | 100 MB without a visual |
| Processor, share of one core | 5.8% | 11.0% | 3.8% | |
| Program | 2.0 MB | 1.9 MB | 2.0 MB | 25 MB download |

- **Launch to first sound** starts when the system starts the program and ends when the sound should reach the speaker,
  by the system's own clock.
- **Memory** is what belongs to Earshine alone: the footprint on macOS, private pages on Linux, and what Task Manager
  shows on Windows. The Linux graphics library (wgpu, 9 MB) is a separate file and is not in the program size.
- The files are short, so a track starts every 6 seconds. That costs more than normal listening.

- **A long pause** is one of more than 3 seconds. Then Earshine closes the sound device, so that the computer can go to
  sleep. On the Mac the system's sleep blocker is gone after that, on Linux the stream. On Windows only the closing itself
  was checked, not what Windows then says about sleep.

### What these numbers do not say yet

- **Linux** ran on a virtual screen, because the machine's own was locked. **Windows** ran in a Remote Desktop session.
  Both still need a run at the machine.
- Linux and Windows have only been run silently, and a real device change has not been tried there.

### Listening, 2026-12-31

The owner played an AAC album on the Mac and reported that all four checks worked: track changes, quick seeking, plugging in and
pulling out headphones mid-song, and playing again after a long pause.

### Moving window on Linux

The first-sound test froze within a second there until it asked for "mailbox" frames, and Earshine does the same. A recording
of a virtual screen (GNOME's Mutter) over 5 minutes shows 6,053 new pictures, about 20 a second. After the window had opened,
the longest wait between two was 0.07 s. The sound had no gaps. That was just before the fixes from the review. The real screen still has to be watched.
