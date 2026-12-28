/*
 * stage0switch v29: v28's double-bindfs libexec shadow served our
 * patched mobileactivationd just fine, but the crash never moved
 * -- mobileactivationd contains ZERO 'brk #1' instructions anywhere
 * and __TEXT+0x654 (where pc kept pointing) is inside the Mach-O
 * load commands, not executable code we could patch.  The real BRK
 * is in a dyld-shared-cache library this daemon calls into.  We
 * parked symbolication and pivoted to ablation.
 *
 * v29 ablates mobileactivationd entirely.  Same double-bindfs
 * trick, but applied to /System/Library/LaunchDaemons: the shadow
 * dir mirrors the original with symlinks EXCEPT for
 * com.apple.mobileactivationd.plist, which we deliberately omit.
 * launchd scans LaunchDaemons at boot and loads every plist it
 * sees; a missing plist means the daemon is simply never spawned
 * and no mach service com.apple.mobileactivationd is registered.
 *
 * SpringBoard's -[MadGate getActivationState:] still does the
 * same XPC call.  One of two things happens:
 *   (a) The XPC endpoint lookup returns "no such service"
 *       immediately.  MadGate catches that, treats the device as
 *       pre-activated (or errors in a way SpringBoard tolerates),
 *       and the boot progresses past the Hactivation wall for
 *       free.  Hopefully this.
 *   (b) XPC blocks waiting for the service to appear until some
 *       long or infinite timeout.  Boot stays stuck like v26 did,
 *       except with no crash loop in the log.  Then we DO need
 *       symbolication to patch the real brk site in the DSC
 *       library.
 *
 * Everything else is v22/v26/v28 verbatim: migration plist
 * pre-seed, 58-dir /var ramfs tree, chown /var/mobile to 501.
 *
 * Shadow mechanics (same as v28, retargeted at LaunchDaemons):
 *   1. bindfs-mount /flash/System/Library/LaunchDaemons at
 *      /flash/private/var/launchd-orig.  Captures the APFS vnode of
 *      the original directory.  The first mount survives step 3
 *      because bindm_lowerrootvp is a vnode_ref, not a path
 *      (bsd/miscfs/bindfs/bind_vfsops.c:182).
 *   2. Populate /flash/private/var/launchd-shadow in ramfs:
 *      every entry in the original becomes a symlink
 *          launchd-shadow/<name> -> /private/var/launchd-orig/<name>
 *      EXCEPT com.apple.mobileactivationd.plist, which we skip --
 *      that is the whole point of the ablation.
 *   3. bindfs-mount /flash/private/var/launchd-shadow at
 *      /flash/System/Library/LaunchDaemons.  Launchd scans the
 *      LaunchDaemons directory, sees 662 plists instead of 663,
 *      never registers com.apple.mobileactivationd as a service.
 *
 * Hakios bindfs allows pid 1 without an entitlement
 * (bind_vfsops.c:144), so stage0switch can perform both mounts
 * before handing off to launchd.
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

/*
 * v29 ablates mobileactivationd entirely.  Same double-bindfs
 * trick we proved on /usr/libexec in v28, but now applied to
 * /System/Library/LaunchDaemons so launchd never sees the
 * com.apple.mobileactivationd.plist and never spawns the daemon.
 * SpringBoard's -[MadGate getActivationState:] then XPCs to a
 * nonexistent mach service and either (a) catches the error and
 * continues -- Hactivation wall cleared for free, or (b) hangs
 * forever waiting -- we know the daemon is required.
 */
