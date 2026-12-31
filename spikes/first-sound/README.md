# First sound (throwaway)

A test, not the start of Earshine's code. It answers one question: can Blood 0.0.28 play a song and
draw a visual in time with it? On macOS, yes. On Linux, yes, after working around a freeze in Blood's
window (see below). On Windows, yes, seen only over Remote Desktop so far.

    blood build -o first_sound
    ./first_sound SONG            # Space plays and pauses, Escape quits
    ./first_sound SONG --seconds 20 --volume 0.2    # quits by itself and prints measurements

Run it from this folder: it reads `corona.wgsl` at start. Edit that file and run again to change the
visual; no rebuild needed. The test songs are not in git. To make them:

    mkdir -p songs && clang -O2 tools/mksong.c -o /tmp/mksong && /tmp/mksong songs/test.wav

## macOS, measured on 2026-12-30 (M1 Pro, macOS 27.2.1, 120 Hz, USB speakers)

| | |
|---|---|
| Sound | no gaps in 20 s; every sample given to macOS matched a fresh decode (MP3, AAC, FLAC, WAV) |
| In time | picture minus sound: median 0 ms, 98% of frames within about 7 ms |
| Kicks | 35 of 35 found, none invented, 6 ms from the written beat on average |
| Frames | 119.8 a second, 3 late of 2,378; shader takes 4.7 ms at 2200x1440 |
| Start-up | about 0.5 s to first sound, 0.6 s to first frame |
| Cost | 2.1 MB program, about 120 MB memory (about 80 MB of it pictures), 22% of one CPU core |

"In time" uses the times macOS reports for the speakers and the screen. No microphone or camera
checked it, and Bluetooth was not tried.

## Linux, measured on 2026-12-30 (Ubuntu 26.04, Intel UHD 630, PipeWire, zero volume)

The desktop was locked, so the picture was measured on a virtual 60 Hz GNOME display on the same GPU.
Nobody has watched it on a real Linux screen yet.

| | |
|---|---|
| Sound | no gaps in any run; every sample matched a fresh decode (MP3, AAC, FLAC, WAV); a 0.7 s freeze is harmless |
| Frames | 60.0 a second, 0 late, at 1100x720; 38 a second at 2200x1440, where this GPU is too slow for the shader |
| In time | flashes reached the display about 45 ms after their kick; 18 ms with `--ahead 33`. The recorder caught only 39 frames a second, so these read up to about 25 ms too late |
| Start-up | about 0.2 s to first sound and first picture |
| Cost | 1.8 MB program plus the wgpu library, about 95 MB memory, 18% of one CPU core |

**Blood's window freezes on Wayland by default.** Within a second the picture stops and never comes
back, while the sound and the app carry on. Blood's own `ui.smoke` demo does it too (12 and 47 frames
of 300). Blood asks for FIFO frames; after some frame the compositor stops answering, and Blood waits
for that answer forever. With `MESA_VK_WSI_PRESENT_MODE=mailbox` it showed every frame, in the demo as
well. `sound_linux.c` sets that. It only affects Mesa drivers (Intel, AMD), not NVIDIA's. Seen on GNOME's
Mutter 50.1 with a virtual display; not known on a real screen or other desktops.

[`screen_watch.py`](../../tools/screen_watch.py) records a virtual display and is how the freeze was found: the app's own
"pictures handed to the window" kept counting while nothing was shown. Do not trust that count alone.

### Building it on Linux

Needs Clang 19 or newer, wgpu-native v29 and the development packages for Wayland, XCB, xcb-randr,
xkbcommon, FreeType, HarfBuzz, Fontconfig, D-Bus, PipeWire and FFmpeg. Blood only accepts headers in system
folders or in the `include` folder beside the compiler's `bin`, so a `BLOOD_CC` wrapper must sit in
the same prefix as the unpacked headers.

## Windows, measured on 2026-12-30 (Windows 11, i7-7700K, GTX 1060, zero volume)

Run over Remote Desktop, whose screen refreshed 32 times a second and which supplies its own sound device.
Frame rate and timing need repeating at the PC itself.

