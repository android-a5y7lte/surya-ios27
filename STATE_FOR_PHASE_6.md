# State for Phase 6 — first real darwin root

**Parked:** 2026-12-25 evening
**Landmark commit:** `33f6ed48` on `surya-ios27`, tag `v0.7.0-phase-5b7-rd-md0` (pushed to origin)
**Previous landmark:** `5f37afcf` (v0.6.0-phase-5b5-scanner-bypass — APFS GUID scanner defeated)

---

## 1. What is proven

All three target prints present in `/tmp/claude-1000/s/505494710215/scratchpad/paniclog/logdump-g2.bin` (sha256 `6b963b9ca9f1783713834d5f9e0d82380e80fc0a152abc693118bf3117ed9bc2`):

```
[194.787869] Darwin Kernel Version 12377.121.6: Wed Dec 16 20:23:55 UTC 2026 ...
[195.215657] bsd_init: calling devfs_kernel_mount
[195.226430] media: disk0, 21474832384 bytes in blocks of 4096 (MobileGestalt's TotalDiskCapacity)
[195.226815] ufs: 76 partitions of the phone's storage as /dev/ufs_NAME and /dev/rufs_NAME, read only, through the loader's page at c47ea000 and its 4096 KB buffer
```

- `disk0` is a real IOMedia with 21.47 GB (the on-flash darwin partition).
- 76 UFS partitions visible as `/dev/ufs_NAME` / `/dev/rufs_NAME`.
- 0003-iokit.patch's `rd=md*` fast-path held (devfs_kernel_mount fires ~0.4 s after the kernel banner, not after a 30 s service wait).

**Current panic:** `Process 1 exec of /sbin/launchd failed, errno 8 @kern_exec.c:8681` — ENOEXEC on the empty 2 MB HFS+ shim ramdisk. Post-drivers-init, structural, exactly the panic Phase 6 is meant to retire.

---

## 2. Proven playbook (cross-port)

For every SM7150/SDM-* HakiOS port (`sunfish`, `sweet`, `vayu`, `redfin`, …) using `tools/image.py` without a ramdisk, the four-step recipe:

1. **XOR-obfuscate APFS type_guid** in `tools/boards.py c_guid_masked()` + runtime unmask in `own_partition.c::block_is_darwin` — defeats Qualcomm XBL/ABL's APFS-GUID scanner (see `docs/apfs-guid-scanner-sm7150.md`).
2. **Add `ufs=2`** to cmdline — loader-side UFS enumeration + splice `ufs_shared_pa=0x...` into kernel boot-args.
3. **Add `rd=md0`** + a minimum HFS+ ramdisk as a `ramdisk=` payload entry — satisfies `bsd_init`'s root-mount loop so the `#if DEVFS` block runs and `hakios_drivers_init()` publishes `disk0` + `/dev/ufs_*`.
4. **(Phase 6)** Add `apfs_volume=ufs_darwin` with a real darwin system image, mounted at `/System/Volumes/Darwin` post-drivers-init.

Steps 1–3 land you at the `/sbin/launchd` ENOEXEC panic; step 4 retires it.

---

## 3. Phase 6 order (user-preferred: real system image via boot26.py)

