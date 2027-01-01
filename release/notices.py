#!/usr/bin/env python3
"""Whose work is inside Earshine, for NOTICES.txt and the About panel.

On each system, with the Rust that built the graphics library:
    python3 -I release/notices.py collect mac|linux|windows PARTS.json
Then on one of them:
    python3 -I release/notices.py write --blood FOLDER --ffmpeg COPYING.LGPLv2.1 mac.json linux.json windows.json
And on each, whether NOTICES.txt still names every part of this system's library:
    python3 -I release/notices.py check mac|linux|windows

It fails on a licence that is not on its list, and on a part without its text.
"""
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
WGPU = ROOT / "visual/wgpu/src"
NOTICES = ROOT / "NOTICES.txt"
SYSTEMS = {  # as in tools/build_wgpu.sh
    "mac": ("aarch64-apple-darwin", "wgsl,metal"),
    "linux": ("x86_64-unknown-linux-gnu", "wgsl,vulkan,gles"),
    "windows": ("x86_64-pc-windows-msvc", "wgsl,vulkan"),
}
# Where a part leaves the choice, the first of these is taken. Nothing else may come in unseen.
GOOD = ["MIT", "Zlib", "BSD-2-Clause", "BSD-3-Clause", "ISC", "Apache-2.0", "Unicode-3.0", "CC0-1.0", "Unlicense"]
# How a licence's own text is known from others that lie beside it.
SIGNS = {
    "MIT": "Permission is hereby granted, free of charge",
    "Zlib": "This software is provided 'as-is'",
    "BSD-2-Clause": "Redistribution and use in source and binary forms",
    "BSD-3-Clause": "Redistribution and use in source and binary forms",
    "ISC": "Permission to use, copy, modify, and",
    "Apache-2.0": "TERMS AND CONDITIONS FOR USE, REPRODUCTION, AND DISTRIBUTION",
    "Unicode-3.0": "UNICODE LICENSE V3",
    "CC0-1.0": "CC0 1.0 Universal",
    "Unlicense": "This is free and unencumbered software",
}
# These come without a text. Their projects were looked at on 2027-01-01.
OBJC2 = "objc2 names no holder of the copyright. Its author is Mads Marquart."
SAID = {
    "objc2": ("MIT", OBJC2),
    "block2": ("MIT", OBJC2),
    "objc2-encode": ("MIT", OBJC2),
    "objc2-foundation": ("MIT", OBJC2),
    "profiling": ("MIT", "Copyright (c) 2020 Philip Degarmo and other contributors"),
    "hexf-parse": ("CC0-1.0", "Written by Kang Seonghoon, who gave it to the public: https://creativecommons.org/publicdomain/zero/1.0/"),
}


def stop(why):
    sys.exit(f"notices: {why}")


def read(path):
    return pathlib.Path(path).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n").strip("\n")


def choices(licence):
    """Every way to fulfil it: 'MIT OR Apache-2.0' is two, 'MIT AND ISC' is one of both."""
    words = re.findall(r"[()]|[^\s()/]+", licence.replace("/", " OR "))

    def either():
        found = both()
        while words and words[0] == "OR":
            words.pop(0)
            found += both()
        return found

    def both():
        found = one()
        while words and words[0] == "AND":
            words.pop(0)
            more = one()
            found = [a + b for a in found for b in more]
        return found

    def one():
        word = words.pop(0)
        if word != "(":
            return [[word]]
        found = either()
        if not words or words.pop(0) != ")":
            stop(f"'{licence}' is not understood")
        return found

    found = either()
    if words:
        stop(f"'{licence}' is not understood")
    return found


def chosen(licence, name):
    good = [c for c in choices(licence) if all(x in GOOD for x in c)]
    if not good:
        stop(f"{name} is under '{licence}', which is not on the list. Look at it first.")
    return min(good, key=lambda c: (len(c), sum(GOOD.index(x) for x in c)))


def parts(system):
    """The packages that end up in the library: not those that only build it."""
    target, features = SYSTEMS[system]
    out = subprocess.run(
        ["cargo", "metadata", "--offline", "--locked", "--format-version", "1", "--no-default-features",
         "--features", features, "--filter-platform", target],
        cwd=WGPU, capture_output=True, check=False)
    if out.returncode:
        stop(out.stderr.decode("utf-8", "replace"))
    meta = json.loads(out.stdout)
    links = {n["id"]: n for n in meta["resolve"]["nodes"]}
    package = {p["id"]: p for p in meta["packages"]}
    seen, left = set(), [meta["resolve"]["root"]]
    while left:
        i = left.pop()
        if i in seen:
            continue
        seen.add(i)
        left += [d["pkg"] for d in links[i]["deps"] if any(k["kind"] is None for k in d["dep_kinds"])]
    return sorted((package[i] for i in seen), key=lambda p: (p["name"], p["version"]))


def text_of(part, licence):
    folder = pathlib.Path(part["manifest_path"]).parent
    for f in sorted(folder.iterdir()):
        if f.is_file() and f.name.lower().startswith(("license", "licence", "copying", "unlicense")):
            text = read(f)
            if SIGNS[licence] in text:
                return text
    if part["name"] in SAID and SAID[part["name"]][0] == licence:
        return SAID[part["name"]][1]
    return None


