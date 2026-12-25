#!/usr/bin/env python3
import os
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

from flash_slot import slot0  # noqa: E402

USAGE = "usage: python3 scripts/size_check.py <zephyr.elf>"

ELF_HEADER_BYTES = 52
PROGRAM_HEADER_BYTES = 32
PT_LOAD = 1
SWAP_SECTOR_BYTES = 0x1000
SWAP_SPARE_SECTORS = 2
SIGNED_IMAGE = "zephyr.signed.bin"
DEVICETREE = "zephyr.dts"
ESP32S3_DRAM = (0x3FC88000, 0x3FCE4F00)
ESP32S3_SRAM1_END = 0x3FCF0000
ESP32S3_WINDOWS = {
    "IRAM": (0x40370000, 0x403E0000),
    "RTC RAM": (0x50000000, 0x50002000),
    "flash code": (0x42000000, 0x44000000),
    "flash data and PSRAM": (0x3C000000, 0x3E000000),
}


def main(argv):
    if len(argv) != 2:
        print(USAGE)
        return 2
    elf_path = argv[1]
    config_path = os.path.join(os.path.dirname(elf_path), ".config")
    for path in (elf_path, config_path):
        if not os.path.isfile(path):
            print(f"ERROR: no such file: {path}")
            return 1
    signed_path = os.path.join(os.path.dirname(elf_path), SIGNED_IMAGE)
    signed_bytes = os.path.getsize(signed_path) if os.path.isfile(signed_path) else None
    with open(elf_path, "rb") as elf, open(config_path) as config:
        elf_bytes, config_text = elf.read(), config.read()
    if is_esp32s3(kconfig(config_text)):
        lines, found = esp32s3_report(elf_bytes, config_text, devicetree_beside(elf_path), signed_bytes)
    else:
        lines, found = report(elf_bytes, config_text, signed_bytes)
    for line in lines:
        print(line)
    for problem in found:
        print(f"FAIL: {elf_path}: {problem}")
    if not found:
        print("OK: within the flash and RAM budgets")
    return 1 if found else 0


def report(elf, config_text, signed_bytes=None):
    config = kconfig(config_text)
    try:
        flash_budget, flash_source = flash_budget_bytes(config)
        loads = load_segments(elf)
    except ValueError as error:
        return [], [str(error)]
    flash_start = int(config["CONFIG_FLASH_BASE_ADDRESS"], 0)
    flash_base = flash_start + int(config["CONFIG_FLASH_LOAD_OFFSET"], 0)
    flash_limit = flash_start + int(config["CONFIG_FLASH_SIZE"]) * 1024
    ram_base = int(config["CONFIG_SRAM_BASE_ADDRESS"], 0)
    ram_budget = int(config["CONFIG_SRAM_SIZE"]) * 1024
    flash_end, ram_end = flash_base, ram_base
    outside = []
    for address, load_address, file_bytes, memory_bytes in loads:
        if ram_base <= address < ram_base + ram_budget:
            ram_end = max(ram_end, address + memory_bytes)
        elif not flash_base <= address < flash_limit:
            outside.append(f"a segment at 0x{address:08x} is outside both the flash and the SRAM")
        if file_bytes:
            if flash_base <= load_address < flash_limit:
                flash_end = max(flash_end, load_address + file_bytes)
            else:
                outside.append(f"a segment loaded from 0x{load_address:08x} is outside the flash")
    if outside:
        return [], outside
    flash_used, ram_used = flash_end - flash_base, ram_end - ram_base

    lines = [f"flash: {flash_used} B used / {flash_budget} B budget "
             f"({100.0 * flash_used / flash_budget:.1f}%), {flash_source}",
             f"RAM: {ram_used} B static, stacks included / {ram_budget} B "
             f"({100.0 * ram_used / ram_budget:.1f}%)"]
    found = []
    if flash_used > flash_budget:
        found.append(f"over the flash budget by {flash_used - flash_budget} B")
    if ram_used > ram_budget:
        found.append(f"over the RAM budget by {ram_used - ram_budget} B")
    if config.get("CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_OFFSET") == "y":
        swap_line, swap_problem = swap_report(config, signed_bytes)
        lines.append(swap_line)
        found += swap_problem
    return lines, found


def is_esp32s3(config):
    return config.get("CONFIG_SOC_SERIES_ESP32S3") == "y"


def devicetree_beside(elf_path):
    path = pathlib.Path(elf_path).with_name(DEVICETREE)
    return path.read_text() if path.is_file() else ""


