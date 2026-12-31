# Stage 1: Sound you can trust. Implementation plan

> **For agentic workers:** use superpowers:subagent-driven-development or superpowers:executing-plans to work through
> this task by task. Tick the boxes as you go.

**Goal:** a plain window that plays the files it is given, on macOS, Linux and Windows, with no gaps.

**Architecture:** a Blood background task (the *feeder*) decodes and resamples into a buffer that the system's sound
callback reads. The window sends the feeder commands and asks a small clock what is being heard. C is used only for
decoding and output, behind two Blood interfaces.

**Tech stack:** Blood 0.0.28 with its `ui`, `ui.app`, `ui.tokens` and `audio` packages. Core Audio and AudioToolbox;
PipeWire and FFmpeg; WASAPI and Media Foundation.

**Spec:** [PRODUCT.md](../../PRODUCT.md), the [build plan](../build-plan.md), and the lessons in the
[first-sound README](../../spikes/first-sound/README.md). The spike's C is a reference to read, not code to copy in unread.

## Global constraints

- Toolchain `0.0.28`, pinned in `workspace.blood` (Blood rejects it in member packages).
- Every task passes on macOS 15+ (Apple Silicon), Linux x86-64 and Windows 10/11 x86-64 before it is done.
- MP3, AAC/M4A, FLAC and WAV.
- The sound callback takes no locks, requests no memory and touches no files.
- Automated tests use the null output only. They never open a real sound device.
- On the owner's machines, real-device runs are at volume 0 unless the owner says otherwise.
- Vocabulary from PRODUCT.md: track, playlist, selection. The product is "Earshine".
- Commits carry no attribution lines.

## Review focus

The five things most likely to bite someone that the brief does not mention. Each has a test in the task shown.

1. File names with accents, emoji or spaces, and long Windows paths: they open (task 4).
2. Mono, 96 kHz, 24-bit and 5.1 files: they play at the right speed and pitch (task 4).
3. Empty, cut-short or mislabelled files: a readable message, then the next track (tasks 4 and 5).
4. Headphones unplugged, or a device with another sample rate: playback carries on from the same place (task 6).
5. Dragging the seek bar quickly: the last position wins, with no burst of old sound (task 5).

## Files

```
workspace.blood          toolchain pin; members app, core, sound
core/queue.blood         what plays now, next and before
sound/device.blood       the Out and Source interfaces to C
sound/timeline.blood     which track and second a buffer position belongs to
sound/feeder.blood       the background task: commands in, sound and news out
sound/native/engine.h    the C interface below
sound/native/engine.c    buffer, clock, fades, null output (all systems)
sound/native/mac.m  linux.c  win.c    decoding (task 4) and output (task 6), one system each
sound/testdata/          short generated files, committed
app/main.blood           arguments, wiring, the loop
app/window.blood         the plain window
tools/make_testdata.py   makes sound/testdata with Python and ffmpeg
tools/check.sh           check, test and build; the same command everywhere (Git Bash on Windows)
docs/measurements.md     size, memory and start-up on each system
```

## The C interface (`sound/native/engine.h`)

Frames are stereo pairs of 32-bit floats. Positions count frames pushed since the output opened, and never go back.

```c
uint32_t es_out_open(uint32_t kind);        // 0 system, 1 null. Returns the sample rate, 0 on failure
void     es_out_close(void);
void     es_out_play(uint32_t on);          // 5 ms fade either way
void     es_out_volume(double v);           // 0..1, smoothed over 5 ms
uint64_t es_out_space(void);                // frames that fit now; the buffer holds 65,536
uint64_t es_out_push(const float *stereo, size_t floats);  // returns frames taken
uint64_t es_out_pushed(void);               // position the next pushed frame will get
void     es_out_drop(void);                 // fade 5 ms, then forget everything not yet heard
int64_t  es_out_heard(uint64_t at_ns);      // position heard at that time; holds while paused; -1 before the first sound
uint64_t es_out_gaps(void);                 // frames that were missing while playing
uint32_t es_out_changed(void);              // new sample rate once after a device change, else 0
uint64_t es_out_tape(float *dst, size_t floats);  // null output: takes what was "heard" so far, in order

uint64_t es_src_open(const uint8_t *path, size_t len, uint32_t *rate, uint64_t *frames);  // 0 on failure
uint64_t es_src_error(uint8_t *dst, size_t cap);           // why the last open or read failed, as a sentence
uint64_t es_src_read(uint64_t src, float *stereo, size_t floats);  // frames at the file's own rate; 0 at the end
uint32_t es_src_seek(uint64_t src, uint64_t frame);        // exact; 1 on success
void     es_src_close(uint64_t src);
```

