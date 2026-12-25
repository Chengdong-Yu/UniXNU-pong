#!/usr/bin/env python3
"""Inspect APFS files in a DMG using Apple's read-only disk image driver.

The native APFS reader handles DMG, raw and range-backed sources alike.
There is no bundled UDIF decompressor or GPT parser.
"""
# SPDX-License-Identifier: BSD-2-Clause-Patent
from apfs import main
if __name__ == '__main__':
    main()
