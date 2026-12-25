#!/usr/bin/env python3
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import size_check  # noqa: E402

RAM = 0x20000000
GO_CONFIG = """CONFIG_BOARD="t_echo_plus"
CONFIG_FLASH_BASE_ADDRESS=0x0
CONFIG_FLASH_LOAD_OFFSET=0x34000
CONFIG_FLASH_SIZE=1024
CONFIG_FLASH_LOAD_SIZE=0xb6000
CONFIG_ROM_END_OFFSET=0x1096
CONFIG_SRAM_BASE_ADDRESS=0x20000000
CONFIG_SRAM_SIZE=256
"""
BRAVO_CONFIG = """CONFIG_BOARD="meshtracker_x1"
CONFIG_FLASH_BASE_ADDRESS=0x0
CONFIG_FLASH_LOAD_OFFSET=0x35000
CONFIG_FLASH_SIZE=1024
CONFIG_FLASH_LOAD_SIZE=0xb5000
CONFIG_ROM_END_OFFSET=0x1096
CONFIG_SRAM_BASE_ADDRESS=0x20000000
CONFIG_SRAM_SIZE=256
"""
SLOTLESS_CONFIG = """CONFIG_BOARD="nrf52840dk"
CONFIG_FLASH_BASE_ADDRESS=0x0
CONFIG_FLASH_LOAD_OFFSET=0
CONFIG_FLASH_SIZE=1024
CONFIG_FLASH_LOAD_SIZE=0
CONFIG_ROM_END_OFFSET=0
CONFIG_SRAM_BASE_ADDRESS=0x20000000
CONFIG_SRAM_SIZE=256
"""

SKYPOST_CONFIG = """CONFIG_BOARD="t_beam_supreme"
CONFIG_SOC_FAMILY_ESPRESSIF_ESP32=y
CONFIG_SOC_SERIES_ESP32S3=y
CONFIG_SRAM_BASE_ADDRESS=0x3fc88000
CONFIG_SRAM_SIZE=416
CONFIG_ROM_END_OFFSET=0x4096
CONFIG_MCUBOOT_UPDATE_FOOTER_SIZE=0x4000
CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_MOVE=y
"""
SKYPOST_DEVICETREE = """
slot0_partition: partition@20000 {
	compatible = "zephyr,mapped-partition"; /* in t_beam_supreme_procpu.dts:92 */
	label = "image-0";
	reg = < 0x20000 0x300000 >;             /* in t_beam_supreme_procpu.dts:94 */
};
slot1_partition: partition@320000 {
	reg = < 0x320000 0x300000 >;
};
"""
SKYPOST_FLASH_BUDGET = 0x300000 - 0x4096
SKYPOST_SWAP_BUDGET = 0x300000 - 0x4000
SKYPOST_DRAM = 380672


def skypost_elf(image_bytes, dram_bytes):
    return image([(0x0, 0x0, 0x20, 0x20),
                  (0x50000000, 0x80, 0x24, 0x24),
                  (0x40374000, 0xA4, 0x151FC, 0x151FC),
                  (0x3FC99210, 0x152A0, 0x54AC, 0x54AC),
                  (0x1B114, 0x1B114, 0, 0x4EEC),
                  (0x3FC88000 + dram_bytes - 0x1000, 0x1B114, 0, 0x1000),
                  (0x42000000, 0x20000, 0xC84C0, 0xC84C0),
                  (0x3C0F0000, 0xF0000, image_bytes - 0xF0000, image_bytes - 0xF0000),
                  (0x3C000000, 0x3C000000, 0, 0x1713E0)])


def elf(flash_start, flash_bytes, ram_bytes):
    data_bytes = 0x100
    return image([(flash_start, flash_start, flash_bytes - data_bytes, flash_bytes - data_bytes),
                  (RAM, flash_start + flash_bytes - data_bytes, data_bytes, data_bytes),
                  (RAM + data_bytes, RAM + data_bytes, 0, ram_bytes - data_bytes)])


def image(loads):
    header = b"\x7fELF\x01\x01\x01" + bytes(9)
    header += struct.pack("<HHIIIIIHHHHHH", 2, 40, 1, 0, 52, 0, 0, 52, 32, len(loads), 40, 0, 0)
    table = b"".join(struct.pack("<IIIIIIII", size_check.PT_LOAD, 0, address, load_address,
                                 file_bytes, memory_bytes, 6, 4)
                     for address, load_address, file_bytes, memory_bytes in loads)
    return header + table


