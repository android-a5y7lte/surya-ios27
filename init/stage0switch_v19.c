/*
 * stage0switch v19: v18 + pre-populate /var tree in the ramfs overlay.
 *
 * v18 proved ramfs-on-/flash/private/var is writable — the copy of
 * launchd.darwin.patched into it succeeded and launchd execve'd fine. But
 * the ramfs starts empty, so tzinit's
 *   symlink("/usr/share/zoneinfo.default", "/var/db/timezone/zoneinfo")
 * fails ENOENT (no /var/db/timezone directory) and tzinit exits 2.
 * auearlyboot's mkdir("/var/tmp/com.apple.auearlyboot/") also fails ENOENT
 * (no /var/tmp parent).
 *
 * This stage pre-creates the canonical iOS /var tree in the ramfs before
 * chroot. The list is a superset of the v14c pre-populated overlay plus
 * every /var path the v18 log showed daemons touching. iOS daemons run as
 * root and create their own leaf files, so only the parent directories are
 * needed.
 */
#include "mini.h"

#define SRC         "/launchd.darwin.patched"
#define DST_FLASH   "/flash/private/var/launchd.darwin.patched"
#define DST_POST    "/private/var/launchd.darwin.patched"
#define CANON_NAME  "/sbin/launchd"

struct dirent_spec {
	const char   *path;
	unsigned int  mode;
};

/* Order matters: each path's parent must already exist. */
static const struct dirent_spec var_tree[] = {
	{ "/flash/private/var/audit",                          0750 },
	{ "/flash/private/var/backups",                        0755 },
	{ "/flash/private/var/cores",                          0777 },
	{ "/flash/private/var/db",                             0755 },
	{ "/flash/private/var/db/timezone",                    0755 },
	{ "/flash/private/var/db/timezone/tz",                 0755 },
	{ "/flash/private/var/db/com.apple.xpc.launchd",       0755 },
	{ "/flash/private/var/empty",                          0755 },
	{ "/flash/private/var/folders",                        0755 },
	{ "/flash/private/var/installd",                       0700 },
	{ "/flash/private/var/keybags",                        0755 },
	{ "/flash/private/var/lib",                            0755 },
	{ "/flash/private/var/local",                          0755 },
	{ "/flash/private/var/log",                            0755 },
	{ "/flash/private/var/MobileDevice",                   0755 },
	{ "/flash/private/var/MobileSoftwareUpdate",           0755 },
	{ "/flash/private/var/mobile",                         0755 },
	{ "/flash/private/var/mobile/Library",                 0755 },
	{ "/flash/private/var/mobile/Library/Caches",          0755 },
	{ "/flash/private/var/mobile/Library/Preferences",     0755 },
	{ "/flash/private/var/mobile/Library/terminus",        0755 },
	{ "/flash/private/var/mobile/Documents",               0755 },
	{ "/flash/private/var/mobile/Media",                   0755 },
	{ "/flash/private/var/mobile/tmp",                     01777 },
	{ "/flash/private/var/msgs",                           0755 },
	{ "/flash/private/var/networkd",                       0755 },
	{ "/flash/private/var/preferences",                    0755 },
	{ "/flash/private/var/preferences/Logging",            0755 },
	{ "/flash/private/var/preferences/SystemConfiguration", 0755 },
	{ "/flash/private/var/root",                           0700 },
	{ "/flash/private/var/root/Library",                   0700 },
	{ "/flash/private/var/run",                            0755 },
	{ "/flash/private/var/select",                         0755 },
	{ "/flash/private/var/spool",                          0755 },
	{ "/flash/private/var/tmp",                            01777 },
	{ "/flash/private/var/vm",                             0755 },
	{ "/flash/private/var/wireless",                       0755 },
	{ "/flash/private/var/wireless/Library",               0755 },
	{ NULL, 0 },
};

static int
chroot(const char *path)
{
	return (int)mini_syscall(61, (long)path, 0, 0, 0, 0, 0);
}

static int
copyfile(const char *src, const char *dst)
{
	char buf[16384];
	int in = open(src, O_RDONLY, 0);
	int out, n;

	if (in < 0) {
		printf("stage0switch_v19: open(%s) failed: %s\n", src, strerror(errno));
		return -1;
	}
	out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	if (out < 0) {
		printf("stage0switch_v19: open(%s, write) failed: %s\n", dst, strerror(errno));
		close(in);
		return -1;
	}
	while ((n = (int)read(in, buf, sizeof(buf))) > 0) {
		int w = (int)write(out, buf, n);
		if (w != n) {
			printf("stage0switch_v19: short write: %d of %d (%s)\n", w, n, strerror(errno));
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
			printf("stage0switch_v19: mounted /dev/ufs_darwin on /flash (RO)\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v19: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v19: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v19: mounted devfs on /flash/dev\n");
	}

	if (mount("ramfs", "/flash/private/var", 0, NULL) != 0) {
		printf("stage0switch_v19: mount ramfs on /flash/private/var failed: %d %s\n", errno, strerror(errno));
		goto hold;
	}
	printf("stage0switch_v19: mounted ramfs on /flash/private/var (RW)\n");

	for (d = var_tree; d->path != NULL; d++) {
		if (mkdir(d->path, d->mode) == 0) {
			made++;
		} else {
			failed++;
			printf("stage0switch_v19: mkdir(%s) failed: %s\n", d->path, strerror(errno));
		}
	}
	printf("stage0switch_v19: var tree built: %d dirs made, %d failed\n", made, failed);

	if (copyfile(SRC, DST_FLASH) != 0) {
		printf("stage0switch_v19: copy of %s to %s failed\n", SRC, DST_FLASH);
		goto hold;
	}
	printf("stage0switch_v19: copied %s to %s\n", SRC, DST_FLASH);

	if (chroot("/flash") != 0) {
		printf("stage0switch_v19: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v19: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v19: chroot OK, execve(%s) as %s ...\n", DST_POST, CANON_NAME);
	execve(DST_POST, new_argv, new_envp);
	printf("stage0switch_v19: execve(%s) returned: %s\n", DST_POST, strerror(errno));

hold:
	printf("stage0switch_v19: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
