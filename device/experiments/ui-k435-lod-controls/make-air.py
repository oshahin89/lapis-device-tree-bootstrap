"""Build small, original AIR shaders. No QuartzCore code is embedded."""
from pathlib import Path
import sys

def generate(name, kind, slot=0):
    dynamic=kind!="constant"
    fetch=kind=="integer"
    linear=kind=="linear"
    bind_sampler=fetch and slot==0
    # Documented in this tree's air_decode_sampler_state. Match the live
    # normalized clamp/linear-image/nearest-mip word. For the linear case
    # change only mip-filter bits (13:14) from 1 to 2.
    word=0x7bff0000082a00 + (0x2000 if linear else 0)
    if fetch:
        g=""
        decl="declare { <4 x float>, i8 } @air.read_texture_2d.v4f32(ptr addrspace(1), <2 x i32>, i32)"
        body="""  %coord = fptoui <2 x float> %xy to <2 x i32>
  %lod = load i32, ptr addrspace(2) %ubo, align 4
  %v = call { <4 x float>, i8 } @air.read_texture_2d.v4f32(ptr addrspace(1) %tex, <2 x i32> %coord, i32 %lod)"""
    else:
        g=f"@__air_sampler_state = internal addrspace(2) constant [2 x i64] [i64 {word}, i64 0], align 8"
        decl="declare { <4 x float>, i8 } @air.sample_texture_2d.v4f32(ptr addrspace(1), ptr addrspace(2), <2 x float>, i1, <2 x i32>, i1, float, float, i32)"
        body="  %coord = fmul <2 x float> %xy, <float 6.250000e-02, float 6.250000e-02>\n"
        if dynamic:
            body+="  %lod = load float, ptr addrspace(2) %ubo, align 4\n"
        body+="  %v = call { <4 x float>, i8 } @air.sample_texture_2d.v4f32(ptr addrspace(1) %tex, ptr addrspace(2) @__air_sampler_state, <2 x float> %coord, i1 true, <2 x i32> zeroinitializer, i1 true, float "+("%lod" if dynamic else "1.000000e+00")+", float 0.000000e+00, i32 0)"
    return f'''source_filename = "{name}"
target triple = "air64-apple-ios16.5.0"
{g}
{decl}
define <4 x float> @{name}(<4 x float> %pos, ptr addrspace(1) %tex{", ptr addrspace(2) %ubo" if dynamic else ""}{", ptr addrspace(2) %sampler" if bind_sampler else ""}) {{
  %xy = shufflevector <4 x float> %pos, <4 x float> poison, <2 x i32> <i32 0, i32 1>
{body}
  %color = extractvalue {{ <4 x float>, i8 }} %v, 0
  ret <4 x float> %color
}}
!air.version = !{{!0}}
!air.language_version = !{{!1}}
!air.fragment = !{{!2}}
!0 = !{{i32 2, i32 5, i32 0}}
!1 = !{{!"Metal", i32 3, i32 0, i32 0}}
!2 = !{{ptr @{name}, !3, !5}}
!3 = !{{!4}}
!4 = !{{!"air.render_target", i32 0, i32 0, !"air.arg_type_name", !"float4"}}
!5 = !{{!6, !7{", !8" if dynamic else ""}{", !9" if bind_sampler else ""}}}
!6 = !{{i32 0, !"air.position", !"air.center", !"air.no_perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"position"}}
!7 = !{{i32 1, !"air.texture", !"air.location_index", i32 {slot}, i32 1, !"{'air.read' if fetch else 'air.sample'}", !"air.arg_type_name", !"texture2d<float, access::{'read' if fetch else 'sample'}>", !"air.arg_name", !"texture"}}
''' + ('''!8 = !{i32 2, !"air.buffer", !"air.buffer_size", i32 4, !"air.location_index", i32 0, i32 1, !"air.read", !"air.address_space", i32 2, !"air.arg_type_size", i32 4, !"air.arg_type_align_size", i32 4, !"air.arg_type_name", !"''' + ("uint" if fetch else "float") + '''", !"air.arg_name", !"lod"}\n''' if dynamic else "") + ('!9 = !{i32 3, !"air.sampler", !"air.location_index", i32 0, i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"sampler"}\n' if bind_sampler else "")

if __name__ == "__main__":
    out=Path(sys.argv[1])
    for name,kind,slot in (("lod_fetch0","integer",0),("lod_fetch1","integer",1),
                           ("lod_filtered_const","constant",0),("lod_filtered_nearest","nearest",0),
                           ("lod_filtered_linear","linear",0)):
        (out/(name+".ll")).write_text(generate(name,kind,slot))
