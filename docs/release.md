# Making a release

Each package is built on its own system from a clean checkout, and looked into before anybody gets it. Everything lands in `release/out`, which is not in git.

| | Mac | Windows | Linux |
|---|---|---|---|
| Where | macOS with Xcode's tools, Apple silicon | Windows 10 or 11, Git Bash, Visual Studio's build tools, LLVM, Inno Setup 7 | the room of `release/Containerfile` (Ubuntu 24.04) |
| Once | `sh tools/build_wgpu.sh` | the same | the same, and `sh release/ffmpeg.sh` |
| Test and build | `sh tools/check.sh` | the same | done by the next line |
| Pack | `sh release/mac.sh` | `sh release/windows.sh` | `sh release/linux.sh` |
| Gives | a disk image | an installer and a ZIP | an AppImage and a `.tar.gz` |

`release/look_inside.py FOLDER` is part of packing. It stops when a file names a home folder, a person, a computer or an email address, needs a library
that is neither in the package nor on every system, needs a newer system or processor than we promise, or is of another version than `app/package.blood`.

## Before each release

1. The version: `app/package.blood` and `VERSION` in `app/options.blood`. A test compares them.
2. The licences: when the graphics library, Blood or FFmpeg changed, `release/notices.py` (its first lines say how). `check` on each system says whether a part is missing.
3. The icon: after a change to a drawing in `art`, `python3 art/make_icons.py` on the Mac (needs `rsvg-convert`). Its files are in git, so packing needs nothing for it.
4. The web address, once there is one: `PAGE` in `app/about.blood`. Until then About shows none.
5. The source of FFmpeg goes beside the Linux download, as its licence wants: `release/out/src/ffmpeg-*.tar.xz`.

## What only the owner does

- **Mac.** Once: the app's id for good, and Apple's login into the keychain with `xcrun notarytool store-credentials earshine`. Then each time:
  `ES_ID=… ES_SIGN="Developer ID Application: …" sh release/mac.sh`, `xcrun notarytool submit --keychain-profile earshine --wait DMG`, `xcrun stapler staple DMG`.
- **Windows.** `ES_SIGN` names a command that signs the file after it. `release/windows.sh` uses it for the program, the graphics library and the installer, in the order that keeps them valid.
  Without it Windows warns that the publisher is not known.
- **Linux.** `ES_ID` is the same id as on the Mac. `release/earshine.metainfo.xml` still wants the web address once there is one (`<url type="homepage">`).
- **Passwords and keys** are typed by the owner, and are never in this repository, in a log or in a chat.
