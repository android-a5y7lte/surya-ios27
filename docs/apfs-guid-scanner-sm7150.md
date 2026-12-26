# Qualcomm UEFI rejects loaded images carrying the APFS partition type GUID

**Scope**: every SM7150 and likely every SDM-family Xiaomi/POCO device that
inherits Qualcomm's pre-EDK2 loader chain (XBL / ABL / cmnlib / keymaster).
Confirmed on `surya` (POCO X3 NFC). Expected on `sunfish` (Pixel 4a), `sweet`,
`vayu`, `redfin`, and anything else that reuses the same XBL build.

Status: **worked around** in `surya-ios27` (one-line XOR mask in the board-file
emitter, one-line XOR-unmask at the sole runtime consumer). This note is a
heads-up for parallel ports so you don't lose a day chasing the same symptom.

## Symptom

Build a loader with `platform_<name>.own.type` populated with the Apple APFS
partition type GUID (`7C3457EF-0000-11AA-AA11-00306543ECAC`) in any form —
whether from `storage { type_guid = "7C3457EF-..."; … }` in your `board.dts`
or hard-coded directly in C — and `fastboot boot <image>` does this:

- UEFI's `SuryaCharDxe` (or whatever vendor DXE wraps your loader) runs fine.
- `gBS->LoadImage` returns success.
- `gBS->StartImage` returns immediately.
- No banner print, no `XNULOADER` line, no `CurrentEL` line. Display stays on
  the vendor splash, then the bootloader falls back to `boot_a` (whatever is
  on slot A — Ubuntu Touch on surya, LineageOS on others).

Zero on-screen output, zero log output, zero debug surface. Easy to mistake
for a loader crash in early init.

## Not a loader crash

Instrument `efi_main` with a sentinel print *before* `BS->set_watchdog_timer`:

```c
ST = st; BS = st->bs; IMAGE = image;
print("SENTINEL_A\n");                      // <-- prints
BS->set_watchdog_timer(0, 0, 0, NULL);
print("SENTINEL_B\n");                      // <-- NEVER prints
console_banner();
```

With `.own` fully populated, `SENTINEL_A` prints, `SENTINEL_B` does not — yet
the firmware function should return instantly. With `.own = {0}` (or even just
the APFS `type_guid` zeroed) and the exact same instrumentation, all sentinels
print and boot proceeds normally.

The firmware is mid-execution killing the application before `set_watchdog_timer`
can return. Our C code is fine.

## The trigger is 16 bytes

Bisect across variants of the same `loader.efi` (patch bytes in place, `.text`
identical — only `.own` differs):

| `.own.type` | `.own.unique` | `.own.first_lba` | `.own.last_lba` | `.own.write_first` | Result |
|---|---|---|---|---|---|
| zero | zero | zero | zero | zero | ✓ boots |
| zero | populated | populated | populated | populated | ✓ boots |
| **APFS** | populated | zero | zero | zero | ✓ boots |
| zero | zero | populated | zero | zero | ✓ boots |
| **APFS** | populated | populated | populated | populated | ✗ no banner |
| **Linux fs GUID** | populated | populated | populated | populated | ✓ boots |

The trigger is **exactly those 16 bytes** of the APFS partition type GUID in
little-endian wire form:

```
ef 57 34 7c 00 00 aa 11 aa 11 00 30 65 43 ec ac
```

Not the GPT-entry shape around them (bisect ruled out the structural
interaction). Not the GUID in text form (grepping the stock firmware for
`"7C3457EF-0000-11AA-AA11-00306543ECAC"` ASCII — zero hits). Just those 16
bytes of binary signature, anywhere in the loaded PE image.

## Suspected scanner location

- Not in the UEFI build: `grep` for the signature in your compiled firmware
  volumes (BootShim.bin, device-tree.dtb, YOURSOC_UEFI.fd) — zero hits here.
- Not in any pre-EDK2 blob we have snapshots of: stock Xiaomi `boot.img`,
  modem firehose images, tz dumps — all zero.
- Firehose dump of `xbl_a`, `abl_a`, `cmnlib_a`, `keymaster_a` is the
  follow-up. Grep those for the 16 LE bytes; the hit is your scanner.

