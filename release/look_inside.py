#!/usr/bin/env python3
"""Looks into a finished package, before anybody gets it:  python3 -I release/look_inside.py FOLDER, or the packed FILES

It fails when a file tells where or by whom it was built, needs something the system may not have, needs a newer system
or processor than we promise, or is of another version than app/package.blood.
Of a packed file it only sees what is not pressed together: names, paths and addresses around it. So first the folder, then that.
The id in id.txt and whoever LICENSE names are public. Linux needs binutils (readelf, objdump), the Mac its own
tools, Windows llvm-objdump. look_inside_tests.py plants private things and sees whether they are found.
"""
import getpass
import os
import pathlib
import platform
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
GLIBC = (2, 39)  # Ubuntu 24.04
MACOS = (15, 0)
# What every system we support has of itself. Anything else has to be in the package.
LINUX = """libc.so.6 libm.so.6 libgcc_s.so.1 ld-linux-x86-64.so.2 ld-linux-aarch64.so.1 libpipewire-0.3.so.0 libxcb.so.1
libxcb-randr.so.0 libdbus-1.so.3 libwayland-client.so.0 libxkbcommon.so.0 libharfbuzz.so.0 libfontconfig.so.1 libfreetype.so.6""".split()
# Of Windows 10 and 11 in every edition. The N editions bring the Media Foundation ones with their Media Feature Pack.
WINDOWS = """advapi32 api-ms-win-core api-ms-win-crt avrt bcrypt bcryptprimitives combase comctl32 comdlg32 crypt32 d2d1 d3d11 d3d12
d3dcompiler_47 dbghelp dcomp dwmapi dwrite dxgi gdi32 imm32 iphlpapi kernel32 mf mfplat mfreadwrite mmdevapi msimg32 ntdll ole32 oleaut32
opengl32 powrprof propsys psapi rpcrt4 runtimeobject secur32 setupapi shcore shell32 shlwapi synchronization ucrtbase uiautomationcore
user32 userenv uxtheme version windowscodecs winmm ws2_32""".split()
# These ask the processor before they use its newer instructions.
ASKS_FIRST = ("libavcodec", "libavformat", "libavutil", "libswresample", "vcruntime140")

HOLDER = re.search(r"^Copyright \(c\) [\d-]+ (.+)$", (ROOT / "LICENSE").read_text(encoding="utf-8"), re.M)[1]  # public too
ID = (ROOT / "release/id.txt").read_text(encoding="utf-8").strip()  # the app's, for good
HOMES = re.compile(r"(?:/Users/|/home/|[A-Za-z]:[\\/]Users[\\/])(?!runner\b)\w[\w.-]*|/var/folders/\w+/\w+|/Volumes/\w[\w.-]*", re.I)
MAIL = re.compile(r"[A-Za-z0-9_.+-]{2,}@(?:[A-Za-z0-9-]{2,}\.)+(?!(?:png|svg|so|dll|dylib|framework)\b)[A-Za-z]{2,24}\b")
PUBLIC = ("ffmpeg-devel@ffmpeg.org",)  # where FFmpeg wants to hear of trouble
LICENCES = re.compile(r"(?:.*/)?(?:LICENSE|NOTICES\.txt|OFL-\w+\.txt|FFmpeg\.txt)")  # they name their authors
PNG, MORE = b"\x89PNG\r\n\x1a\n", (b"tEXt", b"zTXt", b"iTXt", b"eXIf", b"tIME")  # parts of a picture that tell of its making

wrong = []


def bad(file, why):
    wrong.append(f"{file}: {why}")


def tool(*command):
    return subprocess.run(command, capture_output=True, check=True, env={**os.environ, "LC_ALL": "C"}).stdout.decode("utf-8", "replace")


def git(what):
    try:
        return subprocess.run(["git", "config", what], capture_output=True, text=True, check=False, cwd=ROOT).stdout.strip()
    except OSError:
        return ""


def builder():
    """Who builds this, as the computer knows them, and the computer's name."""
    people = {getpass.getuser(), git("user.name"), git("user.email")}
    people = {p for p in people if len(p) > 3 and p.lower() not in ("root", "runner", "build")}
    computer = platform.node().split(".")[0]
    return sorted(people), computer if len(computer) > 3 and computer.lower() not in ("build", "buildkitsandbox") else ""


def readings(data):
    """The letters in it, once with one byte for each and twice with two, as Windows has them."""
    yield data.decode("utf-8", "replace")
    yield data.decode("utf-16-le", "replace")
    yield data[1:].decode("utf-16-le", "replace")


def has(word, text):
    for public in (ID, HOLDER):
        text = re.sub(r"(?<![^\W_])" + re.escape(public) + r"(?![^\W_])", "", text)
    return re.search(r"(?<![^\W_])" + re.escape(word) + r"(?![^\W_])", text, re.I)


