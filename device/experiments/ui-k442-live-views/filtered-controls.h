/* Calibrated synthetic filtered paths. No readback in the live compositor. */
static id<MTLTexture>
filtered_texture(id<MTLDevice> dev, unsigned layers, unsigned levels, unsigned width)
{
	MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:
	    MTLPixelFormatRGBA16Float width:width height:width mipmapped:NO];
	d.mipmapLevelCount = levels;
	d.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget | MTLTextureUsagePixelFormatView;
	if (layers > 1) {
		d.textureType = MTLTextureType2DArray;
		d.arrayLength = layers;
	}
	return [[dev newTextureWithDescriptor:d] autorelease];
}

static void
filtered_fill(id<MTLTexture> t, unsigned mip, unsigned slice, unsigned width, uint16_t value)
{
	uint16_t words[32 * 32 * 4];
	for (unsigned i = 0; i < width * width * 4; ++i) words[i] = value;
	[t replaceRegion:MTLRegionMake2D(0,0,width,width) mipmapLevel:mip slice:slice
	    withBytes:words bytesPerRow:width*8 bytesPerImage:width*width*8];
}

static bool
filtered_pixels(id<MTLTexture> t, unsigned mip, unsigned width, uint16_t inner,
    uint16_t outer, bool partial, bool discard, const char *label)
{
	uint16_t words[32*32*4];
	memset(words, 0xa5, sizeof(words));
	[t getBytes:words bytesPerRow:width*8 fromRegion:MTLRegionMake2D(0,0,width,width) mipmapLevel:mip];
	unsigned tested = 0, bad = 0;
	for (unsigned y = 0; y < width; ++y)
		for (unsigned x = 0; x < width; ++x) {
			bool inside = !partial || (x >= 2 && x < 6 && y >= 2 && y < 6);
			if (!inside && discard) continue;
			uint16_t expected = inside ? inner : outer;
			for (unsigned c = 0; c < 4; ++c) {
				++tested;
				bad += words[(y*width+x)*4+c] != expected;
			}
		}
	printf("K442 PIX %s mip=%u center=%04x corner=%04x expected=%04x/%04x tested=%u bad=%u\n",
	    label, mip, words[(width/2*width+width/2)*4], words[0], inner, outer, tested, bad);
	return tested && !bad;
}

static id<MTLTexture>
filtered_view(id<MTLTexture> t, unsigned mip, unsigned count, unsigned slice)
{
	return [[t newTextureViewWithPixelFormat:MTLPixelFormatRGBA16Float textureType:MTLTextureType2D
	    levels:NSMakeRange(mip,count) slices:NSMakeRange(slice,1)] autorelease];
}

static bool
filtered_draw(id<MTLCommandBuffer> cb, id<MTLRenderPipelineState> ps, id<MTLTexture> target,
    unsigned level, id<MTLTexture> src, float lod, bool partial, bool discard)
{
	if (!cb || !ps || !target || !src) return false;
	MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor renderPassDescriptor];
	p.colorAttachments[0].texture = target;
	p.colorAttachments[0].level = level;
	p.colorAttachments[0].loadAction = discard ? MTLLoadActionDontCare : MTLLoadActionLoad;
	p.colorAttachments[0].storeAction = MTLStoreActionStore;
	id<MTLRenderCommandEncoder> e = [cb renderCommandEncoderWithDescriptor:p];
	if (!e) return false;
	[e setRenderPipelineState:ps];
	[e setFragmentTexture:src atIndex:3];
	[e setFragmentBytes:&lod length:sizeof(lod) atIndex:1];
	if (partial) [e setScissorRect:(MTLScissorRect){2,2,4,4}];
	[e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
	[e endEncoding];
	return true;
}

