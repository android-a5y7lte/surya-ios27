#!/usr/bin/env python3
"""Make a camera's colour tuning, as libhakios-media's processor reads it (components/camera/src/camera_isp.c,
isp_load_tuning), out of the camera's tuning file of Android's camera stack
(/vendor/lib64/camera/com.qti.tuned.<name>.bin of the phone: the vendor's, kept in fw-camera/ and never in
the repository; so is what this makes of it).

usage: camtuning.py TUNED.bin OUT.isp     (camtuning.py TUNED.bin -   lists what is there only)
       camtuning.py TUNED.bin OUT.isp --google GHAWB.so

--google: the Pixels' own colour tuning, Google's white balance's (/vendor/lib64/camera/
com.google.ghawb.tuning.<sensor>.so), in place of the Chromatix file's colour matrices and as the anchor of its
reference lights. The Pixel 4a's two Chromatix files have the same colour matrices and reference lights for both
sensors -- Qualcomm's template, which Google's camera never used -- where Google's are each sensor's own. Its
FixedGHAWBTuning keeps, among much else, tables of { brightness from, to, count } and per colour temperature
range { CCT to, from, the 3x3 matrix, 3 zeros }, its brightness the other way round from a lux index (higher is
brighter: 1299-1200 has a daylight matrix alone, as the Chromatix lux index 1-88 has), and a daylight white
point { 5500, R/G, B/G }. The first four tables (brightest first) go onto the Chromatix file's three light
ranges by order -- the brightest, the third (1150-900) and the dimmest; how the two brightness scales map
exactly is not known -- with their overlapping temperature ranges (Google's blend bands) made gaps between
ranges, which the processor blends across the same way. The reference lights keep the Chromatix line's shape,
moved (in R/G and B/G alike, as factors) to pass through Google's daylight point at 5500 K: 4.5 % less red for
the IMX363, 7 % more for the IMX355.

The tuning file is a "QTI Chromatix Header" / "Parameter Parser V3.0.1" file, laid out as the sensors'
module files are (see camsensor.py): a table of symbols { id, name[32], kind, ?, parent, offset, size }
and the data they point into. Two of its modules are taken, each as Chromatix keeps it -- a tree whose
first level is the flash (led_idx_data: 0 without one, the only one taken), the next the scene's light
(aec_data: from a lux index to another, Qualcomm's measure of how dark the scene is: higher is darker),
the last the light's colour temperature (cct_data: from a CCT to another, in kelvin):

  cc13 (the colour matrix, IPE's): per light and temperature a 3x3 matrix from the sensor's colours,
       white balanced, to linear sRGB, by rows R, G, B (each row sums to 1)
  lsc34 (lens shading): per light and temperature a gain for each of R, Gr, Gb and B at each point of
       a 17 x 13 grid laid over the sensor (corners on its corners, rows from the top)

and, of its white balance (Qualcomm's AWB), the reference lights (refPtV1): ten of them for every camera
of this phone, each as the sensor sees a grey under it, red over green and blue over green -- from the
bluest daylight to a candle, in the order 10000 K, D75, D65, D50 (whose gains are the AWB's first ones,
initDataV1), cool white and TL84 fluorescent tubes, U30, A (a filament lamp), horizon, candle. Each is
given the colour temperature that the tables above are picked by for it: its own, but 3800 K for U30, a
3000 K light without the infrared a filament gives -- as a white LED is -- whose tables are TL84's (the
wide camera under a warm white LED: its colour shading measured on a white sheet is TL84's table's to
within 3 %, the 2550-2900 K one's is 12 % off in red).

The Pixel 4a's files (com.google.tuned.s5_imx363.bin, s5_imx355.bin: "Parameter Parser V1.3.2") keep the same
trees with every field in 8 bytes (chromatix.py has their symbol table): a flash node { value, regions, symbol },
a light node { lux index from, to, gain from, to, temperature ranges, symbol }, and a temperature range of
{ CCT from, CCT to, the values packed as floats } (the lens shading's four grids each followed by a float of padding). Such a file holds a module more than once, one data group per
hardware block's instance: the colour matrix taken is the IPE's (cc13_ipe), the lens shading the IFE's
(lsc34_ife), each the group after the symbol its instance names.

OUT.isp: "RWCISP02"; the number of the matrices' light ranges and per range { lux index from, to (two
floats), the number of temperature ranges, per range { CCT from, to, the matrix (9 floats) } }; the
same for the lens shading, with per temperature range { CCT from, to, R, Gr, Gb, B grids (17 x 13 floats
each) }; the number of reference lights (0 where there are not the ten) and each { R/G, B/G, CCT }.
Everything little-endian, counts as 32-bit words.
"""
import struct
import sys

