# State for resume — Phase 5B.7 ramdisk-placement debug

**Date parked:** 2026-12-25 evening
**Phone state:** last-known state varies; see §3. No persistent flashes this session.
**Headline:** Option 1 (rd=disk0) proven structurally impossible on this architecture. Option G (minimum HFS+ ramdisk + rd=md0) was built and fired twice — **the loader crashes before flushing its log on both fires**, meaning the ramdisk-placement code at `arch/arm64/boot/src/run.c:81-143` is faulting in a way that short-circuits `write_logs`. Needs diagnosis before the next fire.

---

## 1. Session at a glance

1. Resumed from prior park. Pulled the Dec 22 ufs_write=1 panic log via TWRP+dd (the hakios `--usb` recovery loader doesn't come up on surya — see task 6 below). Panic string: `Failed to mount root device @IOKitBSDInit.cpp:956`. State-file open questions #1 and #5 now answered.

2. Discovered the Dec 22 panic log's "ufs: 0 writes into darwin" was a **red herring** — those are kernel-driven counters, not a loader-side guard; zero of each means the kernel never attempted a write because it never mounted.

3. Verified **Option 1 (rd=disk0)** is viable in stock XNU (IOKitBSDInit.cpp:737-890 `rd=NAME → IOBSDNameMatching`, confirmed in local checkout at `/home/jimmy/xnu-12377-hakios/`). Fired a build with `rd=disk0` → match dict flipped from `Content=Apple_HFS` to `BSD Name=disk0`, but same panic (nothing publishes disk0 yet).

4. Added **ufs=2** to the cmdline so the loader would splice `ufs_shared_pa=0x...` into kernel args. Loader-side UFS came up fully (10 firmware tables, 6 units, 76 partitions, `block_is_darwin` passes with `LBA 24877052..30119930 of unit 0`). Kernel still panicked with `BSD Name=disk0` wait.

5. **Root cause (Phase 5B.7 finding):** `hakios_media_publish("disk0", ...)` is only called from `drivers/board/ufs.c:2298` inside `hakios_ufs_init()`, which is called from `drivers/board/drivers.c:118-120` via `hakios_drivers_init()`, which is called from `bsd/kern/bsd_init.c:1006` **inside the `#if DEVFS` block after the root-mount `while(TRUE)` loop at bsd_init.c:887-994**. The entire HakiOS drivers chain (UFS, input, net, adreno, backlight, etc.) is unreachable on surya today because we panic before devfs_kernel_mount. Options 1, 2, 3 all chase a service that only post-mount code publishes.

6. Chose **Option G** (minimum HFS+ ramdisk + `rd=md0`) to validate the whole post-root-mount chain in one experiment. Built but fired → no new logdump. See §3.

---

## 2. Artifacts

### Scratchpad — session-local, will be lost on reboot/cleanup

- `/tmp/claude-1000/s/505494710215/scratchpad/opt1-rebuild/loader.efi` — 102912 B, sha256 `402b3f2bd520c24e2aef6f2e4a994961095c5b554a1c8eaf6c6049119a06b90f`. Extracted from the committed Phase 5B.5 `surya.payload`.
- `/tmp/claude-1000/s/505494710215/scratchpad/opt1-rebuild/kernel` — 20626512 B, sha256 `52d3614c2f26a043671e7c00852d7fc79beeb1f4e817cb46d23e5aa9598fb013`. Extracted, same source.
- `/tmp/claude-1000/s/505494710215/scratchpad/opt1-rebuild/mini-hfs.img` — 2 MB HFS+ volume "G", built with `mkfs.hfsplus -v G`. Magic `H+` at 0x400.
- `/tmp/claude-1000/s/505494710215/scratchpad/opt1-rebuild/rd-md0.payload` — 22826976 B, contains loader.efi + kernel + ramdisk + cmdline.
- `/tmp/claude-1000/s/505494710215/scratchpad/opt1-rebuild/boot-rd-md0.img` — 14321664 B, sha256 `9c68356614f47b0296d66f826da45b15ec800ee2f0ca0f676c39c40db1cc3f76`. Gzip-compressed payload wrapped in Android boot-image.
- `/tmp/claude-1000/s/505494710215/scratchpad/opt1-rebuild/boot-rd-disk0-ufs2.img` — the ufs=2 variant that DID flush a log.
- `/tmp/claude-1000/s/505494710215/scratchpad/paniclog/logdump-{5b6,opt1,opt1-ufs2,rd-md0}.bin` — four pulled logdump copies. **Important:** `logdump-rd-md0.bin` is byte-identical to `logdump-opt1-ufs2.bin` (sha `7c14a427...`), confirming the G fire didn't write a new log.

### Cmdline used for the G build

```
bootcpu=7 vtimer_intid=19 panel_autorefresh=1 gpu=0 metal=0 wifi=0 adsp=0 sound=0 cam=0 touchscreen=0 buttons=0 battery=0 launchd_unsecure_cache=1 loader_return_after=0 bt=0 ufs=2 ufs_write=1 cpus=1 -v systrace=1 cpufreq=0 ddr=0 haptic=0 sensors=0 backlight=0 rd=md0
```

### To rebuild the G artifacts from scratch

```bash
SP=/tmp/claude-1000/s/.../scratchpad/opt1-rebuild
mkdir -p "$SP"
python3 - "$SP" <<'PY'
import struct, sys, pathlib
sp = pathlib.Path(sys.argv[1])
data = pathlib.Path('/home/jimmy/surya-ios27/build/images/surya/surya.payload').read_bytes()
off = 8
end = 8 + struct.unpack('<II', data[:8])[1]
while off < end - 24:
    name, elen, _ = struct.unpack_from('<16sII', data, off)
    name = name.rstrip(b'\x00').decode()
    if not name: break
    off += 24
    (sp / name).write_bytes(data[off:off+elen])
    off += elen + (-elen) % 16
PY
dd if=/dev/zero of="$SP"/mini-hfs.img bs=1024 count=2048
mkfs.hfsplus -v G "$SP"/mini-hfs.img

NEW_CMDLINE='bootcpu=7 vtimer_intid=19 panel_autorefresh=1 gpu=0 metal=0 wifi=0 adsp=0 sound=0 cam=0 touchscreen=0 buttons=0 battery=0 launchd_unsecure_cache=1 loader_return_after=0 bt=0 ufs=2 ufs_write=1 cpus=1 -v systrace=1 cpufreq=0 ddr=0 haptic=0 sensors=0 backlight=0 rd=md0'
cd "$SP"
python3 /home/jimmy/surya-ios27/arch/arm64/boot/mkpayload.py --cmdline "$NEW_CMDLINE" \
    -o rd-md0.payload loader.efi=./loader.efi kernel=./kernel ramdisk=./mini-hfs.img
python3 /home/jimmy/surya-ios27/arch/arm64/boot/mkboot.py --board surya \
    --uefi /home/jimmy/surya-ios27/firmware/surya/uefi -p rd-md0.payload -o boot-rd-md0.img
```

---

## 3. What happened on the G fires

### Fire 1 (user-initiated)

User fired `boot-rd-md0.img`, reported "phone off bus — ready to pull", I ran TWRP+dd+pull → pulled file sha256 `7c14a427...` **byte-identical** to the preceding ufs=2 fire. Logdump was not rewritten.

### Fire 2 (Claude-initiated, instrumented)

`fastboot -v boot boot-rd-md0.img` → `Sending 'boot.img' (13986 KB) OKAY [0.330s]` + `Booting OKAY [5.094s]`. Bus states captured:

- t+2s: phone **still visible** as stock fastboot (`c585ec4a`, VID/PID `18d1:d00d`). Normal — bootloader hasn't jumped yet.
- t+5s..t+60s: off bus.

A background bus-poll `b19er61tm` was running out to t+120s when this snapshot was written. Phone status at park: **unknown** — either still off-bus (watchdog-reset limbo) or returned to stock fastboot. Check with `fastboot devices` on resume.

### Diagnosis

Loader crashes before reaching any `write_logs` flush site. The only functional change between the rd=disk0+ufs=2 fire (which DID flush) and the rd=md0+ramdisk fire (which did NOT) is the **ramdisk payload entry**. Code of interest:

```c
// arch/arm64/boot/src/run.c:81-143
uint64_t kern_lo = vm_lo + slide, kern_hi = (vm_hi + slide + PAGE_SIZE_MAX - 1) & ~(PAGE_SIZE_MAX - 1);
// The ramdisk must sit inside the kernel's static mapping, i.e. below topOfKernelData.
uint64_t rd_pa = kern_hi;
uint64_t rd_size = (pi.ramdisk_size + PAGE_SIZE_MAX - 1) & ~(PAGE_SIZE_MAX - 1);
// ...
if (rd_size != 0) {
    memset((void *)rd_pa, 0, rd_size);         // <-- likely faults here
    memcpy((void *)rd_pa, pi.ramdisk, pi.ramdisk_size);
    print("ramdisk at pa %x size %x\n", rd_pa, rd_size);
}
```

**Hypothesis**: `rd_pa = kern_hi` falls outside any region UEFI has made writable by the loader on this hardware. On QEMU / a HakiOS board, the UEFI's memory map grants the whole kernel-static region; on surya's stock Qualcomm UEFI (which `kern_hi` is relative to), that region may be marked as EFI_RUNTIME_CODE or similar and not memsettable. The memcpy would fault, the exception handler would panic the loader before any flush can run.

**Alternative hypothesis**: `kern_hi + rd_size` extends past the physical RAM given to the window, so the memset fails silently or walks off memory. `run.c:121` does check `win_size < top - phys_base + 0x4000000ULL` but `top` is computed from `rd1_size` or `rd_size + dt + ba`, so a too-big ramdisk would be caught early with "not enough contiguous RAM" print — but that message also lives in the loader log that never got flushed. Still worth suspecting.

### Next diagnostic steps (for resume)

1. Rebuild the G image but with a **tiny** ramdisk (say 4 KB, zero-filled — not even a real filesystem): if it still doesn't flush, the issue is the ramdisk-placement memcpy itself, not the image shape. If it does flush and shows the "ramdisk at pa X size X" print, we learned the placement works for tiny images and the 2 MB specifically blew past something.
2. Try **`rdres`** instead (payload flag that says "ramdisk is already at the resident address", used by QEMU) — bypasses the memcpy and uses the pre-placed buffer. mkpayload has `--rdres SIZE`; the value is the hex size. Requires the ramdisk bytes to already be in memory at the resident address, which is QEMU-only. Not directly useful on surya but tells us if the issue is memcpy vs. layout.
3. Inspect `rd_pa` vs. UEFI memory map. The loader's `window.c` picks `win_base` via `choose_window(&pi)`. `win_size` tells us the max usable region. Our ramdisk adds only 2 MB on top of a 20 MB kernel — far below the 64 MB cap (`0x4000000`). Unlikely to be the issue, but worth printing.
4. If (1) shows tiny works, (2) is noop, binary-search ramdisk size (1 MB, 4 MB, 8 MB...) to find the limit.

---

## 4. Documentation updates (committed this session)

- `SURYA_IOS27_NOTES.md` — new Phase 5B.6 (panic capture + red-herring debunk) and Phase 5B.7 (ordering trap + staged G experiment).
- `docs/apfs-guid-scanner-sm7150.md` — new section "Can't root on `disk0` — `hakios_drivers_init` runs after root mount", cross-pollination to sunfish/sweet/vayu/redfin/anyone else using `tools/image.py` without a ramdisk.
- `docs/panic-capture-twrp.md` — new file, the TWRP+dd procedure for recovering logdump when the hakios `--usb` recovery loader isn't working.

---

## 5. Open items

- **Task 6** (pending): hakios `--usb` loader doesn't advertise USB endpoint on surya. Deferred. Make it work later for proper `oem read logdump` support.
- **Task 10** (in_progress): the G experiment is stuck on ramdisk-placement; diagnosis above. Once G works, the designed path is Phase 6 with the full `darwin/tools/boot26.py` pipeline.
- **Reference port question** (unresolved): user mentioned `danstronics/ios27-s9plus-exynos` repo; my web search didn't surface it. Asked for Reddit/GitHub URL to verify; still awaiting.

---

## 6. Resume command sequence

```bash
# [ON PC: fastboot]
fastboot devices                          # see what state phone is in
```

If phone's lost or still off-bus: hold Power ~10s then Vol-Down + Power to force into stock fastboot.

Then pick up at §3's diagnostic step 1: rebuild `boot-rd-md0.img` with a tiny (4 KB zero-filled) ramdisk and fire again. If it still fails to flush a log, the memcpy itself is faulting — go to diagnostic step 3 and print `rd_pa`/`win_base`/`win_size` from the loader by adding a print early in `run.c` before the memcpy.