static unsigned
filtered_rebase(id<MTLDevice> dev, id<MTLLibrary> library)
{
	unsigned mask = 0;
	id<MTLRenderPipelineState> nearest = pipeline(dev, library, @"k442_blur_near", MTLPixelFormatRGBA16Float);
	id<MTLRenderPipelineState> linear = pipeline(dev, library, @"k442_blur_linear", MTLPixelFormatRGBA16Float);
	id<MTLCommandQueue> q = [[dev newCommandQueue] autorelease];
	const uint16_t levels[] = {0x3000,0x3400,0x3800};
	for (unsigned layer = 0; layer < 2; ++layer) @autoreleasepool {
		id<MTLTexture> t = filtered_texture(dev, layer+1,3,32);
		id<MTLTexture> dst = filtered_texture(dev,1,1,16);
		if (!t || !dst || !q) continue;
		for (unsigned slice = 0; slice <= layer; ++slice)
			for (unsigned mip = 0; mip < 3; ++mip)
				filtered_fill(t,mip,slice,32>>mip,slice == layer ? levels[mip] : 0x3a00);
		id<MTLTexture> v = filtered_view(t,1,2,layer);
		if (!v || v.width != 16 || v.mipmapLevelCount != 2) {
			printf("K442 REBASE unavailable layer=%u\n",layer);
			continue;
		}
		for (unsigned test = 0; test < 3; ++test) {
			const float lod = test == 2 ? 0.5f : (float)test;
			const uint16_t expected = test == 2 ? 0x3600 : levels[test+1];
			filtered_fill(dst,0,0,16,0x3000);
			id<MTLCommandBuffer> cb = [q commandBuffer];
			if (filtered_draw(cb,test==2 ? linear : nearest,dst,0,v,lod,false,false) &&
			    completed(cb,"K442 rebased filtered sample") &&
			    filtered_pixels(dst,0,16,expected,expected,false,false,"rebase"))
				mask |= 1u << (layer*3+test);
		}
	}
	printf("K439R 29 rebase layer0/layer1 lod0/1/fraction mask=%02x\n",mask);
	return mask;
}

static bool
filtered_chain_case(id<MTLDevice> dev, id<MTLLibrary> lib, bool alias, bool split, bool discard)
{
	id<MTLTexture> a = filtered_texture(dev,1,3,32);
	id<MTLTexture> b = alias ? a : filtered_texture(dev,1,3,32);
	id<MTLRenderPipelineState> shader = pipeline(dev,lib,@"k442_blur_near",MTLPixelFormatRGBA16Float);
	id<MTLCommandQueue> q = [[dev newCommandQueue] autorelease];
	if (!a || !b || !shader || !q) return false;
	filtered_fill(a,0,0,32,0x3400);
	filtered_fill(a,1,0,16,0x3000);
	filtered_fill(b,2,0,8,0x3800);
	id<MTLTexture> v0 = filtered_view(a,0,1,0);
	id<MTLTexture> v1 = filtered_view(a,1,1,0);
	if (!v0 || !v1) return false;
	printf("K442 CHAIN alias=%u split=%u discard=%u\n", alias,split,discard);
	id<MTLCommandBuffer> cb = [q commandBuffer];
	if (!filtered_draw(cb,shader,a,1,v0,0,false,false)) return false;
	if (split) {
		if (!completed(cb,"K442 producer")) return false;
		cb = [q commandBuffer];
	}
	if (!filtered_draw(cb,shader,b,2,v1,0,true,discard) || !completed(cb,"K442 consumer"))
		return false;
	const bool source = filtered_pixels(a,1,16,0x3400,0x3400,false,false,"produced-mip");
	const bool dest = filtered_pixels(b,2,8,0x3400,0x3800,true,discard,"partial-mip");
	const bool preserved = filtered_pixels(a,0,32,0x3400,0x3400,false,false,"source-preserved");
	return source && dest && preserved;
}

static unsigned
filtered_chain(id<MTLDevice> d, id<MTLLibrary> lib)
{
	unsigned mask = 0;
	for (unsigned i = 0; i < 8; ++i) @autoreleasepool {
		if (filtered_chain_case(d,lib,!!(i&4),!!(i&2),!!(i&1))) mask |= 1u << i;
	}
	printf("K439R 30 filtered chain alias/split/discard bits mask=%02x\n",mask);
	return mask;
}
