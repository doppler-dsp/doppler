# wfmcompose — hand-owned c_dep: the multi-segment waveform composer + output
# containers (Phase B/C). Pure-C OBJECT libraries over the synth engine; jm
# apply only emits the add_subdirectory for this dir (listed in
# [project].c_deps). This file is hand-maintained.

# ── vendored cJSON (compiled once, shared by the JSON + writer libs) ──────────
add_library(wfm_cjson_core OBJECT ${CMAKE_SOURCE_DIR}/vendor/cjson/cJSON.c)
# Numbers have a point in JSON, also in a program whose locale writes a comma.
target_compile_definitions(wfm_cjson_core PRIVATE ENABLE_LOCALES)
target_include_directories(wfm_cjson_core PUBLIC ${CMAKE_SOURCE_DIR}/vendor/cjson)

# ── ranged-draw hash + span replayer (no deps — the writer's sidecar and the
#    composer share one draw definition without the synth chain) ──────────────
add_library(wfm_draw_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_draw.c)
target_include_directories(wfm_draw_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm)

# ── wfm_plan DSP fingerprint (auto-hash for save/restore) ────────────────────
# A build-time SHA-256 over the DSP sources whose output feeds wfm_plan's cache.
# Any change flips the fingerprint, so a Plan blob saved by a different DSP build
# fails dp_wfm_plan_restore()'s fast-path check and is rebuilt from its embedded
# spec — never reinterpreted. Content-based, so identical source ⇒ identical
# fingerprint across hosts (a blob saved on one worker fast-loads on another).
# ADD any file here whose change can alter build_synth's sample output.
set(WFM_PLAN_DSP_SOURCES
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_compose.c      # build_synth itself
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_resolve.c      # source/noise resolve
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_synth_bridge.c # dsss attach
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_dsp.c          # rrc_taps / spreading
    ${CMAKE_SOURCE_DIR}/native/src/wfm_synth/wfm_synth_core.c
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm/wfm_private.h # the noise/source add
    ${CMAKE_SOURCE_DIR}/native/src/fir/fir_core.c
    ${CMAKE_SOURCE_DIR}/native/src/lo/lo_core.c
    ${CMAKE_SOURCE_DIR}/native/src/nco/nco_core.c
    ${CMAKE_SOURCE_DIR}/native/src/awgn/awgn_core.c
    ${CMAKE_SOURCE_DIR}/native/src/pn/pn_core.c
    ${CMAKE_SOURCE_DIR}/native/src/wlan/wlan_core.c
    ${CMAKE_SOURCE_DIR}/native/src/cellular/cellular_core.c)
set(_wfm_plan_dsp_concat "")
foreach(_f ${WFM_PLAN_DSP_SOURCES})
    file(SHA256 "${_f}" _wfm_plan_dsp_h)
    string(APPEND _wfm_plan_dsp_concat "${_wfm_plan_dsp_h}")
endforeach()
string(SHA256 _wfm_plan_dsp_full "${_wfm_plan_dsp_concat}")
string(SUBSTRING "${_wfm_plan_dsp_full}" 0 16 DP_WFM_PLAN_DSP_HASH_U64)
configure_file(
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm/wfm_plan_dsp_hash.h.in
    ${CMAKE_BINARY_DIR}/native/inc/doppler/wfm/wfm_plan_dsp_hash.h @ONLY)
# Reconfigure (regenerate the fingerprint) whenever a DSP source changes.
set_property(DIRECTORY APPEND PROPERTY
    CMAKE_CONFIGURE_DEPENDS ${WFM_PLAN_DSP_SOURCES})

# ── composer + JSON spec ─────────────────────────────────────────────────────
add_library(wfm_compose_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_compose.c
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_json.c
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_resolve.c
    # "prepare once, materialize many" stimulus engine — caches each source's
    # render (via the composer's own dp_wfm_compose_build_synth) and re-weights it
    # per parameter point (SNR/gain/phase/enable/seed sweeps, bit-exact).
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_plan.c
    # straight-C bridge for the generated Synth's standalone generation
    # (jm composer source.generates) — builds a wfm_synth engine from a source.
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_synth_bridge.c)
target_include_directories(wfm_compose_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm
    ${CMAKE_BINARY_DIR}/native/inc      # configure-time wfm_plan_dsp_hash.h
    ${CMAKE_SOURCE_DIR}/vendor/cjson)
