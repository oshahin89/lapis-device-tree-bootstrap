source_filename = "rt0_write"
target triple = "air64-apple-ios16.5.0"
define float @rt0_write() { ret float 5.000000e-01 }
!air.version = !{!0}
!air.language_version = !{!1}
!air.fragment = !{!2}
!0 = !{i32 2, i32 5, i32 0}
!1 = !{!"Metal", i32 3, i32 0, i32 0}
!2 = !{ptr @rt0_write, !3, !5}
!3 = !{!4}
!4 = !{!"air.render_target", i32 0, i32 0, !"air.arg_type_name", !"float"}
!5 = !{}
