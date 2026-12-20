# Phase 1 Report — HackiOS UEFI 0.8.0 on surya

Session date: 2026-12-19
Device: Xiaomi POCO X3 NFC (surya), SoC **SM7150-AC Snapdragon 732G**, GPU Adreno 618, Huaxing NT36672C LCD
UEFI release: oosexgang/xnu-uefi v0.8.0
TWRP: 3.6.2_12-0-surya-26.06 (RAM-booted via `fastboot boot`)

## Findings

### 0. ROOT CAUSE — stock surya kernel lacks LXC namespace support

**TL;DR:** v0.8.0's installer boots an Android rootfs in LXC to do the EFI build. The stock surya kernel 4.14.180-perf (which TWRP runs on) is missing the namespace configs LXC needs. The container can't start, so step 2 hangs forever.

**Evidence (from `adb pull /proc/config.gz` on TWRP):**

```
# CONFIG_USER_NS is not set        (no unprivileged containers)
# CONFIG_PID_NS is not set         (fatal — LXC can't isolate PIDs)
  CONFIG_IPC_NS not mentioned      (fatal — LXC can't isolate IPC)
# CONFIG_CGROUP_PIDS is not set    (modern LXC refuses)
# CONFIG_CGROUP_DEVICE is not set
# CONFIG_POSIX_MQUEUE is not set   (lxc-init bails)

# present but not enough:
  CONFIG_NAMESPACES=y
  CONFIG_NET_NS=y
  CONFIG_UTS_NS=y
  CONFIG_CGROUPS=y
```

Kernel: `Linux 4.14.180-perf-gd3e8272ae7d0 (Xiaomi builder, #1 SMP PREEMPT Thu Nov 18 18:57:53 CST 2021)` — MIUI stock, which historically never enables `USER_NS`/`PID_NS`.

**Implication for upstream v0.8.0:** the "no model list — works on any phone" design has a hidden dependency on LXC-capable kernels. Any device whose stock kernel ships without the above namespaces will hang at step 2 exactly like surya did, regardless of SoC correctness.

