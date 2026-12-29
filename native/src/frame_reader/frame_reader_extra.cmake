# The kernels of both CCSDS links, as frame_core has them. PUBLIC so whatever
# links the reader gets them too.
target_link_libraries(frame_reader_core PUBLIC ccsds_tc_kernels)

# The C test and the benchmark read CCSDS 415.1-B-1 frames, whose description
# is ccsds_415_frame.h's. The reader itself knows no standard.
foreach(target test_frame_reader_core bench_frame_reader_core)
  target_link_libraries(${target} PRIVATE ccsds_415_frame_core)
endforeach()
