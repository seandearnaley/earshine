# Stage 3: The visualizer. Implementation plan

> **For agentic workers:** use superpowers:subagent-driven-development or superpowers:executing-plans to work through
> this task by task. Tick the boxes as you go.

**Goal:** visuals that are absolutely over the top and visibly driven by the music, in the window's glass, in a window of their own and
full screen, on macOS, Linux and Windows.

**Architecture:** the sound buffer already holds up to 1.4 s that nobody has heard yet. A new package, `ears`, reads that sound early and
writes down what happens in it, so a beat is known before it is heard. A second new package, `visual`, draws a shader file with wgpu for
the moment the picture will be seen, and hands the window only finished pictures. A visual that is too slow gets a smaller picture, then
is stopped. The sound never waits for any of it.

**Tech stack:** Blood 0.0.28 with `audio` (FFT) and `shader` (a visual's settings); C with wgpu-native v29.0.1.1, built by us; WGSL.

**Spec:** [PRODUCT.md](../../PRODUCT.md), the [build plan](../build-plan.md) and [look.md](../look.md). Lessons from the first test are in the
[first-sound README](../../spikes/first-sound/README.md): read its C, do not copy it in unread.

## Global constraints

- Everything in stage 1's [global constraints](stage-1-sound.md#global-constraints) still holds, and what stage 2 set: the window looks the
  same on all three systems, every control has a name and works from the keyboard, and tests never touch the person's session.
- **A visual never disturbs the sound.** No lock is shared with the sound callback, and nothing in `ears` or `visual` is called from the feeder.
- No machine-learning model.
- Memory: at most 150 MB playing with a visual at 1100x720, 100 MB with the visualizer off. Full screen has a limit of its own, see the decisions.
- A flash is seen within 20 ms of its beat being heard, on real screens.
- A visual is a WGSL file. The same file gives the same picture on every system.
- The word on screen is "visual", never "plugin" or "shader".
- wgpu-native v29.0.1.1 is pinned, with `tools/wgpu-small-memory.patch` and one graphics system each: Metal, Vulkan, Vulkan.

## Review focus

The five things most likely to bite someone that the brief does not mention. Each has a test in the task shown.

1. Seeking, pressing Next or changing what follows while the visualizer is ahead of the music: no beat of the old song is shown (tasks 2 and 4).
2. A person who is sensitive to flashing light: never more than three big flashes a second, whatever the visual or the song does (task 5).
3. A very quiet song, a very loud one, speech, silence, one channel only: the picture still lives, and nothing claims a beat that is not there (tasks 3 and 4).
4. No usable graphics device, or one that goes away (sleep, a driver update, Remote Desktop): the music plays on, and the glass says so in one sentence (tasks 1 and 6).
5. Full screen in daily life: a second display with another refresh rate or scale, the computer's own screen saver, the way back out (tasks 6 and 7).

## What was checked for this plan

Tried on the Mac on 2026-12-31 with throwaway programs outside the project, using wgpu 31 because it was already there. Version 29 has the same Metal calls in its header.

| Question | Answer |
|---|---|
| Can Blood's window on the Mac show a wgpu picture without copying it? | Very likely. wgpu runs on the same Metal device object as the window, and its textures have the use the window asks for. Not yet seen in a window: that is task 1. |
| The one-frame lag of [#10734](https://github.com/anomalyco/blood/issues/10734) | Avoidable: hand the window only pictures wgpu reports as finished, and draw for one frame later. |
| Cost of a picture on an M1 Pro, with the previous frame as input | 2.4 ms at 1100x720, 4.0 at 2200x1440, 5.4 at 3840x2160, middle of 240 each. The window's thread is busy for 0.7 ms of it. |
| Memory of that program | 34, 93 and 215 MB. Three pictures of 8 bytes a pixel are too much for full screen, hence the picture's largest size below. |
| Does a broken shader crash? | No, it comes back as an error. |
| Can a visual use sound, a texture and the previous picture, and still get its settings from Blood's `shader` package? | Yes, with `shader.gpu_source`. It adds Blood's helpers itself. wgpu accepted the result. |
| Cost of listening | About 75 µs for each 11 ms of sound, under 1% of one core. No task of its own is needed. |
| Drums and melody | The usual method (steady over time is melody, wide in pitch is drums) works. On our test song the melody found follows the real one (0.77 of 1) and not the drums (0.01). The drums found follow the real ones less well (0.62, and 0.30 with the melody). |
| Tempo | 128 found from any 8 s of a song written at 128. |
| When a hit begins | With 2048 samples: 30 ms late. With 512: 1 to 3 ms early. So short windows decide *when*. |
| Whether it is a kick | **Not solved.** A first rule met 82 of 111 kicks and named 114. Task 4 has to do better. |
| Full screen | Blood has it on all three systems, but does not say whether a window is full, and cannot hide the pointer. `desk` has to. |

## Files

```
tools/build_wgpu.sh      builds the pinned library into visual/wgpu/ (not in git)
tools/make_songs.c       test songs whose beats, drums and melody are known; from the spike's mksong.c
sound/native/engine.c    changed: reading sound that is still to come
ears/                    new package, caps: []
  ears.blood             the steps of listening, and what is known up to where
  spectrum.blood         bands, loudness, waves, drums and melody
  hits.blood             kicks, snares, hats
  beat.blood             tempo and where in the beat we are
visual/                  new package
  visual.blood           a visual: its file, name and settings; what its shader is given
  given.wgsl             the inputs and helpers every visual gets
  gpu.blood              the interface to C
  budget.blood           how large the picture may be, and when to give up
  aim.blood              for which moment the next picture is
  native/visual.h        the C interface below
  native/visual.c        wgpu, the same on every system
  native/webgpu/         wgpu's two header files, with their licence
visuals/corona.wgsl      the first visual; more in task 10
app/eyes.blood           what the window knows about the visualizer: on, where, which
app/window.blood, app/main.blood, app/session.blood    changed
desk/                    changed: full or not, the pointer, the screen saver
docs/look.md, docs/visuals.md    the visualizer's look; what a visual is given (stage 4's guide grows from it)
```

---

### Task 1: One picture engine, proved in the window

This comes first because everything else rests on it. **If step 5 fails on the Mac**, stop and tell the owner: the build plan's way out
(the Mac keeps the test's method, effects that build on the last picture wait) changes tasks 5, 9 and 10.

**Files:** create `tools/build_wgpu.sh`, `visual/package.blood`, `visual/gpu.blood`, `visual/native/*`, `visual/gpu_tests.blood`; modify `workspace.blood`, `app/package.blood`, `.gitignore`

**Produces:** in `visual/native/visual.h`, used from the window's thread only:

```c
uint32_t es_vis_open(void);                 // 1 when a graphics device is ready
void     es_vis_close(void);                // gives all its memory back
uint64_t es_vis_error(char *text, size_t room);
uint32_t es_vis_load(const char *wgsl, size_t bytes);         // 1 when ready to draw; else the one before stays
void     es_vis_sound(const float *rows, size_t floats);      // the heard and past textures of task 5
uint32_t es_vis_draw(uint32_t w, uint32_t h, const uint8_t *frame, size_t frame_bytes,
                     const uint8_t *sound, size_t sound_bytes, const uint8_t *params, size_t params_bytes, uint64_t tag);
                                            // 0 when all three pictures are still in use: skip this one
uint64_t es_vis_newest(uint64_t *tag, uint32_t *w, uint32_t *h, uint64_t *took_ns);
                                            // the newest finished picture; 0 when none is new. Mac: its Metal texture
uint64_t es_vis_pixels(uint8_t *rgba, size_t bytes);          // Linux and Windows: that picture's pixels
uint32_t es_vis_lost(void);                 // 1 when the device is gone; close and open again
```

In Blood the service is `visual.Gpu`, with the same names without `es_vis_`. The C side never waits: it asks wgpu with
`wgpuDevicePoll(device, false, ...)`. On the Mac the picture goes to `bind_external(.MetalTexture)`, elsewhere to `replace_image`, as covers do.

- [ ] **Step 1:** Write `tools/build_wgpu.sh`: checks the source against a checksum kept in the script, applies the patch, builds with `--locked --no-default-features --features wgsl,metal` (or `vulkan`), and says in one line what is missing if Rust or Clang is. **Needs the owner's yes first:** it downloads the source and its Rust parts on all three computers.
- [ ] **Step 2: Write the failing tests** (without a window; on a computer without a graphics device they say "skipped", not "passed")

| Test | Asserts |
|---|---|
| `"a plain colour comes back"` | a shader giving `vec4f(1.0, 0.5, 0.0, 1.0)` at 64x64: every pixel 255, 188, 0 (light to screen numbers), give or take 1 |
| `"the last picture can be built on"` | a shader adding 0.1 to the picture before: after 5 pictures 0.5, give or take 0.01 |
| `"only finished pictures are handed out"` | 200 pictures, each filled with its own tag: `newest` never gives a pixel that differs from the tag it names |
| `"a broken visual leaves the one before"` | `load` gives 0, `error` names a line, and `draw` still gives the old picture |
| `"other sizes, also silly ones"` | 1x1, 1100x720, 720x1100 and back, 50 times: right size every time, memory at the end within 5 MB of the start |
| `"closing gives the memory back"` | open, draw, close, 20 times: within 5 MB |
| `"no device is an answer"` | with `ES_VIS_NONE=1`, `open` gives 0 and `error` a sentence |

- [ ] **Step 3:** Run `blood test visual`. Expected: refused, `visual.Gpu` not defined.
- [ ] **Step 4:** Implement. Two 16-bit pictures to build on, three 8-bit ones to hand out. Link the library into the program on macOS and Linux; on Windows it is a DLL beside it, loaded on first use, as in the test.
- [ ] **Step 5: Prove it in the window.** A throwaway program in the scratch folder shows pictures that carry their number as black and white blocks, for 30 s, on each system. Read the window back (`Window.screenshot` on the Mac, the spike's screen watchers elsewhere). Expected: never a torn or older number, 0 pictures out of order. Write the result into `docs/measurements.md`.
- [ ] **Step 6:** Run `tools/check.sh` on all three systems. Commit `feat(visual): draw with one engine on all three systems`

### Task 2: Sound that is still to come

**Files:** modify `sound/native/engine.c`, `engine.h`, `sound/device.blood`, `sound/device_tests.blood`; create `tools/make_songs.c`

**Produces:** in `sound.Out`:

```blood
/// Copies what was pushed from position `from` on. Gives the number of frames; 0 when that is no longer, or not yet, there.
fn ahead(from: u64, mut stereo: [f32]) -> u64 = "es_out_ahead"
/// The lowest position whose sound was replaced since the last question, or `u64.MAX`.
fn redone() -> u64 = "es_out_redone"
/// What is heard next after a seek or a new song starts here.
fn dropped() -> u64 = "es_out_dropped"
```

`unpush` notes the position in `redone` *before* it moves the end back, so a reader that asks `redone` first can never keep old sound unknowingly.
What `ahead` gives does not have the volume in it, so a visual dances at volume 0 too.

`tools/make_songs.c` writes, from one seed and as raw 32-bit samples: the whole song, its drums alone, its melody alone, and a text file with the time and
kind of every hit. Kinds: `four` (128 to the minute, the spike's song), `slow` (76, brushes and piano), `fast` (174, broken beat), `speech` (noise bursts without a beat), `quiet` (`four` at 1% of its level).

- [ ] **Step 1: Write the failing tests:** `"sound can be read before it is heard"` (push a ramp, read it all back before any is played, exact); `"what is not there is not made up"` (asking past the end gives fewer frames, asking for overwritten sound gives 0); `"a changed end is told"` (`unpush(9000)`, push other sound: `redone` gives 9000 once, then `u64.MAX`, and `ahead(9000)` gives the new sound); `"a seek is told"` (`dropped` equals `pushed` at the moment of the drop); `"reading while it plays"` (10 s with the feeder and the null output running: every frame read equals the frame that is later played).
- [ ] **Step 2:** Run `blood test sound -k "ahead"` and the others by name. Expected: refused, no such function.
- [ ] **Step 3:** Implement with the same atomic order as `es_out_peek`. No locks.
- [ ] **Step 4:** Run `tools/check.sh` on all three systems. Commit `feat(sound): read what is still to come`

### Task 3: Ears: how it sounds

**Files:** create `ears/package.blood`, `ears/ears.blood`, `ears/spectrum.blood`, `ears/spectrum_tests.blood`, `ears/testdata/` (from task 2's tool, 8 s each)

**Produces:**

```blood
pub const STEP: u64 = 512          // about 11 ms; at more than 50,000 Hz frames are averaged in twos or fours first
pub const BANDS: u64 = 96          // 40 to 16,000 Hz, equally wide to the ear
pub const WAVE: u64 = 512
pub struct Signals {
    // all 0 to 1
    pub loud: f32, pub bass: f32, pub mid: f32, pub treble: f32, pub drums: f32, pub melody: f32
    pub kick: Hit, pub snare: Hit, pub hat: Hit                      // task 4
    pub beat: f32, pub bpm: f32, pub sure: f32                       // task 4
    pub bands: Vec<f32>, pub left: Vec<f32>, pub right: Vec<f32>     // waves: -1 to 1
}
@derive(Copy) pub struct Hit { pub level: f32, pub since: f32, pub count: u32 }
```
`Ears.new(rate: u32)`, `start(mut e, at: u64)` (after a seek or a new song), `wants(e) -> u64` (the next position to feed), `feed(mut e, stereo: [f32])`,
`forget_after(mut e, at: u64)`, `known(e) -> u64` (final up to here), `read(mut e, at: u64, mut s: Signals)`.

How it works:
- Every step stores one row: the 96 bands from a window of 2048. Everything else is worked out from the rows, so forgetting is cutting rows off.
- Drums and melody: for each band, the middle value of 17 steps around (steady) against the middle of 17 bands around (wide), shared by their squares. This needs 8 steps of sound to come, 90 ms.
- Levels are measured against the loudest of the last 10 s, at least -50 dB, so a quiet song dances too and silence stays dark.
- `read` rises at once and falls to nothing in 600 ms, like the level display. Past `known` it gives the last that is known, falling.

- [ ] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"a tone is in its band"` | sines at 60, 440 and 9,000 Hz at 44,100, 48,000 and 96,000: the loudest band is the right one, or its neighbour |
| `"drums are told from melody"` | on `four`, curves over time, 1 is the same: melody found and real at least 0.75, drums found and real at least 0.6, and each at least 0.25 closer to its own than to the other |
| `"a quiet song dances like a loud one"` | `quiet` against `four` from second 3 on: `loud`, `bass` and `drums` differ by less than 0.05 |
| `"silence is dark and stays finite"` | 5 s of nothing, then samples of 0, 1, -1 and not-a-number: every signal is a number from 0 to 1 |
| `"one channel"` | sound only on the left: `right` is flat, `loud` is not |
| `"cut into any pieces"` | the same song fed in pieces of 1 to 5,000 frames gives the same signals, exactly |
| `"forgetting leaves nothing behind"` | feed A, forget after x, feed B from x: the same as feeding A's beginning and B at once |
| `"listening is cheap"` | release build: 60 s of sound in under 0.6 s |

- [ ] **Step 2:** Run `blood test ears`. Expected: refused, `Ears` not defined.
- [ ] **Step 3:** Implement with `audio.fft_radix2_inplace` and `audio.hann_window`. No memory is asked for after `new`.
- [ ] **Step 4:** Run `tools/check.sh`. Commit `feat(ears): hear bands, loudness, drums and melody`

### Task 4: Ears: hits and the beat

**Files:** create `ears/hits.blood`, `ears/beat.blood`, `ears/hits_tests.blood`, `ears/beat_tests.blood`; modify `ears/ears.blood`

**Consumes:** task 3's rows. **Produces:** `Signals.kick`, `snare`, `hat`, `beat`, `bpm`, `sure`.

- **When:** windows of 512 every 128 samples; a hit begins where the sum of what grew in all pitches has its peak. **What:** the 40 ms after that moment against the
  40 ms before, in the lows (30 to 130 Hz), the middle (1,500 to 6,000) and the highs (above 7,000). One moment can be a kick and a hat at once.
- `level` is 1 on the hit and gone after 300 ms, `since` is seconds, `count` never goes down in a song.
- Tempo: how well the last 8 s of growth match themselves one, two, three and four beats later, from 60 to 200 to the minute, leaning towards 120.
  `beat` goes from 0 to 1 and is pulled towards the hits by at most 5 ms a beat, so it never jumps. `sure` is below 0.3 when no tempo stands out, and `beat` then stands at 0. (Since the review: a beat that is there stays until `sure` is below 0.15.)

- [ ] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"kicks are found where they are"` | `four`: at least 95 of 100 kicks met, at most 5 of 100 named wrongly, every one within 10 ms, half of them within 4 |
| `"snares too"` | `four` and `fast`: at least 85 met, at most 15 wrong, within 10 ms |
| `"tempo"` | `four` 128, `slow` 76, `fast` 174 or 87, each within 1 after 8 s |
| `"the beat falls on the kicks"` | `four` from second 10: `beat` at each kick within 0.03 of 0 or 1 |
| `"no beat is claimed in speech"` | `speech`: `sure` below 0.3 throughout |
| `"a seek forgets the old song"` | `four`, then `start` and `slow`: no hit before the first one `slow` has, and the tempo is 76 within 8 s |

- [ ] **Step 2:** Run `blood test ears -k "kicks"` and the others. Expected: fail, nothing is found.
- [ ] **Step 3:** Implement. Tune only on the made songs of seeds 1 to 3, and check with seeds 4 to 6, so that the rule fits music and not one song.
- [ ] **Step 4:** Listen for real: a small tool prints hits for the owner's own songs, if they name some. Note what is wrong in the task's commit, do not tune to one song.
- [ ] **Step 5:** Run `tools/check.sh`. Commit `feat(ears): find hits and the beat`

### Task 5: What a visual is, and what it is given

**Files:** create `visual/visual.blood`, `visual/given.wgsl`, `visual/visual_tests.blood`, `docs/visuals.md`, `visuals/corona.wgsl` (the test's shader, moved over as it is); modify `visual/native/visual.c`

**Produces:** `visual.load(id: str, text: str) -> Visual fails { Error }`, `Visual.name`, `Visual.about`, `Visual.wgsl`, `Visual.pack_params(v) -> Vec<u8>`,
`pack_sound(s: ears.Signals, calm: bool) -> Vec<u8>`, `find(folder: str) -> Vec<str>` (ids of the files in it, by name).

A visual is one file: notes for its name and settings in the format of Blood's `shader` package, `struct Params`, and `fn shade(uv: vec2f, px: vec2f) -> vec4f`. Beside Blood's
own `frame` and helpers it may use:

| | |
|---|---|
| `sound.loud` `.bass` `.mid` `.treble` `.drums` `.melody` | 0 to 1 |
| `sound.kick` `.snare` `.hat`, and `.kick_since` `.snare_since` `.hat_since`, `.kick_count` | 1 on the hit, then falling; seconds; a number that changes with each kick |
| `sound.beat` `.bpm` `.sure` | where in the beat; tempo; how sure |
| `band(x)`, `band_past(x, seconds)` | the spectrum from deep (0) to high (1), now or up to 2.5 s ago |
| `wave_left(x)`, `wave_right(x)` | the sound itself, 512 samples, -1 to 1 |
| `before(uv)` | the picture before this one |

Values above 1 are allowed and wanted: glow needs them. So the entry point is ours, not Blood's, which cuts them off. A last pass, the same for
all visuals, brings the picture to the screen's range with soft highlights and fine grain against stripes.

**Flash guard, in that last pass, always on.** It keeps the picture's average brightness, and that of its red share, from rising by more than 10% of
the screen's white more than three times in any second: the fourth rise is held down until its second is over. This follows the "three flashes" rule of the web's
accessibility guidelines, measured over the whole picture and, since the review, over each of twelve parts of it. **Calm**, a switch, goes further: hits rise over 150 ms instead of at once, and the average never rises faster than 10% in a third of a second.

- [ ] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"a visual says what it is"` | name, about text and settings with ranges and defaults, from a file with one of each kind |
| `"mistakes name their line"` | a typo in line 7 gives an error with 7 in it, counted in the person's own file |
| `"every signal arrives"` | for each name in the table: a test visual that paints it gives the packed value back, within 1 of 255 |
| `"the past moves by time, not by pictures"` | one loud step, drawn at 60 and at 144 pictures a second: `band_past` shows it at the same age |
| `"trails last equally long"` | the same at 60 and 144 pictures a second, with the helper `fade(seconds)` that visuals use on `before` |
| `"never more than three flashes a second"` | black and white swapped 5, 10 and 30 times a second for 3 s, also in red, also on a tenth of the picture: at most 3 rises over 10% in any second |
| `"two kicks a second pass untouched"` | the same at 2 a second: full height |
| `"calm is calm"` | with Calm on, no rise over 10% within a third of a second |

- [ ] **Step 2:** Run `blood test visual -k "flash"` and the others. Expected: refused, `visual.load` not defined.
- [ ] **Step 3:** Implement. The guard keeps its state in a texture of one pixel, so nothing is read back.
- [ ] **Step 4:** Write `docs/visuals.md` from the table. Run `tools/check.sh` on all three systems. Commit `feat(visual): give every visual the same ears`

### Task 6: The visualizer in the program

**Files:** create `app/eyes.blood`, `app/eyes_tests.blood`; modify `app/window.blood`, `app/main.blood`, `app/session.blood`, `look/icons.blood`, `desk/*`, `docs/look.md`

**Produces:** `enum Spot { Glass, Own, Full }`, `struct Eyes { on: bool, spot: Spot, id: str, calm: bool, why: str }`; `Win.Visual`; in `desk`: `full(window) -> bool`,
`pointer(show: bool)`, `keep_awake(on: bool)` (the display, only for full screen while playing).

- **On the glass** the visual fills it, behind cover, title and time, in place of the level display. A shade under the text keeps it at 4.5:1 or better over the brightest picture.
- **In a window of its own** (480x270 at first, at least 240x135, place and size remembered) the picture goes to the edges. The glass shows the level display again: one picture is drawn, never two.
- **Full screen** is that window made full. A new track's title and artist show for 4 s in the glass's face. The pointer hides after 2 s of rest.
- On the glass and in its own window three small keys appear while the pointer or the keyboard is there: next visual, own window, full screen.

| Keys | |
|---|---|
| F | full screen and back |
| W | own window and back |
| X, Shift+X | next visual, previous |
| L | visualizer off and on (off: the level display, as now) |
| C | calm |
| Escape | leaves full screen, to where the visual was before |

All the player's keys work in the visual's window too. The session remembers all of `Eyes` but `Full`, and an old session file opens as before.
While paused the picture settles for 2 s, then nothing is drawn. A window that is covered or minimised is not drawn for. Off gives the graphics memory back.
When the system asks for reduced motion, Calm is on until the person switches it off. `desk` asks the system for that.

- [ ] **Step 1: Write the failing tests:** one per row of the table; `"one picture at a time"`; `"Escape goes back to where it was"`; `"closing its window puts the visual back on the glass"`; `"no graphics device"` (glass shows the level display and "Visuals need a graphics card that Earshine can use. The music plays on."); `"a lost device comes back by itself"` (tried again after 1, 2 and 4 s, then the sentence); `"an unknown visual in the session"` (the first one is taken); `"quiet when paused"` (no picture asked for 2 s after Pause); `"the text stays readable"` (contrast over white, computed); `"the display stays on only for full screen music"` (full and playing: on; paused, left or closed: off); `"reduced motion starts calm"`.
- [ ] **Step 2:** Run `blood test app -k "visual"`. Expected: refused, `Win.Visual` not defined.
- [ ] **Step 3:** Implement. The window's loop, each turn: ask `redone` and `dropped`, feed `ears` at most 16 steps, take the newest picture, hand over the next. Blood does not say whether its window is full, so `desk` asks the system: a person can also leave by the system's own button. On Linux and Windows Blood itself makes a window full on F11: that must do no harm in either window.
- [ ] **Step 4:** Add "The visualizer" to `docs/look.md`: places, keys, texts, times. Look at real pictures of all three places on each system, at 100% and 200% scale, and on Linux at 125% and 150%, which are still unchecked.
- [ ] **Step 5:** Run `tools/check.sh` on all three systems. Commit `feat: visuals on the glass, in their own window and full screen`

### Task 7: On the beat

**Files:** create `visual/aim.blood` (tests inside); modify `app/main.blood`, `visual/native/visual.c`, `docs/measurements.md`; move the spike's `screen_watch.py` and `win_watch.c` to `tools/`

**Produces:** `Aim.new()`, `Aim.shown(mut a, handed_ns: u64, seen_ns: u64)`, `Aim.handed(mut a, asked_ns: u64, done_ns: u64, frame_ns: u64)`, `Aim.moment(a, now: u64) -> u64`: for which moment the next picture is.

On the Mac the system tells when a picture was seen (`blood_mac_set_post_pass`, as in the test). Elsewhere it does not. There the delay is the measured turnaround plus two frames of the
screen, which is what the test's best settings came to (33 ms at 60 Hz, 66 ms at 32 Hz). The app then asks `ears` for `Out.heard(moment)`.

- [ ] **Step 1: Write the failing tests:** `"it learns the delay"` (pictures seen 41 ms later: within 2 ms after 60 pictures); `"one late picture changes little"` (a single 200 ms: under 5 ms); `"another screen"` (60 to 144 Hz: right again within a second); `"never into the past"`.
- [ ] **Step 2:** Run `blood test visual -k "delay"`. Expected: refused. Implement.
- [ ] **Step 3: Measure what reaches the screen.** A test visual that is white for 50 ms on each kick of `four`, volume 0, watched for 60 s: on the Mac by the times it reports, elsewhere by the screen watchers, on the glass and full screen. Expected: middle within 10 ms, 95 of 100 within 20. The computers' own screens count: a virtual or remote one is noted as such.
- [ ] **Step 4:** Write the numbers down. Run `tools/check.sh`. Commit `feat(visual): aim at the moment the picture is seen`

### Task 8: Too slow is handled

**Files:** create `visual/budget.blood` (tests inside); modify `app/eyes.blood`, `app/main.blood`

**Produces:** `Budget.new()`, `Budget.size(b, w: u32, h: u32) -> (u32, u32)`, `Budget.took(mut b, ns: u64, frame_ns: u64) -> Verdict` with `Verdict { Same, HalfRhythm, FullRhythm, Smaller, Larger, Stop }`.

- The picture is never larger than 2560x1440 in pixels altogether. The window enlarges it smoothly.
- Steps: 100%, 75%, 50%, 35% of each side. Smaller when the middle of the last 60 pictures took over 60% of a frame. Larger after 10 s under 20%. A step that had to be taken back is not tried again for that size.
- **Stop** when the smallest still takes over two frames for 3 s. The glass goes back to the level display and says "Corona is too much for this computer. Press X for another visual."
- On a screen above 60 Hz, a visual that is too slow first draws only every second frame. Only when that is not enough does the picture get smaller.

- [ ] **Step 1: Write the failing tests:** `"a slow visual shrinks, then stops"`, `"a fast one stays sharp"`, `"it does not swing back and forth"` (a visual just at the edge: at most 2 changes in 60 s), `"one slow second is forgiven"`, `"144 Hz halves its rhythm first"`, `"a huge screen"` (5120x2880 gives at most 3,686,400 pixels, same shape).
- [ ] **Step 2:** Run `blood test visual -k "slow"`. Expected: refused. Implement.
- [ ] **Step 3: Try it for real** with a visual made 20 times too heavy (a bounded loop, never an endless one: that is stage 4's), on each system for 60 s. Expected: 0 gaps in the sound, the keys still answer, the message appears.
- [ ] **Step 4:** Run `tools/check.sh`. Commit `feat(visual): shrink or stop what is too slow`

### Task 9: Corona, all the way to excellent

**Files:** modify `visuals/corona.wgsl`; create `docs/look/visuals/` (pictures the owner has approved)

An eclipse whose corona is the song. It exists as a sketch from the first test. What makes it over the top, and which signal drives it:

| What is seen | Driven by |
|---|---|
| flames around the disc, long and licking, that build on the picture before | `band`, `before` |
| a shock wave that bends everything behind it, thrown off by each kick | `kick`, `kick_since` |
| the disc itself: dark, with a surface that moves, tearing open in loud passages | `loud`, `bass` |
| sparks torn off by hats, flying outward on their own paths | `hat`, `treble` |
| colour of the whole scene, slowly wandering with the melody and turning in the drops | `melody` against `drums` |
| breathing in time, even between hits | `beat`, `sure` |

- [ ] **Step 1:** Build it part by part. After each, look at still pictures at five fixed moments of `four`, and at the running picture on the glass (832x176: wide and flat), in its own window and full screen. A visual must be composed for all three shapes.
- [ ] **Step 2: Write the tests all visuals share**, run for every file in `visuals/`: it loads; it is never blank or all white in 60 s of `four`; the picture with sound differs from the one without by at least 5% of its brightness; every setting at its least and most still gives numbers; pictures at the same five moments differ between the three systems by at most 2 of 255 on average; it takes at most 6 ms at 2200x1440 on the M1 Pro and 12 ms at 1100x720 on the Intel UHD 630.
- [ ] **Step 3: The owner looks**, with their own music. They say what is not yet excellent. Repeat until they say it is.
- [ ] **Step 4:** Commit `feat: Corona`

### Task 10: More that look nothing like it

**Files:** create two to four files in `visuals/`

Rough, running sketches first, not polished. The owner picks two or three to finish, or names others. They differ in kind, not in colour:

| Sketch | Picture | Lives from |
|---|---|---|
| **Ink** | Ink dropped into water on bright paper. The only light one | `before`: the melody pours colour, each kick drops ink, hats stir it |
| **Avenue** | A ride at night between walls of light, the last seconds of the song standing along the road | `band_past`, `beat`: depth, a camera that moves in tempo |
| **Beam** | Two thin beams drawing the sound itself on old glass, glowing after. Quiet, exact | `wave_left`, `wave_right`: what the stereo picture of a song looks like |
| **Stained** | A window of coloured glass that breaks on the snare and grows together in a new pattern | `snare`, `kick_count`: shapes that remember |

- [ ] **Step 1:** The four sketches. They must load and pass the shared tests except the time limit.
- [ ] **Step 2:** The owner picks.
- [ ] **Step 3:** Each picked one goes through task 9's steps 1 to 3. The rest is deleted.
- [ ] **Step 4:** Commit each as `feat: <name>`

### Task 11: Measure, review, look

**Files:** modify `docs/measurements.md`, `docs/build-plan.md`, `PRODUCT.md`

- [ ] **Step 1:** On each system, for every visual: gaps in 60 s on the glass at 1100x720 and full screen, while tracks change and the person seeks. Expected: 0. Memory at 1100x720 (150 MB), full screen, and off (100 MB). First sound within 1 s with the visualizer on: the graphics device opens after the sound has begun. Processor share, pictures a second, program and library size.
- [ ] **Step 2:** One independent review of the whole stage, then one pass of fixes, as before.
- [ ] **Step 3:** The owner at the Linux and Windows computers' own screens: every visual, full screen, a second display if there is one, and whether hits feel on the beat.
- [ ] **Step 4:** Write the memory limits into PRODUCT.md as decided. Commit `docs: record stage 3 measurements`, then write the stage 4 plan.

## Order

Tasks 1 and 2 depend on nothing. 3 needs 2, 4 needs 3, 5 needs 1 and 3, 6 needs 5, 7 and 8 need 6, 9 needs all before it, 10 needs 9. When the first try at a visual
shows that a signal is missing or wrong, that goes back to `ears` or `given.wgsl`, for every visual, never into one shader.

## Decisions for the owner

| Decision | Needed before | Suggestion |
|---|---|---|
| Downloading wgpu's source and its Rust parts, on all three computers | Task 1 | Yes. It is the engine the build plan chose, and building it ourselves saved about 70 MB on Windows |
| Is the visualizer on when Earshine is first started? | Task 6 | Yes, on the glass. It is what makes Earshine Earshine, and L turns it off |
| Flash guard always on, for every visual | Task 5 | Yes. At most three big flashes a second is what the guidelines call safe, and normal beats stay below it |
| Memory with a visual | Task 11 | 150 MB at 1100x720, 250 MB full screen. Large pictures cost that by themselves |
| Which visuals after Corona | Task 10 | Decided on 2026-12-31: Beam. Ink, Avenue and Stained are deleted (their last state is in commit `e002068`) |

## Left out on purpose

- **A visual as large as the list.** The chosen look puts it on the glass, and the list stays. If the glass feels too small in use, that is a change to the look, not to this plan.
- Visuals from other people, sliders on screen, live reload, scripts: stage 4. The file format here is already the one they will use.
- Endless loops and other deliberate harm: stage 4. Until then all visuals are ours.
- Real stems, and knowing the key or the chords. The brief says no model in the first version.
- A slider for picture against sound. If Bluetooth on Linux turns out to need one, task 7's numbers will show it.
