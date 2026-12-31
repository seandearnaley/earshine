# Stage 4: Visuals from anyone. Implementation plan

> **For agentic workers:** use superpowers:subagent-driven-development or superpowers:executing-plans to work through
> this task by task. Tick the boxes as you go.

**Goal:** anyone can write a visual, drop it in, change it while the music plays and share it. The worst one ever written cannot disturb the sound.

**Architecture:** a visual becomes a folder with a shader and, if it wants, a Lua script. Earshine looks at the folders itself, a few times a second.
A visual that is not ours passes three gates: rules that are checked in its text, a trial in a process of its own that may crash or hang without harm, and
watching while it is shown. Its settings become controls by themselves, and what a person sets is remembered.

**Tech stack:** Blood 0.0.28 with its `shader` and `lua` packages; WGSL; Lua 5.1 as `lua` offers it; the C side of stage 3.

**Spec:** [PRODUCT.md](../../PRODUCT.md), the [build plan](../build-plan.md), [look.md](../look.md) and [visuals.md](../visuals.md), which today says what a visual is given.

## Global constraints

- Everything in the global constraints of [stage 1](stage-1-sound.md#global-constraints), [2](stage-2-player.md#global-constraints) and [3](stage-3-visualizer.md#global-constraints) still holds. Memory limits too: 150 MB with a visual at 1100x720, 250 full screen, 100 without.
- **The sound never waits for a visual, its script, its files or its trial.** None of them is called from the feeder or the callback.
- A visual has no way to files, the network or other programs. Its script gets numbers and gives numbers.
- The flash guard stays on for every visual. A script or a setting cannot turn it off.
- The same folder gives the same picture and the same refusals on all three systems, as far as the rules of task 1 can see.
- On screen the word is "visual". Messages name the file, the line and what to do: "Ripples, line 12: this ( is never closed".
- Tests use folders of their own, never the person's. New option for that: `--visuals FOLDER`.

## Review focus

The five things most likely to bite someone that the brief does not mention. Each has a test in the task shown.

1. A visual passes its trial and then takes Earshine down, at every start, because the last visual is remembered (task 7).
2. An editor that writes a file in two steps, or deletes it first: no flicker of errors, and no half file is shown as broken (task 3).
3. The author renames, removes or retypes a setting that has a remembered value: the others keep theirs, and nothing is refused (task 4).
4. Two visuals with one name, a folder with spaces or Japanese letters, an unreadable one, a link in a circle, a thousand folders (task 3).
5. A song and a folder with a visual are dropped together, or a folder of music that happens to hold a `.wgsl` file: the music still goes to the list (task 6).

## What was checked for this plan

Tried on 2026-12-31 with a throwaway program that draws one visual without a window: on the M1 Pro Mac, on the Ubuntu computer (Intel graphics) and on the Windows PC.
About 40 odd visuals, pictures of 8x8 to 64x64 points.

| Question | Answer |
|---|---|
| Do endless loops hang the graphics chip? | No. Blood's `shader` counts all rounds together and ends them at 256 a point. Naming its counter is refused. |
| Can a broken visual crash Earshine today? | **Yes.** A sum of 1,000 terms, or 1,500 `else if`, ends the whole program on the Mac: the thread that makes a visual ready has a stack of 512 KB. 20,000 minus signs do it on all three. |
| Does a larger stack help? | With 64 MB all of these get an answer on the Mac. |
| Can a visual without any loop take forever? | **Yes.** Functions that each call the next one four times, seven deep: Linux and Windows were still compiling after 8 s. That happens inside our process and cannot be stopped. |
| Can that be seen beforehand? | Yes. WGSL has no recursion, so all calls can be written out and counted. Beam is 1,864 steps, Corona 10,959, Blood's twelve examples at most 11,112, that one 475,132. |
| The worst that 60,000 steps still allow | Half of it, in a loop: about 10 to 20 ms on the Mac, 18 to 24 on the Intel chip and 8 on the PC for 16x16 points. Slow, but it ends, and it can be measured small. |
| Too much memory | A table of 1,000,000 numbers in fours: the Mac takes it, the PC refuses after 2.6 s, Linux was not done after 8. One of 10,000,000 constants: neither of the two was done. |
| What does a trial in a process of its own cost? | Start to finish 80 to 270 ms on the Mac, 45 to 140 on Linux, 160 to 330 on the PC. |
| Can it crash quietly? | Yes on the Mac: with its own signal stack it ends with a code, and macOS writes no crash report. |
| Are refusals readable? | Mostly. Two only say "Validation Error": inputs of its own, and our names. The reason is further down in the text we already get. |
| Is Lua fast enough? | Yes. A small script: 1 µs a picture. 200 moving parts: 0.23 ms, at most 0.74. Clearing up after a picture: 0.02 ms. |
| Do Lua's limits hold? | Yes. At 100,000 steps an endless loop ends after 0.4 ms, the worst try (doubling a text) after 1.5. |
| Does Lua say where a mistake is? | Only for mistakes in writing. While it runs it says "attempt to index a nil value" and no line. Task 5 finds the line. |
| Does noticing a changed file need Blood's `watch`? | No. Asking for three files' times takes 4 µs, listing the folder 19 µs. |

**Not tried:** a visual that really blocks the graphics chip for seconds. It would freeze the screen of whoever sits there. Task 7 does it last, one computer at a time, with the owner told first.

## Files

```
visuals/beam/visual.wgsl, visuals/corona/visual.wgsl    moved: ours are folders too
visual/limits.blood      what a visual's text must keep to, before anything is compiled
visual/trial.blood       tries a visual at a tiny size, and says how it went
visual/script.blood      a visual's Lua: its limits, what it gets and gives
visual/visual.blood      changed: folders, settings with values
visual/given.blood       changed: the script's numbers for the shader
visual/native/visual.c   changed: a larger stack, a watch for the trial, closing without waiting
app/shelf.blood          which visuals there are, and what changed on the disk
app/trials.blood         starts trials in the background and hears their answers
app/tune.blood           the settings: their values, and what a control does to them
look/controls.blood      changed: the controls that are missing
app/{eyes,paint,window,session,options,main}.blood      changed
desk/                    changed: opens a folder in the system's own file window
tools/bad/               visuals that try to do harm, and bad.sh that shows them all while music plays
docs/visuals.md          becomes the guide for everyone
```

---

### Task 1: Rules that are checked in the text

First, because it closes the crash that is there today.

**Files:** create `visual/limits.blood`, `visual/limits_tests.blood`; modify `visual/visual.blood`, `visual/native/visual.c`

**Produces:**

```blood
/// The first rule that the text of a visual breaks, or none. `load` asks it before Blood's `shader` package.
pub fn check(text: str) -> Option<Error>
pub const STEPS: u64 = 60000
/// Words, numbers and signs of `shade` when every call is written out, with Blood's helpers and ours.
pub fn steps(text: str) -> u64
```

| Rule | Says |
|---|---|
| at most 60,000 steps | "One point would take 475,132 steps because its functions call each other so often. 60,000 are allowed." |
| at most 200 signs that calculate in one statement, and 200 `else` in a row | "Line 4: this is too long. Split it into several lines with let." |
| at most 1,024 places in an `array`, where the number is written there or in a `const` | "Line 2: an array can have 1,024 places." |
| no `@group`, `@binding`, `@compute`, `@vertex`, `@fragment`, `override` | "Line 9: a visual has no inputs or entry points of its own. It gets the sound from sound.bass and the like." |
| no names that end in `_` | "Line 7: names that end in _ are Earshine's." |

Checked against Beam, Corona, Blood's twelve examples and our two test visuals: their longest statement has 19 such signs, none has an array, and only Beam breaks a
rule. Its own name `from_` gets another one in this task. The picture stays the same.

- [ ] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"what we ship keeps to the rules"` | Beam, Corona and Blood's twelve examples pass; `steps` of Beam is within 10% of 1,864 and of Corona within 10% of 10,959 |
| `"calls are written out"` | functions that call the next one 4 times, 3 deep: passes; 7 deep: refused; 60 deep: refused, in under 10 ms, without the count running over |
| `"a circle of calls is left to the compiler"` | `a` calls `b` calls `a`: `check` gives none and ends; `load` and the chip then say "cyclic" |
| `"each rule names its line"` | one visual for each row of the table, with the mistake on a known line: exactly the sentence above |
| `"comments and names are not mistaken"` | `@compute` and `x_` in a comment, `my_array`, `a.x * b.x`: no refusal |
| `"long sums do not end the program"` | sums of 200, 1,000 and 12,000 terms go to `Gpu.load` directly: each gives an answer |
| `"the reason is said, not Validation Error"` | `complaint` of wgpu's text for an own input gives its last reason, not its first line |

- [ ] **Step 2:** Run `blood test visual -k "written out"`. Expected: refused, `check` not defined. Run the sums on the Mac. Expected: the test program crashes.
- [ ] **Step 3:** Implement. Steps: count each function once, callees first, and stop at the limit. The thread that makes a visual ready gets a stack of 64 MB on all three systems (on Windows as a reservation, so that it costs nothing until used).
- [ ] **Step 4:** Run `tools/check.sh` on all three systems. Expected: all pass.
- [ ] **Step 5:** Commit `fix(visual): a visual's text can no longer end Earshine`

### Task 2: A trial in a process of its own

**Files:** create `visual/trial.blood`, `app/trials.blood`, `app/trials_tests.blood`, `tools/bad/`; modify `visual/native/visual.c`, `visual.h`, `app/options.blood`, `app/main.blood`

**Consumes:** `check`. **Produces:**

```blood
// visual
/// Loads the visual in `folder` and draws it small. Only for a process that does nothing else: it may crash or hang.
pub fn try_out(folder: str) -> u8 needs { Gpu, std.sys.Fs, std.tasks.Tasks, std.sys.Stdio }   // exit code; prints one line of JSON
// app
pub enum Outcome { Fine, Refused { why: str } }
pub fn outcome(code: Option<u8>, line: str) -> Outcome        // none: killed
pub fn Trials.ask(mut t: Trials, id: str, folder: str, stamp: u64)
pub fn Trials.next(mut t: Trials) -> Option<(str, u64, Outcome)>    // never waits
```

`earshine --try-visual FOLDER` runs `try_out` before anything else of the program is started: no window, no sound, no session.

- It draws 16x16 and then 64x64 points, at 0, 1, 10, 100 and 1,000 seconds, with a loud made-up sound and with silence.
- If 64x64 takes more than 9 ms, 896x504 would take a second. Then: "Ripples is too much for this computer."
- **It watches itself**, on a thread in C: after 5 s it ends with code 78, above 700 MB with 79. A crash ends with 77, quietly. So nothing is left behind even when Earshine is gone. Earshine itself kills it after 8 s.
- 77 and every unknown code: "Ripples made its test run crash." 78: "takes too long to get ready." 79: "needs too much memory."
- One trial at a time. A newer wish replaces the one that waits. Our own visuals have no trial.
- First the trial, then Earshine loads the visual itself, always with task 1's rules.

- [ ] **Step 1: Write the failing tests:** `"each ending has its sentence"` (codes 0, 1, 77, 78, 79, 139 and killed), `"a newer wish replaces the one that waits"`, `"an answer to an old wish is not taken"` (the stamp differs), `"half a line is not an answer"`.
- [ ] **Step 2:** Run `blood test app -k "sentence"`. Expected: refused, `outcome` not defined.
- [ ] **Step 3:** Implement. For the Mac's quiet ending the thread needs a signal stack of its own (`sigaltstack` on that thread), and `_exit`.
- [ ] **Step 4: Prove the net without the rules.** `ES_NO_RULES=1`, read only by `--try-visual`, skips task 1's rules. Put the visuals of the table above into `tools/bad/` and run each. Expected on all three systems: a code from the list within 6 s, no window of any kind (also no console on Windows), no crash report on the Mac, no process left after 10 s.
- [ ] **Step 5:** Commit `feat(app): try a visual in a process of its own first`

### Task 3: Folders, and a picture that follows the file

**Files:** create `app/shelf.blood`, `app/shelf_tests.blood`; move `visuals/*`; modify `visual/visual.blood`, `app/eyes.blood`, `app/paint.blood`, `app/window.blood`, `app/options.blood`, `app/main.blood`, `docs/look.md`

**Produces:**

```blood
// visual
pub struct Place { pub id: str, pub folder: str, pub ours: bool, pub stamp: u64 }
pub fn find(ours: str, theirs: str) -> Vec<Place> needs { std.sys.Fs }        // by id; a person's own takes the place of ours
pub fn read(p: Place) -> (str, str) needs { std.sys.Fs } fails { Error }      // visual.wgsl, and visual.lua or empty; 64 KB each
// app
pub enum News { New { id: str }, Changed { id: str }, Gone { id: str } }
pub fn Shelf.look(mut s: Shelf, now: u64, shown: str) -> Vec<News> needs { std.sys.Fs }
```

- A person's visuals are in `visuals` inside the folder of the session (`session_folder`): on the Mac `~/Library/Application Support/Earshine/visuals`. It is made at the first start.
- The folder's name is the id. `stamp` comes from the times and sizes of the two files. The shown visual is asked for 4 times a second, the list once. A change counts when two looks in a row see the same. At most 500 folders are read; links are followed once.
- **Live:** the old picture goes on until the new one is ready. Time and settings go on, `before` begins empty. From saving to seeing: under 1 s.
- **Broken:** the message stands where the picture was, on the dark glass, in its own window and in full screen too, and stays until the file is right again. Then the picture is back by itself. An own window or full screen does not close because of a typing mistake.
- A new folder joins the round of X in alphabetical order and says "Ripples is here. Press X." on the glass for 4 s. It does not push itself in front. One that is gone while it is shown gives way to the next.
- When there is none at all: "There are no visuals. Put Earshine's own back, or add one." (Until now nothing was said.)

- [ ] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"folders are visuals, and nothing else is"` | a folder with `visual.wgsl`, one without, a lone file, `.hidden`, names with spaces and in Japanese: exactly the right ids, sorted |
| `"a person's own takes the place of ours"` | `beam` in both: one place, theirs; when it goes, `Changed` and ours is back |
| `"a file that is still being written is left alone"` | size changes at every look for 2 s: no news until 2 looks agree, then one |
| `"delete and write again is one change"` | gone for one look, back at the next: one `Changed`, no `Gone` |
| `"many folders, and one that cannot be read"` | 1,000 folders, one unreadable, a link to its own parent: 500 at most, under 20 ms, no failure |
| `"a mistake is shown where the picture was"` | `Refused` on the glass, in the own window and in full screen: the place stays, `why` has the file's line; `Changed` brings the picture back without a key |
| `"the same visual goes on"` | after `Changed`, `frame.time` and the settings are the ones before |

- [ ] **Step 2:** Run `blood test app -k "folders are"`. Expected: refused, `Shelf` not defined.
- [ ] **Step 3:** Implement. Only a visual that is not `ours` waits for its trial.
- [ ] **Step 4: Try it for real** on each system: save a visual 20 times while music plays, 5 of them broken, once with an editor that replaces the file. Expected: 0 gaps, every good one on screen within 1 s, every broken one with its line.
- [ ] **Step 5:** Write the messages into `docs/look.md`. Commit `feat: visuals are folders, and follow their files`

### Task 4: Settings on screen

**Files:** create `app/tune.blood`, `app/tune_tests.blood`; modify `visual/visual.blood`, `look/controls.blood`, `app/window.blood`, `app/session.blood`, `app/paint.blood`, `visual/native/visual.c`, `docs/look.md`

**Produces:**

```blood
// visual
/// The settings as `Gpu.draw` takes them. What is not in `given`, or does not fit, is at its default.
pub fn pack_params(v: Visual, given: [shader.Setting]) -> Vec<u8>
// app
pub fn Tune.set(mut t: Tune, id: str, name: str, value: str)
pub fn Tune.reset(mut t: Tune, id: str, name: Option<str>)      // none: all of them
pub fn Tune.of(t: Tune, id: str) -> Vec<shader.Setting>
```

The panel takes the place of the list while it is open, with the picture above it on the glass or in its own window. **T** and a new small key "Settings" open and close it; from full screen they go
back to where the picture was. Escape closes it. Without settings it says "Corona has nothing to set." Changes are seen with the next picture.

| Note in the shader | Control |
|---|---|
| `@range`, `@angle`, `@int`, `@seed` | the player's bar with its knob, and the value with its unit |
| `@bool` | a key with a lamp |
| `@enum` | one key for each choice, the lamp on the chosen one; more than fit go into a second line |
| `@color` | a patch of the colour, and bars for hue, strength and brightness |
| `@xy`, `@vec` | one bar for each number |
| `@monitor`, `@hidden` | nothing |

`label` is its name, `hint` the line under it, `@folder` a heading. Two clicks or Backspace set one back to its default. Below: "Reset all" and "Open folder".

- [ ] **Step 1: The owner sees the panel first,** as a picture at 880x600 and 560x360 with Corona's settings and with a visual that has one of each kind.
- [ ] **Step 2: Write the failing tests**

| Test | Asserts |
|---|---|
| `"every kind of setting has a control"` | a visual with one of each: the right control, name and value for screen readers; each works with Tab, arrows and Space |
| `"what is set arrives in the picture"` | a visual that gives its settings back as colours: set by control, read from the picture, for each kind |
| `"a value from before that does not fit is left out"` | a setting renamed, removed, turned from number to colour, its range made smaller: the others stay, that one is at its default or at the edge of its range, nothing is refused |
| `"settings are remembered for each visual"` | two visuals, written and read: the same; a session from stage 3 opens without a note; a read-only Earshine writes nothing |
| `"a new visual is never drawn with the old one's settings"` | 100 changes between two visuals that show their settings: no picture mixes them |
| `"forty settings can be reached"` | the panel scrolls, and Tab brings each into view, at 560x360 |

- [ ] **Step 3:** Run `blood test app -k "every kind"`. Expected: refused, `Tune` not defined.
- [ ] **Step 4:** Implement. In `visual.c` the new visual is taken over only in `es_vis_loaded`, never inside `es_vis_draw`: that was how settings could mix. The session file gets one row per value that differs from its default: visual, name, value.
- [ ] **Step 5:** Look at both sizes on all three systems. Commit `feat: a visual's settings on screen`

### Task 5: Scripts

**Files:** create `visual/script.blood`, `visual/script_tests.blood`; modify `visual/package.blood`, `visual/given.blood`, `visual/gpu.blood`, `visual/native/visual.c`, `visual/trial.blood`, `app/paint.blood`

**Produces:**

```blood
pub fn Script.load(text: str) -> Script fails { Error }
/// Asks the script for this picture's numbers. After a failure the script is over.
pub fn Script.picture(mut s: Script, m: Moment) -> Vec<f32> fails { Error }
/// What a script is told: the numbers of `sound`, and these.
pub struct Moment { pub sound: ears.Signals, pub time: f64, pub since: f64, pub calm: bool, pub settings: Vec<shader.Setting> }
```

`visual.lua` has one function that Earshine calls, `picture(now)`. What it keeps in its own variables is still there the next time.

- `now` has the names of the shader: `now.bass`, `now.kick`, `now.kick_count`, `now.beat`, and `now.time`, `now.since` (seconds since the last picture), `now.calm`, `now.settings.speed` (a number; a colour or a pair is a list of numbers).
- It gives back a list of up to 1,024 numbers. The shader reads them with `script(i)`, from 0; past the end, and for what is no number, it is 0. `script_size()` says how many came.
- **Limits:** 200,000 steps a picture, 2,000,000 at the start, 8 MB, 20,000 tables. `Vm.collect` after every picture. Random numbers begin with the same seed, so that a visual looks the same on every system.
- It runs on the window's thread. The sound does not wait for that thread.
- `print` goes to `earshine --report`.
- **The line of a mistake while it runs:** the trial runs the script for the first 60 pictures of a made-up song. If it fails, it is loaded again with `line_ = N` before each line where the text still compiles with it, runs the same pictures, and reads `line_` after the same failure. If that fails differently, the message comes without a line. The marked text is never used for showing.

- [ ] **Step 1: Write the failing tests**

| Test | Asserts |
|---|---|
| `"a script remembers"` | counts kicks over 10 pictures and gives the count to the shader, which shows it |
| `"what a script gets is what the shader gets"` | all names, the same numbers |
| `"a script has no way out"` | `os`, `io`, `require`, `load`, `dofile` and `debug` are nil |
| `"a script that never ends is ended"` | endless loops, doubling texts, tables without end, hard patterns, sorting: each ends as a failure, none takes longer than 10 ms, even unoptimised 100 |
| `"memory stays level"` | 200 parts for 10,000 pictures: the size after 1,000 and after 10,000 within 1 MB |
| `"a mistake names its line"` | a missing `end`, nil + 1 on line 9, a call of nothing inside a loop: the right line each |
| `"odd answers"` | nothing, a text, 5,000 numbers, 0/0, a list with holes: 0 or cut off, no failure |

- [ ] **Step 2:** Run `blood test visual -k "remembers"`. Expected: refused, `Script` not defined.
- [ ] **Step 3:** Implement. The numbers go into one more buffer (binding 9, 4 KB).
- [ ] **Step 4: Measure** in the finished program, on all three systems: 200 moving parts, and a script that uses up its steps every time. Expected: at most 1 ms and 4 ms a picture. Above that the steps are lowered, and the guide says the new number.
- [ ] **Step 5:** Commit `feat(visual): scripts`

### Task 6: Dropping one in

**Files:** modify `app/window.blood`, `app/scan.blood`, `app/shelf.blood`, `desk/desk.blood`, `docs/look.md`; test `app/shelf_tests.blood`, `app/window_tests.blood`

**Produces:** `Shelf.add(mut s: Shelf, path: str) -> str fails { Error }` (the new id), `desk.show_folder(path: str)` (Finder, Explorer, or what Linux has for folders)

- A folder with `visual.wgsl` directly in it, or a lone `.wgsl` file, dropped anywhere on the window, is copied into the person's folder: only `visual.wgsl` and `visual.lua`. It is shown at once and says "Ripples was added."
- When the name is taken, it becomes "ripples 2". Nothing is ever written over.
- Everything else in the same drop goes to the list as always. A music folder with a `.wgsl` file somewhere inside is a music folder.
- When it cannot be added, the glass says why: too large, not readable, the disk is full.

- [ ] **Step 1: Write the failing tests:** `"a dropped visual is copied and shown"`, `"only its two files are copied"`, `"the same name twice"`, `"music and a visual in one drop"`, `"a folder of music stays music"`, `"a full disk leaves nothing half"` (written beside it first, then renamed).
- [ ] **Step 2:** Run `blood test app -k "copied and shown"`. Expected: refused, no method `add` on `Shelf`.
- [ ] **Step 3:** Implement. **Step 4:** On each system drop a folder, a file, and both with a song, by hand on the Mac, with `fake_drop` elsewhere. "Open folder" opens the right one.
- [ ] **Step 5:** Commit `feat: drop a visual on the window to add it`

### Task 7: The worst visuals, while music plays

**Files:** create `tools/bad.sh`; modify `app/paint.blood`, `app/eyes.blood`, `app/shelf.blood`, `visual/native/visual.c`, `app/main.blood`; test `app/eyes_tests.blood`, `visual/gpu_tests.blood`

- **A mark on the disk.** Before a visual that is not ours goes to the graphics chip, its id and stamp are written to `visual.trying` in the session's folder. After 10 s of pictures, or a normal end, the mark is removed. If it is there at the start, that visual is not shown: "Earshine ended while Ripples was shown. Press X for another. Saving its file tries it again."
- **A picture that is more than 1 s late** stops the visual ("too much for this computer"). Nothing more is asked of the chip, and it is closed when that picture is back, not before. Quitting does not wait for it.
- **Stopped is not for good.** After "too much" it is tried once more after 30 s, because another program may have been the reason. After the second time a person has to ask.
- A lost graphics chip while someone else's visual was shown: that visual is not taken again by itself, ours is.

- [ ] **Step 1: Write the failing tests:** `"a visual that ended Earshine is not shown again by itself"`, `"saving its file gives it another chance"`, `"a late picture stops the visual and nothing waits"` (with a made-up chip that never answers: every turn of the loop under 5 ms, `close` under 50), `"tried once more, then not"`, `"after a lost chip ours comes, not theirs"`.
- [ ] **Step 2:** Run `blood test app -k "ended Earshine"`. Expected: fails, it is shown again.
- [ ] **Step 3:** Implement.
- [ ] **Step 4: The proof of this stage.** `tools/bad.sh` plays a song at volume 0 and shows every visual of `tools/bad/` for 6 s each, in one run, with a throwaway session: endless loops, trees of calls, giant arrays, deep nesting, numbers that are none, 64 KB of code, binary rubbish, flashing as fast as it can, one that gets heavy only after 3 s, and scripts that loop, hoard and fail. Then once more with `ES_NO_RULES=1`, so that the trial has to catch them. Expected on each system: **0 gaps in the sound**, a sentence for each, at most three big flashes a second, the keys answer within 100 ms, memory back to where it was within 5 MB.
- [ ] **Step 5: The one that really blocks the chip** (just under the rules, full size, no trial): after telling the owner, one computer at a time, for 10 s. Expected: the music plays on, whatever the picture does. What the screen does is written down.
- [ ] **Step 6:** Commit `feat: the worst visuals cannot disturb the music`

### Task 8: The guide, tested by someone who knows nothing else

**Files:** modify `docs/visuals.md`, `README` of the folder that Earshine makes (new, a few lines and where the guide is)

- [ ] **Step 1:** Write the guide from what is there: a first visual in ten lines that works when copied; the folder and where it is; live changes; all signals, settings and script names in tables; the limits with their numbers; every message and what to do; how to see the speed. Each example in it is a test: `"every example in the guide works"` takes them out of the file, loads and draws them.
- [ ] **Step 2:** A fresh agent gets only the guide and an empty folder, and this wish: a visual of its own with four settings and a script that remembers something from beat to beat. It may use `earshine --try-visual`, and read nothing else of this project.
- [ ] **Step 3:** Expected: it passes the trial, follows the sound in the shared tests of stage 3, uses the script for something that is seen, and the agent did not have to guess. Every place where it guessed wrong is a mistake of the guide: correct it, and try with another fresh agent. At most three rounds.
- [ ] **Step 4:** The owner looks at what came out. Commit `docs: how to write a visual`

### Task 9: Measure, review, look

**Files:** modify `docs/measurements.md`, `docs/build-plan.md`, `PRODUCT.md`

- [ ] **Step 1:** On each system: gaps in 60 s with a scripted visual on the glass and full screen while settings move and files change (0); memory at 1100x720, full screen and off (150, 250 and 100 MB); first sound within 1 s with a visual that needs a trial; processor share with the panel open; how long a trial takes.
- [ ] **Step 2:** One independent review of the whole stage, then one pass of fixes, as before.
- [ ] **Step 3:** The owner at the three computers' own screens: change a file, move sliders, drop a visual in.
- [ ] **Step 4:** Update PRODUCT.md: what was "proposed" for the plugin system and is now built. Commit `docs: record stage 4 measurements`, then write the stage 5 plan.

## Order

1 is first. 2 needs 1, 3 needs 2. 4 and 6 need 3. 5 needs 2 and 4 (a script reads settings). 7 needs 2 to 6, 8 needs 4 to 7, 9 is last.

## Decisions for the owner

| Decision | Needed before | Suggestion |
|---|---|---|
| Do scripts come in this stage? | Task 5 | Yes. The build plan made it depend on Lua's speed, and that is good |
| Every visual that is not ours is tried in a process of its own first, each time it is opened or saved | Task 2 | Yes. It costs 0.05 to 0.4 s, and it is the only thing that helps against mistakes in the graphics library itself |
| Settings take the place of the list while they are open | Task 4 | Yes, so the picture stays in view while you change it. You see it as a picture before it is built |
| A person's visual with the same name as ours takes its place | Task 3 | Yes. So Beam can be copied and changed, and deleting the copy brings ours back |
| Does Earshine ask before it shows a stranger's visual for the first time? | Task 3 | No. It cannot reach files or the network, and the flash guard is on |
| One to three fresh agents write a visual from the guide | Task 8 | Yes. The build plan asks for this test |
| Blocking the graphics chip on purpose for 10 s on each computer | Task 7 | Yes, when you say that it suits you. The screen may freeze or go black for a moment |

## Left out on purpose

- **A place to find and share visuals.** The brief leaves a marketplace out of the first version. A folder can be sent as it is.
- Archives (`.zip`), pictures, fonts and films in a visual, more than one shader or drawing step, 3D models.
- An editor for visuals inside Earshine. Any text editor does it, and the picture follows.
- Saved sets of settings, and settings that follow the music by themselves. A visual can do the second with its script.
- Lua's coroutines, which Blood's `lua` does not have yet.
- Four small things left from stage 3 that have nothing to do with this: a later moment shown for a blink after a long pause, a layer kept by a closed window on the Mac, the picture that stands still while resizing on a slow chip, the display that stays awake for a full screen on another desktop. Better in stage 6.
