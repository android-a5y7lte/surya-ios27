/*
 * stage0switch v18: use ramfs for /private/var instead of an mkapfs.py APFS
 * ramdisk. mkapfs.py builds volumes the kernel's apfs_rw.c refuses (one of
 * "sealed, encrypted, with snapshots, or of features unknown" at
 * apfs_fsw.c:apfs_wvol_open), so md1 mounted silently read-only in v14c-v17.
 * ramfs (bsd/miscfs/ramfs/ramfs.c) is hakios's built-in read-write filesystem
 * for /private/var and /tmp on devices with no storage driver; init/init.c
 * already uses the same mount call verbatim.
 *
 * The FIPS-patched launchd.darwin ships as /launchd.darwin.patched on the
 * resident md0 and gets copied into the ramfs before chroot. argv[0] lies
 * to the kernel: "/sbin/launchd", so anything downstream that string-matches
 * on the canonical launchd name still works.
 */
#include "mini.h"

#define SRC         "/launchd.darwin.patched"
#define DST_FLASH   "/flash/private/var/launchd.darwin.patched"
#define DST_POST    "/private/var/launchd.darwin.patched"
#define CANON_NAME  "/sbin/launchd"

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
		printf("stage0switch_v18: open(%s) failed: %s\n", src, strerror(errno));
		return -1;
	}
	out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	if (out < 0) {
		printf("stage0switch_v18: open(%s, write) failed: %s\n", dst, strerror(errno));
		close(in);
		return -1;
	}
	while ((n = (int)read(in, buf, sizeof(buf))) > 0) {
		int w = (int)write(out, buf, n);
		if (w != n) {
			printf("stage0switch_v18: short write: %d of %d (%s)\n", w, n, strerror(errno));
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

	(void)argc, (void)argv, (void)envp;
	dup2(fd, 0);
	dup2(fd, 1);
	dup2(fd, 2);
	if (fd > 2) {
		close(fd);
	}
	printf("\n=== stage0switch v18: ramfs /private/var + FIPS-patched launchd ===\n");

	for (tries = 0; tries < 10; tries++) {
		if (mount("apfs", "/flash", MNT_RDONLY, (void *)"/dev/ufs_darwin") == 0) {
			printf("stage0switch_v18: mounted /dev/ufs_darwin on /flash (RO)\n");
			break;
		}
		usleep(100000);
	}
	if (tries == 10) {
		printf("stage0switch_v18: /dev/ufs_darwin mount failed: %s\n", strerror(errno));
		goto hold;
	}

	if (mount("devfs", "/flash/dev", 0, NULL) != 0) {
		printf("stage0switch_v18: mount devfs on /flash/dev failed: %d %s\n", errno, strerror(errno));
	} else {
		printf("stage0switch_v18: mounted devfs on /flash/dev\n");
	}

	if (mount("ramfs", "/flash/private/var", 0, NULL) != 0) {
		printf("stage0switch_v18: mount ramfs on /flash/private/var failed: %d %s\n", errno, strerror(errno));
		goto hold;
	}
	printf("stage0switch_v18: mounted ramfs on /flash/private/var (RW)\n");

	if (copyfile(SRC, DST_FLASH) != 0) {
		printf("stage0switch_v18: copy of %s to %s failed\n", SRC, DST_FLASH);
		goto hold;
	}
	printf("stage0switch_v18: copied %s to %s\n", SRC, DST_FLASH);

	if (chroot("/flash") != 0) {
		printf("stage0switch_v18: chroot(/flash) failed: %s\n", strerror(errno));
		goto hold;
	}
	if (chdir("/") != 0) {
		printf("stage0switch_v18: chdir(/) failed: %s\n", strerror(errno));
	}
	printf("stage0switch_v18: chroot OK, execve(%s) as %s ...\n", DST_POST, CANON_NAME);
	execve(DST_POST, new_argv, new_envp);
	printf("stage0switch_v18: execve(%s) returned: %s\n", DST_POST, strerror(errno));

hold:
	printf("stage0switch_v18: holding; loader_return_after is expected to end the run\n");
	for (;;) {
		usleep(1000000);
	}
	return 0;
}
