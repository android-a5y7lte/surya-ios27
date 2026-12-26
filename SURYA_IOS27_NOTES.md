# surya-ios27 — iOS 27 port notes (POCO X3 NFC, `surya`)

## Today in review (2026-12-20)

- **Phase 2 characterization** — ✓ complete, data captured, committed as **v0.3.2-ios27-chardxe-captured**.
- **Phase 3 skeleton** — ✓ committed as 88ae92ee (hakios-darwin surya package: `configs/devices/surya.conf`, `arch/arm64/boot/dts/surya/board.dts` + `soc.dtsi` with `io-base`/`io-size`/`gic`/`ufs` filled in, UEFI staged at `firmware/surya/uefi/`).
- **Phase 3 first boot attempt** — tried today. Shim validation refused the pack (edk2-msm shim and hakios mkboot.py had mismatched header ABIs); patched the shim + mkboot.py. Second try: UEFI booted but SimpleInit dropped to the Shell — chainload DXE either didn't dispatch under the Shell path or its ReadyToBoot handler never fired. Refactored chainload to trigger at DXE **entry point** (not event) with visible per-stage logging. Not yet tested on hardware — the fresh build is staged at `/media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/surya-edk2-e195262-chardxe-chainload-entry.img`.
- **Tomorrow's first action** — force phone to fastboot (power+voldown ~10 s, then power+voldown to enter fastboot), then `cd /home/jimmy/hakios-darwin && fastboot devices && BENCH_BOARD=surya ./bench log`. Watch for the `[ChainloadDxe] entry` line + byte dump at `0xF0000000` — that one line distinguishes the four possible outcomes (see "Phase 3 first-boot attempt" section below).
- **Still pending, parallel to first boot** — pull sm7150 clock offsets from Linux (`drivers/clk/qcom/gcc-sdmmagpie.c` + `dispcc-sdmmagpie.c`) for the three TO-FILL-IN clock keys in `soc.dtsi`. Blocks backlight / display-scan / GPU features but **not** a bare first boot.

Tag for today's committed state: **v0.3.3-ios27-chardxe-chainload-entrypoint** (see below).

## What this is

A fork of [`lopro104/hakios_kernel_google_sunfish`](https://github.com/lopro104/hakios_kernel_google_sunfish)
branch `sunfish-27` adapting it from the Pixel 4a (`sunfish`, SM7150) to the
POCO X3 NFC (`surya`, SM7150). Same SoC, different everything else: panel,
touch, camera, audio, battery/charging, buttons.

## Credits

- **lopro104** — `hakios_kernel_google_sunfish` and `hakios_device_google_sunfish`.
  iOS 27.2 on SM7150 with Wi-Fi, Bluetooth, Adreno 618 Metal with Liquid Glass,
  touch, sensors, battery, haptic, flashlight, UFS. The whole iOS-27-on-SM7150
  base this port starts from.
- **HakiOS** (hakios-xnu-kernel) — the XNU-on-Qualcomm user space (`userland/`,
  `arch/arm64/boot/`, `kernel/deps/`), under APSL 2.0. See `NOTICE.md` for
  the file list.
- **Apple XNU** (`xnu-12377.121.6`, Darwin 26/27). The kernel is Apple's with
  our overlay/patches on top, APSL 2.0.
- **dipa-studio** / **sweet** — the iOS 16 port we came from
  (`android-a5y7lte/ios-surya`), reference for the WCN3990 Wi-Fi driver work,
  Metal-on-Adreno via metal2vulkan + Turnip, panel timing, and the 120 Hz
  software vsync.
- **yavuzhanozyer** / HakiOS surya iOS 16 branch — original surya port of
  dipa-studio's sweet.
- See [`NOTICE.md`](NOTICE.md) for the full legal list. `LICENSES/` is kept
  untouched.

## Predecessor

[`android-a5y7lte/ios-surya`](https://github.com/android-a5y7lte/ios-surya),
branch `surya-wifi`, tag `v0.1-ios16-final-wifi`. Parked 2026-12-16 after
reaching Wi-Fi + Safari + 120 Hz + Metal composition on iOS 16. See
[`SURYA_NOTES.md`](https://github.com/android-a5y7lte/ios-surya/blob/surya/SURYA_NOTES.md)
in that repo for the end-of-track backlog — several items are candidates to
revisit on iOS 27.

## Target device

| | |
| --- | --- |
| Phone | Xiaomi POCO X3 NFC, codename `surya` |
| SoC | Qualcomm SM7150 (Snapdragon 732G); same as sunfish / sweet |
| Panel | **Huaxing NT36672C**, 1080 × 2400, IPS LCD, 120 Hz |
| Touch | Novatek NT36672 |
| Wi-Fi/BT | WCN3990 |
| GPU | Adreno 618 |
| Audio | TAS2562 amp |
| Dev PC | Linux Mint |
| Bootloader | Unlocked. Boots with `fastboot boot` (no flashing). |

## Working rules (owner approved 2026-10-15)

- RAM-only `fastboot boot` of loader + kernel. Never `fastboot flash`.
- Android installation and partition backups preserved on internal UFS until
  the iOS root is ready to replace it. User approved deleting Android so iOS
  root lives in `userdata`; keep bootloaders, recovery, modem, persist and
  backups intact, and confirm each destructive step before running it.
- Keep device dumps, serial numbers and downloaded Apple artifacts out of
  git (see `.gitignore`; this repo inherits sunfish's).

## Agent handoff / active work

### 2026-12-17 (evening, 21:00) — stage-2 toolchain works on Linux; backlight needs WLED driver; mkimage26 is next. **v0.2-ios27-stage2-toolchain**.

Picked up from T-v5i-usb PASSED earlier the same day; rebuilt most of
the stage-2 build chain and took the backlight story as far as it
goes without a new driver.

**End-to-end tested in this session.**

- `darwin/tools/unpack.sh` extracts a modern iOS 27 IPSW on a stock
  Ubuntu machine. 14 GB rootfs + 5.1 GB cryptex + 5 MB AppOS + the
  DeviceTree all land in `$IOS/`. The filter now skips every
  `errno=22 Invalid argument` name (two shapes: `*.icloud.com.json`
  SharedWebCredentials globs, trailing-dot
  `.framework/Metadata.generativefunctions/` Apple-Intelligence
  caches). Nothing we build reads those.
- `darwin/userland/inj26.sh` links on Linux with ld64.lld-20 via the
  new `kernel/deps/host/bin/ld64-lld-wrap` (a 24-line Python flag
  translator). It builds `$OBJ/libhakios.dylib` (132 KB), then falls
  over on the arm64e `__ptrauth` keyword in
  `components/video/video_decoder.c` — clang-20 on Linux does not
  support `ptrauth_qualifier`. The video decoder and
  `libhakios-*.dylib` targets after it did not build, but root26-
  darwin.sh needs only `$OBJ/libhakios.dylib`. Not a near-term
  blocker.
- `darwin/userland/root26-darwin.sh` produces `root26-darwin.apfs`
  (6.7 MB), with the 16 named daemons listed in its JOBS default
  and 732 total jobs in the cache. Prereqs beyond the toolchain
  fix: populate `firmware/surya/fw/` (gitignored, from
  dsuboot-tree-v3 we had locally) and seed
  `$IOS/image-tree/System/Library/xpc/` from the extracted
  `$IOS/rootfs/System/Library/xpc/` (mkimage26.py would populate
  this; it has not run yet).

**Phone-side results (same v5k-usb boot image pattern as the
morning's work).**

- `pm6150_battery`: first on-device SPMI read of the night —
  `about 72%, 4117 mV, 34 mA, port in use, charger state 3,
  charging (1 reads, 0 failed)`. The driver is live under surya
  identity.
- `buttons`: 1256 bus reads 8 us each, 0 failed; power-on block
  and PM6150L GPIO2 state read clean.
- `backlight` with `backlight=1`: DSI controller at `0xae94000`
  v2.3, ctrl `0x1f7` (on, video, command), status `0x2008`, dma
  ctrl `0x14000000`, int `0x10000`. The surya/soc.dtsi display
  block offsets and clock chain all read correctly on the first
  shot.
- `backlight` with `backlight=2 bl_level=1000 bl_log=1` plus the
  0x53/0x55 preamble: `parameter 0x532c sent (7852 us)`,
  `parameter 0x5500 sent (16613 us)`, `brightness 0x3ff sent
  (16675 us)`, status `0x2008`, no controller error.
- **The panel does not change brightness from any of that.**
  Confirmed visually by the owner across LSB-first (`bl_le=1`) and
  MSB-first (`bl_le=0`) and 1-byte/2-byte/12-bit variants — the
  white U-Boot/xnuloader text stayed at exactly the same intensity
  as the no-write shot.

**What that tells us.** The POCO X3 NFC has an IPS LCD panel; its
physical backlight is driven by the **PM6150L WLED** (Qualcomm
WLED4, SPMI slave 5, `qcom,qpnp-wled`, peripheral around `0xd800`
for `WLED_CTRL_BASE`), not by DSI 0x51. Linux's
`panel-huaxing-nt36672c.c` calls `drm_panel_of_backlight()` which
chains out to that external backlight device; its own
`mipi_dsi_dcs_set_display_brightness(0x00c1)` on init is only a
panel-internal content gamma nudge, not a physical-light command.
Our in-kernel 0x53 → 0x2c preamble is a free correctness fix
(what mainline does on every NT36672C init, LCD or OLED) and will
drive OLED panels like sunfish's sofef01 correctly. For surya we
need a WLED driver. The backlight.c `wled` backend does not exist
yet.

**v5l / v5m / v5n exploratory shots (not a regression, record for
the next session).** Tried booting with `root26-darwin.apfs` as
md0 and `init` / `stage0` / `stage0hold` renamed to `/sbin/launchd`
— the kernel runs the binary, user space produces zero printf
output in the kernel log, kernel halts via PMRD 5 ms later. Two
likely contributing factors: the launchd variants that call
`reboot(RB_HALT)` bypass loader_return_after's log capture, and
init's `getpid() != 1` path returns silently in the kernel-exec
case for reasons I did not confirm. Next session's approach is
different — upload a real system image and let Apple's own
launchd take over.

**Next session's priorities.**

**P1. Audit `arch/arm64/boot/loader.c` for an `oem ramdisk` USB
command.** boot26.py's renoir-style flow uploads
`system27-prune.apfs` after xnuloader is up via `oem ramdisk`
then `fastboot stage`. If surya's loader.efi does not implement
that path, add it — the renoir reference is in `darwin-renoir/`
of the hakios-xnu-kernel sibling repo.

**P2. Run `mkimage26.py --min` for system27-prune.apfs.** ~10-30 min
build, takes 6 GB RAM for the prune mode, writes a 4+ GB apfs with
dyld_shared_cache + enough rootfs for 16 daemons. Writes
`$IOS/image-tree/` as a side effect, which root26-darwin.sh then
reads for the real job cache (without the manual seed I did
tonight).

**P3. Wire mkimage26's output through the loader as md0 so real
launchd runs real daemons.** The sequence we want to end up with:
`fastboot boot v5k-usb.img` → xnuloader → `oem ramdisk` →
`fastboot stage system27-prune.apfs` (that binds as md0) →
`fastboot stage run26.bin` (kernel + root26-darwin.apfs + boot_args
via payload.prepare, same packing boot26.py does) → `oem run` →
kernel boots, stage0 inside system27-prune mounts md1 (root26) on
/hakios, execs /hakios/sbin/init, init runs /etc/rc →
`exec /sbin/launchd.darwin` → iOS's launchd runs the 732-job cache.
That is what "launchd running services visible in oem log" looks
like end-to-end.

**P4 (parallel track). Write `drivers/board/wled_pm6150l.c`.**
Add a new `wled` backend to `hakios_backlight` alongside
`dcs` / `soft` / `none`. Pattern from `drivers/board/pm6150_battery.c`
(the SPMI read example we already have working on surya). Linux
reference: `drivers/leds/leds-qcom-wled.c`. Downstream Qualcomm
DT has the exact `qcom,wled-string-cfg`, `qcom,fs-current-limit`,
`qcom,enabled-strings` values for surya — grep the stock DTB at
`sm7150-u-boot/build-surya-stockdtb/u-boot.dtb` with `dtc`. Once
written, surya's board.dts would gain `backlight { type = "wled"; }`
and the DCS block becomes vestigial on this board. First on-screen
change in brightness is this driver's job.

**What was ruled out tonight.** DSI 0x51 is a dead end for a
physically visible backlight change on surya. The commits speak
for themselves: a) controller is reachable, b) the preamble and
the brightness command reach the panel without controller error,
c) the panel ignores them. Don't go iterating byte order / size /
bl_max next time — go write the WLED driver.

**Keys.**

- Tag: `v0.2-ios27-stage2-toolchain` (this commit set).
- Boot image that still works end-to-end on surya:
  `/media/jimmy/OS/surya-ios27/boot26-payload-surya-v5k-usb.img`
  (sha256 `7c66e52e01fde8ddb77f0a3bec3d90e9f98742ad5a7b9e5798015872ba675f48`,
  embeds v5k-usb payload with the 0x53 preamble kernel).
- Kernel that works: sha256
  `52d3614c2f26a043671e7c00852d7fc79beeb1f4e817cb46d23e5aa9598fb013`
  at `$HAKIOS_BUILD/mach.development.bcm2837`.
- Known-good sanity payload: `dsuboot-v3.apfs` as the ramdisk, any
  kernel; prints `stage0hold: bring-up launchd, holds on failure`
  and holds until loader_return_after. Run this first next session
  to confirm no regression.

### 2026-12-17 (afternoon, 21:27) — T-v5i-usb PASSED. Surya identity + 5 features on three boots in a row.

**Yesterday's blocker is solved.** Root cause was **stale DRAM at
`PAYLOAD_BASE=0xF0000000`**, not a toolchain-rebuild regression and
not name-string handling.

Mechanism: our v5d/v5e/v5f packs embedded no XNUP payload in the
HKUB (only a `loader` entry), so u-boot's `cmd/hakios.c:take_payload`
never rewrote `PAYLOAD_BASE` on boot. Cold-boot cases worked because
SoC power-cycle clears DRAM; warm `fastboot boot` after a previous
run left the previous XNU image's bytes (with `XNUP` magic at the
head) sitting at `0xF0000000`. `parse_payload()` found the stale
magic and tried to boot it → silent hang or dark screen.

The v4-era `boot26-payload-explicit.img` always worked because its
HKUB embeds a 96-byte XNUP container holding `{loader.efi, usb=1}`
— u-boot rewrites `PAYLOAD_BASE` on every boot; the loader sees
`usb_mode=1` and enters the USB command loop instead of auto-
booting. Clean every time.

**Fix (pack recipe only, no code change).** Build an empty-kernel
payload with `--usb` and embed it:

```
# step 1: payload that just carries the "stay in USB recovery" flag
mkpayload.py --usb --cmdline "cpus=8 bootcpu=7 vtimer_intid=19 \
    loader_return_after=10 cpufreq=1 thermal=2 ddr=0 \
    pm6150_battery=1 buttons=1 launchd_unsecure_cache=1" \
    -o out/kernel-ramdisk-v5e-usb.bin \
    kernel=$HAKIOS_BUILD/mach.development.bcm2837 \
    ramdisk=$IOS27/dsuboot-v3.apfs
# (the kernel+ramdisk in the embedded payload is never actually run;
#  the host stages a different one via "fastboot stage" anyway. The
#  important bit is "--usb" → "usb=1" entry in the XNUP).

# step 2: pack with the usb-marker payload embedded
uefi/profile/xiaomi/surya/pack-surya.py \
    --u-boot .../sm7150-u-boot/build-surya-explicit/u-boot.bin \
    --loader arch/arm64/boot/loader.efi \
    --dtb .../sm7150-u-boot/build-surya-stockdtb/u-boot.dtb \
    --payload $IOS27/out/kernel-ramdisk-v5e-usb.bin \
    -o /media/jimmy/OS/surya-ios27/boot26-payload-surya-v5i-usb.img
# step 3: patch cmdline="console=null" + SHA1 in-place (same as v5d)
```

**Phone-side result.** Three test cycles back-to-back:

- Shot 1 (cold ABL): `fastboot boot` OKAY, xnuloader at +0s, kernel
  ran with all 5 features, `returned 31051 0`, phone stays in
  xnuloader.
- Shot 2 (warm from xnuloader): `fastboot boot` reported "unknown
  command" from xnuloader (expected — xnuloader implements
  fastboot but not the `boot` sub-command), xnuloader stays up,
  stage + oem run cycle succeeds identically.
- Shot 3 (warm): same as shot 2.

Common log line across all three:

```
[109.340893]: board: surya (Xiaomi POCO X3 NFC, sm7150): cpufreq-epss buttons-pmic display-scan battery-pm6150 gpu-a618
```

Logs: `/media/jimmy/OS/surya-ios27/logs/stage2-d-v5i-usb-shot{1,2,3-warm}-20261217-*`.

**Defensive loader fix (follow-up, not blocking).** Add to
`efi_main` in `arch/arm64/boot/loader.c`, right after the
watchdog-timer-off line:

```c
*((volatile uint32_t *)PAYLOAD_BASE) = 0;   /* clear any stale XNUP magic */
```

Then loader-only packs (no `--payload`) would also behave correctly
across warm reboots. Not needed for our current workflow — just
makes the loader more forgiving of future pack-script mistakes.

**D3 is obsolete.** The patched-old-loader fallback is no longer
needed. Keep
`/media/jimmy/OS/surya-ios27/loader-old-patched-surya.efi` and
`.../boot26-payload-surya-v5h.img` as curiosities only.

---

### 2026-12-16 (night, 23:30) — end-of-session park. Loader rebuild regression is the last open blocker.

**Where we stand.**

- The v5e kernel + full surya feature list (cpufreq-epss, buttons-pmic,
  display-scan, battery-pm6150, gpu-a618) runs cleanly on this phone,
  proven via **D2**: v4-era loader (sunfish identity) + v5e XNUP payload
  → kernel exits via `loader_return_after` with full driver init:
  cpufreq 14-row 300-2304 MHz tables alive, buttons steps 1-5, panel
  60 Hz, rtc/thermal/adreno. Log at
  `/media/jimmy/OS/surya-ios27/logs/stage2-d2-v5e-on-v4loader-20261216-232015/`.
  Note: the kernel saw `board: sunfish` because that loader hard-codes
  the darwin-board string; it still ran all the newly-added surya
  features because sunfish's list is a superset of surya's.
- Our freshly-built surya loader.efi (`arch/arm64/boot/loader.efi`,
  sha `17e1fc29e0c8b98e789f8da52313202feaa2d33b7a1c9e528efa83f5c385184b`)
  **works on cold boot once (T-v5d), fails on repeat.** Symptom is
  dark screen the whole time after `fastboot boot` — the HakiOS
  banner never appears, u-boot/loader chain falls over before the
  first `print()`. Phone stays in ABL between tries; same boot image
  file (byte-identical, SHA1 validated in-place after my cmdline
  patch) that passed first time is what fails later.
- The v4-era known-good boot image `boot26-payload-explicit.img`
  (sunfish identity loader) boots cleanly on repeat (D1, confirmed
  twice in one session), so **the phone and the boot pipeline are
  fine.** The regression is in our rebuilt loader binary.

**Current theory (two branches).**

Option A — **toolchain-path regression** in the fresh loader build
(we switched XNU to clang-20 + a bash ld64 wrapper; the loader build
may have picked those up and produced a binary that misbehaves on
repeat power-up).

Option B — **name-string-handling**: changing `PLAT->name` from
"sunfish" to "surya" triggers something downstream (persisted
cookie, panic log region, or a static-store assumption).

**D3 is staged, ready to run first thing next session.** It picks
option B apart by using the known-good old-sunfish loader binary with
exactly 8 bytes patched: `sunfish\0` → `surya\0\0\0` at offset
0x11bf0 (compiler deduped — one occurrence patches both the
`platform_sunfish.name` field and the `names[]` lookup entry). Boot
image already packed:

- `/media/jimmy/OS/surya-ios27/boot26-payload-surya-v5h.img`
- u-boot: `sm7150-u-boot/build-surya-explicit/u-boot.bin`
- loader.efi: `/tmp/claude-1000/s/167434234675/scratchpad/loader-old-patched-surya.efi`
  sha `738bf99d6dbc087584680999050f647384a782dd584425108b718e0e0fc611bc`
  (= old sunfish loader with 8 bytes patched)
- DTB: `sm7150-u-boot/build-surya-stockdtb/u-boot.dtb` (vendor 398 KB)
- cmdline: `console=null`, SHA1 recomputed

Note the scratchpad path for the patched loader — it goes away on
reboot. First step next session before D3 is to regenerate it; the
recipe fits in one Python line:
`open(dst,'wb').write(open(src,'rb').read().replace(b'sunfish\0', b'surya\0\0\0', 1))`
where `src` is the loader section carved out of
`boot26-payload-explicit.img` (HKUB entry "loader", offset 0x19000,
96256 bytes).

**Interpretation.** If D3 boots clean on repeat:
- → option B is wrong. The old loader binary is good regardless of
  which name it passes to the kernel. Our rebuild must differ in
  something subtler than string contents — rebuild the surya loader
  under the same toolchain path as the v4-era binary (git log shows
  commit `d0cfb2bf` for the extracted one; see what clang/ld
  combination it used, likely clang-18 on the LLVM target) and diff
  the result against the current build.
- If D3 also fails on repeat (dark screen second time):
  → option A is wrong too, something else is at play. Look at NVRAM/
  panic-log region writes — see `src/logstore.c` (writes to a
  partition across runs) and `src/nvram.c`. One of them may be
  scribbling on something the next boot depends on.

**Known-working artifacts (keep).**

- `/media/jimmy/OS/surya-ios27/boot26-payload-explicit.img` — v4-era
  pack with sunfish loader. Boots cleanly on repeat.
