# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib
import io
import struct
import unittest
import zipfile
import package_sdl3_x86 as pack

def pe(machine=0x014c, magic=0x010b, flags=0x2000):
    data = bytearray(512)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3c, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<H", data, 0x84, machine)
    struct.pack_into("<H", data, 0x96, flags)
    struct.pack_into("<H", data, 0x98, magic)
    return bytes(data)

def archive(entries):
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w") as z:
        for name, value in entries:
            z.writestr(name, value)
    return data.getvalue()

def extract(data):
    return pack.extract_verified_runtime(data, hashlib.sha256(data).hexdigest())

class PackageTests(unittest.TestCase):
    def test_exact_x86_dll(self):
        image = pe()
        self.assertEqual(extract(archive([("SDL3.dll", image)])), image)

    def test_reject_wrong_digest(self):
        with self.assertRaises(ValueError):
            pack.extract_verified_runtime(archive([("SDL3.dll", pe())]))

    def test_reject_invalid_images(self):
        for image in (b"MZ", pe(0x8664, 0x20b), pe(magic=0x20b), pe(flags=0)):
            with self.subTest(image=image[:2]):
                with self.assertRaises(ValueError):
                    extract(archive([("SDL3.dll", image)]))

    def test_reject_missing_duplicate_or_unsafe_paths(self):
        for entries in ([("other.dll", pe())],
                        [("SDL3.dll", pe()), ("other/SDL3.dll", pe())],
                        [("../SDL3.dll", pe())],
                        [("SDL3.dll", pe()), ("a\\bad.txt", b"bad")]):
            with self.subTest(entries=[name for name, _ in entries]):
                with self.assertRaises(ValueError):
                    extract(archive(entries))

if __name__ == "__main__":
    unittest.main()
