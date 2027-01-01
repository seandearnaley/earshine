# Earshine

A music player with a visualizer that really listens, and a small editor for the few cuts people need most. For macOS, Windows and Linux.

![Earshine playing a song, with the visual Corona behind the title and the playlist below](docs/pictures/player.png)

*The songs in the pictures are made up.*

## What it does

- **Plays** MP3, AAC/M4A, FLAC and WAV, without gaps between the tracks of an album. Drop files or folders on the window, and close it whenever you like: the list and the place in the song are kept.
- **Draws to the music.** It hears bass, drums, melody and the beat, and aims each picture at the moment the sound reaches you. Behind the title, in a window of its own or in full screen.
- **Takes your own visuals.** One is a text file in a folder. Drop it on the window, change a number, save, and the picture follows while the music plays. [How to write one](docs/visuals.md)
- **Edits**: trim, copy, paste, delete, normalize, fade in and out, with undo. It saves as WAV or FLAC, and never replaces the original unless you say so.
- **Keeps to itself.** No account, no adverts, and nothing is sent anywhere. It does not even look for updates.

| Beam, drawn to the music | The editor |
|---|---|
| ![The visual Beam, two glowing green lines on an oscilloscope](docs/pictures/beam.png) | ![The editor, showing a whole song's waveform](docs/pictures/editor.png) |

It is light: a download of 5 to 7 MB, sound within a second of starting, and less than 100 MB of memory without a visual. [All measurements](docs/measurements.md)

## Get it

Packages are on the [releases page](https://github.com/seandearnaley/earshine/releases). If it is still empty, the first release is being prepared, and you can [build it yourself](#build-it).

| System | File | Good to know |
|---|---|---|
| macOS 15 or later, Apple silicon | `…-mac-arm64.dmg` | Drag Earshine to Applications. |
| Windows 10 (1809) or 11, 64-bit | `…-windows-x64-setup.exe`, or the `.zip` | Not signed yet, so Windows warns that it does not know the publisher. Installs for you only, without an administrator. |
| Linux, x86-64: Ubuntu 24.04, Debian 13, Fedora 40 or newer | `…-linux-x86_64.AppImage`, or the `.tar.gz` | Make the AppImage executable, then start it. It needs PipeWire, and Vulkan for the visuals. |

Every release has `SHA256SUMS`. That a file was built here, from this source, can be checked with the [GitHub CLI](https://cli.github.com):

```sh
gh attestation verify FILE --repo seandearnaley/earshine
```

## The most useful keys

| Key | |
|---|---|
| Space, N, P | play or pause, next, previous |
| Left, Right | 5 seconds back or on |
| F, W, X | full screen, a window of its own, the next visual |
| T | the visual's settings |
| E | the editor |
| F1 | About, with the folders for lists and visuals |

[All keys](docs/look.md#keys)

## What is missing

- This is version 0.1. It was tried on few computers, and not yet on one that never had Earshine before.
- On Linux, screen readers cannot read it: the language's window library does not support them there yet. On macOS and Windows every control has its name.
- There are no packages for Macs with Intel chips, or for Windows and Linux on ARM.
- It plays files on your computer only. No streaming, and no library.

## How it was made

Earshine was written from 30 December 2026 on, largely by AI agents, with a person deciding what it is, how it looks and what is good enough. It is also a test of
[Blood](https://blood-lang.org/), a young language designed with agents in mind. The papers are all here:

- [PRODUCT.md](PRODUCT.md): what it is and why
- [docs/build-plan.md](docs/build-plan.md) and [docs/plans](docs/plans): how it was built, stage by stage, and what was decided on the way
- [docs/look.md](docs/look.md): how it looks and behaves
- [docs/measurements.md](docs/measurements.md): what was measured, and what could not be

## Build it

You need Blood 0.0.28, [Rust](https://rustup.rs), Clang and Git. On Windows also Visual Studio's build tools, and Git Bash for the commands.

```sh
git clone https://github.com/seandearnaley/earshine
cd earshine
sh release/get.sh blood "$HOME/earshine-blood"   # 130 to 150 MB
export PATH="$HOME/earshine-blood:$HOME/earshine-blood/bin:$PATH"
sh tools/build_wgpu.sh                           # the graphics library, once, about 2 minutes
sh tools/check.sh                                # tests and builds: app/earshine
```

On Linux the packages are built in a container, and that is the easiest way there: `sh release/room.sh sh release/linux.sh`. [docs/release.md](docs/release.md) has the rest.

Want to change something? [CONTRIBUTING.md](CONTRIBUTING.md) is short.

## Licence

[MIT](LICENSE). Earshine contains the work of others, under their own licences: [NOTICES.txt](NOTICES.txt).
