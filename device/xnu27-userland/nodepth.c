/*
 * libhakios-nodepth: a camera without depth (and without video thumbnails) for the lapis's iPhone 11 Pro Max identity (k196). Inserted by
 * /hakios/etc/inject.conf into cameracaptured and Camera.
 *
 * k195: hakios's camera (libhakios-capture, camera_device.c) runs in cameracaptured and reads our frames, but every
 * time the Camera app sets up, cameracaptured dies: "NSInvalidArgumentException: Output can't be nil" in
 * CMCapture's graph, just after the stream was asked for an output it does not have: "Depth". hakios's tables are the
 * same as D431's (sizes, frame rates, FES, sensor IDs 0x0503/0x0514), but D431's AVCaptureSession.plist gives the
 * back and front cameras' "Photo" format a DepthCompanionFormat (csu_getDepthDataFormatsDict), so the format says
 * it has depth, the session wants a Depth output from the source, and our source has none.
 *
 * k196: depth gone, the same abort. Found by naming the stack (~/ios27/tools/dsc_objc.py, dsc_dis.py): -[BWGraph
 * connectOutput:toInput:pipelineStage:deferredAttach:] throws for the video thumbnail sink pipeline
 * (FigCaptureVideoThumbnailSinkPipeline, "com.apple.capture.preview.thumbnails"), whose upstream is the preview sink
 * pipeline's -videoThumbnailSinkOutput: nil with hakios's stream. k197: -videoThumbnailSinkConfigurations is an
 * empty array, so no video thumbnail sink is made (the Camera app's small live thumbnails; nothing else).
 * k197: past that, the same abort in -[FigCaptureMovieFileSinkTailPipeline initWithConfiguration:...]: the movie
 * file sink's upstream is nil too. k198: the parsed configuration has no movie file, depth data or vision data sinks
 * (no video recording; preview and photographs stay).
 *
 * Here every method of the capture frameworks' classes (CMCapture, AVFCapture, AVFoundation) that says depth is
 * there says it is not: -depthCompanionFormat nil, -supportedDepthDataFormats an empty array,
 * -(is)DepthDataDeliverySupported NO; and -videoThumbnailSinkConfigurations an empty array. Each method replaced is said once, and its first calls.
 *
 * Built (hakios darwin/userland/env.sh sourced): $DYN -dynamiclib -install_name /hakios/lib/libhakios-nodepth.dylib
 * -lobjc -framework CoreFoundation, pac_strip, ldid -S; into root26-darwin-tree/lib; inject.conf:
 * "/hakios/lib/libhakios-nodepth.dylib cameracaptured Camera".
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef signed char BOOL_t;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned calls;

static void
say(const char *fmt, ...)
{
	char line[400];
	va_list ap;
	int fd, n;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (n <= 0) {
		return;
	}
	if (n >= (int)sizeof(line)) {
		n = sizeof(line) - 1;
	}
	fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		(void)write(fd, line, (size_t)n);
		close(fd);
	}
}

static void
said(id self, SEL sel)
{
	if (__atomic_fetch_add(&calls, 1, __ATOMIC_RELAXED) < 12) {
		say("nodepth: %s[%d] -[%s %s]: none (no depth, sinks dropped)\n", getprogname(), getpid(), class_getName(object_getClass(self)),
		    sel_getName(sel));
	}
}

static id
no_object(id self, SEL sel)
{
	said(self, sel);
	return NULL;
}

static id
no_array(id self, SEL sel)
{
	static CFArrayRef empty;

	said(self, sel);
	if (empty == NULL) {
		empty = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
	}
	return (id)empty;
}

static BOOL_t
no_bool(id self, SEL sel)
{
	said(self, sel);
	return 0;
}

/*
 * k198: the sinks dropped (the session's parsed configuration says it has none): Apple's method is called and an
 * empty object of its result's kind (array or dictionary) is given instead.
 */
static struct {
	SEL sel;
	IMP original;
} dropped[8];
static unsigned ndropped;

static id
no_sinks(id self, SEL sel)
{
	static CFArrayRef empty_array;
	static CFDictionaryRef empty_dict;
	IMP original = NULL;
	id r;

	for (unsigned i = 0; i < ndropped; i++) {
		if (dropped[i].sel == sel) {
			original = dropped[i].original;
		}
	}
	if (original == NULL) {
		return NULL;
	}
	r = ((id (*)(id, SEL))original)(self, sel);
	if (r == NULL) {
		return r;
	}
	said(self, sel);
	if (CFGetTypeID((CFTypeRef)r) == CFDictionaryGetTypeID()) {
		if (empty_dict == NULL) {
			empty_dict = CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		}
		return (id)empty_dict;
	}
	if (CFGetTypeID((CFTypeRef)r) == CFArrayGetTypeID()) {
		if (empty_array == NULL) {
			empty_array = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
		}
		return (id)empty_array;
	}
	return r;               /* (neither: Apple's, untouched) */
}

