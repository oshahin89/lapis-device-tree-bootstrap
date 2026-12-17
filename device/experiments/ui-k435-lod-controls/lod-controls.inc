/* Solid, exactly representable and distinct half values in each mip.
 * Spatial filtering cannot mask an incorrect level. Halfway between
 * 0.25 and 0.5 is exactly 0.375 (0x3600). */
static bool
lod_check(id<MTLTexture> texture, unsigned level, unsigned width, uint16_t expected, const char *name)
{
	uint16_t pixels[side * side * 4];
	memset(pixels, 0xa5, sizeof(pixels));
	[texture getBytes:pixels bytesPerRow:width * 8 fromRegion:MTLRegionMake2D(0,0,width,width) mipmapLevel:level];
	for (unsigned i=0; i<width*width*4; ++i) {
		if (pixels[i] != expected) {
			printf("LOD %s FAIL level=%u i=%u actual=%#x expected=%#x\n",name,level,i,pixels[i],expected);
			return false;
		}
	}
	printf("LOD %s PASS level=%u first=%#x\n",name,level,pixels[0]);
	return true;
}

static bool
lod_controls(id<MTLDevice> dev,id<MTLLibrary> lib)
{
	MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
	    width:side height:side mipmapped:NO];
	d.mipmapLevelCount=3;
	d.usage=MTLTextureUsageShaderRead;
	id<MTLTexture> src=[[dev newTextureWithDescriptor:d] autorelease];
	d.width=d.height=16; d.mipmapLevelCount=1; d.usage=MTLTextureUsageRenderTarget;
	id<MTLTexture> dst=[[dev newTextureWithDescriptor:d] autorelease];
	id<MTLCommandQueue> q=[[dev newCommandQueue] autorelease];
	const uint16_t known[]={0x3000,0x3400,0x3800};
	if (!src || !dst || !q) return false;
	for(unsigned level=0; level<3; ++level) {
		uint16_t input[side*side*4];
		unsigned w=side>>level;
		for(unsigned i=0;i<w*w*4;++i) input[i]=known[level];
		[src replaceRegion:MTLRegionMake2D(0,0,w,w) mipmapLevel:level withBytes:input bytesPerRow:w*8];
		if(!lod_check(src,level,w,known[level],"cpu-upload")) return false;
	}
	const struct { NSString *shader; unsigned slot; bool integer,dynamic,permissive; float lod; uint16_t expected; } tests[]={
		{@"lod_fetch0",0,true,true,false,0,0x3000}, {@"lod_fetch0",0,true,true,false,1,0x3400},
		{@"lod_fetch0",0,true,true,false,2,0x3800}, {@"lod_fetch1",1,true,true,false,1,0x3400},
		{@"lod_fetch1",1,true,true,false,2,0x3800}, {@"lod_fetch0",0,true,true,true,1,0x3400},
		{@"lod_fetch0",0,true,true,true,2,0x3800}, {@"lod_filtered_const",0,false,false,false,1,0x3400},
		{@"lod_filtered_nearest",0,false,true,false,0,0x3000}, {@"lod_filtered_nearest",0,false,true,false,1,0x3400},
		{@"lod_filtered_nearest",0,false,true,false,2,0x3800}, {@"lod_filtered_linear",0,false,true,false,1.5f,0x3600},
	};
	MTLSamplerDescriptor *sd=[[[MTLSamplerDescriptor alloc] init] autorelease];
	sd.mipFilter=MTLSamplerMipFilterNearest; sd.lodMinClamp=0; sd.lodMaxClamp=2;
	sd.normalizedCoordinates=YES;
	id<MTLSamplerState> wide=[[dev newSamplerStateWithDescriptor:sd] autorelease];
	bool ok=true;
	for(unsigned i=0;i<sizeof(tests)/sizeof(tests[0]);++i) @autoreleasepool {
		const char *name=tests[i].shader.UTF8String;
		printf("LOD CASE %s slot=%u lod=%.2f permissive=%u expected=%#x\n",name,tests[i].slot,
		    tests[i].lod,tests[i].permissive,tests[i].expected);
		id<MTLRenderPipelineState> ps=pipeline(dev,lib,tests[i].shader,MTLPixelFormatRGBA16Float);
		id<MTLCommandBuffer> cb=[q commandBuffer];
		MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
		pass.colorAttachments[0].texture=dst;
		pass.colorAttachments[0].loadAction=MTLLoadActionClear;
		pass.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,0);
		pass.colorAttachments[0].storeAction=MTLStoreActionStore;
		id<MTLRenderCommandEncoder> e=cb?[cb renderCommandEncoderWithDescriptor:pass]:nil;
		if(!ps || !e || (tests[i].permissive && !wide)) {
			if(e) [e endEncoding];
			puts("LOD CASE FAIL setup");
			ok=false; continue;
		}
		[e setRenderPipelineState:ps];
		[e setFragmentTexture:src atIndex:tests[i].slot];
		if(tests[i].permissive) [e setFragmentSamplerState:wide atIndex:tests[i].slot];
		if(tests[i].dynamic) {
			uint32_t ui=(uint32_t)tests[i].lod;
			[e setFragmentBytes:tests[i].integer?(const void *)&ui:(const void *)&tests[i].lod length:4 atIndex:0];
		}
		[e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
		[e endEncoding];
		ok = (completed(cb,"LOD control") && lod_check(dst,0,16,tests[i].expected,name)) && ok;
	}
	return ok;
}
