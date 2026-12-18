source_filename = "k446_buffer_vs"
target triple = "air64-apple-ios16.5.0"

define <4 x float> @k446_buffer_vs(<4 x float> %position, ptr addrspace(2) %uniform) {
  %scale = load <4 x float>, ptr addrspace(2) %uniform, align 16
  %offset_ptr = getelementptr <4 x float>, ptr addrspace(2) %uniform, i64 1
  %offset = load <4 x float>, ptr addrspace(2) %offset_ptr, align 16
  %scaled = fmul <4 x float> %position, %scale
  %result = fadd <4 x float> %scaled, %offset
  ret <4 x float> %result
}
!air.version = !{!0}
!air.language_version = !{!1}
!air.vertex = !{!2}
!0 = !{i32 2, i32 5, i32 0}
!1 = !{!"Metal", i32 3, i32 0, i32 0}
!2 = !{ptr @k446_buffer_vs, !3, !5}
!3 = !{!4}
!4 = !{!"air.position", !"air.arg_type_name", !"float4", !"air.arg_name", !"position"}
!5 = !{!6, !7}
!6 = !{i32 0, !"air.vertex_input", !"air.location_index", i32 0, i32 1, !"air.arg_type_name", !"float4", !"air.arg_name", !"position"}
!7 = !{i32 1, !"air.buffer", !"air.buffer_size", i32 32, !"air.location_index", i32 2, i32 1, !"air.read", !"air.address_space", i32 2, !"air.arg_type_size", i32 32, !"air.arg_type_align_size", i32 16, !"air.arg_type_name", !"float4[2]", !"air.arg_name", !"transform"}
