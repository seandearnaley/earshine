# Stage 5: The editor. Implementation plan

> **For agentic workers:** use superpowers:subagent-driven-development or superpowers:executing-plans to work through
> this task by task. Tick the boxes as you go.

**Goal:** see a song, cut it, fade it, make it louder and save it as a new file, without ever harming the original or the music that plays.

**Architecture:** an edit is a short list of pieces ("this stretch of that file, this loud"). Nothing is changed in any file and no working copy is made:
the feeder, the waveform and the saving all read the same list through one reader, so what is seen, heard and saved is the same. Undo is the list before.

**Tech stack:** Blood 0.0.28 with its `audio` and `flac` packages; the C side of stage 1.

**Spec:** [PRODUCT.md](../../PRODUCT.md) (Editor), the [build plan](../build-plan.md) (stage 5) and [look.md](../look.md).

## Global constraints

- Everything in the global constraints of [stage 1](stage-1-sound.md#global-constraints), [2](stage-2-player.md#global-constraints), [3](stage-3-visualizer.md#global-constraints) and
  [4](stage-4-visuals-from-anyone.md#global-constraints) still holds. Memory too: 100 MB without a visual, 150 with one at 1100x720, 250 in full screen.
- **Exact to the sample.** Every place is a whole frame at the song's own rate. What was not changed is bit for bit what the file gives, except 2.5 ms on each side of a
  cut and 5 ms at a new beginning or end.
- **No clicks.** Every seam and every new beginning or end gets 5 ms, as task 3 says.
- **The original is only touched when a person says so,** and then the old file can be brought back.
- The editor never holds up the sound or the window: reading, measuring and saving happen on tasks of their own.
- Deliberately basic: select, trim, copy, paste, delete, normalize, fade in, fade out, undo, redo, save. Nothing else.
- On screen: "selection", "trim", "fade in". Never "region", "clip", "crossfade", "render" or "dBFS".
- Tests use folders of their own. Songs of the owner are only read, and never leave the Mac.

## Review focus

The five things most likely to bite someone that the brief does not mention. Each has a test in the task shown.

1. A song that is louder than full level, as most M4A files are: saving gives what was heard, and no wrapped numbers that crackle (task 5). Normalize brings it below (task 7).
2. The file goes away or is changed by another program while it has an edit: nothing is cut in the wrong place, and the person is told (task 7).
3. Hundreds of tiny pieces. A jump in an M4A takes Windows up to 16 ms, so pieces of 10 ms could not keep up (task 3).
4. The disk is full, the person stops it, or the computer goes off while saving: no half file under the final name, and the original is still there (tasks 5 and 8).
5. The ends of what is possible: one frame selected, everything deleted, a cut through a fade in a fade, a file of ten hours, mono and surround (tasks 2, 4 and 5).

## What was checked for this plan

Tried on 2026-12-31 with throwaway programs on the M1 Pro Mac, the Ubuntu computer (busy with other work at the time) and the Windows PC. A song of 4 minutes, 44,100 Hz.

| Question | Mac | Linux | Windows |
|---|---|---|---|
| Reading all of it: WAV / FLAC / MP3 / M4A | 0.03 / 0.34 / 0.35 / 0.11 s | 0.04 / 0.25 / 0.17 / 0.12 s | 0.2 / 0.6 / 1.3 / 0.9 s |
| Jumping anywhere and reading 10 ms, longest of 100 | 0.2 ms | 0.5 ms | WAV 3, MP3 5, FLAC 6, M4A 16 ms |
| Writing it as FLAC, 16 / 24 bits | 0.27 / 0.36 s | 0.25 / 0.36 s | 0.7 / 0.8 s |
| What was written, read again | the same | the same | the same |
| Replacing a file while it is open | works | works | **refused, until it is closed** |

| Question | Answer |
|---|---|
| Is a working copy of the song needed? | No. Reading from the original is fast enough everywhere. |
| Can the waveform be read while the song plays? | **Not today: it crashes.** Our C side is made for one reader. With one place per reader and a buffer per thread, 24 double readings on each system were right. |
| Do cuts click? | Yes. 12 real songs, 2,400 places, and a place counts when it sticks out from the music around it: 621 with a hard cut, 35 with 5 ms mixed, 31 with no cut at all. |
| Is a dip to silence as good? | 32 with 5 ms, but it is a tiny hole. Mixing has none. |
| Are songs louder than full level? | 9 of the 9 M4A files, by up to 1.8 dB. Neither of the 2 MP3 files. |
| Do all systems count the same frames? | **Not in mono MP3.** The Mac keeps the silence the encoder added, 1,728 frames here, so mono MP3s do not join without a gap there today. Stereo is right. |
| Can Blood draw a waveform? | Yes, as lines, 256 to a canvas. 1,664 lines new in every picture on the Mac: 8.3 ms in the middle, 17.6 at most. |
| Can a long song be saved without holding it in memory? | Yes. `flac.Encoder` works block by block, and `Fs.write_at` fills in the head at the end. |
| Can two songs of different rates be mixed? | `audio.PolyphaseResampler.sample_stereo` gives any frame on its own, so jumps stay exact. Read, not tried. |
| Does Blood tell of a pinch on the trackpad? | No. Zooming goes by the wheel with Cmd or Ctrl, by keys and by buttons. |

**Not tried:** the systems' wastebaskets (task 8), drawing on Linux and Windows (task 6), and edits in files of several hours.

## Files

```
sound/native/{source.c,mac.m}   changed: several readers at once, mono MP3 on the Mac
core/edit.blood          the pieces, every operation, undo. No files, no sound
sound/reel.blood         reads an edit as if it were a file: seams, loudness, fades, rates
sound/feeder.blood       changed: plays an edit, lets a file go
sound/wave.blood         what the waveform shows
sound/save.blood         writes WAV and FLAC
tags/kind.blood          how a file holds its sound: bits, channels, lossless or not
tags/write.blood         names and covers for what is saved
app/cutter.blood         the editor: selection, zoom, operations, the waveform's panel
app/edits.blood          remembers edits from one start to the next
look/controls.blood      changed: the waveform, its selection and its edges
desk/                    changed: where to save a song, the wastebasket
app/{window,player,session,main,options}.blood   changed
```

---

### Task 1: Several readers, and the same frames everywhere

First, because everything else reads files beside the feeder.

**Files:** modify `sound/native/source.c`, `sound/native/mac.m`, `sound/native/engine.h` (its comment), `tools/make_testdata.py`; test `sound/source_tests.blood`

**Produces:** `Source` may be used from several tasks at once, each with files of its own. 32 files at a time instead of 8.

- [ ] **Step 1: Write the failing tests**
  - `"two tasks read at once"`: mono FLAC beside mono MP3, FLAC beside MP3, M4A beside WAV, 8 rounds each: the samples equal those read alone.
  - `"many files open and close at once"`: 4 tasks, 50 files each: all open, none fails, and afterwards 32 can be open.
  - `"each task hears its own reason"`: one opens a missing file, one an empty one: each `source_error()` is its own.
  - `"a mono MP3 has its exact length"`: `mono.mp3` of 100,003 frames at 44,100 Hz and one at 48,000: `frames == 100003`, and `lateness == 0` against the WAV.
- [ ] **Step 2:** Run `blood test sound/source_tests.blood`. Expected: the first two crash or differ; the last fails on the Mac only
- [ ] **Step 3:** A place in the table is taken with one atomic exchange and given back after `dec_close`. The buffer in `es_src_read` and the reason `why` belong to the thread.
  On Windows `com_ready` and `MFStartup` run once, whoever comes first.
- [ ] **Step 4:** On the Mac, `trimmed` is only true when Apple gives a packet table for the file. Without one (mono MP3) our own padding counts, as on Windows
- [ ] **Step 5:** `tools/check.sh` on all three. Expected: all pass. Commit `fix(sound): several files can be read at once, and mono MP3s join on the Mac`

### Task 2: The list of pieces

**Files:** create `core/edit.blood`, `core/edit_tests.blood`

**Produces:**

```blood
/// Part of a fade over `all` frames, from its frame `at` on. A cut through a fade only changes these numbers.
pub struct Fade { pub at: u64, pub all: u64, pub out: bool }
/// A stretch of `file`, and what is done to it. All frames count at the edit's rate.
pub struct Piece { pub file: u64, pub from: u64, pub len: u64, pub gain: f32 = 1.0, pub fades: Vec<Fade> = [] }
pub struct File { pub path: str, pub frames: u64 }
/// What an edit is now: all that is needed to play, draw or save it.
pub struct Take { pub rate: u32, pub files: Vec<File>, pub pieces: Vec<Piece> }

pub fn Edit.of(path: str, rate: u32, frames: u64) -> Edit
pub fn Edit.take(e: Edit) -> Take
pub fn Edit.len(e: Edit) -> u64
pub fn Edit.changed(e: Edit) -> bool                                     // not the plain file
// Places are `a` up to, not with, `b`. False, and no change, when there is nothing to do.
pub fn Edit.delete(mut e: Edit, a: u64, b: u64) -> bool
pub fn Edit.trim(mut e: Edit, a: u64, b: u64) -> bool
pub fn Edit.copy(e: Edit, a: u64, b: u64) -> Take
pub fn Edit.paste(mut e: Edit, a: u64, b: u64, what: Take) -> bool       // in place of a..b, or at `a` when they are equal
pub fn Edit.louder(mut e: Edit, a: u64, b: u64, by: f32) -> bool
pub fn Edit.fade(mut e: Edit, a: u64, b: u64, out: bool) -> bool
pub fn Edit.start_over(mut e: Edit) -> bool                              // the plain file again; can be undone
pub fn Edit.undo(mut e: Edit) -> bool
pub fn Edit.redo(mut e: Edit) -> bool
/// Where the last change, undo or redo moved a place.
pub fn Edit.follow(e: Edit, at: u64) -> u64
/// The place in the song's own file that is heard at `at`, and the other way round. What is not there gives the nearest place before it.
pub fn Edit.to_file(e: Edit, at: u64) -> u64
pub fn Edit.from_file(e: Edit, at: u64) -> u64
```

Rules: neighbours that go on in the same file, equally loud and in the same fade, become one piece. 200 steps of undo. At most 10,000 pieces and 24 hours. A paste from another rate
converts `from`, `len` and the fades, each rounded to the nearest frame. Deleting everything is refused.

- [ ] **Step 1: Write the failing tests.** Each operation by its exact pieces, for example:

```blood
test "deleting the middle leaves two pieces" {
    let e = Edit.of("/a.wav", 44100, 1000)
    assert e.delete(300, 500)
    let t = e.take()
    assert t.pieces.len() == 2 && t.pieces[0].len == 300 && t.pieces[1].from == 500 && t.pieces[1].len == 500
    assert e.len() == 800
    assert e.follow(700) == 500 && e.follow(400) == 300 && e.follow(100) == 100
}
```

  Also: `"undo gives back exactly what was there"`, `"redo ends with the next change"`, `"cutting and pasting back is the plain file again"`, `"a cut through a fade in a fade changes no loudness"`,
  `"one frame can be selected, deleted and pasted"`, `"everything cannot be deleted"`, `"a paste from 48,000 to 44,100 has the nearest length"`,
  `"a place in the edit and in the file lead to each other"` (also inside what was deleted and what was pasted).
- [ ] **Step 2:** `"a thousand random changes"`: 20 seeds, each operation is also done on a plain list of 2,000 numbers. After every step both are equal, also after undoing and redoing all
- [ ] **Step 3:** Run `blood test core`. Expected: fails, `Edit` is not known. Write it. Expected: all pass
- [ ] **Step 4:** With 10,000 pieces an operation takes less than 5 ms (`--release`, printed). Commit `feat(core): edits as a list of pieces`

### Task 3: Hearing an edit

**Files:** create `sound/reel.blood`, `sound/reel_tests.blood`; modify `sound/feeder.blood`, `sound/feeder_tests.blood`, `sound/package.blood` (needs `core`)

**Produces:**

```blood
pub const SEAM_MS: f64 = 5.0
pub fn Reel.open(move take: core.Take) -> Reel
pub fn Reel.read(mut r: Reel, mut stereo: [f32]) -> u64 needs { Source }   // frames; 0 at the end, or when `why` says something
pub fn Reel.seek(mut r: Reel, frame: u64)
pub fn Reel.why(r: Reel) -> str
pub fn Reel.close(mut r: Reel) needs { Source }

// new in Cmd
/// Plays an edit from frame `from` and ends at `to`, as a trim there would. Nothing follows it.
Edit { id: u64, take: core.Take, from: u64, to: u64 }
/// Lets go of the file being read, for it is about to be replaced. What is in the buffer plays on.
LetGo
// new in News
/// No file is open any more.
Free
```

**A seam** lies around the cut, half before it and half behind: the piece before goes on past its end while the next one begins early, and one fades into the other in a straight line. So
the length stays exact. Where a file has nothing more, silence takes its place. Loudness and fades of each side count for its own part, so a step in loudness gets the same seam.
A piece shorter than 5 ms shortens the seam to its own length. A beginning that is not the file's beginning, and an end that is not its end, get 5 ms up from or down to silence.

**A fade** follows half a cosine, `0.5 - 0.5 * cos(pi * x)`: 0 at one end, 1 at the other. A piece's loudness is its `gain` times all its fades.

**Tiny pieces:** the reader keeps the last 8 stretches of 1 s it has read, and up to 2 files open. A piece that lies in them needs no jump.

- [ ] **Step 1: Write the failing tests**
  - `"an edit without changes is the file, bit for bit"` in all four formats, read in odd portions (1, 7, 2,048 frames).
  - `"away from the seams nothing changes"`: 20 random edits of a WAV: every frame further than 111 from a cut, and 221 from a new beginning or end, is exactly the file's.
  - `"a cut does not click"`: the measure of this plan over 100 places in the test songs: a hard cut is found at 20 or more, ours at no more places than no cut at all plus 2.
  - `"reading on and jumping give the same"`: for 50 places, `seek` then `read` equals reading through: exactly for WAV and FLAC, within 0.001 for MP3 and M4A.
  - `"a piece at another rate keeps its pitch and its place"`: 48,000 in 44,100: 440 Hz within 1, and the mark at 1 s within one frame.
  - `"a missing file ends with its reason"`.
- [ ] **Step 2:** Run `blood test sound`. Expected: fails, `Reel` is not known. Write it until they pass
- [ ] **Step 3: The feeder.** Failing tests: `"an edit plays from where it is asked"`, `"it ends where the selection ends"`, `"a change while it plays is heard within 0.1 s"` (a new `Edit` for the same song: no gap, no click),
  `"500 pieces of 10 ms play without a gap"` (M4A; on Windows too), `"letting go frees the file"` (Windows: a rename works after `Free`). Then build it on `Feeder.start` and `Feeder.more`: they ask either a file or a reel
- [ ] **Step 4:** All three systems. Commit `feat(sound): play an edit without a working copy`

### Task 4: What the waveform shows

**Files:** create `sound/wave.blood`, `sound/wave_tests.blood`

**Produces:**

```blood
/// The lowest and highest point of every `step` frames on each side, 4 bytes in all.
/// 256 frames, or doubled until the file needs at most 1,048,576 steps.
pub struct Wave { pub step: u64, pub frames: u64 }
pub enum Look {
    All { path: str, rate: u32 }                                    // the whole file; `rate` is the edit's
    Near { number: u64, take: core.Take, from: u64, frames: u64 }   // closer than a step. Only the last one asked for counts
    Peak { number: u64, take: core.Take, from: u64, to: u64 }       // the highest point, for Normalize
    Stop
}
pub enum Seen {
    Part { path: str, wave: Wave, done: f64 }                       // at most 10 a second, from the left
    Near { number: u64, from: u64, stereo: Vec<f32> }
    Peak { number: u64, peak: f32 }
    Failed { path: str, why: str }
}
pub fn look(asks: std.sync.Channel<Look>, news: std.sync.Channel<Seen>) needs { Source, std.tasks.Tasks } fails { std.tasks.Cancelled }
/// The lowest and highest point of each of `n` columns of `per` frames, from frame `from` on, with each piece's loudness and fades.
pub fn columns(take: core.Take, waves: [Wave], from: f64, per: f64, n: u64) -> Vec<(f32, f32)>
```

- [ ] **Step 1: Write the failing tests:** `"the highest points are those of the file"` (against a plain search, within 1/127), `"a cut, a fade and more loudness show at once"` (columns of an edit against those of the
  same edit read through `Reel`, within 1/64 away from seams), `"both sides of a song count"`, `"ten hours stay small"` (a made-up source of 1.6 billion frames: at most 4.2 MB), `"a new question ends the old one"`, `"peak of an edit is exact"`
- [ ] **Step 2:** Write it. `columns` uses only what `All` brought and no file. 2,000 columns over 1,000 pieces take less than 2 ms
- [ ] **Step 3:** Print how long a 4-minute song needs on each system while another song plays. Expected: no gaps; all there within 2 s. Commit `feat(sound): what a waveform shows`

### Task 5: Saving

**Files:** create `sound/save.blood`, `sound/save_tests.blood`, `tags/kind.blood`, `tags/write.blood`; modify `tags/tags_tests.blood`, `sound/package.blood` (needs `flac` and `tags`), `package.lock`

**Produces:**

```blood
/// How a file holds its sound.
pub struct tags.Kind { pub form: Form, pub bits: u8, pub float: bool, pub channels: u8 }
pub enum tags.Form { Wav, Flac, Lossless, Lossy }      // Lossless: ALAC in an M4A
pub fn tags.kind(path: str) -> Kind needs { std.sys.Fs } fails { std.sys.IoError }

pub struct Job { pub take: core.Take, pub path: str, pub flac: bool, pub bits: u8, pub float: bool, pub mono: bool, pub source: str }
pub enum Saved { Part { done: f64 }, Done { path: str }, Stopped, Failed { why: str } }
pub fn save(job: Job, stop: std.sync.Channel<bool>, news: std.sync.Channel<Saved>) needs { Source, std.sys.Fs, std.tasks.Tasks }
/// What a song is saved as when its file is like this.
pub fn fitting(k: tags.Kind, flac: bool) -> (u8, bool)
```

| The song's file | As WAV | As FLAC |
|---|---|---|
| WAV or FLAC up to 16 bits | 16 | 16 |
| up to 24 bits, ALAC the same | 24 | 24 |
| 32 bits or floating point | 32, floating point | 24 |
| MP3, AAC | 16 | 16 |

- Mono stays mono when every piece is from a mono file. More than two channels become stereo, as they are heard.
- From WAV, FLAC and ALAC a frame that was not changed is written exactly as it was. Changed ones, and everything from MP3 and AAC, get a little noise against rounding
  (triangular, one step to each side, from a fixed seed, so the same edit gives the same file). Floating point needs none.
- What is above full level is held at full level, as the sound output does it.
- Names: title, artist, album, number and cover go along. From FLAC to FLAC all blocks but `STREAMINFO`, `SEEKTABLE`, `CUESHEET` and `PADDING` are copied as they are, from WAV to WAV the `LIST` and `id3 ` pieces.
- It writes `NAME.earshine-part` beside the target, flushes it, and only then gives it its name. Stopped or failed, that file is removed.
- A WAV above 4 GB is refused before it starts: "A WAV file can hold 4 GB. Save it as FLAC."

- [ ] **Step 1: Write the failing tests:** `"what is saved is what is heard"` (every row of the table against `Reel`), `"unchanged sound is bit for bit the same"`, `"too loud is held, not wrapped"` (a float WAV with peaks of 1.3),
  `"names and covers go along"` (read again with `tags.read`, and a picture byte for byte), `"FLAC keeps the tags we do not know"`, `"a full disk leaves nothing behind"` (`Fs` as a layer that fails after 1 MB: no file, and "The disk is full."), `"stopping leaves nothing behind"`,
  `"one frame can be saved"`, `"the same edit gives the same file"`
- [ ] **Step 2:** Write `kind`, then `write`, then `save`. Run `blood test sound tags`. Expected: all pass
- [ ] **Step 3:** On the Mac `flac --test`, `ffprobe` and `afinfo` accept the files, with the right length, names and cover. On all three, 4 minutes are saved within 3 s while a song plays without a gap. Commit `feat: save an edit as WAV or FLAC`

### Task 6: The editor's picture, and the selection

**The drawing comes first of all tasks:** step 1 is done on the first day, and tasks 1 to 5 go on while the owner looks.

**Files:** create `app/cutter.blood`, `app/cutter_tests.blood`; modify `look/controls.blood`, `app/window.blood`, `app/player.blood`, `app/options.blood`, `app/main.blood`, `docs/look.md`

- [ ] **Step 1: Draw it.** 880x600 and 560x360, in the style of look.md, with a real waveform: the whole song, a selection, zoomed in, edited and not saved, while it is read, while it is saved, "cannot be read". Send the pictures. **Wait for the owner's answer before step 3**

What is fixed already:

- It takes the place of the list, as look.md says. The glass, the position bar and the keys stay where they are. Opening the settings of a visual closes it, and the other way round.
- **It shows the track that plays.** E or its key opens it, E or Escape closes it. Next and Previous go to another song, and the editor with them. While it is open the music stops at the song's end.
- **The glass and the position bar show the edit:** its length, its place. The level display and the visuals follow what is heard, as always.
- Play the selection: Enter. Space goes on from the position, as always.

| Keys in the editor | |
|---|---|
| a click, a drag in the waveform | the position; a selection. Shift+click moves its nearer end |
| `[` and `]` | the selection begins or ends where the music is now |
| Shift+Left, Shift+Right | make the selection longer or shorter by what one point shows |
| Cmd or Ctrl with A | select all. Escape takes the selection away first, then closes |
| Up, Down, Cmd or Ctrl with the wheel | closer, further, around the pointer or the position. Down to single frames |
| the wheel, Page Up, Page Down, Home, End | along the song |

- [ ] **Step 2: The selection and the zoom, without a window.** `app/cutter.blood`:

```blood
pub struct View { pub from: f64, pub per: f64 }                // the frame at the left edge, and frames to a point
pub fn View.zoom(mut w: View, by: f64, around: f64, width: f64, frames: u64)
pub fn View.at(w: View, x: f64) -> u64
pub struct Cutter { pub open: bool, pub edit: core.Edit, pub view: View, pub picked: Option<(u64, u64)>, pub clip: Option<core.Take>, pub busy: Option<Work> }
pub enum Work { Measures { number: u64 }, Saves { done: f64 } }
```

  Failing tests: `"zooming keeps what is under the pointer"`, `"it stops at the whole song and at single frames"`, `"a drag to the left selects too"`, `"a drag beyond the edge scrolls"`, `"the view goes along with the music, unless someone looks elsewhere"`
- [ ] **Step 3: The panel, as the owner approved it.** At most 256 lines to a canvas; drawn again only when the edit, the view or the selection changes, the position is a line of its own above. Failing tests: every key of the table, Tab through all controls, names for screen readers ("Selection from 0:12.500 to 0:15.000"),
  an empty list, a track that cannot be played, both sizes
- [ ] **Step 4: Playing.** With the editor open `Player` answers every question for what follows with `ThenStop`, and the app sends `Cmd.Edit` when the song has an edit. Closing it goes on with the file itself at `Edit.to_file` of what is heard, opening it at `Edit.from_file`. Failing tests: `"opening and closing is not heard"` for a song without an edit, `"the song stops at its end while the editor is open"`, `"Enter plays the selection once"`
- [ ] **Step 5:** `--press` gets E and the editor's keys, `--picture` shows it. Look at it on all three at both sizes. 99 of 100 pictures within 16.7 ms on each while it scrolls. Commit `feat: see a song, and select in it`

### Task 7: The operations, and edits that stay

**Files:** create `app/edits.blood`, `app/edits_tests.blood`; modify `app/cutter.blood`, `app/cutter_tests.blood`, `app/session.blood`, `app/window.blood`

| | Key | Without a selection |
|---|---|---|
| Trim | Cmd or Ctrl+T | off |
| Copy, cut | Cmd or Ctrl+C, X | off |
| Paste | Cmd or Ctrl+V | at the position. What was pasted is selected then |
| Delete | Delete or Backspace | off |
| Normalize | Cmd or Ctrl+N | the whole song |
| Fade in, fade out | Cmd or Ctrl+Left, Right (toward the silent end) | from the beginning to the position; from the position to the end |
| Undo, redo | Cmd or Ctrl+Z, Shift with it (Ctrl+Y too) | |
| Start over | only a key on the screen | the plain song again; undo brings the edit back |

- **Normalize** raises or lowers so that the highest point is 1 dB below full level (0.891). It asks `Look.Peak`; the song plays on meanwhile, and another change before the answer cancels it. Silence: "This part is silent."
- **The copy** lives until Earshine is closed, and can be pasted into another song.
- **A change while it plays** is heard at once, and the position goes along (`Edit.follow`).
- **Edits stay,** in `edits.json` beside the session, with the size and time of each file, without their undo steps. Nothing is asked when Earshine closes. The list plays the original; its row says that there is an edit.
- **The file was changed or is gone:** "Ripples was changed by another program, so its edit no longer fits." The edit is set aside in the file, not deleted, and comes back when the old file does.

- [ ] **Step 1: Write the failing tests:** each operation by key and by click, what is off without a selection, `"undo also brings back the selection"`, `"a paste into a song of another rate"`, `"an edit survives a restart"`, `"a changed file does not get an old edit"`, `"a missing drive keeps the edit"`,
  `"normalize brings a song that is too loud below full level"`, `"a broken edits.json is put aside"`, `"a second Earshine changes no edits"`
- [ ] **Step 2:** Build it until they pass
- [ ] **Step 3:** With the real program on all three, silent: `--press` cuts, pastes, fades and undoes in a playing song for 60 s. Expected: 0 gaps. Commit `feat: trim, copy, paste, delete, normalize, fade`

### Task 8: A new file, or the original replaced

**Files:** modify `desk/desk.blood`, `desk/native/{desk.h,mac.m,linux.c,win.c}`, `desk/desk_tests.blood`, `app/cutter.blood`, `app/window.blood`, `app/main.blood`

**Produces:**

```blood
/// Asks where to save a song. The ending the person chose, .flac or .wav, says how.
pub fn desk.pick_song(name: str) needs { Desk }
/// Puts a file where the person can bring it back. False when this place has none, as on many network drives.
pub fn desk.throw_away(path: str) -> bool needs { Files }
```

- macOS `-[NSFileManager trashItemAtURL:resultingItemURL:error:]`, Windows `IFileOperation` with `FOFX_RECYCLEONDELETE` and no questions, Linux `org.freedesktop.portal.Trash`.
- **Save** (Cmd or Ctrl+S in the editor) suggests "NAME (edited).flac" beside the original, `.wav` when the original is a WAV. The file comes into the list below the original, and the edit stays as it is, marked as saved.
- **Replace original** is there only when the original is a WAV or FLAC with one or two channels. It asks once: "Replace "Ripples"? The old file goes to the Trash." (Windows: "Recycle Bin"), with "Replace" and "Cancel". Cancel has the focus.
- **The order:** write the new file beside it and flush it, `LetGo` and wait for `Free`, note in `edits.json` that the new file is whole and whose place it takes, throw the old one away, give the new one its name, remove the note, go on playing at the same place. When throwing away fails nothing has changed: "The old file cannot be put in the Trash, so nothing was replaced. Save a copy instead."
- While it is saved the strip of the list shows how far it is, with "Stop". The music plays on, and the edit cannot be changed until it is done.
- Closing Earshine meanwhile stops the saving and removes the part. At the next start, parts named in `edits.json` are
  looked at: one that is noted as whole, and whose original is gone, **gets its name**, for it may be the only copy in place. Any other is removed. Files nobody noted are left alone.
- **After replacing,** the song starts with no edit, and its waveform is read anew. A copy taken from the old file is forgotten, and edits of other songs that use it are told apart by size and time (task 7).

- [ ] **Step 1:** Try the three wastebaskets with a throwaway file each, also with Japanese letters in the name, and see that it can be brought back. If one does not work, tell the owner before going on
- [ ] **Step 2: Write the failing tests:** `"a replaced file is the edit, and the old one is in the wastebasket"` (the test puts it back and removes it), `"without a wastebasket nothing is replaced"`, `"an MP3 cannot be replaced, and it says why"`, `"saving over a song in the list reads it anew"`, `"ended at every step, one whole file is left"` (the program is ended after each of the seven steps and started again: the song is there under its own name, old or new, and no part is left)
- [ ] **Step 3:** Build it until they pass on all three. On Windows, replace the song that is playing
- [ ] **Step 4:** Commit `feat: save an edit, or replace the original`

### Task 9: Measure, review, listen

**Files:** modify `docs/measurements.md`, `docs/build-plan.md`, `PRODUCT.md`, `docs/look.md`

- [ ] **Step 1:** On each system: gaps in 60 s of editing while a visual runs on the glass (0); memory with the editor open, with and without a visual (150 and 100 MB); first sound within 1 s with 100 kept edits; the waveform of 4 minutes (2 s); how soon a change is heard (0.1 s); scrolling (16.7 ms); saving 4 minutes (3 s); the program's size
- [ ] **Step 2:** The cut measure of this plan again, on the owner's songs and the real reader. Expected: no more than without a cut, give or take 10 in 2,400
- [ ] **Step 3:** One independent review of the whole stage, then one pass of fixes, as before
- [ ] **Step 4:** The owner listens: ten cuts of their choice in their own music, a fade, a normalized M4A, a saved file in another player
- [ ] **Step 5:** Update PRODUCT.md: undo and "never overwrite" are built. Commit `docs: record stage 5 measurements`, then write the stage 6 plan

## Order

The drawing (task 6, step 1) goes out first. 1 is before everything that reads. 2 needs nothing. 3 needs 1 and 2, 4 and 5 need 3. 6 needs 3 and 4 and the owner's answer, 7 needs 6, 8 needs 5 and 7, 9 is last.

## Decisions for the owner

| Decision | Needed before | Suggestion |
|---|---|---|
| Saving as WAV and FLAC only | Task 5 | Yes. MP3 and AAC would need encoders and lose quality with every save. So an MP3 cannot be replaced, only saved as a new file |
| "Replace original" puts the old file into the wastebasket | Task 8 | Yes, after asking once. Where there is no wastebasket it does not replace |
| Unsaved edits stay, also after closing, and nothing is asked. The list goes on playing the original | Task 7 | Yes. An edit is a few hundred bytes, and nothing can be lost by closing |
| The editor shows the track that plays, and the music stops at its end while it is open | Task 6 | Yes. One song on the glass and in the editor, and it does not run off to the next one while you cut |
| Copying from one song into another | Tasks 3 and 7 | Yes. People expect it of copy and paste. Different rates are converted |
| Normalize goes to 1 dB below full level | Task 7 | Yes. Exactly full level can still crackle in some players, and nobody hears the difference of 1 dB |

You also see the editor as a picture before it is built.

## Left out on purpose

- Recording, several tracks at once, effects, noise removal: the brief leaves them out.
- Loudness by ear instead of by the highest point (as streaming services do it). It is another operation with the same name, and could be a switch later.
- Snapping to the beat. The beat finder of stage 3 could do it, but only with the song read ahead.
- Chapters, cue sheets, and several files saved at once.
- AIFF. It is in neither the brief nor the player.
- Blocking the graphics chip on purpose, still open from stage 4. It waits for the owner and has nothing to do with the editor.
