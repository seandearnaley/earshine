# Stage 6: Release. Implementation plan

> **For agentic workers:** use superpowers:subagent-driven-development or superpowers:executing-plans to work through
> this task by task. Tick the boxes as you go.

**Goal:** someone who has never heard of Blood downloads Earshine, opens it with a double click, and it plays their music.

**Architecture:** one script per system turns a checked commit into a package, the same by hand and on GitHub. The package holds everything the system may lack, and nothing
of the computer it was built on. GitHub only ever makes a draft. A person publishes it.

**Tech stack:** Blood 0.0.28, `codesign` and `notarytool`, Inno Setup, AppImage, a small FFmpeg of our own, GitHub Actions.

**Spec:** [PRODUCT.md](../../PRODUCT.md) (Platforms, windows and release), the [build plan](../build-plan.md) (stage 6).

## Global constraints

- Everything in the global constraints of [stage 1](stage-1-sound.md#global-constraints) to [5](stage-5-editor.md#global-constraints) still holds, and every limit is measured again in the package.
- **Nothing becomes public without the owner's word for that one thing:** the repository, a release, a page, a request to a store.
- Keys and passwords are typed by the owner only. They are never in the repository, in a log or in a chat.
- No account, no telemetry, no report sent home. Earshine opens no connection.
- A download is at most 25 MB (to be decided, see the end).
- Earshine never makes itself the standard player. It offers itself under "Open with".
- Installing needs no administrator. Removing leaves the person's songs, lists, edits and visuals alone, and says where they are.
- Tests of installing use clean systems or throwaway folders, never the owner's own data.

## Review focus

The five things most likely to bite someone that the brief does not mention. Each has a test in the task shown.

1. Double-clicking 200 songs, or one while Earshine is open, with spaces and Japanese letters in the names (task 3).
2. The system lacks something: no Vulkan, no PipeWire, Windows N without its media part, a processor without AVX2. A sentence, and not nothing (tasks 5, 7, 8).
3. A new version over an old one that is running, and an old one after a new one: the list and the edits survive (tasks 6 to 8).
4. A Mac app opened straight from the disk image or the Downloads folder, which macOS runs from a hidden read-only place (task 6).
5. Private things in what is published: folders with a person's name, an email address, computer names (tasks 5, 9 and 10).

## What was checked for this plan

Tried on 2027-01-01 with throwaway copies on the M1 Pro Mac, the Ubuntu 26.04 computer and the Windows 11 PC.

| Question | Answer |
|---|---|
| Does the Windows program behave like an app? | **No.** It is linked as a console program, so a black window would open behind it. Blood does not allow the linker's flag for that. Changing one number in the finished file works, and the program still writes to a console that is there. |
| Does it start on a fresh Windows? | **Not surely.** Both files need `VCRUNTIME140.dll`, which Windows itself does not bring. Blood does not allow linking it in. Put beside the program, it works, and Microsoft offers it for that. |
| Can it have an icon? | Yes. Written into the finished file as number 1, it is what Explorer shows, and what Blood looks for as the window's. |
| Does it run from a folder with only the shipped files, and only Windows itself in reach? | Yes, with Beam, 0 gaps, 130 MB. |
| Does the Linux program start on other systems? | **No.** Our graphics library is tied to Ubuntu 26.04 by five mathematical functions. On Ubuntu 24.04: "version GLIBC_2.43 not found". Everything has to be built on the oldest system we support. |
| Can we ship the FFmpeg of the system? | **No.** It brings dozens of other libraries along, and its own part is 32 MB. A small one is needed. |
| Does the Linux program find libraries in its own folder? | Yes, with `$ORIGIN` in its path, set by a wrapper around the compiler. |
| Which processors does it run on? | Blood builds for AVX2, which processors before 2013 and many cheap later ones lack: there it would crash at once. Built for `x86-64-v2` it took 61 and 65% of a core with Beam and the editor open, against 64 and 59%. **No cost that can be measured.** |
| Does the Mac app hold together as a bundle? | It is signed with the strict rules (hardened runtime) and starts as far as its first message. **Its window and sound in there were not tried,** the Mac was in use. |
| What does it say about us? | The Mac program and the Windows graphics library contain the home folder's name of whoever built them. All commits carry the owner's private email address. |
| How big is it? | Mac 4.5 MB (disk image). Windows 4.8 MB (ZIP). Linux about 5 MB and the small FFmpeg, not built yet. |
| May we ship what is inside? | The 80 Rust parts on the Mac are all under free licences like MIT and Apache. The fonts are under the OFL. All want their text along. FFmpeg (LGPL) also wants its source offered, and to stay replaceable. |

Read, not tried:

- **A Mac app needs Apple's check** (notarization). There is one "Developer ID Application" certificate on the owner's Mac, which that takes. Its name is what people will see.
- **Windows warns about new programs, signed or not,** until enough people have run them ([Microsoft](https://learn.microsoft.com/windows/apps/package-and-deploy/smartscreen-reputation)). Expensive "EV" certificates no longer change that.
- **Signing for Windows:** Microsoft's [Artifact Signing](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/code-signing-options) is about 10 dollars a month, for single persons only in the USA and Canada.
  The [SignPath Foundation](https://signpath.org/terms) signs free software for nothing, shows its own name as the publisher, and wants a public repository and decides itself.
- **Flathub** takes apps written with AI when that is said, but [its packaging files and the request itself must not be](https://docs.flathub.org/docs/for-app-authors/requirements). An agent cannot do that part.
- **GitHub** builds for nothing in public repositories. In private ones 2,000 minutes a month are free, and [a Mac minute counts as ten](https://docs.github.com/en/billing/concepts/product-billing/github-actions).
  Its Ubuntu 22.04 [ends in April 2027](https://github.com/actions/runner-images/issues/14254), so 24.04 is the oldest to build on.

**Not checked:** whether FFmpeg's AAC decoder needs a patent licence anywhere (the Mac and Windows use the system's own), and whether the name Earshine is free as a trademark.

## Files

```
LICENSE, NOTICES.txt       ours, and everybody else's
README.md                  what it is, pictures, how to get it, how to build it
art/                       the icon: one drawing, and the script that makes all sizes
release/mac.sh             program, app, signature, Apple's check, disk image
release/windows.sh         program, icon, installer, ZIP
release/linux.sh           runs in a container: graphics library, FFmpeg, program, AppImage
release/{Info.plist,earshine.iss,earshine.desktop,earshine.metainfo.xml}
release/look_inside.sh     what must not be in a package, and what must
app/about.blood            version, licences, where the files are
app/handover.blood         a second Earshine gives its files to the first
tools/build_wgpu.sh        changed: no home folder inside, no Microsoft library needed
desk/                      changed: files from the Finder, the window comes to the front
.github/workflows/{check,release}.yml
```

---

### Task 1: The small things from before

Known flaws are mended before strangers see them.

**Files:** `app/{editor,edits,window,list}.blood`, `sound/{save,wave}.blood`, and their tests

- [x] **Step 1:** For each of the eight flaws under "Known and left as they are" in [stage-5-decisions.md](stage-5-decisions.md), write a test that fails, then mend it. The sentences become
  "A WAV can only be saved as a copy." and "A file without an ending can only be saved as a copy."
- [ ] **Step 2:** Find out where the Windows PC uses its memory without a visual (102 MB with the editor open, 98 without). Measure again with the stage 4 way, three runs each. Expected: 100 or less. If it cannot be had, the owner decides, with the numbers
- [ ] **Step 3:** `tools/check.sh` on all three. Commit `fix: the editor's small flaws`

### Task 2: The icon and "About", as pictures first

- [x] **Step 1:** Draw three icons, each at 1024, 64, 32 and 16 pixels, in the Dock, the taskbar and a file list, light and dark. No music note, no lightning bolt, nothing of Winamp or Blood
- [x] **Step 2:** Draw "About Earshine" in the place of the list: the version, "Made with Blood", the licences to scroll through, where lists and visuals are kept, and the address of the page. It opens with F1 and with a small key beside the track count
- [x] **Step 3:** Send both to the owner. **Their panel and icon files wait for the answer**
- [x] **Step 4:** `art/make_icons.py` makes `.icns`, `.ico` (16 to 256) and PNGs from the one drawing; small sizes are drawn by themselves, not shrunk. Commit `feat: the icon`

### Task 3: Opened by double click

Today a Mac app would open and ignore the song, since the Finder tells it by message and not on the command line. On Windows and Linux a second, read-only Earshine would open for every song.

**Files:** create `app/handover.blood`, `app/handover_tests.blood`; modify `app/main.blood`, `desk/desk.blood`, `desk/native/{mac.m,win.c,linux.c}`

**Produces:**

```blood
/// Leaves files for the Earshine that has this folder. False when none took them within a second.
pub fn hand_over(folder: str, paths: [str]) -> bool needs { std.sys.Fs, std.tasks.Tasks }
/// Files that others left, oldest first. Each is given once.
pub fn handed(folder: str) -> Vec<str> needs { std.sys.Fs }

// in desk
/// Files the system asks to open. Empty on Windows and Linux, which use the command line.
pub fn opened() -> Vec<str> needs { Desk }
/// The window comes to the front.
pub fn to_front() needs { Desk }
```

- A second start writes its paths into the session folder under a name of its own, finished by renaming, and ends once they are taken. Without files it only brings the first window to the front.
- If nobody takes them within a second, it opens read-only, as it does today.
- Opened files play at once and come to the end of the list. Explorer starts one Earshine per song: what arrives within 300 ms of each other is one group, and its first song plays.

- [x] **Step 1:** Try the Mac's message in a throwaway bundle: does `application:openURLs:`, added to Blood's own delegate, arrive, also at a cold start? If not, tell the owner before going on
- [x] **Step 2: Write the failing tests:** `"files are handed to the first Earshine"`, `"200 at once come in one group, in order"`, `"names with spaces, quotes and Japanese letters arrive"`, `"nobody there: it opens by itself"`, `"half written files are not read"`, `"another folder is another Earshine"`
- [x] **Step 3:** Build it until they pass on all three. Commit `feat: open songs from the Finder, Explorer and Files`

### Task 4: Whose work is inside

**Files:** create `LICENSE`, `NOTICES.txt`, `release/notices.py`, `app/about.blood`, `app/about_tests.blood`; modify `app/options.blood`

- [x] **Step 1:** `release/notices.py` collects the licence texts: Rust parts of each system (from `cargo metadata`), wgpu-native, Blood and its packages, FFmpeg, webgpu headers, both fonts, Microsoft's runtime. It fails on a licence that is not on its list, and on a missing text
- [x] **Step 2: Write the failing tests:** `"--version says the version of the package"`, `"every licence can be read in About"`, `"About is closed with Escape, and a screen reader reads it"`
- [x] **Step 3:** Build About as drawn. Commit `feat: About, and the licences of what we use`

### Task 5: One build for everybody

**Files:** modify `tools/build_wgpu.sh`, `tools/check.sh`, `app/options.blood`; create `release/look_inside.sh`, `release/ffmpeg.sh`

- Processors: `BLOOD_CPU=x86-64-v2` on Linux and Windows, Blood's `apple-m1` on the Mac.
- No names: Rust's `--remap-path-prefix`, Clang's `-ffile-prefix-map`, and stripped programs.
- FFmpeg: a pinned version checked by its SHA-256, LGPL only, shared, `--disable-everything` and then what Earshine opens: MP3, AAC and ALAC in MP4, raw AAC, FLAC, WAV.
- On an older processor the program says "Earshine needs a processor from 2009 or later", if anything of ours can run before the first such instruction. Otherwise the README says it.

- [x] **Step 1:** Write `look_inside.sh`. It fails when a shipped file contains a home folder, the builder's user or computer name, or an email address that is not in a licence; when a library is needed that is neither in the package nor on that system's short list; when the glibc needed is above 2.39; when `ymm` registers are used outside code that asks first; when the version differs from `app/package.blood`. Expected on today's programs: **fails on each system**
- [x] **Step 2:** Make it pass. Run `tools/check.sh` with the release settings on all three. Expected: all tests pass
- [ ] **Step 3:** With the small FFmpeg, all of `sound/testdata` and the owner's songs read the same as with the system's (the songs on the Mac only, in a container without network). Commit `build: the same program for every computer`

### Task 6: The Mac app

**Files:** create `release/mac.sh`, `release/Info.plist`

- `Earshine.app` for macOS 15 and later on Apple silicon, in a disk image with a link to Applications. Bundle id as the owner decides. MP3, M4A, FLAC and WAV with the rank "Alternate".
- Signed with the hardened runtime and **no exceptions from it**. If something needs one, it is written down why.

- [ ] **Step 1:** Without signing for real: run the bundle, play with Beam, pop the visual out, drop a visual (its trial starts Earshine again from inside the bundle), media keys, save and replace a song. Expected: as the bare program, 0 gaps
- [x] **Step 2:** The owner puts Apple's login into the keychain once: `xcrun notarytool store-credentials earshine`. Then sign, send to Apple, staple, and `spctl -a -vv` says "Notarized Developer ID"
- [ ] **Step 3:** On a Mac where Earshine never was (the Mac mini, in a fresh folder, asked first): download with a browser, open from Downloads and from the disk image, without network too. Expected: one question by macOS, then music. Replace it with a newer one and then with the older one: list and edits are still there, or the sentence about a newer Earshine from stage 5 appears
- [x] **Step 4:** Commit `build: the Mac app`

### Task 7: The Windows installer

**Files:** create `release/windows.sh`, `release/finish_exe.py`, `release/earshine.iss`

- An installer by Inno Setup for this person only, without an administrator, with an entry in the Start menu. Also a ZIP that runs from any folder.
- `finish_exe.py` makes it a window program and puts in the icon and the version. Then it is signed, **in that order**: changing it later breaks the signature.
- The Microsoft library lies beside the program.

- [ ] **Step 1: Write the checks, and see them fail on today's program:** no console window on a double click, output still arrives in a console and a pipe, the icon is there in all sizes, `signtool verify` passes
- [ ] **Step 2:** Installing over a running older one asks to close it and keeps list and edits. So does an older one over a newer. Removing leaves them and says where. "Open with" offers Earshine, and the standard player stays what it was
- [ ] **Step 3:** In Windows Sandbox on the PC, if the owner allows turning it on, otherwise on another PC without developer tools: install, play all four kinds, Beam or a clear sentence. On Windows N: "Windows lacks its Media Feature Pack. Add it in Settings, under Optional features."
- [x] **Step 4:** Commit `build: the Windows installer`

### Task 8: The Linux package

**Files:** create `release/linux.sh`, `release/Containerfile`, `release/earshine.desktop`, `release/earshine.metainfo.xml`

- One AppImage for x86-64, built in Ubuntu 24.04. So it runs on that, Debian 13, Fedora 40 and everything newer. The same as a `.tar.gz`.
- Inside: graphics library, FFmpeg, fonts, visuals. Not inside: what belongs to the system (glibc, PipeWire, Wayland, X11, D-Bus, fontconfig, FreeType, HarfBuzz).
- When one of those is missing, the start says which, in a window where there is one and in the terminal. Without Vulkan everything works except the visuals, which say why.
- It must start without `libfuse2`, which Ubuntu 24.04 does not install.
- ARM: built the same way and marked "untested", until someone with such a computer has tried it.

- [x] **Step 1:** Build it in the container. `look_inside.sh` passes
- [ ] **Step 2:** In containers of Ubuntu 24.04, Debian 13 and the current Fedora, on a hidden screen: starts, opens all four kinds, draws its window. Once more each without Vulkan, without PipeWire and without `libfuse2`: a sentence, no crash. A newer and an older one take turns on the same folder. Then on the Ubuntu computer's own desktop: icon in the dock, sound, Beam, dialogs, wastebasket
- [x] **Step 3:** Commit `build: the Linux package`

### Task 9: GitHub builds it

**Files:** create `.github/workflows/check.yml`, `.github/workflows/release.yml`

- `check.yml` runs `tools/check.sh` on Linux and Windows for every push. On the Mac it runs by hand and for releases, as long as the repository is private. Its computers have neither graphics chip nor sound: the log names which tests skipped themselves, and a test that is not on that list may not skip.
- `release.yml` starts with a version tag and ends with a **draft**: packages, `SHA256SUMS`, and GitHub's proof of where they were built. Actions are pinned to commits. Keys are only within reach of a job the owner has approved.

- [x] **Step 1:** Before the first push anywhere: the email address in the history becomes GitHub's private one, if the owner wants that. All commit numbers change, so a copy of the old repository stays on the Mac, and the numbers in notes and documents are renewed
- [x] **Step 2** (public at once, as the owner decided)**:** The owner says yes to a private repository and its name. Push `main`, and start the Mac's check by hand. Expected: `check.yml` green on all three
- [x] **Step 3** (with `v0.1.0`)**:** Tag `v0.9.0`. Expected: a draft with all packages, and each does what the one built by hand did in tasks 6 to 8. Done on 2027-01-01: signed on GitHub, accepted by Apple. The disk image, the ZIP, the AppImage and the archive start and say their version. Not tried with these files: the installer, the window, the sound
- [x] **Step 4:** Commit `ci: check every push, and draft releases`

### Task 10: Fit to be seen

**Files:** create `README.md`, `CONTRIBUTING.md`, `SECURITY.md`; modify `docs/`

- [x] **Step 1:** Read every file, picture and commit message as a stranger would: names, addresses, computers, songs. The list goes to the owner
- [ ] **Step 2:** The README: one sentence, a moving picture of Beam with music we may use, how to get it, what it does, the keys, how to write a visual, how it was made by agents in Blood, how to build it. What is missing is said too (no screen reader on Linux, ARM untested)
- [ ] **Step 3:** The owner reads it on GitHub, still private. Commit `docs: a README worth showing`

### Task 11: Measure, review, publish

- [ ] **Step 1:** From the packages, on each system: download size (25 MB), first sound (1 s), memory (100, 150, 250 MB), 0 gaps in 60 s, and again with Beam in full screen
- [ ] **Step 2:** One independent review of the whole stage, then one pass of fixes, as before (tasks 1 to 8: done on 2027-01-01, what was decided is in `stage-6-decisions.md`)
- [ ] **Step 3:** The owner at each computer's own screen and speakers, which is still open from stages 3 to 5: does Beam meet the beat, how smoothly the editor scrolls, ten cuts, a fade, a normalized M4A, a saved file in another player, a dropped visual
- [ ] **Step 4:** Version 1.0.0, a draft. **The owner makes the repository public and publishes the release, or says to do each of the two**
- [ ] **Step 5:** Download it as a stranger on all three and play a song. Commit `docs: record stage 6 measurements`

## Order

The pictures (task 2) go out first. 1, 3, 4 and 5 need no account and no answer except the pictures. 6, 7 and 8 need 2 to 5 and do not need each other. 9 needs 6 to 8, and 10 needs 9. 11 is last.

## Decisions for the owner

| Decision | Needed before | Suggestion |
|---|---|---|
| Licence | Task 4 | MIT, the same as Blood, as PRODUCT.md suggests |
| Your email address in the history | Task 9 | Replace it with GitHub's private address. After publishing it cannot be taken back |
| The certificate on your Mac | Task 6 | Use it, if its name is the one people should see as the maker |
| Signing for Windows | Task 7 | Microsoft's Artifact Signing, about 10 dollars a month, if you live in the USA or Canada: your own name, and no waiting for others. Otherwise ask SignPath. You open the account |
| Songs opened while Earshine runs | Task 3 | They go to the open window, and no second one appears. This changes your decision of 2026-12-31 for the normal case: read-only stays for when the first one does not answer |
| A private repository first, public with 1.0 | Task 9 | Yes. Mistakes stay among us, and the free minutes are enough if the Mac is only built for releases and by hand |
| Updates | Task 4 | Earshine does not look for them. About shows the version and the page. It keeps the promise to work offline and open no connection |
| Downloads for building: FFmpeg's source, the AppImage tool, Inno Setup, system parts for the Linux container | Tasks 5 to 8 | Yes. I name source and size of each before fetching it |
| Limit for the download | Task 11 | 25 MB. About 5 to 10 is expected |

You also choose the icon and see "About" as pictures before they are built. Two checks are yours or a professional's: whether the name Earshine is free, and whether FFmpeg's AAC decoder is a worry where you live.

## Left out on purpose

- Flathub, since its packaging must be written by a person. The files in task 8 make that an evening's work for someone who wants to.
- Microsoft Store, Mac App Store, Homebrew, winget, `.deb` and `.rpm`. All can follow once people ask. The Mac App Store would also lock away the folder for visuals.
- A website. The README does that job at first, and a page can show the same later.
- Macs with Intel chips, Windows on ARM: Blood only cross-compiles for them, and we could not try them.
- Translations. All sentences are in English today.