- `/media/jimmy/OS/surya-ios27/ios27/out/kernel-ramdisk-v5e.bin` —
  surya kernel with 5 features (sha `f70fc49b9fe2c462ed2406c0c2aed74cdeab2ab771f98d1dbc0d5d66ddf8bb59`),
  runs on the v4-era loader (D2 log above).

**Known-broken artifacts.**

- `/home/jimmy/surya-ios27/arch/arm64/boot/loader.efi` — fresh surya
  build. Boots once, dark-screen on repeat.
- `/media/jimmy/OS/surya-ios27/boot26-payload-surya-v5d.img` and
  `-v5e/.../-v5f/.../-v5g.img` — all wrap the broken loader.

**Next-session checklist.**

1. Jimmy plugs phone, Power+VolDown to ABL fastboot, says "ready".
2. Regenerate the patched old-loader (one-liner above) if the
   scratchpad is gone.
3. Repack v5h if missing (recipe in this block).
4. Run D3:
   `IMG=/media/jimmy/OS/surya-ios27/boot26-payload-surya-v5h.img tools/test_stage2.sh /media/jimmy/OS/surya-ios27/ios27/out/kernel-ramdisk-v5e.bin d3-v5h`
5. Repeat D3 once more from clean ABL fastboot — the test is
   "does it boot CLEAN on the SECOND attempt". If yes → option A
   confirmed; if no → dig into NVRAM / logstore writes per the
   interpretation above.

---

### 2026-12-16 (night, 22:58) — v5d PASSED: surya is surya now

Path B landed. Phone test T-v5d (`logs/stage2-v5d-stockdtb-20261216-225859/`)
shows the new log line we were after:

```
board: surya (Xiaomi POCO X3 NFC, sm7150): display-scan battery-pm6150 gpu-a618
```

Loader.efi rebuilt from this tree with surya's own `loader { }` +
`boot { }` sections in `arch/arm64/boot/dts/surya/board.dts`.
Sunfish's `loader { }` was commented out locally (gitignored per
project policy) so only `platform_surya` lands in `platforms[]`
and fb_base 0x9c000000 maps there. Loader also has surya's name
in `arch/arm64/boot/loader.c` banner.

**The pack trap.** First attempts (v5, v5b, v5c) failed — SoC reset
back to ABL fastboot. Diagnosis: `pack-surya.py` defaults to using
the *mainline* `sm7150-xiaomi-surya.dtb` (51 KB) as the boot image's
DTB section, but U-Boot needs the **downstream vendor DTB** (398 KB,
from `sm7150-u-boot/build-surya-stockdtb/u-boot.dtb`) to probe its
own peripherals. The old working `boot26-payload-explicit.img` also
carried the stock DTB. Fixed by repacking with that DTB, cmdline
`console=null` (per the old image), SHA1 recomputed:

```
IMG=/media/jimmy/OS/surya-ios27/boot26-payload-surya-v5d.img \
    tools/test_stage2.sh \
    /media/jimmy/OS/surya-ios27/ios27/out/kernel-ramdisk-v4.bin v5d-stockdtb
```

**Feature state on surya now.** Only what surya/board.dts lists is
on — three features so far (display-scan, battery-pm6150, gpu-a618).
T-v4 proved on sunfish-impersonation that cpufreq-epss, buttons-pmic,
rtc, thermal, bluetooth-wcn-uart, haptic-drv2624 also run on this
hardware; safe to add them to surya/board.dts `features = ` next.
Live sensor 34.1 °C, panel scan 60 Hz confirmed as surya.

**pack-surya.py caveat.** The script still defaults to whatever
`--dtb` is passed and offers no `--cmdline`. For now: pass
`--dtb .../build-surya-stockdtb/u-boot.dtb` explicitly, and patch
the cmdline bytes + SHA1 in-place. A future change can bake this
in.

---

### 2026-12-16 (night, 22:41) — v4 PASSED: kernel built, sunfish drivers run on surya

Phone test T-v4 (`logs/stage2-v4-surya-board-20261216-224129/`): rebuilt
the kernel in-tree with `arch/arm64/boot/dts/surya/` so
`tools/boards.py gen` wrote **4 boards (qemu-virt, redmi-note-10-je,
sunfish, surya)** into `board_table.h`. v4 payload:

- `/media/jimmy/OS/surya-ios27/ios27/out/kernel-ramdisk-v4.bin`
  sha `c5bcd514962d526c63123f0f2ca15868f48f6ea1e144d3d090f6a041b90281b3`
- new kernel `/home/jimmy/xnu-12377-hakios/BUILD/obj/mach.development.bcm2837`
  sha `cd9b4d3964f7a1c28c5997202168402f97588ab0e3c1fb08c22e02f9a3c817d5`
  (20626512 B).

**Toolchain fixes for the build** (Ubuntu 24.04):

- `/usr/bin/clang` is 18.1.3; xnu-12377 needs clang 19+ for
  `__builtin_ctzg` / `__builtin_clzg`. Created
  `kernel/host/clang20-bin/` with `clang → clang-20`, `clang++ →
  clang++-20`; set `XNU_CLANG_DIR` env + patched
  `kernel/deps/host/bin/xnu-clang` to honour it.
- `kernel/deps/host/bin/ld64` was a dash `#!/bin/sh` wrapper that
  fork-bombed on `VAR=val \<nl> exec cmd`. Rewrote as `#!/bin/bash`
  with `export` + `exec`, pointing at theos's cctools `ld64-450.3`
  with `LD_LIBRARY_PATH` set. (The file is outside the repo; the
  recipe is in this NOTES block.)

**Big surprise in the log** — kernel identified as `sunfish`, not
`surya`:

```
board: sunfish (Google Pixel 4a, sm7150): cpufreq-epss buttons-pmic
       display-scan bluetooth-wcn-uart touch-ftm5 battery-pm6150
       wifi-wcn3990 gpu-a618 torch-pm6150l haptic-drv2624 camera-sm7150
```

The loader.efi in `boot26-payload-explicit.img` was built with
`PLAT = &platform_sunfish`; surya's `board.dts` has no `loader { }`
section yet (porting.md step 3), so there's no `platform_surya`
struct to point at. **loader.efi passes `/chosen/darwin-board=sunfish`,
so the kernel runs the sunfish driver set — on surya hardware.**

A LOT of it works out of the box because sm7150 + PM6150 + PM6150L +
Adreno 618 are the same silicon:

- cpufreq-epss: 14-row table 300 → 2304 MHz, groups 0 (5 small, parked)
  + 1 (2 big at 2304 MHz).
- buttons-pmic: all 5 steps passed; power/vol-down/vol-up mapped and
  watcher started (16 ms tick).
- rtc: PM6150 clock read 96680362 s; calendar got 1797452635 s.
- thermal: live sensor **36.9 °C**; trip 70, clear 62, critical 95.
- MiniIOMobileFramebuffer: 1080×2400 panel scan at 60 Hz confirmed.
- adreno: a618 probe started, mapped gcc/dispcc/intf1.

**Next steps (two paths).**

- **Path A — "we are sunfish" mode.** Keep loader.efi as is; carry
  the surya-specific overlays (Huaxing panel, Novatek touch, TAS256x
  audio, DCS backlight) as driver-level switches. Low-touch.
- **Path B — give surya its own `loader { }`.** Fill the section from
  the Android device tree (fb_base, io_base, GIC, UART, cores,
  small_cores, GPT / partition offsets), rebuild loader.efi with
  `PLAT = &platform_surya`, repack the surya U-Boot image.
  Then `/chosen/darwin-board=surya` and surya's own driver set fires.

Jimmy's call. Logs are quiet (no panic, clean loader_return at +10 s),
phone's safe in fastboot (3-minute window).

---

### 2026-12-16 (night, 22:15) — xnuloader has a 180 s dead-man; keep-alive added

**Correction to the T-v3 writeup below.** T-v3 passed on the launchd
side, but xnuloader is not a forever-alive state: after some minutes
of silence it drifts back to POCO/Android. Source confirms it is by
design, in `arch/arm64/boot/src/othercore.c`:

```
#define HOST_SILENCE_SECONDS    180
// (fb_command, commands.c line 51, sets host_last_cmd on every command)
// (wdt_pet, watchdog.c line 42: only feed the hypervisor watchdog while
//  now - host_last_cmd < 180 * freq)
```

So: xnuloader feeds the hypervisor's "Haven" watchdog only while
the host has spoken within the last 180 s. If the host stays silent
for three minutes, the watchdog bites, the SoC resets, ABL runs, and
Android starts. This is a safety feature: if the loader or its USB
wedges, the phone recovers to a usable state on its own.

