# Making a release

Each package is built on its own system from a clean checkout, and looked into before anybody gets it. Everything lands in `release/out`, which is not in git.

| | Mac | Windows | Linux |
|---|---|---|---|
| Where | macOS with Xcode's tools, Apple silicon | Windows 10 or 11, Git Bash, Visual Studio's build tools, LLVM, Inno Setup 7 | the room of `release/Containerfile` (Ubuntu 24.04): `sh release/room.sh COMMAND` |
| Once | `sh tools/build_wgpu.sh` | the same | the same, and `sh release/ffmpeg.sh` |
| Test and build | `sh tools/check.sh` | the same | done by the next line |
| Pack | `sh release/mac.sh` | `sh release/windows.sh` | `sh release/linux.sh` |
| Gives | a disk image | an installer and a ZIP | an AppImage and a `.tar.gz` |

`release/look_inside.py` is part of packing. It stops when a file, its name or a link tells of a home folder, a computer, an email address or whoever builds it, when a picture
has notes in it, when a program needs a library that is neither in the package nor on every system, or a newer system or processor than we promise, or when it is of another version
than `app/package.blood`. First it looks into the folder, then at the packed files. `release/look_inside_tests.py` plants such things and runs before it.
It knows the builder from `git config` and the computer. In the Linux room it cannot, so run it on the finished folder once more outside.
Two things are public: the app's id (`release/id.txt`, for good, the same on the Mac and Linux) and whoever `LICENSE` names.

## On GitHub

`.github/workflows/build.yml` tests and packs Earshine on the three systems. `check.yml` runs it for every push to `main` and every pull request. `release.yml` makes the release:

1. `git tag v0.1.0 && git push origin v0.1.0`. The tag has to be the version in `app/package.blood`.
   It has to be on a commit without `[skip ci]` in its message, or GitHub starts nothing.
2. Everything is built new, without anything kept from earlier runs.
3. GitHub asks the owner whether the Mac app may be signed (environment "release"). After a yes `release/mac_sign.sh` signs it, sends it to Apple, and attaches Apple's answer.
   That job builds nothing and does not start what it signs, so no foreign code runs beside the keys.
4. A **draft** appears under Releases, with the packages, the two sources, `SHA256SUMS`, and GitHub's proof of where each package was built. Only a person publishes it. Its text is `release/notes.md`.
   To publish, open that draft with its pencil, then "Publish release". "Draft a new release" makes another one without any files, even for the same tag. That happened with 0.1.0.
5. Afterwards somebody downloads the files without being signed in, and compares them: `shasum -a 256 -c SHA256SUMS`.

Release, started by hand under Actions, only tries the building. Nothing is signed or drafted then.

GitHub's Windows computers have no graphics chip and no Vulkan. `ES_NO_CHIP` says so there, and the tests that look at a picture have nothing to do. On Linux Mesa draws without a chip, so they do run.
The sound is also tested on Windows Server 2022, since each version of Windows has its own decoders.
None of GitHub's computers has anybody who listens or looks: that stays with a person.

`release/get.sh` fetches Blood, Inno Setup, the two sources and Apple's certificates. Each is known by its SHA-256, and so is every action by its commit.

## Before each release

1. The version: `app/package.blood` and `VERSION` in `app/options.blood`. A test compares them.
2. The licences: when the graphics library, Blood or FFmpeg changed, `release/notices.py` (its first lines say how). `check` on each system says whether a part is missing.
3. The icon: after a change to a drawing in `art`, `python3 art/make_icons.py` on the Mac (needs `rsvg-convert`). Its files are in git, so packing needs nothing for it.
4. The web address, if it changes: `PAGE` in `app/about.blood`, `release/earshine.metainfo.xml`, `release/earshine.iss`, and the texts.
5. Two sources go beside the Linux download, as their licence (LGPL) wants: FFmpeg's, and that of libfuse 3.15.0 with its change, which is in the start of the AppImage
   (`github.com/AppImage/type2-runtime`, tag `20251108`, where its building is described too). `sh release/get.sh sources FOLDER` fetches them, and `release.yml` adds them.
6. A visual we no longer ship stays in `[InstallDelete]` of `release/earshine.iss`, or an update leaves it behind.

## What only the owner does

- **Mac, on GitHub.** Once, and again with each new certificate: five secrets in the environment "release". Keychain Access exports the certificate with its key as a `.p12` file, under a password made up for it.
  `gh secret set NAME --env release` asks for the value, or takes it from a file with `<FILE`:

  | Secret | |
  |---|---|
  | `MAC_CERTIFICATE` | the `.p12` file as text: `base64 -i FILE.p12 \| gh secret set MAC_CERTIFICATE --env release` |
  | `MAC_CERTIFICATE_PASSWORD` | the password made up for the file |
  | `APPLE_ID` | the address of the Apple developer account |
  | `APPLE_APP_PASSWORD` | an app-specific password from account.apple.com |
  | `APPLE_TEAM_ID` | the ten letters in brackets behind the name of the certificate |

  Delete the `.p12` file afterwards. The certificate on GitHub ends on 2028-01-31. What was signed before stays valid.
  The export has to be made on the Mac where the certificate was made, since its key is only there. Of two with the same name, take the one that ends later:
  `/usr/bin/openssl pkcs12 -in FILE.p12 -nokeys -clcerts | /usr/bin/openssl x509 -noout -enddate` shows which one is in the file.
- **Mac, by hand.** Once: Apple's login into the keychain with `xcrun notarytool store-credentials earshine`. Then each time:
  `ES_SIGN="Developer ID Application: …" sh release/mac.sh`, `xcrun notarytool submit --keychain-profile earshine --wait DMG`, `xcrun stapler staple DMG`.
  If two certificates have that name, `ES_SIGN` is the fingerprint from `security find-identity -v -p codesigning`.
  macOS asks for the key two or three times. Answer within a minute or two, or `codesign` stops because Apple's time no longer fits.
- **Windows.** `ES_SIGN` names a command that signs the file after it. `release/windows.sh` uses it for the program, the graphics library and the installer, in the order that keeps them valid.
  Without it Windows warns that the publisher is not known.
- **Passwords and keys** are typed by the owner, and are never in this repository, in a log or in a chat.