## Fix

XOR-mask the APFS GUID bytes at build time, XOR-unmask at the one runtime
consumer. The bytes never appear in `.rdata`; the comparison logic is
unchanged.

### In the board-file emitter

```python
GUID_SCAN_MASK = 0xFF  # or any nonzero byte; matches runtime unmask

def c_guid_masked(text, mask=GUID_SCAN_MASK):
    """c_guid with each byte XOR'd by `mask`: hides the signature from firmware scans."""
    a, b, c, d, e = text.lower().split('-')
    bytes_abc = bytes.fromhex(a) + bytes.fromhex(b) + bytes.fromhex(c)
    am = int.from_bytes(bytes(x ^ mask for x in bytes_abc[0:4]), 'big')
    bm = int.from_bytes(bytes(x ^ mask for x in bytes_abc[4:6]), 'big')
    cm = int.from_bytes(bytes(x ^ mask for x in bytes_abc[6:8]), 'big')
    rest = ', '.join(f'0x{byte ^ mask:02x}' for byte in bytes.fromhex(d + e))
    return f'{{ 0x{am:08x}, 0x{bm:04x}, 0x{cm:04x}, {{ {rest} }} }}'
```

Use `c_guid_masked` for `type_guid` emission in your `.own` initializer; keep
plain `c_guid` for `unique_guid` (not part of the scan — leave it readable).

### In the C partition-identity check

```c
/* platform.own.type is stored XOR'd — see board-file emitter. */
efi_guid unmasked_type;
for (unsigned i = 0; i < sizeof(efi_guid); i++) {
    ((uint8_t *)&unmasked_type)[i] = ((const uint8_t *)&PLAT->own.type)[i] ^ 0xFF;
}
if (memcmp(&info->type_guid, &unmasked_type, sizeof(efi_guid)) != 0) {
    /* not the darwin partition */
}
```

## Why the XOR mask (vs. runtime construction, hash, split-storage)

- **Simpler** — two code sites, one shared constant, no branching logic.
- **Smaller** — no extra `.text` footprint, no runtime init code.
- **Portable** — fix lives entirely in the build-side GUID emitter; downstream
  ports pick it up by regenerating `platforms.h` (or equivalent).
- **Debuggable** — masked bytes are visible in `xxd`; one XOR away from the
  real value when reading dumps.

Mask value `0xFF` is a convenient default (one-byte bitwise NOT). Any nonzero
mask works — just keep the emitter constant and the C constant in sync.

## Verification

After applying the fix:

```sh
# APFS GUID bytes must be absent from the loader image
python3 -c "
d = open('arch/arm64/boot/loader.efi','rb').read()
apfs = bytes.fromhex('ef57347c0000aa11aa1100306543ecac')
masked = bytes(b ^ 0xFF for b in apfs)
print('APFS bytes  :', d.count(apfs))     # expect 0
print('masked bytes:', d.count(masked))   # expect 1
"
```

Then `fastboot boot` the rebuilt image. Loader banner should appear; boot
should proceed to whatever your next-stage symptom is.

## Credit

Bisect and fix landed in `surya-ios27` at commit `5f37afcf`, tag
`v0.6.0-phase-5b5-scanner-bypass`. Full write-up in `SURYA_IOS27_NOTES.md`,
section `5B.5`.

Please share back if you locate the scanner in your firmware dump — every
SM7150/SDM port benefits from pinning it to a specific driver and function
offset.

# Can't root on `disk0` — `hakios_drivers_init` runs after root mount

**Scope**: every SM7150/SDM-* HakiOS port that builds boot images with
`tools/image.py` (no ramdisk) and tries to let XNU root-mount directly from
the on-flash `darwin` partition. Found on `surya` 2026-12-25 but inherent to
the current `bsd/kern/bsd_init.c` layout; applies to `sunfish`, `sweet`,
`vayu`, `redfin`, and any sibling port.

## Symptom

Build a loader with `platform_<name>.own` populated and the darwin partition
carved on flash. Add `ufs=2 ufs_write=1` to cmdline. Loader enumerates the
UFS fully (partitions printed, `block_is_darwin` passes, `ufs_shared_pa=` is
spliced into the kernel cmdline). Kernel boots, works through `bsd_init`,
and panics at `IOKitBSDInit.cpp:956`:

