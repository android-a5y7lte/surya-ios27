#!/usr/bin/env python3
"""Read a Qualcomm CamX tuning file ("QTI Chromatix Header", Parameter Parser V1.3.x): the camera tuning a phone's
vendor image keeps in /vendor/lib64/camera (com.qti.tuned.*.bin, com.google.tuned.*.bin). The files themselves are the
vendor's and stay out of git; this reads them where they lie.

usage: chromatix.py FILE                      list the symbols: id, name, parent, offset, size
       chromatix.py FILE NAME|ID [f32|u32|u16]   dump one symbol's data (default f32), 8 values a line

The layout, as read off the Pixel 4a's files (com.google.tuned.s5_imx363.bin):
  0x00   "QTI Chromatix Header", then at 0x1c the file's size (u32); at 0x28 the parser's version string
  0x98   u32 offset of the section table, u32 count (3)
  table  count x { u64 index, u64 offset, u64 size }: 0 the symbols, 1 the data, 2 a last small table
  symbols  0x48 bytes each: u64 id, char name[40], u32 parent (0xffffffff: none), u32 0, u64 offset (into the
         data section), u64 size
Each module's parameters are a run of symbols named mod_<module><version>_<trigger>_data ("mod_cc13_aec_data":
colour correction 1.3, its exposure-triggered regions); what the bytes inside mean is the module's own structure
(not described by the file): read it with the dump and the module's sizes.
"""
import struct
import sys


def load(path):
    d = open(path, 'rb').read()
    if not d.startswith(b'QTI Chromatix Header'):
        raise SystemExit(f'chromatix.py: {path}: not a Chromatix file')
    table, count = struct.unpack_from('<II', d, 0x98)
    sections = {}
    for i in range(count):
        index, offset, size = struct.unpack_from('<QQQ', d, table + 24 * i)
        sections[index] = (offset, size)
    sym_off, sym_size = sections[0]
    data_off = sections[1][0]
    symbols = []
    for at in range(sym_off, sym_off + sym_size - 0x47, 0x48):
        ident = struct.unpack_from('<Q', d, at)[0]
        name = d[at + 8:at + 48].split(b'\0')[0].decode('ascii', 'replace')
        parent, _, offset, size = struct.unpack_from('<IIQQ', d, at + 48)
        symbols.append((ident, name, parent, offset, size))
    return d, data_off, symbols


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    d, data_off, symbols = load(sys.argv[1])
    if len(sys.argv) == 2:
        for ident, name, parent, offset, size in symbols:
            p = '-' if parent == 0xffffffff else f'{parent:#x}'
            print(f'{ident:#7x} {name:40s} parent {p:>7s} at {offset:#9x} size {size}')
        print(f'{len(symbols)} symbols, data from {data_off:#x}')
        return
    want = sys.argv[2]
    kind = sys.argv[3] if len(sys.argv) > 3 else 'f32'
    fmt, width = {'f32': ('<f', 4), 'u32': ('<I', 4), 'u16': ('<H', 2)}[kind]
    for ident, name, parent, offset, size in symbols:
        if name == want or (want.startswith('0x') and ident == int(want, 16)):
            base = data_off + offset
            values = [struct.unpack_from(fmt, d, base + i)[0] for i in range(0, size - width + 1, width)]
            print(f'{ident:#x} {name}: {size} bytes at file {base:#x}')
            for i in range(0, len(values), 8):
                row = values[i:i + 8]
                print(f'{i:5d}: ' + ' '.join(f'{v:11.5g}' if kind == 'f32' else f'{v:10d}' for v in row))
            return
    raise SystemExit(f'chromatix.py: no symbol {want}')


if __name__ == '__main__':
    main()
