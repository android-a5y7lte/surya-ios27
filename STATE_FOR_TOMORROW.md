# State for tomorrow — Phase 12 → v23 Hactivation fire pending

**Date parked:** 2026-12-27 23:04 (after a 6-phase session: Phase 7 → Phase 12)
**Phone state:** in fastboot, nothing needed overnight. Jimmy will reboot to Android when he's up.
**Memory key:** `[[surya-ios27-v23-hactivation-ready]]`

---

## Current state

- **Last tag:** `v0.15.0-ios27-phase-12-migration-bypassed` @ `4a9855d8` (pushed).
- **Phase 12 reached:** stage0switch_v22 pre-seeded `com.apple.migration.plist` with `LastSystemVersion=24B119` so datamigrator returned "not necessary" instantly. backboardd's `_DMPerformMigration` thread gone, SpringBoard moved past `BKSSystemShellService`. 42 mobileactivationd Swift-fatal crashes (BRK #1 at `__TEXT+0x654`, pc==lr, esr=0xf2000001) are now the blocker — SpringBoard's main thread is blocked in `-[MadGate getActivationState:] +344` waiting on an XPC reply that never comes.
- **v23 built, NOT fired.** Loader.efi rebuilt with ADT `/chosen` production flags flipped for mobileactivationd's native Hactivation path per vayu NOTES.md:6766. Reuses the v22 APFS ramdisk unchanged.

## v23 artifacts (durable)

- Boot image: `darwin/reference/images/boot-rd-md0-launchd-v23.img`
  - sha256: `3edb859ac090a201fac3aa6499bccaa3a0050fe89de0f5877942edc95c294deb`
  - size: 14,581,760 B
- Rebuilt loader: `arch/arm64/boot/loader.efi` (102,912 B, 2026-12-27 23:01)
- ADT change: `arch/arm64/boot/src/run.c` lines around 508-516:
  ```c
  certificate-production-status:  0   (was 1)
  certificate-security-mode:      1   (kept)
  effective-production-status-ap: 0   (was 1)
  effective-security-mode-ap:     1   (kept)
  effective-security-mode-sep:    1   (added)
  ```
- stage0switch unchanged (v22 .c committed; v23 = same APFS ramdisk).
- v22 log: `darwin/reference/logs/phase12-v22-migration-bypassed-madgate-wall.log` (335,696 B).

## Open question

Will the 4 ADT flips (production-status=0, security-mode=1, effective-sep-mode=1) trigger mobileactivationd's native Hactivation branch and stop the 42×/10min Swift-fatal crash loop at `__TEXT+0x654`?

## Fire sequence (tomorrow)

```bash
# 1. Phone in fastboot (already there)
fastboot devices

# 2. Fire v23
fastboot boot /home/jimmy/surya-ios27/darwin/reference/images/boot-rd-md0-launchd-v23.img

# 3. Observe panel for ~10 min (loader_return_after=600 is still on cmdline)
#    - Apple logo expected, same as v22
#    - WATCH FOR: panel transition past Apple logo to Setup.app "Hello"
#      or Lock Screen wallpaper
#    - If panel stays Apple-logo-only for 10 min, assume same wall shape

# 4. Phone returns to fastboot after 10 min
# 5. Boot TWRP, dd logdump as usual
#    fastboot boot /home/jimmy/Downloads/twrp-3.6.2_12-0-surya-26.06.img
#    adb shell "dd if=/dev/block/bootdevice/by-name/logdump of=/tmp/logdump-v23.bin bs=1048576 count=64"
#    adb pull /tmp/logdump-v23.bin
```

## Expected outcomes

**If v23 works** (mobileactivationd stops crashing):
- `grep -c "crash mobileactivation" logdump-v23.clean.bin` → **0 or very low** (v22 had 42)
- `-[MadGate getActivationState:]` returns → SpringBoard main thread unblocks
- SpringBoard continues class init (we already saw thread 4ac doing `+[DNDHearingTestService initialize]` = SBHearingTestModeCoordinator)
- **Panel may finally transition past Apple logo** — Setup.app "Hello" screen or Lock Screen wallpaper = Phase 13 breakthrough
- Tag: `v0.16.0-ios27-phase-13-mad-gate-clear` (name TBD based on what appears next)

**If v23 doesn't work** (mobileactivationd still crashes):
- v24 = vayu's belt-and-suspenders: pre-seed `/private/var/containers/Data/System/D90C94C4-F94E-4FCF-8A28-A93BE3846D8E/Library/internal/data_ark.plist` with `-ActivationState Activated` keys
- Requires stage0switch_v24.c additions: directory tree + plist write
- Per vayu NOTES.md:6766 the data_ark seeded Image v14 in their build and let Setup "Hello" render

## Tonight's session score — 6 phase transitions in ~15 hours

| Phase | Tag | Milestone |
|---|---|---|
| 7 (morning) | — | launchd + FIPS bypass |
| 8 (afternoon) | v0.11.0 | Darwin Bootstrapper + writable overlay |
| 9 (evening) | v0.12.0 | Apple logo rendered |
| 10 (10 pm) | v0.13.0 | SpringBoard alive + BGRA swapchain |
| 11 (10:30 pm) | v0.14.0 | LaunchServices cleared |
| 12 (11 pm) | v0.15.0 | DataMigration bypassed, now stuck on mobileactivationd Hactivation |

## Related memories

- [[project_phase12_madgate_wall_v015]] (this phase's analysis)
- [[project_phase11_bksshell_wall_v014]]
- [[project_phase10_springboard_alive_v013]]
- [[project_phase9_apple_logo_v012]]
- [[project_phase8_var_overlay_v011]]
