# Earshine

Earshine is a desktop audio player with an over-the-top, audio-reactive visualizer and a simple audio editor built in. It brings back what people loved about Winamp (light, fun, playlist-driven, great visuals) and rebuilds it to a modern, professional standard.

The name plays on *earthshine*: light that comes from sound.

## How to use this document

This is the source of truth for **what** Earshine is and **why**. It is for any agent or person working on it: code, design, testing, writing or marketing. It does not describe architecture or how to write Blood.

- **Decided** items came from the owner. Don't change or reinterpret them without asking.
- **Proposed** items are suggestions that fill gaps in the brief. Follow them for now, but the owner may overrule them.
- **Open** items have no answer yet. If your work depends on one, ask. Don't settle it silently in code, design or copy.

If this document conflicts with a direct instruction from the owner, follow the owner and update this document.

## Why it exists (Decided)

1. **To be a player the owner wants to use.** Apps are now cheap enough to build that an unusual combination can exist simply because someone wants it.
2. **To show what Blood and AI agents can do in 2027.** Earshine is written in [Blood](https://blood-lang.org/), a new language designed with agents in mind, and is built largely by agents. The finished app is the evidence.
3. **To revive the music visualizer.** People used to run them all the time, and that has been lost.
4. **To fill a gap in audio editing.** There is room for an editor much simpler than Audacity that does the few things people need most.

The concept is a little gimmicky. The execution must not be.

## Priorities (Decided)

1. **Player**
2. **Visualizer**
3. **Editor**

They are not meant to be equal parts.

**Proposed:** when time, screen space or performance is contested, the higher item wins. A visualizer must never make playback stutter, and editing tools must never clutter the player.

## What it does

### 1. Player

**Decided**
- Plays audio, with familiar Winamp-style playback and playlist features.
- Feels lightweight.
- Feels overdriven, powerful and fun to use.
- Uses Blood's own UI library, pushed well beyond its default look.
- Opens MP3, AAC/M4A, FLAC and WAV in the first version.

**Proposed**
- Playback: play, pause, stop, previous, next, seek, volume, shuffle and repeat.
- Playlist: add files and folders, reorder, remove, save and reload.
- Works fully offline with local files.

### 2. Visualizer

**Decided**
- Absolutely over the top, and visibly driven by the audio.
- Has a plugin system, so new visuals can be added. The first version of that system can be basic.
- A visual is a shader file, with an optional script for scenes that change over time or remember things. Visuals are not compiled Blood code.
- Draws on modern audio research, not only a volume level or a spectrum.
- In the first version, sound is split live with light signal processing: beats, frequency bands, and drums versus melody. No machine-learning model.
- Anyone's visual works by dropping its folder on the window. Nothing is asked first, because it cannot reach files, the network or other apps, and the guard against flashing stays on.
- A visual that is not ours is tried in a process of its own before it is shown, each time it is opened or saved.
- A person's visual with the same name as one of ours takes its place. Deleting it brings ours back.
- A visual's settings take the place of the playlist while they are open, so the picture stays in view.

**Proposed**, and built so in stages 3 and 4
- Every visual plugin reads from one shared set of audio signals, such as waveform, spectrum, beats and separated parts. Plugins don't each analyze the audio themselves.
- A faulty plugin must not stop playback.
- Scripts are sandboxed: no access to files, the network or other apps.
- A visual's settings appear as sliders and other controls automatically.
- The same visual looks the same on every platform.

[docs/visuals.md](docs/visuals.md) says how to write a visual.

**Proposed**
- Ship with a small set of excellent visuals, not a large set of average ones.

### 3. Editor

**Decided**
- Deliberately basic. The operations are:
  - select part of the audio
  - trim
  - copy and paste
  - delete the selection
  - normalize
  - fade in and fade out
- It saves as WAV or FLAC. An MP3 or M4A can only be saved as a new file, since saving those formats again would lose quality.
- The original is never overwritten unless the user chooses to replace it. It asks once, and the old file goes to the wastebasket. Where there is none, nothing is replaced.
- Edits that were not saved are kept, without a question when Earshine closes. The list plays the original.

**Proposed**, and built so in stage 5
- Undo and redo for every edit.

## Platforms, windows and release

**Decided**
- The first version runs on macOS, Linux and Windows. No platform is an afterthought.
- One main window holds the player, playlist, visualizer and editor. The visualizer can pop out into its own window or go full screen.
- "Lightweight" gets real limits, set after measuring an early build. Set on 2026-12-31: first sound within 1 second of launch, at most 100 MB of memory while playing without a visual, 150 MB with one at a window of 1100x720, and 250 MB in full screen.
- Free and open source.

**Proposed**
- A feature isn't finished until it works on all three platforms.
- Supported systems follow what Blood supports. As of version 0.0.28 that is macOS 15 or later on Apple Silicon, Linux on x86-64 and arm64, and Windows 10 and 11 on x86-64 (experimental).

## Look, feel and quality

**Decided**
- Everything is polished, down to the smallest detail. Nothing feels cheap.
- Fun and professional at the same time.
- Recognizable to someone who loved Winamp, but a new product and not a clone.
- The owner prefers not to lean on Blood or Winamp in the branding, because Blood-themed names are everywhere right now. A subtle nod is fine if it earns its place.

**Proposed: a feature is finished when**
- it works with real music files, not only test tones
- playback stays free of clicks, gaps and stutter while it is in use
- its empty, loading and error states are designed, not left at defaults
- motion is smooth, and visuals stay in time with what is heard
- it can be used from the keyboard
- someone has looked at it and listened to it running, in addition to automated tests passing

## What it is not

**Decided**
- Not a full audio workstation or an Audacity replacement.
- Not a Winamp clone or skin.
- Not a throwaway tech demo.

**Proposed: out of scope for the first version**
- multitrack editing, recording, and effects beyond the editor list above
- streaming services, accounts and cloud sync
- machine-learning stem separation
- mobile and web versions
- a plugin marketplace

## Open questions

| Question | Why it matters | Suggested default |
|---|---|---|
| Which open-source license? | Decides which libraries can be used and how others can reuse the code | MIT, the same as Blood |
| What is the limit for the download size? | It cannot be measured yet | 25 MB, as in the build plan. Decide in stage 6 |
| Do true stems (vocals, drums, bass) come later? | They likely need a machine-learning model | Revisit after the first version, as an optional download |

## Vocabulary

Use these words consistently in code, UI and docs.

| Term | Meaning |
|---|---|
| **Earshine** | The product. One word, capital E. |
| **Player / Visualizer / Editor** | The three parts, in priority order. |
| **Track** | One audio item in a playlist. |
| **Playlist** | An ordered list of tracks. |
| **Visual** | One visualizer plugin, as the user sees it. |
| **Stem** | One separated part of a track, such as vocals or drums. |
| **Selection** | The range of audio an edit applies to. |
