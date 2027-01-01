# Earshine build plan

How the app in [PRODUCT.md](../PRODUCT.md) gets built. PRODUCT.md says what and why; this says how and in what order.
It rests on the [first-sound test](../spikes/first-sound/README.md), which played a song with a visual in time on macOS, Linux and Windows.

**Status:** approved by the owner on 2026-12-30. Written against Blood 0.0.28.

Everything here is a proposal except where it quotes a Decided item. [Stage 1](plans/stage-1-sound.md),
[stage 2](plans/stage-2-player.md), [stage 3](plans/stage-3-visualizer.md), [stage 4](plans/stage-4-visuals-from-anyone.md) and
[stage 5](plans/stage-5-editor.md) are built. Of [stage 6](plans/stage-6-release.md) the packages are
built and nothing is signed or published. Each stage got its own
detailed plan when the one before it was finished, because Blood releases every day or two and the details would be
out of date.

## The approach

Three ways to build it were considered:

| Way | For | Against |
|---|---|---|
| **A. Blood app, thin C layer (recommended)** | Works today. Nearly all of the app is Blood, which is the point of the project. The C parts were proven by the test. | We maintain some C for each system. |
| B. Only what Blood offers | No C at all. | Not possible yet: Blood has no sound output, no MP3 or AAC, and no file dropping. Its sound pull requests have not been merged. |
| C. A ready-made C or C++ audio and UI toolkit | Mature. | Gives up Blood's own UI library, which is Decided, and most of the reason to do this. |

With A, each piece of C sits behind a small Blood interface. When Blood gains the feature, that piece is swapped out and nothing else changes.

## How it fits together

```
 files ─▶ decoder ─▶ feeder ─▶ 1.4 s buffer ─▶ speakers
          (C)        (Blood     (C)            (C)
                      task)        │
                        │          └─ clock: what is heard right now
                        ▼                         │
                    ears: beats, bands, ◀─────────┘
                    drums, melody (Blood)
                        │
                        ▼
                    visual (shader + optional script) ─▶ window (Blood UI)
```

| Package | Job | Language |
|---|---|---|
| `tags` | Names, lengths and covers from the files. | Blood |
| `core` | Queue, playlist, edits. No access to files, sound or screen, so every rule is tested on its own. | Blood |
| `sound` | Decoding, feeding, output, and the clock that says which sample is being heard. | Blood, with C in `sound/native/` |
| `ears` | Turns sound into one shared set of signals for every visual. | Blood |
| `visual` | Loads visuals, builds their controls, runs their scripts, draws them. | Blood, with C in `visual/native/` |
| `look` | Colours, type, motion and our own controls. | Blood |
| `desk` | What Blood's windows lack: dropped files, file dialogs, the Linux title bar, media keys, a file held for one program. | Blood, with C in `desk/native/` |
| `app` | Windows, keyboard, wiring. | Blood |

### Rules that come from the test

1. **Sound never waits for the window.** A background task feeds the buffer. Checked on the Mac on 2026-12-30: with the main program frozen for 5 s, the task kept a stand-in sound device fed with nothing missing.
2. **The sound callback never waits.** No locks, memory requests or file access in it.
3. **Pictures are drawn for the moment they will be seen**, using the sound that will be heard then.
4. **Visuals run on a budget.** A visual that is too slow drops to a lower resolution, then is stopped with a message. Playback never notices.
5. **Measure what reaches the screen**, not what was handed to the window. On Linux those differed.
6. **Pin the Blood version.** Upgrade on purpose, one version at a time, with all checks run on all three systems.

### Two choices worth knowing about

**One picture engine on all three systems.** Visuals are written in WGSL, a standard shader language. Drawing them with
wgpu everywhere, the Mac included, makes a visual look the same on every system and allows effects that build on the
previous frame, which Blood's own portable shaders cannot do. The test used wgpu only on Linux and Windows. Stage 3
starts by proving it on the Mac. If that fails, the Mac keeps the test's method and those effects wait.

**Scripts are Lua**, run by Blood's own `lua` package. It is sandboxed, with limits on steps and memory, and has no file or
network access. It is marked *early*, so stage 4 starts by timing it. If it is too slow or breaks, visuals ship as shaders with
sliders and scripts follow later.

## Stages

Each stage ends with something that runs on all three systems and is worth using. Order follows the priorities:
player, then visualizer, then editor.

### Stage 1: Sound you can trust

A plain window that plays the files it is given: play, pause, seek, volume, next and previous, with no gap between
tracks. Detailed in [stage-1-sound.md](plans/stage-1-sound.md).

**Done when:** all four formats play correctly on all three systems, a 5 s freeze of the window is inaudible, changing
headphones mid-song recovers, and size, memory and start-up are measured.

### Stage 2: The player

Detailed in [stage-2-player.md](plans/stage-2-player.md). Built and reviewed on 2026-12-31. What is left is the owner's: trying it at the
Linux and Windows screens, and the week of daily use.