1. **Fix hakios `--usb` loader USB-endpoint bug** (open: task #6). On surya the `--usb` loader loads, chainloads into `loader.efi`, but never advertises a hakios USB endpoint — phone drops off the bus and only Qualcomm XBL fastboot comes back. `boot26.py` depends on the loader staying resident for `oem ramdisk` + kernel upload, so this unblocks the whole pipeline. Suspected site: `arch/arm64/boot/src/usb.c`, early endpoint setup. Compare against a working QEMU trace.
2. **Verify `surya-darwin-share.bin`** staging. The pre-break state file referenced `recovery/assets/surya-darwin-share.bin`; a `find` this session did not surface it. If missing, build it via the darwin userland toolchain (see `darwin/userland/env.sh`).
3. **Build real system image** via `darwin/tools/mkimage26.py` + cryptexes. Needs the `xnu-12377-hakios` checkout at `/home/jimmy/xnu-12377-hakios/` and the `darwin/userland/` toolchain quirks from env.sh.
4. **Fire via `darwin/tools/boot26.py`** → first boot with a real `/sbin/launchd`. Boot-args should keep `ufs=2` + `ufs_write=1` (so the darwin volume stays writable) and add `apfs_volume=ufs_darwin`.

Fallback path (if `--usb` loader proves too deep a hole): **minimum launchd shim** — a 4-page HFS+ ramdisk with a real `/sbin/launchd` statically compiled that just pauses forever. Validates everything up to and including user-space exec without needing the `boot26.py` resident-loader flow.

---

## 4. Artifacts to preserve

### In the repo (committed, pushed)

- `SURYA_IOS27_NOTES.md` — Phase 5B.6/5B.7 full writeup including the ordering-trap diagnosis.
- `docs/apfs-guid-scanner-sm7150.md` — cross-port guide, now carries a "Verified on surya 2026-12-25" section.
- `docs/panic-capture-twrp.md` — the TWRP+dd recovery playbook (while hakios `--usb` is broken).
- `STATE_FOR_RESUME.md` — 2026-12-25 morning state at the ramdisk-crash hypothesis (superseded by this file).

### Session scratchpad — NOT in repo, will be lost on reboot

- `/tmp/claude-1000/s/505494710215/scratchpad/opt1-rebuild/mini-hfs.img` — 2 MB HFS+ "G" shim. Rebuild: `dd if=/dev/zero of=mini-hfs.img bs=1024 count=2048 && mkfs.hfsplus -v G mini-hfs.img`.
- `/tmp/claude-1000/s/505494710215/scratchpad/opt1-rebuild/boot-rd-md0.img` — sha256 `9c68356614f47b0296d66f826da45b15ec800ee2f0ca0f676c39c40db1cc3f76`, 14321664 B. Rebuild from `surya.payload` entries + mini-hfs.img + the cmdline `bootcpu=7 vtimer_intid=19 panel_autorefresh=1 gpu=0 metal=0 wifi=0 adsp=0 sound=0 cam=0 touchscreen=0 buttons=0 battery=0 launchd_unsecure_cache=1 loader_return_after=0 bt=0 ufs=2 ufs_write=1 cpus=1 -v systrace=1 cpufreq=0 ddr=0 haptic=0 sensors=0 backlight=0 rd=md0`. Exact rebuild script in `STATE_FOR_RESUME.md` §2.
- `/tmp/claude-1000/s/505494710215/scratchpad/paniclog/logdump-g2.bin` — the proof log (sha `6b963b9c...`). **Worth copying to the repo as `darwin/reference/logs/phase5b7-g-pass.log` for posterity** if desired (gated: 32 KB text file, no PII).

---

## 5. Open items

- **Task 6** (pending) — hakios `--usb` loader USB-endpoint bug; now Phase 6's prerequisite.
- **r/hackios reference-port verification** — user mentioned `danstronics/ios27-s9plus-exynos` on an earlier day; WebSearch didn't surface it. If a verifiable URL comes in, worth comparing their BoardMedia / rd= handling against ours; until then, parked.
- **Kernel defconfig** — `arch/arm64/configs/phone_first_defconfig` doesn't include `ufs=2`; Phase 6 should either add it to the defconfig or keep appending at build time (current path). If adding, also audit the Phase 4b minimal set (`cpus=1 gpu=0 ...`) for anything that would mask darwin drivers.
- **BCM2837 build string** — kernel reports `DEVELOPMENT_ARM64_BCM2837` (Raspberry Pi config), running on SM7150. Harmless (hakios origin platform) but worth revisiting for a surya-specific config target once Phase 6 stabilizes.

---

## 6. Resume commands

```bash
# [ON PC]
cd /home/jimmy/surya-ios27
git log --oneline -3                      # verify 33f6ed48 at HEAD
git tag -l | grep phase-5b7               # verify v0.7.0-phase-5b7-rd-md0

# Phase 6 step 1: start on the --usb loader endpoint bug
grep -n "usb\|xhci\|endpoint\|advertise" arch/arm64/boot/src/usb.c | head -40
```