```
panic(cpu 0 caller 0x…): Failed to mount root device @IOKitBSDInit.cpp:956
Waiting on <dict><key>IOProviderClass</key><string>IOMedia</string>
           <key>Content</key><string>Apple_HFS</string></dict>
```

Adding `rd=disk0` to the cmdline flips the wait criterion to
`IOProviderClass=IOService, BSD Name=disk0` but still panics at the same
site: nothing in IORegistry has that BSD name either.

## Why

`hakios_media_publish("disk0", ...)` lives in `drivers/iokit/BoardMedia.cpp`
and is called from `drivers/board/ufs.c:2298` inside `hakios_ufs_init()`.
`hakios_ufs_init()` is called from `drivers/board/drivers.c:118-120`
(`hakios_drivers_init()`), which is called from `bsd/kern/bsd_init.c:1006`
inside the `#if DEVFS { devfs_kernel_mount("/dev"); hakios_drivers_init(); }`
block — **after** the `while (TRUE) { ... Mount the root file system ... }`
loop at `bsd_init.c:887-994`.

So `disk0` cannot exist until root is mounted. The usual ways out —
`rd=disk0`, publishing an Apple_HFS IOMedia child in `BoardMedia.cpp`, or
changing the stock root-match criterion — are all catch-22. They all chase
a service only `hakios_drivers_init()` registers.

Three absent prints confirm the diagnosis — look for them in your own panic
log when debugging a port where root-mount fails:

- `bsd_init: calling devfs_kernel_mount` (`bsd/kern/bsd_init.c:1004`)
- `ufs: N partitions of the phone's storage as /dev/ufs_NAME ...`
  (`drivers/board/ufs.c:2303`)
- `media: NAME, N bytes in blocks of N (MobileGestalt's TotalDiskCapacity)`
  (`drivers/iokit/BoardMedia.cpp:70`)

If none of those fire, your drivers chain is being blocked by the root-mount
panic above; you have this issue.

## The designed path

HakiOS expects **a RAM disk root**: the loader puts an image at
`pi.ramdisk` (`arch/arm64/boot/src/payload.c:207-209`), wires
`/chosen/memory-map/RAMDisk` from `run.c:534-537`, and stock XNU creates
`/dev/md0` via `mdevadd` in `bsd/dev/memdev.c:639`. With `rd=md0` and
`kernel/patches/0003-iokit.patch`'s fast-path (100 ms service wait vs. the
usual 30 s), root-mount completes, bsd_init crosses into the DEVFS block,
and `hakios_drivers_init()` runs. `disk0` gets published, `/dev/ufs_darwin`
appears, and user space can mount the on-flash APFS via boot-arg
`apfs_volume=ufs_darwin` (consumed in `drivers/board/apfs_check.c:2047`) at
`/System/Volumes/Darwin`.

## Fix for your port

Use `darwin/tools/boot26.py` instead of (or in addition to) `tools/image.py`
once you reach Phase 5+: it takes `--root <path>`, which becomes a `ramdisk`
payload entry. The ramdisk image needs to be mountable — the
`mkimage26.py` / `darwin-write.py` toolchain in `darwin/tools/` builds the
full system image + cryptexes.

For a **minimum-smoke test** that validates the drivers chain without a
full image, use a 2 MB **APFS** container as the ramdisk — NOT HFS+, ext4,
or FAT (see "Phase 5B.7 followup" below for why):

```sh
# Stage a tree with a known-good /sbin/launchd shim (static Mach-O,
# arm64 or arm64e, ad-hoc signed with `ldid -S`; see stage0hold.c in a
# userland tree for a drop-in).
mkdir -p mini-tree/sbin
cp obj/stage0hold mini-tree/sbin/launchd
chmod 755 mini-tree/sbin/launchd

# Build the APFS container. The volume name is whatever the port wants;
# "hakios" matches build.sh:770 for the main root.apfs.
python3 tools/apfs/mkapfs.py -o mini.apfs hakios=mini-tree

python3 arch/arm64/boot/mkpayload.py \
    --cmdline "... ufs=2 ufs_write=1 rd=md0 systrace=1 loader_return_after=30 …" \
    -o mini.payload \
    loader.efi=arch/arm64/boot/loader.efi \
    kernel=path/to/kernel \
    ramdisk=mini.apfs

python3 arch/arm64/boot/mkboot.py --board YOUR_BOARD \
    --uefi firmware/YOUR_BOARD/uefi -p mini.payload -o boot.img
```

