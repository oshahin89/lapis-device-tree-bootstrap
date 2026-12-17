source_filename = "rt2_fetch"
target triple = "air64-apple-ios16.5.0"
define <4 x float> @rt2_fetch(float %mask) {
  %covered = fcmp oeq float %mask, 5.000000e-01
  %color = select i1 %covered, <4 x float> <float 0x3FC0101020000000, float 0x3FD0101020000000, float 0x3FE0101020000000, float 1.000000e+00>, <4 x float> <float 0.000000e+00, float 0.000000e+00, float 0.000000e+00, float 1.000000e+00>
  ret <4 x float> %color
}
!air.version = !{!0}
!air.language_version = !{!1}
!air.fragment = !{!2}
!0 = !{i32 2, i32 5, i32 0}
!1 = !{!"Metal", i32 3, i32 0, i32 0}
!2 = !{ptr @rt2_fetch, !3, !5}
!3 = !{!4}
!4 = !{!"air.render_target", i32 0, i32 0, !"air.arg_type_name", !"float4"}
!5 = !{!6}
!6 = !{i32 0, !"air.render_target", i32 2, !"air.arg_type_name", !"float", !"air.arg_name", !"mask"}
