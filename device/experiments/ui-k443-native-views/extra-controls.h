static unsigned
filtered_full_range(id<MTLDevice> dev, id<MTLLibrary> library)
{
	id<MTLTexture> src = filtered_texture(dev,1,3,32);
	id<MTLTexture> dst = filtered_texture(dev,1,1,16);
	id<MTLRenderPipelineState> near = pipeline(dev,library,@"k442_blur_near",MTLPixelFormatRGBA16Float);
	id<MTLRenderPipelineState> linear = pipeline(dev,library,@"k442_blur_linear",MTLPixelFormatRGBA16Float);
	id<MTLCommandQueue> q = [[dev newCommandQueue] autorelease];
	if (!src || !dst || !near || !linear || !q) return 0;
	const uint16_t values[] = {0x3000,0x3400,0x3800,0x3600};
	for (unsigned i = 0; i < 3; ++i) filtered_fill(src,i,0,32>>i,values[i]);
	unsigned mask = 0;
	for (unsigned i = 0; i < 4; ++i) {
		filtered_fill(dst,0,0,16,0x3a00);
		id<MTLCommandBuffer> cb = [q commandBuffer];
		const float lod = i == 3 ? 1.5f : (float)i;
		if (filtered_draw(cb,i==3 ? linear : near,dst,0,src,lod,false,false) &&
		    completed(cb,"K443 full-range sample") &&
		    filtered_pixels(dst,0,16,values[i],values[i],false,false,"full-range"))
			mask |= 1u<<i;
	}
	printf("K443 FULL RANGE mask=%x\n",mask);
	return mask;
}

static bool
view_contract(id<MTLDevice> dev, id<MTLLibrary> lib)
{
	id<MTLTexture> parent = filtered_texture(dev,1,3,32);
	id<MTLTexture> src = filtered_texture(dev,1,1,16);
	if (!parent || !src) return false;
	id<MTLTexture> bad_format = [parent newTextureViewWithPixelFormat:MTLPixelFormatBGRA8Unorm
	    textureType:MTLTextureType2D levels:NSMakeRange(1,1) slices:NSMakeRange(0,1)];
	id<MTLTexture> bad_range = [parent newTextureViewWithPixelFormat:MTLPixelFormatRGBA16Float
	    textureType:MTLTextureType2D levels:NSMakeRange(2,2) slices:NSMakeRange(0,1)];
	const bool rejected = !bad_format && !bad_range;
	[bad_format release];
	[bad_range release];
	if (!rejected) return false;
	filtered_fill(parent,0,0,32,0x3000);
	filtered_fill(parent,1,0,16,0x3400);
	filtered_fill(parent,2,0,8,0x3800);
	filtered_fill(src,0,0,16,0x3400);
	id<MTLTexture> view = filtered_view(parent,1,2,0);
	id<MTLTexture> nested = view ? filtered_view(view,1,1,0) : nil;
	if (!view || !nested || nested.width != 8 || nested.mipmapLevelCount != 1) return false;
	if (!filtered_pixels(nested,0,8,0x3800,0x3800,false,false,"nested-relative-read")) return false;
	filtered_fill(nested,0,0,8,0x3600);
	if (!filtered_pixels(parent,2,8,0x3600,0x3600,false,false,"parent-absolute-write")) return false;
	id<MTLCommandQueue> q = [[dev newCommandQueue] autorelease];
	id<MTLRenderPipelineState> shader = pipeline(dev,lib,@"k442_blur_near",MTLPixelFormatRGBA16Float);
	id<MTLCommandBuffer> cb = [q commandBuffer];
	if (!filtered_draw(cb,shader,nested,0,src,0,true,false) || !completed(cb,"K443 nested attachment"))
		return false;
	const bool dest = filtered_pixels(parent,2,8,0x3400,0x3600,true,false,"nested-absolute-attachment");
	const bool other = filtered_pixels(parent,1,16,0x3400,0x3400,false,false,"nested-other-mip");
	const bool base = filtered_pixels(parent,0,32,0x3000,0x3000,false,false,"nested-base-preserved");

	id<MTLTexture> survivor = nil;
	@autoreleasepool {
		id<MTLTexture> owner = filtered_texture(dev,1,2,32);
		if (owner) {
			filtered_fill(owner,1,0,16,0x3800);
			survivor = [filtered_view(owner,1,1,0) retain];
		}
	}
	const bool retained = survivor && filtered_pixels(survivor,0,16,0x3800,0x3800,false,false,"retained-view");
	[survivor release];
	printf("K443 VIEW CONTRACT attachment=%u other=%u base=%u retained=%u\n",dest,other,base,retained);
	return dest && other && base && retained;
}
