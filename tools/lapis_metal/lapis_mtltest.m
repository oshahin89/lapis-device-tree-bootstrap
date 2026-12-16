/*
 * G3's last check on the phone: hakios's Metal plug-in (HakiosMetalCA.m, the CoreAnimation one) built over the Mali
 * core (lapis_hakios_metal.c + liblapis_gallium), driven through Metal.framework's own objects -- the way hakios's
 * metal_plugin_test drives it: the bundle loaded, its device made as Metal makes it (-initWithAcceleratorPort:), then
 * only Metal's API. No metal= boot-arg: nothing else on the phone is shown the device, iOS's drawing is untouched.
 *
 *   buffers   newBufferWithLength:, a blit fill and a blit copy, read back
 *   library   an in-memory .metallib (hakios's layout: MTLB header, function list, modules) of fill_id (kernel),
 *             tri_flat_vs and tri_flat_fs, opened by newLibraryWithData:, its three functions and their types
 *   compute   fill_id's pipeline, dispatched over 64 x 16 threads with c from -setBytes:: out[gid] = gid*0x9E3779B1 + c
 *   render    a 64x64 RGBA8 render target cleared red by the pass, tri_flat's first triangle drawn, getBytes: inside
 *             and outside
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <objc/message.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "fill_id_bc.h"
#include "tri_flat_vs_bc.h"
#include "tri_flat_fs_bc.h"

extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern unsigned int IOServiceGetMatchingService(unsigned int mainPort, CFDictionaryRef matching);

static int failures;

#define SAY(...) do { printf("mtltest: " __VA_ARGS__); printf("\n"); fflush(stdout); } while (0)
#define CHECK(cond, ...) do { if (!(cond)) { failures++; SAY("FAIL " __VA_ARGS__); } } while (0)

static double
now_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

/* --- a .metallib in memory, as hakios's tests/metallib_test.cpp lays one out --- */
static void put16(uint8_t *p, uint16_t x) { p[0] = (uint8_t)x; p[1] = (uint8_t)(x >> 8); }
static void put32(uint8_t *p, uint32_t x) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(x >> 8 * i); }
static void put64(uint8_t *p, uint64_t x) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(x >> 8 * i); }

static size_t
tag(uint8_t *e, const char *t, const void *value, uint16_t n)
{
	memcpy(e, t, 4);
	put16(e + 4, n);
	memcpy(e + 6, value, n);
	return 6 + n;
}

static size_t
entry(uint8_t *e, const char *name, uint8_t type, uint64_t md_offset, uint64_t offset, uint64_t size)
{
	size_t at = 4;
	at += tag(e + at, "NAME", name, (uint16_t)(strlen(name) + 1));
	at += tag(e + at, "TYPE", &type, 1);
	uint8_t vers[8];
	put16(vers, 2); put16(vers + 2, 8); put16(vers + 4, 4); put16(vers + 6, 0);
	at += tag(e + at, "VERS", vers, 8);
	/* OFFT: the function's public metadata, private metadata and module, each from its own section's start */
	uint8_t offt[24] = { 0 };
	put64(offt, md_offset);
	put64(offt + 8, md_offset);
	put64(offt + 16, offset);
	at += tag(e + at, "OFFT", offt, 24);
	uint8_t mdsz[8];
	put64(mdsz, size);
	at += tag(e + at, "MDSZ", mdsz, 8);
	memcpy(e + at, "ENDT", 4);
	at += 4;
	put32(e, (uint32_t)at);
	return at;
}

