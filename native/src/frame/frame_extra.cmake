# Hand-owned companion of frame's generated CMakeLists.
#
# ccsds_tc_kernels: a description's coded stages run the kernels of both CCSDS
# links. PUBLIC so the tests, the bench and every extension module that links
# frame_core get them too.
target_link_libraries(frame_core PUBLIC ccsds_tc_kernels)
