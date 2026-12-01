#!/usr/bin/env python3
"""Report real PE file/section sizes without changing the linked binary."""
import argparse
import json
from pathlib import Path
import struct


def report(path):
    data = path.read_bytes()
    if data[:2] != b"MZ":
        raise ValueError("Missing DOS signature")
    offset = struct.unpack_from("<I", data, 0x3C)[0]
    if data[offset:offset + 4] != b"PE\0\0":
        raise ValueError("Missing PE signature")
    machine, count = struct.unpack_from("<HH", data, offset + 4)
    optional_size = struct.unpack_from("<H", data, offset + 20)[0]
    if machine != 0x8664 or struct.unpack_from("<H", data, offset + 24)[0] != 0x20B:
        raise ValueError("Expected x64 PE32+")
    start = offset + 24 + optional_size
    sections = []
    for i in range(count):
        pos = start + i * 40
        name = data[pos:pos + 8].rstrip(b"\0").decode("ascii")
        virtual, _, raw, pointer = struct.unpack_from("<IIII", data, pos + 8)
        if raw and pointer + raw > len(data):
            raise ValueError("Section exceeds file")
        sections.append({"name": name, "virtual_bytes": virtual, "file_bytes": raw})
    return {"file_bytes": len(data), "file_kib": len(data) / 1024, "sections": sections}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dll", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    content = json.dumps(report(args.dll), indent=2) + "\n"
    args.output.write_text(content, encoding="utf-8")
    print(content, end="")