static NSData *
make_library(void)
{
	struct { const char *name; uint8_t type; const unsigned char *bc; size_t size; } f[3] = {
		{ "fill_id", 2, fill_id_bc, sizeof(fill_id_bc) },
		{ "tri_flat_vs", 0, tri_flat_vs_bc, sizeof(tri_flat_vs_bc) },
		{ "tri_flat_fs", 1, tri_flat_fs_bc, sizeof(tri_flat_fs_bc) },
	};
	/*
	 * Metal reads a function's public and private metadata itself (functionConstantsDictionary: hm8 aborted in
	 * MTLLibraryDataWithArchive::readFunctionPublicOrPrivateMetadata, "unexpected end of file", with none there):
	 * each function gets an entry of no tags in both sections -- its 4-byte length (8) and ENDT.
	 */
	static uint8_t list[1024];
	size_t lsize = 4, msize = 0, mdsize = 3 * 8;
	put32(list, 3);
	for (int i = 0; i < 3; i++) {
		lsize += entry(list + lsize, f[i].name, f[i].type, (uint64_t)i * 8, msize, f[i].size);
		msize += f[i].size;
	}
	size_t total = 0x58 + lsize + 2 * mdsize + msize;
	uint8_t *b = calloc(1, total);
	memcpy(b, "MTLB", 4);
	put16(b + 4, 32769);
	put16(b + 6, 2);
	memcpy(b + 0x58, list, lsize);
	size_t pub = 0x58 + lsize, priv = pub + mdsize, at = priv + mdsize;
	for (int i = 0; i < 3; i++) {
		put32(b + pub + i * 8, 8);
		memcpy(b + pub + i * 8 + 4, "ENDT", 4);
		put32(b + priv + i * 8, 8);
		memcpy(b + priv + i * 8 + 4, "ENDT", 4);
	}
	size_t modules = at;
	for (int i = 0; i < 3; i++) {
		memcpy(b + at, f[i].bc, f[i].size);
		at += f[i].size;
	}
	put64(b + 0x10, total);
	put64(b + 0x18, 0x58);
	put64(b + 0x20, lsize - 4);
	put64(b + 0x28, pub);
	put64(b + 0x30, mdsize);
	put64(b + 0x38, priv);
	put64(b + 0x40, mdsize);
	put64(b + 0x48, modules);
	put64(b + 0x50, msize);
	return [NSData dataWithBytesNoCopy:b length:total freeWhenDone:YES];
}

