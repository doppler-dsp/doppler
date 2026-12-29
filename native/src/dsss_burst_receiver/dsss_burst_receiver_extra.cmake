# The kernels of both CCSDS links: a frame's verdict undoes its coded stages.
# PUBLIC so the tests, the bench and every extension module that links the
# receiver get them too, as frame_core and frame_reader_core have them.
target_link_libraries(dsss_burst_receiver_core PUBLIC ccsds_tc_kernels)
