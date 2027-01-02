# console — hand-owned: a screen for the values of dp_live, inside a program or
# in one of its own (docs/design/live-view.md).

# The presets are files in the repository, and texts in the library: each
# becomes an array of bytes, so that no compiler's limit on a string and no
# character set comes in between.
file(GLOB _views CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/presets/*.view)
list(SORT _views)
set(_texts "")
set(_table "")
foreach(_view IN LISTS _views)
    get_filename_component(_name ${_view} NAME_WE)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_view})
    file(READ ${_view} _hex HEX)
    string(REGEX REPLACE "(..)" "0x\\1," _hex "${_hex}")
    string(REGEX REPLACE "((0x..,){12})" "\\1\n  " _hex "${_hex}")
    string(APPEND _texts
        "static const unsigned char ${_name}_view[] = {\n  ${_hex}0\n};\n\n")
    string(APPEND _table
        "  { \"${_name}\", (const char *)${_name}_view },\n")
endforeach()
configure_file(console_presets.c.in
    ${CMAKE_CURRENT_BINARY_DIR}/console_presets.c @ONLY)

add_library(console_core OBJECT
    console_view.c
    console_value.c
    console_draw.c
    console_term.c
    console_core.c
    ${CMAKE_CURRENT_BINARY_DIR}/console_presets.c)
target_include_directories(console_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_BINARY_DIR}/native/inc
    ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(console_core PUBLIC wfm_cjson_core)

# The parser's objects beside the library, whose archive keeps their names to
# itself.
foreach(_part view draw term core presets)
    add_executable(test_console_${_part}
        ${CMAKE_SOURCE_DIR}/native/tests/console/test_console_${_part}.c
        $<TARGET_OBJECTS:console_core>
        $<TARGET_OBJECTS:wfm_cjson_core>)
    target_link_libraries(test_console_${_part} PRIVATE doppler_lib_static)
    target_include_directories(test_console_${_part} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/native/tests
        $<TARGET_PROPERTY:wfm_cjson_core,INTERFACE_INCLUDE_DIRECTORIES>)
    add_test(NAME test_console_${_part} COMMAND test_console_${_part})
endforeach()

target_include_directories(test_console_presets PRIVATE
    ${CMAKE_SOURCE_DIR}/native/src/dp_live)
target_compile_definitions(test_console_presets PRIVATE
    CONSOLE_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(test_console_presets PRIVATE
    Threads::Threads ${DP_MATH_LIBRARY})

# ── doppler-console: starts and stops programs, and shows their values ──────
# Its own two files are in no library: nobody else starts programs. It is
# static, like wfmgen: a tool that runs wherever it is copied to.
set(_app
    ${CMAKE_SOURCE_DIR}/native/src/app/console.c
    ${CMAKE_SOURCE_DIR}/native/src/app/console_child.c)
add_executable(console_app
    ${CMAKE_SOURCE_DIR}/native/src/app/console_main.c
    ${_app}
    $<TARGET_OBJECTS:console_core>
    $<TARGET_OBJECTS:wfm_cjson_core>)
target_include_directories(console_app PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    $<TARGET_PROPERTY:wfm_cjson_core,INTERFACE_INCLUDE_DIRECTORIES>)
set_target_properties(console_app PROPERTIES OUTPUT_NAME doppler-console)
target_link_libraries(console_app PRIVATE doppler_lib_static)
install(TARGETS console_app DESTINATION bin COMPONENT tools)

add_executable(test_console_app
    ${CMAKE_SOURCE_DIR}/native/tests/console/test_console_app.c
    ${_app}
    $<TARGET_OBJECTS:console_core>
    $<TARGET_OBJECTS:wfm_cjson_core>)
target_link_libraries(test_console_app PRIVATE doppler_lib_static)
target_include_directories(test_console_app PRIVATE
    ${CMAKE_SOURCE_DIR}/native/src/app
    ${CMAKE_SOURCE_DIR}/native/tests
    ${CMAKE_CURRENT_SOURCE_DIR}
    $<TARGET_PROPERTY:wfm_cjson_core,INTERFACE_INCLUDE_DIRECTORIES>)
add_test(NAME test_console_app COMMAND test_console_app)

# The calls once more with the shared libraries: as a DLL the console's own end
# at exit() comes after Windows has ended the thread that draws.
add_executable(test_console_shared
    ${CMAKE_SOURCE_DIR}/native/tests/console/test_console_core.c)
target_link_libraries(test_console_shared PRIVATE doppler_console)
target_include_directories(test_console_shared PRIVATE
    ${CMAKE_SOURCE_DIR}/native/tests
    ${CMAKE_CURRENT_SOURCE_DIR}
    $<TARGET_PROPERTY:wfm_cjson_core,INTERFACE_INCLUDE_DIRECTORIES>)
if(WIN32)
    # Windows looks for a DLL beside the program.
    add_custom_command(TARGET test_console_shared POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:doppler_console> $<TARGET_FILE:doppler_lib>
            $<TARGET_FILE_DIR:test_console_shared>
        VERBATIM)
endif()
add_test(NAME test_console_shared COMMAND test_console_shared)

add_executable(bench_console_core
    ${CMAKE_SOURCE_DIR}/native/benchmarks/console/bench_console_core.c
    $<TARGET_OBJECTS:console_core>
    $<TARGET_OBJECTS:wfm_cjson_core>)
target_link_libraries(bench_console_core PRIVATE doppler_lib_static)
target_include_directories(bench_console_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/benchmarks
    $<TARGET_PROPERTY:wfm_cjson_core,INTERFACE_INCLUDE_DIRECTORIES>)