def esp32s3_report(elf, config_text, devicetree, signed_bytes=None):
    config = kconfig(config_text)
    try:
        slot_bytes = slot0(devicetree)[1]
        loads = load_segments(elf)
    except ValueError as error:
        return [], [str(error)]
    dram_start, dram_end = ESP32S3_DRAM
    image_used, dram_top = 0, dram_start
    outside = []
    for address, load_address, file_bytes, memory_bytes in loads:
        if file_bytes:
            image_used = max(image_used, load_address + file_bytes)
        if dram_start <= address < ESP32S3_SRAM1_END:
            dram_top = max(dram_top, address + memory_bytes)
        elif not in_esp32s3_window(address, load_address, memory_bytes, slot_bytes):
            outside.append(f"a segment at 0x{address:08x} is outside every ESP32-S3 memory")
    if outside:
        return [], outside

    image_budget = slot_bytes - int(config["CONFIG_ROM_END_OFFSET"], 0)
    dram_used, dram_budget = dram_top - dram_start, dram_end - dram_start
    lines = [f"flash: {image_used} B used / {image_budget} B budget "
             f"({100.0 * image_used / image_budget:.1f}%), the slot less MCUboot's footer",
             f"DRAM: {dram_used} B static, stacks and heap included / {dram_budget} B "
             f"({100.0 * dram_used / dram_budget:.1f}%)"]
    found = []
    if image_used > image_budget:
        found.append(f"over the flash budget by {image_used - image_budget} B")
    if dram_used > dram_budget:
        found.append(f"over the DRAM budget by {dram_used - dram_budget} B")
    swap_line, swap_problem = esp32s3_swap_report(config, slot_bytes, signed_bytes)
    return lines + [swap_line], found + swap_problem


def in_esp32s3_window(address, load_address, memory_bytes, slot_bytes):
    in_image_header = address == load_address and address + memory_bytes <= slot_bytes
    return in_image_header or any(start <= address and address + memory_bytes <= end
                                  for start, end in ESP32S3_WINDOWS.values())


def esp32s3_swap_report(config, slot_bytes, signed_bytes):
    footer_bytes = int(config.get("CONFIG_MCUBOOT_UPDATE_FOOTER_SIZE", "0"), 0)
    if config.get("CONFIG_MCUBOOT_BOOTLOADER_MODE_SWAP_USING_MOVE") != "y" or not footer_bytes:
        return "swap: unknown", ["not a swap-using-move build with an update footer: no swap limit to hold it to"]
    return held_to_swap(signed_bytes, slot_bytes - footer_bytes)


def swap_report(config, signed_bytes):
    return held_to_swap(signed_bytes,
                        int(config["CONFIG_FLASH_LOAD_SIZE"], 0) - SWAP_SPARE_SECTORS * SWAP_SECTOR_BYTES)


def held_to_swap(signed_bytes, swap_budget):
    if signed_bytes is None:
        return "swap: no signed image", [f"no {SIGNED_IMAGE} beside the ELF to hold to the swap limit"]
    line = (f"swap: {signed_bytes} B signed / {swap_budget} B budget "
            f"({100.0 * signed_bytes / swap_budget:.1f}%), the slot less MCUboot's trailer and spare sectors")
    if signed_bytes > swap_budget:
        return line, [f"over the swap budget by {signed_bytes - swap_budget} B: MCUboot would refuse to swap it"]
    return line, []


def kconfig(text):
    config = {}
    for line in text.splitlines():
        name, sep, value = line.partition("=")
        if sep and name.startswith("CONFIG_"):
            config[name] = value.strip('"')
    return config


def flash_budget_bytes(config):
    slot_bytes = int(config.get("CONFIG_FLASH_LOAD_SIZE", "0"), 0)
    if not slot_bytes:
        raise ValueError(f"{config.get('CONFIG_BOARD') or 'the build'} has no slot to hold the image to")
    footer_bytes = int(config.get("CONFIG_ROM_END_OFFSET", "0"), 0)
    return slot_bytes - footer_bytes, "the slot less MCUboot's footer"


def load_segments(elf):
    if len(elf) < ELF_HEADER_BYTES or elf[:4] != b"\x7fELF" or elf[4:6] != b"\x01\x01":
        raise ValueError("not a 32-bit little-endian ELF")
    table_offset, = struct.unpack_from("<I", elf, 28)
    entry_bytes, count = struct.unpack_from("<HH", elf, 42)
    if entry_bytes < PROGRAM_HEADER_BYTES or table_offset + count * entry_bytes > len(elf):
        raise ValueError("the program header table runs past the end of the file")
    loads = []
    for index in range(count):
        kind, _, address, load_address, file_bytes, memory_bytes = struct.unpack_from(
            "<IIIIII", elf, table_offset + index * entry_bytes)
        if kind == PT_LOAD:
            loads.append((address, load_address, file_bytes, memory_bytes))
    if not loads:
        raise ValueError("no loadable segment")
    return loads


if __name__ == "__main__":
    sys.exit(main(sys.argv))