static const struct {
	const char *sel;
	char ret;               /* the return type wanted: '@' an object, 'B' a BOOL ('c' too) */
	IMP with;
} replaced[] = {
	{ "depthCompanionFormat", '@', (IMP)no_object },
	{ "supportedDepthDataFormats", '@', (IMP)no_array },
	{ "depthDataDeliverySupported", 'B', (IMP)no_bool },
	{ "isDepthDataDeliverySupported", 'B', (IMP)no_bool },
	{ "videoThumbnailSinkConfigurations", '@', (IMP)no_array },
	{ "parsedMovieFileSinkConfigurations", '@', (IMP)no_sinks },
	{ "parsedDepthDataSinkConfigurations", '@', (IMP)no_sinks },
	{ "parsedVisionDataSinkConfigurations", '@', (IMP)no_sinks },
};

static void
hook_class(Class cls)
{
	unsigned count = 0;
	Method *methods = class_copyMethodList(cls, &count);

	for (unsigned i = 0; i < count; i++) {
		const char *name = sel_getName(method_getName(methods[i])), *types = method_getTypeEncoding(methods[i]);

		for (unsigned k = 0; k < sizeof(replaced) / sizeof(replaced[0]); k++) {
			if (strcmp(name, replaced[k].sel) != 0 || types == NULL) {
				continue;
			}
			if (types[0] != replaced[k].ret && !(replaced[k].ret == 'B' && types[0] == 'c')) {
				say("nodepth: %s[%d]: -[%s %s] is of type %s: left alone\n", getprogname(), getpid(), class_getName(cls),
				    name, types);
				continue;
			}
			if (method_getImplementation(methods[i]) != replaced[k].with) {
				if (replaced[k].with == (IMP)no_sinks) {
					if (ndropped >= sizeof(dropped) / sizeof(dropped[0])) {
						continue;
					}
					dropped[ndropped].sel = method_getName(methods[i]);
					dropped[ndropped].original = method_getImplementation(methods[i]);
					ndropped++;
				}
				method_setImplementation(methods[i], replaced[k].with);
				say("nodepth: %s[%d]: -[%s %s] says no depth\n", getprogname(), getpid(), class_getName(cls), name);
			}
		}
	}
	free(methods);
}

/*
 * k209: the Camera app keeps to Photo. Its Video modes start the back camera's "Video-FullSensor-FES-30" format
 * (1920x1080), whose outputs cameracaptured could not make ("output pixel format () doesn't match the
 * pixelBufferPool's pixel format (420f)"): it aborted on every relaunch and SpringBoard stopped answering (k205,
 * k208). -[CAMCaptureCapabilities isSupportedMode:withDevice:] says no to every mode but 0 (CAMCaptureModeStill),
 * so the mode dial shows Photo alone and a remembered Video mode falls back to it.
 */
static IMP supported_mode_original;

static BOOL_t
photo_only(id self, SEL sel, long mode, long device)
{
	if (mode != 0) {
		static unsigned told;
		if (told++ < 8) {
			say("nodepth: %s[%d]: Camera mode %ld refused (Photo only)\n", getprogname(), getpid(), mode);
		}
		return 0;
	}
	return ((BOOL_t (*)(id, SEL, long, long))supported_mode_original)(self, sel, mode, device);
}

static void
hook_camera_modes(void)
{
	Class cls;
	Method m;

	if (supported_mode_original != NULL || (cls = objc_lookUpClass("CAMCaptureCapabilities")) == NULL) {
		return;
	}
	m = class_getInstanceMethod(cls, sel_registerName("isSupportedMode:withDevice:"));
	if (m == NULL) {
		return;
	}
	supported_mode_original = method_setImplementation(m, (IMP)photo_only);
	say("nodepth: %s[%d]: -[CAMCaptureCapabilities isSupportedMode:withDevice:]: Photo only\n", getprogname(), getpid());
}

static bool
capture_image(const char *path)
{
	return path != NULL && (strstr(path, "/CMCapture.framework/") != NULL || strstr(path, "/AVFCapture.framework/") != NULL ||
	       strstr(path, "/AVFoundation.framework/") != NULL);
}

static void
image_added(const struct mach_header *mh, intptr_t slide)
{
	Dl_info info;
	unsigned count = 0;
	const char **names;

	(void)slide;
	if (dladdr(mh, &info) != 0 && info.dli_fname != NULL && strstr(info.dli_fname, "/Camera") != NULL) {
		pthread_mutex_lock(&lock);
		hook_camera_modes();
		pthread_mutex_unlock(&lock);
	}
	if (dladdr(mh, &info) == 0 || !capture_image(info.dli_fname)) {
		return;
	}
	pthread_mutex_lock(&lock);
	names = objc_copyClassNamesForImage(info.dli_fname, &count);
	for (unsigned i = 0; names != NULL && i < count; i++) {
		/* (only the classes whose names have "Format", "Output" or "Configuration" in them: the rest are left unrealized) */
		if (strstr(names[i], "Format") != NULL || strstr(names[i], "Output") != NULL ||
		    strstr(names[i], "Configuration") != NULL) {
			Class cls = objc_lookUpClass(names[i]);

			if (cls != NULL) {
				hook_class(cls);
			}
		}
	}
	free(names);
	pthread_mutex_unlock(&lock);
}

__attribute__((constructor)) static void
nodepth_init(void)
{
	_dyld_register_func_for_add_image(image_added);
}