def private(name, data, people, computer, packed=False):
    """What is private in one file. In a `packed` one chance makes short words."""
    licence, found = LICENCES.fullmatch(name), []
    for text in readings(data):
        found += [f"contains a home folder: {h}" for h in HOMES.findall(text)]
        if not licence and not packed:
            found += [f"contains an email address: {m}" for m in MAIL.findall(text) if m not in PUBLIC]
        for word in () if licence else people:
            if len(word) > (6 if packed else 3) and has(word, text):
                found.append("contains the builder's name or address")
        if computer and len(computer) > (6 if packed else 3) and has(computer, text):
            found.append("contains this computer's name")
    at = -1 if packed else data.find(PNG)
    while at >= 0:
        spot = at + 8
        while spot + 8 <= len(data) and (data[spot + 4:spot + 8] == b"IHDR" or spot > at + 8):
            size, kind = struct.unpack_from(">I4s", data, spot)
            # Apple's iconutil notes the size and the colours, in 68 bytes.
            if kind in MORE and (kind, size) != (b"eXIf", 68):
                found.append(f"has a picture with more than the picture in it ({kind.decode()})")
            if kind == b"IEND" or not kind.isalpha():
                break
            spot += size + 12
        at = data.find(PNG, at + 8)
    return list(dict.fromkeys(found))[:5]


def look_for_private(place, people, computer):
    """All that is private in a folder, or in one packed file."""
    out = []
    if place.is_file():
        out += [(place.name, why) for why in private(place.name, place.read_bytes(), people, computer, packed=True)]
        names = []
        if place.name.endswith(".tar.gz"):
            with tarfile.open(place) as inside:
                for m in inside:
                    names.append(m.name)
                    if m.uname not in ("", "root"):
                        out.append((m.name, f"belongs to {m.uname}"))
        elif place.suffix == ".zip":
            with zipfile.ZipFile(place) as inside:
                names = inside.namelist()
        return out + [(n, "is called like the builder or the computer") for n in names if any(has(w, n) for w in (*people, computer) if w)]
    for f in sorted(place.rglob("*")):
        name = f.relative_to(place).as_posix()
        if any(has(w, name) for w in (*people, computer) if w):
            out.append((name, "is called like the builder or the computer"))
        if f.is_symlink():
            if os.readlink(f).startswith(("/", "\\")) or ":" in os.readlink(f):
                out.append((name, f"leads out of the package, to {os.readlink(f)}"))
        elif f.is_file():
            out += [(name, why) for why in private(name, f.read_bytes(), people, computer)]
    return out


def elf(name, path, shipped):
    dynamic = tool("readelf", "-dW", path)
    for lib in re.findall(r"\(NEEDED\).*\[(.*)\]", dynamic):
        if lib not in LINUX and lib not in shipped:
            bad(name, f"needs {lib}, which is neither in the package nor on every system")
    for ways in re.findall(r"\((?:RUNPATH|RPATH)\).*\[(.*)\]", dynamic):
        for way in ways.split(":"):
            if not way.startswith("$ORIGIN"):
                bad(name, f"looks for libraries in '{way}'")
    newest = max((tuple(map(int, v.split("."))) for v in re.findall(r"GLIBC_([0-9]+(?:\.[0-9]+)+)", tool("readelf", "-VW", path))), default=(0,))
    if newest > GLIBC:
        bad(name, f"needs glibc {'.'.join(map(str, newest))}")
    if not name.split("/")[-1].startswith(ASKS_FIRST):
        old_processors(name, tool("objdump", "-d", "--no-show-raw-insn", path))


def old_processors(name, listing):
    hits = new_instructions(listing)
    if hits:
        most = sorted(hits.items(), key=lambda h: -h[1])[:3]
        bad(name, f"uses instructions of processors after 2013 in {len(hits)} places: " + ", ".join(f"{w or '?'} ({n})" for w, n in most))


def new_instructions(listing):
    """AVX and later, and how often in which function. One that is reached only after asking has that in its name."""
    where, hits = "", {}
    for line in listing.split("\n"):
        if line.endswith(">:"):
            where = line.split("<")[-1][:-2]
        elif "%ymm" in line or "%zmm" in line or " ymm" in line or " zmm" in line:
            hits[where] = hits.get(where, 0) + 1
    return {w: n for w, n in hits.items() if not re.search(r"avx|vaes|vpclmul|x86_64_v[34]|memcpy|memmove|memset", w, re.I)}


