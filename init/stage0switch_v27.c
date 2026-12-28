/*
 * stage0switch v27: v26 (v22 baseline) + bindfs shadow of
 * /usr/libexec/mobileactivationd with a pre-patched binary whose
 * is_internal_build gate is NOP'd.
 *
 * The host tool patch-mobileactivationd.py writes 4 bytes at file
 * offset 0x2ebc60 of mobileactivationd:
 *   61 15 00 54 (b.ne +0x2ac)  ->  1f 20 03 d5 (nop)
 * so -[DeviceType init] falls into the Hactivation-setup block
 * regardless of what os_variant_allows_internal_security_policies
 * returned, and refreshes the CodeDirectory page hashes so the
 * signature still self-validates. The patched binary is shipped
 * inside the APFS ramdisk as /mobileactivationd.patched.
 *
 * Hakios ships bindfs (bsd/miscfs/bindfs/) with an explicit pid-1
 * override lane at bind_vfsops.c:144:
 *   if (!IOCurrentTaskHasEntitlement(BINDFS_ENTITLEMENT) &&
 *       proc_getpid(current_proc()) != 1) return EPERM;
 * with the comment "hakios: or process 1, the port's own init,
 * unsigned, which binds its choice of launchd jobs and the like
 * onto the read-only Darwin root volume before it hands over to
 * launchd". stage0switch is exactly that process 1, so we mount:
 *   mount("bindfs",
 *         "/flash/usr/libexec/mobileactivationd",   // target (RO)
 *         0,
 *         "/flash/private/var/mobileactivationd.patched"); // source
 * Launchd keeps spawning /usr/libexec/mobileactivationd per its
 * stock plist; the kernel's bindfs layer serves our patched bytes.
 *
 * Everything else is v22/v26 verbatim: migration plist pre-seed +
 * 58-dir /var ramfs tree + chown of /var/mobile to 501.
 *
 * Phase 11 (v21) analysis: SpringBoard main is in
 *   _FBSystemShellInitialize +732
 *     -[BKSSystemShellService _checkInWithServerForReason:
 *         waitForDataMigration:] +508
 * backboardd thread 18e symmetric:
 *   _DMPerformMigration +300
 *     -[DMClientAPIController _migrateWithConnection:checkNecessity:
 *         ...]
 *     -[DMConnection migrateCheckingNecessity:lastRelevantPlugin:...]
 *     -[DMXPCConnection sendMessageSync:]
 *     xpc_connection_send_message_with_reply_sync
 * i.e. backboardd sync-XPCs to the datamigrator service, which
 * decides from
 *   CFPreferencesCopyValue("LastSystemVersion", "com.apple.migration",
 *       kCFPreferencesCurrentUser, kCFPreferencesCurrentHost)
 * whether migration is needed. Vayu hit the identical trap (NOTES.md
 * line 3117 + 6821-6826) and solved it by pre-populating the .plist
 * before launchd starts — same logical slot as this program.
 *
 * iOS 27.2 ProductBuildVersion is 24B119 (from the mounted root's
 * SystemVersion.plist). We write minimal XML plists so datamigrator
 * sees LastSystemVersion == current build.
 */
#include "mini.h"

#define SRC         "/launchd.darwin.patched"
#define DST_FLASH   "/flash/private/var/launchd.darwin.patched"
#define DST_POST    "/private/var/launchd.darwin.patched"

#define MAD_SRC         "/mobileactivationd.patched"
#define MAD_DST_FLASH   "/flash/private/var/mobileactivationd.patched"
#define MAD_BIND_TARGET "/flash/usr/libexec/mobileactivationd"
#define CANON_NAME  "/sbin/launchd"

#define UID_ROOT    0
#define UID_MOBILE  501
#define GID_ROOT    0
#define GID_MOBILE  501
#define GID_WHEEL   0

struct dirent_spec {
	const char   *path;
	unsigned int  mode;
	int           uid;
	int           gid;
};

