/*
 * stage0switch v16: same as v14, but execve the FIPS-patched launchd.darwin
 * from the md1 overlay (/private/var/launchd.darwin.patched after chroot),
 * with argv[0] = "/sbin/launchd" so anything downstream that string-matches
 * on the canonical launchd name still works.
 *
 * The overlay binary is launchd.darwin with Boot.fips.ProgramArguments set to
 * ["cc_fips_test", "-N"] (skip FIPS integrity check; POST self-tests still run)
 * and Boot.sysstatuscheck.RebootOnSuccess removed. See
 * ios-vayu/tools/launchd-fips-noverify.py.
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
	printf("\n=== stage0switch v16: FIPS-patched launchd via /var overlay ===\n");
	printf("stage0switch_v16: target is %s (argv[0]=%s)\n", TARGET, CANON_NAME);

	for (tries = 0; tries < 10; tries++) {
		if (mount("apfs", "/flash", MNT_RDONLY, (void *)"/dev/ufs_darwin") == 0) {
			printf("stage0switch_v16: mounted /dev/ufs_darwin on /flash\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v16: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v16: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v16: mounted devfs on /flash/dev\n");
	}

	if (mount("apfs", "/flash/private/var", 0, (void *)"/dev/md1") != 0) {
		printf("stage0switch_v16: mount /dev/md1 on /flash/private/var failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v16: mounted /dev/md1 on /flash/private/var (writable)\n");
	}

	if (chroot("/flash") != 0) {
		printf("stage0switch_v16: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v16: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v16: chroot OK, execve(%s) as %s ...\n", TARGET, CANON_NAME);
	execve(TARGET, new_argv, new_envp);
	printf("stage0switch_v16: execve(%s) returned: %s\n", TARGET, strerror(errno));

hold:
	printf("stage0switch_v16: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
