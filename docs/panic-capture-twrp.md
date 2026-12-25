# Panic capture on surya via TWRP + dd

How to recover a HakiOS kernel panic log from the `logdump` UFS partition when the device will not boot into the project's own USB-mode loader.

## When to use this

Pick this path when:

- A kernel run has written a panic log to the `logdump` partition via `logstore.c` (the `log: NNN bytes written to logdump (0), flushed (0)` print), and
- the project's own `boot-usb.img` recovery image is unavailable or does not come up as a USB endpoint (see Phase 5B.6 for the `--usb` loader regression that forced this pivot).

If `boot-usb.img` works, use `fastboot oem read logdump 0 8000` instead; it is a single command and does not require a third-party recovery.

## Prerequisites

- Phone in Xiaomi stock fastboot (`fastboot devices` lists it with VID/PID `18d1:d00d`).
- Bootloader unlocked (this port's working assumption; `fastboot boot` is refused on a locked surya).
- A community surya TWRP image on the PC. The confirmed-working build is `twrp-3.6.2_12-0-surya-26.06.img`. Verify the first eight bytes are `ANDROID!` before firing.
- `adb` and `fastboot` installed.

## Capture flow

```bash
# [ON PC: fastboot] — non-persistent RAM boot of TWRP
fastboot -v boot /path/to/twrp-3.6.2_12-0-surya-26.06.img
```

TWRP takes about 110 seconds to come up on surya (one full re-enumeration cycle plus the FBE unlock prompt). `fastboot boot` returns `OKAY` within 10 seconds — the extra ~100 seconds is TWRP initialising after the bootloader hands off. `adb wait-for-device` with a tight timeout will time out spuriously; wait for the device to appear as `recovery` under `adb devices` before continuing.

```bash
# [ON PC] — wait for TWRP's adb to surface (serial may differ)
until adb devices | grep -q "recovery$"; do sleep 2; done
adb devices
```

```bash
# [ON PHONE via adb/TWRP] — dd the first 32 KB (what logstore writes)
adb shell "dd if=/dev/block/by-name/logdump of=/tmp/logdump.bin bs=4096 count=8"
adb shell "md5sum /tmp/logdump.bin"
```

The `logdump` partition on surya is 64 MB (131072 sectors × 512), but `logstore.c` only writes 32768 bytes from block 0. Reading more just returns whatever was there before and wastes time.

```bash
# [ON PC] — pull to scratchpad
adb pull /tmp/logdump.bin /path/to/logdump-$(date +%Y%m%d).bin
sha256sum /path/to/logdump-$(date +%Y%m%d).bin
```

## Parsing

```bash
# Raw text (dots for non-printables)
tr -c '[:print:]\n' '.' < logdump-*.bin | less

# Just the strings table
strings -n 6 logdump-*.bin
```

Expected layout, loader-side then kernel-side, in this order:

1. Loader banner: `XNULOADER v3  |  UEFI recovery`, platform, device, image base.
2. Loader diagnostics: `payload entry '<name>' size <hex>`, watchdog state, USB probe.
3. Per-run counters near the end of the loader's part: `ufs: N writes into darwin, M bytes ...; K refused`.
4. Kernel capture: `== KERNEL LOG ==` section, then the XNU dmesg buffer with `[  NNN.NNN]:` timestamps.
5. Panic (if any): `--- panic buffer ---`, header with `panic(cpu N caller 0x...)`, boot args, model/ECID, kernel UUID, and a backtrace of LRs with FPs.
6. Terminator: `== END OF LOG ==`.

## A trap worth knowing

`logstore.c` writes from block 0 every run. If the last session wrote a long log (e.g. a full kernel capture with stackshot) and this session writes a short log (e.g. a USB recovery image with no kernel), the new short log overwrites only the first few hundred bytes of the partition, and the tail of the previous log remains visible past the new terminator. **The log is not the one you just produced if its start shows `payload entry 'usb' size 2` / `no kernel in payload` but its middle has a `== KERNEL LOG ==` section.** In that case the kernel section is from an earlier session. Disambiguate by reading the loader's banner at the very start.

## Clean exit

```bash
# [ON PC] — reboot phone back to stock fastboot
adb reboot bootloader
```

Non-persistent: nothing was flashed, only booted into RAM. The phone's installed recovery is unchanged.

## File provenance for the 5B.6 capture

The capture that confirmed the panic as `Failed to mount root device @IOKitBSDInit.cpp:956` is at `/tmp/claude-1000/s/505494710215/scratchpad/paniclog/logdump-5b6.bin` (sha256 `160c779bb53a264b7b72b205551a228ddaef776b150f872c6f74d8253abd96bf`, 32768 bytes). Scratchpad is session-local — copy it somewhere durable if this analysis will be revisited.