# wfm_plan.c fans the per-source signal build across cores (dp_parallel.h);
# Threads::Threads (located once at the top-level CMakeLists) is PUBLIC so the
# tests and the .so that link this object library pick up -pthread transitively.
# the ofdm source type renders its PPDUs through wlan, and its LTE and NR
# radio frames through cellular (wfm_synth_bridge.c), whose data sources ask
# dp_interrupt while they wait for a pipe
target_link_libraries(wfm_compose_core PUBLIC ${DP_MATH_LIBRARY} Threads::Threads
                                              ccsds_tc_kernels dp_interrupt_core)

# The pull that replaces the cycle: a synth fed frame by frame from a data
# source (dp_wfm_synth_attach_data in the bridge). Links as test_wfm_compose
# does, because the bridge is part of wfm_compose_core.
add_executable(test_wfm_synth_data
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_synth_data.c)
target_link_libraries(test_wfm_synth_data PRIVATE
    wfm_compose_core wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_dsp_core wfm_frame_core cvt_core wfm_cjson_core
    ccsds_tm_core conv_core rs_core
    wfm_synth_core lo_core awgn_core
    pn_core gold_core fir_core resamp_core
    ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_synth_data PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_wfm_synth_data COMMAND test_wfm_synth_data)

# The frame renderer: a DP_WFM_SYNTH_FRAMES synth plays finished frames of samples
# drawn from a frame callback (dp_wfm_synth_attach_frames). Linked as the data test
# is, because the synth's noise add lives with the composer's DSP.
add_executable(test_wfm_synth_frames
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_synth_frames.c)
target_link_libraries(test_wfm_synth_frames PRIVATE
    wfm_compose_core wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_dsp_core wfm_frame_core cvt_core wfm_cjson_core
    ccsds_tm_core conv_core rs_core
    wfm_synth_core lo_core awgn_core
    pn_core gold_core fir_core resamp_core
    ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_synth_frames PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_wfm_synth_frames COMMAND test_wfm_synth_frames)

# The ofdm source type through the bridge: a data source's octets become the
# PPDUs wlan builds, with the refusals every face shares.
add_executable(test_wfm_ofdm_bridge
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_ofdm_bridge.c)
target_link_libraries(test_wfm_ofdm_bridge PRIVATE
    wfm_compose_core wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_dsp_core wfm_frame_core cvt_core wfm_cjson_core
    ccsds_tm_core conv_core rs_core
    wfm_synth_core lo_core awgn_core
    pn_core gold_core fir_core resamp_core
    ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_ofdm_bridge PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_wfm_ofdm_bridge COMMAND test_wfm_ofdm_bridge)

add_executable(test_wfm_compose
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_compose.c)
# the composer reuses synth, which pulls in lo/awgn/pn
target_link_libraries(test_wfm_compose PRIVATE
    ccsds_415_frame_core ccsds_415_core
    wfm_compose_core wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_dsp_core wfm_frame_core cvt_core wfm_cjson_core
    ccsds_tm_core conv_core rs_core
    wfm_synth_core lo_core awgn_core
    pn_core gold_core fir_core resamp_core
    ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_compose PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/vendor/cjson)
add_test(NAME test_wfm_compose COMMAND test_wfm_compose)

# The continuous-DSSS chip rate against IEEE's quotient (#3833). This TU is
# compiled WITHOUT fast math, so its `(fs / sps) / symbol_rate` is two
# correctly rounded divisions as written: the reference the library's value
# must equal bit for bit. Same flags and spelling as arith_extra.cmake.
set(_cps_test_flags -fno-fast-math -ffp-contract=off)
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
  list(APPEND _cps_test_flags -Wno-overriding-option)
endif()
dp_gnu_source_options(
    SOURCES ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_dsss_cps.c
    OPTIONS ${_cps_test_flags})
add_executable(test_wfm_dsss_cps
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_dsss_cps.c)
target_link_libraries(test_wfm_dsss_cps PRIVATE
    wfm_compose_core wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_dsp_core wfm_frame_core cvt_core wfm_cjson_core
    ccsds_tm_core conv_core rs_core
    wfm_synth_core lo_core awgn_core
    pn_core gold_core fir_core resamp_core
    ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_dsss_cps PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_wfm_dsss_cps COMMAND test_wfm_dsss_cps)