def macho(name, path):
    for lib in re.findall(r"^\s+(\S+) \(compat", tool("otool", "-L", path), re.M):
        if not lib.startswith(("/System/Library/Frameworks/", "/usr/lib/")):
            bad(name, f"needs {lib}")
    if re.search(r"cmd LC_RPATH", tool("otool", "-l", path)):
        bad(name, "looks for libraries in folders of its own")
    for version in re.findall(r"minos ([0-9.]+)", tool("otool", "-l", path)):
        if tuple(map(int, version.split("."))) > MACOS:
            bad(name, f"needs macOS {version}")


def pe(name, path, data, shipped):
    at = struct.unpack_from("<I", data, 0x3C)[0]
    sections, optional = struct.unpack_from("<H", data, at + 6)[0], struct.unpack_from("<H", data, at + 20)[0]
    table = at + 24 + optional
    kinds = [struct.unpack_from("<8sIIII", data, table + 40 * i) for i in range(sections)]

    def place(rva):
        for _, size, start, length, raw in kinds:
            if start <= rva < start + max(size, length):
                return raw + rva - start
        raise ValueError(rva)

    def libraries(entry, step, name_at):
        rva = struct.unpack_from("<I", data, at + 24 + 112 + 8 * entry)[0]
        spot = place(rva) if rva else 0
        while rva and struct.unpack_from("<I", data, spot + name_at)[0]:
            s = place(struct.unpack_from("<I", data, spot + name_at)[0])
            yield data[s:data.index(b"\0", s)].decode()
            spot += step

    for lib in [*libraries(1, 20, 12), *libraries(13, 32, 4)]:
        known = lib.lower().removesuffix(".dll")
        if lib.lower() not in [s.lower() for s in shipped] and known not in WINDOWS and not known.startswith(("api-ms-win-core", "api-ms-win-crt")):
            bad(name, f"needs {lib}, which is neither in the package nor on every Windows")
    if name.lower().endswith(".exe") and struct.unpack_from("<H", data, at + 92)[0] != 2:
        bad(name, "opens a black window behind it")
    if not name.split("/")[-1].startswith(ASKS_FIRST):
        reader = shutil.which("llvm-objdump") or r"C:\Program Files\LLVM\bin\llvm-objdump.exe"
        old_processors(name, tool(reader, "-d", "--no-show-raw-insn", path))


def complaint(program, folder, version):
    """What is wrong with the version it says. With ES_LOOK_ONLY nothing is started: the job that signs must not run what it did not build."""
    if os.environ.get("ES_LOOK_ONLY"):
        return None
    said = subprocess.run([program, "--version"], capture_output=True, check=False, cwd=folder, timeout=30).stdout.decode().strip()
    return None if said == f"Earshine {version}" else f"says '{said}' and not 'Earshine {version}'"


def main():
    places = [pathlib.Path(a).resolve() for a in sys.argv[1:]]
    if places and all(p.is_file() for p in places):
        for p in places:
            for name, why in look_for_private(p, *builder()):
                bad(name, why)
        done(len(places), sum(p.stat().st_size for p in places))
    if len(places) != 1 or not places[0].is_dir():
        sys.exit(__doc__)
    folder = places[0]
    for name, why in look_for_private(folder, *builder()):
        bad(name, why)
    files = sorted(f for f in folder.rglob("*") if f.is_file() and not f.is_symlink())
    shipped = [f.name for f in folder.rglob("*")]
    version = re.search(r'version: "(.*)"', (ROOT / "app/package.blood").read_text(encoding="utf-8"))[1]
    programs, size = [], 0
    for f in files:
        data, name = f.read_bytes(), f.relative_to(folder).as_posix()
        size += len(data)
        if data[:4] == b"\x7fELF":
            elf(name, f, shipped)
        elif data[:4] == b"\xcf\xfa\xed\xfe":
            macho(name, f)
        elif data[:2] == b"MZ":
            pe(name, f, data, shipped)
        if f.name.lower() in ("earshine", "earshine.exe") and not data.startswith(b"#!"):
            programs.append(f)
    for need in ("LICENSE", "NOTICES.txt", "earshine.png"):
        if need not in shipped:
            bad(need, "is missing")
    if len(programs) != 1:
        bad("earshine", f"is there {len(programs)} times")
    for p in programs:
        why = complaint(p, folder, version)
        if why:
            bad(p.name, why)
    for f in folder.rglob("Info.plist"):
        if f"<string>{version}</string>" not in f.read_text(encoding="utf-8"):
            bad("Info.plist", f"does not say {version}")
    done(len(files), size)


def done(files, size):
    for w in wrong:
        print(w)
    print(f"{files} files, {size / 1e6:.1f} MB: " + (f"{len(wrong)} things are wrong" if wrong else "all is well"))
    sys.exit(1 if wrong else 0)


if __name__ == "__main__":
    main()