GRID = 17 * 13


def symbols(data):
    count = struct.unpack_from('<I', data, 0xa4)[0]
    entries = [struct.unpack_from('<3I', data, 0xa8 + 12 * i) for i in range(count)]
    table, pool = entries[0][1], entries[1][1]
    syms, at = {}, table
    while at + 0x38 <= pool:
        sid = struct.unpack_from('<I', data, at)[0]
        name = data[at + 4:at + 0x24].split(b'\0')[0].decode('latin1')
        _, _, _, ref, size = struct.unpack_from('<5i', data, at + 0x24)
        syms[sid] = (name, data[pool + ref:pool + ref + size])
        at += 0x38
    return syms


def module(syms, name, floats):
    """[(lux from, lux to, [(cct from, cct to, values)])] of the module's first tree, without the flash"""
    led = next(v for n, v in syms.values() if n == 'mod_%s_led_idx_data' % name)
    _, regions, sid = next(e for e in struct.iter_unpack('<3I', led) if e[0] == 0)
    out = []
    for i in range(regions):
        lux_from, lux_to, _, _, n, cct_sid = struct.unpack_from('<4f2I', syms[sid][1], 24 * i)
        cct = syms[cct_sid][1]
        size = len(cct) // n
        ranges = []
        for j in range(n):
            v = struct.unpack_from('<%df' % (2 + floats), cct, size * j)
            ranges.append((v[0], v[1], v[2:]))
        out.append((lux_from, lux_to, ranges))
    return out


def symbols_v1(data):
    """{id: (name, bytes)} of a V1.x file (8-byte fields: chromatix.py)"""
    table, count = struct.unpack_from('<II', data, 0x98)
    sections = {}
    for i in range(count):
        index, offset, size = struct.unpack_from('<QQQ', data, table + 24 * i)
        sections[index] = (offset, size)
    sym_off, sym_size = sections[0]
    pool = sections[1][0]
    syms = {}
    for at in range(sym_off, sym_off + sym_size - 0x47, 0x48):
        sid = struct.unpack_from('<Q', data, at)[0]
        name = data[at + 8:at + 48].split(b'\0')[0].decode('latin1')
        _, _, offset, size = struct.unpack_from('<IIQQ', data, at + 48)
        syms[sid] = (name, data[pool + offset:pool + offset + size])
    return syms


