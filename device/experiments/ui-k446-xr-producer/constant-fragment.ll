source_filename = "k446_const_fs"
target triple = "air64-apple-ios16.5.0"
define <4 x float> @k446_const_fs() {
  ret <4 x float> <float 2.5e-1, float 5.0e-1, float 7.5e-1, float 1.0e0>
}
!air.version = !{!0}
!air.language_version = !{!1}
!air.fragment = !{!2}
!0 = !{i32 2, i32 5, i32 0}
!1 = !{!"Metal", i32 3, i32 0, i32 0}
!2 = !{ptr @k446_const_fs, !3, !5}
!3 = !{!4}
!4 = !{!"air.render_target", i32 0, i32 0, !"air.arg_type_name", !"float4"}
!5 = !{}
