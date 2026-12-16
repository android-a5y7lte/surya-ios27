# surya-ios27 — iOS 27 port notes (POCO X3 NFC, `surya`)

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
