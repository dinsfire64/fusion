#!/usr/bin/env python3
"""Fill linker gaps and keep the C2 boot image clear of the mode record."""

import sys

from fx2 import FX2Config
from fx2.format import flatten_data, input_data, output_data


with open(sys.argv[1], "rb") as firmware_file:
    firmware = input_data(firmware_file, "ihex")

flat_firmware = flatten_data(firmware)
if len(flat_firmware) > 0x2000:
    raise SystemExit("multi code exceeds the FX2 8 KiB program RAM")

config = FX2Config(0x0547, 0x1002, 0, False, False)
config.append(0, flat_firmware)

image_size = len(config.encode())
if image_size > 0x1FF0:
    raise SystemExit("multi boot image overlaps the saved-mode EEPROM record")

with open(sys.argv[2], "wb") as packed_file:
    output_data(packed_file, flat_firmware, "ihex")

print(f"multi boot image: {image_size} bytes; mode record starts at 0x1ff0")