#define MAD_LD_RO        "/flash/System/Library/LaunchDaemons"
#define MAD_LD_ORIG      "/flash/private/var/launchd-orig"
#define MAD_LD_ORIG_IN   "/private/var/launchd-orig"
#define MAD_LD_SHADOW    "/flash/private/var/launchd-shadow"
#define MAD_PLIST_NAME   "com.apple.mobileactivationd.plist"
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
		printf("stage0switch_v29: open(%s, write) failed: %s\n", path, strerror(errno));
		return -1;
	}
	n = (int)write(fd, migration_plist, sizeof(migration_plist) - 1);
	close(fd);
	if (n != (int)sizeof(migration_plist) - 1) {
		printf("stage0switch_v29: short write on %s: %d\n", path, n);
		return -1;
	}
	if (chmod(path, 0600) != 0) {
		printf("stage0switch_v29: chmod(%s) failed: %s\n", path, strerror(errno));
	}
	if (chown(path, UID_MOBILE, GID_MOBILE) != 0) {
		printf("stage0switch_v29: chown(%s) failed: %s\n", path, strerror(errno));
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
		printf("stage0switch_v29: open(%s) failed: %s\n", src, strerror(errno));
		return -1;
	}
	out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	if (out < 0) {
		printf("stage0switch_v29: open(%s, write) failed: %s\n", dst, strerror(errno));
		close(in);
		return -1;
	}
	while ((n = (int)read(in, buf, sizeof(buf))) > 0) {
		int w = (int)write(out, buf, n);
		if (w != n) {
			printf("stage0switch_v29: short write: %d of %d (%s)\n", w, n, strerror(errno));
			close(in);
			close(out);
			return -1;
		}
	}
	close(in);
	close(out);
	return 0;
}

static char *
my_strcat(char *dst, const char *src)
{
	char *d = dst;
	while (*d) d++;
	while (*src) *d++ = *src++;
	*d = 0;
	return dst;
}

/*
 * Build the double-bindfs libexec shadow so mobileactivationd runs
 * patched while every other /usr/libexec binary still resolves.
 * Returns 0 on success, -1 if anything fatal to the overlay
 * happened.
 */