---

### Task 1: Workspace and one check command

**Files:** create `workspace.blood`, `app/`, `core/`, `sound/` (each with `package.blood`), `tools/check.sh`, `.gitignore`

**Produces:** packages `earshine` (in `app/`, entry `earshine.main`), `core` (`caps: []`), `sound` (`caps: [.Scheduler]`,
`ffi` symbols `es_*`). `app` depends on `core` and on `sound` with `caps: [.Scheduler], allow_ffi: true`. `sound` depends on `audio`.

- [ ] **Step 1:** Write the packages. `earshine.main` prints `usage: earshine FILE...` to stderr and returns 64 when given no files.
- [ ] **Step 2:** Run `blood pkg lock`. Expected: `verified dependencies`.
- [ ] **Step 3:** Write `tools/check.sh`: stop at the first failure; run `blood check`, `blood test`, then `blood build -o earshine` inside `app/` (Blood refuses to build at a workspace root).
- [ ] **Step 4:** Run `tools/check.sh` on all three systems. Expected: it ends with `ok: built earshine.main`.
- [ ] **Step 5:** Commit `chore: start the Earshine workspace`. The repository has no commits yet, so first commit PRODUCT.md, the plans and the spike as `docs: product brief, plan and first-sound test`.

### Task 2: The queue

**Files:** create `core/queue.blood` (tests in the same file)

**Produces:**
`Queue.new(len: u64) -> Queue`, `Queue.current(q) -> Option<u64>`, `Queue.peek_next(q) -> Option<u64>`,
`Queue.next(mut q) -> Option<u64>`, `Queue.prev(mut q) -> Option<u64>`, `Queue.jump(mut q, i: u64) -> bool`.
Values are track numbers from 0. Shuffle and repeat belong to stage 2.

- [ ] **Step 1: Write the failing tests**

```blood
test "a queue walks forward and stops at the end" {
    let q = Queue.new(2)
    assert q.current() == .Some(0)
    assert q.peek_next() == .Some(1)
    assert q.next() == .Some(1)
    assert q.next() == .None
    assert q.current() == .None
}
test "going back from the first track stays there" {
    let q = Queue.new(2)
    assert q.prev() == .Some(0)
}
test "going back after the end returns to the last track" {
    let q = Queue.new(2)
    let _ = q.next()
    let _ = q.next()
    assert q.prev() == .Some(1)
}
test "an empty queue has nothing, and jumping past the end changes nothing" {
    let empty = Queue.new(0)
    assert empty.current() == .None && empty.next() == .None && empty.prev() == .None
    let q = Queue.new(3)
    assert q.jump(2) && q.current() == .Some(2)
    assert !q.jump(3) && q.current() == .Some(2)
}
```

- [ ] **Step 2:** Run `blood test core`. Expected: refused, `Queue` is not defined.
- [ ] **Step 3:** Implement the functions above.
- [ ] **Step 4:** Run `blood test core`. Expected: `passed=4 failed=0`.
- [ ] **Step 5:** Commit `feat(core): add the queue`

### Task 3: Buffer, clock and the null output

**Files:** create `sound/native/engine.h`, `sound/native/engine.c`, `sound/device.blood`, `sound/timeline.blood`

