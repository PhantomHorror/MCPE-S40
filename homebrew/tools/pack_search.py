#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Package a relocation-free scanner with its generated entry/literal offsets."""
from pathlib import Path
import struct
import subprocess
import sys

llvm, source, output = sys.argv[1:]
elf = Path(source)
symbols = {}
for line in subprocess.check_output([str(Path(llvm) / 'llvm-nm'), str(elf)], text=True).splitlines():
    fields = line.split()
    if len(fields) == 3:
        symbols[fields[2]] = int(fields[0], 16)
raw = elf.with_suffix('.raw')
subprocess.run([str(Path(llvm) / 'llvm-objcopy'), '-O', 'binary', str(elf), str(raw)], check=True)
code = raw.read_bytes()
entry, literal = symbols['search_entry'], symbols['search_request']
if len(code) % 4 or not 0 <= entry < len(code) or not 0 <= literal <= len(code) - 4:
    raise ValueError('Invalid search image layout')
Path(output).write_bytes(struct.pack('<5I', 0x5343414e, 1, entry, literal, len(code)) + code)
