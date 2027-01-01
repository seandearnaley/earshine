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

## Stage 2, 2026-12-31

The full window (880x600), 10,000 tracks in the saved session, playing a 3-minute MP3 with a cover, volume zero, release build.
The same three computers as in stage 1.

| | macOS | Linux | Windows | Limit |
|---|---|---|---|---|
| Gaps in 60 s | 0 | 0 | not measured | 0 |
| Launch to first sound, middle of 5 | 0.24 s | 0.07 s | not measured | 1 s |
| Slowest of the 5 | 0.33 s | 0.08 s | not measured | |
| Memory after 60 s of playing | 73 MB | 72 MB | 66 MB, silent | 100 MB without a visual |
| Memory, paused | 74 MB | 61 MB | 65 MB | |
| Processor while playing, share of one core | 15% | 20% | not measured | |
| Processor while paused | 1.7% | 2.2% | 2.1% | |
| Program | 3.6 MB | 3.6 MB | 3.8 MB | 25 MB download |
| Scrolling 10,000 tracks, 99 of 100 pictures within | 11.9 ms | 4.3 ms | 2.8 ms, silent | 16.7 ms |

- **Windows had nothing to play sound through** that day: its only sound device is a TV that was off. The program ran as if playing,
  but no sound was made, so the numbers that depend on it are open.
- **Processor while playing** is higher than in stage 1. The level display and the position are drawn about 30 times a second.
  While paused, the share still holds the start of the program: it is counted from there, over 40 s.
- **Scrolling:** the Mac number is the time between real pictures. Linux and Windows do not wait for the screen here, so there it
  is the time one picture takes to make.
- The three fonts add 0.3 MB beside the program.
- **After the review's fixes**, measured again for 30 s on macOS and Linux: first sound after 0.19 and 0.06 s, 77 and 70 MB, no gaps.
- **10,000 missing tracks before a good one:** on the Mac the good one plays within a second. Before the fix it took over 8 minutes (calculated from 100).

### Media keys

Real key presses on the Mac (play, next, previous) reached Earshine. On Windows its own media session showed title, artist, album and
place, and play, next, seek, pause and stop worked through it. On Linux the same was done over D-Bus. Headphone buttons are untested.

### What these numbers do not say yet

- Linux again ran on a virtual screen. Nobody has yet used stage 2 at the Linux and Windows machines' own screens.
- The Windows rows above, with a sound device.
- A real drag from Finder, Explorer or Files by hand, and how the file dialogs look on macOS and Windows.

## Stage 3, 2026-12-31

### The picture engine in a window

A throwaway program showed pictures of 1280x720 in Blood's window. Each carried its own number in blocks, which was read back while it
ran: from the window's own pixels on macOS and Windows, from a recording of a virtual screen on Linux.

| | macOS, M1 Pro | Linux, UHD 630 | Windows, GTX 1060 |
|---|---|---|---|
| Pictures looked at, easy ones | 110 of 539 | 329 of 710 | 243 of 1,215 |
| Pictures looked at, heavy ones | 182 of 559 (8 ms each) | 254 of 334 (34 ms each) | 270 of 849 (4 ms each) |
| Torn, or older than the one before | 0 | 0 | 0 |
| Orange, written as 255, 188, 0 | 255, 188, 0 | 255, 188, 0 | 255, 188, 0 |

