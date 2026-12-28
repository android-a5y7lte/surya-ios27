#!/usr/bin/env python3
"""patch-mobileactivationd.py IN OUT : nop out the is_internal_build gate at
vaddr 0x1002ebc60 so -[DeviceType init] always falls through to the
Hactivation-setup block regardless of what os_variant_allows_internal_
security_policies returned.

Target instruction at file offset 0x2ebc60:
  61 15 00 54   b.ne loc_1002ebf0c
replaced with:
  1f 20 03 d5   nop

Then refreshes the Mach-O LC_CODE_SIGNATURE's CodeDirectory page hashes
(same technique as ios-vayu/tools/launchd-fips-noverify.py) so the
binary still self-validates.
"""
import sys, struct, hashlib

ALGO = {1: 'sha1', 2: 'sha256', 3: 'sha256', 4: 'sha384'}

PATCH_FILE_OFFSET = 0x2ebc60
OLD_BYTES = bytes.fromhex('61150054')  # b.ne loc_1002ebf0c
NEW_BYTES = bytes.fromhex('1f2003d5')  # nop

def sections(b):
    ncmds = struct.unpack_from('<I', b, 16)[0]
    p, sig = 32, None
    for _ in range(ncmds):
        cmd, cs = struct.unpack_from('<II', b, p)
        if cmd == 0x1d:  # LC_CODE_SIGNATURE
            sig = struct.unpack_from('<II', b, p + 8)
        p += cs
    return sig


def refresh(b, sig):
    so = sig[0]
    if b[so:so + 4] != b'\xfa\xde\x0c\xc0':
        sys.exit('no embedded signature superblob')
    n = 0
    for i in range(struct.unpack_from('>I', b, so + 8)[0]):
        btype, boff = struct.unpack_from('>II', b, so + 12 + 8 * i)
        cd = so + boff
        if b[cd:cd + 4] != b'\xfa\xde\x0c\x02':
            continue
        hash_off, _, _, ncode, limit = struct.unpack_from('>IIIII', b, cd + 16)
        hsize, htype, page = b[cd + 36], b[cd + 37], 1 << b[cd + 39]
        for pg in range(ncode):
            h = hashlib.new(ALGO[htype], bytes(b[pg * page:min(pg * page + page, limit)])).digest()[:hsize]
            slot = cd + hash_off + pg * hsize
            if b[slot:slot + hsize] != h:
                b[slot:slot + hsize] = h
                n += 1
    return n


if len(sys.argv) != 3:
    sys.exit('usage: patch-mobileactivationd.py IN OUT')

src = open(sys.argv[1], 'rb').read()
out = bytearray(src)

# Verify and patch
got = bytes(out[PATCH_FILE_OFFSET:PATCH_FILE_OFFSET + 4])
if got != OLD_BYTES:
    sys.exit(f'expected {OLD_BYTES.hex()} at offset 0x{PATCH_FILE_OFFSET:x}, got {got.hex()}')

out[PATCH_FILE_OFFSET:PATCH_FILE_OFFSET + 4] = NEW_BYTES
print(f'patched 4 bytes at 0x{PATCH_FILE_OFFSET:x}: '
      f'{OLD_BYTES.hex()} -> {NEW_BYTES.hex()} (b.ne -> nop)')

sig = sections(out)
if not sig:
    sys.exit('no LC_CODE_SIGNATURE')
n = refresh(out, sig)
print(f'page hashes refreshed: {n}')

open(sys.argv[2], 'wb').write(bytes(out))
print(f'wrote {sys.argv[2]}')