**Produces:** `pub shareable extern service Out`, one function per `es_out_*` line above with the prefix removed, and the constants
`OUT_SYSTEM: u32 = 0`, `OUT_NULL: u32 = 1`. C text crosses as `[u8]`; Blood refuses a bare `str` there.
`Timeline.new(rate: u32) -> Timeline`, `Timeline.mark(mut t, at: u64, id: u64, from: f64)`,
`Timeline.locate(t, frame: u64) -> Option<Heard>`, `Timeline.forget_after(mut t, frame: u64)`,
`@derive(Copy, Eq, Show) pub struct Heard { pub id: u64, pub seconds: f64 }`.

The null output runs at 48,000 Hz on its own thread, takes 480 frames every 10 ms, and keeps everything it "played" on a tape.
`engine.c` provides `now_ns` for all three systems, and `render(float *dst, uint32_t frames, uint64_t heard_ns)`, which the null output
calls now and each real output calls from task 6. Until then `es_out_open(0)` returns 0. `now_ns` must be the clock Blood's window uses for frame times; the spike's README and `port.c` show which one that is on each system.

- [ ] **Step 1: Write the failing tests**

```blood
test "a position is found in the right track" {
    let t = Timeline.new(48000)
    t.mark(0, 7, 0.0)
    t.mark(96000, 8, 30.0)
    assert t.locate(48000) == .Some(Heard { id: 7, seconds: 1.0 })
    assert t.locate(144000) == .Some(Heard { id: 8, seconds: 31.0 })
    t.forget_after(95999)
    assert t.locate(144000) == .Some(Heard { id: 7, seconds: 3.0 })
}
```

Then, in `sound/device_tests.blood`, each providing `Out`:

| Test | Asserts |
|---|---|
| `"what is pushed is what is heard"` | push 24,000 frames of a 440 Hz sine, wait, read the tape: after the first 240 frames (the fade) every sample is identical, and `gaps() == 0` |
| `"pause fades and holds the position"` | after `play(0)`, no two neighbouring samples on the tape differ by more than 0.06, and `heard` does not advance over the next 100 ms |
| `"dropped sound is never heard"` | push 1 s of 440 Hz, `drop()`, push 1 s of silence: from 20 ms after the drop the tape is silent |
| `"an empty buffer is counted"` | play with nothing pushed after the first 4,800 frames: `gaps() > 0` |

- [ ] **Step 2:** Run `blood test sound`. Expected: refused, names not defined.
- [ ] **Step 3:** Implement. One writer and one reader share the buffer through atomic counters. The clock is a sequence lock over (position, time), as in the spike's `ear_heard`.
- [ ] **Step 4:** Run `blood test sound`. Expected: all pass. Run it 20 times; expected: no failures.
- [ ] **Step 5:** Commit `feat(sound): add the buffer, clock and null output`

### Task 4: Decoding

**Files:** create `sound/native/mac.m`, `linux.c`, `win.c` (decoding half), `tools/make_testdata.py`, `sound/testdata/`; modify `sound/device.blood`

**Produces:** `pub shareable extern service Source` (`open`, `error`, `read`, `seek`, `close`) and
`source_error() -> str needs { Source }`.

Test files, all made from one generated 6 s, 44,100 Hz stereo piece (264,600 frames): sines at 0.4 of full level, one note a second (440, 550, 660, 330, 880, 495 Hz), continuous across each change:
`whole.{wav,flac,mp3,m4a}`; the same piece cut at exactly 3 s into `a.*` and `b.*` (132,300 frames each) for the four formats;
`mono.wav`, `hires.flac` (96 kHz, 24-bit), `surround.wav` (5.1); `empty.mp3` (0 bytes); `cut.flac` (first half of the bytes);
`notes.mp3` (a text file); and a copy of `a.wav` named `Żółć – 日本 🎵.wav`.