class SizeCheck(unittest.TestCase):
    def test_a_go_within_its_slot_and_its_ram_passes(self):
        lines, found = size_check.report(elf(0x34000, 529296, 153212), GO_CONFIG)
        self.assertEqual(found, [])
        self.assertEqual(lines[0], "flash: 529296 B used / 741226 B budget (71.4%), the slot less MCUboot's footer")
        self.assertEqual(lines[1], "RAM: 153212 B static, stacks included / 262144 B (58.4%)")

    def test_the_go_is_held_to_its_slot_less_the_footer(self):
        self.assertEqual(size_check.report(elf(0x34000, 741226, 4096), GO_CONFIG)[1], [])
        self.assertEqual(size_check.report(elf(0x34000, 741227, 4096), GO_CONFIG)[1],
                         ["over the flash budget by 1 B"])

    def test_static_ram_over_the_board_fails(self):
        self.assertEqual(size_check.report(elf(0x34000, 4096, 262144), GO_CONFIG)[1], [])
        self.assertEqual(size_check.report(elf(0x34000, 4096, 262145), GO_CONFIG)[1],
                         ["over the RAM budget by 1 B"])

    def test_the_x1_is_held_to_its_own_slot_less_the_footer(self):
        lines, found = size_check.report(elf(0x35000, 737130, 4096), BRAVO_CONFIG)
        self.assertEqual(found, [])
        self.assertIn("737130 B budget", lines[0])
        self.assertEqual(size_check.report(elf(0x35000, 737131, 4096), BRAVO_CONFIG)[1],
                         ["over the flash budget by 1 B"])

    def test_a_swap_using_offset_go_is_held_to_what_mcuboot_can_swap(self):
        config = GO_CONFIG + "CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_OFFSET=y\n"
        lines, found = size_check.report(elf(0x34000, 529296, 4096), config, 737280)
        self.assertEqual(found, [])
        self.assertIn("swap: 737280 B signed / 737280 B budget", lines[2])
        self.assertEqual(size_check.report(elf(0x34000, 529296, 4096), config, 737281)[1],
                         ["over the swap budget by 1 B: MCUboot would refuse to swap it"])

    def test_a_swap_using_offset_build_without_its_signed_image_fails(self):
        config = BRAVO_CONFIG + "CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_OFFSET=y\n"
        self.assertEqual(size_check.report(elf(0x35000, 4096, 4096), config)[1],
                         ["no zephyr.signed.bin beside the ELF to hold to the swap limit"])

    def test_a_board_with_no_slot_fails(self):
        self.assertEqual(size_check.report(elf(0, 4096, 4096), SLOTLESS_CONFIG)[1],
                         ["nrf52840dk has no slot to hold the image to"])

    def test_a_file_that_is_not_an_elf_fails(self):
        self.assertEqual(size_check.report(bytes(64), GO_CONFIG)[1], ["not a 32-bit little-endian ELF"])

    def test_a_segment_past_the_sram_fails_rather_than_dropping_out(self):
        loads = [(0x34000, 0x34000, 4096, 4096), (RAM + 262144, RAM + 262144, 0, 4096)]
        self.assertEqual(size_check.report(image(loads), GO_CONFIG)[1],
                         ["a segment at 0x20040000 is outside both the flash and the SRAM"])

    def test_data_loaded_from_outside_the_slot_fails(self):
        loads = [(0x34000, 0x34000, 4096, 4096), (RAM, 0x1000, 256, 256)]
        self.assertEqual(size_check.report(image(loads), GO_CONFIG)[1],
                         ["a segment loaded from 0x00001000 is outside the flash"])

    def test_an_elf_with_no_loadable_segment_exits_nonzero(self):
        code, output = run(image([]), GO_CONFIG)
        self.assertEqual(code, 1)
        self.assertIn("FAIL: ", output)
        self.assertIn("no loadable segment", output)

    def test_a_truncated_elf_exits_nonzero_without_a_traceback(self):
        code, output = run(elf(0x34000, 4096, 4096)[:60], GO_CONFIG)
        self.assertEqual(code, 1)
        self.assertIn("the program header table runs past the end of the file", output)
        self.assertNotIn("Traceback", output)

    def test_a_go_within_budget_exits_zero(self):
        code, output = run(elf(0x34000, 529296, 153212), GO_CONFIG)
        self.assertEqual(code, 0)
        self.assertIn("OK: within the flash and RAM budgets", output)

    def test_a_skypost_within_its_slot_and_its_dram_passes(self):
        lines, found = size_check.esp32s3_report(skypost_elf(1084148, 375608), SKYPOST_CONFIG, SKYPOST_DEVICETREE, 1084347)
        self.assertEqual(found, [])
        self.assertEqual(lines[0], "flash: 1084148 B used / 3129194 B budget (34.6%), the slot less MCUboot's footer")
        self.assertEqual(lines[1], "DRAM: 375608 B static, stacks and heap included / 380672 B (98.7%)")
        self.assertIn("swap: 1084347 B signed / 3129344 B budget", lines[2])

    def test_a_skypost_is_held_to_its_slot_its_dram_and_the_swap(self):
        def found(image_bytes, dram_bytes, signed_bytes):
            return size_check.esp32s3_report(skypost_elf(image_bytes, dram_bytes), SKYPOST_CONFIG,
                                             SKYPOST_DEVICETREE, signed_bytes)[1]
        self.assertEqual(found(SKYPOST_FLASH_BUDGET, SKYPOST_DRAM, SKYPOST_SWAP_BUDGET), [])
        self.assertEqual(found(SKYPOST_FLASH_BUDGET + 1, SKYPOST_DRAM, SKYPOST_SWAP_BUDGET),
                         ["over the flash budget by 1 B"])
        self.assertEqual(found(SKYPOST_FLASH_BUDGET, SKYPOST_DRAM + 1, SKYPOST_SWAP_BUDGET),
                         ["over the DRAM budget by 1 B"])
        self.assertEqual(found(SKYPOST_FLASH_BUDGET, SKYPOST_DRAM, SKYPOST_SWAP_BUDGET + 1),
                         ["over the swap budget by 1 B: MCUboot would refuse to swap it"])

    def test_a_skypost_that_cannot_be_measured_fails(self):
        small = skypost_elf(1084148, 4096)
        self.assertEqual(size_check.esp32s3_report(small, SKYPOST_CONFIG, "", 4096)[1],
                         ["the devicetree has 0 slot0_partition, not 1"])
        self.assertEqual(size_check.esp32s3_report(small, SKYPOST_CONFIG, SKYPOST_DEVICETREE)[1],
                         ["no zephyr.signed.bin beside the ELF to hold to the swap limit"])
        other_swap = SKYPOST_CONFIG.replace("SWAP_USING_MOVE", "SWAP_SCRATCH")
        self.assertEqual(size_check.esp32s3_report(small, other_swap, SKYPOST_DEVICETREE, 4096)[1],
                         ["not a swap-using-move build with an update footer: no swap limit to hold it to"])
        stray = image([(0x20000000, 0x100, 4096, 4096)])
        self.assertEqual(size_check.esp32s3_report(stray, SKYPOST_CONFIG, SKYPOST_DEVICETREE, 4096)[1],
                         ["a segment at 0x20000000 is outside every ESP32-S3 memory"])

    def test_a_skypost_build_is_recognized_by_its_config(self):
        code, output = run(skypost_elf(1084148, 375608), SKYPOST_CONFIG, SKYPOST_DEVICETREE, 1084347)
        self.assertEqual(code, 0, output)
        self.assertIn("DRAM: 375608 B", output)


def run(elf_bytes, config_text, devicetree=None, signed_bytes=None):
    with tempfile.TemporaryDirectory() as build:
        path = pathlib.Path(build) / "zephyr.elf"
        path.write_bytes(elf_bytes)
        (pathlib.Path(build) / ".config").write_text(config_text)
        if devicetree is not None:
            (pathlib.Path(build) / "zephyr.dts").write_text(devicetree)
        if signed_bytes is not None:
            (pathlib.Path(build) / "zephyr.signed.bin").write_bytes(bytes(signed_bytes))
        done = subprocess.run([sys.executable, size_check.__file__, str(path)],
                              capture_output=True, text=True)
    return done.returncode, done.stdout + done.stderr


if __name__ == "__main__":
    unittest.main()