- The Mac's window shows wgpu's picture without copying it, and without the one-frame lag of [#10734](https://github.com/anomalyco/blood/issues/10734),
  because it only gets finished pictures.
- With pictures of 59 ms each on the Mac, the window itself still ran at 88 turns a second.
- Linux needs the "mailbox" setting that Earshine already uses. Without it the recording stopped after two pictures.

### What listening costs

60 s of music take the ears 0.48 s on the Mac (built program): under 1 % of one processor core. Of that, 0.19 s find hits and the beat.

How well hits and the beat are found in made songs that the rules were not set with is in `songs/hits_tests.blood`.

Real music was tried on 2026-12-31 with seven songs, seconds 60 to 85 of each, looking at the last 15 s. Whether the tempo named is the right one was not checked by ear.

| | Before the review | Now |
|---|---|---|
| Songs that keep their beat all the time | 1 | 5 |
| Songs that find it late, and keep it | 2 | 1 |
| Songs in which it comes and goes | 3 | 0 |
| Songs without one | 1 | 1 |
| 15 noises of 25 s: how sure it was of a beat, in the middle (0.3 is one) | 0.31 to 0.34 | 0.02 to 0.04 |

### On the beat

The visual `tools/flash.wgsl` is white for 50 ms on each kick. The song is made by `tools/beat_song.c`, which also writes down where its kicks are. Volume 0. Numbers are
milliseconds from the kick being heard to the first white picture being seen; below 0 is early. A picture stays 17 ms, so a spread of about 17 cannot be avoided.

| Where | Kicks | Middle | 95 of 100 between | Within 20 ms |
|---|---|---|---|---|
| Mac, own screen, glass and full screen | 94 | -0.3 | -13 and 18 | 98 of 100 |
| Linux, virtual screen at 120 Hz, glass | 39 | -1.9 | -11 and 10 | 100 of 100 |
| Linux, virtual screen at 120 Hz, full screen | 39 | 6.3 | -5 and 17 | 100 of 100 |
| Linux, virtual screen at 60 Hz, glass | 39 | 9.9 | -19 and 25 | 87 of 100 |
| Linux, virtual screen at 60 Hz, full screen | 39 | 3.0 | -14 and 30 | 89 of 100 |
| Windows | not measured | | | |

- **Mac:** macOS itself says when each picture was on the screen, and Earshine learns its delay from that. The numbers come from the program's `--report`.
- **Linux and Windows** do not say. There the delay is the time until the window has drawn the picture, plus 1.5 of the screen's pictures in full screen and 2.5 in a window, where the
  desktop puts the windows together first. That was found on the Linux virtual screen with `tools/screen_watch.py` and `tools/on_beat.py`.
- At 60 Hz the recorder of the virtual screen misses about every third picture, so those numbers read a little too late.
- **Windows** has no numbers yet: the computer had no sound device and nobody was signed in at its screen. `tools/win_watch.c` is ready for it.
- No Linux or Windows computer's own screen has been watched yet.

### When a visual is too slow

`tools/heavy.wgsl` does as much as a visual may. It starts in full screen, 22 to 30 s, volume 0. No run had a gap in the sound, and the keys answered.

| | Screen | First smaller picture | After that |
|---|---|---|---|
| Mac (M1 Pro) | 3440x1440, 160 Hz | after 3.6 s, 1038x434 | runs on |
| Linux (Intel UHD 630) | 1920x1080, 60 Hz | after 4.0 s, 672x378 | stopped after 8.2 s, with the message. X brings Corona |
| Windows PC | 2560x1440, 60 Hz | after 2.5 s, 896x504 | runs on |

- Large pictures are too much for the Intel chip in full screen, also for Corona. They are drawn smaller there and enlarged. On the glass every visual keeps its full size.
- 160 pictures a second on the Mac cost 64% of one processor core on the glass, 80 to 120 about 50%. That is why faster screens get every second picture.

### Every visual, in use

Corona, Beam and three sketches that were deleted later the same day, on 2026-12-31, after the review. 60 s each on the glass (window 880x600) and in full screen, with real MP3 files: every 1.9 s another song, a jump ahead, or
another visual, 28 times in all. Volume 0.

| | Mac (M1 Pro) | Linux (Intel UHD 630) | Windows PC |
|---|---|---|---|
| Gaps in the sound, glass / full screen / off | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 |
| Memory in MB, glass / full screen / off | 73 / 179 / 63 | 76 / 110 / 59 | 102 / 116 / 61 |
| Processor, % of one core, glass / full screen / off | 53 / 44 / 15 | 63 / 59 / 23 | 22 / 63 / 6 * |
| Pictures a second, glass / full screen | 116 / 97 | 59 / 55 | 60 / 59 * |
| First sound after | 0.24 to 0.43 s | 0.06 s | 0.15 to 0.25 s |
| Program and graphics library | 8.3 MB, in one file | 3.9 and 7.5 MB | 4.1 and 5.4 MB |

**Corrected later the same day:** the memory in this table was taken after the window had closed, and much of it goes with the window. While playing it was higher.
Stage 4 below has the figures from while it plays.

\* From the run before the review. In the one after it somebody was connected to the PC from afar, which gives 32 pictures a second.
For the same reason it is still not known how well the pictures meet the beat on Windows: that needs the PC's own screen.

How long one picture takes the graphics chip, in ms, measured with `ES_LOOK` in `visual/all_tests.blood`. The limits are 6 on the Mac at 2200x1440 and 12 on the Intel chip at 1100x720.

| | Mac, 2200x1440 | Intel, 1100x720 | Windows PC, 2200x1440 |
|---|---|---|---|
| Corona | 2.5 | 7.0 | 2.6 |
| Beam | 3.8 | 7.4 | 3.3 |

The same moments of Corona differ by 0.01 (Linux) and 0.03 (Windows) of 255 from the Mac's.

## Stage 4, 2026-12-31

Still missing: the Windows PC with its own sound output, and how all of it looks on the computers' own screens. The PC was used from afar, which gives it a sound device (the remote desktop's) but only 32 pictures a second.

