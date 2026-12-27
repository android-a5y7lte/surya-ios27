/*
 * stage0switch v17: same as v16, but pass "/dev/md1,rw" as the APFS mount data
 * (the hakios apfs mount takes ",rw" to open the volume read-write; without the
 * suffix it mounts RO, which is why every write in v14c-v16 silently failed and
 * tzinit[19] panicked at rmdir/symlink of /var/db/timezone/zoneinfo). Also
 * drops the pre-created /db/timezone/zoneinfo/ directory in favor of letting
 * tzinit create its own symlink to /usr/share/zoneinfo.default on first boot.
 */
#include "mini.h"

#define TARGET      "/private/var/launchd.darwin.patched"
#define CANON_NAME  "/sbin/launchd"

static int
chroot(const char *path)
{
	return (int)mini_syscall(61, (long)path, 0, 0, 0, 0, 0);
}

int
main(int argc, char **argv, char **envp)
{
	int fd = open("/dev/console", O_RDWR, 0), tries;
	char *const new_argv[] = { (char *)CANON_NAME, NULL };
	char *const new_envp[] = { NULL };

	(void)argc, (void)argv, (void)envp;
	dup2(fd, 0);
	dup2(fd, 1);
	dup2(fd, 2);
	if (fd > 2) {
		close(fd);
	}
	printf("\n=== stage0switch v17: writable /var overlay (md1,rw) + FIPS-patched launchd ===\n");
	printf("stage0switch_v17: target is %s (argv[0]=%s)\n", TARGET, CANON_NAME);

	for (tries = 0; tries < 10; tries++) {
		if (mount("apfs", "/flash", MNT_RDONLY, (void *)"/dev/ufs_darwin") == 0) {
			printf("stage0switch_v17: mounted /dev/ufs_darwin on /flash (RO)\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v17: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v17: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v17: mounted devfs on /flash/dev\n");
	}

	if (mount("apfs", "/flash/private/var", 0, (void *)"/dev/md1,rw") != 0) {
		printf("stage0switch_v17: mount /dev/md1,rw on /flash/private/var failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v17: mounted /dev/md1,rw on /flash/private/var (RW)\n");
	}

	if (chroot("/flash") != 0) {
		printf("stage0switch_v17: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v17: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v17: chroot OK, execve(%s) as %s ...\n", TARGET, CANON_NAME);
	execve(TARGET, new_argv, new_envp);
	printf("stage0switch_v17: execve(%s) returned: %s\n", TARGET, strerror(errno));

hold:
	printf("stage0switch_v17: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
