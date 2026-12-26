/*
 * v9: stage0hold + readdir of /flash and /flash/sbin after mount succeeds.
 * Purpose: visual proof the iOS 27 Darwin APFS is readable, not just mountable.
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
	printf("stage0listdir: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
}

/* Print up to `max` entries of a directory path. One name per line to make the
 * screenshot easy to read. */
static void
list_dir(const char *path, int max)
{
	char buf[8192];
	off_t pos = 0;
	ssize_t n;
	int fd, count = 0;

	printf("\n--- listing %s (first %d entries) ---\n", path, max);
	fd = open(path, O_RDONLY, 0);
	if (fd < 0) {
		printf("stage0listdir: open(%s) failed: %s\n", path, strerror(errno));
		return;
	}
	while ((n = getdirentries(fd, buf, sizeof(buf), &pos)) > 0 && count < max) {
		char *p = buf, *end = buf + n;

		while (p < end && count < max) {
			struct dirent *de = (struct dirent *)p;

			if (de->d_reclen == 0) {
				break;
			}
			if (de->d_namlen > 0 &&
			    !(de->d_name[0] == '.' && (de->d_name[1] == 0 ||
			                               (de->d_name[1] == '.' && de->d_name[2] == 0)))) {
				printf("  [%c] %s\n",
				    (de->d_type == DT_DIR) ? 'd' :
				    (de->d_type == DT_REG) ? 'f' :
				    (de->d_type == DT_LNK) ? 'l' : '?',
				    de->d_name);
				count++;
			}
			p += de->d_reclen;
		}
	}
	if (n < 0) {
		printf("stage0listdir: getdirentries(%s) failed: %s\n", path, strerror(errno));
	}
	printf("--- %d entries printed from %s ---\n", count, path);
	close(fd);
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
	printf("\n=== stage0listdir: mount + readdir /flash on surya ===\n");
	printf("stage0listdir: would mount %s on /flash\n", root_dev);
	for (tries = 0; tries < 10; tries++) {
		if (mount("apfs", "/flash", MNT_RDONLY, (void *)root_dev) == 0) {
			printf("stage0listdir: mounted %s on /flash\n", root_dev);
			list_dir("/flash", 20);
			list_dir("/flash/sbin", 20);
			list_dir("/flash/usr", 20);
			list_dir("/flash/System", 20);
			hold_forever();
		}
		usleep(100000);
	}
	printf("stage0listdir: %s not available after 1 s: %s\n", root_dev, strerror(errno));
	hold_forever();
	return 0;
}
