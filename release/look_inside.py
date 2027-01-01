#!/usr/bin/env python3
"""Looks into a finished package, before anybody gets it:  python3 -I release/look_inside.py FOLDER

It fails when a file tells where or by whom it was built, needs something the system may not have, needs a newer system
or processor than we promise, or is of another version than app/package.blood.
Linux needs binutils (readelf, objdump), the Mac its own tools. Windows files are read here.
"""
import getpass
import os
import pathlib
import platform
import re
import struct
import subprocess
import sys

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

HOMES = re.compile(rb"(?:/Users/|/home/|[A-Za-z]:[\\/]Users[\\/])(?!runner\b)[A-Za-z0-9_.-]+", re.I)
MAIL = re.compile(rb"[A-Za-z0-9_.+-]{2,}@[A-Za-z0-9-]{2,}\.(?:com|org|net|dev|io|de|edu|gov|zone|dk|me)\b")
PUBLIC = (b"ffmpeg-devel@ffmpeg.org",)  # where FFmpeg wants to hear of trouble
TEXTS = (".txt", ".md", ".html")  # licences name their authors

wrong = []


def bad(file, why):
    wrong.append(f"{file}: {why}")


def tool(*command):
    return subprocess.run(command, capture_output=True, check=True, env={**os.environ, "LC_ALL": "C"}).stdout.decode("utf-8", "replace")


def private(name, data, is_text):
    wide = data.replace(b"\0", b"")  # Windows writes two bytes for a letter
    for what, found in (("a home folder", HOMES), ("an email address", MAIL)):
        if is_text and found is MAIL:
            continue
        for hit in sorted((set(found.findall(data)) | set(found.findall(wide))) - set(PUBLIC))[:3]:
            bad(name, f"contains {what}: {hit.decode('utf-8', 'replace')}")
    for what, word in (("the builder's name", getpass.getuser()), ("this computer's name", platform.node().split(".")[0])):
        if len(word) > 3 and word.lower() not in ("root", "runner", "build") and not (is_text and what == "the builder's name"):
            if re.search(rb"(?<![A-Za-z0-9])" + re.escape(word.encode()) + rb"(?![A-Za-z0-9])", data, re.I):
                bad(name, f"contains {what}")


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
        new_instructions(name, tool("objdump", "-d", "--no-show-raw-insn", path))


def new_instructions(name, listing):
    """AVX and later. A function that is reached only after asking has that in its name."""
    where, hits = "", {}
    for line in listing.split("\n"):
        if line.endswith(">:"):
            where = line.split("<")[-1][:-2]
        elif "%ymm" in line or "%zmm" in line or " ymm" in line or " zmm" in line:
            hits[where] = hits.get(where, 0) + 1
    hits = {w: n for w, n in hits.items() if not re.search(r"avx|vaes|vpclmul|x86_64_v[34]|memcpy|memmove|memset", w, re.I)}
    if hits:
        most = sorted(hits.items(), key=lambda h: -h[1])[:3]
        bad(name, f"uses instructions of processors after 2013 in {len(hits)} places: " + ", ".join(f"{w or '?'} ({n})" for w, n in most))


def macho(name, path):
    for lib in re.findall(r"^\s+(\S+) \(compat", tool("otool", "-L", path), re.M):
        if not lib.startswith(("/System/Library/Frameworks/", "/usr/lib/")):
            bad(name, f"needs {lib}")
    if re.search(r"cmd LC_RPATH", tool("otool", "-l", path)):
        bad(name, "looks for libraries in folders of its own")
    for version in re.findall(r"minos ([0-9.]+)", tool("otool", "-l", path)):
        if tuple(map(int, version.split("."))) > MACOS:
            bad(name, f"needs macOS {version}")


def pe(name, data, shipped):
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


def main():
    if len(sys.argv) != 2 or not pathlib.Path(sys.argv[1]).is_dir():
        sys.exit(__doc__)
    folder = pathlib.Path(sys.argv[1]).resolve()
    files = sorted(f for f in folder.rglob("*") if f.is_file() and not f.is_symlink())
    shipped = [f.name for f in folder.rglob("*")]
    version = re.search(r'version: "(.*)"', (ROOT / "app/package.blood").read_text(encoding="utf-8"))[1]
    programs, size = [], 0
    for f in files:
        data, name = f.read_bytes(), f.relative_to(folder).as_posix()
        size += len(data)
        private(name, data, f.suffix.lower() in TEXTS)
        if data[:4] == b"\x7fELF":
            elf(name, f, shipped)
        elif data[:4] == b"\xcf\xfa\xed\xfe":
            macho(name, f)
        elif data[:2] == b"MZ":
            pe(name, data, shipped)
        if f.name.lower() in ("earshine", "earshine.exe") and not data.startswith(b"#!"):
            programs.append(f)
    for need in ("LICENSE", "NOTICES.txt", "earshine.png"):
        if need not in shipped:
            bad(need, "is missing")
    if len(programs) != 1:
        bad("earshine", f"is there {len(programs)} times")
    for p in programs:
        said = subprocess.run([p, "--version"], capture_output=True, check=False, cwd=folder, timeout=30).stdout.decode().strip()
        if said != f"Earshine {version}":
            bad(p.name, f"says '{said}' and not 'Earshine {version}'")
    for f in folder.rglob("Info.plist"):
        if f"<string>{version}</string>" not in f.read_text(encoding="utf-8"):
            bad("Info.plist", f"does not say {version}")
    for w in wrong:
        print(w)
    print(f"{len(files)} files, {size / 1e6:.1f} MB: " + (f"{len(wrong)} things are wrong" if wrong else "all is well"))
    sys.exit(1 if wrong else 0)


main()
