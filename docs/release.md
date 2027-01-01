# Making a release

Each package is built on its own system from a clean checkout, and looked into before anybody gets it. Everything lands in `release/out`, which is not in git.

| | Mac | Windows | Linux |
|---|---|---|---|
| Where | macOS with Xcode's tools, Apple silicon | Windows 10 or 11, Git Bash, Visual Studio's build tools, LLVM, Inno Setup 7 | the room of `release/Containerfile` (Ubuntu 24.04) |
| Once | `sh tools/build_wgpu.sh` | the same | the same, and `sh release/ffmpeg.sh` |
| Test and build | `sh tools/check.sh` | the same | done by the next line |
| Pack | `sh release/mac.sh` | `sh release/windows.sh` | `sh release/linux.sh` |
| Gives | a disk image | an installer and a ZIP | an AppImage and a `.tar.gz` |

`release/look_inside.py` is part of packing. It stops when a file, its name or a link tells of a home folder, a computer, an email address or whoever builds it, when a picture
has notes in it, when a program needs a library that is neither in the package nor on every system, or a newer system or processor than we promise, or when it is of another version
than `app/package.blood`. First it looks into the folder, then at the packed files. `release/look_inside_tests.py` plants such things and runs before it.
It knows the builder from `git config` and the computer. In the Linux room it cannot, so run it on the finished folder once more outside.
Two things are public: the app's id (`release/id.txt`, for good, the same on the Mac and Linux) and whoever `LICENSE` names.

## Before each release

1. The version: `app/package.blood` and `VERSION` in `app/options.blood`. A test compares them.
2. The licences: when the graphics library, Blood or FFmpeg changed, `release/notices.py` (its first lines say how). `check` on each system says whether a part is missing.
3. The icon: after a change to a drawing in `art`, `python3 art/make_icons.py` on the Mac (needs `rsvg-convert`). Its files are in git, so packing needs nothing for it.
4. The web address, once there is one: `PAGE` in `app/about.blood`. Until then About shows none.
5. Two sources go beside the Linux download, as their licence (LGPL) wants: FFmpeg's from `release/out/src/ffmpeg-*.tar.xz`, and that of libfuse 3.15.0, which is in the start of the
   AppImage, with `patches/libfuse/mount.c.diff` from the same place (`github.com/AppImage/type2-runtime`, tag `20251108`, where its building is described too).
6. A visual we no longer ship stays in `[InstallDelete]` of `release/earshine.iss`, or an update leaves it behind.

## What only the owner does

- **Mac.** Once: Apple's login into the keychain with `xcrun notarytool store-credentials earshine`. Then each time:
  `ES_SIGN="Developer ID Application: …" sh release/mac.sh`, `xcrun notarytool submit --keychain-profile earshine --wait DMG`, `xcrun stapler staple DMG`.
  macOS asks for the key two or three times. Answer within a minute or two, or `codesign` stops because Apple's time no longer fits. The certificate of today ends on 2027-02-01: what was signed
  before stays valid, and the next version needs a new one.
- **Windows.** `ES_SIGN` names a command that signs the file after it. `release/windows.sh` uses it for the program, the graphics library and the installer, in the order that keeps them valid.
  Without it Windows warns that the publisher is not known.
- **Linux.** `release/earshine.metainfo.xml` still wants the web address once there is one (`<url type="homepage">`).
- **Passwords and keys** are typed by the owner, and are never in this repository, in a log or in a chat.