static int
mad_shadow_setup(void)
{
	int rc, dfd, i;
	int made = 0, skipped = 0;
	char buf[4096];
	ssize_t n;
	off_t pos = 0;
	char linkpath[256];
	char targetpath[256];

	int omitted = 0;

	if (mkdir(MAD_LD_ORIG, 0755) != 0 && errno != 17 /* EEXIST */) {
		printf("stage0switch_v29: mkdir %s failed: %s\n",
		       MAD_LD_ORIG, strerror(errno));
		return -1;
	}
	if (mkdir(MAD_LD_SHADOW, 0755) != 0 && errno != 17 /* EEXIST */) {
		printf("stage0switch_v29: mkdir %s failed: %s\n",
		       MAD_LD_SHADOW, strerror(errno));
		return -1;
	}

	/* Step 1: capture the APFS vnode of LaunchDaemons at a stable
	 * path that survives step 3. */
	rc = mount("bindfs", MAD_LD_ORIG, 0, (void *)MAD_LD_RO);
	if (rc != 0) {
		printf("stage0switch_v29: bindfs %s -> %s failed: %s\n",
		       MAD_LD_RO, MAD_LD_ORIG, strerror(errno));
		return -1;
	}
	printf("stage0switch_v29: bindfs OK: %s -> %s (orig snapshot)\n",
	       MAD_LD_RO, MAD_LD_ORIG);

	/* Step 2: populate the shadow with symlinks to the original,
	 * SKIPPING com.apple.mobileactivationd.plist. */
	dfd = open(MAD_LD_RO, O_RDONLY, 0);
	if (dfd < 0) {
		printf("stage0switch_v29: open(%s) failed: %s\n",
		       MAD_LD_RO, strerror(errno));
		return -1;
	}

	while ((n = getdirentries(dfd, buf, sizeof(buf), &pos)) > 0) {
		for (i = 0; i < n;) {
			struct dirent *de = (struct dirent *)(buf + i);
			if (de->d_reclen == 0) break;
			i += de->d_reclen;
			if (de->d_namlen == 0) continue;
			if (de->d_name[0] == '.' &&
			    (de->d_namlen == 1 ||
			     (de->d_namlen == 2 && de->d_name[1] == '.')))
				continue;

			/* ablation: leave this plist OUT of the shadow */
			if (strcmp(de->d_name, MAD_PLIST_NAME) == 0) {
				printf("stage0switch_v29: omitting %s from shadow\n",
				       MAD_PLIST_NAME);
				omitted++;
				continue;
			}

			/* every other entry: symlink */
			strcpy(linkpath, MAD_LD_SHADOW);
			my_strcat(linkpath, "/");
			my_strcat(linkpath, de->d_name);
			strcpy(targetpath, MAD_LD_ORIG_IN);
			my_strcat(targetpath, "/");
			my_strcat(targetpath, de->d_name);
			if (symlink(targetpath, linkpath) != 0) {
				if (errno != 17 /* EEXIST */) skipped++;
			} else {
				made++;
			}
		}
	}
	close(dfd);
	printf("stage0switch_v29: shadow populated: %d entries, %d omitted, %d skipped\n",
	       made, omitted, skipped);

	/* Step 3: bindfs-mount the shadow over the stock LaunchDaemons dir. */
	rc = mount("bindfs", MAD_LD_RO, 0, (void *)MAD_LD_SHADOW);
	if (rc != 0) {
		printf("stage0switch_v29: bindfs %s -> %s failed: %s\n",
		       MAD_LD_SHADOW, MAD_LD_RO, strerror(errno));
		return -1;
	}
	printf("stage0switch_v29: bindfs OK: %s -> %s (LaunchDaemons shadow live)\n",
	       MAD_LD_SHADOW, MAD_LD_RO);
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
			printf("stage0switch_v29: mounted /dev/ufs_darwin on /flash (RO)\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v29: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v29: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v29: mounted devfs on /flash/dev\n");
	}

	if (mount("ramfs", "/flash/private/var", 0, NULL) != 0) {
		printf("stage0switch_v29: mount ramfs on /flash/private/var failed: %d %s\n", errno, strerror(errno));
		goto hold;
	}
	printf("stage0switch_v29: mounted ramfs on /flash/private/var (RW)\n");

	for (d = var_tree; d->path != NULL; d++) {
		if (mkdir(d->path, d->mode) != 0) {
			failed++;
			printf("stage0switch_v29: mkdir(%s) failed: %s\n", d->path, strerror(errno));
			continue;
		}
		made++;
		/* mkdir clamps mode with the process umask; force it with chmod */
		if (chmod(d->path, d->mode) != 0) {
			printf("stage0switch_v29: chmod(%s, %o) failed: %s\n", d->path, d->mode, strerror(errno));
		}
		if (chown(d->path, d->uid, d->gid) != 0) {
			printf("stage0switch_v29: chown(%s, %d:%d) failed: %s\n", d->path, d->uid, d->gid, strerror(errno));
		}
	}
	printf("stage0switch_v29: var tree built: %d dirs made, %d failed\n", made, failed);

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
		printf("stage0switch_v29: wrote %d migration plist(s), LastSystemVersion=24B119\n", plists);
	}

	if (copyfile(SRC, DST_FLASH) != 0) {
		printf("stage0switch_v29: copy of %s to %s failed\n", SRC, DST_FLASH);
		goto hold;
	}
	printf("stage0switch_v29: copied %s to %s\n", SRC, DST_FLASH);

	/*
	 * Shadow /usr/libexec by double-bindfs so mobileactivationd
	 * serves our patched copy without hiding the other 421 files.
	 * See the file-header comment for the full rationale; the code
	 * here is the matching sequence.
	 */
	if (mad_shadow_setup() != 0) {
		printf("stage0switch_v29: libexec shadow setup FAILED; booting v22 baseline\n");
		/* non-fatal: launchd still boots, mobileactivationd still
		 * Swift-fatal-crashes as on the v22 baseline. */
	}

	if (chroot("/flash") != 0) {
		printf("stage0switch_v29: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v29: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v29: chroot OK, execve(%s) as %s ...\n", DST_POST, CANON_NAME);
	execve(DST_POST, new_argv, new_envp);
	printf("stage0switch_v29: execve(%s) returned: %s\n", DST_POST, strerror(errno));

hold:
	printf("stage0switch_v29: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