| | |
|---|---|
| Sound | no gaps in any run; every sample matched a fresh decode (MP3, AAC, FLAC, WAV); a 0.7 s freeze is harmless |
| Frames | 32 a second, all that screen allows, at 1100x720 and at 2200x1440; the window never froze |
| In time | flashes showed about 55 to 85 ms after their kick, about 10 ms with `--ahead 66`. The watcher looked only 16 times a second, so single readings can be 60 ms late |
| Start-up | about 1.3 s to first sound and first picture |
| Cost | 1.9 MB program plus a 5.4 MB wgpu library, 9% of one CPU core, about 110 MB memory (150 MB at 2200x1440) with our build of wgpu |

### Where the memory went

An earlier version of this page said 480 MB. That counted memory Windows had only promised, which Mac and
Linux figures leave out. "In use" below is what Task Manager shows. All in MB, 1100x720, same PC:

| | In use | Promised | Graphics card |
|---|---|---|---|
| Blood's window and the sound, no visual | 62 | 132 | 79 |
| wgpu as downloaded, any graphics system | 179 | 489 | 477 |
| wgpu as downloaded, Vulkan only | 155 | 460 | 474 |
| wgpu built with small memory blocks, Vulkan only | 103 to 109 | 230 | 114 |

wgpu asks the graphics driver for memory in blocks of 128 MB or more, plus 64 MB ones for ordinary memory; a frame here
needs about 3 MB. Its small-block setting is not reachable from C, so [the patch](../../tools/wgpu-small-memory.patch)
changes that one line. Memory did not creep up over 40 s, apart from the test's own recording of the sound.

- With the patch, Direct3D 12 and OpenGL use about the same in-use memory (118 and 111). Unpatched, Direct3D 12 used most (229).
- Not tried: small blocks on Linux, where wgpu adds little (about 82 without the visual, 92 with it).
- The report now lists memory after each start-up step. `ES_BACKEND=vulkan|dx12|gl` and `ES_NO_PICTURE=1` repeat the comparison.

To rebuild the library: get wgpu-native v29.0.1.1 with its submodules, apply the patch, set `LIBCLANG_PATH` to
LLVM's `bin`, and run `cargo build --release --locked --no-default-features --features wgsl,vulkan` with Rust 1.93 (about a minute).

[`win_watch.c`](../../tools/win_watch.c) is the Windows version of the screen watcher. It now lives in the project's `tools` and reads only Earshine's window.

### Building it on Windows

Needs Blood, Clang, Microsoft's C++ build tools and the Windows SDK. Unpack wgpu-native v29 (msvc
release) into `wgpu/` here, and put `wgpu_native.dll` beside the program: ours (above), or the larger one from `wgpu/lib`. The first build took 71 s,
later ones 2 s. An SSH login cannot open windows on the desktop; use a scheduled task set to run as the
signed-in user.

Small bug left in: the song title shows the whole path, because `main.blood` splits only on `/`.

## What to carry into the real app

- **Build wgpu ourselves with small memory blocks and one graphics system.** On Windows that cut its cost from about 117 MB to 45 MB.
- **Feed the sound from its own thread.** Here the window loop does it. A 0.7 s freeze is harmless,
  a 2 s freeze is a gap. Anything that holds the window up for longer than the 1.4 s buffer will be heard.
- **Aim each picture at the moment it will be seen.** Ask which sample will be heard when this frame
  reaches the screen, and analyze around that one. The delay is learned from real frames.
- **Draw on the window's own GPU queue.** On another queue the window can show the previous picture
  (anomalyco/blood#10734). `blood_mac_set_post_pass` gets that queue; there is no Blood API for it.
- **On Linux and Windows the picture goes through memory.** Blood cannot show our GPU texture there
  (anomalyco/blood#420 for Linux), so each frame is drawn, copied back and uploaded again. That adds
  a frame of delay and gets expensive on big windows. It can be aimed for, as `--ahead` shows.
- **Measure what reaches the screen**, not what was handed to the window.
- **Budget the shader.** The first version took 13 ms a frame and dropped to 93 frames a second.
  Visuals written by other people will do the same, so the app needs a way to cope.
- **Blood's portable shaders have no arrays or textures.** The 16 bands travel as four `vec4f`s. A
  waveform or a previous-frame effect needs something more.

## Not tested

Windows without Remote Desktop, a real Linux screen, NVIDIA or AMD on Linux, X11, dragging or resizing the window while
playing, changing speakers mid-song, and songs with damaged data.

`app.m` is macOS only. `port.c` is shared by Linux and Windows, with one sound file for each.
