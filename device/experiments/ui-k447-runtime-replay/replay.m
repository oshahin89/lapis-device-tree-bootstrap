#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <IOSurface/IOSurfaceRef.h>
#import <IOKit/IOKitLib.h>
#import <objc/message.h>
#import <dispatch/dispatch.h>
#include <dlfcn.h>
#include <errno.h>
#include <float.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "lapis_test_air.h"
#include "replay_data.h"

enum { sw=1242,sh=2688,spitch=9984,dw=192,dh=192,lanes=dw*dh*4,arena_size=262144 };
static const uint16_t bright_unorm[]={0x4000,0x8000,0xc000,0xffff};
static const uint16_t bright_half[]={0x3400,0x3800,0x3a00,0x3c00};
static const uint16_t dim_unorm[]={0x0100,0x0180,0x0200,0xffff};
static const uint16_t dim_half[]={0x1c00,0x1e00,0x2000,0x3c00};
static const uint16_t exceptional[4][4]={
    {0x7c00,0x3800,0x3400,0x3c00}, // infinite RGB
    {0x3400,0x3800,0x3a00,0x7e00}, // nonfinite alpha
    {0x7800,0x7800,0x3400,0x3c00}, // finite operands, half sum overflows
    {0x3400,0x3800,0x3a00,0x3c00}
};
static unsigned band(unsigned x,unsigned y){return (x>=622)+2*(y>=1700);}
static unsigned permute(unsigned q,unsigned k){return k==3?3:(k+q)%3;}
static bool equal_half(uint16_t a,uint16_t b)
{
    return a==b || ((b&0x7c00)==0x7c00 && (b&0x3ff) && (a&0x7c00)==0x7c00 && (a&0x3ff));
}
static uint16_t expected(unsigned variant,unsigned q,unsigned k)
{
    if(q==255) return 0x3000; // exact Load witness
    if(variant==9||variant==10) {
        if(variant==10 || q==3) return exceptional[q][k];
        return k==3?0x3c00:0;
    }
    return (variant==0?bright_half:dim_half)[permute(q,k)];
}
// The AIR container may rewrap a module. Verify the exact LLVM payload before replay.
static NSData *payload(NSData *d)
{
    const uint8_t *b=d.bytes; NSUInteger n=d.length;
    if(n>=20) {
        uint32_t magic,off,len;
        memcpy(&magic,b,4); memcpy(&off,b+8,4); memcpy(&len,b+12,4);
        if(magic==0x0b17c0de && off<=n && len<=n-off)
            return [NSData dataWithBytes:b+off length:len];
    }
    return d;
}
static bool module_matches(id function,const void *bytes,size_t n)
{
    SEL sel=sel_registerName("bitcodeData");
    if(!function || ![function respondsToSelector:sel])return false;
    NSData *actual=((NSData *(*)(id,SEL))objc_msgSend)(function,sel);
    NSData *want=[NSData dataWithBytes:bytes length:n];
    return actual && [payload(actual) isEqualToData:payload(want)];
}
static void fullscreen(void *raw,void *matrix)
{
    memset(raw,0,16*48);
    float *m=matrix;
    memset(m,0,64);for(unsigned i=0;i<4;++i)m[i*5]=1;
    for(unsigned q=0;q<4;++q) {
        const float left=-1.f+q*.5f,right=left+.5f;
        const float pos[4][4]={{left,1,0,1},{right,1,0,1},{right,-1,0,1},{left,-1,0,1}};
        const float uv[2]={q&1?700.f:500.f,q&2?1800.f:1600.f};
        const uint16_t color[4]={0x3c00,0x3c00,0x3c00,0x3c00};
        for(unsigned j=0;j<4;++j) {
            uint8_t *v=(uint8_t*)raw+(q*4+j)*48;
            memcpy(v,pos[j],16);memcpy(v+16,uv,8);memcpy(v+32,color,8);
        }
    }
}
static int run_case(unsigned variant)
{
    @autoreleasepool {
        char case_id[8];snprintf(case_id,sizeof(case_id),"%u",variant);setenv("LAPIS_K447_CASE",case_id,1);
        void *bundle=dlopen("/hakios/lib/HakiosMetal.bundle/HakiosMetal",RTLD_NOW);
        Class cls=NSClassFromString(@"HakiosMetalDevice");
        if(!bundle||!cls)return 3;
        io_service_t port=IOServiceGetMatchingService(0,IOServiceMatching("IOAcceleratorES"));
        if(!port)return 3;
        id<MTLDevice> dev=[((id(*)(id,SEL,unsigned))objc_msgSend)([cls alloc],sel_registerName("initWithAcceleratorPort:"),port) autorelease];
        if(!dev)return 3;
        const bool exceptional_input=variant==9||variant==10, private_xr=variant==11;
        const bool half=variant==2||exceptional_input, full=variant==7||exceptional_input, single=variant==8;
        const bool nearest=variant==4||exceptional_input;
        const bool raw=variant==6||variant==10, lod0=variant==5;
        const char *fragment=raw?"K447_IsrcRaw":lod0?"K447_IsrcLod0":"TimgA2Xhfcu_Isrc";
        const uint8_t *fs=raw?K447_IsrcRaw:lod0?K447_IsrcLod0:replay_fs;
        size_t fslen=raw?sizeof(K447_IsrcRaw):lod0?sizeof(K447_IsrcLod0):sizeof(replay_fs);
        const struct air_function functions[]={
            {"VfxU10Xh",0,replay_vs,sizeof(replay_vs)}, {fragment,1,fs,fslen}
        };
        NSData *bytes=make_air_library(functions,2);
        dispatch_data_t data=dispatch_data_create(bytes.bytes,bytes.length,NULL,DISPATCH_DATA_DESTRUCTOR_DEFAULT);
        if(!data)return 4;
        NSError *error=nil;
        id<MTLLibrary> lib=[[dev newLibraryWithData:data error:&error] autorelease];dispatch_release(data);
        if(!lib){printf("K447 library failure %s\n",error.description.UTF8String?:"unknown");return 4;}
        id<MTLFunction> vf=[[lib newFunctionWithName:@"VfxU10Xh"] autorelease];
        id<MTLFunction> ff=[[lib newFunctionWithName:[NSString stringWithUTF8String:fragment]] autorelease];
        if(!module_matches(vf,replay_vs,sizeof(replay_vs))||!module_matches(ff,fs,fslen)){
            printf("K447 original/diagnostic payload identity failed case=%u\n",variant);return 4;
        }
        MTLRenderPipelineDescriptor *pd=[[[MTLRenderPipelineDescriptor alloc]init]autorelease];
        pd.vertexFunction=vf;pd.fragmentFunction=ff;
        MTLVertexDescriptor *vd=[MTLVertexDescriptor vertexDescriptor];
        const unsigned attrs[]={0,1,3},offsets[]={0,16,32};
        const MTLVertexFormat formats[]={MTLVertexFormatFloat4,MTLVertexFormatFloat2,MTLVertexFormatHalf4};
        for(unsigned i=0;i<3;++i){vd.attributes[attrs[i]].format=formats[i];vd.attributes[attrs[i]].offset=offsets[i];vd.attributes[attrs[i]].bufferIndex=1;}
        vd.layouts[1].stride=48;vd.layouts[1].stepFunction=MTLVertexStepFunctionPerVertex;
        pd.vertexDescriptor=vd;pd.colorAttachments[0].pixelFormat=MTLPixelFormatRGBA16Float;
        pd.colorAttachments[0].blendingEnabled=NO;pd.colorAttachments[0].writeMask=MTLColorWriteMaskAll;
        if(!single){pd.colorAttachments[1].pixelFormat=MTLPixelFormatRGBA16Float;pd.colorAttachments[1].writeMask=MTLColorWriteMaskNone;}
        id<MTLRenderPipelineState> ps=[[dev newRenderPipelineStateWithDescriptor:pd error:&error]autorelease];
        if(!ps){printf("K447 pipeline failure %s\n",error.description.UTF8String?:"unknown");return 4;}
        MTLTextureDescriptor *sd=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:half?MTLPixelFormatRGBA16Float:MTLPixelFormatBGRA10_XR width:sw height:sh mipmapped:NO];
        sd.storageMode=MTLStorageModeShared;sd.usage=MTLTextureUsageShaderRead|MTLTextureUsageRenderTarget;
        IOSurfaceRef surf=half||private_xr?NULL:IOSurfaceCreate((CFDictionaryRef)@{(NSString*)kIOSurfaceWidth:@(sw),(NSString*)kIOSurfaceHeight:@(sh),(NSString*)kIOSurfaceBytesPerElement:@8,(NSString*)kIOSurfaceBytesPerRow:@(spitch),(NSString*)kIOSurfacePixelFormat:@(0x26773461u)});
        id<MTLTexture> src=surf?[[dev newTextureWithDescriptor:sd iosurface:surf plane:0]autorelease]:
            [[dev newTextureWithDescriptor:sd]autorelease];
        if(!half&&!private_xr&&(!surf||!src||![src iosurface]||IOSurfaceGetID([src iosurface])!=IOSurfaceGetID(surf)||IOSurfaceGetBytesPerRow(surf)!=spitch)){
            if(surf)CFRelease(surf);return 4;
        }
        if(surf)CFRelease(surf);
        if(!src)return 4;
        const uint16_t *source=variant==0?bright_unorm:half?dim_half:dim_unorm;
        uint16_t *input=calloc(sh,spitch);if(!input)return 4;
        for(unsigned y=0;y<sh;++y)for(unsigned x=0;x<sw;++x)for(unsigned k=0;k<4;++k){
            unsigned q=band(x,y);input[y*(spitch/2)+x*4+k]=exceptional_input?exceptional[q][k]:source[permute(q,k)];
        }
        [src replaceRegion:MTLRegionMake2D(0,0,sw,sh) mipmapLevel:0 withBytes:input bytesPerRow:spitch];free(input);
        unsigned source_bad=0;
        for(unsigned q=0;q<4;++q){
            unsigned x=q&1?700:500,y=q&2?1800:1600;
            uint16_t v[4]={0xa5a5,0xa5a5,0xa5a5,0xa5a5};
            [src getBytes:v bytesPerRow:8 fromRegion:MTLRegionMake2D(x,y,1,1) mipmapLevel:0];
            for(unsigned k=0;k<4;++k)source_bad+=half?!equal_half(v[k],exceptional_input?exceptional[q][k]:source[permute(q,k)]):v[k]!=source[permute(q,k)];
        }
        if(source_bad){printf("K439R %02u xr=%u src_bad=%u setup=0\n",11+variant,variant,source_bad);return 4;}
        id<MTLBuffer> arena=[[dev newBufferWithLength:arena_size options:MTLResourceStorageModeShared]autorelease];
        if(!arena||!arena.contents)return 4;
        uint8_t *mem=arena.contents;memset(mem,0,arena_size);
        memcpy(mem+43616,replay_vertices,sizeof(replay_vertices));memcpy(mem+43552,replay_matrix,64);
        memcpy(mem+43536,replay_texmatrix,16);memcpy(mem+43248,replay_uniform,272);
        memcpy(mem+43520,replay_bias,4);memcpy(mem+44384,replay_indices,48);
        if(variant==3){float zero=0;memcpy(mem+43520,&zero,4);}
        if(full)fullscreen(mem+43616,mem+43552);
        MTLTextureDescriptor *td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float width:dw height:dh mipmapped:NO];
        td.storageMode=MTLStorageModeShared;td.usage=MTLTextureUsageShaderRead|MTLTextureUsageRenderTarget;
        id<MTLTexture> dst=[[dev newTextureWithDescriptor:td]autorelease],aux=single?nil:[[dev newTextureWithDescriptor:td]autorelease];
        id<MTLCommandQueue> queue=[[dev newCommandQueue]autorelease];
        MTLSamplerDescriptor *s=[[[MTLSamplerDescriptor alloc]init]autorelease];
        s.minFilter=nearest?MTLSamplerMinMagFilterNearest:MTLSamplerMinMagFilterLinear;
        s.magFilter=s.minFilter;s.mipFilter=MTLSamplerMipFilterNotMipmapped;
        s.sAddressMode=MTLSamplerAddressModeClampToEdge;s.tAddressMode=MTLSamplerAddressModeClampToEdge;s.rAddressMode=MTLSamplerAddressModeClampToEdge;
        s.normalizedCoordinates=YES;s.lodMinClamp=0;s.lodMaxClamp=FLT_MAX;
        id<MTLSamplerState> samp=[[dev newSamplerStateWithDescriptor:s]autorelease];
        if(!dst||(!single&&!aux)||!queue||!samp)return 4;
        uint16_t *v=malloc(lanes*2);if(!v)return 4;
        for(unsigned i=0;i<lanes;++i)v[i]=0x3000;
        [dst replaceRegion:MTLRegionMake2D(0,0,dw,dh) mipmapLevel:0 withBytes:v bytesPerRow:dw*8];
        MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture=dst;pass.colorAttachments[0].loadAction=MTLLoadActionLoad;pass.colorAttachments[0].storeAction=MTLStoreActionStore;
        if(aux){pass.colorAttachments[1].texture=aux;pass.colorAttachments[1].loadAction=MTLLoadActionDontCare;pass.colorAttachments[1].storeAction=MTLStoreActionDontCare;}
        id<MTLCommandBuffer> cb=[queue commandBuffer];id<MTLRenderCommandEncoder> e=[cb renderCommandEncoderWithDescriptor:pass];
        if(!e){free(v);return 4;}
        [e setRenderPipelineState:ps];
        [e setVertexBuffer:arena offset:43616 atIndex:1];[e setVertexBuffer:arena offset:43552 atIndex:2];[e setVertexBuffer:arena offset:43536 atIndex:3];
        [e setFragmentBuffer:arena offset:43248 atIndex:1];[e setFragmentBuffer:arena offset:43520 atIndex:2];
        [e setFragmentTexture:src atIndex:3];[e setFragmentSamplerState:samp atIndex:0];
        [e setViewport:(MTLViewport){0,0,dw,dh,0,1}];[e setScissorRect:(MTLScissorRect){0,0,dw,dh}];
        [e setCullMode:MTLCullModeNone];
        [e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:24 indexType:MTLIndexTypeUInt16 indexBuffer:arena indexBufferOffset:44384];
        [e endEncoding];[cb commit];[cb waitUntilCompleted];
        if(cb.status!=MTLCommandBufferStatusCompleted){printf("K447 command failure %s\n",cb.error.description.UTF8String?:"unknown");free(v);return 4;}
        memset(v,0xa5,lanes*2);[dst getBytes:v bytesPerRow:dw*8 fromRegion:MTLRegionMake2D(0,0,dw,dh) mipmapLevel:0];
        unsigned covered=0,coverage_bad=0,keep_bad=0,change=0,nf=0;
        for(unsigned y=0;y<dh;++y)for(unsigned x=0;x<dw;++x){
            unsigned q=full?x/48:replay_coverage[y*dw+x];covered+=q!=255;
            bool changed=false;
            for(unsigned k=0;k<4;++k){
                uint16_t actual=v[(y*dw+x)*4+k],want=expected(variant,q,k);
                bool bad=!equal_half(actual,want);
                if(q==255)keep_bad+=bad;else coverage_bad+=bad;
                if(bad&&coverage_bad+keep_bad<=12)printf("K447 BAD case=%u xy=%u,%u k=%u got=%04x want=%04x covered=%u\n",variant,x,y,k,actual,want,q!=255);
                changed|=actual!=0x3000;nf+=(actual&0x7c00)==0x7c00;
            }
            change+=changed;
        }
        unsigned loc=full?0:126;
        printf("K447 PIX case=%u covered=%u changed=%u covered_bad=%u keep_bad=%u nonfinite=%u sample=%04x/%04x/%04x/%04x\n",variant,covered,change,coverage_bad,keep_bad,nf,v[loc*4],v[loc*4+1],v[loc*4+2],v[loc*4+3]);
        free(v);
        printf("K439R %02u xr=%u src=0 cover=%u change=%u bad=%u keep=%u nf=%u lanes=%u\n",11+variant,variant,covered,change,coverage_bad,keep_bad,nf,lanes);
        return coverage_bad||keep_bad?1:0;
    }
}
extern char **environ;
static int supervisor(void)
{
    unsigned left=60;while(left)left=sleep(left);
    unsigned done=0,pass=0,spawn_fail=0,wait_mask=0,time_mask=0,signal_mask=0,setup=0,init=0;
    puts("K439R 31 K447 exact runtime AIR replay plus passive live witnesses");
    for(unsigned i=0;i<12;++i){
        char number[8];snprintf(number,sizeof(number),"%u",i);
        char *const args[]={"/hakios/bin/lapis_content_test","--replay",number,NULL};
        pid_t pid=0,got=-1;int status=0,timed=0,err=posix_spawn(&pid,args[0],NULL,NULL,args,environ);
        if(!err){
            for(unsigned j=0;j<60;++j){got=waitpid(pid,&status,WNOHANG);if(got==pid||(got<0&&errno!=EINTR))break;usleep(250000);}
            if(got==0||(got<0&&errno==EINTR)){kill(pid,SIGKILL);do{got=waitpid(pid,&status,0);}while(got<0&&errno==EINTR);timed=1;}
        }
        unsigned bit=1u<<i;done|=bit;
        if(err)spawn_fail|=bit;if(got==pid)wait_mask|=bit;if(timed)time_mask|=bit;
        if(got==pid&&WIFSIGNALED(status))signal_mask|=bit;
        if(got==pid&&WIFEXITED(status)){
            if(WEXITSTATUS(status)==3)init|=bit;
            if(WEXITSTATUS(status)==4)setup|=bit;
            if(!err&&!timed&&!WEXITSTATUS(status))pass|=bit;
        }
        printf("K447 EXIT case=%u spawn=%d wait=%u status=%d timeout=%u\n",i,err,got==pid,status,timed);
        printf("K439R 29 K447 spawn=%03x wait=%03x time=%03x signal=%03x init=%03x setup=%03x\n",spawn_fail,wait_mask,time_mask,signal_mask,init,setup);
        printf("K439R 30 K447 done=%03x pass=%03x\n",done,pass);
    }
    return pass==0xfff?0:1;
}
int main(int argc,char **argv)
{
    setvbuf(stdout,NULL,_IOLBF,0);
    if(argc==2&&!strcmp(argv[1],"--boot-run"))return supervisor();
    if(argc==3&&!strcmp(argv[1],"--replay")){
        char *end;unsigned long k=strtoul(argv[2],&end,10);if(*end||k>11)return 2;
        return run_case((unsigned)k);
    }
    return 2;
}