# Benchmark — hand-written here for the same reason the test above is: the
# composer is a hand-owned c_dep, so `jm apply` writes no target for it. The
# link line matches the test's; the composer reuses synth, which pulls in
# lo/awgn/pn.
add_executable(bench_wfm_compose_core
    ${CMAKE_SOURCE_DIR}/native/benchmarks/wfm_compose/bench_wfm_compose_core.c)
target_link_libraries(bench_wfm_compose_core PRIVATE
    wfm_compose_core wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_dsp_core wfm_frame_core cvt_core wfm_cjson_core
    ccsds_tm_core conv_core rs_core
    wfm_synth_core lo_core awgn_core
    pn_core gold_core fir_core resamp_core
    ${DP_MATH_LIBRARY})
target_include_directories(bench_wfm_compose_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/benchmarks
    ${CMAKE_SOURCE_DIR}/vendor/cjson)

# wfm_plan: Gate-0 (render("{}") ≡ full compose, memcmp==0) + per-axis
# gains/enable/snr/seed vs a full compose of the equivalently-modified spec.
add_executable(test_wfm_plan
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_plan.c)
target_link_libraries(test_wfm_plan PRIVATE
    wfm_compose_core wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_dsp_core wfm_frame_core cvt_core wfm_cjson_core
    ccsds_tm_core conv_core rs_core
    wfm_synth_core lo_core awgn_core
    pn_core gold_core fir_core resamp_core
    ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_plan PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/vendor/cjson)
add_test(NAME test_wfm_plan COMMAND test_wfm_plan)

# When the planner splits its work, read at the call: the test compiles
# wfm_plan.c into itself with a watcher over dp_parallel_for, so the
# composer's objects are linked without their own copy of that file.
add_executable(test_wfm_plan_split
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_plan_split.c
    $<FILTER:$<TARGET_OBJECTS:wfm_compose_core>,EXCLUDE,wfm_plan[.]c>)
target_link_libraries(test_wfm_plan_split PRIVATE
    wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_dsp_core wfm_frame_core cvt_core wfm_cjson_core
    ccsds_tc_kernels ccsds_tm_core conv_core rs_core
    wfm_synth_core lo_core awgn_core
    pn_core gold_core fir_core resamp_core dp_interrupt_core
    ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_plan_split PRIVATE
    $<TARGET_PROPERTY:wfm_compose_core,INTERFACE_INCLUDE_DIRECTORIES>
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_BINARY_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/vendor/cjson)
add_test(NAME test_wfm_plan_split COMMAND test_wfm_plan_split)

# ── The frame descriptor, and the DSSS burst that is one ────────────────────
# Its own OBJECT library, NOT folded into wfm_dsp_core, and the split follows
# the FUNCTION rather than the file: assembling a frame is what these do, while
# wfm_dsp_core is spreading and RRC taps -- which every receiver links for a
# matched filter and which must not start dragging in a Gold LFSR because a
# frame somewhere might use one. (Measured: folding them together put
# dp_gold_create into eight targets, four of them jm-generated.)
#
# pn/gold are here because the generated sequence kinds ARE dp_pn_create /
# dp_gold_create -- the descriptor references the generators rather than adding
# one, which is what lets a receiver regenerate a long record's truth from a
# handful of numbers instead of carrying the array.
add_library(wfm_frame_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_frame.c
    # A frame's data source (wfm/wfm_data.h): where a data:LEN payload's
    # bits come from, LEN at a time. Here rather than in a library of its
    # own because its dependencies ARE this one's -- the Field parser, pn,
    # cvt's dp_bytes_to_bin -- so every consumer of a frame already links
    # everything it needs (docs/design/frames.md).
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_data.c)
target_include_directories(wfm_frame_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm)
# cvt: a Field written in hex expands through dp_hex_to_bin and prints back
# through dp_bin_to_hex -- cvt's, rather than a second hex codec here.
target_link_libraries(wfm_frame_core PUBLIC pn_core gold_core cvt_core ${DP_MATH_LIBRARY})

add_executable(test_wfm_data
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_data.c)
target_link_libraries(test_wfm_data PRIVATE wfm_frame_core dp_interrupt_core
    cvt_core pn_core gold_core ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_data PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_wfm_data COMMAND test_wfm_data)

# ── DSSS spreading + RRC pulse-shaping taps (pure DSP, no deps) ──────────────
add_library(wfm_dsp_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_dsp.c)
target_include_directories(wfm_dsp_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm)
target_link_libraries(wfm_dsp_core PUBLIC ${DP_MATH_LIBRARY})