### A visual that is not ours, while it is being worked on

60 s on the glass (window 880x600) and 60 s in full screen, volume 0, with a visual that has a script. The settings were open on the glass, its first setting moved three times a second, and its two files were saved every 2 s, so it was tried 29 times in each run.

| | Mac (M1 Pro) | Linux (Intel UHD 630) | Windows PC |
|---|---|---|---|
| Gaps in the sound, glass / full screen | 0 / 0 | 0 / 0 | 0 / 0 |
| Longest time in which the window did not answer | 42 / 52 ms | 23 / 68 ms | 36 / 52 ms |
| The script for one picture, middle / longest | 0.04 / 3.3 ms | 0.09 / 0.3 ms | 0.04 / 0.5 ms |
| Processor, % of one core, glass / full screen | 45 / 46 | 54 / 53 | 6 / 16 |
| First sound after, with a trial at the start | 0.21 to 0.42 s | 0.07 to 0.08 s | 0.17 to 0.25 s |
| The trial in a process of its own, middle / longest of 10 | 46 / 49 ms | 90 / 97 ms | 354 / 494 ms |

### Memory

In MB, **while it plays**. Until now the figure was taken after the window had closed, which is 10 to 50 MB too low. All limits hold, but the Windows PC without a visual has nothing to spare.

| | Mac | Linux | Windows PC | Limit |
|---|---|---|---|---|
| Glass, window 1100x720, Corona | 122 | 77 | 132 | 150 |
| The same with the settings open and one moving | 122 | 78 | 132 | 150 |
| Glass, files saved every 2 s (window 880x600) | 107 | 78 | 147 | 150 |
| Full screen | 205 | 86 | 137 | 250 |
| Full screen, for its first seconds, while the window changes | 321 | 97 | 268 | |
| No visual | 63 | 54 | 99 | 100 |

### The panel with the settings

With the usual few settings it costs nothing that can be measured. A visual with 200 settings costs 35, 28 and 40% of one core more while they are open (Mac, Linux, Windows), and the Mac then draws 75 pictures a second instead of 109.

### Visuals that try to do harm

`tools/bad.sh` writes 37 of them: loops without end, far too much work, wrong numbers, scripts that eat memory, files that are no text. All of them are shown one after the other while a song plays,
each for 6 s and then again for 2 s. Nothing crashed or hung, and the music never stopped.
On the Mac and the PC it was done again with the settings panel in, in a window that could be seen.

