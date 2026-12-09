/*
 * Applications in /private/var/jb/Applications registered with LaunchServices (rc.jobs: /hakios/bin/hakios-lsapps &).
 *
 * init union-mounts that directory over the system's /Applications (system_image_applications), but iOS 27's
 * LaunchServices only scans /Applications when it rebuilds its system applications (after an update), and it no
 * longer takes registerApplicationDictionary: (uicache). So: each application there whose bundle identifier
 * LaunchServices does not know yet makes this ask for that rebuild,
 * -[LSApplicationWorkspace _LSPrivateRebuildApplicationDatabasesForSystemApps:internal:user:uid:] -- once, and
 * nothing at all when every one is known. Nothing is deleted.
 */
#import <Foundation/Foundation.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

#define DIR "/private/var/jb/Applications"

static BOOL
known(NSString *identifier)
{
	Class record = objc_getClass("LSApplicationRecord");
	NSError *error = nil;
	id r;

	if (record == Nil) {
		return NO;
	}
	r = ((id (*)(id, SEL, NSString *, BOOL, NSError **))objc_msgSend)([record alloc],
	    sel_registerName("initWithBundleIdentifier:allowPlaceholder:error:"), identifier, NO, &error);
	return r != nil;
}

/* boot-arg NAME=0 given (kern.bootargs) */
static BOOL
boot_arg_off(const char *name)
{
	char args[1024] = " ", want[64];
	size_t size = sizeof(args) - 2;

	if (sysctlbyname("kern.bootargs", args + 1, &size, NULL, 0) != 0) {
		return NO;
	}
	snprintf(want, sizeof(want), " %s=0", name);
	for (char *at = strstr(args, want); at != NULL; at = strstr(at + 1, want)) {
		if (at[strlen(want)] == ' ' || at[strlen(want)] == 0) {
			return YES;
		}
	}
	return NO;
}

int
main(int argc, char **argv)
{
	@autoreleasepool {
		NSError *listing = nil;
		NSArray *apps;
		NSMutableArray *missing = [NSMutableArray array];
		id workspace;
		SEL rebuild = sel_registerName("_LSPrivateRebuildApplicationDatabasesForSystemApps:internal:user:uid:");

		setbuf(stdout, NULL);
		/* --boot (the job list): boot-arg lsapps=0 leaves LaunchServices as the boot left it, to see what it dropped */
		if (argc > 1 && strcmp(argv[1], "--boot") == 0 && boot_arg_off("lsapps")) {
			printf("hakios-lsapps: lsapps=0, nothing done\n");
			return 0;
		}
		sleep(30);              /* (lsd up and its database loaded) */
		apps = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:@DIR error:&listing];
		if (apps == nil) {
			printf("hakios-lsapps: " DIR " not listed: %s\n", [[listing description] UTF8String]);
		}
		for (NSString *name in apps) {
			/* (one of them, through the union: without it nothing here can be registered) */
			if ([name hasSuffix:@".app"]) {
				NSString *through = [@"/Applications" stringByAppendingPathComponent:name];

				if (![[NSFileManager defaultManager] fileExistsAtPath:through]) {
					printf("hakios-lsapps: %s is NOT seen through the union mount\n", [through UTF8String]);
				}
				break;
			}
		}
		for (NSString *name in apps) {
			NSDictionary *info;

			if (![name hasSuffix:@".app"]) {
				continue;
			}
			info = [NSDictionary dictionaryWithContentsOfFile:[NSString stringWithFormat:@DIR "/%@/Info.plist", name]];
			if (info[@"CFBundleIdentifier"] != nil && !known(info[@"CFBundleIdentifier"])) {
				[missing addObject:info[@"CFBundleIdentifier"]];
			}
		}
		if (missing.count == 0) {
			printf("hakios-lsapps: %lu application(s) in " DIR ", all registered\n", (unsigned long)apps.count);
			return 0;
		}
		printf("hakios-lsapps: not registered yet: %s; asking LaunchServices to rebuild the system applications\n",
		    [[missing componentsJoinedByString:@", "] UTF8String]);
		workspace = ((id (*)(id, SEL))objc_msgSend)(objc_getClass("LSApplicationWorkspace"), sel_registerName("defaultWorkspace"));
		if (workspace == nil || ![workspace respondsToSelector:rebuild]) {
			printf("hakios-lsapps: no %s here\n", sel_getName(rebuild));
			return 1;
		}
		/* (the last argument is a pointer to a uid -- NULL: the default domain; a uid by value faulted) */
		BOOL ok = ((BOOL (*)(id, SEL, BOOL, BOOL, BOOL, const unsigned *))objc_msgSend)(workspace, rebuild, YES, NO, YES, NULL);
		printf("hakios-lsapps: rebuild %s; ", ok ? "done" : "refused");
		for (NSString *identifier in missing) {
			printf("%s %s; ", [identifier UTF8String], known(identifier) ? "registered" : "still not registered");
		}
		printf("\n");
	}
	return 0;
}
