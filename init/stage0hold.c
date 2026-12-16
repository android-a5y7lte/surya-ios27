/*
 * /sbin/launchd variant for bring-up: tries the same mount as stage0dsu
 * but, on any failure, holds forever (no reboot). On surya right now
 * /dev/ufs_dsu does not exist, so stage0dsu's final reboot(RB_HALT)
 * triggers XNU's PMRD shutdown, cuts SoC power and cold-boots Android.
 * This hold-forever variant lets loader_return_after return cleanly.
 */
#include "mini.h"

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
	printf("stage0hold: holding; loader_return_after is expected to end the run\n");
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

	(void)argc, (void)argv, (void)envp;
	dup2(fd, 0);
	dup2(fd, 1);
	dup2(fd, 2);
	if (fd > 2) {
		close(fd);
	}
	printf("\n=== stage0hold: bring-up launchd, holds on failure ===\n");
	printf("stage0hold: would mount %s on /flash (same as stage0dsu)\n", root_dev);
	for (tries = 0; tries < 10; tries++) {
		if (mount("apfs", "/flash", MNT_RDONLY, (void *)root_dev) == 0) {
			printf("stage0hold: mounted %s; holding (would have switched root)\n", root_dev);
			hold_forever();
		}
		usleep(100000);
	}
	printf("stage0hold: %s not available after 1 s: %s\n", root_dev, strerror(errno));
	hold_forever();
	return 0;
}