| | Mac | Linux | Windows PC |
|---|---|---|---|
| Gaps in the sound | 0 | 0 | 0 |
| Longest time in which the window did not answer | 60 ms | 33 ms | 258 ms, with the one that is the heaviest allowed |
| Memory with no visual after the first and the second round | 69, 70 MB | not taken again | 95, 86 MB |
| The same without the rules for their text | 77, 78 MB | 85, 90 MB | 117, 110 MB |

Without the rules, trying the worst one on Windows kept the window busy for up to 166 ms. The rules refuse it before it is tried.

### The guide

Agents who had never seen Earshine wrote visuals with a script and four settings from `docs/visuals.md` alone. "Lanterns" and "Cleave" passed the trial at the first try, "Eels" at the second, and then all
three passed the same tests as ours. One picture at 1100x720 takes the Mac's graphics chip 1.6, 0.9 and 2.2 ms. What they had to guess is in the guide now. All three missed the window's shape in
the script, so scripts get it now (`now.wide`, `now.high`).

### The flash guard after the review

The review showed two ways around the guard: a visual could hide WGSL's own functions from it, or flash only between the 2,304 points it looked at. Both gave 10 flashes a second. Now it is
made from a text of its own and counts every point of the picture. That costs the graphics chip, in ms for one picture (the middle of 90, three runs each, old and new one after the other):

| | Mac, 2200x1440 | Intel, 1100x720 | Windows PC, 2200x1440 |
|---|---|---|---|
| Corona, before / now | 2.6 / 4.0 | 7.1 / 7.8 | 2.5 / 3.6 |
| Beam, before / now | 3.8 / 5.3 | 7.4 / 8.1 | 3.3 / 4.4 |

The limits are 6 on the Mac and 12 on the Intel chip. On the Windows PC one run in three was about 0.8 higher, before and now. Both ways around it were tried at 1280x720 on all three: at most 3.

## Stage 5, 2027-01-01

The M1 Pro Mac, the Ubuntu computer and the Windows PC (i7, NVIDIA). A song of 4 minutes at 44,100 Hz, silent. The PC was used through a remote session, **which shows only
32 pictures a second,** so how smoothly its own screen scrolls is still to be measured.

| | macOS | Linux | Windows | Limit |
|---|---|---|---|---|
| Gaps in 60 s of cutting, pasting, fading, undoing and two saves | 0, with Beam | 0, with Beam | 0, with Beam | 0 |
| Memory with the editor open, no visual | 76 MB | 67 MB | **102 MB** | 100 MB |
| Memory with the editor open and Beam on the glass | 115 MB | 80 MB | 131 MB, after the 60 s of editing | 150 MB |
| First sound with 100 kept edits | 191 to 215 ms | 59 to 61 ms | 145 to 146 ms | 1 s |
| The whole waveform, slowest of WAV, FLAC, MP3, M4A | 317 ms | 163 ms | 793 ms | 2 s |
| Saving it, while it plays, without gaps | 560 ms | 620 ms | 1,289 ms | 3 s |
| A change is heard | within 0.1 s | within 0.1 s | within 0.1 s | 0.1 s |
| Scrolling in the editor, 99 of 100 pictures within | 10.3 ms, with Beam 11.8 | 8.8 ms, with Beam 12.3 | 33.2 ms, with Beam 33.7: the remote session's own pace | 16.7 ms |
| Size of the program | 9.4 MB | 5.1 MB | 5.4 MB | |

- **Cured in stage 6: 65 MB on Windows,** with and without the editor. Letters smoothed in colour kept two pictures of 16 MB each, and only the list used them. They are smoothed in grey now, as on the other systems.
- **Windows was 2 MB over its limit** with the editor open. The same PC, one version after the other, three times each, playing without the editor: 97 MB with stage 4, 98 MB now. The editor adds 1 MB when
  it opens and up to 4 MB in use. So most of it was there before.
