# State handoff — Phase 7 opening

**Session end**: 2026-12-26 night, tag `v0.9.0-ios27-system-apfs-mounted`.

**Last proven state on surya**: PID 1 (`/sbin/launchd`, our stage0listdir
variant) mounted the on-flash iOS 27 Darwin APFS on `/flash` and listed
the real rootfs directory tree to `/dev/console`. Everything upstream of
Darwin userspace is working on this hardware: EFI shim, loader, kernel
boot, UFS block service, APFS driver on both ramdisk and on-flash, devfs,
exec.

Full writeup: `SURYA_IOS27_NOTES.md` section "Phase 6-A — iOS 27 rootfs
mounted on /flash (2026-12-26 night)".

Logs in the repo:

- `darwin/reference/logs/phase6a-v8-system-apfs-mounted.log`
- `darwin/reference/logs/phase6a-v9-readdir.log`
- `darwin/reference/logs/phase6-fprime-v5-userspace-exec.log`

## Open items that must be understood BEFORE Phase 7 opens

### 1. Non-fatal PAC exception during stage0hold startup

Every v5–v9 log shows one instance of:

```
hakios: user exception esr=0x92000047 far=0x100004678 pc=0x100002b78
lr=0x100003c0c sp=0x16fdffdd0 ia key zero
```

- `esr=0x92000047` = Data Abort from EL0 (bit[26]=0x24 → data abort, DFSC=0x07 → translation fault level 3). But `ia key zero` names it — the hakios user-exception handler recognized it as a PAC auth-with-zero-key fault and emulated past it.
- `pc=0x100002b78` is inside the stage0listdir binary's `__TEXT` segment (base `0x100000000`, offset `0x2b78`). So the fault is in the shim's own code, not libc or kernel.
- Dec 16 T-v2's stage0dsu had the same signature; same binary-type (arm64e signed) in both.
- **Non-fatal because our stage0listdir is simple**. Every print after that line lands. But **real Darwin launchd uses ptrauth pervasively** — `BLRAA`, `BRAA`, `AUTIB`, `AUTIA` are everywhere in `/flash/sbin/launchd` (an arm64e PIE from IPSW). If `osfmk/arm64/a64emu.c`'s zero-key-pass emulation is incomplete, launchd will fault continuously at every indirect call.

**Investigation before Phase 7**: read `osfmk/arm64/a64emu.c` for the PAC
instruction handlers and confirm they return the raw register value
(zero-key-pass) for AUT*/PAC* opcodes. Check whether BLRAA/BRAA (branch
+ auth) routes through the user-exception handler or is trapped at the
instruction-fetch level. Build a minimal PAC-heavy probe (stage0pac.c,
a few BLRAA to a known address) to measure how many faults per second
the emulator can handle — launchd does dozens of indirect calls per
second at startup.

### 2. "darwin is not among the partitions" log line is misleading

The print `ufs: nothing takes writes: darwin is not among the partitions`
appears in every v5–v9 log but **is not a problem**. Read
`bsd/dev/board/ufs.c:2358`: it only governs whether `/dev/rufs_darwin`
accepts writes, not whether `/dev/ufs_darwin` is readable. Our mount on
`/dev/ufs_darwin` succeeded via the read path. If we later want to write
to the on-flash darwin partition (for Darwin's own data volume), we have
to populate the `storage { }` block in `arch/arm64/boot/dts/surya/board.dts`
AND ensure `platform_surya.own` matches the on-flash GPT entry exactly
(see `docs/apfs-guid-scanner-sm7150.md` for the .own regression history).

### 3. Phase 5B.7 followup — HFS+ ramdisk trap documented

`docs/apfs-guid-scanner-sm7150.md` has the writeup. Keep in mind for any
sibling port bring-up.

## Immediate next step for Phase 7 (proposed, not committed)

**7.1 — PAC emulation audit** (research, no fire): read
`osfmk/arm64/a64emu.c` for the PAC path. Confirm the kernel's handler
returns the raw register for AUT*/PAC* (zero-key-pass) and that BLRAA/BRAA
decode correctly. Write a minimal PAC probe binary for stress testing.

**7.2 — switch_root attempt**: Write `stage0switch.c` that after a
successful mount does:

```c
mount("apfs", "/flash", MNT_RDONLY, "/dev/ufs_darwin");
chroot("/flash");
chdir("/");
char *new_argv[] = { "/sbin/launchd", NULL };
execve(new_argv[0], new_argv, envp);
```

Fire it as /sbin/launchd on the APFS ramdisk. Expect launchd to start,
print its own banner, then fault on PAC or on a missing driver (SEP,
display, audio). The nature of the failure tells us what to stub.

**7.3 — driver stub survey**: Catalogue which `hakios_*_init` paths are
stubbed out in `drivers/board/drivers.c` on surya (gpu=0, metal=0, wifi=0,
adsp=0, sound=0, cam=0, touchscreen=0, buttons=0, battery=0, bt=0,
cpufreq=0, ddr=0, haptic=0, sensors=0, backlight=0). Each is a driver
launchd will try to open; for each we need either (a) a stub that
responds "no" to probes, or (b) the real driver code ported. Prioritize
by launchd's dependency order (SEP first — if the SEP coprocessor ACM
doesn't answer, launchd's keychain init panics early).

