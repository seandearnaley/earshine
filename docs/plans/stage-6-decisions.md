# Stage 6: what was decided on the way

The plan is `stage-6-release.md`. Where it left something open, or turned out to be wrong, this was decided while building. Each line says what, why, and what it costs if it was wrong.

## Songs opened while Earshine runs

- A task beside the window takes them, not the window's own loop: a cold window can need longer than the others wait. None.
- That task begins before all else and ends first. Songs it took while the window was closing are kept in the list, and do not play. Tried with ten starts around the moment of closing, five times: all eleven songs are in the list. Cost: such a song plays only when it is chosen.
- A start waits two seconds for the other one (the plan: one). Then it opens a window of its own that only reads. Cost: a second more when the other one hangs.
- With a list from a newer Earshine the window only reads, but it still takes songs. Otherwise each song would open one more window. None.
- A file from a computer with another clock (a shared folder) is left for the start that wrote it. What a cut-off start left is removed after ten seconds. None.
- On the Mac a second copy of the app waits up to 0.7 s for the Finder to name its songs, before it gives them to the first. Cost: that wait when it was opened without a song.
- Runs with test options (`--report`, `--seconds` and others) still open a window that only reads beside another one. None for people.
- A song that is in the list already is added again. As the plan says; finding it would surprise whoever wants it twice. Cost: one comparison.

## Packages

- The build room uses Clang 20, not Ubuntu's 18: Blood's window needs it. Cost: 30 MB more in the room.
- `look_inside.py` is Python, not a shell script: it reads Windows files itself and does the same everywhere. Cost: Python on the computer that builds.
- The app's id is `io.github.seandearnaley.earshine` (the owner, 2027-01-01). Unsigned Mac packages for trying are `test.earshine`, since macOS keeps what a person allowed under id and signature. None.
- `LICENSE` names Sean Dearnaley (the owner, the same day). The Windows file's details and Linux' software centres take the name from there. Cost: one line.
- Names of people are allowed in licence files and nowhere else. `/root/` and `/home/runner/` are nobody's. Cost: one line.
- A packed file is only searched for what can be read without unpacking it. What is in it was looked at before packing. None.
- The Linux start script stays beside Earshine, to say when Vulkan is missing. A click would otherwise do nothing. Cost: one small process.
- It tells of an old processor by SSE4.2, not by a year: some AMD processors were sold without it until 2012. None.
- No "Open with" on folders under Linux: some desktops would then open every folder with Earshine. Cost: folders are dragged in.
- The menu entry of the `.tar.gz` needs `earshine` in the path, as with most such archives. Who wants it without work takes the AppImage. Cost: a line of help.
- On Linux a file whose name is no valid text shows "File not found". Blood's names are text. Cost: such a file has to be renamed.

## Windows

- Windows' media part is loaded when a song needs it. Windows N does not have it, and Earshine could not even open there. Cost: two lines.
- Up to 100 songs chosen in Explorer open at once (Windows' own limit for players). For more, the folder is dragged in. None.
- An update removes only visuals of ours by name, and no folder. Cost: a visual we stop shipping has to stay in that list.
- Removing Earshine while it is open asks to close it. Closing it from outside could cut off a song that is being saved. Cost: one more click.
- What an option prints appears in the console it was typed in. The prompt does not wait for it, as with every window program. Cost: the prompt may stand in front of it.

## Icon and About

- The icon fills its place on Windows and Linux and has air around it on the Mac, as the Mac's own do. Cost: one number.
- No web address in About until there is one. Cost: one constant.
- "?" also works with an empty list. None.
- Every licence is there in full, below the overview that was drawn. A person should not need a file for it. None.
- The licences are read when About is first opened. Cost: 1 to 2 ms, once.
- In the small window About opens with F1 only, and the Mac's menu has no "About" of its own. As drawn. Cost: one menu line.

## Going public (2027-01-01)

Decided by the owner:

- The repository is public from the start, and not private first as planned. So GitHub's Macs cost nothing, and the Mac is tested with every push too.
- All commits carry GitHub's private address instead of the owner's. Their numbers changed with it. The old history stays on the owner's Mac.
- The working papers are public too: PRODUCT.md, the plans, the decisions and the measurements.
- The Mac app is signed on GitHub, each time only after the owner's yes.
- 0.1.0 is the first public release (2027-01-01), before 1.0.0. What the owner still wants to hear and see on each computer stays open in the plan, task 11.

Decided while building it, each with what it costs if it is wrong:

- The job with the keys builds nothing. It gets the finished program from the job before. Cost: a few more lines.
- A release takes nothing from earlier runs. Cost: some minutes each time.
- On GitHub's Windows computers the tests that look at a picture have nothing to do, since there is no Vulkan. A foreign graphics library beside the release's build seemed the greater risk. Cost: a visual that breaks only on
  Windows is seen first on a real computer.
- Only GitHub's own actions are used, each known by its commit. Cost: new versions come by hand.
- Blood stays at 0.0.28, which everything was measured with. 0.0.30 is out. Cost: its corrections come later.
- The first run found that M4A files began wrongly on other versions of Windows (`docs/measurements.md`). It is repaired instead of left out of the tests, and the sound is tested on an older Windows from now on. Cost: one more minute.