1. **Pick the look first.** Three directions as pictures, chosen by the owner before any styling code.
2. Playlist: add files and folders, drag to reorder, remove, save, reload where you left off. M3U8 files, so playlists open in other players.
3. Shuffle, repeat, and track names and cover art from the files' tags.
4. Drop files on the window, and file dialogs. Blood has no drops, and no dialogs on Linux ([#166](https://github.com/anomalyco/blood/issues/166), [#12700](https://github.com/anomalyco/blood/issues/12700)); re-check first, then write our own in `desk`.
5. Keyboard for everything. Keyboard and headset media keys if time allows ([#1854](https://github.com/anomalyco/blood/issues/1854)).
6. Designed empty, loading and error states.

**Done when:** the owner uses it for a week in place of their usual player and the list of annoyances is empty.
A 10,000-track playlist scrolls smoothly.

### Stage 3: The visualizer

Detailed in [stage-3-visualizer.md](plans/stage-3-visualizer.md), planned and built on 2026-12-31. It ships with two visuals, Corona and Beam.

1. Prove wgpu on the Mac, showing its picture in Blood's window without the one-frame lag in [#10734](https://github.com/anomalyco/blood/issues/10734).
2. `ears`: waveform, spectrum, loudness, beats and tempo, and drums split from melody. All live, no machine learning. Tested against songs whose beats are known.
3. The first visual, taken all the way to excellent, then two to four more that look nothing like it.
4. Pop-out window and full screen.
5. Slow-visual handling (rule 4).

**Done when:** flashes land within 20 ms of the beat on real screens, and playback has no gaps with every visual at full screen.

### Stage 4: Visuals from anyone

Detailed in [stage-4-visuals-from-anyone.md](plans/stage-4-visuals-from-anyone.md). Lua was timed for it and is fast enough.

A visual is a folder: a shader, an optional script, and a name. Drop it in and it appears.

1. Its settings become sliders and switches automatically, from notes in the shader (the format of Blood's `shader` package).
2. Saving the file updates the picture while it plays.
3. Scripts, with limits.
4. Broken visuals show a readable error in place of the picture.
5. A guide for writing one, tested by having an agent write a visual from the guide alone.

**Done when:** deliberately bad visuals (endless loops, huge memory use, broken code) cannot disturb the sound.

### Stage 5: The editor

Detailed in [stage-5-editor.md](plans/stage-5-editor.md), approved by the owner on 2027-01-01 with all six of its suggestions, and built that day. What was decided on the way is in [stage-5-decisions.md](plans/stage-5-decisions.md).

Edits are kept as a list of instructions ("use this stretch, fade it"), so the original file is never touched and undo is instant.

1. Waveform view: zoom, select, play the selection.
2. Trim, copy, paste, delete, normalize, fade in, fade out. Undo and redo.
3. Save as a new WAV or FLAC file. Replacing the original is a separate, explicit choice.

**Done when:** every operation is exact to the sample, and cuts make no clicks.

### Stage 6: Release

Installers for each system, signing, an icon, a website or README worth showing, and a final pass at each machine's own
screen and speakers. On Linux it carries its own small FFmpeg, so it does not depend on which version the user has.

## Lightweight limits

The owner confirmed the first three on 2026-12-31, and 250 MB with a visual in full screen. The download size is a proposal until it can
be measured. The last column is from the first test; [measurements.md](measurements.md) has the current numbers.

| | Limit | Measured in the test (macOS / Linux / Windows) |
|---|---|---|
| Memory, playing with a visual at 1100x720 | 150 MB | 122 / 94 / 110 MB |
| Memory, playing without a visual | 100 MB | not measured / 82 / 62 MB |
| Launch to first sound | 1 s | 0.5 s / about 0.2 s / 1.0 to 1.3 s |
| Download size | 25 MB | not packaged yet; program plus libraries was 2 to 8 MB |

## Risks

| Risk | What we do |
|---|---|
| Blood changes under us almost daily | Rule 6. The C layer is ours, so sound does not depend on Blood's drafts. |
| Blood's Linux window can freeze within a second | The workaround works on Intel and AMD graphics only, so NVIDIA is unknown. Report it to Blood (drafted for the owner's approval first), re-check at each upgrade. |
| Pictures on Linux and Windows are copied through memory | Costs about 1 ms a frame at normal size and 2.5 ms at 2200x1440, plus a frame of delay. Acceptable until Blood can share pictures directly ([#420](https://github.com/anomalyco/blood/issues/420)). |
| On GNOME, Blood's window has no title bar | Open it as an X11 window, which the desktop frames. Tried for 16 s on a virtual screen. Sharpness at 125% or 150% scaling and full screen are not checked. |
| Slow graphics chips | The test's Linux machine managed only 38 frames a second at 2200x1440. Rule 4 lowers the resolution when a visual runs late. |
| Windows and Linux have not been seen on their own screens | Stage 1 ends with a run at each machine. |
| Linux on ARM is in the brief, but none of our machines runs it | Build it, and call it untested until someone tries it. |
| No screen reader support in Blood on Linux | Known gap for now. macOS and Windows get labels on every control. |

## Decisions for the owner

| Decision | Needed before | Suggestion |
|---|---|---|
| Is this the right approach and order? | Stage 1 | Yes, approach A |
| License | The code is made public | MIT, as in PRODUCT.md |
| Where the code lives, and when it becomes public | Automatic checks on GitHub, which need it | A private repository now, public at stage 3 when there is something to see |
| Which look | Stage 2 | Chosen on 2026-12-31: Hi-fi, see [look.md](look.md) |
| Saving edits as WAV and FLAC only | Stage 5 | Agreed on 2027-01-01 |
