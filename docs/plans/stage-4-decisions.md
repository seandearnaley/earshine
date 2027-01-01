# Stage 4: what was decided on the way

The plan is `stage-4-visuals-from-anyone.md`. Where it left something open, or turned out to be wrong, this was decided while building. Each line says what, why, and what it costs if it was wrong.

## Rules for the text

- the size of an array must be one number or the name of a const that is one (plan: other sizes were left alone) — else 10 * 100000 slips past the rule — cost: `array<f32, N * 2>` is refused with a sentence that says how to write it.
- structs may hold 4,096 numbers in all, @size counted — structs of structs double with each step and need no array — cost: none seen.
- too many else has a sentence of its own ("there are too many else in a row") — "split it with let" is no help there — none.
- signs count since the last comma, dots on one value count apart — a table of 300 negative numbers and a sum of 200 `uv.y` are harmless — none.
- rules and their tests were written in one go; the tests for the crash and the vague refusal were seen failing first, the others failed on real mistakes of the first try.

## The trial

- `try_out(folder, rules: bool)` prints a plain line ("fine", or why not), no JSON — one word or one sentence needs no format; exit code 0 counts only with the word "fine", so a crash that looks like 0 is no pass — none.
- `Trials` is the state only (ask, start, next); `try_them` is the task that runs the processes and is wired in task 3 with the shelf, its first user — none.
- the hostile visuals are written by `tools/bad.sh make`, not kept as files in tools/bad/ — several are one repeated pattern of 60 KB — cost: they need sh and awk (Git Bash on Windows).
- without a graphics chip the trial says fine — that is not the visual's fault, Earshine itself then says there is none.
- sentences start with "It" ("It needs too much memory."), since Eyes puts "Ripples cannot be shown." before them.

## The shelf

