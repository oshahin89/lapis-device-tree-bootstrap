/* Separate test image only. Exercise the existing framebuffer queue with
 * identical CPU-produced and GPU-produced BGRA8 quadrant patterns. */
static bool
pattern_cpu(IOSurfaceRef surface, unsigned quadrant)
{
	if (IOSurfaceLock(surface, 0, NULL) != kIOReturnSuccess)
		return false;
	uint8_t *base = IOSurfaceGetBaseAddress(surface);
	const size_t pitch = IOSurfaceGetBytesPerRow(surface);
	const bool valid = base && pitch >= side * 4 &&
	    IOSurfaceGetAllocSize(surface) >= (side - 1) * pitch + side * 4;
	for (unsigned y = 0; valid && y < side; ++y) {
		uint32_t *row = (uint32_t *)(base + y * pitch);
		for (unsigned x = 0; x < side; ++x) {
			const bool lit = ((x >= 32) == !!(quadrant & 2)) &&
			    ((y >= 32) == !!(quadrant & 1));
			row[x] = lit ? 0xff204080 : 0xff000000;
		}
	}
	return IOSurfaceUnlock(surface, 0, NULL) == kIOReturnSuccess && valid;
}

static bool
pattern_gpu(id<MTLDevice> device, id<MTLLibrary> library, IOSurfaceRef surface,
    unsigned quadrant)
{
	MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:
	    MTLPixelFormatBGRA8Unorm width:side height:side mipmapped:NO];
	desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	desc.storageMode = MTLStorageModePrivate;
	id<MTLTexture> input = [[device newTextureWithDescriptor:desc] autorelease];
	desc.storageMode = MTLStorageModeShared;
	id<MTLTexture> output = [[device newTextureWithDescriptor:desc iosurface:surface plane:0] autorelease];
	id<MTLCommandQueue> queue = [[device newCommandQueue] autorelease];
	id<MTLRenderPipelineState> p = pipeline(device, library, @"tri_flat_fs", MTLPixelFormatBGRA8Unorm);
	if (!input || !output || !queue || !p || ![output iosurface] ||
	    IOSurfaceGetID([output iosurface]) != IOSurfaceGetID(surface))
		return false;
	id<MTLCommandBuffer> cb = [queue commandBuffer];
	if (!draw(cb, input, nil, p, MTLStoreActionStore, quadrant) || !completed(cb, "pattern producer"))
		return false;
	cb = [queue commandBuffer];
	id<MTLBlitCommandEncoder> copy = [cb blitCommandEncoder];
	if (!copy)
		return false;
	[copy copyFromTexture:input sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
	    sourceSize:MTLSizeMake(side, side, 1) toTexture:output destinationSlice:0
	    destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
	[copy endEncoding];
	return completed(cb, "pattern IOSurface blit");
}

static bool
pattern_present(io_connect_t connection, IOSurfaceRef surface, unsigned phase)
{
	/* Native MiniIOMobileFramebuffer v16.5-compatible request. No
	 * brightness fields. Zero rectangles select full source/display. */
	enum { swap_begin = 4, swap_end = 5, request_size = 0x46c, swap_id = 0x50,
	    layer0_surface = 0x54, layers_set = 0x104 };
	const uint32_t sid = IOSurfaceGetID(surface), set = 1;
	uint8_t request[request_size] = {0};
	memcpy(request + layer0_surface, &sid, sizeof(sid));
	memcpy(request + layers_set, &set, sizeof(set));
	uint32_t first = 0, last = 0;
	for (unsigned i = 0; i < 18; ++i) {
		uint64_t scalar = 0;
		uint32_t count = 1;
		kern_return_t status = IOConnectCallScalarMethod(connection, swap_begin,
		    NULL, 0, &scalar, &count);
		if (status != KERN_SUCCESS || count != 1 || !scalar || scalar > UINT32_MAX) {
			printf("K440P phase=%u swap-begin status=%#x\n", phase, status);
			return false;
		}
		last = (uint32_t)scalar;
		if (!first) first = last;
		memcpy(request + swap_id, &last, sizeof(last));
		status = IOConnectCallStructMethod(connection, swap_end, request, sizeof(request), NULL, NULL);
		if (status != KERN_SUCCESS) {
			printf("K440P phase=%u swap-end status=%#x\n", phase, status);
			return false;
		}
		usleep(166667);
	}
	printf("K439R %02u pattern %s quadrant=%u sid=%u swap-range=%u-%u source=verified\n",
	    phase, phase < 2 ? "cpu" : "gpu", (phase & 1) ? 3 : 0, sid, first, last);
	return true;
}

static bool
run_presentation_control(id<MTLDevice> device, id<MTLLibrary> library)
{
	io_service_t framebuffer = IOServiceGetMatchingService(kIOMainPortDefault,
	    IOServiceMatching("IOMobileFramebuffer"));
	if (!framebuffer) {
		puts("K440P no native framebuffer service");
		return false;
	}
	io_connect_t connection = IO_OBJECT_NULL;
	kern_return_t status = IOServiceOpen(framebuffer, mach_task_self(), 0, &connection);
	IOObjectRelease(framebuffer);
	if (status != KERN_SUCCESS) {
		printf("K440P framebuffer open status=%#x\n", status);
		return false;
	}
	IOSurfaceRef surfaces[4] = {0};
	bool ok = true;
	for (unsigned i = 0; ok && i < 4; ++i) {
		const unsigned quadrant = (i & 1) ? 3 : 0;
		surfaces[i] = surface_create(false);
		ok = surfaces[i] && (i < 2 ? pattern_cpu(surfaces[i], quadrant) :
		    pattern_gpu(device, library, surfaces[i], quadrant));
		if (ok)
			ok = check_surface(surfaces[i], false, quadrant, "pattern-before-swap", true, NULL);
	}
	for (unsigned i = 0; ok && i < 4; ++i)
		ok = pattern_present(connection, surfaces[i], i);
	IOServiceClose(connection);
	for (unsigned i = 0; i < 4; ++i)
		if (surfaces[i]) CFRelease(surfaces[i]);
	return ok;
}
