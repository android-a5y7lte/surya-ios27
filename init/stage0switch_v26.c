/*
 * stage0switch v26: back to the v22 baseline. v24/v25 tried to force
 * mobileactivationd's Hactivation branch by pre-writing
 * kern.osvariant_status from this program (while still pid 1). Every
 * non-zero pre-write made launchd.darwin.patched's own
 * os_variant_init_4launchd abort with "os_variant had unexpected
 * status" (abort-reason namespace 7 subcode 0x1), initproc exit,
 * kernel panic. The write-once-by-pid-1 window in
 * bsd/kern/kern_sysctl.c:2253-2265 is launchd's lane, not ours;
 * fighting it panics the whole boot.
 *
 * So v26 drops the sysctl write. Boot behavior matches v22: Apple
 * logo + SpringBoard alive + backboardd IOSurfaces + 42x
 * mobileactivationd Swift-fatal crash loop + SpringBoard main thread
 * parked on -[MadGate getActivationState:]. That is a known steady
 * state we can watch while we build a non-sysctl fix for the Mad Gate
 * (e.g., a binary patch to mobileactivationd's is_internal_build gate
 * at 0x1002ebc60, delivered through a ramfs-shadow of
 * /usr/libexec/mobileactivationd).
 *
 * Everything below is v22 verbatim: migration plist pre-seed +
 * 58-dir /var ramfs tree. v23 ADT /chosen flips are still in
 * arch/arm64/boot/src/run.c — they do not help, but they also do not
 * break anything and v22 was fine with them.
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
		printf("stage0switch_v26: open(%s, write) failed: %s\n", path, strerror(errno));
		return -1;
	}
	n = (int)write(fd, migration_plist, sizeof(migration_plist) - 1);
	close(fd);
	if (n != (int)sizeof(migration_plist) - 1) {
		printf("stage0switch_v26: short write on %s: %d\n", path, n);
		return -1;
	}
	if (chmod(path, 0600) != 0) {
		printf("stage0switch_v26: chmod(%s) failed: %s\n", path, strerror(errno));
	}
	if (chown(path, UID_MOBILE, GID_MOBILE) != 0) {
		printf("stage0switch_v26: chown(%s) failed: %s\n", path, strerror(errno));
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
		printf("stage0switch_v26: open(%s) failed: %s\n", src, strerror(errno));
		return -1;
	}
	out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	if (out < 0) {
		printf("stage0switch_v26: open(%s, write) failed: %s\n", dst, strerror(errno));
		close(in);
		return -1;
	}
	while ((n = (int)read(in, buf, sizeof(buf))) > 0) {
		int w = (int)write(out, buf, n);
		if (w != n) {
			printf("stage0switch_v26: short write: %d of %d (%s)\n", w, n, strerror(errno));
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
			printf("stage0switch_v26: mounted /dev/ufs_darwin on /flash (RO)\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v26: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v26: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v26: mounted devfs on /flash/dev\n");
	}

	if (mount("ramfs", "/flash/private/var", 0, NULL) != 0) {
		printf("stage0switch_v26: mount ramfs on /flash/private/var failed: %d %s\n", errno, strerror(errno));
		goto hold;
	}
	printf("stage0switch_v26: mounted ramfs on /flash/private/var (RW)\n");

	for (d = var_tree; d->path != NULL; d++) {
		if (mkdir(d->path, d->mode) != 0) {
			failed++;
			printf("stage0switch_v26: mkdir(%s) failed: %s\n", d->path, strerror(errno));
			continue;
		}
		made++;
		/* mkdir clamps mode with the process umask; force it with chmod */
		if (chmod(d->path, d->mode) != 0) {
			printf("stage0switch_v26: chmod(%s, %o) failed: %s\n", d->path, d->mode, strerror(errno));
		}
		if (chown(d->path, d->uid, d->gid) != 0) {
			printf("stage0switch_v26: chown(%s, %d:%d) failed: %s\n", d->path, d->uid, d->gid, strerror(errno));
		}
	}
	printf("stage0switch_v26: var tree built: %d dirs made, %d failed\n", made, failed);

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
		printf("stage0switch_v26: wrote %d migration plist(s), LastSystemVersion=24B119\n", plists);
	}

	if (copyfile(SRC, DST_FLASH) != 0) {
		printf("stage0switch_v26: copy of %s to %s failed\n", SRC, DST_FLASH);
		goto hold;
	}
	printf("stage0switch_v26: copied %s to %s\n", SRC, DST_FLASH);

	if (chroot("/flash") != 0) {
		printf("stage0switch_v26: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v26: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v26: chroot OK, execve(%s) as %s ...\n", DST_POST, CANON_NAME);
	execve(DST_POST, new_argv, new_envp);
	printf("stage0switch_v26: execve(%s) returned: %s\n", DST_POST, strerror(errno));

hold:
	printf("stage0switch_v26: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