/* Order matters: each path's parent must already exist. */
static const struct dirent_spec var_tree[] = {
	{ "/flash/private/var/audit",                          0750,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/backups",                        0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/cores",                          0777,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/db",                             0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/db/timezone",                    0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/db/timezone/tz",                 0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/db/com.apple.xpc.launchd",       0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/db/com.apple.lsd",               0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/db/MobileIdentityData",          0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/db/LaunchServices",              0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/empty",                          0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/folders",                        0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/installd",                       0700,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/keybags",                        0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/lib",                            0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/local",                          0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/log",                            0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/MobileDevice",                   0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/MobileSoftwareUpdate",           0755,  UID_ROOT,   GID_WHEEL  },
	/* /var/mobile and its tree is owned by the mobile user — iOS daemons like SpringBoard run as mobile */
	{ "/flash/private/var/mobile",                         0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library",                 0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library/Caches",          0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library/Preferences",     0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library/Preferences/ByHost", 0755, UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library/terminus",        0755,  UID_MOBILE, GID_MOBILE },
	/* LaunchServices and MobileInstallation state — v20 blocked here (lsd XPC timeout) */
	{ "/flash/private/var/mobile/Library/LaunchServices",     0755, UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library/MobileInstallation", 0755, UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library/BulletinBoard",      0755, UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library/Cookies",            0755, UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Library/Logs",               0755, UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Documents",               0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Media",                   0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/tmp",                     01777, UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Caches",                  0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Containers",              0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Containers/Data",         0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Containers/Data/System",  0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Containers/Shared",       0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Containers/Shared/SystemGroup", 0755, UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/mobile/Containers/Bundle",       0755,  UID_MOBILE, GID_MOBILE },
	{ "/flash/private/var/msgs",                           0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/networkd",                       0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/preferences",                    0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/preferences/Logging",            0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/preferences/SystemConfiguration", 0755, UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/root",                           0700,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/root/Library",                   0700,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/run",                            0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/select",                         0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/spool",                          0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/tmp",                            01777, UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/vm",                             0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/wireless",                       0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/wireless/Library",               0755,  UID_ROOT,   GID_WHEEL  },
	/* /var/containers too — many iOS daemons expect this parallel tree outside /var/mobile */
	{ "/flash/private/var/containers",                     0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/containers/Data",                0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/containers/Data/System",         0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/containers/Shared",              0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/containers/Shared/SystemGroup",  0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/containers/Bundle",              0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/containers/Bundle/Application",  0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/containers/Bundle/VPNPlugins",   0755,  UID_ROOT,   GID_WHEEL  },
	{ "/flash/private/var/staged_system_apps",             0755,  UID_ROOT,   GID_WHEEL  },
	/* datamigrator state — its sentinel file /private/var/datamigrator/migrate
	 * marks "migration in progress"; we never create it, so an empty dir is
	 * enough for datamigrator to not re-enter migration (vayu NOTES 6821). */
	{ "/flash/private/var/datamigrator",                   0755,  UID_ROOT,   GID_WHEEL  },
	{ NULL, 0, 0, 0 },
};

static int
chroot(const char *path)
{
	return (int)mini_syscall(61, (long)path, 0, 0, 0, 0, 0);
}

/*
 * Write an XML plist containing { LastSystemVersion = "24B119" } so
 * datamigrator's -[DMMigrator isMigrationNeededWithBuildVersion:...]
 * sees "build version unchanged -> migration not necessary" and
 * backboardd's _DMPerformMigration returns without blocking.
 */
static const char migration_plist[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n"
    "<dict>\n"
    "\t<key>LastSystemVersion</key>\n"
    "\t<string>24B119</string>\n"
    "</dict>\n"
    "</plist>\n";

static int
write_plist(const char *path)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	int n;
	if (fd < 0) {
		printf("stage0switch_v27: open(%s, write) failed: %s\n", path, strerror(errno));
		return -1;
	}
	n = (int)write(fd, migration_plist, sizeof(migration_plist) - 1);
	close(fd);
	if (n != (int)sizeof(migration_plist) - 1) {
		printf("stage0switch_v27: short write on %s: %d\n", path, n);
		return -1;
	}
	if (chmod(path, 0600) != 0) {
		printf("stage0switch_v27: chmod(%s) failed: %s\n", path, strerror(errno));
	}
	if (chown(path, UID_MOBILE, GID_MOBILE) != 0) {
		printf("stage0switch_v27: chown(%s) failed: %s\n", path, strerror(errno));
	}
	return 0;
}

static int
copyfile(const char *src, const char *dst)
{
	char buf[16384];
	int in = open(src, O_RDONLY, 0);
	int out, n;

	if (in < 0) {
		printf("stage0switch_v27: open(%s) failed: %s\n", src, strerror(errno));
		return -1;
	}
	out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	if (out < 0) {
		printf("stage0switch_v27: open(%s, write) failed: %s\n", dst, strerror(errno));
		close(in);
		return -1;
	}
	while ((n = (int)read(in, buf, sizeof(buf))) > 0) {
		int w = (int)write(out, buf, n);
		if (w != n) {
			printf("stage0switch_v27: short write: %d of %d (%s)\n", w, n, strerror(errno));
			close(in);
			close(out);
			return -1;
		}
	}
	close(in);
	close(out);
	return 0;
}

int
main(int argc, char **argv, char **envp)
{
	int fd = open("/dev/console", O_RDWR, 0), tries;
	char *const new_argv[] = { (char *)CANON_NAME, NULL };
	char *const new_envp[] = { NULL };
	int made = 0, failed = 0;
	const struct dirent_spec *d;

	(void)argc, (void)argv, (void)envp;
	dup2(fd, 0);
	dup2(fd, 1);
	dup2(fd, 2);
	if (fd > 2) {
		close(fd);
	}
	printf("\n=== stage0switch v19: ramfs /private/var + pre-populated /var tree ===\n");

	for (tries = 0; tries < 10; tries++) {
		if (mount("apfs", "/flash", MNT_RDONLY, (void *)"/dev/ufs_darwin") == 0) {
			printf("stage0switch_v27: mounted /dev/ufs_darwin on /flash (RO)\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v27: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v27: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v27: mounted devfs on /flash/dev\n");
	}

	if (mount("ramfs", "/flash/private/var", 0, NULL) != 0) {
		printf("stage0switch_v27: mount ramfs on /flash/private/var failed: %d %s\n", errno, strerror(errno));
		goto hold;
	}
	printf("stage0switch_v27: mounted ramfs on /flash/private/var (RW)\n");

	for (d = var_tree; d->path != NULL; d++) {
		if (mkdir(d->path, d->mode) != 0) {
			failed++;
			printf("stage0switch_v27: mkdir(%s) failed: %s\n", d->path, strerror(errno));
			continue;
		}
		made++;
		/* mkdir clamps mode with the process umask; force it with chmod */
		if (chmod(d->path, d->mode) != 0) {
			printf("stage0switch_v27: chmod(%s, %o) failed: %s\n", d->path, d->mode, strerror(errno));
		}
		if (chown(d->path, d->uid, d->gid) != 0) {
			printf("stage0switch_v27: chown(%s, %d:%d) failed: %s\n", d->path, d->uid, d->gid, strerror(errno));
		}
	}
	printf("stage0switch_v27: var tree built: %d dirs made, %d failed\n", made, failed);

	/*
	 * Pre-seed the DataMigrator plists. On iOS, kCFPreferencesCurrentHost
	 * reads land on the ByHost file (name keyed by IOPlatformUUID), writes
	 * land on the plain file; we write both plus com.apple.DataMigration
	 * (older code paths use that domain name). We don't know the UUID at
	 * build time, so no ByHost files — the plain file is what the setter
	 * writes to and what datamigrator reads via the plain-path fallback.
	 */
	{
		int plists = 0;
		if (write_plist("/flash/private/var/mobile/Library/Preferences/com.apple.migration.plist") == 0) plists++;
		if (write_plist("/flash/private/var/mobile/Library/Preferences/com.apple.DataMigration.plist") == 0) plists++;
		printf("stage0switch_v27: wrote %d migration plist(s), LastSystemVersion=24B119\n", plists);
	}

	if (copyfile(SRC, DST_FLASH) != 0) {
		printf("stage0switch_v27: copy of %s to %s failed\n", SRC, DST_FLASH);
		goto hold;
	}
	printf("stage0switch_v27: copied %s to %s\n", SRC, DST_FLASH);

	/*
	 * Shadow /usr/libexec/mobileactivationd on the read-only Darwin
	 * APFS with the Hactivation-patched copy via hakios bindfs.
	 * Copy the patched binary from the APFS ramdisk root into the
	 * writable /private/var ramfs first — the APFS ramdisk itself is
	 * mounted read-only after init, so bindfs's source has to live
	 * somewhere writable (actually any already-opened vnode works,
	 * but a ramfs path is safest). Then mount bindfs over the stock
	 * path; proc_getpid(current_proc())==1 satisfies bindfs_mount's
	 * entitlement bypass (bsd/miscfs/bindfs/bind_vfsops.c:144).
	 */
	if (copyfile(MAD_SRC, MAD_DST_FLASH) != 0) {
		printf("stage0switch_v27: copy of %s to %s failed\n",
		       MAD_SRC, MAD_DST_FLASH);
		/* not fatal: launchd will still boot; mobileactivationd will
		 * just Swift-fatal-crash as it does on the v22 baseline. */
	} else {
		printf("stage0switch_v27: copied %s to %s\n",
		       MAD_SRC, MAD_DST_FLASH);
		/* bindfs mount: type "bindfs", target the RO path on /flash,
		 * data is the source path c-string. */
		if (mount("bindfs", MAD_BIND_TARGET, 0,
		          (void *)MAD_DST_FLASH) != 0) {
			printf("stage0switch_v27: bindfs mount %s onto %s failed: %s\n",
			       MAD_DST_FLASH, MAD_BIND_TARGET, strerror(errno));
		} else {
			printf("stage0switch_v27: bindfs mount OK: %s -> %s\n",
			       MAD_DST_FLASH, MAD_BIND_TARGET);
		}
	}

	if (chroot("/flash") != 0) {
		printf("stage0switch_v27: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v27: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v27: chroot OK, execve(%s) as %s ...\n", DST_POST, CANON_NAME);
	execve(DST_POST, new_argv, new_envp);
	printf("stage0switch_v27: execve(%s) returned: %s\n", DST_POST, strerror(errno));

hold:
	printf("stage0switch_v27: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
