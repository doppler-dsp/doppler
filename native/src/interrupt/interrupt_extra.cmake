# Hand-owned (jm includes this file and never writes it, gh-1351).
#
# What doppler's waits ask Python between two slices: interrupt_host.c, called
# by this module's PyInit_ (`module_init_fn` in modules/interrupt.toml).
if(TARGET interrupt)
  target_sources(interrupt
                 PRIVATE ${CMAKE_CURRENT_LIST_DIR}/interrupt_host.c)
  target_link_libraries(interrupt PRIVATE timing_core)
endif()