**Possible fixes (for upstream's attention, not ours):**
1. Ship a container-capable sideload kernel (or require that the user flash one) before running the installer.
2. Replace LXC with something lighter — `chroot` + bind mounts for the build, no namespace isolation needed. LXC was likely chosen for cleanliness, not necessity.
3. Fail loudly at step 1 if `CONFIG_PID_NS`/`CONFIG_USER_NS`/`CONFIG_IPC_NS` aren't present, rather than hanging at step 2 with no output.

Artifacts captured for upstream filing:
- `firmware/surya/stock-kernel/kernel-version.txt`
- `firmware/surya/stock-kernel/config.gz` (+ decompressed `config`)
- `firmware/surya/stock-kernel/surya-stock.dtb`

### 1. SoC mislabel in installer FDT probe

**Observed (22:11, during `== 1. Reading the phone`):**

```
xiaomi POCO X3 NFC (surya), Snapdragon 675
```

**Expected:**

```
xiaomi POCO X3 NFC (surya), Snapdragon 732G
```

**Analysis (corrected after reading the FDT):**

Qualcomm's codename `sdmmagpie` actually covers the **entire SM7150 family** — Snapdragon 730, 730G, and **732G** (same silicon die, binned at different clocks). The surya FDT (pulled from `/sys/firmware/fdt`) reads:

```
model = "IDP";
compatible = "qcom,sdmmagpie-idp", "qcom,sdmmagpie", "qcom,idp";
qcom,msm-id = <0x0000016d 0x00000000>;     // 365 = SM7150
qcom,msm-name = "SDMMAGPIE";
qcom,pmic-name = "PM6150";
qcom,board-id = <0x00000022 0x00000000>;
```

Snapdragon 675 is SM6150, msm-id **355**. surya's msm-id is **365**. The two are not confusable at the FDT level — the installer's lookup table simply has a wrong row mapping `sdmmagpie` → `Snapdragon 675`.

Device identification itself (make, codename) is correct — only the SoC string is wrong.

**Severity:** cosmetic for now; could become real if any DXE driver selection is keyed off the mislabel rather than the raw SoC ID / DTB.

**Upstream filing target:** issue on oosexgang/xnu-uefi. Needs: the surya FDT dump (we can produce `adb pull /sys/firmware/fdt` from TWRP) plus the exact SoC-ID → label table they're using so we can propose a patch.

### 2. Install hangs at `== 2. Building its EFI folder` (likely caused by finding 1)

**Observed:**
- 22:11: install enters `== 2. Building its EFI folder`.
- 22:57: phone screen **identical** — no new log lines, progress bar unchanged, TWRP header still "Install Zip 1 of 1".
- CPU temp drifted 29 °C → 31 °C over the 46 min: cores active but no forward progress.
- Battery stayed 75 %+.

**Elapsed before user force-reboot:** 46 minutes with no output.

**Forensic state captured via adb before TWRP adbd died:**
- `/sdcard/` contained only the uploaded `Darwin-OpenCore-TWRP.zip`. **No UEFI-*.img** written anywhere — not even partial. Build stage never reached any output step.
- Installer working dir: `/tmp/opencore-twrp/`.
- Inside it: `android/system/var/lib/lxc/android/android-rootfs.img` — the v0.8.0 installer stages an **LXC-contained Android rootfs** and runs the EFI-folder build from inside it.
- adb (as `recovery`) stayed responsive for the first ~46 min of the hang, then dropped to `unauthorized` and finally to `no devices` — consistent with TWRP's adbd being starved out, not a kernel panic.

**Cause (confirmed by finding 0):** LXC cannot start inside TWRP on the stock surya kernel because it lacks `CONFIG_USER_NS`, `CONFIG_PID_NS`, `CONFIG_IPC_NS`, `CONFIG_CGROUP_PIDS`. The installer's step-2 EFI-folder build runs inside that container, so it never makes forward progress and never writes any output. (Earlier hypothesis that SoC mislabel caused the hang is retracted — finding 1 is cosmetic only.)

**Upstream filing (draft, for oosexgang/xnu-uefi):**

> surya (POCO X3 NFC, SM7150-AC / Snapdragon 732G) misdetected as Snapdragon 675 / SM6150 in step 1 "Reading the phone". Install then hangs indefinitely at step 2 "Building its EFI folder" — no further output in 46 minutes, CPU active, no partition writes. Reproduced on v0.8.0 (`Darwin-OpenCore-TWRP.zip`, sha256 `3ae96a98…83bcbc4`), TWRP 3.6.2_12-0-surya-26.06.

## Phase 2 pivot

Phase 1 is blocked upstream. Pivot:

- Build surya UEFI via `edk2-porting/edk2-msm` — known-good surya `.dsc` at `Platform/Xiaomi/sm7150/surya.dsc` in master (`./build.sh --device surya`).
- Drop the resulting image into `oosexgang/hakios-xnu-kernel:darwin` as `firmware/surya/uefi/`.
- Fastboot-boot to RAM for verification (no partition writes), same as the Phase 1 plan.

## Phase 2 result (2026-12-19 23:25 local)

**Build: SUCCESS on retry.** First attempt failed in 2 s due to a flag I added (`--skip-rootfs-gen`); retry with the exact command the owner specified (`./build.sh --device surya`, no flags) succeeded.

- edk2-msm HEAD: `e195262  2026-03-07  Merge pull request #440 from J0SH1X/nabu-202511`
- Toolchain: CLANG38 (backed by Ubuntu clang 18.1.3, llvm-ar, ld.lld), iasl 20230628, nasm 2.16.01, aarch64-linux-gnu-gcc for BootShim.
- Build time: **1 min 30 s** (parser warnings only; no errors).
- Flash fit: FVMAIN `31,399,040 / 31,399,040` bytes (99 % — tight), FVMAIN_COMPACT `6,277,192 / 7,340,032` bytes (85 % of the 7 MiB flash window at `0xCE000000`).

**Artifacts (off-repo, external drive):**

```
/media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/
├── surya-edk2-e195262.img         6,866,944 B   Android boot.img (fastboot-bootable)
│   sha256:  00eb3ca92079f3928dcc788048cb646d92d5eac8703e9453500cc418ac51963d
└── SM7150_UEFI-e195262.fd         7,340,032 B   Raw firmware volume (reference)
    sha256:  0b115ae14340484cb733a408851e87200480b4e00818489d01e97f649e2a0386
```

Image magic verified: `41 4e 44 52 4f 49 44 21` ("ANDROID!").

Full build log in `logs/phase2-edk2-build-20261219-232338.log`. The earlier parser-stage failure at `logs/phase2-edk2-build-FAIL-skip-rootfs-gen-20261219-232338.log` documents the `--skip-rootfs-gen` gotcha: `SimpleInitRootFS.inf(23)` hard-references `build/rootfs.c`, which only the (skipped) rootfs-gen step produces, so the build fails at parse time before reaching compilation.

**Validation pending:** `fastboot boot` the image on real hardware (tomorrow). Expectation on first boot: UEFI serial/screen output and OpenCore picker on NT36672C at 1080×2400. No partition writes.

## Phase 2.1 — SuryaCharDxe characterization build (2026-12-20)

**Context:** the Dec-19 image booted cleanly into the SimpleInit menu at native 1080×2400, backlight on. Attempted interactive UEFI Shell was blocked — OSK one-shot, and OTG keyboard/VBUS didn't enumerate in Shell context (`UsbConfigPortsQueryConnectionChange` logged Detach on PC USB-C unplug, no Attach for the OTG+receiver pair). Rather than rebuild with an embedded `startup.nsh` (would need RamDiskDxe + a FV-backed FAT image + a loader DXE), added a single purpose DXE that gathers the equivalent information via direct UEFI protocol calls.

**SuryaCharDxe** (`Silicon/Qualcomm/QcomPkg/Drivers/SuryaCharDxe/`):

- Entry point registers a `ReadyToBoot` event (`EfiCreateEventReadyToBootEx`) so it fires after all DXE drivers are dispatched and all handles are populated, but before BDS attempts to boot.
- On fire, prints to `ConOut`:
  - **VER** — `gST->FirmwareVendor`, `gST->FirmwareRevision`, UEFI spec version, config-table count.
  - **MAP** — all `gEfiBlockIoProtocolGuid` handles with size, block size, LP/RM flags, and `ConvertDevicePathToText` of the DevicePath.
  - **DRIVERS** — all `gEfiDriverBindingProtocolGuid` handles with version, image handle, and `ComponentName2` driver name.
  - **MEMMAP** — full `gBS->GetMemoryMap()` dump with type-name decoding and RT flag.
  - **PCI** — all `gEfiPciIoProtocolGuid` handles with bus/dev/fn and VID/DID.
- Pacing: `gBS->Stall(10 s)` between sections; `gBS->Stall(8 s)` every 18-line page within a section. Final 30 s hold before SimpleInit menu takes over.

**FV impact (fits comfortably):**

| | before (e195262) | after (e195262-chardxe) | delta |
|---|---|---|---|
| FVMAIN size (uncompressed) | 31,399,040 B | 31,440,064 B | +41,024 B |
| FVMAIN_COMPACT used | 6,277,192 / 7,340,032 B (85 %) | 6,278,384 / 7,340,032 B (85 %) | +1,192 B |
| `boot-surya.img` | 6,866,944 B | 6,868,992 B | +2,048 B |

**Artifacts (off-repo):**

```
/media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/
├── surya-edk2-e195262-chardxe.img         6,868,992 B   Android boot.img
│   sha256:  d1aa169c4628e0317d0bdf968d242b9646d20f0ab41e04e2bf022c27afe43e23
└── SM7150_UEFI-e195262-chardxe.fd         7,340,032 B   Raw FV (sidecar)
    sha256:  5b6b6d7f8b2f9254874a260bdec55a22f77a1dca756121128b806cedf4ce7e4a
```

**Source (reproducible):** patch at `patches/edk2-msm/0001-surya-add-char-dxe.patch`. Applies against edk2-porting/edk2-msm @ `e1952621f419f8db60ed28271264e1b5184c571d`. Build log: `logs/phase2-edk2-build-chardxe-20261220-190012.log` (39 s, exit 0).

**RAM-boot:**

```
fastboot boot /media/jimmy/OS/surya-ios27/upstream/edk2-msm-surya/ready/surya-edk2-e195262-chardxe.img
```
