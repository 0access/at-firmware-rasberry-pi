#!/usr/bin/env python3
"""Read the log of swtpm (level 20), and print what the firmware did with the TPM: tpm-replay.py <log>

One line per PCR, with its SHA-256 value after all measurements, one line per digest, and errors.
"""
import hashlib
import re
import sys

SIZES = {0x04: 20, 0x0B: 32, 0x0C: 48, 0x0D: 64, 0x12: 32}
messages = []
for line in open(sys.argv[1], encoding="latin-1"):
    if re.search(r"SWTPM_IO_(Read|Write)", line):
        messages.append(("read" if "IO_Read" in line else "write", bytearray()))
    elif messages and re.fullmatch(r"\s*([0-9A-Fa-f]{2}\s+)+", line):
        messages[-1][1].extend(bytes.fromhex(line))

pcrs, algorithms, command = {}, set(), None
for kind, data in messages:
    if kind == "read":
        command = data
        continue
    if command is None or len(command) < 10 or len(data) < 10:
        continue
    code, result = int.from_bytes(command[6:10], "big"), int.from_bytes(data[6:10], "big")
    if code in (0x144, 0x121, 0x182):
        name = {0x144: "startup", 0x121: "hierarchy", 0x182: "extend"}[code]
        if result or code != 0x182:
            print(f"{name} {result:#x}")
    if code == 0x182 and not result:
        pcr = int.from_bytes(command[10:14], "big")
        at = 18 + int.from_bytes(command[14:18], "big")
        number, at = int.from_bytes(command[at:at + 4], "big"), at + 4
        seen = []
        for _ in range(number):
            algorithm = int.from_bytes(command[at:at + 2], "big")
            digest = bytes(command[at + 2:at + 2 + SIZES[algorithm]])
            at += 2 + SIZES[algorithm]
            seen.append(algorithm)
            if algorithm == 0x0B:
                print(f"digest {pcr} {digest.hex()}")
                pcrs[pcr] = hashlib.sha256(pcrs.get(pcr, bytes(32)) + digest).digest()
        algorithms.add(",".join(map(hex, sorted(seen))) or "none")
    command = None
print("algorithms", *sorted(algorithms))
for pcr, value in sorted(pcrs.items()):
    print(f"pcr {pcr} {value.hex()}")