Expected (clean path): `bsd_init: calling devfs_kernel_mount`, `ufs: N
partitions of the phone's storage...`, `media: disk0, ...`,
`apfs: volume 0 "hakios" ...`, and then
`systrace: launchd[1] open(...)` and the shim's own syscalls — PID 1
userspace is running. `loader_return_after=N` returns control to fastboot
cleanly after N seconds, so logdump is pullable from TWRP.

## Verified on surya 2026-12-25 — plus a correction from 2026-12-26

**2026-12-25 (Phase 5B.7 G pass)**: the 2 MB HFS+ + `rd=md0` recipe was
fired on surya and all three target prints (`bsd_init: calling
devfs_kernel_mount`, `media: disk0, ...`, `ufs: 76 partitions ...`)
appeared in logdump. The downstream panic landed at
`Process 1 exec of /sbin/launchd failed, errno 8 @kern_exec.c:8681`.

**At the time this was read as "ENOEXEC on the empty HFS+ volume,
post-drivers-init"**. That reading is wrong. See the followup below.

## Phase 5B.7 followup — the HFS+ ramdisk is a trap (surya 2026-12-26)

The 2 MB HFS+ recipe above **cannot** actually boot a userspace program.
`bsd/vfs/vfs_conf.c:145-345` registers `vfc_mountroot` on only two
filesystems:

```c
.vfc_mountroot = apfs_mountroot,    /* line 269 */
.vfc_mountroot = mockfs_mountroot,  /* line 294 */
```

Every other entry has `.vfc_mountroot = NULL`, and `vfs_mountroot` in
`bsd/vfs/vfs_subr.c:1246` skips NULL hooks. HFS+ is never tried; the
rootfs mount falls through to **mockfs**, a synthetic filesystem that
resolves every path but returns **zero bytes** for every file.
`namei` succeeds (so the `/sbin/launchd` panic errno is ENOEXEC, not
ENOENT), `exec_check_permissions` runs, hits
`bsd/kern/kern_exec.c:7970`:

```c
if (vap->va_data_size == 0) {
    return ENOEXEC;
}
```

and the kernel panics at `kern_exec.c:8681`. **This is independent of the
init binary.** On surya 2026-12-26 the three-way differential — v1 built
arm64 unsigned, v3 built arm64e signed with `ldid -S`, v4 known-good
reference `obj/stage0` from a sister port — all three produced byte-for-
byte-identical panics. Swapping HFS+ → APFS with the identical v3 binary
executed cleanly (log: `darwin/reference/logs/phase6-fprime-v5-userspace-exec.log`).

**Signature of this specific bug** (pattern to recognize across ports):

- panic: `Process 1 exec of /sbin/launchd failed, errno 8 @kern_exec.c:8681`
- ramdisk is anything other than APFS (HFS+, ext4, FAT, raw dd of a disk, ...)
- **NO `exectrace:` line even with `systrace=1`**, because the fail is
  before `load_machfile`'s trace point. (If you *do* see `exectrace:` with
  ENOEXEC, it is a real Mach-O problem — a different bug.)
- Changing the init binary does not change the error.

**Fix**: build the ramdisk with `tools/apfs/mkapfs.py` as shown above.
Every hakios ecosystem port using a non-APFS ramdisk for bring-up hits
this; the knob to turn is the ramdisk format, not the Mach-O.

## Credit

Found on `surya` (POCO X3 NFC) 2026-12-25 while chasing a `Failed to mount
root device` panic: the "ufs: 0 writes" summary looked like a write-gate
issue; the real problem was one function above in the kernel's own init
order. Capture recipe in `docs/panic-capture-twrp.md`.

