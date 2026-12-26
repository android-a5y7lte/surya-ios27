/*
 * stage0switch v14: mount md0 (mini) as /, mount /dev/ufs_darwin on /flash
 * (RO), mount devfs on /flash/dev, mount md1 (var-overlay) on /flash/private/var
 * (writable), chroot /flash, execve launchd.darwin.
 *
 * v14 adds the /dev/md1 mount of the var-overlay compared to v11.
 */
#include "mini.h"

#define TARGET "/sbin/launchd.darwin"

static int
chroot(const char *path)
{
	return (int)mini_syscall(61, (long)path, 0, 0, 0, 0, 0);
}

int
main(int argc, char **argv, char **envp)
{
	int fd = open("/dev/console", O_RDWR, 0), tries;
	char *const new_argv[] = { (char *)TARGET, NULL };
	char *const new_envp[] = { NULL };

	(void)argc, (void)argv, (void)envp;
	dup2(fd, 0);
	dup2(fd, 1);
	dup2(fd, 2);
	if (fd > 2) {
		close(fd);
	}
	printf("\n=== stage0switch v14: chroot + exec real launchd (with /var overlay) ===\n");
	printf("stage0switch_v14: target is %s under /dev/ufs_darwin + /dev/md1 overlay\n", TARGET);
	for (tries = 0; tries < 10; tries++) {
		if (mount("apfs", "/flash", MNT_RDONLY, (void *)"/dev/ufs_darwin") == 0) {
			printf("stage0switch_v14: mounted /dev/ufs_darwin on /flash\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v14: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v14: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v14: mounted devfs on /flash/dev\n");
	}

	if (mount("apfs", "/flash/private/var", 0, (void *)"/dev/md1") != 0) {
		printf("stage0switch_v14: mount /dev/md1 on /flash/private/var failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v14: mounted /dev/md1 on /flash/private/var (writable)\n");
	}

	if (chroot("/flash") != 0) {
		printf("stage0switch_v14: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v14: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v14: chroot OK, execve(%s) ...\n", TARGET);
	execve(TARGET, new_argv, new_envp);
	printf("stage0switch_v14: execve(%s) returned: %s\n", TARGET, strerror(errno));

hold:
	printf("stage0switch_v14: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