add_executable(test_wfm_frame
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_frame.c)
target_link_libraries(test_wfm_frame PRIVATE wfm_frame_core cvt_core pn_core gold_core ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_frame PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_wfm_frame COMMAND test_wfm_frame)

# native/tests/dp_frame_test.h is the NAMED starter set built on that
# descriptor -- five descriptions a receiver harness selects by name, so
# that a run is reproducible from its description and two harnesses cannot
# quietly disagree about what "a burst frame" means. Header-only and owned by
# no object, so its test is registered beside the descriptor's.
add_executable(test_dp_frame
    ${CMAKE_SOURCE_DIR}/native/tests/test_dp_frame.c)
# The whole library, for the marker placement the unframed baseline is held to.
target_link_libraries(test_dp_frame PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
target_include_directories(test_dp_frame PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_frame COMMAND test_dp_frame)

add_executable(test_wfm_dsp
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_dsp.c)
target_link_libraries(test_wfm_dsp PRIVATE wfm_dsp_core wfm_frame_core cvt_core
    pn_core gold_core ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_dsp
    PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_wfm_dsp COMMAND test_wfm_dsp)

# ── BLUE extended-header keyword codec — ONE encoder/decoder, shared by the
#    writer and the reader so the two can never disagree about the wire format
#    (Midas BLUE 1.1 §3.3.1, Table 26). No deps. ──────────────────────────────
add_library(wfm_keywords_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_keywords.c)
target_include_directories(wfm_keywords_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm)

add_executable(test_wfm_keywords
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_keywords.c)
target_link_libraries(test_wfm_keywords PRIVATE wfm_keywords_core)
target_include_directories(test_wfm_keywords
    PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_wfm_keywords COMMAND test_wfm_keywords)

# ── output containers ────────────────────────────────────────────────────────
# wfm_writer is a jm OBJECT (collocated module-object), so its core library,
# ctest and bench are generated in native/src/wfm_writer/CMakeLists.txt — the
# core sits outside that file's BUILD_PYTHON gate, so the pure-C consumers here
# (wfmgen_cli, libdoppler) still link it.

# ── input containers: the dual of the writer ─────────────────────────────────
# wfm_reader is a jm OBJECT (collocated module-object), so its core library,
# ctest and bench are generated in native/src/wfm_reader/CMakeLists.txt — the
# core lands outside that file's BUILD_PYTHON gate, so the pure-C consumers
# here still link it.

# ── the composer in libdoppler, on EVERY platform ────────────────────────────
# wfm_compose_core used to be folded in only by the foreach inside the
# old POSIX-only block (gone since #1575), so on Windows libdoppler shipped
# without dp_wfm_compose_* and every consumer failed to link (`undefined symbol:
# dp_wfm_compose_create` in wfmgen_demo, wfmgen_frame_demo,
# dsss_burst_receiver_demo and validate_wfmgen_certify). It is defined
# unguarded above and references nothing POSIX-only -- checked: no wfm_sink_*
# / wfmgen_* / stream / nats call in wfm_compose.c, wfm_json.c or
# wfm_resolve.c -- so it belongs in the library everywhere.
#
# ONLY this one. Its data layer (wfm_draw / wfm_writer / wfm_keywords /
# wfm_cjson) is already folded in unconditionally by the jm-managed root
# CMakeLists; that foreach below listed them a second time, harmlessly only
# because CMake de-duplicates an identical source.
foreach(_dt doppler_lib doppler_lib_static)
    target_sources(${_dt} PRIVATE $<TARGET_OBJECTS:wfm_compose_core>)
endforeach()

# ── NATS PUB sink — wherever the stream layer builds (DP_WITH_STREAM, #1575).
#    The sink is independent of the composer, so it links the stream layer,
#    not synth. ──
# ── sample-clock pacing + timestamping (timing_core) — EVERY platform.
#
# Defined unconditionally, and deliberately so. jm emits
# `target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:timing_core>)` into the
# root CMakeLists unconditionally (two modules declare `depends_on timing,
# link = true`), and a dangling $<TARGET_OBJECTS:> is a CMake GENERATE error,
# not a link error — so a conditional definition took the whole configure down
# on Windows before anything compiled. That reference cannot be guarded by
# hand: jm owns the region and re-emits it (just-makeit#1338). Making the
# target always exist is the half doppler controls.
#
# `timing_core.c` carries the platform split itself: QueryPerformanceCounter
# and a HIGH_RESOLUTION waitable timer on Windows, clock_gettime and
# clock_nanosleep on POSIX.
#
# The hand-written `target_sources(doppler_lib ...)` pair that used to live
# here is GONE: jm's root emission does the same job on every platform now, so
# keeping both added the same objects twice. One declaration, one direction.
add_library(timing_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/timing/timing_core.c)
target_include_directories(timing_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc)
# pace()'s sleep gives up when the process is interrupted, so timing_core
# references dp_interrupted(). The objects have to be named at each consumer:
# CMake does not propagate one OBJECT library's objects through another, so a
# PUBLIC link here compiles and still leaves the symbol undefined at link
# time. Measured, not assumed -- it was written that way first. Targets that
# link libdoppler instead get it from the archive.

# The wfm stream sink and its test: every platform since #1575 (the stream
# layer builds on Windows). Defined ahead of the wfmgen CLI below, which
# links it.
if(DP_WITH_STREAM)
add_library(wfm_sink_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_sink.c)
target_include_directories(wfm_sink_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm)
target_link_libraries(wfm_sink_core PUBLIC ${DP_MATH_LIBRARY})

add_executable(test_wfm_sink
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_sink.c)
target_link_libraries(test_wfm_sink PRIVATE
    wfm_sink_core
    $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
    dp_tlm_core timing_core
    nats_vendor_static
    Threads::Threads ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_sink PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_wfm_sink COMMAND test_wfm_sink)
set_tests_properties(test_wfm_sink PROPERTIES SKIP_RETURN_CODE 77)
else()
dp_test_not_here(test_wfm_sink "${DP_STREAM_OFF_WHY}")
endif()

find_package(Threads REQUIRED)

# The test and bench link dp_interrupt_obj, which builds on Windows since the
# SetConsoleCtrlHandler port (#1360) -- the stream tests have linked it there
# since #1575 -- so they run on every platform.
add_executable(test_timing_core
    ${CMAKE_SOURCE_DIR}/native/tests/timing/test_timing_core.c)
target_link_libraries(test_timing_core PRIVATE timing_core
    $<TARGET_OBJECTS:dp_interrupt_obj>)
target_include_directories(test_timing_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_timing_core COMMAND test_timing_core)

add_executable(bench_timing_core
    ${CMAKE_SOURCE_DIR}/native/benchmarks/timing/bench_timing_core.c)
target_link_libraries(bench_timing_core PRIVATE timing_core ${DP_MATH_LIBRARY}
    $<TARGET_OBJECTS:dp_interrupt_obj>)
target_include_directories(bench_timing_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/benchmarks)

# ── wfmgen: the composer CLI (multi-segment / BLUE / SigMF / nats / record).
#    Hand-written (a composer is not a single-object jm-app generator); thin
#    glue over wfm_compose + wfm_writer + wfm_sink. The generator itself
#    (dp_doppler_wfmgen, wfmgen_core) is in libdoppler everywhere; the CLI
#    binary links the stream client, so it follows DP_WITH_STREAM (#1575).
#
#    The CLI body is the callable `dp_doppler_wfmgen()` (wfmgen.c → the
#    wfmgen_core OBJECT lib); the `wfmgen` binary is a one-line `main` shim
#    (wfmgen_main.c) over it. Splitting the entry point off the body lets
#    libdoppler archive the whole generator without a `main`-symbol clash in
#    a downstream that links libdoppler.a alongside its own `main`. ────────
add_library(wfmgen_core OBJECT ${CMAKE_SOURCE_DIR}/native/src/app/wfmgen.c)
target_include_directories(wfmgen_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm
    # configure-time doppler/version.h (DP_DOPPLER_VERSION for --version)
    ${CMAKE_BINARY_DIR}/native/inc)

# Weak no-op fallbacks for the dp_wfm_stream_sink_* symbols wfmgen references, so
# the pure-C core is self-contained and links everywhere with no special
# flags (ELF + Mach-O). libdoppler_stream provides the strong overrides.
add_library(wfm_sink_stub_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/wfm/wfm_sink_stub.c)
target_include_directories(wfm_sink_stub_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/wfm)

foreach(_dt doppler_lib doppler_lib_static)
    target_sources(${_dt} PRIVATE
        $<TARGET_OBJECTS:wfmgen_core>
        $<TARGET_OBJECTS:wfm_sink_stub_core>)
endforeach()

# dp_doppler_wfmgen() restores the caller's SIGINT/SIGTERM handlers on every
# exit (doppler#1594). POSIX only: it reads the handler back with sigaction(),
# and Windows installs a console control handler instead, with no read-back.
if(NOT WIN32)
    add_executable(test_wfmgen_entry
        ${CMAKE_SOURCE_DIR}/native/tests/test_wfmgen_entry.c)
    target_link_libraries(test_wfmgen_entry PRIVATE
        doppler_lib_static ${DP_MATH_LIBRARY})
    target_include_directories(test_wfmgen_entry PRIVATE
        ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
    add_test(NAME test_wfmgen_entry COMMAND test_wfmgen_entry)

    # wfmgen exits 1 when the stream refuses a block (doppler#2011). The
    # test defines every dp_wfm_stream_sink_* symbol itself, overriding
    # libdoppler's weak stubs, so a broker is not needed to refuse on cue.
    # POSIX for its own reason: that override is the ELF/Mach-O weak-symbol
    # seam (wfm_sink_stub.c). wfmgen.c is the same C on Windows.
    add_executable(test_wfmgen_stream_refusal
        ${CMAKE_SOURCE_DIR}/native/tests/test_wfmgen_stream_refusal.c)
    target_link_libraries(test_wfmgen_stream_refusal PRIVATE
        doppler_lib_static ${DP_MATH_LIBRARY})
    target_include_directories(test_wfmgen_stream_refusal PRIVATE
        ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
    add_test(NAME test_wfmgen_stream_refusal
        COMMAND test_wfmgen_stream_refusal)
else()
    dp_test_not_here(test_wfmgen_entry
        "this is Windows, and the test reads the SIGINT/SIGTERM handlers \
back with sigaction() to check dp_doppler_wfmgen() restored them, where \
Windows installs a console control handler with no read-back (#1594)")
    dp_test_not_here(test_wfmgen_stream_refusal
        "this is Windows, and the test overrides libdoppler's weak \
dp_wfm_stream_sink_* stubs to refuse a block on cue, an ELF/Mach-O \
weak-symbol seam Windows linking does not have (#2011)")
endif()

if(DP_WITH_STREAM) # the CLI links the stream layer (#1575)
    add_executable(wfmgen_cli ${CMAKE_SOURCE_DIR}/native/src/app/wfmgen_main.c)
    set_target_properties(wfmgen_cli PROPERTIES OUTPUT_NAME wfmgen)
    target_link_libraries(wfmgen_cli PRIVATE
        wfmgen_core
        wfm_compose_core wlan_core cellular_core ofdm_core fft_core conv_core mpsk_core doppler_channel_core wfm_draw_core wfm_writer_core wfm_keywords_core wfm_sink_core timing_core wfm_cjson_core
        wfm_dsp_core wfm_frame_core ccsds_tm_core conv_core rs_core wfm_synth_core lo_core awgn_core pn_core gold_core fir_core resamp_core
        cvt_core  # bytes_to_bin: --bits-file
        $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
        dp_tlm_core
        nats_vendor_static
        Threads::Threads ${DP_MATH_LIBRARY})
    target_include_directories(wfmgen_cli PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
    install(TARGETS wfmgen_cli DESTINATION bin COMPONENT tools)

    # Archive the whole generator into libdoppler (.so + .a) so a downstream
    # linking the library can drive wfmgen in-process via
    # `dp_doppler_wfmgen(argc, argv)` (wfm/wfmgen.h ships with the native/inc
    # install). The synth/lo/awgn/pn/fir/timing cores are already in libdoppler,
    # so only the wfmcompose objects are folded in here (+ ~132 KiB to the .a).
    # wfmgen stays in the pure-C core; its stream-sink path uses the weak-stub
    # seam (wfm_sink_stub.c here + the strong override in libdoppler_stream —
    # see native/inc/doppler/wfm/wfm_sink.h).  The stream-dependent objects
    # (wfm_sink_core, stream_core_obj) and the vendored nats.c are NOT folded
    # into libdoppler — they live in the optional libdoppler_stream component
    # (defined in the root CMakeLists), a separate module boundary rather
    # than a C++ isolation concern.
    # (wfm_dsp_core is NOT folded here: wfm_synth now depends on it, so the
    # jm-managed root CMakeLists folds its objects in with wfm_synth_core —
    # a second copy would be a duplicate-symbol link error.)
    # Only the two objects that exist here alone; the composer and its data
    # layer are folded in above the guard, on every platform.

    # Bundle the wfmgen binary into the Python package so the wheel ships it as
    # package data (the `wfmgen` console-script is an os.execv shim over it —
    # see src/doppler/wfm/cli.py, docs/dev/wfmgen/api.md D2/D5). just-buildit's
    # wheel build copies the whole src/doppler tree, so _bin/wfmgen[.exe] rides
    # along (the name cli.py resolves).
    if(BUILD_PYTHON)
        add_custom_command(TARGET wfmgen_cli POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${PYTHON_PACKAGE_DIR}/wfm/_bin"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:wfmgen_cli>"
                "${PYTHON_PACKAGE_DIR}/wfm/_bin/$<TARGET_FILE_NAME:wfmgen_cli>"
            VERBATIM
            COMMENT "Bundle wfmgen CLI binary into the wheel package")
    endif()

    # CLI integration test (drives the built binary, checks byte output).
    add_test(NAME wfmgen_cli COMMAND ${CMAKE_COMMAND}
        -DEXE=$<TARGET_FILE:wfmgen_cli>
        -P ${CMAKE_SOURCE_DIR}/native/tests/wfmgen_cli_test.cmake)

    # Per-flag behaviour matrix. wfmgen_cli above covers 23 of the 51 flags
    # the dispatcher accepts; this pins the resolved --record spec and a hash
    # of the emitted bytes for the rest, so a change to how ANY flag reaches
    # its field is caught. It exists for gh-723's table-driven parser rewrite,
    # which rewrites exactly that path -- but it outlives the rewrite as the
    # CLI's parse-semantics regression gate.
    #
    # Fails closed on coverage: a flag added to the dispatcher without a case
    # fails this test on the commit that adds it.
    #
    # The interpreter is RUN, not just found (#3816 was a path CMake was
    # handed and could not execute). Where none runs, a make-driven
    # configure fails and a bare cmake registers a reported skip (#3821).
    dp_python3_runs(_dp_python3_runs)
    # What a reader is told was tried: the path, or "none found" in place of
    # CMake's _Python3_EXECUTABLE-NOTFOUND (a false value to if()).
    if(Python3_EXECUTABLE)
        set(_dp_python3_tried "'${Python3_EXECUTABLE}'")
    else()
        set(_dp_python3_tried "none found")
    endif()
    if(_dp_python3_runs)
        add_test(NAME wfmgen_flag_matrix COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/scripts/gen_wfmgen_flag_matrix.py
            --exe $<TARGET_FILE:wfmgen_cli> --check)
    elseif(DP_REQUIRE_TEST_TOOLS)
        message(FATAL_ERROR
            "wfmgen_flag_matrix needs a Python 3 that runs, and "
            "Python3_EXECUTABLE (${_dp_python3_tried}) does not run "
            "(#3816). make passes the interpreter it resolved "
            "(PYTHON_EXECUTABLE); a bare cmake without one "
            "registers the test as a reported skip instead (#3821).")
    else()
        dp_test_not_here(wfmgen_flag_matrix
            "no Python 3 that runs was found (Python3_EXECUTABLE: \
${_dp_python3_tried}), and the flag matrix is a Python script that \
drives the wfmgen binary: configure with -DPython3_EXECUTABLE=<a python 3> \
to run it, as make does")
    endif()
else() # DP_WITH_STREAM
    dp_test_not_here(wfmgen_cli "${DP_STREAM_OFF_WHY}")
    dp_test_not_here(wfmgen_flag_matrix "${DP_STREAM_OFF_WHY}")
endif()

# A scene written as a capture carries its annotations, and reads them back
# (doppler#2564, doppler#2565). It spans the composer, the writer and the
# reader, so it links the whole library, as test_wfmgen_stream_refusal does.
add_executable(test_wfm_sigmf_annotations
    ${CMAKE_SOURCE_DIR}/native/tests/test_wfm_sigmf_annotations.c)
# cJSON is private to libdoppler (the comparison parses both documents), so
# the test links the vendored object itself.
target_link_libraries(test_wfm_sigmf_annotations PRIVATE
    doppler_lib_static wfm_cjson_core ${DP_MATH_LIBRARY})
target_include_directories(test_wfm_sigmf_annotations PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests
    ${CMAKE_SOURCE_DIR}/vendor/cjson)
add_test(NAME test_wfm_sigmf_annotations COMMAND test_wfm_sigmf_annotations)
