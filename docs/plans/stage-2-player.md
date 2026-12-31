# Stage 2: The player. Implementation plan

> **For agentic workers:** use superpowers:subagent-driven-development or superpowers:executing-plans to work through
> this task by task. Tick the boxes as you go.

**Goal:** a player its owner uses every day in place of their usual one, on macOS, Linux and Windows.

**Architecture:** the rules (list, play order, playlist files) are pure Blood in `core`. A new Blood package, `tags`, reads names,
lengths and covers. A second background task finds and reads files, so neither the window nor the sound waits for a disk. What
Blood's window lacks comes from a small C package, `desk`. The feeder from stage 1 stays, with one change: what follows can be replaced.

**Tech stack:** Blood 0.0.28 with `ui`, `ui.app`, `ui.tokens`, `ui.desktop`, `image`, `walk`, `std.json`. AppKit; XCB and D-Bus; OLE and Win32.

**Spec:** [PRODUCT.md](../../PRODUCT.md) and the [build plan](../build-plan.md). Stage 1's results are in [measurements.md](../measurements.md).

## Global constraints

- Everything in stage 1's [global constraints](stage-1-sound.md#global-constraints) still holds.
- Toolchain stays `0.0.28`. Before task 5, look at [#166](https://github.com/anomalyco/blood/issues/166) and
  [#12700](https://github.com/anomalyco/blood/issues/12700) again. If a release has either, upgrade first in a commit of its own and leave our version of it out.
- Limits, set by the owner: first sound within 1 s of launch, at most 100 MB while playing without a visual. Both must hold with 10,000 tracks in the list.
- The window looks the same on all three systems: our own icons and controls, no system symbols.
- Every control has a name for screen readers and can be used from the keyboard.
- Earshine never changes, moves or deletes a music file.
- Tests never touch the person's real session. They use a temporary folder.
- Songs in tests are made by `tools/make_testdata.py`. No one's music goes into the repository.

## Review focus

The five things most likely to bite someone that the brief does not mention. Each has a test in the task shown.

1. Changing the order, shuffle or repeat in the last second of a song: the right track follows (task 4).
2. A folder with 10,000 songs, on a slow disk, with links that go in circles: it can be stopped, and the music plays on (task 6).
3. Files that have moved, or a drive that is not plugged in: the row stays and says so, and works again when the file is back (task 6).
4. Tags that lie: wrong text encodings, sizes larger than the file, a 200 MB cover (task 3).
5. A crash or power cut while saving: the last good session is still there (task 6).

## What was checked for this plan

| Question | Answer |
|---|---|
| Can Blood show 10,000 rows? | It has lists that lay out only the visible rows (`v.list`). Speed is measured in task 7. |
| Dropped files | Blood still has none on any system. Patches exist in #166 but are not merged. We write our own. |
| File dialogs | Blood has them on macOS and Windows, not on Linux. |
| Linux title bar | GNOME draws none for Blood's Wayland window. As an X11 window it does: tried on 2026-12-31 on a virtual GNOME screen for 16 s, with no freeze, no gaps in the sound, and 38 MB of memory instead of 52. |

## Files

```
core/playlist.blood      the list: tracks, add, remove, move, undo
core/order.blood         what plays next: shuffle, repeat. Replaces core/queue.blood
core/m3u.blood           playlist files as text
tags/                    new package: names, lengths and covers from MP3, M4A, FLAC and WAV
sound/feeder.blood       changed: what follows can be replaced
desk/                    new package: dropped files, dialogs, the Linux title bar, media keys
desk/native/desk.h       the C interface below; mac.m, linux.c, win.c implement it
look/                    new package: colours, type, motion, icons, and our controls
app/scan.blood           the background task that finds and reads files
app/session.blood        what is remembered between runs
app/player.blood         changed: works with track ids, not positions
app/list.blood           the list on screen: scrolling, selection, dragging
app/window.blood         layout and keys
docs/look.md             the chosen look, as values
```

`core` keeps `caps: []`. `tags` reads files only. `desk` alone has C besides `sound`.

---

### Task 1: Choose the look (owner)

**Files:** create `docs/look/` (three pictures) and `docs/look.md`. No app code. Tasks 2 to 6 do not depend on it, so they need not wait.

**Produces:** `docs/look.md`: colours, type sizes, spacing, icon set, control shapes, motion times, and the layout, each as a value task 7 can copy.

- [x] **Step 1:** Make three directions that differ in idea, not only in colour. Each is one picture of the whole window at 880x600 with a real-looking list of 20 tracks, the playing one marked, plus the same window at its smallest size, 560x360. Each shows where stage 3's visual and stage 5's editor will go.
- [x] **Step 2:** Check each against PRODUCT.md: fun and professional, familiar to someone who loved Winamp but no copy, not Blood-themed. Body text has at least 4.5:1 contrast.
- [x] **Step 3:** The owner picks one, or names what to combine.
- [x] **Step 4:** Write `docs/look.md`. At most two font files, with licences that allow shipping them. (It became three files of two families: the chosen picture has bold titles. The owner agreed.) Commit `docs: choose the look`.

### Task 2: The list and the play order

**Files:** create `core/playlist.blood`, `core/order.blood`, `core/m3u.blood` (tests in the same files); delete `core/queue.blood` in task 6, when `app` stops using it

**Produces:**

```blood
pub struct Info { pub title: str, pub artist: str, pub album: str, pub number: u32, pub seconds: f64 }
@derive(Copy, Eq, Show) pub enum State { Unread, Ready, Missing, Broken }
pub struct Track { pub id: u64, pub path: str, pub info: Info, pub state: State, pub why: str }
```
`Playlist.new()`, `add(mut p, paths: [str], at: u64) -> Vec<u64>` (the new ids), `remove(mut p, ids: [u64])`, `move_to(mut p, ids: [u64], at: u64)`
(they keep their order among themselves), `undo(mut p) -> bool` (the last 20 changes to the list), `ids(p) -> Vec<u64>`, `len(p)`, `track(p, i: u64) -> view Track`,
`index_of(p, id: u64) -> Option<u64>`, `set(mut p, id: u64, info: Info, state: State, why: str)`. Ids start at 1, stay below 2^32 and are never reused.

```blood
@derive(Copy, Eq, Show) pub enum Repeat { Off, All, One }
```
`Order.new(seed: u64)`, `sync(mut o, ids: [u64])` (after every change to the list), `current(o) -> Option<u64>`, `follows(o) -> Option<u64>` (what plays when this
track ends), `advance(mut o) -> Option<u64>` (it ended), `skip(mut o) -> Option<u64>` (the Next button), `back(mut o) -> Option<u64>`, `play(mut o, id: u64) -> bool`,
`set_shuffle(mut o, on: bool)`, `set_repeat(mut o, r: Repeat)`.

`m3u.read(bytes: [u8], folder: str) -> Vec<Entry>` with `Entry { path: str, title: str, seconds: f64 }`, and `m3u.write(entries: [Entry], folder: str) -> str`.

- [x] **Step 1: Write the failing tests**

```blood
test "what follows is always what comes" {
    // 2,000 random changes: play, skip, back, shuffle, repeat, sync with tracks added and removed
    // before each advance: let said = o.follows(); assert o.advance() == said
}
test "shuffle plays everything once before anything twice" {
    let o = Order.new(7)
    o.sync([1, 2, 3, 4, 5])
    assert o.play(3)
    o.set_shuffle(true)
    assert o.current() == .Some(3)                 // the music does not jump
    let heard: Vec<u64> = [3]
    while o.advance() is .Some(id) { heard.push(id) }
    heard.sort()
    assert heard == [1, 2, 3, 4, 5]
}
test "repeat one repeats, but Next still moves on" {
    let o = Order.new(7)
    o.sync([1, 2])
    o.set_repeat(.One)
    assert o.follows() == .Some(1) && o.advance() == .Some(1)
    assert o.skip() == .Some(2)
}
```

| Test | Asserts |
|---|---|
| `"a new round does not start with the last track"` | shuffle and repeat all, 5 tracks, 200 seeds: the first of a round is never the last of the one before |
| `"back goes through what was heard"` | with shuffle, `back` three times gives the last three heard, in reverse |
| `"removing the playing track lets it finish"` | `sync` without the current id: `current` stays, `follows` is the track that came after it |
| `"moving keeps the order"` | `[1,2,3,4,5]`, `move_to([2,5], 0)` gives `[2,5,1,3,4]`; `move_to([1,2], 4)` gives `[3,4,1,2,5]` (the place counts before the move) |
| `"undo brings back a cleared list"` | same ids, same order, same info |
| `"10,000 tracks are quick"` | 10,000 `set` calls by id and one `sync` take under 100 ms together in a release build |
| `"playlist files from others open"` | UTF-8 with and without a mark, Windows-1252 in `.m3u`, CRLF, `\` in relative paths, `file://` with `%20`, `#EXTINF` with commas in the title; web addresses are left out |
| `"what is written reads back"` | same paths, titles and seconds, also for `Żółć – 日本 🎵.wav`; songs below the playlist's folder are written relative to it |

- [x] **Step 2:** Run `blood test core`. Expected: refused, names not defined.
- [x] **Step 3:** Implement. With shuffle and repeat all, the next round is drawn as soon as the last track of this one plays, or `follows` could not know it.
- [x] **Step 4:** Run `blood test core`. Expected: all pass.
- [x] **Step 5:** Commit `feat(core): add the playlist, shuffle and repeat`

### Task 3: Names, lengths and covers

**Files:** create `tags/package.blood` (`caps: [.Fs]`), `tags/tags.blood`, `tags/id3.blood`, `tags/mp4.blood`, `tags/flac.blood`, `tags/wav.blood`, `tags/tags_tests.blood`; modify `tools/make_testdata.py`

**Produces:** `tags.read(path: str) -> core.Info needs { std.sys.Fs } fails { std.sys.IoError }` (a file without tags gives empty text, not a failure) and
`tags.cover(path: str) -> Option<Vec<u8>> needs { std.sys.Fs } fails { std.sys.IoError }` (JPEG or PNG bytes, the front cover if there are several).

In Blood rather than each system's own reader: the three systems disagree about odd tags, and this code reads files from strangers.
Formats: ID3 2.2, 2.3, 2.4 and 1; MP4 `ilst`; FLAC and its picture block; WAV `LIST INFO` and `id3 `. Length: FLAC and WAV headers, MP4 `mvhd`, MP3's Xing or
Info count, else size over bit rate. The decoder's exact length replaces it once a track plays.

- [x] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"every format gives the same names"` | the same title, artist, album and number from all four, with `Żółć – 日本 🎵` in the title |
| `"old encodings read right"` | ID3 Latin-1, UTF-16 with either mark, UTF-16BE, UTF-8, and unsynchronised tags |
| `"lengths are close"` | within 0.1 s of the truth for each `whole.*`, and for an MP3 of varying bit rate without a Xing note within 10% |
| `"covers come out unchanged"` | the bytes that went in, from MP3, M4A and FLAC; the front one of two |
| `"tags that lie do no harm"` | every size field in turn set to 0, 2^31 and 2^32-1, and each file cut at every 97th byte: no trap, and never more than 1 MB of memory |
| `"a huge cover is left out"` | a cover over 16 MB gives `.None` |
| `"only the needed part is read"` | names from a 200 MB M4A with its index at the end read under 1 MB |

- [x] **Step 2:** Run `blood test tags`. Expected: refused, names not defined.
- [x] **Step 3:** Implement.
- [x] **Step 4:** Run `tools/check.sh` on all three systems. Expected: all pass.
- [x] **Step 5:** Commit `feat(tags): read names, lengths and covers`

### Task 4: Change what follows

**Files:** modify `sound/feeder.blood`, `sound/feeder_tests.blood`, `sound/native/flac.c`, `linux.c`, `source_tests.blood`

Today the feeder asks once what follows and keeps the answer. It reads up to 1.4 s ahead, so near the end of a song a changed answer comes too late.

**Produces:** `Cmd.Then { after: u64, id: u64, path: str }` and `Cmd.ThenStop { after: u64 }`. They may come at any time and as often as wanted. The latest one counts,
even when the old next track is already in the buffer. One whose `after` is neither being heard nor the last one given is ignored.

- [x] **Step 1: Write the failing tests**, on the null output

| Test | Asserts |
|---|---|
| `"the last answer counts"` | `Then b`, then `Then c` 1 s later: `c` follows, joined without a seam, `gaps() == 0` |
| `"it counts in the last second too"` | the same with 0.5 s left: `b` is never heard, `c` follows within 20 ms of `a`'s end, no neighbouring samples differ by more than 0.06 |
| `"stopping in the last second stops"` | `ThenStop` with 0.5 s left: `a` plays to its end, then one `Ended` |
| `"a late answer changes nothing"` | `Then { after: a }` once `b` is heard: `b` plays on |
| `"a FLAC of unknown length can be sought"` | a FLAC whose header says 0 frames: `seek` to 1.5 s is exact, and its length is known once it has been read to the end |

- [x] **Step 2:** Run `blood test sound -k "answer"`. Expected: refused, `Then` has no field `after`.
- [x] **Step 3:** Implement. When the old next track is already in the buffer, use `move_to` for the track being heard at the second being heard, then carry on with the new one.
- [x] **Step 4:** Run `tools/check.sh` on all three systems, `blood test sound` five times on each. Expected: all pass.
- [x] **Step 5:** Commit `feat(sound): let what follows be replaced`

### Task 5: What Blood's window lacks

**Files:** create `desk/package.blood`, `desk/desk.blood`, `desk/desk_tests.blood`, `desk/native/{desk.h,mac.m,linux.c,win.c}`; delete `app/native/linux.c` (its one setting moves here)

**Produces:**

```c
void     es_desk_prepare(void);     // before the first window opens
uint32_t es_desk_attach(void);      // after it opened, on its thread. 1 when files can be dropped
uint64_t es_desk_next(uint8_t *event, size_t cap);  // the next event's size, 0 for none; one that does not fit stays
uint32_t es_desk_pick(uint32_t kind);  // Linux: 0 files, 1 a folder, 2 where to save. The answer is an event
void     es_desk_fake_drop(const uint8_t *paths, size_t len);  // tests: goes through the system's own drag object
```
```blood
pub enum Event { Hover { x: f32, y: f32 }, Leave, Drop { paths: Vec<str>, x: f32, y: f32 }, Picked { paths: Vec<str> }, NotPicked { why: str } }
```
`desk.next() -> Option<Event>`, `desk.pick_files()`, `desk.pick_folder()`, `desk.pick_save(name: str)`. Positions are in window points from the top left.
The picks give an event on every system, so that the window has one way to handle them.

- **macOS:** `NSDraggingDestination` methods added at run time to Blood's own view. If Blood has them itself one day, `attach` returns 0 and ours go. Dialogs from `desk` too, in the end, as on the other systems.
- **Windows:** `RegisterDragDrop` on Blood's window, long paths included. Dialogs from `desk` too, in the end.
- **Linux, title bar:** when `DISPLAY` is set, `prepare` takes `WAYLAND_DISPLAY` out of our environment, so that Blood opens an X11 window and the desktop frames it. `EARSHINE_WAYLAND=1` keeps Wayland. It keeps stage 1's "mailbox" setting.
- **Linux, drops:** the XDND messages go to Blood's connection. Define `xcb_poll_for_event` and `xcb_wait_for_event` in our program, pass everything on to the real ones, and keep the drag messages.
- **Linux, dialogs:** the desktop portal's `FileChooser` over D-Bus, on its own connection.

- [x] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"dropped files arrive in order"` | three paths, one of them `Żółć – 日本 🎵.wav`, as one `Drop` |
| `"many files arrive whole"` | 10,000 paths, more than the first buffer holds |
| `"addresses become paths"` | Linux: `file:///m/a%20b.mp3` gives `/m/a b.mp3`; a web address is left out |
| `"no desktop says so"` | Linux without a session bus: `NotPicked` with a reason, no hang |

- [x] **Step 2:** Run `blood test desk`. Expected: refused, names not defined.
- [x] **Step 3:** Implement. Nothing here may wait: a portal that does not answer must not hold up the window.
- [x] **Step 4:** Linux, on a virtual GNOME screen: the window has a title bar, a small X11 program drops two files on it and both arrive, and the picture does not freeze for 5 minutes. On macOS and Windows, `attach` returns 1 in the real app.
- [x] **Step 5:** If the Linux drop cannot be made to work in this way, leave it out, let the dialogs do the job there, and record it as a known gap. Do not copy Blood's window code into this repository.
- [x] **Step 6:** Run `tools/check.sh` on all three systems. Commit `feat(desk): accept dropped files, and frame the window on Linux`

### Task 6: Find, read and remember

**Files:** create `app/scan.blood`, `app/session.blood`, tests for both; modify `app/player.blood`, `app/options.blood`, `app/main.blood`, `app/playing_tests.blood`; delete `core/queue.blood`

**Produces:**

```blood
pub enum Ask { Find { round: u64, paths: Vec<str> }, Read { id: u64, path: str }, Cover { id: u64, path: str }, Stop }  // it ends when the channel is closed
pub enum Found {
    Files { round: u64, paths: Vec<str> }      // up to 100 at a time
    Done { round: u64, skipped: u64 }          // skipped: not music, or a name that cannot be read
    About { id: u64, info: core.Info, state: core.State, why: str }
    Cover { id: u64, rgba: Vec<u8>, side: u64 }  // at most 512x512; empty when there is none
}
```
`scan(asks, finds)` runs as a task of its own, beside the feeder. `Session.load(folder: str) -> Session` and `Session.save(s, folder: str)`.

- Folders are read all the way down, in natural order: `2 b.mp3` before `10 a.mp3`. Hidden files are left out. A dropped playlist file brings its tracks.
- The rows on screen are read first, then the rest.
- `session.json` holds the list with its info, the playing track and second, volume, shuffle, repeat, window size, and a format number. It is in `~/Library/Application Support/Earshine`, `$XDG_STATE_HOME/earshine` (else `~/.local/state/earshine`) or `%APPDATA%\Earshine`. It is written with `std.sys.Fs.write_durable` (`write_atomic` does not survive a power cut), two seconds after a change, every 30 s while playing, and on closing.
- Files dropped into an empty list play at once, when nothing is heard. Decided by the owner on 2026-12-31.
- One Earshine at a time keeps the session: it holds `session.lock` beside it (`desk.hold`), which the system frees when the program ends, also after a crash. A second one is read-only and says so. Decided by the owner on 2026-12-31.
- Without files on the command line, Earshine opens the last session, paused where it was. With files, it adds them at the end and plays the first of them. `--session DIR` uses another folder, `--session none` none. Volume then comes from the session unless `--volume` is given.
- `Player` keeps its rounds. The feeder's ids become `round * 2^32 + track id`. After every change to list or order it sends `Then` or `ThenStop` if `follows` changed.

- [x] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"folders come in natural order"` | nested folders, `2` before `10`, accents, `.hidden` and `._x.mp3` left out |
| `"a circle of links ends"` | a folder linking to its parent: every song once |
| `"finding can be stopped"` | 10,000 files, `Stop` after the first `Files`: no more within 100 ms |
| `"the music does not wait"` | the null output plays while 10,000 files are found and read: `gaps() == 0` |
| `"a session comes back"` | everything listed above, equal after save and load |
| `"a broken session is kept aside"` | a cut file: starts empty with a message, and the file is now `session.broken.json` |
| `"a newer session is not touched"` | a higher format number: starts empty, says so, and never saves over it |
| `"a missing file keeps its row"` | state `Missing`; playing it skips on; once the file is back, playing it works and clears the state |
| `"nothing plays: it says why"` | every file broken: playback stops after one pass, also with repeat all, and each row keeps its reason |
| `"changing the order changes what follows"` | through the real feeder: shuffle, move and remove while playing; the tape carries the track `follows` named |

- [x] **Step 2:** Run `blood test app`. Expected: refused, names not defined.
- [x] **Step 3:** Implement. On closing, wait at most 1 s for the two tasks, then end the program: a dead network drive must not keep it alive.
- [x] **Step 4:** Run `tools/check.sh` on all three systems. Expected: all pass.
- [x] **Step 5:** Commit `feat: find music and remember the session`

### Task 7: The window, in the chosen look

Needs task 1's answer.

**Files:** create `look/` (`look.blood`, `icons.blood`, `controls.blood`), `app/list.blood`, `app/list_tests.blood`; rewrite the drawing half of `app/window.blood`

**Produces:** the values of `docs/look.md` as constants, controls (`icon_button`, `bar`, `row`, `scrollbar`), and the window: 880x600, at least 560x360, with the playing track's cover and names,
position, previous, play/pause, stop, next, shuffle, repeat, volume, the list, its count and total length, add and save buttons.
`List` holds scroll, selection and drag. Its logic is pure: `List.on(mut l, e: ListEvent, count: u64)`.

- Rows are 30 pt high unless `docs/look.md` says otherwise, drawn with `v.list`, so only what is visible is laid out.
- Click selects, Shift extends, Cmd or Ctrl adds. Double-click plays. Dragging moves the selection; a line shows where it will land, and the list scrolls near its edges. Files from outside land at that line too.
- Stop pauses and goes to the start of the track.

- [x] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"only visible rows are drawn"` | 10,000 tracks at 880x600: fewer than 40 rows in the scene |
| `"selecting works like everywhere"` | click, Shift, Cmd or Ctrl, and both; a selection follows its tracks when they move |
| `"dragging lands where the line is"` | up, down, past both ends, several rows, and onto themselves (no change, nothing to undo) |
| `"a drag can be given up"` | Escape, or the pointer lost: nothing moves |
| `"long names never push anything"` | a 300-character title: every control keeps its place at both window sizes |
| `"nothing moves when a message comes"` | as in stage 1, in the new layout |
| `"the window rests when nothing changes"` | paused: ten ticks redraw nothing |

- [x] **Step 2:** Run `blood test app -k "row"`. Expected: refused, names not defined.
- [x] **Step 3:** Implement. Draw again only when something shown has changed; the time changes once a second, the bar once a pixel.
- [x] **Step 4:** Compare a picture from each system with the chosen one, side by side, at both sizes. List every difference and fix or explain it.
- [x] **Step 5:** Measure scrolling through 10,000 tracks for 10 s on each system while music plays. Expected: 99 of 100 frames within 16.7 ms, `gaps 0`. If not, find out why before going on.
- [x] **Step 6:** Run `tools/check.sh` on all three systems. Commit `feat: the player's window`

### Task 8: Keys, empty places and mistakes

**Files:** modify `app/window.blood`, `app/list.blood`, their tests

| Keys | |
|---|---|
| Space, V, N, P | play or pause, stop, next, previous |
| Left, Right | 5 s back or on |
| Up, Down, Page Up, Page Down, Home, End, with Shift to extend | move in the list |
| Enter | play the selected track |
| `+`, `-` | volume by 5% (Up and Down did this in stage 1; a list needs them) |
| S, R | shuffle, repeat |
| Delete or Backspace, Alt+Up, Alt+Down | remove, move the selection |
| Cmd or Ctrl with A, Z, O, Shift+O, S | select all, undo, add files, add a folder, save the playlist |

- A button reached with Tab is pressed by Space and Enter. The position and volume bars can be reached with Tab too, and then take the arrow keys.
- **Empty:** the list says how to begin, with buttons to add files or a folder, and lights up while files hover over it.
- **Loading:** tracks appear as they are found, with a count and a way to stop. Names replace file names as they are read, without the rows moving.
- **Mistakes:** a missing or broken track keeps a mark, and its reason is shown when it is selected. When nothing in the list can be played, that stays on screen, not for 8 seconds.

- [x] **Step 1: Write the failing tests:** one per row of the table; `"Space presses the button Tab reached"`; `"the bars work from the keyboard"`; one each for the empty, loading, missing, broken and nothing-plays states, asserting the exact words shown.
- [x] **Step 2:** Run `blood test app -k "key"`. Expected: fails.
- [x] **Step 3:** Implement. Write the texts in plain words that say what to do next.
- [x] **Step 4:** Use the whole app without a mouse, on each system. With VoiceOver on the Mac and Narrator on Windows, every control says its name and state. (Checked through what both read from the window, not by listening.)
- [x] **Step 5:** Run `tools/check.sh` on all three systems. Commit `feat: work from the keyboard, and say what is going on`

### Task 9: Media keys

Nothing else depends on this task. If it proves hard on one system, it can wait for a later stage there.

**Files:** modify `desk/desk.blood`, `desk/native/*`, `app/main.blood`

**Produces:** `desk.playing(info: core.Info, playing: bool, at: f64)` and `Event.Media { key: Key }` with `Key` one of `Play, Pause, Toggle, Stop, Next, Previous`, and `Event.MediaSeek { seconds: f64 }`.
macOS: `MPNowPlayingInfoCenter` and `MPRemoteCommandCenter`. Windows: `SystemMediaTransportControls` for our window. Linux: MPRIS over D-Bus.

- [x] **Step 1: Write the failing tests:** `"Play twice still plays"` (Play, Pause and Toggle stay three different things); `"keys after closing do nothing"`; on Linux, `Next` sent over a private session bus arrives, and the title can be read back.
- [x] **Step 2:** Run `blood test desk -k "media"`. Expected: refused, names not defined.
- [x] **Step 3:** Implement. Tell the system on every change of track, play or pause and seek, not on every tick.
- [x] **Step 4:** Run `tools/check.sh` on all three systems. Commit `feat(desk): follow the media keys`

### Task 10: Measure, then live with it

**Files:** modify `docs/measurements.md`, `docs/build-plan.md`

- [x] **Step 1:** On each system, with 10,000 tracks in the session: launch to first sound (`--report`, middle of 5), memory after 60 s of playing, processor share while playing and while paused, program size. Expected: within the limits.
- [x] **Step 2:** One independent review of the whole stage, then one pass of fixes, as in stage 1.
- [ ] **Step 3:** The owner, at the Linux and Windows machines' own screens: listen, drag files in from the file manager, unplug headphones mid-song, and watch that the picture never freezes. This also closes what stage 1 left open there.
- [ ] **Step 4:** The owner uses Earshine for a week in place of their usual player and writes down what annoys them. Fix those, each with a test.
- [ ] **Step 5:** Done when that list is empty. Commit `docs: record stage 2 measurements`, then write the stage 3 plan.

## Left out on purpose

- **Finding a track by typing.** Winamp had it on J. The brief does not list it, but with thousands of tracks it is the first thing people miss. Needs the owner's word; it would be one more task after task 8.
- Several playlists at once, a library view, an equalizer, changing tags, skins.
- Opening files from the file manager with a double-click. It needs an installer, so it comes with stage 6.
