#!/usr/bin/env python3
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

from flash_slot import slot0  # noqa: E402

USAGE = "usage: factory_image.py <out.factory.bin> <mcuboot.bin> <zephyr.dts> <zephyr.signed.confirmed.bin>"

ESP_IMAGE_MAGIC = 0xE9
MCUBOOT_IMAGE_MAGIC = 0x96F3B83D
TRAILER_MAGIC = bytes.fromhex("77c295f360d2ef7f3552500f2cb67980")
IMAGE_OK_FROM_END = 24
IMAGE_OK_SET = 0x01
ERASED = b"\xff"


def merge(bootloader, slot_start, slot_bytes, confirmed):
    problem = (bootloader_problem(bootloader, slot_start)
               or image_problem(confirmed, slot_bytes))
    if problem:
        raise ValueError(problem)
    return bootloader.ljust(slot_start, ERASED) + confirmed


def bootloader_problem(bootloader, slot_start):
    if not bootloader or bootloader[0] != ESP_IMAGE_MAGIC:
        return "the bootloader is not an ESP32 image: the ROM would not start it"
    if len(bootloader) > slot_start:
        return f"the bootloader is {len(bootloader)} bytes, past the slot at 0x{slot_start:x}"
    return None


def image_problem(confirmed, slot_bytes):
    if len(confirmed) != slot_bytes:
        return f"the confirmed image is {len(confirmed)} bytes, not padded to the {slot_bytes} of its slot"
    if struct.unpack_from("<I", confirmed)[0] != MCUBOOT_IMAGE_MAGIC:
        return "the confirmed image has no MCUboot header"
    if not confirmed.endswith(TRAILER_MAGIC):
        return "the confirmed image has no MCUboot trailer at the end of its slot"
    if confirmed[-IMAGE_OK_FROM_END] != IMAGE_OK_SET:
        return "the image is not confirmed: MCUboot would revert it"
    return None


def main(argv):
    if len(argv) != 5:
        print(USAGE)
        return 2
    out, bootloader, devicetree, confirmed = (pathlib.Path(path) for path in argv[1:])
    try:
        slot_start, slot_bytes = slot0(devicetree.read_text())
        image = merge(bootloader.read_bytes(), slot_start, slot_bytes, confirmed.read_bytes())
    except (OSError, ValueError) as error:
        print(f"FAIL: {error}")
        return 1
    out.write_bytes(image)
    print(f"OK: {out} ({len(image)} bytes), MCUboot at 0x0 and the image at 0x{slot_start:x}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
