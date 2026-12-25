#!/usr/bin/env python3
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import factory_image  # noqa: E402
from flash_slot import slot0  # noqa: E402

BOARD_DTS = (pathlib.Path(__file__).resolve().parent.parent
             / "firmware/boards/lilygo/t_beam_supreme/t_beam_supreme_procpu.dts")
SLOT_START, SLOT_BYTES = 0x20000, 0x300000
BOOTLOADER = b"\xe9\x04\x02\x3f" + bytes(47980)


def compiled(devicetree):
    return re.sub(r"DT_SIZE_K\((\d+)\)", lambda size: hex(int(size[1]) * 1024), devicetree.read_text())


def confirmed(image_ok=0x01, magic=factory_image.TRAILER_MAGIC, slot_bytes=SLOT_BYTES):
    body = struct.pack("<I", factory_image.MCUBOOT_IMAGE_MAGIC) + bytes(1000)
    trailer = bytes([image_ok]) + b"\xff" * 7 + magic
    return body.ljust(slot_bytes - len(trailer), b"\xff") + trailer


class FactoryImage(unittest.TestCase):
    def test_the_board_puts_the_image_where_the_bootloader_expects_it(self):
        self.assertEqual(slot0(compiled(BOARD_DTS)), (SLOT_START, SLOT_BYTES))

    def test_the_bootloader_sits_at_0_and_the_image_at_its_slot_with_erased_flash_between(self):
        image = factory_image.merge(BOOTLOADER, SLOT_START, SLOT_BYTES, confirmed())
        self.assertEqual(len(image), SLOT_START + SLOT_BYTES)
        self.assertEqual(image[:len(BOOTLOADER)], BOOTLOADER)
        self.assertEqual(set(image[len(BOOTLOADER):SLOT_START]), {0xFF})
        self.assertEqual(image[SLOT_START:], confirmed())

    def test_what_would_not_boot_is_refused(self):
        self.refuses("the bootloader is not an ESP32 image", bootloader=b"\x00" * 64)
        self.refuses("the bootloader is not an ESP32 image", bootloader=b"")
        self.refuses("past the slot at 0x20000", bootloader=BOOTLOADER.ljust(SLOT_START + 1, b"\x00"))
        self.refuses("not padded to the 3145728 of its slot", image=confirmed(slot_bytes=SLOT_BYTES - 1))
        self.refuses("no MCUboot header", image=b"\x00" + confirmed()[1:])
        self.refuses("no MCUboot trailer", image=confirmed(magic=b"\xff" * 16))
        self.refuses("not confirmed", image=confirmed(image_ok=0xFF))

    def test_the_command_writes_the_file_and_fails_without_one(self):
        with tempfile.TemporaryDirectory() as build:
            build = pathlib.Path(build)
            (build / "boot.bin").write_bytes(BOOTLOADER)
            (build / "image.bin").write_bytes(confirmed())
            (build / "zephyr.dts").write_text(compiled(BOARD_DTS))
            done = self.run_in(build, build / "zephyr.dts")
            self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
            self.assertEqual((build / "out.bin").stat().st_size, SLOT_START + SLOT_BYTES)
            (build / "out.bin").unlink()
            (build / "empty.dts").write_text("")
            done = self.run_in(build, build / "empty.dts")
            self.assertEqual(done.returncode, 1)
            self.assertIn("FAIL: the devicetree has 0 slot0_partition", done.stdout)
            self.assertFalse((build / "out.bin").exists())

    def run_in(self, build, devicetree):
        return subprocess.run([sys.executable, factory_image.__file__, str(build / "out.bin"),
                               str(build / "boot.bin"), str(devicetree), str(build / "image.bin")],
                              capture_output=True, text=True)

    def refuses(self, message, bootloader=BOOTLOADER, image=None):
        with self.assertRaisesRegex(ValueError, message):
            factory_image.merge(bootloader, SLOT_START, SLOT_BYTES, image or confirmed())


if __name__ == "__main__":
    unittest.main()