def collect(system, out):
    found = []
    for p in parts(system):
        if not p["license"]:
            stop(f"{p['name']} names no licence")
        wanted = chosen(p["license"], p["name"])
        texts = {x: text_of(p, x) for x in wanted}
        if None in texts.values():
            # Another one it may be used under, whose text is there.
            ways = [c for c in choices(p["license"]) if all(x in GOOD and text_of(p, x) for x in c)]
            # The Apache licence is the same for everybody, and names nobody.
            if not ways and ["Apache-2.0"] in choices(p["license"]):
                texts = {"Apache-2.0": None}
            elif not ways:
                stop(f"{p['name']} {p['version']} ({p['license']}) comes without its text")
            else:
                texts = {x: text_of(p, x) for x in ways[0]}
        found.append({"name": p["name"], "version": p["version"], "texts": texts})
    pathlib.Path(out).write_text(json.dumps(found, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"{system}: {len(found)} parts")


LINE = "=" * 78


def write(args):
    given = {}
    while args and args[0].startswith("--"):
        given[args[0][2:]] = args[1]
        args = args[2:]
    if set(given) != {"blood", "ffmpeg"} or not args:
        stop("write needs --blood FOLDER --ffmpeg FILE and the parts of the systems")
    every = {}
    for a in args:
        for p in json.loads(read(a)):
            every[(p["name"], p["version"])] = p
    mit = read(ROOT / "LICENSE").split("\n\n", 2)[2]
    groups, apache = {}, ""
    for key, p in sorted(every.items()):
        for licence, text in p["texts"].items():
            if licence == "Apache-2.0":
                # Some add who wrote it after the end. That goes to the part, the long text comes once.
                if text and not apache:
                    apache = text
                text = ""
            elif licence == "MIT" and text in [t for l, t in SAID.values() if l == "MIT"]:
                text = f"{text}\n\n{mit}"
            groups.setdefault((licence, text), []).append(key)
    if not apache:
        stop("no part brings the text of the Apache licence")

    chapters = []

    def chapter(title, *texts):
        chapters.append((title, "\n\n".join(t for t in texts if t)))

    blood = pathlib.Path(given["blood"])
    chapter("Blood: the language, the window and the pictures", "https://blood-lang.org", read(blood / "LICENSE"))
    chapter("Parts of Blood by others", read(blood / "THIRD-PARTY-NOTICES.md"), read(blood / "UNICODE-LICENSE.txt"))
    chapter("FFmpeg: opens songs on Linux",
            "https://ffmpeg.org\n\nOnly the Linux package contains it, as libraries of their own in lib/earshine, unchanged.\n"
            "You may replace them with your own. Their source, and how they were built, lie beside each download of Earshine.",
            read(given["ffmpeg"]))
    chapter("The start of an AppImage", "https://github.com/AppImage/type2-runtime\n\nOnly Earshine's AppImage contains it, unchanged. The LGPL is the one above.",
            "libfuse is one of its parts, and its source lies beside each download of Earshine. How the start is built from it is at the address above.",
            read(ROOT / "release/appimage-LICENSE.txt"), read(ROOT / "release/appimage-parts.txt"))
    chapter("wgpu-native: draws the visuals", "https://github.com/gfx-rs/wgpu-native, with small changes of ours (tools/*.patch)", read(WGPU / "LICENSE.MIT"))
    chapter("The Rust standard library",
            "https://www.rust-lang.org\nCopyright The Rust Project Developers (https://thanks.rust-lang.org), under the Apache licence at the end.\n"
            "It contains addr2line, cfg-if, gimli, hashbrown, libc, miniz_oxide, object and rustc-demangle by their authors,\n"
            "under the same licence, and memchr, which was given to the public.")
    chapter("webgpu-headers", read(WGPU / "ffi/webgpu-headers/LICENSE"))
    chapter("Barlow: the letters", read(ROOT / "look/fonts/OFL-Barlow.txt"))
    chapter("Doto: the numbers on the glass", read(ROOT / "look/fonts/OFL-Doto.txt"))
    chapter("Microsoft Visual C++ runtime",
            "Only the Windows package contains it: vcruntime140.dll, unchanged.\n"
            "Copyright (c) Microsoft Corporation. All rights reserved. It may be passed on with programs made with Visual Studio.")
    for (licence, text), who in sorted(groups.items(), key=lambda g: g[1]):
        if licence == "Apache-2.0":
            continue
        names = ", ".join(f"{n} {v}" for n, v in who)
        chapter(f"{licence}: {names}", text)
    who = ", ".join(f"{n} {v}" for (l, _), w in sorted(groups.items()) if l == "Apache-2.0" for n, v in w)
    chapter(f"Apache-2.0: {who}", apache)

    out = ["Earshine is made with the work of many others. Thank you.",
           "These are their licences. Earshine's own is in LICENSE.", ""]
    for title, text in chapters:
        out += [LINE, title, LINE, "", "\n".join(l.rstrip() for l in text.split("\n")), ""]
    NOTICES.write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(f"{len(every)} parts, {len(chapters)} chapters, {NOTICES.stat().st_size} bytes")


def check(system):
    named = read(NOTICES)
    missing = [f"{p['name']} {p['version']}" for p in parts(system)
               if not re.search(rf"[ ,:]{re.escape(p['name'])} {re.escape(p['version'])}(,|\n)", named)]
    if missing:
        stop(f"NOTICES.txt does not name: {', '.join(missing)}")
    print(f"{system}: NOTICES.txt names every part")


if __name__ == "__main__":
    what, rest = (sys.argv[1] if len(sys.argv) > 1 else ""), sys.argv[2:]
    if what == "collect" and len(rest) == 2 and rest[0] in SYSTEMS:
        collect(*rest)
    elif what == "write":
        write(rest)
    elif what == "check" and len(rest) == 1 and rest[0] in SYSTEMS:
        check(rest[0])
    else:
        sys.exit(__doc__)
