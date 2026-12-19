// Called only after the original first getBytes. All subsequent waits perturb timing.
static int observe452(id<MTLDevice> dev,id<MTLCommandQueue> queue,id<MTLTexture> dst,
                      id<MTLTexture> aux,id<MTLTexture> src,id<MTLBuffer> arena,
                      id<MTLSamplerState> samp, MTLTextureDescriptor *td,
                      const uint16_t *first,const struct scenario *plan,unsigned record)
{
    id<MTLTexture> cal=[[dev newTextureWithDescriptor:td]autorelease];
    id<MTLBuffer> uv=[[dev newBufferWithLength:arena_size options:MTLResourceStorageModeShared]autorelease];
    if(!cal||!uv||!uv.contents)return 4;
    uint8_t *m=uv.contents;memcpy(m,arena.contents,arena_size);
    float transform[]={1.f/dw,1.f/dh,0,0};memcpy(m+43536,transform,16);
    for(unsigned i=0;i<16;i++){
        unsigned j=i%4;
        float t[]={48.f*(i/4+(j==1||j==2)),j>=2?192.f:0.f};
        memcpy(m+43616+48*i+16,t,8);
    }
    uint16_t *words=malloc(lanes*2);if(!words)return 4;
    for(unsigned i=0;i<lanes;i++)words[i]=0x3400+((i*37u+i/768*17u)&1023);
    [cal replaceRegion:MTLRegionMake2D(0,0,dw,dh) mipmapLevel:0 withBytes:words bytesPerRow:dw*8];
    free(words);
    unsigned errors=0;
    // The first sample draw is the first new submission. Validate its path before interpreting it.
    for(unsigned stage=0;stage<6;stage++)@autoreleasepool{
        const char *label[]={"sample","calibration","reread","load","clear","constant"};
        id<MTLTexture> out=stage==2?dst:[[dev newTextureWithDescriptor:td]autorelease];
        if(!out)return 4;
        NSMutableData *storage=[NSMutableData dataWithLength:lanes*2];
        uint16_t *buf=storage.mutableBytes;if(!buf)return 4;
        if(stage!=2){
            for(unsigned i=0;i<lanes;i++)buf[i]=0x3900;
            [out replaceRegion:MTLRegionMake2D(0,0,dw,dh) mipmapLevel:0 withBytes:buf bytesPerRow:dw*8];
            MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
            pass.colorAttachments[0].texture=out;
            pass.colorAttachments[0].loadAction=stage==4?MTLLoadActionClear:MTLLoadActionLoad;
            pass.colorAttachments[0].clearColor=MTLClearColorMake(.375,.375,.375,.375);
            pass.colorAttachments[0].storeAction=MTLStoreActionStore;
            pass.colorAttachments[1].texture=aux;
            pass.colorAttachments[1].loadAction=MTLLoadActionDontCare;
            pass.colorAttachments[1].storeAction=MTLStoreActionDontCare;
            id<MTLCommandBuffer> cb=[queue commandBuffer];
            id<MTLRenderCommandEncoder> e=[cb renderCommandEncoderWithDescriptor:pass];
            if(!e)return 4;
            if(stage<2||stage==5){
                id<MTLRenderPipelineState> ps=observer_pipeline(dev,stage==5?CONSTANT:RAW);
                if(!ps)return 4;
                id<MTLBuffer> a=stage==5?arena:uv;
                [e setRenderPipelineState:ps];
                [e setVertexBuffer:a offset:43616 atIndex:1];[e setVertexBuffer:a offset:43552 atIndex:2];
                [e setVertexBuffer:a offset:43536 atIndex:3];[e setFragmentBuffer:a offset:43248 atIndex:1];
                [e setFragmentBuffer:a offset:43520 atIndex:2];
                [e setFragmentTexture:(stage==0?dst:stage==1?cal:src) atIndex:3];[e setFragmentSamplerState:samp atIndex:0];
                [e setViewport:(MTLViewport){0,0,dw,dh,0,1}];[e setScissorRect:(MTLScissorRect){0,0,dw,dh}];
                [e setCullMode:MTLCullModeNone];
                [e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:24 indexType:MTLIndexTypeUInt16 indexBuffer:a indexBufferOffset:44384];
            }
            [e endEncoding];[cb commit];[cb waitUntilCompleted];
            if(cb.status!=MTLCommandBufferStatusCompleted)return 4;
        }
        memset(buf,0xa5,lanes*2);
        [out getBytes:buf bytesPerRow:dw*8 fromRegion:MTLRegionMake2D(0,0,dw,dh) mipmapLevel:0];
        unsigned bad=0,diff=0,old=0,untouched=0;
        for(unsigned i=0;i<lanes;i++){
            unsigned q=input_band(plan,i%768/192);
            uint16_t want=stage==1?0x3400+((i*37u+i/768*17u)&1023):stage==3?0x3900:stage==4?0x3600:
                oracle(stage==5?CONSTANT:plan->mode,q)[i%4];
            bad+=!equal_half(buf[i],want);diff+=!equal_half(buf[i],first[i]);
            old+=buf[i]==0x3000;untouched+=buf[i]==0x3900;
        }
        printf("K452 OBS run=%u kind=%s bad=%u vs_first=%u upload=%u sentinel=%u wait=%u tag=%08x\n",
            record,label[stage],bad,diff,old,untouched,stage!=2,fnv(buf,lanes*2));
        if(stage==0||stage==2)emit_map(record,label[stage],buf,lanes*2,16384);
        errors|=(bad!=0)<<stage;
    }
    printf("K452 SUMMARY %02u obs=%u failures=%02x require_calibration_bit1_clear\n",8+record,record,errors);
    return !!errors;
}
