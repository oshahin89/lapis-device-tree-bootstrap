#!/usr/bin/env python3
from pathlib import Path
import sys
d=Path(__file__).resolve().parent
out=Path(sys.argv[1])
s=Path("device/experiments/ui-k447-runtime-replay/replay.m").read_text()
def edit(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
edit('#include "replay_data.h"','#include "replay_data.h"\n#include "k448_private.h"')
start=s.index("static const uint16_t bright_unorm")
end=s.index("// The AIR container",start)
s=s[:start]+'''
static unsigned band(unsigned x,unsigned y){return (x>=622)+2*(y>=1700);}
static bool equal_half(uint16_t a,uint16_t b)
{
    return a==b || ((b&0x7c00)==0x7c00 && (b&0x3ff) && (a&0x7c00)==0x7c00 && (a&0x3ff));
}
'''+(d/"fixture-plan.h").read_text()+"\n"+(d/"map-witness.h").read_text()+"\n"+s[end:]
start=s.index("        const bool exceptional_input")
end=s.index("        const struct air_function functions",start)
s=s[:start]+'''        const struct scenario *plan=&scenarios[variant];
        const struct replay_module mod=select_module(plan->mode);
        const char *fragment=mod.name;
        const uint8_t *fs=mod.bytes;
        size_t fslen=mod.size;
        const bool single=plan->single;
'''+s[end:]
start=s.index("        MTLTextureDescriptor *sd=")
end=s.index("        if(source_bad)",start)
s=s[:start]+'''        MTLTextureDescriptor *sd=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float width:sw height:sh mipmapped:NO];
        sd.storageMode=MTLStorageModeShared;sd.usage=MTLTextureUsageShaderRead|MTLTextureUsageRenderTarget;
        id<MTLTexture> src=[[dev newTextureWithDescriptor:sd]autorelease];
        if(!src)return 4;
        uint16_t *input=calloc(sh,spitch);if(!input)return 4;
        for(unsigned y=0;y<sh;++y)for(unsigned x=0;x<sw;++x)for(unsigned k=0;k<4;++k)
            input[y*(spitch/2)+x*4+k]=expected_input[input_band(plan,band(x,y))][k];
        [src replaceRegion:MTLRegionMake2D(0,0,sw,sh) mipmapLevel:0 withBytes:input bytesPerRow:spitch];free(input);
        unsigned source_bad=0;
        for(unsigned q=0;q<4;++q){
            unsigned x=q&1?700:500,y=q&2?1800:1600;
            uint16_t v[4]={0xa5a5,0xa5a5,0xa5a5,0xa5a5};
            [src getBytes:v bytesPerRow:8 fromRegion:MTLRegionMake2D(x,y,1,1) mipmapLevel:0];
            for(unsigned k=0;k<4;++k)source_bad+=!equal_half(v[k],expected_input[input_band(plan,q)][k]);
        }
'''+s[end:]
edit('if(source_bad){printf("K439R %02u xr=%u src_bad=%u setup=0\\n",11+variant,variant,source_bad);return 4;}','if(source_bad){printf("K439R %02u nfcase=%u src_bad=%u setup=0\\n",8+variant,variant,source_bad);return 4;}')
edit('        if(variant==3){float zero=0;memcpy(mem+43520,&zero,4);}\n        if(full)fullscreen(mem+43616,mem+43552);','        fullscreen(mem+43616,mem+43552);')
edit('s.minFilter=nearest?MTLSamplerMinMagFilterNearest:MTLSamplerMinMagFilterLinear;','s.minFilter=MTLSamplerMinMagFilterNearest;')
edit('pass.colorAttachments[0].loadAction=MTLLoadActionLoad;','pass.colorAttachments[0].loadAction=plan->clear?MTLLoadActionClear:MTLLoadActionLoad;\n        pass.colorAttachments[0].clearColor=MTLClearColorMake(.375,.375,.375,.375);')
edit('[e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:24 indexType:MTLIndexTypeUInt16 indexBuffer:arena indexBufferOffset:44384];','''if(plan->split)for(unsigned i=0;i<4;++i)
            [e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:6 indexType:MTLIndexTypeUInt16 indexBuffer:arena indexBufferOffset:44384+12*i];
        else
            [e drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:24 indexType:MTLIndexTypeUInt16 indexBuffer:arena indexBufferOffset:44384];''')
start=s.index("        unsigned covered=0")
end=s.index("\n    }\n}",start)
s=s[:start]+'''        int result=inspect(variant,plan,v);free(v);return result;'''+s[end:]
edit('unsigned left=60;while(left)left=sleep(left);','''#ifdef K448_ACTIVE_ONLY
    puts("K439R 31 K448 active early readback only");return 0;
#endif
    unsigned left=80;while(left)left=sleep(left);''')
edit('K447 exact runtime AIR replay plus passive live witnesses','K448 nonfinite isolation plus passive early provenance')
edit('i<12;++i','i<sizeof(scenarios)/sizeof(scenarios[0]);++i')
edit('K447 EXIT case=','K448 EXIT case=')
edit('K447 spawn=','K448 spawn=')
edit('K447 done=','K448 done=')
edit('pass==0xfff','pass==0x7ffff')
edit('k>11','k>=sizeof(scenarios)/sizeof(scenarios[0])')
if "--active" in sys.argv[2:]:s="#define K448_ACTIVE_ONLY 1\n"+s
(out/"lapis_content_test.m").write_text(s)