- the shelf runs on a task of its own, and its news carry the whole Place (and a new one's name) — the window would otherwise wait for a slow disk — none.
- X leads to the newest visual first, then on in alphabetical order — "Ripples is here. Press X." would otherwise not be true — none.
- a visual that is too much still gives the glass back (approved in stage 3); only one with a mistake keeps its place — and when its file changes it is tried again.
- sorting ignores upper and lower case; a byte order mark before the text is taken off (Notepad writes it); "not saved as UTF-8 text" has its own sentence.
- 1,000 folders in the test may take 500 ms instead of 20 — it is no longer the window that waits; Windows opens each file.

## The settings panel

- the drawing was sent to the owner (wide.png, small.png in the scratchpad's draw/); the panel itself is built after they have answered. What does not depend on its look (pack_params, Tune, the session file, es_vis_draw) is done first, and tasks 5 to 7 go before the panel — no time is lost — none.
- visual.value / value_text / Visual.values are what both the panel and the picture read — one meaning of a setting — none.
- a setting that fits no longer stays in the session file (the visual's file may be half written) — a few bytes are left over when a visual is deleted.
- a number without step(...) moves in hundredths of its range when the range is outside 0.2 to 20 — Blood's own 0.01 would be unusable for 0 to 400 — a visual whose author counted on 0.01 moves coarser; the author can write step(...)
- the panel moves the focus itself when the next control is out of view (Blood gives no Tab stop to what is clipped); entering begins at the first setting, from behind at the last — without it forty settings could not be reached by keyboard — cost if wrong: one key path to change
- --press got t (settings) and m (moves the first setting), and the report says "settings" — needed to measure and photograph the panel — two more letters in a test option
- the picture on the glass now gets a focus ring; it had none — cost if wrong: one style line
- the scrollbar's handle keeps 4 points from the upper and lower edge, in the list too — as drawn, and both bars share the code — the list's bar changed by 4 points
- the shade under text over a picture is one shadow now, not some 450 triangles — triangles left single pixels too light or too dark — it is a little rounder and ends 47 points from the text instead of 40
- a visual that could never be shown has its folder's name and Open folder in the panel — that is when one needs the file — cost if wrong: one line

## Scripts

- Script.picture(g: Given) instead of a Moment — calm softens the kick in Given; a script with the raw numbers could flash around it — none.
- @bool settings and now.calm are true/false in a script (0 is true in Lua) — none.
- the trial gives a script 100,000 steps a picture, later ones 200,000 — the engine's own cost of one picture swings by up to 36% after a clean-up (measured), so a script near the limit would stop by chance mid-song — a script that needs more than 100,000 is refused though it might have run.
- a line is left out when it is not sure (right after a function returned, functions on one line) — a wrong line costs more than none — some messages have no line.
- a list that holds itself ends the script (the engine refuses it); the plan's other odd answers give 0 — none.
- the memory test has 20 parts and 1,000 pictures in the suite; 200 parts and 10,000 pictures ran with --release within 600 KB on all three systems — a slow leak would be found only by that run.
- measured (script only, ms a picture, middle / 99 of 100): 200 parts moved Mac 0.67/2.4, Linux 1.2-1.4/2.6, Windows 0.5/2.2; dearest that passes its trial Linux 2.9/7.6, Windows 1.6/13; no gaps in the sound. Linux is 0.2-0.4 above the plan's 1 ms for 200 parts (processor at rest clock, 16.7 ms between pictures) — accepted; steps were halved for the trial anyway. OPEN: the Mac's numbers for the dearest script (its window was hidden), take them in task 9.

## Dropping a visual

- a dropped folder that holds a visual is also searched for music — an album folder with a visual keeps its songs — cost if wrong: a visual's folder with a sound file in it puts that in the list
- a name that only ours has counts as taken, so a drop never replaces ours (a person replaces ours by naming the folder in the visuals folder) — cost if wrong: "beam 2" instead of a replacement
- a visual that is already in the person's folder is just shown, not copied — cost if wrong: somebody who wanted a copy makes it by hand
- visuals are also added when given on the command line or by "Add folder" — same path as a drop — cost if wrong: a folder of music with visuals in it adds them too
- a visual without a name, or named "Shader", is called after its folder — cost if wrong: one really called Shader shows its folder's name
- the drop by hand on the Mac is left to the owner; on all three systems the same paths were given to the real program — cost if wrong: a fault between the system's drag and our list would show only then
- the button "Open folder" comes with task 4's panel; desk.show_folder was tried for real on all three — cost if wrong: none until the panel is there

## When it goes wrong

- our wgpu build gets a second patch (a lost chip ends nothing) — without it poll, submit, the mapped range and the release end the program — cost if wrong: one more patch to carry to new versions of wgpu.
- closing waits on a thread of its own, 10 s at most (1 s when the chip is lost); then the old device is left alone and a new one opens beside it — releasing a busy one ends the program — cost if wrong: its memory until Earshine is quit.
- the sentence after a crash names the folder's id, not the visual's name — reading the name would load the text that may have ended us — cost if wrong: a plainer name in one sentence.
- the mark also goes when another visual or none is shown, and at a normal end; it stays while the chip is still busy — cost if wrong: a visual that ends the computer later than that is shown once more.
- one turn of the window counts at most 0.25 s towards a late picture — a computer that slept must not blame the visual — cost if wrong: a stuck chip is noticed a little later.
- ES_NO_RULES, ES_NO_TRIAL and ES_SEEN are switches in the environment for tools/bad.sh only — the proof needs the worst case — cost if wrong: someone who sets them on purpose loses protection.
- memory is compared after the first and the second round, not with the time before — the first opening fills caches of the driver (Mac +28, Linux +12, Windows +30 MB) that stay; ten openings and six rounds do not add to them — cost if wrong: a one-time 10 to 30 MB goes unreported here (task 9 measures it).
- three pictures in a row that take more than three times as long as there is shrink the picture at once, not after 2.5 s — while they last the window waits for the same chip (148 ms on Windows) — cost if wrong: another program's hiccup of three pictures makes ours smaller for 10 s.
- "a frozen window is not heard" now waits for its sound to start before it freezes — it failed twice under load with a late start; the cause of the late start is not proven — cost if wrong: a real late start under load is not caught by this test.
- without the rules, trying tree7 on Windows makes turns of the window of up to 166 ms (limit 100) — accepted, the rules refuse it before any trial, and with them the longest is 46 to 92 ms — cost if wrong: one slow key press while such a visual is tried.

## The guide

- the README in the folder names the guide by its place in the project ("docs/visuals.md in Earshine's project"), because nothing is published yet — cost if wrong: a person without the project finds no guide; must become an address when Earshine is released (stage 6).
- scripts get `now.wide` and `now.high`, which the plan does not have — all three readers missed the window's shape, and without it nothing in a script can meet or bounce rightly — cost if wrong: two more names that must stay for good.

## Measuring

- the report's memory is read while the window is open (memory_mb), and again afterwards (memory_after_mb) — the old figure was 10 to 50 MB too low, also in stage 3's table, which now says so — the limits still hold; Windows without a visual is at 99 of 100 MB
- PRODUCT.md moves only the points the owner approved with the plan to Decided; the rest is marked as built but stays Proposed — cost if wrong: words

## The review

- the guard counts every point of the picture instead of a small copy — nothing can hide between points — cost if wrong: 1.1 to 1.5 ms more for each picture at 2200x1440, 0.7 ms on the Intel chip at 1100x720
- a visual may not call a function, type or constant of its own like one of WGSL's — one that does breaks Blood's helpers and ours with a message about a line nobody wrote — cost if wrong: an author has to rename a function
- the mark goes after ten minutes of pictures, and between ten seconds and ten minutes one bad end is forgiven — a power cut, or a computer shut down while Earshine plays, must blame nobody — cost if wrong: a visual that always ends Earshine later than ten minutes is shown again each time; two power cuts in a row blame an innocent one
- the ten seconds begin again when the picture gets more than half as large again, not when it only moves — the chip's work goes by the size — cost if wrong: a visual that fails only in another window of the same size has the milder mark
- while a new visual is made ready, the one before may still grow into full screen without a new mark — it lasts a moment — cost if wrong: a crash in that moment is not remembered
- how flashes show in the running program is not reported by tools/bad.sh play (plan, task 7 step 4); the tests count them in the same pictures on all three systems — cost if wrong: a fault between the finished picture and the screen would not be seen
- own screens, sound from the Windows PC itself, and blocking the chip (reviewer: not judged) — stays open on purpose, they wait for the owner — cost if wrong: a fault there shows later
- the review's findings on Linux and Windows (not judged) — all four fixes were tested there — none
- "Show folder" and the closing thread (only read by the reviewer) — both ran for real on all three in tasks 6 and 7 — none
- real screen readers (not judged) — names and roles are tested, nobody has listened yet — cost if wrong: a person who needs one finds the panel hard to use
- whether the flash limits are medically right (not judged) — three in a second, a tenth of white, is stricter than or equal to the common rule for web pages; no doctor has looked at it — cost if wrong: harm to a person, so it should be looked at before a release
- more than 500 folders of visuals (not judged) — the rest is not found and nobody says so — cost if wrong: a collector misses some
- the full test suite (not run by the reviewer) — run here after the last change, all 510 on each system — none
- Japanese letters in a real folder's name (not judged) — tried: shown on the Mac and Linux, passes its trial on Windows — none

## Small things left for later

- `--try-visual` does not say how many steps a visual takes of the 60,000.
- the picture in its own window gets no focus ring
- `fine` in the trial does not say how many steps or how long a picture took
- 200 settings cost 28 to 40% of a core while open, and the Mac draws 75 instead of 109 pictures a second; all lines are built for each picture, also those out of view
- a visual's folder name with a line break gets past the mark
- array(...) without <...> is not counted by the rules; the trial ends it after 5 s without a line number
- an internal error of the graphics driver reaches the person word for word
- the first live picture is drawn at full size; decide after the chip has been blocked on purpose (task 7 step 5)
