/*
 * stage0switch v20: v19 /var tree + chown for iOS user accounts + extra
 * SpringBoard/BaseBoardUI cache dirs.
 *
 * v19 got us past tzinit all the way to backboardd and Apple logo render,
 * but SpringBoard crash-loops with a SIGTRAP from
 * -[BSUIMappedImageCache initWithUniqueIdentifier:options:]+1140 (CFString
 * "Couldn't create directory at %@ with error %@" at line 225 of
 * BSUIMappedImageCache.m). The precondition failing is NSFileManager's
 * createDirectoryAtPath:withIntermediateDirectories:attributes:error:
 * returning a non-nil NSError, because the cachesPath lives under
 * /private/var/mobile/… and /var/mobile is root-owned in v19's ramfs,
 * while SpringBoard runs as mobile (uid 501). chown on the mobile tree
 * (ramfs supports it: bsd/miscfs/ramfs/ramfs.c:207 node->rn_uid = vap->
 * va_uid) and a few extra iOS caches dirs that daemons expect to exist.
 *
 * The list of dirs is a superset of what we have observed daemons touch
 * through v19. Leaf files and any deeper subtree come from the daemons
 * themselves on first write.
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
	{ "/flash/private/var/mobile/Library/terminus",        0755,  UID_MOBILE, GID_MOBILE },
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
	{ NULL, 0, 0, 0 },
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
		printf("stage0switch_v20: open(%s) failed: %s\n", src, strerror(errno));
		return -1;
	}
	out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	if (out < 0) {
		printf("stage0switch_v20: open(%s, write) failed: %s\n", dst, strerror(errno));
		close(in);
		return -1;
	}
	while ((n = (int)read(in, buf, sizeof(buf))) > 0) {
		int w = (int)write(out, buf, n);
		if (w != n) {
			printf("stage0switch_v20: short write: %d of %d (%s)\n", w, n, strerror(errno));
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
			printf("stage0switch_v20: mounted /dev/ufs_darwin on /flash (RO)\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v20: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v20: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v20: mounted devfs on /flash/dev\n");
	}

	if (mount("ramfs", "/flash/private/var", 0, NULL) != 0) {
		printf("stage0switch_v20: mount ramfs on /flash/private/var failed: %d %s\n", errno, strerror(errno));
		goto hold;
	}
	printf("stage0switch_v20: mounted ramfs on /flash/private/var (RW)\n");

	for (d = var_tree; d->path != NULL; d++) {
		if (mkdir(d->path, d->mode) != 0) {
			failed++;
			printf("stage0switch_v20: mkdir(%s) failed: %s\n", d->path, strerror(errno));
			continue;
		}
		made++;
		/* mkdir clamps mode with the process umask; force it with chmod */
		if (chmod(d->path, d->mode) != 0) {
			printf("stage0switch_v20: chmod(%s, %o) failed: %s\n", d->path, d->mode, strerror(errno));
		}
		if (chown(d->path, d->uid, d->gid) != 0) {
			printf("stage0switch_v20: chown(%s, %d:%d) failed: %s\n", d->path, d->uid, d->gid, strerror(errno));
		}
	}
	printf("stage0switch_v20: var tree built: %d dirs made, %d failed\n", made, failed);

	if (copyfile(SRC, DST_FLASH) != 0) {
		printf("stage0switch_v20: copy of %s to %s failed\n", SRC, DST_FLASH);
		goto hold;
	}
	printf("stage0switch_v20: copied %s to %s\n", SRC, DST_FLASH);

	if (chroot("/flash") != 0) {
		printf("stage0switch_v20: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v20: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v20: chroot OK, execve(%s) as %s ...\n", DST_POST, CANON_NAME);
	execve(DST_POST, new_argv, new_envp);
	printf("stage0switch_v20: execve(%s) returned: %s\n", DST_POST, strerror(errno));

hold:
	printf("stage0switch_v20: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