def module_v1(syms, name, instance, floats):
    """as module(), of a V1.x file: the data group of the module's INSTANCE (cc13_ipe, lsc34_ife)"""
    header = next(v for n, v in syms.values() if n == instance)
    words = struct.unpack('<%dI' % (len(header) // 4), header)
    # the symbols the instance names: ids among its words that are the module's own data
    refs = sorted(w for w in words if w in syms and syms[w][0].startswith('mod_%s_' % name))
    if not refs:
        refs = sorted(w for w in words[::2] if w in syms and w > 0x100)
    led_sid = min(sid for sid, (n, _) in syms.items() if n == 'mod_%s_led_idx_data' % name and sid > refs[0])
    led = syms[led_sid][1]
    flash = [struct.unpack_from('<QQQ', led, at) for at in range(0, len(led) - 23, 24)]
    _, regions, sid = next(e for e in flash if e[0] == 0)
    out = []
    for i in range(regions):
        # { lux index from, to, gain from, to, ranges, symbol }, each in 8 bytes
        lux_from, _, lux_to, _, _, _, _, _, n, _, cct_sid, _ = struct.unpack_from('<fIfIfIfIIIII', syms[sid][1], 48 * i)
        cct = syms[cct_sid][1]
        size = len(cct) // n
        ranges = []
        for j in range(n):
            cct_from = struct.unpack_from('<f', cct, size * j)[0]
            cct_to = struct.unpack_from('<f', cct, size * j + 8)[0]
            if floats == 4 * GRID:
                # the four grids, each followed by a float of padding
                v = sum((struct.unpack_from('<%df' % GRID, cct, size * j + 16 + 4 * (GRID + 1) * c) for c in range(4)), ())
            else:
                v = struct.unpack_from('<%df' % floats, cct, size * j + 16)
            ranges.append((cct_from, cct_to, v))
        out.append((lux_from, lux_to, ranges))
    return out


def ghawb_tables(d):
    """[(brightness from, to, [(CCT from, CCT to, matrix)])] of Google's white balance tuning: its first four"""
    def matrix(m):
        return all(abs(sum(m[3 * r:3 * r + 3]) - 1) < 0.03 for r in range(3)) and all(0.8 < m[i] < 3 for i in (0, 4, 8))
    out, at = [], 0
    while at < len(d) - 68 and len(out) < 4:
        a, b, n = struct.unpack_from('<3I', d, at)
        if 0 < n <= 8 and a < 5000 and b < 5000 and a >= b:
            recs = []
            for k in range(n):
                p = at + 12 + 56 * k
                hi, lo = struct.unpack_from('<2I', d, p)
                m = struct.unpack_from('<9f', d, p + 8)
                if not (1000 <= lo <= hi <= 20000 and matrix(m) and struct.unpack_from('<3f', d, p + 44) == (0, 0, 0)):
                    break
                recs.append((lo, hi, m))
            if len(recs) == n:
                out.append((a, b, recs))
                at += 12 + 56 * n
                continue
        at += 4
    if len(out) < 4:
        sys.exit('camtuning.py: no colour matrices found in the Google tuning')
    return out


def ghawb_white(d):
    """Google's daylight white point (R/G, B/G at 5500 K): the first { 5500, R/G, B/G } of the tuning"""
    for at in range(0, len(d) - 12, 4):
        k, rg, bg = struct.unpack_from('<Iff', d, at)
        if k == 5500 and 0.3 < rg < 0.8 and 0.4 < bg < 0.9:
            return rg, bg
    sys.exit('camtuning.py: no daylight white point in the Google tuning')


def ccm_from_google(d, lux_ranges):
    """the colour matrix tree: Google's tables onto the Chromatix file's light ranges (see --google above)"""
    tables = ghawb_tables(d)
    chosen = [tables[0], tables[2], tables[3]][:len(lux_ranges)]
    out = []
    for (lux_from, lux_to), (_, _, recs) in zip(lux_ranges, chosen):
        recs = sorted(recs, key=lambda r: r[0])
        ranges = []
        for i, (lo, hi, m) in enumerate(recs):
            if ranges and ranges[-1][2] == m:
                ranges[-1] = (ranges[-1][0], hi, m)        # (the same matrix over two ranges: one)
                continue
            ranges.append((lo, hi, m))
        # Google's overlaps (one range's end above the next one's start) become the gaps blended across
        for i in range(len(ranges) - 1):
            lo, hi, m = ranges[i]
            nlo, nhi, nm = ranges[i + 1]
            if hi > nlo:
                ranges[i], ranges[i + 1] = (lo, nlo, m), (hi, nhi, nm)
        out.append((lux_from, lux_to, ranges))
    return out


def anchored(refs, white):
    """the reference lights moved, as factors in R/G and B/G, to pass through WHITE at 5500 K"""
    if not refs:
        return refs
    import math
    at = sorted(refs, key=lambda r: r[2])
    lo = max((r for r in at if r[2] <= 5500), key=lambda r: r[2])
    hi = min((r for r in at if r[2] >= 5500), key=lambda r: r[2])
    t = 0 if hi[2] == lo[2] else (5500 - lo[2]) / (hi[2] - lo[2])
    rg = math.exp(math.log(lo[0]) + t * (math.log(hi[0]) - math.log(lo[0])))
    bg = math.exp(math.log(lo[1]) + t * (math.log(hi[1]) - math.log(lo[1])))
    return [(r * white[0] / rg, b * white[1] / bg, cct) for r, b, cct in refs]


# the colour temperature each of the ten reference lights picks the tables by (see above)
REFERENCE_CCTS = (10000, 7500, 6500, 5000, 4150, 4000, 3800, 2850, 2300, 1900)


def references(syms, wide=False):
    """[(R/G, B/G, CCT)] of the AWB's reference lights, or [] where they are not the ten known (WIDE: a V1.x file's,
    every field in 8 bytes; the Pixel 4a's give some lights twice -- 10000 K as D75, U30 as TL84, a candle as horizon)"""
    v = next((v for n, v in syms.values() if n == 'refPtV1'), None)
    if v is None:
        return []
    f = struct.unpack('<%df' % (len(v) // 4), v)
    if wide:
        f = f[::2]
    points = [(f[i], f[i + 1]) for i in range(6, len(f) - 1, 2) if f[i] > 0 and f[i + 1] > 0]
    if len(points) != len(REFERENCE_CCTS):
        return []
    return [(rg, bg, cct) for (rg, bg), cct in zip(points, REFERENCE_CCTS)]


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    data = open(sys.argv[1], 'rb').read()
    if not data.startswith(b'QTI Chromatix Header'):
        sys.exit('camtuning.py: not a tuning file of the kind known here')
    if b'Parameter Parser V3.0.1' in data[:0x60]:
        syms = symbols(data)
        ccm = module(syms, 'cc13', 9)
        lsc = module(syms, 'lsc34', 4 * GRID)
    elif b'Parameter Parser V1.' in data[:0x60]:
        syms = symbols_v1(data)
        ccm = module_v1(syms, 'cc13', 'cc13_ipe', 9)
        lsc = module_v1(syms, 'lsc34', 'lsc34_ife', 4 * GRID)
    else:
        sys.exit('camtuning.py: not a tuning file of the kind known here')
    refs = references(syms, wide=b'Parameter Parser V1.' in data[:0x60])
    if '--google' in sys.argv:
        google = open(sys.argv[sys.argv.index('--google') + 1], 'rb').read()
        ccm = ccm_from_google(google, [(lux_from, lux_to) for lux_from, lux_to, _ in ccm])
        refs = anchored(refs, ghawb_white(google))

    for what, tree in (('colour matrix', ccm), ('lens shading', lsc)):
        for lux_from, lux_to, ranges in tree:
            for cct_from, cct_to, v in ranges:
                if what == 'colour matrix':
                    shown = ' '.join('%.3f' % x for x in v)
                else:
                    corners = [v[c * GRID] for c in range(4)]
                    shown = 'corner gains R %.2f Gr %.2f Gb %.2f B %.2f' % tuple(corners)
                print('%-13s lux index %4.0f-%-4.0f CCT %5.0f-%-5.0f %s' % (what, lux_from, lux_to, cct_from, cct_to, shown))
    for rg, bg, cct in refs:
        print('reference light R/G %.3f B/G %.3f, tables of %.0f K' % (rg, bg, cct))
    if sys.argv[2] == '-':
        return

    out = bytearray(b'RWCISP02')
    for tree in (ccm, lsc):
        out += struct.pack('<I', len(tree))
        for lux_from, lux_to, ranges in tree:
            out += struct.pack('<2fI', lux_from, lux_to, len(ranges))
            for cct_from, cct_to, v in ranges:
                out += struct.pack('<2f%df' % len(v), cct_from, cct_to, *v)
    out += struct.pack('<I', len(refs))
    for ref in refs:
        out += struct.pack('<3f', *ref)
    open(sys.argv[2], 'wb').write(out)


main()
