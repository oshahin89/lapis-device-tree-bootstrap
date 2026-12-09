/*
 * lapis k151: Location Services switched on, before launchd starts locationd (etc/rc.jobs of the small image).
 *
 * k150: locationd ran (k148) and the compass service was there, but locationd said "location services is now disabled"
 * and the Compass app had nothing; Settings showed no Location Services page to turn them on. The switch is
 * locationd's preference LocationServicesEnabledIn8.0 (CoreLocation 27.2's name), in root's preferences
 * (locationd runs as root) and, as some builds read it there, mobile's: set to true in both files, the rest of each
 * file kept. Run once a boot, as root, before cfprefsd and locationd exist; says what it did on the console.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define KEY "LocationServicesEnabledIn8.0"

static void
mkdirs(const char *path, uid_t uid, gid_t gid)
{
	char p[512];

	snprintf(p, sizeof(p), "%s", path);
	for (char *s = p + 1; *s; s++) {
		if (*s == '/') {
			*s = 0;
			if (mkdir(p, 0755) == 0) {
				chown(p, uid, gid);
			}
			*s = '/';
		}
	}
}

static int
set_on(const char *path, uid_t uid, gid_t gid)
{
	CFMutableDictionaryRef dict = NULL;
	CFURLRef url;
	CFDataRef data;
	CFPropertyListRef old = NULL;
	CFBooleanRef was;
	int fd;

	mkdirs(path, uid, gid);
	fd = open(path, O_RDONLY);
	if (fd >= 0) {
		struct stat st;

		if (fstat(fd, &st) == 0 && st.st_size > 0 && st.st_size < (8 << 20)) {
			UInt8 *buf = malloc((size_t)st.st_size);

			if (buf != NULL && read(fd, buf, (size_t)st.st_size) == st.st_size) {
				data = CFDataCreate(NULL, buf, st.st_size);
				old = CFPropertyListCreateWithData(NULL, data, kCFPropertyListImmutable, NULL, NULL);
				CFRelease(data);
			}
			free(buf);
		}
		close(fd);
	}
	if (old != NULL && CFGetTypeID(old) == CFDictionaryGetTypeID()) {
		dict = CFDictionaryCreateMutableCopy(NULL, 0, old);
	} else {
		dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	}
	was = CFDictionaryGetValue(dict, CFSTR(KEY));
	if (was == kCFBooleanTrue) {
		printf("lapis locon: %s: Location Services already on\n", path);
		if (old) CFRelease(old);
		CFRelease(dict);
		return 0;
	}
	CFDictionarySetValue(dict, CFSTR(KEY), kCFBooleanTrue);
	data = CFPropertyListCreateData(NULL, dict, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
	if (data == NULL) {
		printf("lapis locon: %s: could not make the plist\n", path);
		return 1;
	}
	{
		char tmp[600];

		snprintf(tmp, sizeof(tmp), "%s.lapis", path);
		fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
		if (fd < 0 || write(fd, CFDataGetBytePtr(data), (size_t)CFDataGetLength(data)) != CFDataGetLength(data)) {
			printf("lapis locon: %s: write failed (%d)\n", tmp, errno);
			if (fd >= 0) close(fd);
			return 1;
		}
		fsync(fd);
		close(fd);
		chown(tmp, uid, gid);
		if (rename(tmp, path) != 0) {
			printf("lapis locon: %s: rename failed (%d)\n", path, errno);
			return 1;
		}
	}
	printf("lapis locon: %s: Location Services switched on (%s before)\n", path,
	    was == kCFBooleanFalse ? "off" : "not set");
	(void)url;
	CFRelease(data);
	if (old) CFRelease(old);
	CFRelease(dict);
	return 0;
}

int
main(void)
{
	int r = 0;

	r |= set_on("/private/var/root/Library/Preferences/com.apple.locationd.plist", 0, 0);
	r |= set_on("/private/var/mobile/Library/Preferences/com.apple.locationd.plist", 501, 501);
	return r;
}