- **Do cuts click?** Tried again with Earshine's own reader: 2,400 places in 12 real songs. A place counts when it sticks out from the music around it: 35 with our cut, 31 with no cut at all. The limit was 41.
- **Replacing the song that is playing** works on all three without a gap, tried again after the review's fixes. No part is left behind, and the old file lies in the wastebasket.
- **On Windows `wgpu_native.dll` has to lie beside the program.** Without it Earshine plays and edits, and says that visuals need a graphics card. It was missing in the first measurements here, and that was taken for the remote session's fault.
- **One slow moment without an explanation:** one turn of the window took 1.3 s on the Mac, in a run where five Earshines were started together. Four more runs of the same by itself had 59 ms at most.

### A crash on Windows that was older than the editor

Closing a visual while the computer was very busy could end the program: a thread of NVIDIA's driver (582.78) began to run after everything it needed was gone. Ten busy loops on the 8 cores show it each time.
Earshine now keeps the way to the driver (the Vulkan instance) open until it ends, and only gives back the graphics card itself. Under the same load all 12 runs that closed it ended
in the crash (2 with the old version, 10 with a first try at a cure), and none of the 13 with the version that keeps it. The memory of a visual is still given back when it is closed.

## Stage 6: the packages (2027-01-01, version 0.1.0, unsigned)

| | Mac | Windows | Linux |
|---|---|---|---|
| To download | 5.1 MB disk image | 6.0 MB installer, 5.0 MB ZIP | 6.7 MB AppImage, 6.3 MB `.tar.gz` |
| On the disk | 10.3 MB | 11.7 MB | 14.2 MB |

The limit was 25 MB.

- **Linux on fresh systems** (Ubuntu 24.04, Debian 13, Fedora 45, in containers): the archive starts, and says in a sentence when PipeWire, other libraries or Vulkan are missing. The AppImage could not be tried there, because the Mac's emulation does not run that kind of file.
- **Linux on a real computer** (Ubuntu 26.04, hidden desktop, volume 0): the archive and the AppImage both play all four kinds. Beam in the glass drew 462 pictures in 7 s with 61 MB, Corona in its own window 467 with 76 MB. No gaps.
- **Our small FFmpeg against Ubuntu's:** the same number of samples, loudness and peak for all 41 test files.
- **Old and new on one folder** (stage 5 and 0.1.0, in turns, on Linux): every track stays.
- **Windows:** the installer was tried on a computer in use, not on a clean one. It leaves the lists in place and nothing of its own in the registry.
  20 files chosen in Explorer: none opened without the "Player" mark, all 20 with it (tried with a file type of our own).
- **About**, opened from each package while a song plays: 0 gaps, the icon and all licences are found. Drawing it takes 0.43 ms, the list 0.14 ms (Mac).
  Reading the licences takes 1.2 ms, once, when it is first opened. This is with the icon in place; the sizes above include it.
- **Mac:** tried from the read-only disk image on the computer that built it, not on a clean one.
- **Mac, signed and approved by Apple** (2027-01-01): accepted in under half a minute, no remarks. macOS takes the image and the app as "Notarized Developer ID", also when marked as downloaded.
  Beam in the glass from the image: 1,054 pictures in 12 s, 109 MB, 0 gaps. The very first start took 2.8 s to the first sound, probably while macOS looked at the new app; ten more took 0.24 to 0.44 s.

### M4A on different versions of Windows (2027-01-01)

An M4A made by FFmpeg, and many others, say where the song starts. What Windows makes of that, in samples at 44.1 kHz with a start at 1024:

| | Windows 11 (26100.9711) | Server 2022 (20348) | Server 2025 (26100) |
|---|---|---|---|
| The clock at the first sample | 0 | 1024 | -1024, shown as 0 |
| The song began, before | exactly | 23 ms of silence first | 23 ms cut off |
| The song begins, now | exactly | exactly | exactly |

Every version gives all samples, so Earshine now measures how far the clock is off when it opens the file. Found by the first run of the tests on GitHub.
