#!/usr/bin/env python3
"""Pack the multi firmware and check its FX2 EEPROM and RAM limits."""

import argparse

from fx2 import FX2Config
from fx2.format import flatten_data, input_data, output_data


PROGRAM_RAM_SIZE = 0x2000
MODE_RECORD_ADDR = 0x1FF0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", help="linked Intel HEX image")
    parser.add_argument("output", help="packed Intel HEX image")
    args = parser.parse_args()

    with open(args.input, "rb") as firmware_file:
        firmware = input_data(firmware_file, "ihex")

    flat_firmware = flatten_data(firmware)
    if len(flat_firmware) > PROGRAM_RAM_SIZE:
        parser.error("multi code exceeds the FX2 8 KiB program RAM")

    config = FX2Config(0x0547, 0x1002, 0, False, False)
    config.append(0, flat_firmware)
    image_size = len(config.encode())
    if image_size > MODE_RECORD_ADDR:
        parser.error("multi boot image overlaps the saved-mode EEPROM record")

    with open(args.output, "wb") as packed_file:
        output_data(packed_file, flat_firmware, "ihex")

    print(f"multi boot image: {image_size} bytes; mode record starts at 0x{MODE_RECORD_ADDR:04x}")


if __name__ == "__main__":
    main()
