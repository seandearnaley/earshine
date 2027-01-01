#!/usr/bin/env python3
"""Plants private things in a package and sees whether look_inside.py finds them:  python3 -I release/look_inside_tests.py"""
import importlib.util
import os
import pathlib
import struct
import tempfile
import unittest
import zlib

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("look_inside", HERE / "look_inside.py")
look_inside = importlib.util.module_from_spec(spec)
spec.loader.exec_module(look_inside)

PEOPLE = ("marta", "Marta Example", "marta.example@mail.example.ch")
COMPUTER = "martas-desk"


def png(*more):
    def part(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return b"\x89PNG\r\n\x1a\n" + b"".join(part(k, d) for k, d in ((b"IHDR", bytes(13)), *more, (b"IEND", b"")))


class Private(unittest.TestCase):
    def found(self, name="earshine.exe", data=b"", link=None):
        with tempfile.TemporaryDirectory() as box:
            folder = pathlib.Path(box).resolve() / "package"
            file = folder / name
            file.parent.mkdir(parents=True)
            if link:
                os.symlink(link, file)
            else:
                file.write_bytes(b"\x01\x02" + data + b"\x00\x03")
            return look_inside.look_for_private(folder, PEOPLE, COMPUTER)

    def test_home_folders(self):
        for path in ("/Users/someone/x", "/home/someone/x", "C:\\Users\\someone\\x", "c:/users/someone", "/Users/Özlem/x", "C:\\Users\\山田\\x",
                     "/private/var/folders/ab/cdef0123/T/x", "/var/folders/ab/cdef0123/T/x", "/Volumes/Someones Disk/x"):
            for letters in ("utf-8", "utf-16-le"):
                self.assertTrue(self.found(data=path.encode(letters)), (path, letters))

    def test_who_built_it(self):
        for word in (*PEOPLE, COMPUTER, COMPUTER.upper()):
            for letters in ("utf-8", "utf-16-le"):
                self.assertTrue(self.found(data=f" {word} ".encode(letters)), (word, letters))

    def test_addresses(self):
        for address in ("who@site.com", "who@site.co.uk", "who@site.ch", "first.last@my.email", "who@shop.photography"):
            self.assertTrue(self.found(data=address.encode()), address)

    def test_only_licences_may_name_people(self):
        for name in ("LICENSE", "NOTICES.txt", "fonts/OFL-Barlow.txt", "share/doc/earshine/FFmpeg.txt"):
            self.assertFalse(self.found(name, b"Copyright Marta Example <who@site.com>"), name)
            self.assertTrue(self.found(name, b"built in /Users/someone/x"), name)
        for name in ("readme.txt", "notes.md", "visuals/beam/NOTICES.txt.bak"):
            self.assertTrue(self.found(name, b"Marta Example"), name)
            self.assertTrue(self.found(name, b"who@site.com"), name)

    def test_names_of_files_and_links(self):
        self.assertTrue(self.found("marta/x.bin"))
        self.assertTrue(self.found("martas-desk.log"))
        self.assertTrue(self.found("x", link="/Users/someone/x"))
        self.assertTrue(self.found("x", link="/opt/elsewhere"))
        self.assertFalse(self.found("x", link="y/z"))

    def test_what_was_made_public(self):
        """The app's id may hold the builder's login, and the licence holder is named in LICENSE. Nothing else of the two."""
        old = look_inside.ID, look_inside.HOLDER
        try:
            look_inside.ID = "io.github.marta.earshine"
            for letters in ("utf-8", "utf-16-le"):
                self.assertFalse(self.found(data="<id>io.github.marta.earshine</id>".encode(letters)), letters)
                self.assertTrue(self.found(data="io.github.marta.earshine by marta".encode(letters)), letters)
                self.assertTrue(self.found(data="io.github.marta.other".encode(letters)), letters)
            look_inside.HOLDER = "Marta Example"
            for letters in ("utf-8", "utf-16-le"):
                self.assertFalse(self.found(data="Copyright Marta Example, MIT".encode(letters)), letters)
                self.assertTrue(self.found(data="Copyright Marta Example, from marta".encode(letters)), letters)
            self.assertFalse(self.found("share/metainfo/io.github.marta.earshine.metainfo.xml"))
            self.assertTrue(self.found("io.github.marta.earshine/marta.log"))
        finally:
            look_inside.ID, look_inside.HOLDER = old

    def test_nothing_is_started_beside_the_keys(self):
        """The signing job only looks: a program that was built elsewhere must not run where the certificate is."""
        if os.name == "nt":
            return
        with tempfile.TemporaryDirectory() as box:
            program, trace = pathlib.Path(box, "earshine"), pathlib.Path(box, "ran")
            program.write_text(f"#!/bin/sh\ntouch '{trace}'\necho Earshine 1.2.3\n")
            program.chmod(0o755)
            os.environ["ES_LOOK_ONLY"] = "1"
            try:
                self.assertIsNone(look_inside.complaint(program, pathlib.Path(box), "1.2.3"))
                self.assertFalse(trace.exists())
            finally:
                del os.environ["ES_LOOK_ONLY"]
            self.assertIsNone(look_inside.complaint(program, pathlib.Path(box), "1.2.3"))
            self.assertTrue(trace.exists())
            self.assertIn("1.2.4", look_inside.complaint(program, pathlib.Path(box), "1.2.4"))

    def test_words_in_pictures(self):
        with tempfile.TemporaryDirectory() as box:
            for kind in (b"tEXt", b"zTXt", b"iTXt", b"eXIf", b"tIME"):
                pathlib.Path(box, "a.png").write_bytes(png((kind, b"x")))
                self.assertTrue(look_inside.look_for_private(pathlib.Path(box), PEOPLE, COMPUTER), kind)
            pathlib.Path(box, "a.png").write_bytes(png((b"bKGD", b"x")))
            self.assertFalse(look_inside.look_for_private(pathlib.Path(box), PEOPLE, COMPUTER))

    def test_what_is_nobodys(self):
        for text in (b"/usr/lib/x", b"ffmpeg-devel@ffmpeg.org", b"/Users/", b"smarta", b"icon@2x.png", b"$ORIGIN/../lib", b"_malloc@GLIBC_2.2.5", b"/home/runner/work/x"):
            self.assertFalse(self.found(data=text), text)

    def test_a_finished_package(self):
        with tempfile.TemporaryDirectory() as box:
            file = pathlib.Path(box, "Earshine.dmg")
            file.write_bytes(bytes(300) + "C:\\Users\\someone".encode("utf-16-le"))
            self.assertTrue(look_inside.look_for_private(file, PEOPLE, COMPUTER))


class Processor(unittest.TestCase):
    def test_new_instructions(self):
        new = "0000 <draw>:\n  10: vmovups (%rax), %ymm0\n"
        self.assertTrue(look_inside.new_instructions(new))
        self.assertFalse(look_inside.new_instructions("0000 <draw>:\n  10: movups (%rax), %xmm0\n"))
        self.assertFalse(look_inside.new_instructions(new.replace("draw", "sum_avx2")))  # it asks first


if __name__ == "__main__":
    unittest.main()