int
main(int argc, char **argv)
{
	unsigned settle = argc > 1 ? (unsigned)atoi(argv[1]) : 75;
	SAY("waiting %u s for iOS to settle", settle);
	sleep(settle);
	@autoreleasepool {
		double t0 = now_us();
		void *h = dlopen("/hakios/lib/HakiosMetal.bundle/HakiosMetal", RTLD_NOW);
		Class cls = objc_getClass("HakiosMetalDevice");
		SAY("plug-in loaded %s in %.0f us, HakiosMetalDevice %s, a subclass of %s", h ? "yes" : dlerror(), now_us() - t0,
		    cls ? "registered" : "MISSING", cls ? class_getName(class_getSuperclass(cls)) : "-");
		if (!h || !cls) {
			SAY("done: 1 failure(s)");
			return 1;
		}
		unsigned port = IOServiceGetMatchingService(0, IOServiceMatching("IOAcceleratorES"));
		t0 = now_us();
		id<MTLDevice> device = ((id (*)(id, SEL, unsigned int))objc_msgSend)([cls alloc],
		    sel_registerName("initWithAcceleratorPort:"), port);
		SAY("device on IOAcceleratorES %#x in %.0f us: %s, MTLDevice %d", port, now_us() - t0,
		    device ? [[device name] UTF8String] : "nil", device ? [(id)device conformsToProtocol:@protocol(MTLDevice)] : 0);
		CHECK(device != nil, "device");
		if (!device) {
			SAY("done: %d failure(s)", failures);
			return 1;
		}
		id<MTLCommandQueue> queue = [device newCommandQueue];
		CHECK(queue != nil, "queue");

		/* buffers */
		{
			const NSUInteger n = 100000;
			id<MTLBuffer> a = [device newBufferWithLength:n options:MTLResourceStorageModeShared];
			id<MTLBuffer> b = [device newBufferWithLength:n options:MTLResourceStorageModeShared];
			uint8_t *pa = [a contents], *pb = [b contents];
			for (NSUInteger i = 0; i < n; i++)
				pa[i] = (uint8_t)(i * 13 + 7);
			memset(pb, 0, n);
			id<MTLCommandBuffer> cb = [queue commandBuffer];
			id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
			[blit copyFromBuffer:a sourceOffset:0 toBuffer:b destinationOffset:0 size:n - 1000];
			[blit fillBuffer:b range:NSMakeRange(n - 1000, 1000) value:0x77];
			[blit endEncoding];
			t0 = now_us();
			[cb commit];
			[cb waitUntilCompleted];
			unsigned bad = 0;
			for (NSUInteger i = 0; i < n; i++)
				bad += pb[i] != (i < n - 1000 ? pa[i] : 0x77);
			SAY("buffers: copy + fill, status %ld (%s) in %.0f us, %u of %lu bytes wrong", (long)[cb status],
			    [cb error] ? [[[cb error] localizedDescription] UTF8String] : "", now_us() - t0, bad, (unsigned long)n);
			CHECK([cb status] == MTLCommandBufferStatusCompleted && bad == 0, "buffers");
			[a release];
			[b release];
		}

		/* library */
		NSError *error = nil;
		NSData *bytes = make_library();
		dispatch_data_t data = dispatch_data_create([bytes bytes], [bytes length], NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
		id<MTLLibrary> library = [device newLibraryWithData:data error:&error];
		SAY("library: %lu bytes, %s%s; functions %s", (unsigned long)[bytes length], library ? "opened" : "FAILED: ",
		    library ? "" : [[error localizedDescription] UTF8String],
		    library ? [[[library functionNames] componentsJoinedByString:@" "] UTF8String] : "-");
		CHECK(library != nil, "library");
		id<MTLFunction> kfn = [library newFunctionWithName:@"fill_id"];
		id<MTLFunction> vfn = [library newFunctionWithName:@"tri_flat_vs"];
		id<MTLFunction> ffn = [library newFunctionWithName:@"tri_flat_fs"];
		SAY("library: function types %ld %ld %ld (want kernel %ld, vertex %ld, fragment %ld)", (long)[kfn functionType],
		    (long)[vfn functionType], (long)[ffn functionType], (long)MTLFunctionTypeKernel, (long)MTLFunctionTypeVertex,
		    (long)MTLFunctionTypeFragment);
		CHECK(kfn && vfn && ffn && [kfn functionType] == MTLFunctionTypeKernel && [vfn functionType] == MTLFunctionTypeVertex &&
		    [ffn functionType] == MTLFunctionTypeFragment, "function types");

		/* compute */
		if (kfn) {
			t0 = now_us();
			error = nil;
			id<MTLComputePipelineState> ps = [device newComputePipelineStateWithFunction:kfn error:&error];
			SAY("compute: pipeline %s%s in %.0f us, %lu threads a group at most, width %lu", ps ? "made" : "FAILED: ",
			    ps ? "" : [[error localizedDescription] UTF8String], now_us() - t0,
			    ps ? (unsigned long)[ps maxTotalThreadsPerThreadgroup] : 0, ps ? (unsigned long)[ps threadExecutionWidth] : 0);
			CHECK(ps != nil, "compute pipeline");
			if (ps) {
				const unsigned n = 1024;
				const uint32_t c = 0x4321;
				id<MTLBuffer> out = [device newBufferWithLength:n * 4 options:MTLResourceStorageModeShared];
				memset([out contents], 0xcd, n * 4);
				id<MTLCommandBuffer> cb = [queue commandBuffer];
				id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
				[enc setComputePipelineState:ps];
				[enc setBuffer:out offset:0 atIndex:0];
				[enc setBytes:&c length:4 atIndex:1];
				[enc dispatchThreadgroups:MTLSizeMake(64, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)];
				[enc endEncoding];
				t0 = now_us();
				[cb commit];
				[cb waitUntilCompleted];
				const uint32_t *o = [out contents];
				unsigned bad = 0;
				for (unsigned i = 0; i < n; i++)
					bad += o[i] != i * 0x9E3779B1u + c;
				SAY("compute: status %ld (%s) in %.0f us: %u of %u words right; out[0..2] %08x %08x %08x", (long)[cb status],
				    [cb error] ? [[[cb error] localizedDescription] UTF8String] : "", now_us() - t0, n - bad, n, o[0], o[1],
				    o[2]);
				CHECK([cb status] == MTLCommandBufferStatusCompleted && bad == 0, "compute");
				[out release];
				[ps release];
			}
		}

		/* render */
		if (vfn && ffn) {
			MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
			    width:64 height:64 mipmapped:NO];
			td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
			id<MTLTexture> rt = [device newTextureWithDescriptor:td];
			MTLRenderPipelineDescriptor *rd = [[MTLRenderPipelineDescriptor alloc] init];
			rd.vertexFunction = vfn;
			rd.fragmentFunction = ffn;
			rd.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
			error = nil;
			t0 = now_us();
			id<MTLRenderPipelineState> rps = [device newRenderPipelineStateWithDescriptor:rd error:&error];
			SAY("render: texture %s, pipeline %s%s in %.0f us", rt ? "made" : "FAILED", rps ? "made" : "FAILED: ",
			    rps ? "" : [[error localizedDescription] UTF8String], now_us() - t0);
			CHECK(rt != nil && rps != nil, "render pipeline");
			if (rt && rps) {
				MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
				pass.colorAttachments[0].texture = rt;
				pass.colorAttachments[0].loadAction = MTLLoadActionClear;
				pass.colorAttachments[0].storeAction = MTLStoreActionStore;
				pass.colorAttachments[0].clearColor = MTLClearColorMake(1, 0, 0, 1);
				id<MTLCommandBuffer> cb = [queue commandBuffer];
				id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:pass];
				[enc setRenderPipelineState:rps];
				[enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
				[enc endEncoding];
				t0 = now_us();
				[cb commit];
				[cb waitUntilCompleted];
				static uint32_t px[64 * 64];
				[rt getBytes:px bytesPerRow:64 * 4 fromRegion:MTLRegionMake2D(0, 0, 64, 64) mipmapLevel:0];
				unsigned inside_ok = 0, outside_ok = 0, inside_n = 0, outside_n = 0;
				for (unsigned y = 0; y < 64; y++)
					for (unsigned x = 0; x < 64; x++) {
						float nx = (x + 0.5f) / 32 - 1, ny = 1 - (y + 0.5f) / 32;
						uint32_t v = px[y * 64 + x];
						if (nx + ny < -0.05f) {
							inside_n++;
							inside_ok += v == 0xff804020u;
						} else if (nx + ny > 0.05f) {
							outside_n++;
							outside_ok += v == 0xff0000ffu;
						}
					}
				SAY("render: status %ld (%s) in %.0f us: (2,61) %08x (want ff804020), (61,2) %08x (want ff0000ff); %u of %u "
				    "inside right, %u of %u outside red", (long)[cb status],
				    [cb error] ? [[[cb error] localizedDescription] UTF8String] : "", now_us() - t0, px[61 * 64 + 2],
				    px[2 * 64 + 61], inside_ok, inside_n, outside_ok, outside_n);
				CHECK([cb status] == MTLCommandBufferStatusCompleted && inside_ok == inside_n && outside_ok == outside_n,
				    "render");
			}
			[rps release];
			[rt release];
			[rd release];
		}
		[kfn release];
		[vfn release];
		[ffn release];
		[library release];
		[queue release];
		[device release];
	}
	SAY("done: %d failure(s)", failures);
	return failures ? 1 : 0;
}
