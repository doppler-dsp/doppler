# The kernels of both CCSDS links, as frame_core has them. PUBLIC so whatever
# links the reader gets them too.
target_link_libraries(frame_reader_core PUBLIC ccsds_tc_kernels)

# What compares received frames with what was sent is a part of its own.
target_sources(frame_reader_core PRIVATE ${CMAKE_CURRENT_LIST_DIR}/frame_truth.c)

# The C test and the benchmark read CCSDS 415.1-B-1 frames, whose description
# is ccsds_415_frame.h's. The reader itself knows no standard.
foreach(target test_frame_reader_core bench_frame_reader_core)
  target_link_libraries(${target} PRIVATE ccsds_415_frame_core)
endforeach()

# The comparison's own test, linked as the reader's is.
add_executable(test_frame_truth
               ${CMAKE_SOURCE_DIR}/native/tests/frame_reader/test_frame_truth.c)
get_target_property(_frame_reader_test_libs test_frame_reader_core
                    LINK_LIBRARIES)
target_link_libraries(test_frame_truth PRIVATE ${_frame_reader_test_libs})
target_include_directories(test_frame_truth PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                                    ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_frame_truth COMMAND test_frame_truth)
