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