- [ ] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"every format has its exact length"` | for `a.*` in all four formats, frames read to the end `== 132300` |
| `"lossless files are exact"` | `a.wav` and `a.flac` decode to identical samples |
| `"lossy files line up"` | `a.mp3` and `a.m4a` match `a.wav` best at an offset of 0 frames |
| `"seeking is exact"` | in each `whole.*`, seek to frame 132,300 and read 4,410 frames: lossless equals the straight-through decode; lossy differs from it by under 0.001 |
| `"odd files keep their pitch"` | `mono.wav`, `hires.flac` and `surround.wav` report 44,100, 96,000 and 48,000 Hz, and their first note measures 440 Hz ± 1 |
| `"any file name opens"` | the accented and emoji name opens, and so does a path over 260 characters built in a temp folder |
| `"bad files say why"` | `empty.mp3`, `notes.mp3` and a missing file return 0 from `open`, each with a non-empty `source_error()`; `cut.flac` opens, plays what is there and ends |

- [ ] **Step 2:** Run `blood test sound`. Expected: refused, `Source` is not defined.
- [ ] **Step 3:** Implement with AudioToolbox, FFmpeg and Media Foundation. More than two channels fold down to stereo; mono goes to both sides. MP3 and AAC add silence at each end: remove it, reading the LAME and iTunSMPB notes ourselves on any system whose decoder does not. Windows paths use the `\\?\` form.
- [ ] **Step 4:** Run `tools/check.sh` on all three systems. Expected: all pass on each.
- [ ] **Step 5:** Commit `feat(sound): decode MP3, AAC, FLAC and WAV`

### Task 5: The feeder

**Files:** create `sound/feeder.blood`, `sound/feeder_tests.blood`

**Produces:**

```blood
@derive(Eq, Show) pub enum Cmd {
    Open { id: u64, path: str, at: f64 }   // play this now, from `at` seconds
    Then { id: u64, path: str }            // what follows, with no gap
    ThenStop
    Seek { seconds: f64 }
    Quit
}
@derive(Eq, Show) pub enum News {
    Started { id: u64, seconds: f64 }      // sent when it is heard, with its length
    Failed { id: u64, why: str }
    Ended
}
pub fn feed(
    cmds: std.sync.Channel<Cmd>, news: std.sync.Channel<News>, line: std.sync.Mutex<Timeline>, rate: u32,
) needs { Out, Source, std.tasks.Tasks } fails { std.tasks.Cancelled }
```

The channels and the lock are separate parameters on purpose: Blood refuses to share a struct that holds them with a task.
Callers use `Channel.new(16)` for commands and `Channel.new(64)` for news, and run it with `fork { sound.feed(...) ?? () }`.

- [ ] **Step 1: Write the failing tests**, all on the null output

| Test | Asserts |
|---|---|
| `"two tracks join without a seam"` | for each format, `Open a`, `Then b`: the tape matches `whole.wav` resampled in one go to within 0.0001 (lossless) or 0.05 (lossy) over the 100 ms around the join, and `gaps() == 0` |
| `"a frozen window is not heard"` | the caller sleeps 5 s mid-song: `gaps() == 0` |
| `"seeking lands where asked"` | `Seek 4.5`: within 100 ms the tape carries the fifth second's note, and `locate` says 4.5 ± 0.05 |
| `"the last of many seeks wins"` | 50 seeks in 200 ms ending at 1.5: only the second second's note is heard afterwards, and no neighbouring samples differ by more than 0.06 at any seek |
| `"a bad file does not stop the music"` | `Open empty.mp3`, `Then a.wav`: news is `Failed` for the first with a reason, then `Started` for the second |
| `"the end is announced once"` | after the last track: exactly one `Ended`, sent when the last sample is heard |

- [ ] **Step 2:** Run `blood test sound -k feeder`. Expected: refused, `feed` is not defined.
- [ ] **Step 3:** Implement. Each turn: take every waiting command (keeping only the last seek), then push up to 2,048 frames, or sleep 5 ms if they do not fit. Resample with two `audio.MonoResampler`s, and keep them across a join when both tracks have the same rate, so there is no seam. After a drop, start new marks at `Out.pushed()`.
- [ ] **Step 4:** Run `tools/check.sh` on all three systems. Expected: all pass.
- [ ] **Step 5:** Commit `feat(sound): feed the output from a background task`

### Task 6: Real speakers

**Files:** modify `sound/native/engine.c`, `mac.m`, `linux.c`, `win.c` (output half), `sound/device.blood`, `sound/feeder.blood`, `app/main.blood`

**Consumes:** `feed`, `Out`, `Queue`. **Produces:** `earshine FILE... [--volume 0..1] [--seconds N] [--report]`. `--report` prints gaps, time to
first sound, memory in use (on Windows the private working set, not commit), and CPU.

- [ ] **Step 1: Write the failing test.** Add `es_out_fake_change(uint32_t rate)` to the null output, for tests only. `"a device change keeps the place"`: playing `whole.wav`, change to 44,100 Hz at 2 s; sound resumes within 500 ms, at the same second ± 0.1, at the right pitch.
- [ ] **Step 2:** Run `blood test sound -k "device change"`. Expected: fails.
- [ ] **Step 3:** Implement the feeder's side: when `Out.changed()` returns a rate, remember what was heard, drop, rebuild the resamplers and carry on from there.
- [ ] **Step 4:** Implement output on each system: Core Audio's default output unit; PipeWire; WASAPI shared mode, reopening on `AUDCLNT_E_DEVICE_INVALIDATED` and when the default device changes.
- [ ] **Step 5:** On each system, at volume 0, play all four formats for 20 s with `--report`. Expected: `gaps 0`.
- [ ] **Step 6:** Commit `feat: play through the speakers on all three systems`

### Task 7: The plain window

**Files:** create `app/window.blood`, `app/window_tests.blood`; modify `app/main.blood`

**Produces:** one window from `ui.app.Runner` (stage 3's pop-out needs its several windows): track name, position and length, a seek
bar, previous, play/pause, next, volume. Space plays and pauses, Left and Right seek 5 s, Up and Down change the volume by 5%,
N and P change track. Styling is stage 2's job; use Blood's defaults.

`pub fn on(mut a: App, m: Msg)` and `pub fn clock(seconds: f64) -> str` hold all the logic, so they are tested without a window.

- [ ] **Step 1: Write the failing tests**

```blood
test "times read like a player" {
    assert clock(0.0) == "0:00"
    assert clock(65.9) == "1:05"
    assert clock(3725.0) == "1:02:05"
}
```

Also: `"a track that ends moves on"` (after `Started` for track 2, `App` shows track 2 and has sent `Then` for track 3);
`"a failed track says so and moves on"` (the message contains the file's name and the reason);
`"names come from the file name"` (`/m/a.b.mp3` and `C:\m\a.b.mp3` both show `a.b`).

- [ ] **Step 2:** Run `blood test app`. Expected: refused, names not defined.
- [ ] **Step 3:** Implement. Set `MESA_VK_WSI_PRESENT_MODE=mailbox` before the window opens on Linux, with a comment pointing to the spike's README.
- [ ] **Step 4:** Run `tools/check.sh` on all three systems, then open the app on each and save a picture of the window with Blood's own `screenshot`. Expected: the time moves and the controls work.
- [ ] **Step 5:** Commit `feat: add the first window`

### Task 8: Measure, listen, decide

**Files:** create `docs/measurements.md`; modify `PRODUCT.md` (limits, only with the owner's yes)

- [ ] **Step 1:** On each machine's own screen (not Remote Desktop, not locked), record program size, memory after 60 s, CPU, and launch to first sound (middle of 5 runs).
- [ ] **Step 2:** On Linux, watch the window for 5 minutes on the real screen. Expected: the time never stops moving. If it does, that blocks stage 2.
- [ ] **Step 3:** The owner listens to an album they know, on speakers and on headphones, and unplugs the headphones mid-song.
- [ ] **Step 4:** Compare with the limits in the [build plan](../build-plan.md) and ask the owner to confirm or change them.
- [ ] **Step 5:** Commit `docs: record stage 1 measurements`, then write the stage 2 plan.
