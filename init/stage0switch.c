/*
 * stage0switch: Phase 7 kickoff — mount /dev/ufs_darwin on /flash, then
 * chroot + exec the REAL iOS 27 launchd from the on-flash Darwin APFS.
 *
 * Outcomes to watch for:
 *   - launchd prints its banner → iOS 27 init started on surya
 *   - panic in SEP / AMFI / IOKit / display driver → next stub to write
 *   - execve returns ENOENT → wrong path or missing dyld
 *   - execve returns ENOEXEC → Mach-O / dyld shared-cache mismatch
 *
 * Variant knob: change TARGET below for stage0switch_darwin (/sbin/launchd.darwin).
 */
#include "mini.h"

#ifndef TARGET
#define TARGET "/sbin/launchd"
#endif

/* BSD chroot syscall is 61; libmini doesn't wrap it. mini_syscall returns -1
 * with errno set on failure (see Lerror in start.S). */
static int
chroot(const char *path)
{
	return (int)mini_syscall(61, (long)path, 0, 0, 0, 0, 0);
}

static int
root_darwin(void)
{
	static char args[1024];
	size_t size = sizeof(args) - 1;
	const char *p;

	if (sysctlbyname("kern.bootargs", args, &size, NULL, 0) != 0) {
		return 0;
	}
	for (p = args; *p != 0; p++) {
		if ((p == args || p[-1] == ' ') && strncmp(p, "root_darwin=1", 13) == 0 && (p[13] == 0 || p[13] == ' ')) {
			return 1;
		}
	}
	return 0;
}

static void
hold_forever(void)
{
	printf("stage0switch: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
}

int
main(int argc, char **argv, char **envp)
{
	const int flash = root_darwin();
	const char *root_dev = flash ? "/dev/ufs_darwin" : "/dev/ufs_dsu";
	int fd = open("/dev/console", O_RDWR, 0), tries;
	char *new_argv[] = { (char *)TARGET, NULL };
	char *new_envp[] = { NULL };

	(void)argc, (void)argv, (void)envp;
	dup2(fd, 0);
	dup2(fd, 1);
	dup2(fd, 2);
	if (fd > 2) {
		close(fd);
	}
	printf("\n=== stage0switch: chroot and exec real launchd ===\n");
	printf("stage0switch: target is %s under %s\n", TARGET, root_dev);
	for (tries = 0; tries < 10; tries++) {
		if (mount("apfs", "/flash", MNT_RDONLY, (void *)root_dev) == 0) {
			printf("stage0switch: mounted %s on /flash\n", root_dev);
#ifdef STAGE0_DEVFS
			if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
				printf("stage0switch: mount devfs on /flash/dev failed: %d %s\n",
				    errno, strerror(errno));
			} else {
				printf("stage0switch: mounted devfs on /flash/dev\n");
			}
#endif
			if (chroot("/flash") != 0) {
				printf("stage0switch: chroot(/flash) failed: %s\n", strerror(errno));
				hold_forever();
			}
			if (chdir("/") != 0) {
				printf("stage0switch: chdir(/) failed: %s\n", strerror(errno));
				hold_forever();
			}
			printf("stage0switch: chroot OK, execve(%s) ...\n", TARGET);
			execve(new_argv[0], new_argv, new_envp);
			printf("stage0switch: execve(%s) returned, errno %d: %s\n",
			    TARGET, errno, strerror(errno));
			hold_forever();
		}
		usleep(100000);
	}
	printf("stage0switch: %s not available after 1 s: %s\n", root_dev, strerror(errno));
	hold_forever();
	return 0;
}
