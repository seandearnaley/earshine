#!/usr/bin/env python3
"""Makes Earshine's .exe what Windows expects of an app, which Blood's linker cannot:  python -I finish_exe.py EARSHINE.EXE VERSION [ICON.ico]

No black window behind it, the icon, and the version that Explorer shows. Run it on Windows, and before signing: any change breaks a signature.
"""
import ctypes
import pathlib
import struct
import sys
from ctypes import wintypes

ICON, GROUP_ICON, VERSION = 3, 14, 16
ENGLISH = 0x409


def window_program(path):
    """A console program gets a console. What it writes still arrives where somebody asked for it."""
    data = bytearray(path.read_bytes())
    at = struct.unpack_from("<I", data, 0x3C)[0]
    if data[at:at + 4] != b"PE\0\0":
        sys.exit(f"finish_exe: {path} is no Windows program")
    struct.pack_into("<H", data, at + 92, 2)
    path.write_bytes(data)


def icon_parts(path):
    """The pictures of an .ico, and the list of them as a program keeps it: with numbers in place of positions."""
    data = path.read_bytes()
    count = struct.unpack_from("<H", data, 4)[0]
    listed, pictures = [struct.pack("<HHH", 0, 1, count)], []
    for i in range(count):
        entry = data[6 + 16 * i:22 + 16 * i]
        size, start = struct.unpack_from("<II", entry, 8)
        pictures.append(data[start:start + size])
        listed.append(entry[:12] + struct.pack("<H", i + 1))
    return b"".join(listed), pictures


def block(key, value=b"", inner=(), text=False):
    """One piece of the version, as Windows nests them, each beginning at a multiple of 4."""
    def even(b):
        return b + b"\0" * (-len(b) % 4)
    head = even(struct.pack("<HHH", 0, len(value) // 2 if text else len(value), 1 if text else 0) + (key + "\0").encode("utf-16-le"))
    out = head + value
    for i in inner:
        out = even(out) + i
    return struct.pack("<H", len(out)) + out[2:]


def version_part(version):
    licence = (pathlib.Path(__file__).resolve().parent.parent / "LICENSE").read_text(encoding="utf-8")
    maker = next(l for l in licence.splitlines() if l.startswith("Copyright (c)"))
    a, b, c = map(int, version.split("."))
    high, low = a << 16 | b, c << 16
    fixed = struct.pack("<13I", 0xFEEF04BD, 0x10000, high, low, high, low, 0x3F, 0, 0x40004, 1, 0, 0, 0)
    said = {"CompanyName": "Earshine", "FileDescription": "Earshine", "FileVersion": version, "InternalName": "earshine",
            "LegalCopyright": f"{maker}, MIT License", "OriginalFilename": "earshine.exe", "ProductName": "Earshine", "ProductVersion": version}
    strings = [block(k, (v + "\0").encode("utf-16-le"), text=True) for k, v in said.items()]
    return block("VS_VERSION_INFO", fixed, [
        block("StringFileInfo", inner=[block("040904b0", inner=strings, text=True)], text=True),
        block("VarFileInfo", inner=[block("Translation", struct.pack("<HH", ENGLISH, 1200))], text=True)])


def put(path, parts):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.BeginUpdateResourceW.restype = wintypes.HANDLE
    kernel.UpdateResourceW.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, wintypes.WORD, ctypes.c_char_p, wintypes.DWORD]
    kernel.EndUpdateResourceW.argtypes = [wintypes.HANDLE, wintypes.BOOL]
    file = kernel.BeginUpdateResourceW(str(path), False)
    done = bool(file) and all(kernel.UpdateResourceW(file, kind, number, ENGLISH, data, len(data)) for kind, number, data in parts)
    if not done or not kernel.EndUpdateResourceW(file, False):
        raise ctypes.WinError(ctypes.get_last_error())


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    path = pathlib.Path(sys.argv[1]).resolve()
    window_program(path)
    parts = [(VERSION, 1, version_part(sys.argv[2]))]
    if len(sys.argv) == 4:
        listed, pictures = icon_parts(pathlib.Path(sys.argv[3]))
        parts += [(GROUP_ICON, 1, listed)] + [(ICON, i + 1, p) for i, p in enumerate(pictures)]
    put(path, parts)


main()