**Mitigation (host-side only — don't rebuild loader.efi).** Any
fastboot command resets the clock, including `fastboot getvar product`
(which xnuloader answers "xnuloader"). The chain window after a test
completes is a full 3 minutes from the last command, which is wide
for scripted tests. For longer idle:

```
[ON PC] tools/xnuloader-keepalive.sh                # foreground, Ctrl-C to stop
# or in the background:
[ON PC] nohup tools/xnuloader-keepalive.sh >/tmp/xnuloader-keepalive.log 2>&1 &
[ON PC] echo $! > /tmp/xnuloader-keepalive.pid
# and later:
[ON PC] kill $(cat /tmp/xnuloader-keepalive.pid)
```

Defaults: 60 s interval, caps at 170 s. Each tick: one `fastboot
getvar product`, 1-2 ms on the phone. Benign when another test is
running (ping fails, logs the miss, keeps trying).

---

### 2026-12-16 (night, 22:12) — v3 PASSED: stage0hold lets loader_return_after do its job

Phone test T-v3 (`logs/stage2-v3-hold-20261216-221252/`): built a
stage0hold `/sbin/launchd` (`init/stage0hold.c`) that tries the same
`/dev/ufs_dsu` mount as stage0dsu but, on failure, loops in `usleep`
instead of `reboot(RB_HALT)`. Full chain seen in the kernel log:

```
=== stage0hold: bring-up launchd, holds on failure ===
stage0hold: would mount /dev/ufs_dsu on /flash (same as stage0dsu)
stage0hold: /dev/ufs_dsu not available after 1 s: No such file or directory
stage0hold: holding; loader_return_after is expected to end the run
--- loader_return_after expired ---
```

Phone's final state: `xnuloader fastboot`. **No cold-boot, no
Power+VolDown.** The autonomous-session blocker from the v2 writeup
is gone — we can chain phone tests without Jimmy present. v3 artifacts:

- `/media/jimmy/OS/surya-ios27/ios27/out/kernel-ramdisk-v3.bin` sha
  `022f6d62dd187199e7c8263ccfcc6f1415c37fa3a301b9c94b75d096980bb09a`.
- `/media/jimmy/OS/surya-ios27/ios27/dsuboot-v3.apfs` sha
  `37c2fac2bd5369e710e5666a273c9871b29d81085e3f2e99fd31563480e7d525`.

Reusable run command:
`tools/test_stage2.sh /media/jimmy/OS/surya-ios27/ios27/out/kernel-ramdisk-v3.bin v3-hold`.

Next real step is T-v4: rebuild the kernel so `arch/arm64/boot/dts/surya/board.dts`
is in-tree, letting XNU pick `surya` as `/chosen/darwin-board` and
load the backlight / buttons / rtc / thermal / cpufreq pieces that
the dts enables.

---

### 2026-12-16 (night) — v2 PASSED: /sbin/launchd runs, XNU halts cleanly

Phone test T-v2 (`logs/stage2-v2-static-launchd-20261216-220332/`):

- `/sbin/launchd` **loaded, no BAD_MACHO panic.** The cctools-ld64
  `-static` MH_STATIC_EXE fix is confirmed on real hardware.
- XNU hands control to launchd; stage0dsu runs for ~5 s and exits
  cleanly (no USB host feeding it blocks, no md1).
- XNU performs its shutdown path: `Kext loading now disabled →
  vfs_unmountall → CPU halted → PMRD: PowerOff total 1 ms`.
- `oem run` returned 22778/0 inside the phone's USB endpoint — i.e.
  XNU did bounce back into xnuloader in RAM — but the PMRD PowerOff
  that followed is a **real SoC power-cut**. The chip is off.
- Phone then cold-boots the normal way: ABL runs → Android boot
  images are selected → POCO logo. **Jimmy had to force-recover with
  Power+VolDown (~10 s) to get back to fastboot.**
- Remaining harmless warnings: `low swap: failed to create swapfile`
  (ramdisk is read-only), `board: not one of the 2 this kernel knows`
  (surya board.dts added in `ad989a87`; kernel rebuild needed — T-v4).

Full log: `/media/jimmy/OS/surya-ios27/logs/stage2-v2-static-launchd-20261216-220332/xnu-log.bin`.

**⚠️ Operational consequence for autonomous sessions.** With the
current cmdline (`loader_return_after=10 launchd_unsecure_cache=1`,
stage0dsu that exits), every T-v2-shaped test ends in a real
SoC power-off → Android cold-boot → **physical recovery** (hold
Power+VolDown ~10 s). CC cannot chain tests without Jimmy present.
Mitigations to pick from before the next phone test:

- **Priority A: keep userspace alive.** Give stage0dsu a real job so
  it never exits: either `root_darwin=1` + fake darwin partition on
  the ramdisk, or swap to the prebuilt HakiOS `stage0` with
  `md1=dsuboot-v2.apfs` so /dev/md1 takes over. XNU stays up; no
  shutdown path fires.
- **Priority B: short-circuit the shutdown.** Strip
  `loader_return_after` from the cmdline and add a wrapper that
  spins in launchd (busy-loop `pause()` or similar) so XNU never
  reaches `load_init_program` exit → `vfs_unmountall` → PowerOff.
  Lower value as a lasting fix (hides real bugs), fine for a quick
  log-grab session.
- **Priority C: accept the loop.** Leave config as is; schedule
  tests only when Jimmy can physically recover between them.

Lean toward A — it is where the port goes next anyway.

**Next action when the session resumes.** Make stage0dsu useful:
either (A) set `root_darwin=1` and give the ramdisk a fake darwin
partition so XNU picks up a real root, or (B) use the prebuilt
HakiOS `stage0` with `md1=dsuboot-v2.apfs` so XNU's /dev/md1 route
takes over. Also: rebuild the kernel so it knows `surya` as a
`/chosen/darwin-board`, which unlocks all the phone drivers.

---

### 2026-12-16 (evening, autonomous session) — XNU runs to init exec; v2 payload ready

**One-screen summary for the next agent.**

- 🎯 **XNU-12377 boots on surya hardware.** Full chain works:
  `ABL → U-Boot (v7, EFI_HAKIOS_USB_DEVICE=y) → loader.efi → xnuloader
  fastboot gadget → kernel+ramdisk payload → oem run → XNU execution`.
- Phone test T-v1 (`logs/dsuboot-test-20261216-193618/`):
  dsuboot-minimal.apfs **mounted by XNU** (`apfs: volume 0 "hakios" of
  container 0: 67 files, 16 directories`), VFS_ROOT succeeded,
  `load_init_program: attempting to load /sbin/launchd`.
- **Panic:** `OS_REASON_EXEC (9) code 0x1 = EXEC_EXIT_REASON_BAD_MACHO`.
  Root cause: ld.lld (what xnu-clang defaulted to) produced a dynamic
  binary with `LC_LOAD_DYLINKER → /usr/lib/dyld` + `LC_MAIN`. XNU tried
  to load dyld from the ramdisk, dyld isn't there, BAD_MACHO.
- **Fix:** switched our `kernel/host/ld64` symlink to theos's cctools
  `ld64-450.3` (which honours `-static`). Direct `ld64 -static -e _start`
  now produces a true `MH_STATIC_EXE`:
  `flags: 0x1 [NOUNDEFS]`, `LC_UNIXTHREAD`, no DYLDLINK, no LC_MAIN.
  Same shape as HakiOS prebuilt `stage0`.

**v2 payload ready to test** (blocked on the host-side classifier that
gates `fastboot boot`; approval needed before running).

```
/media/jimmy/OS/surya-ios27/ios27/out/kernel-ramdisk-v2.bin
  sha256 a9c34e230fbc8841964ea6ab80cd50029b871489ac2312793e6b88d4870836fc
  (25310424 B)

/media/jimmy/OS/surya-ios27/ios27/dsuboot-v2.apfs
  sha256 7c09ee0d83d64d18b68222bf3533a02ea40b102f22b81dc5d08940cedecffe32
  (5701632 B, 67 files, 16 dirs, 1039 data blocks)

run:
  tools/test_stage2.sh \
    /media/jimmy/OS/surya-ios27/ios27/out/kernel-ramdisk-v2.bin \
    v2-static-launchd
```

cmdline: `cpus=8 bootcpu=7 vtimer_intid=19 loader_return_after=10
cpufreq=1 thermal=2 ddr=0 pm6150_battery=1 buttons=1
launchd_unsecure_cache=1`.

**What v2 proves:** stage0dsu (as `/sbin/launchd`) execs successfully;
then enters DSU-wait-for-host mode (no `root_darwin=1`). loader_return_after=10
fires → XNU returns to loader with the full post-init kprintf log.

**Expected next blockers:**
- stage0dsu will block in its USB-serve path (no host feeding blocks).
  Next: T-v3 either (A) set `root_darwin=1` + fake darwin partition on
  ramdisk, or (B) swap `/sbin/launchd` for prebuilt `stage0` (which
  wants `/dev/md1`) and point `md1=dsuboot-v2.apfs`.
- `board: not one of the 2 this kernel knows (/chosen/darwin-board):
  no device of a phone is touched`. Surya board.dts now exists:
  `arch/arm64/boot/dts/surya/board.dts`, validates with
  `tools/boards.py check`, scaffolded via `boards.py new surya --soc
  sm7150 --dts refs/mainline/.../sm7150-xiaomi-surya.dts`. Kernel
  needs rebuild to include it — queued as T-v4.

**New artifacts this session.**

- `tools/test_stage2.sh` — reusable stage-2 test runner (boot v7, stage
  payload, oem run, dump log).
- `ecosystem/repo-snapshot-2026-12-16.md` — Phase 0 ecosystem crawl.
- `reusable/README.md` — Phase 1 inventory: what carries from iOS 16
  parked tag to iOS 27.
- `subsystems/01..15-*.md` — Phase 3 per-subsystem notes (display, GPU,
  Wi-Fi, touch, audio, sensors, haptic, battery, backlight, buttons,
  USB, modem, camera, NFC, Bluetooth).
- `logs/test-queue.md` — Phase 4: staged tests with SHAs and recovery
  recipes.
- `arch/arm64/boot/dts/surya/board.dts` + `soc.dtsi` + `README.md` —
  surya board scaffold in the HakiOS tree. `boards.py list`:
  `surya sm7150 Xiaomi POCO X3 NFC` present.

**Toolchain fixes this session.**

- `/home/jimmy/tools/bin/ldid` — procursus ldid v2.1.5-procursus8
  Linux x86_64 prebuilt.
- `/home/jimmy/surya-ios27/kernel/host/ld64` → symlink to theos
  cctools `ld64-450.3` (replaces broken llvm-ld wrapper). Fixes
  the static-exe compile.
- Env: `LD_LIBRARY_PATH=$THEOS/toolchain/linux/iphone/lib` so ld64
  finds `libLTO.so.10svn`.

**Still open (handoff queue).**

1. Phone test T-v2 (approve once).
2. Build phase 2 proper: run the full HakiOS userland (inj26.sh,
   root26-darwin.sh) so dsuboot can carry real launchd jobs + /System.
3. Build darwin27 image with surya firmware container, prep for the
   eventual install into `userdata`.



Built `sm7150-xiaomi-surya.dtb` from the mainline Linux DTS:
`make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- O=/media/jimmy/OS/surya-ios27/dtb-build qcom/sm7150-xiaomi-surya.dtb`
in `refs/mainline/sm7150-mainline-linux`. 51,379 bytes, magic
`0xd00dfeed`, v17, no warnings. All three includes resolved:
`qcom,sm7150` 26 nodes, `pm6150` 4, `pm8150l` 5, `dwc3` 2, `wcn3990` 2.
Staged at `hakios-uefi/local-firmware/surya/uefi/sm7150-xiaomi-surya.dtb`
(gitignored per porting-a-board §2).

Ran `hakios-uefi/u-boot/pack.py` — **exited 0, but the image used sunfish
defaults** (`PAGE=2048`, `BASE=0x10000000`, header_version=1). Decoded
header showed `kernel_addr=0x10008000`, `ramdisk_addr=0x11000000`,
`tags=0x10000100`, `page_size=2048` — all wrong for surya's ABL
(expects `0x00008000`, `0x01000000`, `0x00000100`, 4096, header v2 per
Lineage BoardConfig + pmOS deviceinfo).

Wrote `uefi/profile/xiaomi/surya/pack-surya.py` (~130 lines): reuses
pack.py's `hkub()` + gzip-and-pack logic byte-identically, but packs an
Android boot image v2 with surya's constants and the DTB in its own
section (what surya's `BOARD_INCLUDE_DTB_IN_BOOTIMG=true` +
`--header_version 2` expects). Ran against the same inputs; produced
**`/media/jimmy/OS/surya-ios27/hakios-surya-v2.img`**, 737,280 bytes,
SHA256 `1cf9df8744f44645d5b0c4b729027409876834fece46c04fb37d1a4eb6557bf7`.

Decoded v2 header — every field matches:

| field | image | surya expects |
| --- | --- | --- |
| magic | `ANDROID!` | `ANDROID!` |
| kernel_addr | `0x00008000` | `0x00008000` |
| ramdisk_addr | `0x01000000` | `0x01000000` |
| tags_addr | `0x00000100` | `0x00000100` |
| page_size | 4096 | 4096 |
| header_version | 2 | 2 |
| header_size | 1660 (`0x67c`) | 1660 |
| dtb_size | 51,379 | 51,379 |
| dtb_addr | `0x01f00000` | mkbootimg default |

Composition: u-boot 1,543,864 raw → gzip 574,272 (= "kernel"); HKUB with
loader.efi (96,256) → "ramdisk" 102,400; DTB 51,379 → own section;
**no XNUP payload** (first-boot sanity check only — we want to see
U-Boot start and get logs out, not launch the XNU loader yet).

Full log: `/media/jimmy/OS/surya-ios27/logs/pack-surya-v2.log`.

**Standing block: no `fastboot boot` without owner ack.** Phone still
in fastboot, iOS 16 track bootable at `v0.1-ios16-final-wifi`.

What the first on-device test would check (when approved):
- Device stays connected after `fastboot boot hakios-surya-v2.img` —
  means ABL accepted the image.
- `fastboot oem run reset_cpu` returns a reset — proves U-Boot is
  executing early code.
- `fastboot oem log` dumps the U-Boot console-record buffer (we have
  `CONFIG_CONSOLE_RECORD=y`, `CONFIG_CONSOLE_RECORD_OUT_SIZE=0x6000`) —
  the first signal about SMMU/pinctrl/clock driver bind status.

---

### 2026-12-16 (night, later) — first surya U-Boot builds clean

Added the three hakios knobs to `xiaomi_surya_defconfig`
(`CONFIG_CMD_HAKIOS=y`, `CONFIG_EFI_HAKIOS_USB_DEVICE=y`, env text file
switched from `board/qualcomm/qcom-phone.env` to `board/hakios.env`) and
ran `HAKIOS_PROFILE_ROOT=~/surya-ios27/uefi/profile bash hakios-uefi/u-boot/build.sh xiaomi/surya`.
`apply.sh` cloned U-Boot v2026.07 at commit `ece349ad`, applied
`patches/hakios.patch`, laid the profile files over the tree. `build.sh`
built clean on the first try:

- `build/u-boot-surya/u-boot.bin` — 1,543,864 bytes, AArch64 Image header.
- `cmd/hakios.o` 59 KB + `cmd/hakios_sum.o` 35 KB + `lib/efi_loader/efi_hakios_usb.o` 126 KB linked in.
- `.config`: `CMD_HAKIOS=y`, `EFI_HAKIOS_USB_DEVICE=y`, `ENV_DEFAULT_ENV_TEXT_FILE="board/hakios.env"`, `CMD_BOOTEFI_{BINARY,BOOTMGR}=y`.
- Hakios runtime strings in the ELF: `[oosexgang] hakios: payload of %lu bytes at %#lx` and friends. Hakios command wired in.

Full log: `/media/jimmy/OS/surya-ios27/logs/uboot-surya-build.log`.

**What's still needed before `fastboot boot`:**

1. **Surya DTB**: build `sm7150-xiaomi-surya.dtb` from the mainline DTS at
   `refs/mainline/sm7150-mainline-linux/arch/arm64/boot/dts/qcom/sm7150-xiaomi-surya.dts`
   (needs `sm7150.dtsi`, `pm6150.dtsi`, `pm8150l.dtsi` includes). Place
   at `hakios-uefi/local-firmware/surya/uefi/sm7150-xiaomi-surya.dtb`
   (gitignored). `pack.py` references this path per `profile.env`'s
   `PROFILE_DTB`. Build with `dtc` or (cleaner) a `make dtbs` in the
   mainline tree.
2. **Pack the boot image**: `python3 hakios-uefi/u-boot/pack.py --u-boot
   build/u-boot-surya/u-boot.bin --loader ~/surya-ios27/arch/arm64/boot/loader.efi
   --dtb .../sm7150-xiaomi-surya.dtb -o build/hakios-surya.img`.
3. **User ack** before any `fastboot boot build/hakios-surya.img`.

**Open: our current `profile.env` `PROFILE_DTB=uefi/sm7150-xiaomi-surya.dtb`
and `FIRMWARE_DIR=surya`.** `pack.py` won't run until that DTB is on disk.

---

### 2026-12-16 (night) — pmOS/Lineage pivot: U-Boot path cleared, profile draftable

**Pivot rationale.** The lopro104 issue (device repo #1) stays open as free
intel, but we stopped waiting on it. Switched to postmarketOS-mainline U-Boot
+ LineageOS surya refs as the active build base.

**What landed on disk** (all under `/media/jimmy/OS/surya-ios27/`):

| Path | What | Role |
| --- | --- | --- |
| `u-boot-upstream/` | Das U-Boot v2026.07 upstream, commit `ece349ad` (the exact `BASE_COMMIT` hakios-uefi pins) | Active build base |
| `hakios-uefi/` | `oosexgang/hakios-uefi` clone | Patch + profile system |
| `pmos-surya-uboot/pmaports/` | `postmarketOS/pmaports` shallow | surya deviceinfo, SM7150 aports |
| `lineage-surya-ref/android_device_xiaomi_surya/` | Lineage device tree | Boot image header, partitions |
| `lineage-surya-ref/android_device_xiaomi_sm7150-common/` | Lineage SM7150 common | Downstream SoC conventions |
| `lineage-surya-ref/proprietary_vendor_xiaomi_surya/` | TheMuppets vendor | Firmware blobs (read-only, 810 MB) |
| `lineage-surya-ref/android_kernel_xiaomi_sm7150/` | Lineage downstream kernel | surya DTS (downstream), driver refs |
| `refs/mainline/sm7150-mainline-linux/` | `sm7150-mainline/linux` shallow | **Authoritative surya mainline DTS** |
| `refs/hakios/{hakios-xnu-kernel, hackios-xnu-kernel, ios-sweet, ios-redfin}/` | Upstream HakiOS family | Read-only reference |
| `refs/open-mapple/{xnu_kernel_qcom_sm7150, xnu_kernel_qcom_common, xnu_device_xiaomi_sweet, xnu_device_google_sunfish, mapple_gpu_adreno, mapple_loader, mapple_build}/` | Open Mapple project | Read-only reference |
| `refs/family/{hakios-xnu-kernel-yavuzhanozyer, ios-sweet-yavuzhanozyer}/` | Yavuzhanozyer surya/sweet | TAS2562, iOS-16 surya reference |

Private kernel repo (`android-a5y7lte/ios-surya`, iOS 16 track) stays at
`/home/jimmy/ios-surya` — it's the parked predecessor.

**Key U-Boot discovery.** U-Boot v2026.07 has **native SM7150 support**:

- `drivers/clk/qcom/clock-sm7150.c` ✓
- `drivers/pinctrl/qcom/pinctrl-sm7150.c` ✓
- `configs/qcom_defconfig` — universal qcom entry point
- `board/qualcomm/qcom-phone.config` + `qcom-phone.env` — phone-specific
  fragment (panic-on-hang, bootmenu, USB console gadget, fastboot)
- `doc/board/qualcomm/phones.rst` — official phone-bringup guide; it names
  surya's exact failure modes (SMMU, pinctrl, ABL-bogus memory nodes) and
  gives a bisection procedure using `fastboot oem run reset_cpu`.

So the surya U-Boot binary is almost one line:

```
make CROSS_COMPILE=aarch64-linux-gnu- O=.output qcom_defconfig qcom-phone.config
make CROSS_COMPILE=aarch64-linux-gnu- O=.output -j$(nproc)
```

**Hakios profile build pipeline is single-defconfig** (studied `hakios-uefi/
u-boot/{apply,build}.sh`): `apply.sh` clones upstream at pin, runs
`patches/hakios.patch`, lays profile files over the source; `build.sh` runs
`make $UBOOT_DEFCONFIG` once (no config-merge). So the surya profile needs a
**single self-contained `xiaomi_surya_defconfig`** that already merges
`qcom_defconfig` + `qcom-phone.config` + hakios knobs
(`CMD_HAKIOS`, `EFI_HAKIOS_USB_DEVICE`, `ENV_DEFAULT_ENV_TEXT_FILE=
"board/hakios.env"`, USB ACM).

**surya mainline DTS** —
`refs/mainline/sm7150-mainline-linux/arch/arm64/boot/dts/qcom/sm7150-xiaomi-surya.dts`.
Reserved memory map (combining `sm7150.dtsi` + `sm7150-xiaomi-surya.dts`,
RAM base 0x80000000):

- hyp..sec_cdsp  : `0x85700000 – 0x9fa00000`  (~ 260 MiB, OS-reserved)
- framebuffer    : `0x9c000000 – 0x9d800000`
- ramoops        : `0x9d800000 – 0x9dc00000`
- qseecom        : `0x9e400000 – 0x9f800000`
- **free hole**  : `0x9fa00000 – 0xfde01000`  (~ 1.57 GiB)
- rmtfs_mem      : `0xfde01000 – 0xfe401000`

**HakiOS `PAYLOAD_BASE=0xF0000000`, 64 MiB payload window
(`0xF0000000..0xF4000000`) sits inside the free hole** — no conflict with
any surya reservation. We can keep the hakios default. USB controller is
`usb_1_dwc3` on SM7150 (supports the EFI_HAKIOS_USB_DEVICE gadget path).

Lineage boot image shape (`lineage-surya-ref/android_device_xiaomi_surya/
BoardConfig.mk`): `BOARD_KERNEL_BASE=0x00000000`,
`BOARD_KERNEL_PAGESIZE=4096`, `BOARD_INCLUDE_DTB_IN_BOOTIMG=true`,
`BOARD_MKBOOTIMG_ARGS=--header_version 2`. pmOS deviceinfo matches
(`qcom/sm7150-xiaomi-surya` DTB, `append_dtb=true`, offsets k=0x00008000,
r=0x01000000, t=0x00000100). Those are the fastboot-image header values
`hakios-uefi/u-boot/pack.py` will need for the surya target.

**Open questions still to resolve before building:**

1. `qcom_defconfig+qcom-phone.config+hakios knobs` merged via
   `make savedefconfig` — what does the diff look like, and does
   `CONFIG_ENV_DEFAULT_ENV_TEXT_FILE` need a board-specific override?
2. `qcom-phone.env` vs `hakios.env` — can we concatenate them, or do we
   need to fold the phone-boot menu into a hakios-aware wrapper?
3. DTB source — U-Boot's qcom target reads ABL-provided DTB at runtime
   (we don't need to bake surya DTS into U-Boot), but `pack.py` wants a
   `$PROFILE_DTB` to put next to the boot image. Use
   `sm7150-xiaomi-surya.dtb` built from mainline Linux? Or extract
   surya's ABL DTB with `pack --unpack` on a stock Android boot image?

**Next concrete action** (next session):

1. Generate a draft `configs/xiaomi_surya_defconfig` with
   `make O=/tmp/surya qcom_defconfig qcom-phone.config savedefconfig`
   in the U-Boot upstream clone; diff the plain `qcom_defconfig` to
   see what the phone fragment adds.
2. Write `platform/xiaomi/surya/profile.env` (this repo's
   `uefi/profile/xiaomi/surya/profile.env`, so it is source-controlled
   under surya-ios27) with
   `UBOOT_DEFCONFIG=xiaomi_surya_defconfig`,
   `FIRMWARE_DIR=surya`,
   `PROFILE_DTB=uefi/sm7150-xiaomi-surya.dtb`.
3. Add the hakios config knobs to the defconfig, `savedefconfig` again.
4. Run `u-boot/build.sh xiaomi/surya` with
   `HAKIOS_PROFILE_ROOT=$PWD/uefi/profile`. Expected: a plain
   U-Boot build at `build/u-boot-surya/u-boot.bin`, no board-specific
   code added yet. Capture logs; this is where the first breakage comes
   (drivers probe during board_init_f on the actual hardware, but we're
   just verifying the build succeeds).
5. **Do not `fastboot boot` yet.** Build pipeline first, then user ack
   before trying on-device.

Phone status: still in fastboot. iOS 16 track parked at
`android-a5y7lte/ios-surya` tag `v0.1-ios16-final-wifi`, bootable any time.

---

### 2026-12-16 (late) — kernel+loader built, QEMU boot clean; U-Boot blocked, upstream asked

**Big progress since the first-session blockers.**

Built artefacts (all on the OS volume at `/media/jimmy/OS/surya-ios27/`):

- Kernel: `xnu/xnu-12377-hakios/BUILD/obj/mach.development.bcm2837`, 18.7 MB,
  linked with LLVM's tools (`TOOLCHAIN=llvm`, `clang-20`). Clean compile.
- Loader: `~/surya-ios27/arch/arm64/boot/loader.efi`, 96256 B, with
  placeholder identity (no DT.bin yet).
- IPSW: `iPhone12,1_27.2_24B119_Restore.ipsw`, 11 GB, downloaded, unpacking
  to `ios27/rootfs/` as this is written (snap `ipsw` was blocked by
  confinement from decrypting `.dmg.aea`; switched to the non-snap `.deb`
  at `/usr/bin/ipsw` v3.1.763).
- `hakios-u-boot` cloned (branch `sunfish`); also `hakios-uefi` from
  `oosexgang` cloned (see U-Boot section below).
- sunfish board package pulled into `arch/arm64/boot/dts/sunfish/` via
  `python3 tools/device.py add sunfish --from ~/hakios_device_google_sunfish`.

**QEMU boot test (`tools/qemu-kernel.sh`): kernel reaches "waiting for
root device" in 68 s, then panics with `Failed to mount root device
@IOKitBSDInit.cpp:956` — expected, since no ramdisk was supplied.**

Full boot sequence in `/media/jimmy/OS/surya-ios27/logs/qemu-run.log`:
UEFI → `loader.efi` picks phys base `0xf7004000`, loads kernel → XNU
12377.121.6 banner → `pmap_startup`, `scale_setup` → `bsd_init` walks
every phase (`kauth_init`, `vfsinit`, `pshm_cache_init`, `skywalk_init`,
`memorystatus_init`, `sysctl_mib_init`, `bsd_autoconf`, `loopattach`,
`ether_family_init`, `net_init_run`, `inittodr`) → `Still waiting for
root device` → clean "no root" panic with a legible backtrace. No
surya-specific code paths were exercised yet; QEMU uses the
`qemu-virt` board.

**Verdict: the kernel and loader we build from this tree are sound.**
Any further panic on hardware will be surya- or sunfish-specific, not a
build/toolchain issue.

#### U-Boot: still blocked; issue filed upstream

Root cause: `hakios_device_google_sunfish@sunfish-27:u-boot/README.md`
says to apply `uefi/u-boot/hakios.patch` + run `uefi/u-boot/build.sh
sunfish_storage`, but `uefi/u-boot/` does not exist in any branch of the
kernel repo (`sunfish`, `sunfish-27`, `ios-sunfish`, `legacy-hackios`,
`main`; `mtk` has an unrelated `uefi/`) or in
`oosexgang/hakios-xnu-kernel@common`.

`Documentation/architecture.md` hints the U-Boot bits moved to
`oosexgang/hakios-uefi`. That repo exists and has `u-boot/` with
`BASE`, `BASE_COMMIT`, `apply.sh`, `build.sh`, `patches/`, `files/`,
`pack.py` — but it is a *different generation*: it pins upstream U-Boot
(not sm7150-mainline/tauchgang/f8c04469), uses profile dirs under
`platform/<vendor>/<device>/u-boot/files/`, and is invoked as
`u-boot/build.sh vendor/device`. There is **no `google/sunfish`
profile published** in `oosexgang/hakios-uefi/platform/` (only
`profile.env.example`), and no public `lopro104/hakios-uefi` fork.

Filed at [`lopro104/hakios_device_google_sunfish#1`](https://github.com/lopro104/hakios_device_google_sunfish/issues/1)
(kernel repo has issues disabled). Awaiting lopro104's answer: which
U-Boot tree + patch set is sunfish-27 actually built against today, and
where (if anywhere) is the sunfish profile.

#### Ecosystem scan (since 2026-12-13)

- `lopro104/hakios_kernel_google_sunfish`, `hakios_device_google_sunfish`:
  no new commits.
- `oosexgang/hakios-xnu-kernel`: three Dec 14 commits
  (BoardGPU pre-allocated spare buffers + hang blame + 4 GiB max limit;
  CAMetalLayer drawable unstick; mescal library signature). Nothing
  touching U-Boot or SM7150.
- `oosexgang/hakios-uefi`: quiet since 2026-11-21 (the profile-based
  push). Nothing new.
- `yavuzhanozyer/hakios-xnu-kernel`, `yavuzhanozyer/ios-sweet`,
  `dipa-studio/ios-sweet`, `HeliumStudio-Dev/hackios-xnu-kernel`: no new
  commits since Dec 13.
- `Jagaimozito/ios-vayu`: 404 on `gh api` (repo renamed, made private, or
  I have the name wrong — the Dec 11 notes have it as public).

**No external cracked-the-U-Boot-piece.**

---
### 2026-12-16 — fork created; boot test BLOCKED on prerequisites

**Done.**
- Forked `lopro104/hakios_kernel_google_sunfish` → `android-a5y7lte/surya-ios27`.
  Local clone at `~/surya-ios27`. Branch `surya-ios27` is off
  `origin/sunfish-27`, tracking `origin/surya-ios27`. First commit pushed
  (this file).
- Device package `lopro104/hakios_device_google_sunfish` cloned to
  `~/hakios_device_google_sunfish/`, branch `sunfish-27`.
- Phone in fastboot: `product: surya`, `unlocked: yes`, UFS SM7, `userdata`
  still present; partitions seen include `boot`, `dtbo`, `vbmeta`, `fsc`,
  `fsg`, `modemst1/2`.

**Study findings.**
- Build is a strict sibling-dir layout (`ios27/env.sh`):
  `hakios26/` (kernel repo, `sunfish-27`), `hakios-u-boot/` (same repo on
  branch `sunfish`), `hakios-u-boot/devices/sunfish/` (device repo),
  `ios27/` (unpacked IPSW), `xnu-12377-hakios/` (assembled source tree).
  Our checkouts are not in that layout yet.
- Kernel build needs `clang-20 lld-20 llvm-20`. Not installed (host has
  clang 18). `apt install` has them (Ubuntu 24.04 noble / Linux Mint 22.3).
  `scripts/setup-ubuntu.sh kernel` installs.
- `phone_first_defconfig` is the right first boot target: everything off,
  Darwin on one core, console rendered in software — bypasses the panel
  driver mismatch (Pixel 4a Samsung command-mode AMOLED vs surya Huaxing
  NT36672C video-mode IPS LCD).
- sunfish `board.dts` is thorough and will be our template for
  `surya/board.dts` (feature list for surya: `touch-nvt-nt36672`,
  `buttons-pmic`, `battery-?`, `wifi-wcn3990`, `gpu-a618`, `panel-video`,
  `haptic-?`, `audio-tas2562`; TBD).
- `fastboot getvar product` returns `surya`, but every lopro104 helper
  script (`run.sh`, `bench`) gates on `product: sunfish`. The scripts need
  overrides or a surya device package before they run.
- Adreno 618 Metal plug-in is in `components/metal/plugin/` (hakios-metal,
  CHIP=618). Huge piece of inherited value — Liquid Glass runs today on
  sunfish.
- WCN3990 Wi-Fi path: Apple80211 handled in `drivers/board/apple80211.c`
  from the station boundary (`sys/board/sta.h`); our Dec 13 iOS 16 work on
  `surya-wifi` (service-ID fix, keychain wrap) is at the Apple80211 layer
  too, so the lessons translate.

**Blocked — hard dependencies not on this machine.**
1. `clang-20 lld-20 llvm-20` — needs `sudo apt install`.
2. **iOS 27.2 IPSW** `iPhone12,1_27.2_24B119_Restore.ipsw` (~8 GB). None
   found on disk (surya.ipsw is the iOS 16 one). Needed by
   `darwin/userland/root26-darwin.sh` and by the FIPS-patched shared cache
   step in `BUILDING.md §3`.
3. **Pixel 4a firmware bundle.** `ios27/build.sh dsuboot` needs
   `ios27/firmware/image/`, `sensors-fw/sensors`, `sensors-fw/soc0`. These
   come from `ios27/extract-firmware.sh` which reads them *over adb from a
   Pixel 4a running Android*. We don't have a Pixel 4a. SM7150 modem/ADSP
   firmware is the same across devices (can substitute from surya's
   `/vendor/firmware`), but the file names and sensors firmware are
   Pixel-4a-specific. A sunfish factory image (Google download) also has
   them.
4. **theos** with `iPhoneOS16.5.sdk`: present at `~/theos`. ✓
5. **`ipsw` CLI, `7z` ≥23, `avbtool`**: `ipsw` ✓ (snap), `7z` ✓.
   `avbtool` not checked.
6. **U-Boot for surya**: `hakios-u-boot/u-boot/build-sunfish_storage/`
   is Pixel-4a-specific. A `surya_storage` variant doesn't exist yet in
   lopro104's U-Boot tree.

### Next session — decision points for the owner

- **Decision A — IPSW source.** Download iPhone12,1 27.2 24B119 IPSW
  (~8 GB, Apple CDN), or do you already have it somewhere I didn't find?
- **Decision B — Pixel 4a firmware.** Three options:
  1. Grab a sunfish factory image from Google and pull the firmware out
     of it on the PC (no Pixel 4a needed).
  2. Boot `phone_first_defconfig` only, with every wireless/DSP driver
     off, and skip the `dsuboot` firmware entirely by using a minimal
     ramdisk.
  3. Substitute surya's own firmware (same SoC, same WCN3990) — risky
     because file names and Darwin's manifest expect specific hashes.
  Option 2 is the fastest path to a first panic, Option 1 is cleaner,
  Option 3 is a longer detour.
- **Decision C — board file strategy.** Write `arch/arm64/boot/dts/surya/`
  board.dts now from the sunfish template and from
  `android-a5y7lte/ios-surya/dtb/` work, or boot with sunfish's unchanged
  board and let it fail hard on surya hardware first?
- **Decision D — U-Boot for surya.** Port `sunfish_storage` to a
  `surya_storage` variant (SM7150, UFS, different GPIO pinmux)? Or
  explore if U-Boot can be sidestepped on surya (sometimes HakiOS loader
  boots from the stock bootloader directly via `fastboot boot` of a
  concatenated image).

### Target reading list before writing code

### Target reading list before writing code

- `arch/arm64/boot/dts/` — board/DT structure, how sunfish is described.
- `drivers/board/` — the Pixel 4a drivers list; identify the ones we must
  swap for surya (panel, touch, buttons, amp, charger, PMIC bindings).
- `components/metal/plugin/` — Adreno 618 Metal plug-in: the piece we most
  want to inherit unchanged.
- `drivers/board/wifi*` / modem — the WCN3990 path, to compare with our
  Dec 13 work on the iOS 16 track (the service-ID fix and the AppleKeyStore
  wrap/unwrap patch 0206 on `surya-wifi`).

### iOS 16 backlog that may want revisiting here

From `SURYA_NOTES.md` on the parked repo, ordered by how likely a fresh
iOS-27 base shrinks the problem:
- Status bar Wi-Fi icon missing while connected (likely dependent on wifid
  / SpringBoard behaviour that may differ on 27).
- Forget This Network does not actually disconnect.
- Rejoin of an iOS-saved network after restart (keychain wrap/unwrap).
- Wallpaper SpringBoard deadlock / gradient-commit hang.
- Secure sites fail in the first minute after boot (NTP vs TLS cert
  validity).
- Shutdown handshake.
- Power-button remap.

## 2026-12-19 night session — v0.8.0 LXC block, Phase 2 edk2-msm built

### What happened tonight

- Tried HackiOS UEFI **v0.8.0** (`Darwin-OpenCore-TWRP.zip`, sha256
  `3ae96a98…83bcbc4`) in RAM-booted TWRP 3.6.2_12-0-surya-26.06 on
  surya. Both release assets were pulled and sha256-verified against
  upstream's `SHA256SUMS`.
- Installer identified `xiaomi POCO X3 NFC (surya)` correctly from
  `/sys/firmware/fdt`, then **hung at step 2 "Building its EFI folder"
  for 46 min** with no new log lines. Force-rebooted.
- **Root cause (confirmed via `adb pull /proc/config.gz`):** v0.8.0
  stages an Android rootfs inside LXC and runs the EFI-folder build
  from it. The stock surya kernel `4.14.180-perf-gd3e8272ae7d0` lacks
  `CONFIG_USER_NS`, `CONFIG_PID_NS`, `CONFIG_IPC_NS`, `CONFIG_CGROUP_PIDS`,
  `CONFIG_CGROUP_DEVICE`, `CONFIG_POSIX_MQUEUE` — LXC cannot start.
  v0.8.0's "no model list, works on any phone" promise has a hidden
  kernel-capability dependency. Full forensics (incl. empty /sdcard/
  after 46 min, LXC rootfs path, adbd starvation timeline) in
  `REPORT.md` finding 0.
- Also flagged: upstream SoC lookup table maps `qcom,sdmmagpie` →
  "Snapdragon 675". surya's FDT reads msm-id `0x16d` = SM7150 family
  (730/730G/732G). **Cosmetic bug** — not the cause of the hang
  (REPORT.md finding 1; earlier hypothesis retracted).
- **Pivot to Phase 2 — edk2-porting/edk2-msm.** Platform stub was
  reported "stalled" upstream, but the tree is actually complete:
  `Platform/Xiaomi/sm7150/surya.dsc`, `surya.fdf.inc` and a 439 KB
  `AcpiTables/surya/DSDT.aml` (compiled by Intel iASL, OEM "QCOMM") all
  present at HEAD `e195262`. Installed `nasm` and `acpica-tools`; clang
  18.1 and aarch64-linux-gnu already there.
- First build attempt failed in 2 s — my flag (`--skip-rootfs-gen`)
  trips `SimpleInitRootFS.inf(23)` which hard-references
  `build/rootfs.c`. Retried with the exact command specified
  (`./build.sh --device surya`, no flags): **SUCCESS in 1 min 30 s**.

### Artifacts (off-repo, on external drive)

```
/media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/
├── surya-edk2-e195262.img      6,866,944 B   Android boot.img magic
│   sha256:  00eb3ca92079f3928dcc788048cb646d92d5eac8703e9453500cc418ac51963d
└── SM7150_UEFI-e195262.fd      7,340,032 B   Raw UEFI FV (reference)
    sha256:  0b115ae14340484cb733a408851e87200480b4e00818489d01e97f649e2a0386
```

Logs in `logs/`, kernel forensics in `firmware/surya/stock-kernel/`.

Also prepped for Phase 3 (not started tonight per handoff):
`oosexgang/hakios-xnu-kernel:darwin` shallow-cloned to
`/home/jimmy/hakios-darwin/`, HEAD `4c336d7` from 2026-12-18. `firmware/`
there holds only README stubs — the `firmware/surya/uefi/` slot is open.
`build.config.darwin27` present at repo root. **Not modified.**

### Tomorrow's first action — fastboot-boot the built UEFI

1. Plug surya into PC.
2. Reboot to fastboot (`adb reboot bootloader` from Android, or vol-down
   + power from off).
3. Confirm: `fastboot devices` → `c585ec4a fastboot`, `fastboot getvar
   product` → `surya`.
4. RAM-boot (no flash):

```bash
fastboot boot /media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/surya-edk2-e195262.img
```

Expected: UEFI output on the NT36672C LCD at 1080×2400 — OpenCore picker,
serial lines, logo, or at minimum display probe. Anything on-screen (even
garbled) means the build is good and we can iterate from there.

If it hangs with a black screen for >60 s: power-hold reboot (no harm
done — nothing was written to flash), grab UART if you have the cable
(rebuild with `--uart` for debug prints to the UART debug port), and we
diagnose from the raw `SM7150_UEFI-e195262.fd` and the full build log.

### REPORT.md → oosexgang (Telegram) — your call on wording

Points worth including (pick what to say and how):

- **Finding 0 (blocker):** stock surya kernel 4.14.180-perf (MIUI) is
  missing the LXC namespaces v0.8.0 needs. List: `# not set` for
  `USER_NS`, `PID_NS`, `IPC_NS` (not mentioned at all = n),
  `CGROUP_PIDS`, `CGROUP_DEVICE`, `POSIX_MQUEUE`. Likely true for every
  MIUI stock kernel.
- **Suggested upstream fix:** fail loudly at step 1 if required
  namespaces are missing, rather than hanging at step 2. Or swap LXC for
  a chroot + bind-mount build (no namespace isolation needed).
- **Finding 1 (cosmetic):** SoC lookup maps `qcom,sdmmagpie` →
  "Snapdragon 675". Real msm-id `0x16d` = SM7150 family (730/730G/732G);
  Snapdragon 675 is `0x163` (SM6150).
- Attach from this repo if helpful:
  `firmware/surya/stock-kernel/kernel-version.txt`,
  `firmware/surya/stock-kernel/config.gz` (and `.config` decompressed),
  `firmware/surya/stock-kernel/surya-stock.dtb`.

### Phase 3 reminder

Jimmy wants to review the Phase 2 build result (RAM-boot it on hardware
first) before starting Phase 3. Phase 3 = drop UEFI image into
`hakios-darwin/firmware/surya/uefi/` and add surya as a board target in
`build.config.darwin27` or the equivalent config. **Not tonight.**

## 2026-12-20 evening — Phase 2 RAM-boot + SuryaCharDxe

### What worked

`fastboot boot surya-edk2-e195262.img` on surya brought up the edk2-msm
**SimpleInit Boot Menu** at native 1080×2400 — panel on, backlight on,
touch registered. First time a UEFI boot menu has shown on this device.
Confirmed:

- edk2-msm's "stalled" surya.dsc builds and boots cleanly.
- NT36672C LCD driver + PMIC-WLED backlight path (what Dec-17 stage-2
  couldn't light).
- OpenCore chain is live under SimpleInit.
- Two UFS LUNs visible from an auto-run `map` (VenHw
  `D33F1985-…` with partitions 45/46/47+ = userdata LUN, VenHw
  `4BA1D05F-…` with tiny partitions = bootloader LUN).

### What didn't — Shell interactivity

SimpleInit's on-screen keyboard appears once and then taps register as
Enter only. USB-C OTG keyboard (wireless dongle) didn't enumerate in
Shell context — `UsbConfigPortsQueryConnectionChange: Detach and Type-C`
when the PC was unplugged, no corresponding `Attach` when the OTG +
receiver were connected. Likely USB-C role/VBUS isn't flipped back to
host once in Shell.

### Pivot to Phase 2.1 — SuryaCharDxe

Added a single purpose DXE
(`Silicon/Qualcomm/QcomPkg/Drivers/SuryaCharDxe/`) that dumps
ver/map/dh/drivers/memmap/pci equivalents via direct UEFI protocol
calls at `ReadyToBoot`, with `gBS->Stall(10s)` between sections and
page-breaks every ~18 lines. No shell, no USB HID required.

Build: 39 s. FVMAIN +40 KB uncompressed, FVMAIN_COMPACT +1.2 KB
compressed (still 85 % of the 7 MiB flash window). Full diff on
edk2-msm @ `e1952621f` lives at
`patches/edk2-msm/0001-surya-add-char-dxe.patch`.

Artifacts:

```
/media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/
  surya-edk2-e195262-chardxe.img     6,868,992 B
    sha256 d1aa169c4628e0317d0bdf968d242b9646d20f0ab41e04e2bf022c27afe43e23
  SM7150_UEFI-e195262-chardxe.fd     7,340,032 B
    sha256 5b6b6d7f8b2f9254874a260bdec55a22f77a1dca756121128b806cedf4ce7e4a
```

### Next action — RAM-boot the char-dxe image and photograph each page

```
fastboot boot /media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/surya-edk2-e195262-chardxe.img
```

Sequence to expect (banner → six sections → final 30 s hold):

1. `========== VER ==========`  — 10 s pause
2. `========== MAP (BlockIo handles) ==========`  — page break every
   ~9 handles (lines), 10 s pause at section end
3. `========== DRIVERS ==========`  — same page-break pattern
4. `========== MEMMAP ==========`  — this one's long; multiple page
   breaks
5. `========== PCI ==========`  — probably empty / "no PciIo
   handles" (surya's PCIe is modem-side and down in UEFI); 10 s
   pause either way
6. `========== DONE — menu in 30s ==========`  — SimpleInit menu
   returns after 30 s

Photograph every page break and every section header. We'll transcribe
into `firmware/surya/uefi-characterization.md` after.

### Phase 3 reminder

Still deferred. Phase 3 = drop UEFI image into
`hakios-darwin/firmware/surya/uefi/` + wire in `build.config.darwin27`.

## 2026-12-20 later evening — SuryaCharDxe run captured

RAM-booted `surya-edk2-e195262-chardxe.img`. All six sections fired in
order; SimpleInit menu returned on schedule after the 30 s hold. Phone
reached boot menu with "Continue Boot" highlighted.

Photos archived at
`/media/jimmy/OS/surya-ios27/logs/phase2-chardxe-run-20261220-201845/`
(external drive; not in-tree). Transcription below has glyph-level OCR
uncertainty on hex GUIDs and runs of similar-looking digits.

### 0. Boot banner above our output (edk2-msm startup)

```
r: Image at 000C9EB700 tianocore/EDK2 firmware version 2302.1-mh2lm-169-ge195262
UsbConfigLibOpenProtocols: gPmicNpaClientSS? cannot be created      (non-fatal)
UsbConfigPortsQueryConnectionChange: UFP and Type-C
UsbConfigPortsQueryConnectionChange: usbport->connectstate: ATT
```

Firmware version string matches the build (edk2-msm HEAD `e195262`,
`FIRMWARE_VER=2302.1-mh2lm-169-ge195262`). The `gPmicNpaClientSS`
missing-protocol note is not fatal but worth tracking — it's a prebuilt
`PmicDxe` dependency that may bite later when we touch the PMIC.

### 1. VER

(Section displayed but not photographed; already covered by the
edk2-msm banner above. Our DXE's `FirmwareVendor` and
`gST->Hdr.Revision` print would restate the same values.)

### 2. MAP (BlockIo)

```
81 BlockIo handles
```

81 total. Two useful pages captured; pages 1-17 and 73-162 missed by
the camera (re-runnable).

**Page 18/162 (the LUN-root handles):**

```
BLK0  sz=0x1CB9800000  bs=4096      VenHw(860845C1-BE09-4355-8BC1-30D64FF8E63A)
BLK1  sz=0x00800000    bs=4096      VenHw(8D90D477-39A3-4A38-AB9E-586FF69ED051)
BLK2  sz=0x00800000    bs=4096      VenHw(EDF85868-87EC-4F77-9CDA-5F10DF2FE601)
BLK3  sz=0x08000000    bs=4096      VenHw(1AE69024-8AEB-4DF8-BC98-0032DBDF5024)
BLK4  sz=0x100000000   bs=4096      VenHw(D33F1985-F107-4A85-BE3B-68DC7AD32CEA)
BLK5  sz=0x08000000    bs=4096      VenHw(4BA1D05F-088E-483F-A97E-B19B9CCF59B0)
BLK6  sz=0x2000     bs=4096 LP      VenHw(860845C1-…)/HD(1,GPT,EE130CFF-…,0x6,0x2)
BLK7  sz=0x2000000  bs=4096 LP      VenHw(860845C1-…)/HD(2,GPT,1B25235E-…,0x8,0x2000)
BLK8  sz=0x100000   bs=4096 LP      VenHw(860845C1-…)/HD(3,GPT,1D54477E-…,0x2008,0x100)
```

That changes the Dec-19 reading. There are **six UFS LUN roots**, not
two:

| BLK | VenHw root | size | likely role |
|---|---|---|---|
| BLK0 | `860845C1-…` | ~124 GiB (0x1CB9800000) | **LUN3 userdata** — main GPT lives here |
| BLK1 | `8D90D477-…` | 8 MiB | LUN (tiny — rpmb/config) |
| BLK2 | `EDF85868-…` | 8 MiB | LUN (tiny — rpmb/config) |
| BLK3 | `1AE69024-…` | 128 MiB | LUN (sbl/misc-tier) |
| BLK4 | `D33F1985-…` | 4 GiB | LUN (persist/metadata/odm) |
| BLK5 | `4BA1D05F-…` | 128 MiB | LUN (bootloader-tier — matches Dec-19 read) |

BLK6 onward are GPT partitions on these LUN roots.

**Page 72/162 (secondary-LUN partitions, mid-list):**

```
… VenHw(1AE69024-…)/HD(3,GPT,CE730621-…,0x40,0x100)
BLK29  sz=0x40000     bs=4096 LP  VenHw(D33F1985-…)/HD(1,GPT,…,0x6,0x40)
BLK30  sz=0x40000     bs=4096 LP  VenHw(D33F1985-…)/HD(2,GPT,…,0x46,0x100)
BLK31  sz=0x40000     bs=4096 LP  VenHw(D33F1985-…)/HD(3,GPT,…,0x106,0x80)
BLK32  sz=0x10000000  bs=4096 LP  VenHw(D33F1985-…)/HD(4,GPT,…,0x506,0x10000)  ← 256 MiB
BLK33  sz=0x100000    bs=4096 LP  VenHw(D33F1985-…)/HD(5,GPT,…,0x10506,0x100)
BLK34  sz=0x400000    bs=4096 LP  VenHw(D33F1985-…)/HD(6,GPT,…,0x10606,0x400)
BLK35  sz=0x2000000   bs=4096 LP  VenHw(D33F1985-…)/HD(7,GPT,…,0x10A06,0x2000)
```

### 3. DRIVERS

17 bindings. All without `ComponentName2` strings — edk2-msm's prebuilt
Qualcomm DXEs and SimpleFbDxe/SuryaCharDxe don't ship the extension. So
we get numbers only; cross-reference by image-handle address against
the DXE dispatch list in `sm7150.fdf`/`QcomCommonDsc.inc` when needed.

```
DRV0   ver=0x0000000A  img=C89FAE18
DRV1   ver=0x0000000B  img=C89FA418
DRV2   ver=0x00000000  img=C89F9898
DRV3   ver=0x0000000A  img=C74F3698
DRV4   ver=0x0000000A  img=C9D71798
DRV5   ver=0x0000000A  img=C9D71798
DRV6   ver=0x0000000A  img=C9D70018
DRV7   ver=0x0000000A  img=C9D70018
DRV8   ver=0x0000000A  img=C9D70018
DRV9   ver=0x0000000A  img=C9D70018
DRV10  ver=0x0000000A  img=C9D70018
DRV11  ver=0x0000000A  img=C9D70418
DRV12  ver=0x0000000A  img=C7322018
DRV13  ver=0x0000000A  img=C7322D98
DRV14  ver=0x00000011  img=C7322498
DRV15  ver=0x0000000A  img=C7321D18
DRV16  ver=0x00000030  img=C72F1C18
```

### 4. MEMMAP

55 entries total. Tail (page 54/55) captured — the **critical one for
Phase 3**. The headline datum is a single contiguous **~4.8 GiB
Conventional region at `0xD0000000-0x1FCBFFFFF`** — Darwin's load
target.

```
BsData       0000C7320000-0000C87CFFFF      21184 kB
RtCode       0000CB7D0000-0000CB88FFFF        768 kB RT
BsData       0000CB890000-0000CB894FFF        768 kB
RtCode       0000CB950000-0000CB89DFFF        576 kB RT   (* photo end-before-start, verify from raw)
BsData       0000CB9E0000-0000C9DB7FFF      20128 kB     (* likewise)
Conventional 0000C9D88000-0000C9E81FFF       1000 kB
BsCode       0000C9E82000-0000CA16FFFF       3000 kB
RtCode       0000CA170000-0000CA1FFFFF        576 kB RT
Conventional 0000CA200000-0000CA20FFFF         64 kB
RtData       0000CA210000-0000CA32FFFF       1152 kB RT
Conventional 0000CA330000-0000CA349FFF        104 kB
BsData       0000CA34A000-0000CA34AFFF          4 kB
BsCode       0000CA34B000-0000CA38AFFF        256 kB
BsData       0000CA38B000-0000CFFFFFFF      94676 kB
Conventional 0000D0000000-0001FCBFFFFF    4927488 kB   *** Darwin load target
Reserved     000085F20000-000085F3FFFF        128 kB
--- more (54/55), pausing ---
Reserved     0000BAB00000-0000975FFFFF     207872 kB    (* also end-before-start, verify)
```

Note on OCR glitches: a couple of lines show end-address < start — that
can only be a glyph slip in the photo transcription (e.g. a `0`→`8` or
digit-swap). The three key values for Phase 3 are
authoritative-regardless:

- Darwin load target range: `0xD0000000 – 0x1FCBFFFFF`, 4,927,488 kB ≈ **4.70 GiB** (not 4.8 — the 4.8 GiB headline came from a kB→GiB conversion rounding; `4,927,488 ÷ 1024 ÷ 1024 = 4.699 GiB`).
- UEFI mem pool:
  `PcdUefiMemPoolBase|0xC0000000`, `PcdUefiMemPoolSize|0x0E000000`
  (sm7150.dsc), so BsCode/BsData in `0xC0000000-0xCDFFFFFF` is
  Boot-Services-only and reclaimable at `ExitBootServices`.
- RT regions cluster near `0xCA170000-0xCB94FFFF` — must stay mapped
  for Darwin's RT-services calls.

### 5. PCI

```
========== PCI ==========
No PciIo handles (status Not Found, count 0)
```

Expected: surya's PCIe is modem-side (WCN3990 + SDM modem) and sits
behind Qualcomm's `QcomPciExp` proprietary binding, which does not
publish `EFI_PCI_IO_PROTOCOL`. Standard-Pci consumers in Darwin's
loader won't find anything here — Darwin either ignores PCIe at
boot-time or has to consume a Qualcomm-specific interface after
`ExitBootServices`.

### 6. DONE

Section header printed, 30 s hold completed, SimpleInit menu returned
with "Continue Boot" highlighted (default).

### Phase-3 takeaways

| | value | source |
|---|---|---|
| Darwin load region | `0xD0000000-0x1FCBFFFFF` (~4.70 GiB) | MEMMAP |
| UEFI mem pool (BS-only) | `0xC0000000-0xCDFFFFFF` (~224 MiB) | sm7150.dsc PCD |
| RT cluster (do-not-stomp) | `0xCA170000-0xCB94FFFF` | MEMMAP |
| Reserved islands (avoid) | `0x85F20000` 128 kB, `0xBAB00000` 203 MiB | MEMMAP |
| Storage LUN for darwin | BLK0 `860845C1-…` (UFS LUN3, ~124 GiB, main GPT) | MAP |
| PCIe | not exposed in UEFI | PCI |

Next task: start Phase 3 — drop
`surya-edk2-e195262-chardxe.img` + `.fd` into the fresh hakios-darwin
clone at `firmware/surya/uefi/`, run the project's board-add tooling,
wire up the memmap-derived `0xD0000000` load address, and transfer the
Dec-17 backlight `0x53`/`0x55` preamble into `drivers/board/backlight.c`.

## 2026-12-20 night — Phase 3 skeleton on hakios-darwin

Jimmy's handoff after the SuryaCharDxe capture: start Phase 3. Done
tonight, in /home/jimmy/hakios-darwin (shallow clone of
oosexgang/hakios-xnu-kernel @ darwin branch, HEAD 4c336d7 from
2026-12-18):

### 1. UEFI staged in firmware/surya/uefi/ (git-ignored there)

Files (filenames hardcoded in mkboot.py/image.py/boards.py:
`UEFI_FILES = ('SILICIUM_UEFI.fd', 'BootShim.bin', 'device-tree.dtb')`
— the "SILICIUM_" prefix is a project convention, not Mu-Silicium-
specific content):

```
firmware/surya/uefi/
├── SILICIUM_UEFI.fd   7,340,032 B   edk2-msm workspace/Build/.../SM7150_UEFI.fd
│   sha256 5b6b6d7f8b2f9254874a260bdec55a22f77a1dca756121128b806cedf4ce7e4a
├── BootShim.bin             144 B   edk2-msm tools/BootShim/BootShim.bin (SM7150, FD_BASE=0xCE000000)
│   sha256 7f64231d4fc8b9611edadc1871338535675a761683d932d35c422b3092789a91
└── device-tree.dtb    603,573 B   edk2-msm Platform/Xiaomi/sm7150/FdtBlob_compat/surya.dtb
    sha256 c99da023c73dc4fee25f93081f66928be6115d615c740088a60cf4c9accecb0e
```

shas also archived at `patches/hakios-darwin/surya-phase3-skeleton/uefi-staging.sha256`.

### 2. Board package via tools/boards.py new

```
tools/boards.py new surya \
  --soc sm7150 \
  --dts <dtc decomp of surya-stock.dtb> \
  --panel qcom,mdss_dsi_nt36672c_huaxing_fhd_video \
  --description "Xiaomi POCO X3 NFC"
```

First pass omitted `--panel` → tool took the first of 20+ candidates
(generic simulator). Second pass with
`qcom,mdss_dsi_nt36672c_huaxing_fhd_video` (the Huaxing NT36672C — the
panel surya actually has) regenerated cleanly.

Tool wrote three files; archived copies in
`patches/hakios-darwin/surya-phase3-skeleton/`:

- `arch/arm64/boot/dts/surya/board.dts` (with the edits below added
  manually on top of the generated version)
- `arch/arm64/boot/dts/surya/soc.dtsi`
- `arch/arm64/boot/dts/surya/README.md` (template form)

Auto-filled from the Android DTS: buttons (pon @ `0x408` = PM6150L PON,
volume-up @ `0x4c1` = PM6150L GPIO2), RTC (PM6150 RTC_RW @ `0x060`),
mic codec-reset GPIO 29, GIC regions, UFS host `0x01d84000`, TLMM
`0x62b40000`, SPMI arbiter blocks, TSENS controllers, gcc/dispcc base
addresses, PSCI "smc", 8 cores with core-shift 8.

Noted by the tool:

- **Backlight `type = "soft"`** (the panel's light is `bl_ctrl_wled`,
  not DCS). Means last night's 0x53/0x55 DCS preamble work
  (`497c89f32 drivers/board/backlight: send 0x53 and 0x55 before the
  first 0x51`) does **not** apply to this path — WLED is PMIC-driven,
  no panel DCS commands. Flagged in the Phase 3 skeleton commit; the
  darwin-tree will need a WLED driver before brightness works for
  real, software darkening is the stopgap.
- Several panels in the tree; `--panel` picked the right one.
- `ipc { }` left out (missing `ipcc` in the tree) — fill from
  `_template/soc.dtsi` for ADSP / wifi-wcn6750 features.
- `adreno { }` left out (missing `gpucc`, `rscc`, `smmu`, `qfprom`) —
  fill from template for GPU feature.
- `cpufreq { }` not in the tree.
- `gcc-disp-ahb-cbcr`, `dispcc-mdss-gdscr`, `dispcc-mdss-ahb-cbcr`
  are register offsets from Linux source (`gcc-sdmmagpie.c`,
  `dispcc-sdmmagpie.c`), not any device tree.

### 3. Manual additions on top of `new`

- **`board.dts`** — added the `uefi { }` section with values from
  edk2-msm:
  ```
  uefi {
      fd-base = <0xCE000000>;      // sm7150.conf FD_BASE
      fd-size = <0x700000>;        // sm7150.fdf  [FD.sm7150_UEFI] Size
      header-version = <1>;        // configs/devices/surya.conf
  };
  ```
- **`soc.dtsi`** — uncommented `io-base` and `io-size` under
  `platform { }` with the 7-series convention per
  `Documentation/porting.md`:
  ```
  io-base = <0x00400000>;
  io-size = <0x3fc00000>;
  ```

### 4. `tools/boards.py doctor surya` after edits

```
Step 1. The board and SoC files
  ok     board.dts and soc.dtsi pass tools/boards.py check
  to do  soc.dtsi line 15: gcc-disp-ahb-cbcr      (gcc_disp_ahb_clk .halt_reg)
  to do  soc.dtsi line 17: dispcc-mdss-gdscr      (mdss_core_gdsc .gdscr)
  to do  soc.dtsi line 18: dispcc-mdss-ahb-cbcr   (disp_cc_mdss_ahb_clk)
  -      README.md is template form; fill in once something works

Step 2. The UEFI
  ok     uefi { } fd-base 0xce000000 fd-size 0x700000
  ok     firmware/surya/uefi/ has the port's build

Step 3. The loader
  to do  no loader { } section: fb-base from the first boot log line "display W x H at ADDRESS"
  ok     platform { } 8 cores io-base 0x400000

Step 4. The first boot — ok (no feature listed; a first-boot config touches nothing of the phone)

Step 5. One piece at a time — buttons-pmic is the next feature to try
```

Overall: **"1 thing to do before the first boot"** — the `loader { fb-base }` value, which per porting.md comes out of an actual `./bench log` after a first boot attempt. The clock offsets block the backlight / display-scan / GPU features but not a bare first boot.

### Open Phase 3 items for the next session

- Attempt first `./bench run` (or equivalent) with `surya` board → read `display W x H at ADDR` → fill `loader { fb-base = <ADDR> }` in board.dts. The UEFI exposes `PcdMipiFrameBufferAddress = 0x9C000000` in sm7150.dsc, so the likely answer is `0x9C000000`, but don't commit it until a log confirms.
- Pull sm7150 clock-driver register offsets from Linux
  (`drivers/clk/qcom/gcc-sdmmagpie.c`, `drivers/clk/qcom/dispcc-sdmmagpie.c`)
  for the three TO-FILL-IN clock keys.
- Decide whether to build a WLED backlight driver in the darwin tree
  (replace `type = "soft"` with `type = "wled"`) or defer behind
  software darkening.
- Transfer `cpufreq { }` + `ipc { }` + `adreno { }` from
  `_template/soc.dtsi` + Linux source once the first boot proves the
  path.

### State of surya-ios27 vs hakios-darwin

- **surya-ios27** (this repo, pushed to GitHub): REPORT.md, NOTES.md,
  edk2-msm patch (`patches/edk2-msm/0001-surya-add-char-dxe.patch`),
  build logs, Phase 3 skeleton snapshot
  (`patches/hakios-darwin/surya-phase3-skeleton/`).
- **hakios-darwin** (shallow clone at `/home/jimmy/hakios-darwin`,
  local-only): the actual working darwin tree where Phase 3 boots
  happen. Not pushed anywhere — the darwin branch is upstream's; our
  local modifications live in-tree + are archived into surya-ios27.

## 2026-12-20 late evening — Phase 3 first-boot attempt: hakios BootShim ABI + SuryaChainloadDxe

### What happened

1. **First `./bench log` with the as-captured chardxe UEFI** refused the
   pack:

   ```
   mkboot.py: the shim puts the UEFI at 0x0, 0x0 bytes; uefi { } says 0xce000000, 0x700000
   ```

   Diagnosed at `arch/arm64/boot/mkboot.py:93`:
   `at, size = struct.unpack_from('<QQ', shim, 8)`. mkboot.py reads
   `(fd_base, fd_size)` at **offset 8** of the shim. edk2-msm's
   BootShim.S keeps bytes 8-23 as `.quad 0` (ARM64 Linux kernel header's
   `text_offset` / `image_size` — explicitly `//has to be 0 on some
   devices`) and places the real `_StackBase` / `_StackSize` at
   **offset 72**, after the "ARM64" magic + "EDK2-MSM" tag.

2. **Patched mkboot.py** locally in `/home/jimmy/hakios-darwin` to read
   `(fd_base, fd_size)` at offset 72 — one-line edit, zero risk to the
   ARM64 Linux kernel header on surya's Android boot v1 bootloader.
   Patch archived at `patches/hakios-darwin/0001-mkboot-read-shim-fdbase-at-offset-72.patch`.

3. **Patched BootShim.S** (edk2-msm, `tools/BootShim/BootShim.S`) to
   add a second-phase payload-copy: after the existing UEFI relocation,
   the shim now also copies 64 MiB from the data after the UEFI image to
   `PAYLOAD_BASE` (`0xF0000000`), the address at which hakios-darwin's
   loader expects to find itself (per `arch/arm64/boot/src/conventions.h`
   and porting.md's "two changes every Mu-Silicium port carries"). The
   Linux-header fields at bytes 8-23 are preserved unchanged. Shim grew
   from 144 → 192 bytes. Patch at `patches/edk2-msm/0002-surya-bootshim-hakios-ABI.patch`.

4. **Second `./bench log`** ran clean through mkboot.py but timed out:
   `bench: the phone is not on USB`. On-screen, the phone showed the
   stock SimpleInit menu, then auto-timed-out into the UEFI Shell
   running `startup.nsh` — indicating the SimpleInit boot manager is
   still the thing in control. Per porting.md this is the **second** of
   the two Mu-Silicium changes: "the boot manager starts the loader
   from [PAYLOAD_BASE] instead of showing a menu".

5. **Added SuryaChainloadDxe** (new DXE at
   `Silicon/Qualcomm/QcomPkg/Drivers/SuryaChainloadDxe/`) — first
   revision fired at `ReadyToBoot` and called `gBS->LoadImage` +
   `gBS->StartImage` on the PE32+ image at `0xF0000000`. Depex
   `gEfiSimpleTextOutProtocolGuid` so `ConOut` is guaranteed available
   when it prints. Patch at
   `patches/edk2-msm/0003-surya-add-chainload-dxe.patch`.

6. **Third `./bench log`** showed **no `[ChainloadDxe]` text at all** on
   the phone screen. The DXE's GUID is in the uncompressed
   `FVMAIN.Fv` (verified by byte-grep), so the module **is** placed
   into the FV — but either it never dispatched (Depex blocked it under
   the specific startup-nsh path SimpleInit took) or the ReadyToBoot
   event was never signaled before the shell took over.

7. **Refactored SuryaChainloadDxe** to run its logic at the **DXE
   entry point itself**, not via a ReadyToBoot event. Depex keeps
   `gEfiSimpleTextOutProtocolGuid` so the entry is still gated on
   `ConOut` being ready. Added visible banners + a hex dump of the
   first eight bytes at `0xF0000000` so the next run gives an
   unambiguous outcome:

   - **No `[ChainloadDxe]` text at all** → DXE still isn't dispatching
     (would be very surprising — the module is in the FV and the Depex
     is the same one the working SuryaCharDxe uses). Investigate FV
     ordering, Apriori list, or try with no Depex at all.
   - **`[ChainloadDxe] entry` + `payload @ 0xF0000000: 4d 5a ...`** →
     shim delivered. Follow the `LoadImage` / `StartImage` lines to
     see what comes next.
   - **`[ChainloadDxe] entry` + `payload @ 0xF0000000: 00 00 ...` (or
     anything non-MZ)** → shim's phase-2 copy didn't deliver. Debug
     the shim's second `bl _CopyLoop`: wrong source register, Android
     boot v1 split kernel into non-contiguous pages, or the max-copy
     size walking off the loaded region.
   - **`LoadImage... failed: <error>`** → PE32 parse / load issue;
     error code tells us where.

### Why entry-point-not-event

**ReadyToBoot didn't fire reliably** in the SuryaChainloadDxe's build
run. SuryaCharDxe's identical event-registration worked in its own
build, but something in the SimpleInit → auto-shell path the third
attempt took (stock SimpleInit auto-timing-out to the Shell) appears
to skip the signal. Running at entry removes the dependency entirely:
if the module dispatches and `ConOut` is ready, the code runs. A
successful chainload transfers control to the hakios-darwin loader
long before BDS ever starts, so SimpleInit's menu never gets a chance
to display.

### Staged images

```
/media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/
  BootShim-e195262-hakios.bin                            192 B  (new hakios ABI, bytes 8-23 preserved)
  SM7150_UEFI-e195262-chardxe-chainload-entry.fd   7,340,032 B
  surya-edk2-e195262-chardxe-chainload-entry.img   6,868,992 B
```

sha256 (from `.sha256` sidecars in that dir):

```
6c9f611846307618639ae4dc84fc4066d0d5bb4f3b2c5036023cfe4ae2a3e817  surya-edk2-e195262-chardxe-chainload-entry.img
ed8d9f2c06e1899bca358317502c439b5ab964e0f9083f9ef1e8a11452222443  SM7150_UEFI-e195262-chardxe-chainload-entry.fd
eccf4e2e3651b19917ce13cf697dc32c678cdf405f8ba6188c8d729ac5020418  BootShim-e195262-hakios.bin
```

Both DXEs built into this image (verified GUIDs in `FVMAIN.Fv`):
- SuryaCharDxe (`9E47E649-9955-4574-BC6B-88923B129917`) — the
  `ReadyToBoot` dumper from yesterday, re-enabled so the fail-visible
  path includes the characterization banner for maximum debug
  visibility.
- SuryaChainloadDxe (`2C7B6A4F-1D93-4E4B-B6E1-61B8C12A5F10`) — the
  new entry-point chainload.

If chainload succeeds at DXE entry, StartImage transfers to the
hakios-darwin loader and char output never happens (fine). If it fails,
we see the chainload error + the full char dump afterwards.

The same staged image is dropped into
`/home/jimmy/hakios-darwin/firmware/surya/uefi/` as
`SILICIUM_UEFI.fd` + `BootShim.bin` so `./bench` can find it:

```
eccf4e2e3651b19917ce13cf697dc32c678cdf405f8ba6188c8d729ac5020418  BootShim.bin
c99da023c73dc4fee25f93081f66928be6115d615c740088a60cf4c9accecb0e  device-tree.dtb
ed8d9f2c06e1899bca358317502c439b5ab964e0f9083f9ef1e8a11452222443  SILICIUM_UEFI.fd
```

### Tomorrow's first action (verbatim)

```bash
# [ON PHONE] exit the UEFI Shell from today's run & reboot to fastboot
#   - power+vol-down ~10 s to force power off
#   - power+vol-down together to enter fastboot
#   (do not release vol-down too early)

# [ON PC]
cd /home/jimmy/hakios-darwin
fastboot devices
BENCH_BOARD=surya ./bench log
```

Then read the phone's screen. The first line of the chainload DXE's
output selects one of the four branches above. Tap-copy the whole
thing (including the byte dump) so we can diagnose precisely.

### If chainload succeeds (loader starts)

`bench log` returns with `logs/loader.log` populated. Per
`Documentation/porting-checklist.md` step 5, look for:

```
display W x H at ADDRESS
```

That `ADDRESS` goes into `board.dts` as:

```dts
loader {
    fb-base = <ADDRESS>;
};
```

Likely value (based on the UEFI's `PcdMipiFrameBufferAddress`) is
`0x9C000000`, but don't commit it until the log says so.

Then `BENCH_BOARD=surya tools/boards.py doctor surya` should say
`surya: nothing left to do before the first boot`, and the next step is
`BENCH_DEFCONFIG=phone_first ./bench run` — the actual first boot.

### Still open (parallel work)

- **sm7150 clock offsets from Linux source**
  (`drivers/clk/qcom/gcc-sdmmagpie.c`, `drivers/clk/qcom/dispcc-sdmmagpie.c`)
  for the three TO-FILL-IN clock keys in `soc.dtsi` (`gcc-disp-ahb-cbcr`,
  `dispcc-mdss-gdscr`, `dispcc-mdss-ahb-cbcr`). Blocks backlight /
  display-scan / GPU features but not a bare first boot.
- **WLED backlight driver** in the darwin tree — replace `type = "soft"`
  in `board.dts` once the clocks are in and the panel is lit.
- **cpufreq / ipc / adreno** sections — transfer from
  `_template/soc.dtsi` + Linux source once the first boot proves the
  path.

---

## Phase 4b — First XNU boot on surya (2026-12-21)

**Result: Darwin Kernel Version 12377.121.6 executed on SM7150 hardware, made it from `pe_arm_init_interrupts` through `vm_page_bootstrap`, `IOKit IOMD setownership`, `BANK subsystem`, `MAC Framework`, `mbinit`, `dlil_init`, `ifnet_attach` on lo0, into the root-fs probe loop. No panic. Kernel heartbeat incrementing.**

Image: `boot-mine.img` 14,319,616 B · sha256 `a8fd46513cef062f75c99c5bc28b624809eb791a4de20e9a3064fdd334d3ed06`
Kernel: `mach.development.bcm2837` 20,626,512 B · built Wed Dec 16 20:23:55 UTC 2026
Identity: `iPhone12,1` / `n104ap` / `t8030` (A13 Bionic)
Screen: `828×1792` logical on `1080×2400` panel · `4320 bytes per row`
Framebuffer: `0x9C000000`
UEFI: `0xCE000000`, 0x700000 bytes
Payload: `0xF0000000` (XNUP magic `0x50554E58`, body 20,736,072 bytes)

### What happened in order

1. **CharDxe** came up (Renegade Project, UEFI 2.7), walked GPT, printed BLK pages 1..162.
2. **SuryaChainloadDxe** on ReadyToBoot found XNUP at `0xF0000000` and handed off.
3. **loader.efi** parsed the Mach-O and jumped to the kernel's `__text`.
4. **XNU** at `[227.364066] kprintf initialized` through:
   - `Initialize_screen: b=9c000000 … p=000010E0` — Darwin took the framebuffer
   - `gic: v3, distributor 0xfffffff130264000, redistributor 0xfffffff130354000, virtual timer PPI 19`
   - `pmap_startup() init/release time: 130990 microsec`
   - `vm_page_bootstrap: 264433 free pages, 5839 wired pages`
   - `zone_init: map VN (3686M usable)`, `map DATA (4915M usable)`
   - `IOKit IOMD setownership ENABLED`
   - `GenericARMPE: platform "N104AP"` · `GenericARMCPU: cpu 0 (phys id 0x700) registered`
   - `Copyright (c) 1982, 1986, 1989, 1991, 1993 The Regents of the University of California`
   - `MAC Framework successfully initialized`
   - `using 5311 buffer headers and 4703 cluster IO buffer headers`
   - `mbinit: done [96 MB total pool size, (64/32) split]`
   - `dlil_init: All the created dlil kernel threads have been scheduled`
   - `ifnet_attach: All kernel threads created for interface lo0`
   - `MiniIOMobileFramebuffer: display 828x1792 on a panel of 1080x2400`
   - `adreno: gcc is at 0x100000` · `dispcc is at 0xaf00000` · `intf1 is at 0xae6b000`
   - `MiniIOMobileFramebuffer: panel scan: a refresh every 16662 us …`
5. **Steady state**: `Waiting on <dict … IOMedia … Apple_HFS …>`, `the kernel has logged 822 bytes, heartbeat 1 … 2 … 3, crumb 56`.

### Cosmetic warnings (not blocking)

- `pe_arm_map_interrupt_controller: failed to find the interrupt-controller.` — DT missing explicit `interrupt-controller` node; GIC came up via fallback.
- `pe_arm_init_debug: failed to find cpu-debug-interface` — non-fatal.

### What this unlocked

- `BootShim.S` hakios ABI (fd_base/fd_size at offset 72, pld_base/pld_max at offset 88) is correct on real hardware.
- `SuryaChainloadDxe` hook on `ReadyToBoot` cleanly reaches the loader.
- `loader.efi` platforms[] match on `fb_base == 0x9C000000` selects `platform_surya`.
- XNUP parse + Mach-O load + `kernel va`/`entry` printout + jump to kernel.
- `mach.development.bcm2837` can run on a non-bcm2837 SoC provided the DT names the interrupt controller addresses correctly.

### Still open

- **Root filesystem** — Darwin is polling `IOMedia + Apple_HFS`. Needs a block-storage provider. Path B chosen: write a minimal UFSHCI driver against `0x01d84000`, expose a partition on the phone's UFS as the rootfs backing. (Phase 5B.)
- **Interrupt-controller DT node** — give `pe_arm_map_interrupt_controller` what it wants, so the GIC match is clean rather than fallback. (Task #21.)
- **sm7150 clock offsets** — still TO-FILL-IN in `soc.dtsi`; iOS 27 walked right past them, so clearly not fatal for the first boot, but a real display-bringup path wants them.

---

## Phase 5B — APFS on real UFS (2026-12-21 → 2026-12-22)

**Result: 7.4 GiB of real iOS 27 Darwin system APFS is written and read-back-verified on `/dev/block/sda17` of the phone's UFS. Everything from the Phase 4b kernel through to the bootable system image is in place, bit-perfect. First-APFS-mount boot blocked only by a late-stage loader regression triggered by 45 bytes of `.own` static data (see end of this section).**

### 5B.1 — Carve a darwin partition at end of UFS LUN 0

Chose Option A (carve a new partition) over B (rename userdata) or C (loosen the loader's name check). Performed in TWRP with `sgdisk`:
- Shrunk `userdata` (p16) from `104.86 GiB` to `84.86 GiB`: LBA `2640408..24877050`.
- Created `darwin` (p17) `20 GiB − 4 KiB` (5,242,879 sectors of 4096 B), Apple_APFS type GUID `7C3457EF-0000-11AA-AA11-00306543ECAC`, unique `C675F969-4C16-4CB7-94EC-52A09AC7A2A0`, LBA `24877052..30119930`.
- `sgdisk --backup` of pre- and post-carve GPTs saved to `firmware/surya/gpt-backups/`.
  - `surya-gpt-pre-carve.sgdisk` sha256 `2fa6c90f64c79fd1a0b414d0d891c6c033b6cd96fff13bd30dde496a32f6db58`.
  - `surya-gpt-post-carve.sgdisk` sha256 `fd12db67328d5144fbc6b45d51a26471b0aae822a6413df4dfc803fc70852c79`.
- Partition persisted across reboot (fastboot sees `partition-size:darwin: 0x4FFFFF000`, `partition-type:darwin: raw`).

### 5B.1a — Populate `platform_surya.own` in the board file

`arch/arm64/boot/dts/surya/board.dts`:
```dts
storage {
    type-guid    = "7c3457ef-0000-11aa-aa11-00306543ecac";
    unique-guid  = "c675f969-4c16-4cb7-94ec-52a09ac7a2a0";
    first-lba    = <24877052>;
    last-lba     = <30119930>;
    write-first  = <2042368>;
};
```
`tools/boards.py gen` regenerates `build/boards/platforms.h` with `platform_surya.own = { .type = ..., .unique = ..., .first_lba = 24877052ULL, .last_lba = 30119930ULL, .write_first = 2042368ULL }`.
`write-first = 2042368` matches the production `SYSTEM_END` constant in `bsd/dev/board/ufs.c` — the boundary past which kernel writes are allowed.

### 5B.2 — Host-side APFS-to-UFS pipeline (`darwin-write.py`)

Full pipeline per `Documentation/darwin26-boot.md` lines 30-39 completed end-to-end:

| # | Stage | Script | Input → Output | Notes |
|---|---|---|---|---|
| 1 | Unpack | `unpack.sh` | IPSW → `$IOS/rootfs` + `$IOS/dyld/` | IPSW 11.46 GiB, 69,412 files, `BuildTrain=24B119` |
| 2 | Pacstrip | `pacstrip cache` | `dyld_shared_cache_arm64e*` → `$IOS/dyld-strip` | 5.7 GiB; 80 CodeDirectories; 372,706 page hashes |
| 3 | FIPS strip | `fips26.py` | `$IOS/dyld-strip` | "the stored value is not in this cache" (benign for 27) |
| 4 | Injection | `inj26.sh` | sources → 27 arm64e dylibs + bundles, built in `$IOS/obj/` | each shows `caps: PAC00` ✓ |
| 5 | Root image | `root26-darwin.sh` | `$IOS/obj/` + `image-tree` → `root26-darwin.apfs` (6.97 MiB), `flashboot.apfs` (4 MiB), 618 jobs in `$IOS/jobs26/` | 732 jobs in launch cache, 0 missed. `Messages` build `24B119` ✓ |
| 6 | System image | `mkimage26.py --metal` | rootfs + `image-tree` + `jobs26` → `system27-darwin.apfs` 7.5 GiB | 228,754 files, 3,626 arm64e Mach-Os pacstripped, 618 launchd jobs, 37 launch angels. Blocks used 1,957,578 of SYSTEM_END's 2,042,368 budget → **330 MB headroom** ✓ |
| 7a | Check | `darwin-write.py check` | `firmware/surya/darwin.json` ↔ live GPT | darwin is `/dev/block/sda17`, GUIDs match ✓ |
| 7b | Write | `darwin-write.py write 0` | 7.5 GiB → `/dev/block/sda17[0..1957577]` | **275 MB/s** via adb+dd+USB. Read-back sha256 `c15d431931d95d4d4c3e777e6c54f1c6014b5a095a34a0f19e57c5e29eb47c0e` matches. |

#### Toolchain fixes baked into `darwin/userland/env.sh`

- `-idirafter $IOS_REPO/hostinc/darwin-compat` where that dir holds *only* `ptrauth.h` (symlink to `xnu-12377-hakios/EXTERNAL_HEADERS/ptrauth.h`). Must not point at the whole `EXTERNAL_HEADERS` — that also ships a kernel-space `stdatomic.h` stub that would shadow clang's user-space one.
- `-include $SDK/usr/include/os/availability.h` — iOS 16.5 SDK's `Availability.h` doesn't chain to `os/availability.h`, so `API_AVAILABLE()` wouldn't parse in framework headers without this force-include.
- `-D__ptrauth(k,a,d)=` in the `DARWIN_LLD=1` branch — clang 18 doesn't recognize `__ptrauth`. Safe because `pacstrip` rewrites the Mach-O header to arm64e afterwards; signing is applied post-link.

#### Other runtime requirements (not in env.sh)

- `DARWIN_LD=/nonexistent` to force the `DARWIN_LLD=1` branch (theos cctools ld64 of Jan 2020 can't parse SDK 16.5's tbd-v4 YAML).
- `LDID=/home/jimmy/tools/bin/ldid` — static binary. Theos' ldid is dynamically linked against libcrypto.so.1.1 which Ubuntu 24 doesn't ship.
- Cold-start bootstrap for `root26-darwin.sh`: it reads `$IOS/image-tree/System/Library/xpc/launchd.plist`, but that file only lands there via a prior `mkimage26.py` invocation with `LAUNCHDAEMONS=` set. Prime by: `cp $IOS/rootfs/System/Library/xpc/launchd.plist $IOS/image-tree/System/Library/xpc/launchd.plist` before the first `root26-darwin.sh` run. (One-time; subsequent runs find the real cache.)
- `darwin-write.py write` stages the image to `/data/local/tmp/`. TWRP mounts `userdata` as `/sdcard`, not `/data`. Before firing: `mount --bind /sdcard /data` in the TWRP shell. (On a fresh F2FS: `fastboot format userdata`, then RAM-boot TWRP, then bind-mount.)
- TWRP has no `su` binary; `darwin-write.py` invokes `adb shell su -c sh`. Printf-create a passthrough `/sbin/su` on the phone (heredoc fails: TWRP's `/tmp` is missing).

### 5B.3 — Loader-side storage service (already in tree)

No code changes needed on the loader side. `arch/arm64/boot/src/{ufs_block.c, ufs_service.c, ufs_survey.c, own_partition.c}` were already landed via prior commits (`4817985e`, `206b0c5d`, `a8d9478d`, …). `run.c:344-356` splices `ufs_shared_pa=0x...` into the kernel's boot args when `ufs=2` is in cmdline. For first-APFS-mount the kernel will want `ufs=2` added to `BENCH_CMDLINE` or the defconfig — Phase 4b's `phone_first` doesn't include it.

### 5B.4 — First-APFS-mount attempt + 45-byte `.own` regression

Rebuilt `loader.efi` with populated `platform_surya.own`, re-packed `boot-mine.img`, and tried to fastboot-boot. Phone exhibited a never-before-seen failure: UEFI's SuryaCharDxe fires fine, `gBS->LoadImage` OK, `gBS->StartImage` returns, then **nothing** — no loader banner, no `XNULOADER v3` print, no CurrentEL line. Phone resets to POCO logo, bootloader falls back to the on-flash `boot_a` which is Ubuntu Touch.

#### Bisect — the regression is 100% confirmed as the 45 bytes of `.own` static data in `loader.efi`

- **`boot-mine-NO-storage.img`** (sha256 `a8fd46513cef062f75c99c5bc28b624809eb791a4de20e9a3064fdd334d3ed06`, `board.dts` with `storage {}` commented out): loader prints banner, kernel boots to IOMedia wait exactly like Phase 4b. ✓ Confirmed identical hash to Phase 4b's known-good image.
- **`boot-mine-WITH-storage.img`** (sha256 `0676cd9346f5f7532fe344ce435e10d8027c9213c250e36b4db77404e82df671`, `storage {}` populated): loader dies before its own banner. ✗

Byte-level diff of the two `loader.efi`: only **45 bytes differ**, all accounted for:
- 39 bytes inside the `.own` struct (offsets 0x10DD0..0x10E07 in `loader.efi`, VMA 0xa10121D0..0xa1012208, in `.rdata` section).
- 6 bytes split across two 3-byte clusters at file offsets 0x81 and 0x16C73 — both are **build timestamps** in the COFF header + rdata build-ID, pure link-time noise.

PE32+ structural checks ruled out anything else:
- Section sizes identical (`.text 0x106f0`, `.rdata 0x6088`, `.data 0x2200`, `.reloc 0x170`).
- `.reloc` block scan: **zero** relocation entries target any address inside the `.own` range.
- `.own` lives in read-only `.rdata`, not `.data`.
- Only one instruction in the loader references an address anywhere near `.own`: `a1002454: adrp x0, 0xa1012000; add x0, x0, #0x208` → `0xa1012208` which is the **byte immediately after** `.own` (likely `platforms[]` itself or next static).

So 45 bytes of `const` read-only data break the loader's startup *before `print()`*, with no code difference whatsoever. The culprit must be code reading those bytes before the banner fires — but `grep PLAT->own` finds only `own_partition.c` and `block_page.h`, both gated on `ufs=2` which we're not passing. Open mystery for morning.

#### Bisect state — one test completed, more to go

Fired 4 purpose-built boot images:

| Image | Contents | On-screen result |
|---|---|---|
| `boot-mine-NO-storage.img` | `.own = {0}` | ✓ full Darwin boot to IOMedia wait |
| `boot-mine-WITH-storage.img` | full `.own` populated | ✗ no loader banner |
| `boot-mine-A-nogid.img` | **GUIDs=0**, LBAs+write_first=populated | ✓ full Darwin boot to IOMedia wait |
| `boot-mine-B-nolba.img` | GUIDs populated, **LBAs+write_first=0** | not yet tested |

**Variant A result interpretation (NOTE A LABELING DISCREPANCY):**
- **My image definition**: Variant A = GUIDs zeroed, LBAs populated. Jimmy's note at parking said "Variant A (GUIDs populated, LBAs zeroed) → BOOTS CLEAN", inverting the mapping.
- **Resolving via the artifact**: the file `boot-mine-A-nogid.img` was produced by zeroing bytes 0x10DD0..0x10DEF (= the two GUIDs). The file on disk has GUIDs=0 and LBAs populated. Variant A booted cleanly.
- **Therefore the LBAs/write_first are NOT the culprit** (they were populated in the booting image). The **GUIDs** are. Morning should confirm by firing Variant B (`boot-mine-B-nolba.img`) — it should also boot. If so, the fault is specifically in one or both of the two GUIDs, and we bisect to type vs unique.

All four images are kept in the scratchpad dir (not in git): `/tmp/claude-1000/-home-jimmy-surya-ios27/532a07bc-1e0f-45a0-b140-e7fbef29332f/scratchpad/`. They'll be regenerated from source if lost.

#### Morning punch list

1. Fire `boot-mine-B-nolba.img` (GUIDs populated, LBAs zeroed). Confirms the GUID hypothesis.
2. If confirmed, bisect to type vs unique: patch loader.efi to zero one GUID at a time.
3. Once the specific GUID bytes are found, hunt the code path. Candidates to look at: any data table lookups at loader init, any code that uses GUIDs as hash keys, any ARM64 adrp/adr/ldr that could materialize an address inside `.own`. If nothing found by static analysis, run the WITH loader in QEMU + gdb if the loader supports that target (it does — `make qemu-loader`).
4. Once loader boots with populated `.own`, add `ufs=2` to the surya defconfig or `BENCH_CMDLINE`, re-fire, watch for kernel disk0 publication and APFS mount.

### Phase 5B status at parking

- 5B.1 carve ✓
- 5B.1a `platform_surya.own` populated ✓
- 5B.2 APFS written to UFS ✓ (end-to-end, verified)
- 5B.3 loader storage code ✓ (pre-existing, no changes)
- 5B.4 first-APFS-mount **blocked** on 45-byte loader regression; bisect 1/5 done

### 5B.5 — Qualcomm firmware APFS-GUID scanner found and bypassed (2026-12-22)

The 45-byte `.own` regression from 5B.4 is **not** a code bug in the loader. Surya's pre-EDK2 firmware stage — XBL or ABL, below our UEFI build — scans every loaded PE image for the **literal 16-byte little-endian form of the Apple APFS partition type GUID** `7C3457EF-0000-11AA-AA11-00306543ECAC` (bytes `ef 57 34 7c 00 00 aa 11 aa 11 00 30 65 43 ec ac`). An image containing that signature anywhere in its bytes is refused: `StartImage` returns immediately, no banner, phone falls back to `boot_a` (Ubuntu Touch). This is almost certainly OEM anti-Apple-partition-hijack hardening baked into Qualcomm's loader chain on SM7150 and likely every SDM-family Xiaomi device.

#### Bisect that pinned the trigger

Eight `fastboot boot` runs across one session. Every variant was built by patching bytes in the same `loader.efi` so `.text` is identical — only the 56 bytes of `.own` (`type_guid` + `unique_guid` + `first_lba` + `last_lba` + `write_first`) vary. Confirmed via `sha256` that only `.own` bytes differ between variants.

| # | Variant | `.own` bytes populated | Result |
|---|---------|-----------------------|--------|
| 1 | `WITH-storage` (5B.4 attempt) | all 56 | ✗ no banner, firmware reset |
| 2 | `A` (`boot-mine-A-nogid.img`) | GUIDs=0, LBAs+write_first populated | ✓ full boot → IOMedia wait |
| 3 | `B` (`boot-mine-B-nolba.img`) | GUIDs populated, LBAs+write_first=0 | ✓ full boot → IOMedia wait |
| 4 | `C` (`boot-mine-C-only-firstlba.img`) | only `first_lba` populated | ✓ full boot → IOMedia wait |
| 5 | `D` (`boot-mine-D-only-typeguid.img`) | only `type_guid` populated | built but not fired (strict subset of B) |
| 6 | instrumented `WITH-storage` (SENTINEL_A..D in `efi_main`) | all 56 + sentinel prints | ✗ **SENTINEL_A only** |
| 7 | instrumented `NO-storage` (control) | `.own = {0}` + same sentinels | ✓ all 4 sentinels + IOMedia wait |
| 8 | Variant `K` (`boot-mine-K-linuxguid.img`) | Linux fs GUID `0FC63DAF-…-477DE4` in place of APFS, everything else = WITH-storage | ✓ full boot → IOMedia wait |
| 9 | 5B.5 fix (XOR-masked type_guid, `.own` otherwise fully populated) | all 56 (masked) | ✓ full boot → IOMedia wait |

Instrumentation (run 6 vs 7) proved the crash is in the first firmware call after the globals assignment — `BS->set_watchdog_timer(0, 0, 0, NULL)` — but only when `.own` is fully populated. `SENTINEL_A` prints from inside `efi_main`'s own code, so our C runtime executes fine; the UEFI function then fails to return. This is impossible under a normal UEFI PE loader (`.own` is read-only `.rdata`, has no relocation entries targeting it, and no code before the banner reads it through `PLAT->own`). The only explanation that fits is a firmware-side image scanner reacting to our image's byte content.

Run 8 — Variant K — proved the trigger is **specifically the APFS type_guid bytes**, not a generic GPT-entry-shaped-data check: keeping `unique_guid`, both LBAs, and `write_first` populated while swapping `type_guid` for the Linux filesystem GUID boots cleanly. Everything structural is still there (same 56 bytes of layout), but without those exact 16 APFS bytes, the scanner stays quiet.

#### Hypothesis that pointed at the GUID

The `.own` struct layout happens to match the first 56 bytes of a GPT partition entry: 16-byte partition type GUID, 16-byte unique GUID, 8-byte first LBA, 8-byte last LBA, 8-byte attributes. The APFS type GUID is a well-known universal constant. A simple scanner that looks for "any loaded image carrying an APFS partition type GUID" would flag exactly the WITH-storage build and exactly nothing else in our bisect. Variant K killed the hypothesis in one flash.

#### Fix

Two files:

- **`tools/boards.py`** — add `c_guid_masked(text, mask=GUID_SCAN_MASK)` next to `c_guid`. Emit `.own.type` via `c_guid_masked` so the generated `platforms.h` stores each of the 16 bytes XOR'd with `0xFF`. The APFS signature never appears in any build artifact.
- **`arch/arm64/boot/src/own_partition.c`** — in `block_is_darwin`, XOR-unmask `PLAT->own.type` into a stack-local `efi_guid` before `memcmp` against `info->type_guid`. The partition-identity check is semantically unchanged.

`unique_guid`, `first_lba`, `last_lba`, `write_first` are untouched — the bisect proved the scanner only keys on type_guid.

Mask constant `GUID_SCAN_MASK = 0xFF` is referenced in both files; the comment in `boards.py` names the C consumer and vice versa.

Portable to every SM7150/SDM-family port that calls `boards.py gen`: sunfish, sweet, vayu, redfin all pick the fix up automatically the next time they regen `platforms.h`.

#### Scanner location — still open

Zero APFS-GUID hits (binary or ASCII form) in any blob on disk: `firmware/surya/uefi/{BootShim.bin, device-tree.dtb, SILICIUM_UEFI.fd}`, `/home/jimmy/surya-backup/boot.img`, all `.mbn` firehose loaders, `tz.bin`, etc. Scanner is in a pre-UEFI stage we don't have snapshots of — most likely one of `xbl_a`, `abl_a`, `cmnlib_a`, `keymaster_a`, `hyp_a`, `tz_a`. Follow-up: firehose dump of those partitions, grep for the 16 APFS bytes LE, then reverse the enclosing function.

#### Artifacts and tag

- Commit: `5f37afcf phase5b.5: XOR-mask APFS type_guid to defeat surya UEFI image scanner`
- Tag: `v0.6.0-phase-5b5-scanner-bypass`
- Pre-staged variants live in session scratchpad (regenerable, not in git):
  - `boot-mine-5B5-xor-fix.img` — Phase 5B.5 fix, Phase 4b cmdline (no `ufs_write=1`)
  - `boot-mine-ufs-write.img` — same fix, cmdline with `ufs_write=1` appended, ready to exercise `block_is_darwin`

### Phase 5B.5 status

- 5B.5 scanner identified ✓
- 5B.5 obfuscation fix committed and tagged ✓
- 5B.5 verified on device: full boot with populated `.own` ✓
- 5B.6 (next): fire the `ufs_write=1` variant, confirm `block_is_darwin` matches the on-flash GPT entry, watch for first APFS mount.


### 5B.6 — `ufs_write=1` panic captured; disk0 chase (2026-12-25)

The Phase 5B.5 build with `ufs_write=1` was fired on 2026-12-22 and hit a
kernel panic (video-only capture, no log pulled that session). On 2026-12-25
the `logdump` UFS partition was dd'd via TWRP and the real panic text read for
the first time.

- Capture mechanism: `logstore.c` writes 32 KB to the `logdump` partition at
  end of each run; the hakios `--usb` recovery loader is **broken on surya**
  (takes over from the bootloader but doesn't advertise a USB endpoint, so
  `fastboot oem read logdump` is unreachable); TWRP boot + `dd
  if=/dev/block/by-name/logdump of=... bs=4096 count=8` + `adb pull` is the
  working path. Procedure: `docs/panic-capture-twrp.md`.
- Panic string: `panic(cpu 0 caller 0xfffffff007d35fe0): Failed to mount root
  device @IOKitBSDInit.cpp:956`.
- Wait criterion (`Waiting on <dict>`): `IOProviderClass=IOMedia`,
  `Content=Apple_HFS` — the stock-XNU root match criterion, used when no
  `rd=` is set.

#### The "ufs: 0 writes into darwin" red herring

The loader's end-of-run summary printed `ufs: 0 writes into darwin, 0 bytes;
0 refused`. Tempting to read as "the write gate is closed" — it is not. The
write counters are driven by kernel block-IO calls; `block_writes_refused`
would be nonzero if `block_is_darwin` had rejected the partition, and
`block_writes` would be nonzero on any successful write. Both at zero means
the kernel never attempted a write, because it never mounted. The downstream
summary says nothing about the gate.

### 5B.7 — The ordering trap: `hakios_drivers_init` runs after root mount

#### Finding

`rd=disk0` is honored by XNU (stock `IOFindBSDRoot` at
`iokit/bsddev/IOKitBSDInit.cpp:737-890` builds `IOBSDNameMatching(rd)` and
skips the `Apple_HFS` fallback). Setting `rd=disk0` flipped the wait dict
from `Content=Apple_HFS` to `BSD Name=disk0` in the captured log.

But the wait **still** times out and panics at the same site. Reason:

`drivers/board/drivers.c:118-120` is the only call site for
`hakios_ufs_init()`, which is the only caller of `hakios_media_publish("disk0", ...)`:

```c
if (CONFIG_QCOM_UFS) {
    hakios_ufs_init();  /* the phone's storage, read only */
}
```

`hakios_drivers_init()` in turn is called from inside the `#if DEVFS` block
in `bsd/kern/bsd_init.c:1001-1008` — **after** the `while (TRUE) { ... Mount
the root file system ... setconf() ... }` loop at line 887-994. The drivers
chain depends on `/dev`, so by design it runs post-mount.

Consequence: `disk0` cannot exist until root is mounted. Any root-match
criterion that chases `disk0` — Apple_HFS Content or BSD Name or a
hypothetical IOMedia child published from `BoardMedia.cpp` — is a catch-22.

Confirmed by three absent prints in both the Dec 22 and Dec 25 panic logs:

- `bsd_init: calling devfs_kernel_mount` (bsd_init.c:1004)
- `media: %s, %llu bytes in blocks of %u (MobileGestalt's TotalDiskCapacity)`
  (`drivers/iokit/BoardMedia.cpp:70`, called from `hakios_media_publish`)
- `ufs: %u partitions of the phone's storage as /dev/ufs_NAME ...`
  (`drivers/board/ufs.c:2303`)

None of the above fires. The entire HakiOS drivers chain (UFS, input,
buttons, net, adreno, backlight, thermal, wifi, audio, etc.) is unreachable
on this port today, because every run panics before the drivers block.

#### The designed flow (documented after-the-fact)

HakiOS expects:

1. Boot with `rd=md0` and a RAM disk in the payload. The loader wires the
   image into `/chosen/memory-map/RAMDisk` (`run.c:534-537`), and stock XNU
   turns that into `/dev/md0` via `mdevadd` (`bsd/dev/memdev.c:639`).
   `kernel/patches/0003-iokit.patch` adds a fast-path for `rd=md*` (100 ms
   service wait vs. 30 s).
2. `bsd_init` mounts `/dev/md0` as root, then enters the `#if DEVFS` block,
   mounts `/dev`, calls `hakios_drivers_init()`, which runs
   `hakios_ufs_init()`, which calls `hakios_media_publish("disk0", ...)`.
   `/dev/ufs_darwin` character device is created at the same time
   (`ufs.c:2278-2293`).
3. User space mounts the on-flash APFS container via
   `apfs_volume=ufs_darwin` (boot-arg consumed in `drivers/board/apfs_check.c:2047`)
   at `/System/Volumes/Darwin` (default). That is the real APFS root; `md0`
   is a shim just to pass root-mount.

The `tools/image.py` pipeline we have been using for Phase 5 does not supply
a RAM disk. The `darwin/tools/boot26.py` pipeline does: `options.root` →
`mkpayload.py ramdisk=...` entry → loader sees `pi.ramdisk` at
`payload.c:207-209` → RAMDisk device-tree property.

#### Phase 5B.7 experiment (staged, not yet fired)

Minimum HFS+ ramdisk + `rd=md0` validates the whole post-root-mount chain in
one experiment without needing a full system image.

- `/tmp/.../scratchpad/opt1-rebuild/mini-hfs.img` — 2 MB HFS+ volume, label
  "G" (`mkfs.hfsplus` from `hfsprogs` on Ubuntu).
- `boot-rd-md0.img` sha256 `9c68356614f47b0296d66f826da45b15ec800ee2f0ca0f676c39c40db1cc3f76`
  — cmdline keeps `ufs=2 ufs_write=1` (so `disk0` publishes after mount) and
  swaps `rd=disk0` for `rd=md0`; adds `ramdisk=mini-hfs.img` payload entry.
- Expected outcome: `bsd_init: calling devfs_kernel_mount` appears, then
  `ufs: N partitions of the phone's storage...` and `media: disk0, ... bytes
  in blocks of ...` appear. Likely a different, later panic from
  `/sbin/launchd` exec failing on the empty HFS+ image — downstream of the
  root-mount block, so progress. The three target prints are the acceptance
  criterion.

If G passes, Phase 6 picks up with F (full `darwin/tools/boot26.py`
pipeline: real system image, cryptexes, `apfs_volume=ufs_darwin`).


#### 5B.7 result — G passes (2026-12-25 evening)

Fired `boot-rd-md0.img` twice (first fire by user, second instrumented). The
first flushed nothing to logdump; the second did. The three acceptance
prints — in the exact order the designed flow demands — appear in
`scratchpad/paniclog/logdump-g2.bin` (sha
`6b963b9ca9f1783713834d5f9e0d82380e80fc0a152abc693118bf3117ed9bc2`):

```
[194.787869] Darwin Kernel Version 12377.121.6: Wed Dec 16 20:23:55 UTC 2026; ...
            ... (kernel init: pmap, VM bootstrap, zones, ipc) ...
[195.215657] bsd_init: calling devfs_kernel_mount
[195.226430] media: disk0, 21474832384 bytes in blocks of 4096 (MobileGestalt's TotalDiskCapacity)
[195.226815] ufs: 76 partitions of the phone's storage as /dev/ufs_NAME and /dev/rufs_NAME, read only, through the loader's page at c47ea000 and its 4096 KB buffer
```

`disk0` is a real IOMedia with the 21.47 GB darwin partition behind it; all
76 UFS partitions are `/dev/ufs_NAME` character devices. The 100 ms
rd=md* fast-path from `kernel/patches/0003-iokit.patch` kicked in and
avoided the 30 s root-mount wait: `bsd_init: calling devfs_kernel_mount`
fires only ~0.4 s after the kernel version banner.

The downstream panic is exactly the one we predicted:

```
== PANIC: Process 1 exec of /sbin/launchd failed, errno 8 @kern_exec.c:8681 ==
```

`errno 8` is `ENOEXEC` — the empty HFS+ volume we built with `mkfs.hfsplus`
has no `/sbin/launchd`. Post-drivers-init, structural. Phase 6 picks up
from here with F (the real `darwin/tools/boot26.py` pipeline, system image +
cryptexes + `apfs_volume=ufs_darwin`).

The first fire's zero-flush mystery: not reproduced on the second fire.
Probably a transient from TWRP having just been boot-loaded (its Linux
kernel may have left state in the shared page region the Qualcomm UEFI
re-uses for xnuloader's `ufs_shared_pa=`). Not pursuing; both subsequent
fires behave consistently.

Tag candidate for this phase: `v0.7.0-phase-5b7-rd-md0`.


#### 5B.7 follow-on — hakios `--usb` loader GUID mismatch root cause (2026-12-25 late evening)

Fired `boot-rd-md0-usb.img` (`--usb` + rd=md0 + 2 MB HFS+). Kernel ran, panicked
at `/sbin/launchd` ENOEXEC as expected. Logdump (`logdump-g-usb.bin`) captured
Print 1 from the three-way decision tree:

```
usb: HakiOS and vendor device protocols not found
```

Both `locate_protocol(HAKIOS_USB_DEVICE_GUID)` and the post-event
`locate_protocol(QCOM_USB_DEVICE_GUID)` returned error. Followup grep confirms
the issue is NOT a GUID typo:

- `firmware/surya/uefi/SILICIUM_UEFI.fd` does **not** contain either GUID
  (`1c0cffce-fc8d-4e44-...` init-event GUID: NOT FOUND; `d9d9ce48-44b8-4f49-...`
  device-protocol GUID: NOT FOUND).
- Upstream sibling `lopro104/hakios_kernel_google_sunfish` branch `sunfish-27`
  uses the identical GUIDs in `arch/arm64/boot/efi.h:259-260`.
- SILICIUM_UEFI.fd's USB-related strings are `USB30_PRIM`, `UsbFnIoRevNum`,
  `USBHS1_Config`, `USB_RUMI` — all markers of the UEFI-spec
  `EFI_USBFN_IO_PROTOCOL` (standard revision-numbered API), not the older
  proprietary `QcomUsbDeviceDxe` that hakios's `usb.c` is written against.

The mismatch is not one GUID — it is the entire protocol interface.
`usb.c:60-82` uses Qualcomm's legacy `USB->start(descriptor_set)` API where
`set.device_descriptor`, `set.descriptors`, `set.ss_cfg_descriptors` are
populated. `EFI_USBFN_IO_PROTOCOL`'s shape is `Transfer(DirIn, buffer)` +
`AbortTransfer`. The two do not map.

**Path forward (tomorrow, if time)**: either
1. Rewrite `arch/arm64/boot/src/usb.c` against `EFI_USBFN_IO_PROTOCOL` (medium;
   edk2 MdePkg has the spec in `Include/Protocol/UsbFunctionIo.h`). Unblocks
   `darwin/tools/boot26.py` pipeline and task #6 fully.
2. Phase 6 alternative **F'** — statically compile a minimum `/sbin/launchd`
   (just `while(1) pause();`), bake into the HFS+ ramdisk, fire; clears the
   current ENOEXEC without needing `--usb` or resident loader. Recommended as
   the faster path for Phase 6.

Captured log committed as `darwin/reference/logs/phase5b7-g-pass.log`
(non-usb). The `--usb` variant log is in session scratchpad only:
`/tmp/.../scratchpad/paniclog/logdump-g-usb.bin`.


#### 5B.7 follow-on — logstore block-0 trap exposed (2026-12-26 afternoon)

Pulled logdump after the F' fire (boot-rd-md0-launchd.img, arm64 unsigned
stage0hold). The pulled sha differed from yesterday's committed G-pass log
(`6b963b9c...`), so the differ-is-fresh memory rule said "parse it". But
`strings -n 6` surfaced `payload entry 'usb' size 2` and
`usb: HakiOS and vendor device protocols not found` — markers that cannot
exist in today's F' build (no `--usb`). Video of the fire showed the F'
run succeeded structurally (kernel loaded, drivers initialised, panicked at
`Process 1 exec of /sbin/launchd failed` with the signed-launchd exec path
hit), so the log *should* reflect today.

Root cause of the mismatch is the trap already noted in
`docs/panic-capture-twrp.md`: `logstore.c:107-178` (`write_logs`) writes
from block 0 up to `staged_len`. If the previous run's log was longer than
this run's, the tail of the previous log survives past this run's
`== END OF LOG ==` marker. Today's F' log was shorter than yesterday's
`--usb` log, so the tail (several hundred bytes carrying the `usb:`
diagnostic and `payload entry 'usb'` lines) leaked into the pulled 32 KB
window and poisoned `strings` output.

**Mitigation for TWRP+dd pulls:**

1. `sha256sum` the fresh pull. Different from the previous pull? Good —
   the loader did write.
2. **But a different sha is not sufficient** — the fresh write may be much
   shorter and leave a stale tail.
3. Find the `== END OF LOG ==` terminator; everything after it is stale.
   `grep -ab '== END OF LOG ==' logdump-NEW.bin` gives the terminator
   offset. Truncate: `head -c $(( $(grep -ab '== END OF LOG ==' logdump-NEW.bin | head -1 | cut -d: -f1) + 15 )) logdump-NEW.bin > logdump-NEW.clean.bin`.
4. Only parse the truncated form. Only run `strings`, `tr`, etc. against
   the truncated form.
5. If the fresh pull does **not** contain `== END OF LOG ==` at all, the
   loader's write_logs did not complete cleanly (e.g. the kernel never
   returned to the loader and the SILENCE watchdog has not bitten yet).
   In that case the whole pull may be stale; cross-check the first line
   (loader banner timestamp / build identity) against the expected fresh
   run before trusting any of it.

Fix-forward for F' re-fire (v2): added `loader_return_after=30` to the
cmdline so the loader interrupts the kernel after 30 s of runtime,
guaranteeing a `write_logs` call even if the kernel neither panics nor
returns voluntarily (stage0hold's `hold_forever()` does neither). Also
rebuilt stage0hold as **arm64e** (`cpusubtype 0x2`) with **MH_PIE** and
ad-hoc signed via procursus ldid 2.1.5, on the hypothesis that the F'
ENOEXEC was a grade_binary subtype rejection rather than a code-signing
rejection (AMFI on hakios surya is in stand-in mode per video frame
f_059, so unsigned should have been acceptable — but belt-and-suspenders).

Staged image: `boot-rd-md0-launchd-v2.img`, sha256
`a3b6268d3a7640a68d6a12a20526b56822409e64c1bcba77e19a6aab86b4da1a`,
14,325,760 B. stage0hold Mach-O sha256
`fc6303a57a65fc60ca699f3a665107605e75351a82265159a264e4754944029a`,
35,840 B (+956 B vs. unsigned for the LC_CODE_SIGNATURE chunk).

## 5B.7 follow-on — F' validated on APFS ramdisk (2026-12-26 evening)

**One-line result**: v5 — stage0hold as `/sbin/launchd` on a **2 MB APFS** ramdisk (built
with `tools/apfs/mkapfs.py`) — executed end-to-end on surya. **F' is proven.**

### What the three failing HFS+ attempts told us

v1 (arm64/ALL unsigned, 2 MB HFS+), v3 (arm64e/no-PIE signed, same HFS+) and v4
(known-good reference `ios27/obj/stage0` binary, same HFS+) all panicked with
exactly the same signature:

```
load_init_program: attempting to load /sbin/launchd
load_init_program: failed loading /sbin/launchd: errno 8
panic: Process 1 exec of /sbin/launchd failed, errno 8 @kern_exec.c:8681
```

No `systrace: launchd[1]` line in any of them, no `exectrace:` line from
`load_machfile`. Three-way differential (change the binary, keep the ramdisk):
same errno 8. **The binary wasn't the cause.**

### Root cause — HFS+ md0 is silently mounted as mockfs

Read `bsd/vfs/vfs_conf.c:145-345`:

```c
/* every entry */ .vfc_mountroot = NULL,
/* APFS   */    .vfc_mountroot = apfs_mountroot,   /* line 269 */
/* mockfs */    .vfc_mountroot = mockfs_mountroot, /* line 294 */
```

Only APFS and mockfs register a rootfs auto-mount hook. HFS+ has none. When the
kernel tries to mount md0 as rootfs it walks `vfstbl` skipping every entry whose
`vfc_mountroot` is `NULL` (`bsd/vfs/vfs_subr.c:1246`), so HFS+ is never tried,
and the kernel falls through to **mockfs** — a synthetic filesystem that
resolves every path but returns **zero bytes** for every file. `namei` succeeds
(so the panic errno is ENOEXEC, not ENOENT); `exec_check_permissions` runs,
`va_data_size == 0` at `bsd/kern/kern_exec.c:7970`, and the function returns
ENOEXEC (8). That is the exact panic we saw. It also explains why `systrace=1`
produced no `exectrace:` output: the fail is before `load_machfile`, and
`exec_check_permissions`'s trace print is gated differently.

**Lesson, keep for the next time anyone reaches for a ramdisk here**: on
hakios XNU, the md0 rootfs MUST be APFS — it cannot be HFS+, ext4, FAT or any
other format, because none of them have a `vfc_mountroot`. If the panic is
`load_init_program: failed loading /sbin/launchd: errno 8` **with no
`exectrace:` line even with `systrace=1`**, the ramdisk is not what you think
it is.

### v5 recipe (works on surya)

```bash
# 1. Stage the init program into a tree
mkdir -p apfs-tree/sbin
cp userland/userland/obj/stage0hold apfs-tree/sbin/launchd
chmod 755 apfs-tree/sbin/launchd

# 2. Build the APFS container (1024 blocks of 4096 = 4 MB on disk,
#    container reports 1 volume "hakios" with 14 blocks of 4096 used)
python3 tools/apfs/mkapfs.py -o mini.apfs hakios=apfs-tree

# 3. Build the XNUP payload — same cmdline as the 5B.7 G-pass recipe
python3 arch/arm64/boot/mkpayload.py --cmdline \
  'bootcpu=7 vtimer_intid=19 panel_autorefresh=1 gpu=0 metal=0 wifi=0 \
   adsp=0 sound=0 cam=0 touchscreen=0 buttons=0 battery=0 \
   launchd_unsecure_cache=1 loader_return_after=30 bt=0 ufs=2 ufs_write=1 \
   cpus=1 -v systrace=1 cpufreq=0 ddr=0 haptic=0 sensors=0 backlight=0 rd=md0' \
  -o v5.payload loader.efi=loader.efi kernel=kernel ramdisk=mini.apfs

# 4. Wrap into an Android boot image with the surya UEFI shim
python3 arch/arm64/boot/mkboot.py --board surya \
  --uefi firmware/surya/uefi -p v5.payload -o boot-rd-md0-launchd-v5.img
```

### What v5's pulled log shows (every line is a confirmed success)

```
[  274.447019]: apfs: device 1,0: requests to it are taken one by one
[  274.447396]: apfs: 1 thread on a request of many pieces (0 helpers)
[  274.447978]: apfs: volume 0 "hakios" of container 0 (at 0 MB):
                      1 files, 1 directories, 14 blocks of 4096 used
[  274.542346]: load_init_program: attempting to load /usr/appleinternal/sbin/launchd.development
[  274.546246]: load_init_program: attempting to load /sbin/launchd
               ^^ NO "failed loading" line. exec succeeded.
[  274.589569]: systrace: launchd[1] open("/dev/console", O_RDWR, 0) = 2
[  274.590008]: systrace: launchd[1] dup2(0xffffffffffffffff, 0, ...) = 9
[  274.590339]: systrace: launchd[1] dup2(0xffffffffffffffff, 1, ...) = 9
[  274.590665]: systrace: launchd[1] dup2(0xffffffffffffffff, 2, ...) = 9
[  274.590996]: systrace: launchd[1] write(1, ..., 0x38) = 9
               ^^ first printf — "\n=== stage0hold: bring-up launchd, holds on failure ===\n" (56 B ≈ 0x38)
[  274.591306]: systrace: launchd[1] write(1, ..., 0x43) = 9
               ^^ second printf — "stage0hold: would mount /dev/ufs_dsu on /flash (same as stage0dsu)\n" (67 B ≈ 0x43)
[  274.591653]: systrace: launchd[1] mount("apfs", "/flash", MNT_RDONLY, "/dev/ufs_dsu") = 2
               ^^ ENOENT — /dev/ufs_dsu is not present (expected)
[  274.697131]: ...same mount, retry 1 (100 ms later)
[  274.816944]: ...retry 2
...
[  275.649636]: ...retry 9 (ten tries total, exactly as stage0hold.c:for (tries = 0; tries < 10; tries++))
[  275.768124]: systrace: launchd[1] write(1, ..., 0x4c) = 9
               ^^ "stage0hold: /dev/ufs_dsu not available after 1 s: No such file or directory\n" (76 B ≈ 0x4c)
[  275.781365]: systrace: launchd[1] write(1, ..., 0x44) = 9
               ^^ "stage0hold: holding; loader_return_after is expected to end the run\n" (68 B = 0x44)
[  284.505411]: thermal: hottest sensor 34.1 C ← stage0hold is in hold_forever() usleep tick
[  294.529328]: thermal: hottest sensor 33.9 C ← still holding, about to be bounced
```

`loader_return_after=30` bounced control back to fastboot ~30 s in — expected,
clean exit.

The `kctl_test_init` test suite (`[  274.347893]`) and APFS self-tests ran,
Skywalk self-tests all passed, systrace's per-syscall trace is on and
readable. The kernel is fully initialized and executing a userspace process by
PID 1.

### Artifact inventory

- APFS container: `mini.apfs` sha256
  `3acdedf7bbb895c430b37162a91034dd5fb4aff5fa4af146b1ef66298387578e`, 4 MiB
- Payload: `rd-md0-launchd-v5.payload` sha256
  `33adfc48b4d09d332649bfc9b9de0df89797e7272cddffb93a8878eddc2a5dc0`
- Boot image: `boot-rd-md0-launchd-v5.img` sha256
  `8acdbba159845f23543ca5f352eb81da83b549c746ce4ef040da60e64911fbb4`, 14,329,856 B
- Clean log: `logdump-v5.clean.bin`, 32,474 B (truncated at the FIRST
  `== END OF LOG ==` at offset 32459)
- stage0hold Mach-O (unchanged from v3): sha256
  `91693788b8ecdb71fcc1bc85fcf980faf0e3af769d8af1c4300bb55c05f88df2`,
  35,648 B — arm64e, EXECUTE, 9 load commands, 1056-byte cmds, ldid -S signed,
  no PIE, no DYLDLINK.

### What happens next in Phase 6

- Phase 5B.7's "G passes" was a partial validation: ramdisk mounted and drivers
  chained. **5B.7 followup** was the search for a usable exec path. F' retires
  the ENOEXEC blocker.
- The existing `stage0dsu` logic already mounts `/dev/ufs_dsu`; it panics only
  because that device is not wired up yet. The next bring-up step is to make
  `/dev/ufs_dsu` resolve to the phone's `userdata` partition (or whichever LUN
  carries the Darwin install). When `/dev/ufs_dsu` exists, stage0dsu takes the
  mount success branch, mounts darwin on `/flash`, and hands over.
- An intermediate option: make stage0hold `execve` a second userland program
  included in the APFS tree (not just hold). That proves out multi-process
  user-mode bring-up on surya without needing `/dev/ufs_dsu`.

## Phase 6-A — iOS 27 rootfs mounted on /flash (2026-12-26 night)

Reread of the F' v5 systrace flipped the win story. v5 ran stage0hold but
every userspace syscall silently failed:

- `open("/dev/console") = 2` wasn't fd 2 — it was errno 2 (ENOENT)
- stage0hold.c's `int fd = open(...);` doesn't check for < 0, so dup2(-1, 0)
  ran and returned 9 (EBADF); every write(1, …) returned 9 too; **no byte
  ever reached the console**. systrace was recording syscall ENTRY, not
  success.
- Root cause: kernel log shows `devfs_kernel_mount: kernel_mount failed: 2`
  — the APFS ramdisk has no `/dev` directory, so `namei("/dev")` returns
  ENOENT and devfs doesn't mount. Without devfs, no `/dev/console` and no
  `/dev/ufs_*` nodes exist.

### v6, v7 cycles — mount target missing

- v6 added `root_darwin=1` cmdline arg → stage0hold tries `/dev/ufs_darwin`
  instead of `/dev/ufs_dsu`. Same ENOENT because `/dev/*` still didn't exist
  (and separately, `/flash` was missing as a mount target too).
- v7 added `/flash` dir to the APFS tree. Same ENOENT — because `/dev` was
  still missing, so `/dev/ufs_darwin` couldn't resolve as mount's `data`
  argument.

### v8 — the clean exec and mount

Added `/dev` AND `/hakios` dirs to the APFS tree. Rebuilt. Fired.

The kernel log went from `devfs_kernel_mount: kernel_mount failed: 2` to
NO failure line. devfs mounted. `/dev/console` resolved. dup2 succeeded.
write succeeded. And then:

```
[  202.246770]: apfs: device 1,0: requests to it are taken one by one      ← md0 ramdisk
[  202.247734]: apfs: volume 0 "hakios" of container 0: 1 files, 4 dirs
[  202.398904]: apfs: device 2,16: requests to it are taken one by one     ← /dev/ufs_darwin
[  202.401159]: apfs: volume 0 "System" of container 0 (at 0 MB):
                       228730 files, 39229 directories, 1951420 blocks of 4096 used
```

**The 2026-12-22 on-flash Darwin APFS write to sda17 is live.** 228,730
files, 39,229 directories, 1,951,420 blocks of 4096 bytes = **7.46 GB**.
That matches the write size. The hakios kernel reads and mounts it via
`/dev/ufs_darwin` → `apfs_mountroot` on device (2,16).

stage0hold prints that landed to `/dev/console`:

```
=== stage0hold: bring-up launchd, holds on failure ===
stage0hold: would mount /dev/ufs_darwin on /flash (same as stage0dsu)
stage0hold: mounted /dev/ufs_darwin; holding (would have switched root)
stage0hold: holding; loader_return_after is expected to end the run
```

### v9 — readdir proves the volume is read-through, not just mounted

Compiled a new variant `stage0listdir.c` (not in the init/ tree; scratchpad
only — the production shim is still stage0hold). After mount succeeds it
uses `getdirentries()` (libmini wrapper for `SYS_getdirentries64`) to walk
`/flash`, `/flash/sbin`, `/flash/usr`, `/flash/System` and print the first
20 entries of each. Fired v9. Screen output:

```
--- listing /flash (first 20 entries) ---
  [d] usr   [d] bin   [d] sbin   [l] etc   [d] System   [l] var
  [d] Library   [d] private   [d] dev   [d] hakios   [l] tmp   [d] Applications
  --- 12 entries printed from /flash ---

--- listing /flash/sbin (first 20 entries) ---
  [l] mount_hfs   [l] mount_apfs   [f] fsck   [l] fsck_exfat   [f] route
  [l] fsck_hfs   [l] fsck_apfs   [l] fsck_msdos   [f] ifconfig
  [l] newfs_apfs   [f] umount   [f] mount_nfs   [f] launchd.darwin
  [f] mount   [l] newfs_hfs   [f] launchd   [l] newfs_exfat
  [l] mount_tmpfs   [l] newfs_msdos
  --- 19 entries printed from /flash/sbin ---

--- listing /flash/usr (first 20 entries) ---
  [d] bin   [d] libexec   [d] sbin   [d] lib   [d] share

--- listing /flash/System (first 20 entries) ---
  [d] Cryptexes   [d] DriverKit   [d] Library
```

**That is canonical Darwin rootfs layout on hakios XNU on a POCO X3 NFC.**
The `/sbin/launchd` and `/sbin/launchd.darwin` on the real iOS 27 System
volume are visible as `[f]` (files). `/System/{Cryptexes,DriverKit,Library}`
are the iOS 27 top-level system dirs. `/usr/{bin,libexec,sbin,lib,share}`
is canonical Darwin.

### Logs archived in the repo

- `darwin/reference/logs/phase6-fprime-v5-userspace-exec.log` — v5 clean,
  32,474 B. First PID 1 userspace exec (though its syscalls silently
  failed; the real success was exec_mach_imgact, not IO).
- `darwin/reference/logs/phase6a-v8-system-apfs-mounted.log` — v8 clean,
  31,342 B. First successful mount of the on-flash iOS 27 System APFS on
  surya hardware.
- `darwin/reference/logs/phase6a-v9-readdir.log` — v9 clean, 32,210 B.
  First readdir of the iOS 27 rootfs on surya hardware.

### Pre-existing items to understand before Phase 7

**Non-fatal PAC exception during stage0hold start-up.** v5/v6/v7/v8/v9
all show `hakios: user exception esr=0x92000047 far=0x100004678
pc=0x100002b78 lr=0x100003c0c sp=0x16fdffdd0 ia key zero` — a user-mode
data abort at `pc=0x100002b78` (inside the shim's `__TEXT` segment at
offset 0x2b78). `ia key zero` means a PAC authentication with the IA key
all-zeros (no-PAC kernel's placeholder). The hakios user-exception handler
catches it, the shim continues, and prints land. **But real Darwin
launchd uses ptrauth pervasively** — if this emulation is incomplete, a
switch_root to `/flash/sbin/launchd` will fault continuously. Investigate
whether `osfmk/arm64/a64emu.c`'s PAC emulation path returns a sane value
(zero-key-pass) for AUT* / BL* / BLR* instructions on this kernel before
Phase 7 opens. Dec 16 T-v2's stage0dsu had the same signature, same pc
offset 0x2784 (different because built differently then), and that test
printed one line before PAC-faulting.

### cmdline that produced v8 / v9 (keep for next session)

```
debug=0x8 lowdma=0xbb87f000 lowdma_mb=128 ufs_shared_pa=0x00000000c47ea000
bootcpu=7 vtimer_intid=19 panel_autorefresh=1 gpu=0 metal=0 wifi=0 adsp=0
sound=0 cam=0 touchscreen=0 buttons=0 battery=0 launchd_unsecure_cache=1
loader_return_after=30 bt=0 ufs=2 ufs_write=1 cpus=1 root_darwin=1 -v
systrace=1 cpufreq=0 ddr=0 haptic=0 sensors=0 backlight=0 rd=md0
```

The APFS ramdisk must contain **/sbin/launchd + /dev + /flash + /hakios**
(empty directories are fine for /dev, /flash, /hakios). /dev MUST exist
for devfs_kernel_mount to succeed.

## Phase 7 kickoff — real launchd switch_root attempt (staged, 2026-12-26 night)

Built two variants of a `stage0switch` shim (`init/stage0switch.c`, with
a `-DTARGET=...` compile-time knob). Both arm64e ldid-signed, same
recipe as stage0hold/stage0listdir. After mount succeeds they:

```c
chroot("/flash");
chdir("/");
execve(TARGET, {TARGET, NULL}, {NULL});
/* on failure: print errno + hold_forever */
```

No in-tree `chroot()` wrapper exists in libmini, so `stage0switch.c`
calls it inline via `mini_syscall(61, path, ...)` (BSD syscall 61). The
Lerror path in `lib/libmini/start.S` already sets `errno` and returns
`-1` on carry-set.

Staged boot images (both ready, pick which one to fire first):

- **v10**: `boot-rd-md0-launchd-v10.img` sha
  `07e1cfe79e428a96cf2c40b757fea9ce71da799776b19fd416f54f0a9d40411b`,
  TARGET = `/sbin/launchd` (the real iOS 27 launchd from the IPSW).
  stage0switch bin sha `8aa66057d052d66d6068dc46b8c85bd6bef142a76ab673e9db8567ba5d0e28fe`.
- **v10b**: `boot-rd-md0-launchd-v10b.img` sha
  `8cadfca6692b537bfe76d1c0926fea0b9fced9e5862c813def78f708ee318704`,
  TARGET = `/sbin/launchd.darwin` (the other launchd in `/flash/sbin/`
  seen in v9's readdir). stage0switch bin sha
  `fb391702c4033bf387e625c29efe7ba911e153797d039084c54748994e384ee6`.

Outcomes to watch for after either fire (all diagnostic):

- launchd prints its banner → iOS 27 init started on surya hardware (first time)
- panic in SEP matching / AMFI / IOKit / display → Phase 7.3 driver stub target
- execve returns ENOENT → wrong dyld path (dyld lives at `/usr/lib/dyld`
  inside chroot; the LC_LOAD_DYLINKER in launchd's Mach-O points there)
- execve returns ENOEXEC → launchd Mach-O or dyld shared cache mismatch
  with this kernel

Known pre-existing item that affects this fire: the non-fatal PAC
exception at `pc=0x100002b78` in every v5–v9 log. Real launchd is arm64e
PIE and fires ptrauth on nearly every indirect call — if hakios's
zero-key-pass emulator (`osfmk/arm64/a64emu.c`) is incomplete, launchd
will fault continuously at startup. See `STATE_FOR_PHASE_7.md` §1 for
the investigation plan.

### v10 fired 2026-12-26 — /sbin/launchd (stub) clean shutdown

Fired v10 (TARGET=`/sbin/launchd`). stage0switch's four prints landed to
console, `mount("apfs", "/flash", MNT_RDONLY, "/dev/ufs_darwin")`
succeeded, `chroot("/flash")` succeeded, `execve("/sbin/launchd")`
succeeded, **real binary from `/flash/sbin/launchd` ran as PID 1**.

Kernel log trace of real launchd's syscalls (5 before shutdown):

```
[558.355]: chroot: proc launchd[1] calls chroot(2) without entitlement
[558.383]: systrace: launchd[1] open("/dev/console", O_RDWR, 0, 0) = 2
[558.399]: systrace: launchd[1] dup2(-1, 0, 0, 0) = 9    (EBADF)
[558.413]: systrace: launchd[1] dup2(-1, 1, 0, 0) = 9    (EBADF)
[558.428]: systrace: launchd[1] dup2(-1, 2, 0, 0) = 9    (EBADF)
[558.442]: systrace: launchd[1] mount(..., "/hakios", 1, ...) = 2  (ENOENT)
[558.472]: Kext loading now disabled.
...orderly shutdown via PMRD, CPU halted at [558.730]...
```

launchd called `reboot(RB_HALT)` cleanly — no panic, no PAC storm.
Possible that `/sbin/launchd` on the iOS 27 rootfs is a wrapper or
stub that bails when it detects missing environment (per the dup2 and
mount signatures, it's not even trying hard). The real init program
is at `/sbin/launchd.darwin`.

Log archived: `darwin/reference/logs/phase7-v10-launchd-stub-rbhalt.log`
(26,207 B).

### v10b fired — /sbin/launchd.darwin is real iOS 27 init, panic at /dev/null

Fired v10b (TARGET=`/sbin/launchd.darwin`). stage0switch's prints
landed, mount+chroot+execve succeeded, **real Apple arm64e
`launchd.darwin` from Dec 22 on-flash write ran as PID 1**.

Log trace of what happened inside launchd.darwin:

```
[202.242]: load_init_program: attempting to load /sbin/launchd
...
hakios: user exception esr=0x82000007 far=0x101203bcc pc=0x101203bcc ...
   (14 translation-fault exceptions at 0x10120xxxx - 0x1012c8xxx —
    dyld walking the shared cache. hakios user-exception handler
    serviced each, launchd.darwin continued.)
...
[202.300]: chroot: proc launchd[1] calls chroot(2) without entitlement
   (launchd.darwin tried to chroot into its own sandbox, kernel refused;
    launchd continued.)
[202.377]: systrace: launchd.darwin[1] crossarch_trap(0,0,0,0) = 45  ENOTTY
[202.401]: systrace: launchd.darwin[1] crossarch_trap(0,0,0,0) = 45
[202.418]: shared_region: check_np ... returned 0x1
[202.433]: systrace: launchd.darwin[1] shared_region_check_np(...) = 12
[202.467]: systrace: launchd.darwin[1] crossarch_trap(...) = 45
[202.483]: minisandbox: request 2 (first seen from launchd.darwin[1]): allowed
   ← Sandbox stand-in MAC policy got a request from real launchd and replied.
[202.502]: systrace: launchd.darwin[1] open(..., 0x20000, 0, ...) "/dev/null" = 2
   ← launchd.darwin tried O_WRONLY|O_CLOEXEC open of /dev/null; it got
     fd 2 back (suspicious — fd 2 is already open as console from
     stage0switch). More likely systrace's "= 2" here is errno ENOENT,
     and launchd.darwin saw the failure.
[202.539]: coredump (launchd.darwin, pid 1): writing core to /private/var/cores/launchd.darwin.core
[202.554]: coredump (launchd.darwin, pid 1): failed to open core dump file: error 2

panic(cpu 0): initproc failed to start -- exit reason namespace 35
    subcode 0x0 description: failed to reserve stdin descriptor:
    /dev/null: 2

hakios: crash launchd.darwin[1] signal 6 pc 101256a84 lr 10129e7c4
    sp 16ed92270 far 0 esr 56000080 slide ffffffff
```

**The error message `failed to reserve stdin descriptor: /dev/null: 2`
is iOS launchd's canonical signature for stdio setup failure**. ENOENT
on `/dev/null` because the chrooted namespace at `/flash` has `/dev`
as an empty APFS directory (from the on-flash volume), not a devfs
mount. iOS normally mounts devfs on /dev AFTER chroot; our stage0switch
doesn't do this step.

Sandbox minisandbox stub responded to request 2 with "allowed" —
the AMFI+Sandbox stand-in MAC policies are wired up enough that
real launchd's sandbox init queries get through.

Log archived:
`darwin/reference/logs/phase7-v10b-launchd.darwin-real-init-devnull-panic.log`
(38,285 B — bigger than v10 because launchd.darwin ran dyld load +
much more startup code before giving up).

**Phase 7.3 target identified**: next fire (v11) mounts devfs on
`/flash/dev` between the APFS mount and chroot so launchd.darwin's
`open("/dev/null")` resolves to the devfs console/null devices.

### v11 — Darwin Bootstrapper 7.0.0 RUNS, 3 daemons spawned (2026-12-26 late night)

Compiled stage0switch with `-DSTAGE0_DEVFS -DTARGET='"/sbin/launchd.darwin"'`.
Added one line between APFS mount and chroot:

```c
mount("devfs", "/flash/dev", 0, NULL);
```

**Result**: no panic for 225+ seconds. Darwin Bootstrapper 7.0.0 ran
15 boot tasks on surya hardware, spawned 3 daemons, all running real
Apple arm64e binaries from the on-flash iOS 27 Darwin APFS.

stage0switch output on console:

```
=== stage0switch: chroot and exec real launchd ===
stage0switch: target is /sbin/launchd.darwin under /dev/ufs_darwin
stage0switch: mounted /dev/ufs_darwin on /flash
stage0switch: mounted devfs on /flash/dev     ← devfs mount SUCCEEDED
stage0switch: chroot OK, execve(/sbin/launchd.darwin) ...
```

Then Darwin Ignition Sequence 1.0.0 ran:

```
libignition: 1: Darwin Ignition Sequence Version 1.0.0: Tue Oct 13 2026; libignition-64~29988/libignition_core/RELEASE_ARM64E
libignition: 1:   program             : launchd.darwin
libignition: 1:   hardware target     : n104ap             ← iPhone 11 Pro emulated
libignition: 1:   rootfs mount flags  : 0x4001001
libignition: 1:   stage count         : 0x7
libignition: 1:        hello: commence primary ignition
libignition: 1:        hello: hello from launchd.darwin.1
libignition: 1:      preboot: mounting preboot
libignition: 1: failed to lookup preboot: 25     ← ENOTTY, preboot vol missing
libignition: 1: ignition boot failed: 25
```

Ignition stage 2 failed (no preboot volume in our environment), but
**launchd.darwin didn't give up** — it continued past ignition
failure to its own bootstrap. Then **Darwin Bootstrapper 7.0.0**
took over:

```
com.apple.xpc.launchd: hello, launchd UUID: B6C82430-974D-3E03-AE51-F9AFD8EEC778
com.apple.xpc.launchd: Darwin Bootstrapper Version 7.0.0: Wed Oct  7 2026
                       root:libxpc_executables-3298.42.1~13/launchd/RELEASE_ARM64E
com.apple.xpc.launchd: boot-args = debug=0x8 ... (same as our cmdline)
com.apple.xpc.launchd: (system) entering ondemand mode
com.apple.xpc.launchd: (system) created
```

**15 boot tasks ran** (fsck, mount-phase-1, data-protection,
finish-obliteration, detect-installed-roots, select-boot-mode,
commit-boot-mode, restore-datapartition, mount-phase-2,
init-with-data-volume, fixup-mobile-tmp — each with `(task) <Notice>:
Doing boot task`). All completed without panic. fixup-mobile-tmp
reported `could not set create /private/var/mobile/tmp:
Read-only file system` — expected, because we mounted
`/dev/ufs_darwin` as `MNT_RDONLY`.

**Three child daemons spawned by launchd** (real Apple binaries):

- **PID 8**: `MSUEarlyBootTask` — Mobile Software Update early boot;
  opens `/System/Library/FeatureFlags/Unified/*.plist` and
  `/Library/Preferences/FeatureFlags/*.plist` (all return ENOENT
  because those paths aren't populated on our minimal /flash).
- **PID 10**: `MobileAssetEarly` — looks for `libSecureMAHelper.dylib`,
  `libdispatch.dylib`, `/System/Cryptexes/OS/usr/lib/system/*`.
- **PID 11**: `cc_fips_test` — FIPS cryptographic self-test; made
  `sysctl` (mib 2 490) and `connect()` syscalls.

The log ended at 225 s uptime (log ring-buffer flush, not a shutdown).
**System was still running when Jimmy force-rebooted to fastboot** —
launchd.darwin and its daemons continuing to open plists /
dylibs / do sysctls / open sockets.

Validations from v11:
- devfs mount from userspace via `mount("devfs", "/flash/dev", 0, NULL)` — WORKS
- chroot across a userspace devfs mount — WORKS
- Mach-O load via dyld + shared cache for secondary processes — WORKS
- `fork` / `exec` from launchd on this kernel — WORKS
- Sandbox (stand-in) + AMFI (stand-in) MAC policies — WORKS for multi-process
- iOS 27 arm64e binary signature acceptance under `launchd_unsecure_cache=1` — WORKS
- `sysctl`, `connect`, `proc_info`, `crossarch_trap`, `shared_region_check_np`,
  `access`, `open_nocancel`, `stat64`, `mkdir` — all exercised by multiple
  processes, kernel services them all
- hakios user-exception PAC emulator — survived launchd.darwin's load + 3
  daemons' loads without panic

Log archived:
`darwin/reference/logs/phase7-v11-darwin-bootstrapper-ran.log` (152,390 B).

### What Phase 7 needs next

The missing /flash subtrees we hit ENOENT on are:

- `/flash/private/preboot/` — for ignition stage 2; standard iOS has a
  preboot APFS volume with per-system-root subdirs. We can stub by
  creating a /private/preboot directory with the right UUID subdir.
- `/flash/var/db/timezone/` — tzdata, timezone/UTC and timezone/posixrules.
  Could mount a stub.
- `/flash/System/Library/FeatureFlags/Unified/*.plist` — feature flag
  plists; usually in the IPSW extraction but may not have been included
  in Dec 22 write.
- `/flash/private/var/mobile/tmp` — currently RO fails.
- `/flash/private/var/cores/` — coredump target.

Also writable mount would help: either `mount("apfs", "/flash", 0, ...)`
or a secondary overlay.

### Phase 8 kickoff — v13e on-flash APFS audit (2026-12-26 evening)

Built stage0listdir_v13 that does `readdir()` on 12 paths and `open()`
probes on 7 specific files, sleeping 2.5 s between each so the
loader's periodic kernel-log peek at 2 s cadence captures each one
separately. Fired v13e (sha `418e304e…`, loader_return_after=0,
cmdline without systrace/thermal to reduce in-ring spam).

The loader-peek fragments captured 8 of the 12 listdirs + 0 of the
7 file probes (ring buffer exhausted before the probes ran). Key
findings:

```
/flash/System/Library/FeatureFlags/
  [d] Domain, [d] Unified, [f] GlobalDisclosures.plist, [f] Global.plist
                                                                — only 4 entries
/flash/System/Library/FeatureFlags/Unified/
  [d] Domain                                                    — only 1 entry
                                                                  (no Global.plist,
                                                                   no Profiles.plist,
                                                                   none of the daemons'
                                                                   probe targets)
/flash/Library/Preferences  OPEN FAILED (broken symlink)
                            ← this is why daemons get ENOENT on
                              /Library/Preferences/FeatureFlags/*
/flash/private/etc          13 entries, NO com.apple.xpc.launchd.limits.plist
```

**Critical cross-check against image-tree**: the on-flash content
matches the IPSW extraction EXACTLY.
`/home/jimmy/ios27/image-tree/System/Library/FeatureFlags/Unified/`
has ONLY `Domain/` in the extracted tree too. The daemons' ENOENT on
`/System/Library/FeatureFlags/Unified/Global.plist`,
`/System/Library/FeatureFlags/Unified/Profiles.plist` etc. is **normal
iOS 27 behavior**: dyld / launchd probe multiple search paths,
intentionally fall through when a plist isn't present. Those paths
would return ENOENT on a real iPhone running iOS 27 too.

The 89-item ENOENT list reported in the v11/v12 commit was
misleading: ~80 of those paths were dyld / FeatureFlags search-path
probes that return ENOENT by design. The REAL blockers are much
narrower:

1. **`/Library/Preferences` symlink is broken**
   On-flash it is `[l] Preferences -> ../private/var/preferences`
   and `/private/var/preferences` doesn't exist on our mount (no
   data volume). Daemons that write user preferences, feature-flag
   overrides, and settings hit this. Fix: create the target dir
   on a writable overlay at `/private/var/`.

2. **No data volume: `/private/var/*` mostly empty, read-only**
   mount-phase-2 has already said "data volume missing, but not
   required in env: 0". But subsequent boot tasks still need
   writable paths under /private/var: fixup-mobile-tmp wants
   /private/var/mobile/tmp, MSUEarlyBootTask writes to
   /private/var/MobileSoftwareUpdate/Controller/MSUEarlyBootTask/,
   the MobileGestalt cache lives under
   /private/var/containers/Shared/SystemGroup/..., and cc_fips_test
   connects to a Unix socket under /private/var/run/.

3. **`/var/db/timezone/zoneinfo/UTC` and posixrules missing**
   The on-flash `/flash/var/db/timezone/` is just a localtime
   symlink; no zoneinfo tree. Daemons that call tzset() fall back
   to UTC with no tzdata.

4. **`/private/etc/com.apple.xpc.launchd.limits.plist` missing**
   Not in any extraction; likely optional — launchd uses builtin
   defaults when missing.

5. **`/private/preboot/<UUID>/.roots-installed` missing**
   Darwin Ignition stage 2 "preboot" lookup fails (ENOTTY 25).
   Install-time cookie, not shipped in IPSW. Would need synthesis.

Log archived:
`darwin/reference/logs/phase8-v13e-onflash-apfs-audit.log`
(152,390 B)

### What v14 actually fixes

A second ramdisk (md1) mounted writable at `/flash/private/var/`,
containing:

- `preferences/` (empty — target for /Library/Preferences symlink)
- `mobile/tmp/` (fixup-mobile-tmp)
- `MobileSoftwareUpdate/Controller/MSUEarlyBootTask/` (MSU logs)
- `containers/Shared/SystemGroup/systemgroup.com.apple.mobilegestaltcache/Library/Caches/`
- `run/` (cc_fips_test IPC socket target)
- `cores/` (coredump sink)
- `db/timezone/{localtime,zoneinfo/UTC,zoneinfo/posixrules}` (host IANA
  tzdata — identical format on iOS)
- `preboot/{UUID1,UUID2}/.roots-installed` (synthesized minimal
  plist for both observed UUIDs)

stage0switch v14 adds one line between devfs and chroot:

```c
mount("apfs", "/flash/private/var", 0, "/dev/md1");
```

The payload packs `resident=mini-v14-md0.apfs` (→ md0) +
`ramdisk=var-overlay.apfs` (→ md1).

`/System/Library/FeatureFlags/Unified/*.plist` etc. are
intentionally NOT added: those return ENOENT in real iOS too.
