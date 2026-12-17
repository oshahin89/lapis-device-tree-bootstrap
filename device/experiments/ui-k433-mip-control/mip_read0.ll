source_filename = "mip_read0"
target triple = "air64-apple-ios16.5.0"

declare { <4 x float>, i8 } @air.read_texture_2d.v4f32(ptr addrspace(1), <2 x i32>, i32)

define <4 x float> @mip_read0(<4 x float> %position, ptr addrspace(1) %texture) {
  %xy = shufflevector <4 x float> %position, <4 x float> poison, <2 x i32> <i32 0, i32 1>
  %pixel = fptoui <2 x float> %xy to <2 x i32>
  %read = call { <4 x float>, i8 } @air.read_texture_2d.v4f32(ptr addrspace(1) %texture, <2 x i32> %pixel, i32 0)
  %value = extractvalue { <4 x float>, i8 } %read, 0
  %rotated = shufflevector <4 x float> %value, <4 x float> poison, <4 x i32> <i32 1, i32 2, i32 3, i32 0>
  ret <4 x float> %rotated
}

!air.version = !{!0}
!air.language_version = !{!1}
!air.fragment = !{!2}
!0 = !{i32 2, i32 5, i32 0}
!1 = !{!"Metal", i32 3, i32 0, i32 0}
!2 = !{ptr @mip_read0, !3, !5}
!3 = !{!4}
!4 = !{!"air.render_target", i32 0, i32 0, !"air.arg_type_name", !"float4"}
!5 = !{!6, !7}
!6 = !{i32 0, !"air.position", !"air.center", !"air.no_perspective", !"air.arg_type_name", !"float4", !"air.arg_name", !"position"}
!7 = !{i32 1, !"air.texture", !"air.location_index", i32 0, i32 1, !"air.read", !"air.arg_type_name", !"texture2d<float, access::read>", !"air.arg_name", !"texture"}
