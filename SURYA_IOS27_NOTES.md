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

### 2026-12-16 — fork created, first boot test pending

- Forked from `lopro104/hakios_kernel_google_sunfish` with
  `gh repo fork ... --fork-name=surya-ios27 --clone=false`. Cloned to
  `~/surya-ios27`. Remote `origin` → `android-a5y7lte/surya-ios27`, remote
  `upstream` → `lopro104/hakios_kernel_google_sunfish`.
- Local branch `surya-ios27` is off `origin/sunfish-27`; `sunfish-27` tracks
  upstream for pulling lopro104's updates.
- Device package (board file, boot config): a second repo,
  `lopro104/hakios_device_google_sunfish` branch `sunfish-27`. Expected to
  live beside this checkout (`~/hakios_device_google_sunfish/`), as the
  README's "Redwood" example shows.

### Planned first boot test

Goal: RAM-boot lopro104's default sunfish-27 kernel on surya with no
surya-specific changes and record the first subsystem failure. Expected
first blocker is the panel driver (Pixel 4a Samsung AMOLED command mode vs
surya Huaxing NT36672C IPS LCD, video mode).

Steps:
1. Clone the sunfish device package.
2. Install build deps (`scripts/setup-ubuntu.sh kernel loader`).
3. Build the kernel (`kernel/build.sh`) with a conservative defconfig
   (candidate: `phone_first_defconfig` — the first-day minimal boot).
4. Build the loader (`arch/arm64/boot/build.sh`).
5. `fastboot boot` the loader (phone is already in fastboot). Unsure yet
   whether `./bench` will refuse because `fastboot-product=sunfish` vs
   surya's `fastboot-product=surya`: fallback is a plain `fastboot boot`
   bypassing bench's board check.
6. Capture serial/USB-net log; report first panic or stuck subsystem.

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
