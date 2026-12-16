#!/usr/bin/env python3
"""Pack a surya-aware HakiOS Android boot image, header v2.

Mirrors hakios-uefi/u-boot/pack.py but with surya's Android-boot values
from LineageOS BoardConfig.mk + pmOS deviceinfo:

  PAGE=4096, BASE=0x00000000, header_version=2, DTB in its own section.

The "kernel" is gzip(u-boot.bin); the "ramdisk" is the HKUB container with
loader.efi + optional XNUP payload + optional env; the "dtb" is the
mainline surya DTB in its own section (not appended, since header v2
supports a dedicated DTB section and surya's downstream uses that layout).
"""
import argparse
import gzip
import hashlib
import struct
import zlib
from pathlib import Path

PAGE = 4096
BASE = 0x00000000
KERNEL_OFFSET = 0x00008000
RAMDISK_OFFSET = 0x01000000
TAGS_OFFSET = 0x00000100
DTB_OFFSET = 0x01F00000
HEADER_VERSION = 2
HEADER_SIZE_V2 = 0x67C

HKUB_MAGIC = b"HKUB"
HKUB_VERSION = 1
PAYLOAD_MAGIC = b"XNUP"
PAYLOAD_LIMIT = 0x04000000 - 0x100000


def hkub(entries):
    """HakiOS HKUB container; byte-identical to hakios-uefi/u-boot/pack.py."""
    header_size = 16 + 32 * len(entries)
    first = (header_size + 0xFFF) & ~0xFFF
    table = bytearray()
    body = bytearray()
    for name, data in entries:
        encoded = name.encode("ascii")
        if len(encoded) >= 16:
            raise ValueError(f"HKUB entry name is too long: {name}")
        offset = first + len(body)
        table += struct.pack("<16sIIII", encoded, offset, len(data),
                             zlib.crc32(data), 0)
        body += data
        body += b"\0" * (-len(body) % 0x1000)
    head = struct.pack("<4sIII", HKUB_MAGIC, HKUB_VERSION,
                       len(entries), header_size) + table
    return head + b"\0" * (first - len(head)) + body


def boot_image_v2(kernel, ramdisk, dtb):
    """Android boot image header v2 with DTB section; SHA1 id over all sections."""
    sha = hashlib.sha1()
    for part in (kernel, ramdisk, b"", b"", dtb):
        sha.update(part)
        sha.update(struct.pack("<I", len(part)))

    header = bytearray()
    header += struct.pack("<8s", b"ANDROID!")
    header += struct.pack("<II", len(kernel), BASE + KERNEL_OFFSET)
    header += struct.pack("<II", len(ramdisk), BASE + RAMDISK_OFFSET)
    header += struct.pack("<II", 0, 0)
    header += struct.pack("<I", BASE + TAGS_OFFSET)
    header += struct.pack("<I", PAGE)
    header += struct.pack("<I", HEADER_VERSION)
    header += struct.pack("<I", 0)
    header += struct.pack("<16s", b"")
    header += struct.pack("<512s", b"")
    header += struct.pack("<32s", sha.digest())
    header += struct.pack("<1024s", b"")
    header += struct.pack("<IQI", 0, 0, HEADER_SIZE_V2)
    header += struct.pack("<IQ", len(dtb), BASE + DTB_OFFSET)
    assert len(header) == HEADER_SIZE_V2, \
        f"header size {len(header):#x} != {HEADER_SIZE_V2:#x}"

    def pad(data):
        return data + b"\0" * (-len(data) % PAGE)

    return pad(bytes(header)) + pad(kernel) + pad(ramdisk) + pad(dtb)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--u-boot", type=Path, required=True)
    p.add_argument("--loader", type=Path, required=True)
    p.add_argument("--dtb", type=Path, required=True)
    p.add_argument("--env", type=Path,
                   help="optional board environment file")
    p.add_argument("--payload", type=Path,
                   help="optional XNUP payload")
    p.add_argument("--hkub-output", type=Path,
                   help="also write the standalone HKUB container")
    p.add_argument("-o", "--output", type=Path,
                   default=Path("hakios-surya.img"))
    a = p.parse_args()

    for path in (a.u_boot, a.loader, a.dtb, a.env):
        if path is None:
            continue
        if not path.is_file():
            p.error(f"missing {path}")
    ub = a.u_boot.read_bytes()
    if len(ub) < 64 or ub[0x38:0x3C] != b"ARM\x64":
        p.error(f"{a.u_boot} is not an AArch64 Linux image (expected ARMd header)")
    loader = a.loader.read_bytes()
    if not loader.startswith(b"MZ"):
        p.error(f"{a.loader} is not a UEFI application")
    dtb = a.dtb.read_bytes()
    if dtb[:4] != b"\xd0\x0d\xfe\xed":
        p.error(f"{a.dtb} is not a flattened device tree (expected 0xd00dfeed)")

    entries = [("loader", loader)]
    if a.payload:
        payload = a.payload.read_bytes()
        if len(payload) < 8 or payload[:4] != PAYLOAD_MAGIC:
            p.error(f"{a.payload} is not an XNUP payload")
        if len(payload) > PAYLOAD_LIMIT:
            p.error(f"payload exceeds the 63 MiB UEFI reservation "
                    f"({len(payload)} bytes)")
        entries.insert(0, ("payload", payload))
    if a.env:
        entries.append(("env", a.env.read_bytes()))

    ramdisk = hkub(entries)
    if a.hkub_output:
        a.hkub_output.parent.mkdir(parents=True, exist_ok=True)
        a.hkub_output.write_bytes(ramdisk)
        print(f"{a.hkub_output}: {len(ramdisk)} bytes; standalone HKUB")

    kernel = gzip.compress(ub, compresslevel=6, mtime=0)
    image = boot_image_v2(kernel, ramdisk, dtb)
    a.output.parent.mkdir(parents=True, exist_ok=True)
    a.output.write_bytes(image)
    print(f"{a.output}: {len(image)} bytes; "
          f"u-boot {len(ub)} (gz {len(kernel)}), loader {len(loader)}, "
          f"payload {len(entries[0][1]) if entries[0][0] == 'payload' else 0}, "
          f"ramdisk {len(ramdisk)}, dtb {len(dtb)}")
    print(f"page={PAGE} base={BASE:#010x} header_version={HEADER_VERSION}")
    print(f"SHA256 {hashlib.sha256(image).hexdigest()}")


if __name__ == "__main__":
    main()
