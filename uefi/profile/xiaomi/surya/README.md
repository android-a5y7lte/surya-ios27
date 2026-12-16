# xiaomi/surya — HakiOS U-Boot profile

Xiaomi POCO X3 NFC (`surya`), Qualcomm SM7150-AC (Snapdragon 732G).

## Status

**U-Boot builds clean.** `hakios-uefi/u-boot/build.sh xiaomi/surya`
produced `build/u-boot-surya/u-boot.bin` (1,543,864 B) at commit
`ae085ebf` + the defconfig edits that follow it. `cmd/hakios.o`,
`cmd/hakios_sum.o`, and `lib/efi_loader/efi_hakios_usb.o` are linked in;
`.config` has `CMD_HAKIOS=y`, `EFI_HAKIOS_USB_DEVICE=y`, and
`ENV_DEFAULT_ENV_TEXT_FILE="board/hakios.env"`.

**Packed into a surya-correct boot image.** `pack-surya.py` in this
directory produced `/media/jimmy/OS/surya-ios27/hakios-surya-v2.img`
(737,280 B, SHA256 `1cf9df...`) with header v2, page 4096,
base `0x00000000`, DTB in its own section. hakios-uefi's own `pack.py`
was tried first but hardcodes sunfish values (`PAGE=2048`,
`BASE=0x10000000`), so `pack-surya.py` reuses its `hkub()` + gzip logic
byte-identically but applies surya's Lineage/pmOS header constants.

No on-device test until user ack.

## Hardware ground truth

| | |
| --- | --- |
| SoC | Qualcomm SM7150-AC |
| RAM base | `0x80000000` |
| Free window for payload | `0x9fa00000 – 0xfde01000` (~1.57 GiB) |
| HakiOS payload window | `0xf0000000 – 0xf4000000` (64 MiB — fits in free hole) |
| USB controller | `usb_1_dwc3` (dwc3 gadget) |
| ABL boot header | Android boot v2, page 4096, kernel base `0x00000000` |
| DTB | mainline `qcom/sm7150-xiaomi-surya.dtb` (append to boot image) |

Sources: `refs/mainline/sm7150-mainline-linux/arch/arm64/boot/dts/qcom/sm7150-xiaomi-surya.dts`,
`refs/mainline/sm7150-mainline-linux/arch/arm64/boot/dts/qcom/sm7150.dtsi`,
`lineage-surya-ref/android_device_xiaomi_surya/BoardConfig.mk`,
`pmos-surya-uboot/pmaports/device/testing/device-xiaomi-surya/deviceinfo`.

## U-Boot support for SM7150 (upstream v2026.07)

- `drivers/clk/qcom/clock-sm7150.c`
- `drivers/pinctrl/qcom/pinctrl-sm7150.c`
- `board/qualcomm/{qcom-phone.config,qcom-phone.env}` — phone fragment
- `doc/board/qualcomm/phones.rst` — SM7150-aware bringup guide

## Plan

1. Merge HakiOS Kconfig knobs into `configs/xiaomi_surya_defconfig`:
   `CMD_HAKIOS=y`, `EFI_HAKIOS_USB_DEVICE=y`, override
   `ENV_DEFAULT_ENV_TEXT_FILE` to `"board/hakios.env"`, keep
   `FASTBOOT_OEM_RUN=y`, `CMD_OEM_CONSOLE=y`, `PANIC_HANG=y`,
   `USB_FUNCTION_ACM=y`.
2. Extract `sm7150-xiaomi-surya.dtb` from the mainline Linux build (or
   compile the DTS with `dtc`) and park it at
   `../../../firmware/surya/uefi/sm7150-xiaomi-surya.dtb` (the
   `$DEVICE_FIRMWARE/$FIRMWARE_DIR/$PROFILE_DTB` path referenced by
   `profile.env`). `local-firmware/` is gitignored per porting guide §2.
3. Run `hakios-uefi/u-boot/build.sh xiaomi/surya` and verify the
   resulting `u-boot.bin` builds cleanly.
4. Pack an Android boot image with `hakios-uefi/u-boot/pack.py`:
   `--u-boot u-boot.bin --loader loader.efi --dtb sm7150-xiaomi-surya.dtb`.
   This gives `hakios-surya.img` to try with `fastboot boot`.
5. First on-device test target: U-Boot panic-hang on display, then
   `fastboot oem log` to pull the record buffer. No OS boot yet — this is
   only to confirm U-Boot runs at all. **Always with user ack.**

## What this profile deliberately does not do

- No custom board code added yet. SM7150 generic drivers in U-Boot v2026.07
  should be enough for first boot; board-specific pinmux / regulator
  configuration will be added only when the generic path fails.
- No SD-card boot path (`hakios_sd_*`) — surya has no SD-card slot.
- No `local-firmware/surya/` committed — device dumps stay off git
  (AGENTS.md).