## Scratchpad artifacts (will be cleared on reboot)

Under `/tmp/claude-1000/s/901902664019/scratchpad/opt1-rebuild/`:

- `stage0listdir` — the v9 binary, arm64e signed, sha
  `84c76b27230aba80999e31628a75f38e4163db365402ee7ba2ea334afae2d12b`
- `boot-rd-md0-launchd-v9.img` — the fired boot image, sha
  `cb9de0038b3c2ad8dbdd7efe088070953eb80fbff5be002977f8c7e6fd9df3a9`
- `mini.apfs` v9 — sha
  `3da3367119333dee659eb910196061710b1c86dd79aeee6c5fd1371dac167ef2`
- `apfs-tree/` — the source tree: `sbin/launchd + /dev + /flash + /hakios`
- `paniclog/logdump-v9.clean.bin` — the clean v9 log (same as the
  repo copy under `darwin/reference/logs/`)

The source file for v9 is tracked at `init/stage0listdir.c` — this
survives scratchpad wipes.

## Announcement draft (pending review before publishing)

### r/hackios + lopro104 post

> **surya (POCO X3 NFC) — hakios XNU mounts and reads real iOS 27 System
> APFS (228,730 files, 7.46 GB) via /dev/ufs_darwin**
>
> Tonight's run on surya: PID 1 (a 36 KB static arm64e launchd shim,
> stage0listdir, in a 2 MB APFS ramdisk at md0) mounted the on-flash
> iOS 27 Darwin partition and walked its directory tree. First-time full
> proof that hakios XNU on this hardware reads the real Apple filesystem
> layout:
>
> ```
> apfs: volume 0 "System" of container 0: 228730 files, 39229 directories,
>       1951420 blocks of 4096 used
>
> /flash/        usr bin sbin etc System var Library private dev hakios tmp Applications
> /flash/sbin/   launchd launchd.darwin mount mount_apfs mount_hfs fsck
>                fsck_apfs fsck_hfs fsck_exfat fsck_msdos route ifconfig umount
>                mount_nfs mount_tmpfs newfs_apfs newfs_hfs newfs_msdos newfs_exfat
> /flash/usr/    bin libexec sbin lib share
> /flash/System/ Cryptexes DriverKit Library
> ```
>
> Phase 6-A trajectory complete. Rootfs is readable; launchd switch_root
> is next.
>
> Milestone sequence tonight:
>
> - **v5 → v7**: thought launchd was running. Reread of systrace showed
>   every userspace syscall returned EBADF. Problem: devfs_kernel_mount
>   needs `/dev` to exist in the rootfs — our APFS ramdisk had only
>   `/sbin`. Without devfs, `/dev/console` doesn't resolve, so stage0hold's
>   `open("/dev/console")` returns ENOENT and no byte reaches the console.
> - **v8**: added `/dev + /flash + /hakios` empty dirs to the APFS ramdisk
>   tree (`tools/apfs/mkapfs.py`). Everything lit up.
> - **v9**: `getdirentries()` of /flash. Visual proof.
>
> Cross-port note: an hakios XNU rootfs ramdisk needs at minimum
> `/sbin/launchd + /dev` for anything to actually work. `/dev` empty
> dir is enough — devfs populates it.
>
> Repo: [android-a5y7lte/surya-ios27](https://github.com/android-a5y7lte/surya-ios27),
> tag `v0.9.0-ios27-system-apfs-mounted`. Logs:
> `darwin/reference/logs/phase6a-v8-system-apfs-mounted.log` and
> `phase6a-v9-readdir.log`.
>
> Open item: non-fatal PAC exception at pc=0x100002b78 inside the shim
> (hakios zero-key emulator catches it). Real launchd uses ptrauth
> heavily, so PAC emulation audit is Phase 7 opening gate.

### lopro104 (short, bug-report-flavored)

> **hakios md0 ramdisk also needs /dev — otherwise devfs_kernel_mount
> silently fails and userspace sees ENOENT on every path**
>
> Related to the APFS-only-rootfs finding yesterday. If the rootfs APFS
> doesn't contain a `/dev` directory, `devfs_kernel_mount("/dev")` fails
> with ENOENT (namei of a path that doesn't exist). The failure
> **doesn't panic** — bsd_init continues through drivers init to
> launchd — but every `open("/dev/*")` from userspace returns ENOENT.
> stage0hold.c in-tree doesn't check `open`'s return and just dup2's -1,
> so it looks like it's running but no byte ever hits the console.
>
> Fix: `mkdir -p root/dev` before building the ramdisk. Empty dir is
> fine — devfs populates it. `userland/userland/build.sh` already does
> this for the main system.apfs; it's just a doc note for anyone
> hand-building a minimal ramdisk for bring-up.
>
> Possibly worth either (a) printing `devfs_kernel_mount: /dev missing
> in rootfs` or (b) `panic` instead of `printf`+`return error` so the
> symptom isn't hidden. Happy to PR.
