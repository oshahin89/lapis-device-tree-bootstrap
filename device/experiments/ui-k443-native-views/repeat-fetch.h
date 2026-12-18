static unsigned
mip_fetch_sequence(id<MTLDevice> device, id<MTLLibrary> library, bool reverse)
{
	MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:
	    MTLPixelFormatRGBA16Float width:side height:side mipmapped:NO];
	d.mipmapLevelCount = 3;
	d.usage = MTLTextureUsageShaderRead;
	id<MTLTexture> input = [[device newTextureWithDescriptor:d] autorelease];
	d.width = d.height = side/4;
	d.mipmapLevelCount = 1;
	d.usage = MTLTextureUsageRenderTarget;
	id<MTLTexture> output = [[device newTextureWithDescriptor:d] autorelease];
	id<MTLCommandQueue> q = [[device newCommandQueue] autorelease];
	if (!input || !output || !q) return 0;
	for (unsigned i=0; i<3; ++i) {
		mip_upload(input,i,side>>i,i+1);
		if (!mip_pixels(input,i,side>>i,"sequence-upload",i+1,0)) return 0;
	}
	const unsigned normal[] = {0,0,1,2,0};
	const unsigned alternate[] = {2,0,0,1,0};
	const unsigned *order = reverse ? alternate : normal;
	unsigned mask = 0;
	id<MTLRenderPipelineState> shaders[3] = {nil,nil,nil};
	for (unsigned i=0; i<5; ++i) {
		const unsigned level = order[i];
		if (!shaders[level]) {
			NSString *name = [NSString stringWithFormat:@"mip_read%u",level];
			shaders[level] = pipeline(device,library,name,MTLPixelFormatRGBA16Float);
		}
		id<MTLRenderPipelineState> shader = shaders[level];
		id<MTLCommandBuffer> cb = [q commandBuffer];
		printf("K443 SEQUENCE reverse=%u step=%u lod=%u\n",reverse,i,level);
		if (shader && mip_draw(cb,output,0,input,shader,nil) && completed(cb,"sequence fetch") &&
		    mip_pixels(output,0,side/4,"sequence-fetch",level+1,1))
			mask |= 1u << i;
	}
	printf("K443 SEQUENCE result reverse=%u mask=%02x\n",reverse,mask);
	if (reverse) printf("K439R 24 reverse fetch sequence mask=%02x\n",mask);
	return mask;
}
