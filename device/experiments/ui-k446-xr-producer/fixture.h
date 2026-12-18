/* All expected values are independent of the renderer and use exact half words. */
enum { xr_w=1242, xr_h=2688, dst_w=640, dst_h=320, xr_pitch=9984 };
static unsigned
k446_band(unsigned x,unsigned y,unsigned w,unsigned h,unsigned lane)
{
    if (lane==3) return 3;
    return (lane+(x>=w/2)+2*(y>=h/2))%3;
}
static bool
k446_fixture(id<MTLDevice> dev,id<MTLLibrary> lib,unsigned variant)
{
    const bool half=variant==1, single=variant==2, load=variant==3,
               keep=variant==4, split=variant==5, private_xr=variant==6, buffered=variant>=7, constant=variant==8;
    const uint16_t unorm[]={0x4000,0x8000,0xc000,0xffff};
    const uint16_t halves[]={0x3400,0x3800,0x3a00,0x3c00};
    MTLTextureDescriptor *sd=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:
        half?MTLPixelFormatRGBA16Float:MTLPixelFormatBGRA10_XR width:xr_w height:xr_h mipmapped:NO];
    sd.storageMode=MTLStorageModeShared;
    sd.usage=MTLTextureUsageShaderRead|MTLTextureUsageRenderTarget;
    IOSurfaceRef surface=NULL;
    if (!half && !private_xr)
        surface=IOSurfaceCreate((CFDictionaryRef)@{
            (NSString*)kIOSurfaceWidth:@(xr_w),(NSString*)kIOSurfaceHeight:@(xr_h),
            (NSString*)kIOSurfaceBytesPerElement:@8,(NSString*)kIOSurfaceBytesPerRow:@(xr_pitch),
            (NSString*)kIOSurfacePixelFormat:@(0x26773461u)});
    id<MTLTexture> src=surface?[[dev newTextureWithDescriptor:sd iosurface:surface plane:0] autorelease]:
        [[dev newTextureWithDescriptor:sd] autorelease];
    if (!half && !private_xr && (!surface || !src || ![src iosurface] ||
        IOSurfaceGetID([src iosurface])!=IOSurfaceGetID(surface) || IOSurfaceGetBytesPerRow(surface)!=xr_pitch)) {
        if(surface) CFRelease(surface); return false;
    }
    if (surface) CFRelease(surface);
    if (!src) return false;
    uint16_t *data=calloc(xr_h,xr_pitch);
    if (!data) return false;
    for(unsigned y=0;y<xr_h;++y) for(unsigned x=0;x<xr_w;++x)
        for(unsigned k=0;k<4;++k)
            data[y*(xr_pitch/2)+x*4+k]=(half?halves:unorm)[k446_band(x,y,xr_w,xr_h,k)];
    [src replaceRegion:MTLRegionMake2D(0,0,xr_w,xr_h) mipmapLevel:0 withBytes:data bytesPerRow:xr_pitch];
    free(data);
    // Verify four interior source points through the public texture route.
    unsigned source_bad=0;
    for(unsigned y=0;y<2;++y) for(unsigned x=0;x<2;++x) {
        uint16_t p[4]={0xa5a5,0xa5a5,0xa5a5,0xa5a5};
        unsigned xx=xr_w/4+x*xr_w/2, yy=xr_h/4+y*xr_h/2;
        [src getBytes:p bytesPerRow:8 fromRegion:MTLRegionMake2D(xx,yy,1,1) mipmapLevel:0];
        for(unsigned k=0;k<4;++k) source_bad+=p[k]!=(half?halves:unorm)[k446_band(xx,yy,xr_w,xr_h,k)];
    }
    if (source_bad) {
        printf("K439R %02u fixture=%u source_bad=%u setup=0\n",11+variant,variant,source_bad);
        return false;
    }
    MTLTextureDescriptor *td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
        width:dst_w height:dst_h mipmapped:NO];
    td.storageMode=MTLStorageModeShared;
    td.usage=MTLTextureUsageShaderRead|MTLTextureUsageRenderTarget;
    id<MTLTexture> dst=[[dev newTextureWithDescriptor:td] autorelease];
    id<MTLTexture> aux=single?nil:[[dev newTextureWithDescriptor:td] autorelease];
    id<MTLTexture> result=[[dev newTextureWithDescriptor:td] autorelease];
    id<MTLCommandQueue> q=[[dev newCommandQueue] autorelease];
    MTLSamplerDescriptor *s=[[[MTLSamplerDescriptor alloc] init] autorelease];
    s.minFilter=MTLSamplerMinMagFilterNearest; s.magFilter=MTLSamplerMinMagFilterNearest;
    s.mipFilter=MTLSamplerMipFilterNotMipmapped; s.normalizedCoordinates=YES;
    s.sAddressMode=MTLSamplerAddressModeClampToEdge; s.tAddressMode=MTLSamplerAddressModeClampToEdge;
    id<MTLSamplerState> samp=[[dev newSamplerStateWithDescriptor:s] autorelease];
    MTLRenderPipelineDescriptor *pd=[[[MTLRenderPipelineDescriptor alloc] init] autorelease];
    pd.vertexFunction=[[lib newFunctionWithName:buffered?@"k446_buffer_vs":@"tri_flat_vs"] autorelease];
    pd.fragmentFunction=[[lib newFunctionWithName:constant?@"k446_const_fs":@"k446_xr_sample"] autorelease];
    const float vertices[6][4]={{0,0,0,1},{640,0,0,1},{0,320,0,1},{640,0,0,1},{640,320,0,1},{0,320,0,1}};
    const float transform[8]={2.f/640,-2.f/320,1,1,-1,1,0,0};
    id<MTLBuffer> vb=nil,ub=nil;
    if (buffered) {
        MTLVertexDescriptor *vd=[MTLVertexDescriptor vertexDescriptor];
        vd.attributes[0].format=MTLVertexFormatFloat4;
        vd.attributes[0].offset=0;
        vd.attributes[0].bufferIndex=1;
        vd.layouts[1].stride=16;
        vd.layouts[1].stepFunction=MTLVertexStepFunctionPerVertex;
        pd.vertexDescriptor=vd;
        vb=[[dev newBufferWithBytes:vertices length:sizeof(vertices) options:MTLResourceStorageModeShared] autorelease];
        ub=[[dev newBufferWithBytes:transform length:sizeof(transform) options:MTLResourceStorageModeShared] autorelease];
    }
    pd.colorAttachments[0].pixelFormat=MTLPixelFormatRGBA16Float;
    if (!single) pd.colorAttachments[1].pixelFormat=MTLPixelFormatRGBA16Float;
    NSError *error=nil;
    id<MTLRenderPipelineState> producer=[[dev newRenderPipelineStateWithDescriptor:pd error:&error] autorelease];
    pd.colorAttachments[1].pixelFormat=MTLPixelFormatInvalid;
    pd.vertexDescriptor=nil;
    pd.vertexFunction=[[lib newFunctionWithName:@"tri_flat_vs"] autorelease];
    pd.fragmentFunction=[[lib newFunctionWithName:@"k446_xr_sample"] autorelease];
    id<MTLRenderPipelineState> consumer=[[dev newRenderPipelineStateWithDescriptor:pd error:&error] autorelease];
    if (!dst || (!single&&!aux) || !result || !q || !samp || !producer || !consumer || (buffered&&(!vb||!ub))) {
        printf("K446 FIXTURE setup=%u error=%s\n",variant,error.description.UTF8String?:"missing resource");
        return false;
    }
    // Leave an eight-pixel strip untouched to test the first pass's Clear/Load.
    if (load) {
        uint16_t *seed=malloc(dst_w*dst_h*8);
        if (!seed) return false;
        for(unsigned i=0;i<dst_w*dst_h*4;++i) seed[i]=0x3000;
        [dst replaceRegion:MTLRegionMake2D(0,0,dst_w,dst_h) mipmapLevel:0 withBytes:seed bytesPerRow:dst_w*8];
        free(seed);
    }
    id<MTLCommandBuffer> cb=[q commandBuffer];
    for(unsigned i=0;i<3;++i) {
        MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture=i==2?result:dst;
        pass.colorAttachments[0].loadAction=(i==1 || (i==0&&load))?MTLLoadActionLoad:MTLLoadActionClear;
        pass.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,0);
        pass.colorAttachments[0].storeAction=MTLStoreActionStore;
        if (i<2 && aux) {
            pass.colorAttachments[1].texture=aux;
            pass.colorAttachments[1].loadAction=MTLLoadActionDontCare;
            pass.colorAttachments[1].storeAction=keep?MTLStoreActionStore:MTLStoreActionDontCare;
        }
        id<MTLRenderCommandEncoder> e=[cb renderCommandEncoderWithDescriptor:pass];
        if (!e) return false;
        [e setRenderPipelineState:i==2?consumer:producer];
        if (buffered && i<2) {
            [e setVertexBuffer:vb offset:0 atIndex:1];
            [e setVertexBuffer:ub offset:0 atIndex:2];
        }
        [e setFragmentTexture:i==2?dst:src atIndex:3];
        [e setFragmentSamplerState:samp atIndex:1];
        [e setViewport:(MTLViewport){0,0,dst_w,dst_h,0,1}];
        [e setScissorRect:i==0?(MTLScissorRect){0,0,320,320}:i==1?
            (MTLScissorRect){320,0,312,320}:(MTLScissorRect){0,0,dst_w,dst_h}];
        [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
        [e endEncoding];
        if (split || i==2) {
            if (!completed(cb,"K446 fixture")) return false;
            if (i!=2) cb=[q commandBuffer];
        }
    }
    uint16_t *pixels=malloc(dst_w*dst_h*8);
    if (!pixels) return false;
    unsigned bad[2]={0,0},nz[2]={0,0};
    for(unsigned j=0;j<2;++j) {
        memset(pixels,0xa5,dst_w*dst_h*8);
        [j==0?dst:result getBytes:pixels bytesPerRow:dst_w*8 fromRegion:MTLRegionMake2D(0,0,dst_w,dst_h) mipmapLevel:0];
        for(unsigned y=0;y<dst_h;++y) for(unsigned x=0;x<dst_w;++x) for(unsigned k=0;k<4;++k) {
            uint16_t want=x>=632?(load?0x3000:0):halves[constant?k:k446_band(x,y,dst_w,dst_h,k)];
            uint16_t got=pixels[(y*dst_w+x)*4+k];
            bad[j]+=got!=want; nz[j]+=got!=0;
        }
        printf("K446 RESULT case=%u stage=%u mismatch=%u nz=%u lanes=%u samples=%04x/%04x/%04x/%04x\n",
            variant,j,bad[j],nz[j],dst_w*dst_h*4,pixels[0],pixels[1],pixels[2],pixels[3]);
    }
    free(pixels);
    printf("K439R %02u fixture=%u source_bad=0 producer_bad=%u consumer_bad=%u nz=%u/%u lanes=%u\n",
        11+variant,variant,bad[0],bad[1],nz[0],nz[1],dst_w*dst_h*4);
    return !bad[0]&&!bad[1];
}
