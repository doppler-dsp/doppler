# Hand-owned Monte-Carlo validation harnesses (NOT jm-managed): each proves a
# component meets its theoretical bound. They link the static core library
# (pn + awgn + the component cores) and register a fast `--check` CTest.

add_executable(validate_ber_despreader
               ${CMAKE_CURRENT_SOURCE_DIR}/ber_despreader.c)
target_include_directories(validate_ber_despreader
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ber_despreader PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME validate_ber_despreader
         COMMAND validate_ber_despreader --check)
# BER Monte-Carlo: allow FP-reduction vectorization (the despread is a plain
# dot product; sign decision is insensitive to reassociation).
dp_gnu_compile_options(validate_ber_despreader PRIVATE
                        -O3 -funroll-loops -ffast-math)

add_executable(validate_costas_jitter
               ${CMAKE_CURRENT_SOURCE_DIR}/costas_jitter.c)
target_include_directories(validate_costas_jitter
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_costas_jitter PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_costas_jitter PRIVATE -O3 -funroll-loops)
add_test(NAME validate_costas_jitter
         COMMAND validate_costas_jitter --check)

# The pull-in twin of carrier_nda_pullin.c, for the loop that had only
# jitter. Links native/tests for dp_rng_test.h + dp_sym_test.h (the shared
# bn/m offset spelling), like the harnesses that already do.
add_executable(validate_costas_pullin
               ${CMAKE_CURRENT_SOURCE_DIR}/costas_pullin.c)
target_include_directories(validate_costas_pullin
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_costas_pullin PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_costas_pullin PRIVATE -O3 -funroll-loops)
add_test(NAME validate_costas_pullin
         COMMAND validate_costas_pullin --check)

add_executable(validate_dll_jitter
               ${CMAKE_CURRENT_SOURCE_DIR}/dll_jitter.c)
target_include_directories(validate_dll_jitter
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_dll_jitter PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
# -ffp-contract=off: the closed-loop integrator (`integ += ki*x` in
# dp_loop_filter_step, `integ*inv_tsamps + kp*e*inv_tsamps_sf` in dp_dll_update)
# fuses into a single fmadd under the default -ffp-contract=fast on hosts with
# baseline FMA (arm64/AArch64 NEON), but stays separately-rounded on x86-64
# without -mfma. That per-epoch LSB difference compounds over the 5000-8000
# epoch Monte-Carlo and lands the loop on a different jitter, tripping the
# knife-edge nxn>=1.05 gate on macOS/arm64 while passing on x86. Disabling
# contraction makes both platforms round every multiply-add separately (the
# gates are tuned once against that), so the harness is host-deterministic.
#
# -fno-fast-math comes BEFORE -ffp-contract=off, here and in the two sibling
# harnesses below. The tree compiles with -ffast-math (top of CMakeLists.txt),
# which implies -ffp-contract=fast, so a bare -ffp-contract=off after it made
# clang 23 say "overriding '-ffast-math' option with '-ffp-contract=off'"
# (-Woverriding-option, doppler#1839) at every one of these targets, a warning
# that is always expected and so teaches people to read past warnings. Turning
# fast-math off first says what is meant. Measured on x86-64 with gcc 16 and
# clang 23: every harness still passes, and clang's printed tables are
# byte-identical. The only table that moves is dll_jitter under gcc, in its
# last printed digit, and it moves TO clang's output (8 differing lines
# between the compilers before, 0 after); the nxn rise the knife-edge gate
# reads is 1.14 both ways, against its 1.05.
dp_gnu_compile_options(validate_dll_jitter PRIVATE -O3 -funroll-loops
                                                    -fno-fast-math
                                                    -ffp-contract=off)
add_test(NAME validate_dll_jitter
         COMMAND validate_dll_jitter --check)

add_executable(validate_carrier_mpsk_scurve
               ${CMAKE_CURRENT_SOURCE_DIR}/carrier_mpsk_scurve.c)
target_include_directories(validate_carrier_mpsk_scurve
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(validate_carrier_mpsk_scurve PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_carrier_mpsk_scurve PRIVATE -O3)
add_test(NAME validate_carrier_mpsk_scurve
         COMMAND validate_carrier_mpsk_scurve --check)

add_executable(validate_carrier_mpsk_jitter
               ${CMAKE_CURRENT_SOURCE_DIR}/carrier_mpsk_jitter.c)
target_include_directories(validate_carrier_mpsk_jitter
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_carrier_mpsk_jitter PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_carrier_mpsk_jitter PRIVATE -O3 -funroll-loops)
add_test(NAME validate_carrier_mpsk_jitter
         COMMAND validate_carrier_mpsk_jitter --check)

add_executable(validate_lo_mix_down
               ${CMAKE_CURRENT_SOURCE_DIR}/lo_mix_down.c)
target_include_directories(validate_lo_mix_down
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_lo_mix_down PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_lo_mix_down PRIVATE -O3)
add_test(NAME validate_lo_mix_down
         COMMAND validate_lo_mix_down --check)

add_executable(validate_carrier_nda_scurve
               ${CMAKE_CURRENT_SOURCE_DIR}/carrier_nda_scurve.c)
target_include_directories(validate_carrier_nda_scurve
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(validate_carrier_nda_scurve PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_carrier_nda_scurve PRIVATE -O3)
add_test(NAME validate_carrier_nda_scurve
         COMMAND validate_carrier_nda_scurve --check)

add_executable(validate_carrier_nda_pullin
               ${CMAKE_CURRENT_SOURCE_DIR}/carrier_nda_pullin.c)
target_include_directories(validate_carrier_nda_pullin
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_carrier_nda_pullin PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_carrier_nda_pullin PRIVATE -O3 -funroll-loops)
add_test(NAME validate_carrier_nda_pullin
         COMMAND validate_carrier_nda_pullin --check)

# The third-order loop while its gain and its delay change at every update, and
# through coasts: one quadratic function that falls at every corner, searched
# for and then verified on its own. The spot check is two bandwidths.
add_executable(validate_state_filter_switching
               ${CMAKE_CURRENT_SOURCE_DIR}/state_filter_switching.c)
target_include_directories(validate_state_filter_switching
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_state_filter_switching
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_state_filter_switching PRIVATE -O3)
add_test(NAME validate_state_filter_switching
         COMMAND validate_state_filter_switching --check)

# The phase detectors a carrier loop on MPSK could use, side by side: slope,
# noise, slips, pull-in, fades and cost. The spot check holds the slopes to
# the angle's density and the unit form's clamp to its formula.
add_executable(validate_carrier_nda_detectors
               ${CMAKE_CURRENT_SOURCE_DIR}/carrier_nda_detectors.c)
target_include_directories(validate_carrier_nda_detectors
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_carrier_nda_detectors
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_carrier_nda_detectors PRIVATE -O3)
add_test(NAME validate_carrier_nda_detectors
         COMMAND validate_carrier_nda_detectors --check)

# The third-order carrier loop around a fade: what the held rate starts from,
# and how the loop comes back.
add_executable(validate_carrier_nda_fade
               ${CMAKE_CURRENT_SOURCE_DIR}/carrier_nda_fade.c)
target_include_directories(validate_carrier_nda_fade
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_carrier_nda_fade PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_carrier_nda_fade PRIVATE
                        -O3 -fno-fast-math -ffp-contract=off)
add_test(NAME validate_carrier_nda_fade
         COMMAND validate_carrier_nda_fade --check)

add_executable(validate_carrier_nda_step_response
               ${CMAKE_CURRENT_SOURCE_DIR}/carrier_nda_step_response.c)
target_include_directories(validate_carrier_nda_step_response
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_carrier_nda_step_response
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_carrier_nda_step_response PRIVATE -O3)
add_test(NAME validate_carrier_nda_step_response
         COMMAND validate_carrier_nda_step_response --check)

# The two M-PSK BER validators share one stimulus + measurement harness
# (mpsk_ber_common.h) so the complex and real paths stay comparable, and both
# score through native/tests/dp_ber_test.h -- hence the extra include dir.
# dp_ber_test.h needs detection_core + snr_core, which doppler_lib_static
# already carries.
add_executable(validate_mpsk_receiver_ber
               ${CMAKE_CURRENT_SOURCE_DIR}/mpsk_receiver_ber.c)
target_include_directories(validate_mpsk_receiver_ber
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_mpsk_receiver_ber PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_mpsk_receiver_ber PRIVATE -O3 -funroll-loops)
add_test(NAME validate_mpsk_receiver_ber
         COMMAND validate_mpsk_receiver_ber --check)

add_executable(validate_mpsk_receiver_dttl
               ${CMAKE_CURRENT_SOURCE_DIR}/mpsk_receiver_dttl.c)
target_include_directories(validate_mpsk_receiver_dttl
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_mpsk_receiver_dttl PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_mpsk_receiver_dttl PRIVATE -O3 -funroll-loops)
add_test(NAME validate_mpsk_receiver_dttl
         COMMAND validate_mpsk_receiver_dttl --check)

add_executable(validate_mpsk_receiver_real_ber
               ${CMAKE_CURRENT_SOURCE_DIR}/mpsk_receiver_real_ber.c)
target_include_directories(validate_mpsk_receiver_real_ber
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_mpsk_receiver_real_ber PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_mpsk_receiver_real_ber PRIVATE -O3 -funroll-loops)
add_test(NAME validate_mpsk_receiver_real_ber
         COMMAND validate_mpsk_receiver_real_ber --check)

add_executable(validate_symsync_lock
               ${CMAKE_CURRENT_SOURCE_DIR}/symsync_lock.c)
target_include_directories(validate_symsync_lock
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_symsync_lock PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_symsync_lock PRIVATE -O3 -funroll-loops)
add_test(NAME validate_symsync_lock
         COMMAND validate_symsync_lock --check)

add_executable(validate_carrier_nda_lock
               ${CMAKE_CURRENT_SOURCE_DIR}/carrier_nda_lock.c)
target_include_directories(validate_carrier_nda_lock
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(validate_carrier_nda_lock PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_carrier_nda_lock PRIVATE -O3 -funroll-loops)
add_test(NAME validate_carrier_nda_lock
         COMMAND validate_carrier_nda_lock --check)

# Each TED's own S-curve against dp_symsync_ted_slope(), with no cascade in the
# path: the composite pulse is evaluated in closed form, so a discrepancy is
# the detector's or the model's and cannot be the bank's. -ffp-contract=off
# for the same host-determinism reason as dll_jitter: the measurement is a
# paired central difference of two large sums, and a fused multiply-add
# changes its last digits between x86-64 and arm64.
add_executable(validate_ratesync_scurve
               ${CMAKE_CURRENT_SOURCE_DIR}/ratesync_scurve.c)
# native/tests too: phase 3 drives dp_tx_make(), the shared harness
# stimulus the unit tests use, rather than re-shaping a pulse here.
target_include_directories(validate_ratesync_scurve
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ratesync_scurve PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ratesync_scurve PRIVATE -O3 -funroll-loops
                                                         -fno-fast-math
                                                         -ffp-contract=off)
add_test(NAME validate_ratesync_scurve
         COMMAND validate_ratesync_scurve --check)

# The open-loop Gardner S-curve the async DSSS receiver's timing loop sees:
# code-period partials interpolated to 8 sps into the rectangle bank, for
# the bank as built and the sampled bank it replaced. Same flags as
# ratesync_scurve: the statistics are sums of products.
add_executable(validate_ratesync_partial_scurve
               ${CMAKE_CURRENT_SOURCE_DIR}/ratesync_partial_scurve.c)
target_include_directories(validate_ratesync_partial_scurve
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ratesync_partial_scurve PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ratesync_partial_scurve PRIVATE -O3
                                                         -fno-fast-math
                                                         -ffp-contract=off)
add_test(NAME validate_ratesync_partial_scurve
         COMMAND validate_ratesync_partial_scurve --check)

# Handing a feedforward timing estimate to the matched cascade: the count,
# the remainder as one symbol of control, and where the on-time outputs
# land, on the public calls (docs/design/ratesync-timing.md, 9.3).
add_executable(validate_ratesync_seed
               ${CMAKE_CURRENT_SOURCE_DIR}/ratesync_seed.c)
target_include_directories(validate_ratesync_seed
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ratesync_seed PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ratesync_seed PRIVATE -O3
                                               -fno-fast-math
                                               -ffp-contract=off)
add_test(NAME validate_ratesync_seed
         COMMAND validate_ratesync_seed --check)

# The timing detector's noise spectrum and the closed loop's timing error,
# against docs/design/symsync.md section 5. Same flags as ratesync_scurve:
# the statistics are sums of products, and a fused multiply-add would move
# their last digits between hosts.
add_executable(validate_timing_loop_noise
               ${CMAKE_CURRENT_SOURCE_DIR}/timing_loop_noise.c)
target_include_directories(validate_timing_loop_noise
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_timing_loop_noise PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_timing_loop_noise PRIVATE -O3 -funroll-loops
                                                               -fno-fast-math
                                                               -ffp-contract=off)
add_test(NAME validate_timing_loop_noise
         COMMAND validate_timing_loop_noise --check)

# The rectangle as the matched bank sees it behind each planned cascade, and
# the matched filter for that pulse and noise, beside the arms as built.
add_executable(validate_ratesync_pulse_model
               ${CMAKE_CURRENT_SOURCE_DIR}/ratesync_pulse_model.c)
target_include_directories(validate_ratesync_pulse_model
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ratesync_pulse_model PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ratesync_pulse_model PRIVATE -O3)
add_test(NAME validate_ratesync_pulse_model
         COMMAND validate_ratesync_pulse_model --check)

# Which arms the derivative detector reads on a matched rectangle: the
# candidates' BER with the timing held at each one's eye (doppler#3442).
add_executable(validate_ratesync_arm_choice
               ${CMAKE_CURRENT_SOURCE_DIR}/ratesync_arm_choice.c)
target_include_directories(validate_ratesync_arm_choice
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ratesync_arm_choice PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ratesync_arm_choice PRIVATE -O3)
add_test(NAME validate_ratesync_arm_choice
         COMMAND validate_ratesync_arm_choice --check)

# RateSync run to its own settle_time: the starts past the claimed range and
# the Gardner baseline on the rectangle.
add_executable(validate_ratesync_settle
               ${CMAKE_CURRENT_SOURCE_DIR}/ratesync_settle.c)
target_include_directories(validate_ratesync_settle
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ratesync_settle PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ratesync_settle PRIVATE -O3)
add_test(NAME validate_ratesync_settle
         COMMAND validate_ratesync_settle --check)

# Gardner and the derivative-bank detector closed around each planned
# cascade: a model of what the second would do, before it is built.
add_executable(validate_ratesync_loop_model
               ${CMAKE_CURRENT_SOURCE_DIR}/ratesync_loop_model.c)
target_include_directories(validate_ratesync_loop_model
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ratesync_loop_model PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ratesync_loop_model PRIVATE -O3)
add_test(NAME validate_ratesync_loop_model
         COMMAND validate_ratesync_loop_model --check)

# SymbolTimingEstimator under noise, clock offset and Doppler, against
# docs/design/timing-estimator.md sections 4 and 7. --check is one seeded
# row an axis, each with its control; the sweep is run on purpose. The
# statistics are sums of products, so no fused multiply-add: its last
# digits would move between hosts.
add_executable(validate_timing_est_noise
               ${CMAKE_CURRENT_SOURCE_DIR}/timing_est_noise.c)
target_include_directories(validate_timing_est_noise
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_timing_est_noise PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_timing_est_noise PRIVATE -O3 -fno-fast-math
                                                         -ffp-contract=off)
add_test(NAME validate_timing_est_noise
         COMMAND validate_timing_est_noise --check)

add_executable(validate_lockdet_verify
               ${CMAKE_CURRENT_SOURCE_DIR}/lockdet_verify.c)
target_include_directories(validate_lockdet_verify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(validate_lockdet_verify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_lockdet_verify PRIVATE -O3 -funroll-loops)
add_test(NAME validate_lockdet_verify
         COMMAND validate_lockdet_verify --check)

# The Dll's lock interval and code wraps against counted decisions and a
# second Dll's phase, one sample at a time.
add_executable(validate_dll_timing
               ${CMAKE_CURRENT_SOURCE_DIR}/dll_timing.c)
target_include_directories(validate_dll_timing
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_dll_timing PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_dll_timing PRIVATE -O3)
add_test(NAME validate_dll_timing
         COMMAND validate_dll_timing --check)

# The search's dwell fill against where its hits fall.
add_executable(validate_correlator_dwell
               ${CMAKE_CURRENT_SOURCE_DIR}/correlator_dwell.c)
target_include_directories(validate_correlator_dwell
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_correlator_dwell PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_correlator_dwell PRIVATE -O3)
add_test(NAME validate_correlator_dwell
         COMMAND validate_correlator_dwell --check)

# lock_combine's predicted drops, declares and times against real detectors
# whose drops are common enough to count, each beside a wrong prediction.
add_executable(validate_lock_combine_verify
               ${CMAKE_CURRENT_SOURCE_DIR}/lock_combine_verify.c)
target_include_directories(validate_lock_combine_verify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_lock_combine_verify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_lock_combine_verify PRIVATE -O3)
add_test(NAME validate_lock_combine_verify
         COMMAND validate_lock_combine_verify --check)

# Where telemetry places an event, against integer arithmetic, for one input
# cut into blocks in several ways and with samples lost.
add_executable(validate_dp_tlm_clock
               ${CMAKE_CURRENT_SOURCE_DIR}/dp_tlm_clock.c)
target_include_directories(validate_dp_tlm_clock
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_dp_tlm_clock PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_dp_tlm_clock PRIVATE -O3)
add_test(NAME validate_dp_tlm_clock
         COMMAND validate_dp_tlm_clock --check)

# What watching costs (doppler#4164). The table is a timing, so it is printed
# on purpose and not checked; `--check` holds only that no output changes.
add_executable(validate_dp_tlm_cost
               ${CMAKE_CURRENT_SOURCE_DIR}/dp_tlm_cost.c)
target_include_directories(validate_dp_tlm_cost
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_link_libraries(validate_dp_tlm_cost PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_dp_tlm_cost PRIVATE -O3)
add_test(NAME validate_dp_tlm_cost
         COMMAND validate_dp_tlm_cost --check)

# What the live values take of a push, for one receiver and for ten, and
# whether a write to their file holds a program up (live-view.md). The times
# are printed on purpose; `--check` holds that the pool's output is the same.
add_executable(validate_dp_live_cost
               ${CMAKE_CURRENT_SOURCE_DIR}/dp_live_cost.c)
target_include_directories(validate_dp_live_cost
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/src/dp_live
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_link_libraries(validate_dp_live_cost PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_dp_live_cost PRIVATE -O3)
add_test(NAME validate_dp_live_cost
         COMMAND validate_dp_live_cost --check)

# What an input sample costs by the length of its call (doppler#4295). A
# timing, so printed on purpose; `--check` holds that no output changes.
add_executable(validate_resample_call_length
               ${CMAKE_CURRENT_SOURCE_DIR}/resample_call_length.c)
target_include_directories(validate_resample_call_length
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_link_libraries(validate_resample_call_length PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_resample_call_length PRIVATE -O3)
add_test(NAME validate_resample_call_length
         COMMAND validate_resample_call_length --check)

# What a screen inside a program takes of a push, and what the program notices
# of a terminal that is stuck (live-view.md). It makes its own terminal.
add_executable(validate_console_cost
               ${CMAKE_CURRENT_SOURCE_DIR}/console_cost.c)
target_include_directories(validate_console_cost
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/src/dp_live
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_link_libraries(validate_console_cost PRIVATE doppler_console_static
                                                    doppler_lib_static
                                                    ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_console_cost PRIVATE -O3)
add_test(NAME validate_console_cost
         COMMAND validate_console_cost --check)

# The sync word search's false alarms and its place, against the closed form
# and against the search without a span.
add_executable(validate_syncword_verify
               ${CMAKE_CURRENT_SOURCE_DIR}/syncword_verify.c)
target_include_directories(validate_syncword_verify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_syncword_verify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_syncword_verify PRIVATE -O3)
add_test(NAME validate_syncword_verify
         COMMAND validate_syncword_verify --check)

add_executable(validate_mpsk_diff_penalty
               ${CMAKE_CURRENT_SOURCE_DIR}/mpsk_diff_penalty.c)
target_include_directories(validate_mpsk_diff_penalty
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(validate_mpsk_diff_penalty PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_mpsk_diff_penalty PRIVATE -O3 -funroll-loops)
add_test(NAME validate_mpsk_diff_penalty
         COMMAND validate_mpsk_diff_penalty --check)

add_executable(validate_loop_filter_noise_bw
               ${CMAKE_CURRENT_SOURCE_DIR}/loop_filter_noise_bw.c)
target_include_directories(validate_loop_filter_noise_bw
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(validate_loop_filter_noise_bw PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
# -ffp-contract=off: the measurement IS an accumulated integrator, so a fused
# multiply-add inside dp_loop_filter_step moves the last bits of a sum taken over
# hundreds of thousands of updates. The 1% gate is nowhere near that
# sensitive, but the printed table is compared across machines.
dp_gnu_compile_options(validate_loop_filter_noise_bw PRIVATE
                        -O3 -funroll-loops -fno-fast-math -ffp-contract=off)
add_test(NAME validate_loop_filter_noise_bw
         COMMAND validate_loop_filter_noise_bw --check)

# What the third-order state filter delivers: its bandwidth by impulse, by the
# exact function and by noise, its stable-gain envelope against bn*t and the
# detector's delay, its transients against the second-order loop. --check is
# the regression subset; the full sweep is run on purpose.
add_executable(validate_state_filter_loop
               ${CMAKE_CURRENT_SOURCE_DIR}/state_filter_loop.c)
target_include_directories(validate_state_filter_loop
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_state_filter_loop PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
# -ffp-contract=off: the measurement IS an accumulated integrator, as in
# loop_filter_noise_bw.
dp_gnu_compile_options(validate_state_filter_loop PRIVATE
                        -O3 -funroll-loops -fno-fast-math -ffp-contract=off)
add_test(NAME validate_state_filter_loop
         COMMAND validate_state_filter_loop --check)

# What choosing the third-order loop's gains another way would buy: the delay
# of an averaging detector, three ways to place the poles, the frontier of
# steady error against the lower gain edge, and a leak on the rate. The whole
# run takes about a second, so --check only names it.
add_executable(validate_state_filter_design
               ${CMAKE_CURRENT_SOURCE_DIR}/state_filter_design.c)
target_include_directories(validate_state_filter_design
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_state_filter_design PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
# -ffp-contract=off: an accumulated integrator, as in state_filter_loop.
dp_gnu_compile_options(validate_state_filter_design PRIVATE
                        -O3 -funroll-loops -fno-fast-math -ffp-contract=off)
add_test(NAME validate_state_filter_design
         COMMAND validate_state_filter_design --check)

# What the Kalman flavor of the third-order loop delivers: its steady-state
# gains against the fixed-gain flavor's, its own stability edges and bound, the
# plain covariance update against a wider reference, and what a larger start
# does through a detector's slope and delay. --check is the regression subset;
# the full sweep (and --csv DIR, for the report) is run on purpose.
add_executable(validate_state_filter_kalman_loop
               ${CMAKE_CURRENT_SOURCE_DIR}/state_filter_kalman_loop.c)
target_include_directories(validate_state_filter_kalman_loop
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_state_filter_kalman_loop PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_state_filter_kalman_loop PRIVATE
                        -O3 -funroll-loops -fno-fast-math -ffp-contract=off)
add_test(NAME validate_state_filter_kalman_loop
         COMMAND validate_state_filter_kalman_loop --check)

# The end-to-end receiver run: a NAMED frame (native/tests/dp_frame_test.h)
# through wfm_synth, through MpskReceiver, scored into ber + snr + frame_meter
# so BER, EVM, M2M4 and FER come out of one record. It is the first FER
# measured on a receiver rather than on synthetic outcomes, and the first place
# dp_ber_marker_t's `period` is fed by an actual periodic sync word -- until
# wfm_frame there was nothing in the tree that could emit one outside DSSS.
# The four NDA carrier taps, ranked by how much of a KNOWN offset each one
# removes. Nothing exercised any tap but STROBE before this harness, and the
# obvious zero-offset experiment ranks them backwards (a loop that never
# steers reports a perfect error) -- see the file docstring.
add_executable(validate_rx_battery
               ${CMAKE_CURRENT_SOURCE_DIR}/rx_battery.c)
target_include_directories(validate_rx_battery
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_rx_battery PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_rx_battery PRIVATE -O3 -funroll-loops)
add_test(NAME validate_rx_battery
         COMMAND validate_rx_battery --check)

# The receiver under a COUPLED Doppler ramp across a data onset -- the
# continuous flavor's own scenario (NRZ BPSK, modulation off then dense), which
# neither rx_battery (RRC, dense throughout) nor the retired tap sweep (NRZ, noiseless, no
# dynamics) covers. Writes a dp_tlm capture per tap with --out, so the report
# plots the dynamics instead of restating a table.
add_executable(validate_rx_dynamics
               ${CMAKE_CURRENT_SOURCE_DIR}/rx_dynamics.c)
target_include_directories(validate_rx_dynamics
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
# Threads::Threads explicitly: dp_tlm_capture's writer thread is a pthread
# user (dp_parallel.h, behind the validators below, is another), and
# doppler_lib_static aggregates them as OBJECT sources, which carry no usage
# requirement to propagate. On glibc >=
# 2.34 pthread_create lives in libc proper so this links by accident; the
# glibc 2.28 gate is where the missing -lpthread actually shows up.
target_link_libraries(validate_rx_dynamics PRIVATE doppler_lib_static
                                                   Threads::Threads ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_rx_dynamics PRIVATE -O3 -funroll-loops)
add_test(NAME validate_rx_dynamics
         COMMAND validate_rx_dynamics --check)


# conv_certify has no `--check` and registers no CTest, and that is the
# design rather than an omission: it MEASURES and the limits are asserted in
# src/doppler/tests/validation/conv/, by the same Report machinery every other
# certified object uses. Two places deciding what an acceptable BER is would
# be two envelopes. `make validate-c` still runs it (it discovers harnesses
# from git, so this needs no registration), and `make build` builds it, which
# is what the Python limits test depends on.
add_executable(validate_conv_certify
               ${CMAKE_CURRENT_SOURCE_DIR}/conv_certify.c)
target_include_directories(validate_conv_certify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(validate_conv_certify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_conv_certify PRIVATE -O3 -funroll-loops)

# rs_certify is conv_certify's shape, for the same reason: it MEASURES, and
# the limits are asserted in src/doppler/tests/validation/rs/. No `--check`,
# no CTest. It reaches native/tests for dp_rng_test.h — the error PATTERNS the
# sphere sweep places are the experiment's independent variable, not a signal,
# and it places them with the generator test_rs_core.c places them with.
add_executable(validate_rs_certify
               ${CMAKE_CURRENT_SOURCE_DIR}/rs_certify.c)
target_include_directories(validate_rs_certify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_rs_certify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_rs_certify PRIVATE -O3 -funroll-loops)

# framer_certify is the fourth, and the first for a FACE of an object that is
# certified elsewhere: the framed face of the ring (buffer.h) has no Python
# binding, so its claims are measured here and rendered and asserted by
# src/doppler/tests/validation/framer/. No `--check`, no CTest, for the reason
# conv_certify gives; it reaches native/tests for dp_rng_test.h, whose seeded
# generator draws the random partitions.
add_executable(validate_framer_certify
               ${CMAKE_CURRENT_SOURCE_DIR}/framer_certify.c)
target_include_directories(validate_framer_certify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_framer_certify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_framer_certify PRIVATE -O3 -funroll-loops)

# spectrogram_certify measures the Spectrogram's C header claims at scale (its
# Python face is generated over the same C), and the characterization's U5
# (the dB floor, docs/design/spectrogram-measurements.md §5.4). The
# validator that renders and asserts them is
# src/doppler/spectral/tests/validation/spectrogram/validate.py. No `--check`, no
# CTest, for the reason conv_certify gives; it reaches native/tests for
# dp_rng_test.h's seeded complex Gaussian.
add_executable(validate_spectrogram_certify
               ${CMAKE_CURRENT_SOURCE_DIR}/spectrogram_certify.c)
target_include_directories(validate_spectrogram_certify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_spectrogram_certify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_spectrogram_certify PRIVATE -O3 -funroll-loops)

# power_to_db_sweep is dp_power_to_db_f32's exhaustive bound (#2094): every
# positive finite float32 against double 10*log10, and every negative one
# against the floor. Its sampled tier is in test_spectral_core.c, in
# `make test`; this whole set is a CTest so the label loop below makes it a
# `sweep`, which `make test-sweep` runs and `make test` leaves out. It reaches
# native/tests for dp_power_to_db_test.h, the measurement both tiers share.
add_executable(validate_power_to_db_sweep
               ${CMAKE_CURRENT_SOURCE_DIR}/power_to_db_sweep.c)
target_include_directories(validate_power_to_db_sweep
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_power_to_db_sweep PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME validate_power_to_db_sweep COMMAND validate_power_to_db_sweep)

# ccsds_tm_certify is the third of the C-only certifications, and measures the
# three things this component adds ON TOP of the code it configures: the
# interleaver's burst tolerance, the sync marker as a detector, and the
# spectrum B-6 demoted the legacy randomiser over. No `--check`, no CTest --
# the limits are asserted in src/doppler/tests/validation/ccsds_tm/.
add_executable(validate_ccsds_tm_certify
               ${CMAKE_CURRENT_SOURCE_DIR}/ccsds_tm_certify.c)
target_include_directories(validate_ccsds_tm_certify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ccsds_tm_certify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ccsds_tm_certify PRIVATE -O3 -funroll-loops)

add_executable(validate_rx_coding_gain
               ${CMAKE_CURRENT_SOURCE_DIR}/rx_coding_gain.c)
target_include_directories(validate_rx_coding_gain
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_rx_coding_gain PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_rx_coding_gain PRIVATE -O3 -funroll-loops)
add_test(NAME validate_rx_coding_gain
         COMMAND validate_rx_coding_gain --check)

add_executable(validate_rx_frame_fer
               ${CMAKE_CURRENT_SOURCE_DIR}/rx_frame_fer.c)
target_include_directories(validate_rx_frame_fer
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_rx_frame_fer PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_rx_frame_fer PRIVATE -O3 -funroll-loops)
add_test(NAME validate_rx_frame_fer
         COMMAND validate_rx_frame_fer --check)

# dp_rx_test.h's per-frame scorer on records whose faults are known. Here
# because it links what the harnesses that use it link.
add_executable(test_dp_rx ${CMAKE_SOURCE_DIR}/native/tests/test_dp_rx.c)
target_include_directories(test_dp_rx
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_dp_rx PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME test_dp_rx COMMAND test_dp_rx)

add_executable(validate_interleave_burst_gain
               ${CMAKE_CURRENT_SOURCE_DIR}/interleave_burst_gain.c)
target_include_directories(validate_interleave_burst_gain
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_interleave_burst_gain PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_interleave_burst_gain PRIVATE -O3)
add_test(NAME validate_interleave_burst_gain
         COMMAND validate_interleave_burst_gain --check)

# A CCSDS 231.0-B-4 BCH codeword through noise, against the rate worked out from
# the bit error rate.
add_executable(validate_bch_codec_codeword_rate
               ${CMAKE_CURRENT_SOURCE_DIR}/bch_codec_codeword_rate.c)
target_include_directories(validate_bch_codec_codeword_rate
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_bch_codec_codeword_rate PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_bch_codec_codeword_rate PRIVATE -O3)
add_test(NAME validate_bch_codec_codeword_rate
         COMMAND validate_bch_codec_codeword_rate --check)

# Frames out of noisy bits: how many are lost, how many are false, and how low
# the reader's own rate is, against the rates worked out from the bit errors.
add_executable(validate_frame_reader_rates
               ${CMAKE_CURRENT_SOURCE_DIR}/frame_reader_rates.c)
target_include_directories(validate_frame_reader_rates
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_frame_reader_rates PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_frame_reader_rates PRIVATE -O3)
add_test(NAME validate_frame_reader_rates
         COMMAND validate_frame_reader_rates --check)

add_executable(validate_wfm_follow_keepup
               ${CMAKE_CURRENT_SOURCE_DIR}/wfm_follow_keepup.c)
target_include_directories(validate_wfm_follow_keepup
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_wfm_follow_keepup PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME validate_wfm_follow_keepup
         COMMAND validate_wfm_follow_keepup --check)

# ── Labels: which of these a SANITIZER suite should re-run ───────────────────
#
# Every entry above registers the harness's `--check` SPOT CHECK, never its
# full sweep -- the sweep is `make validate-c`, run when an object changes.
# That contract is right and is not what costs anything.
#
# What costs is re-running the spot check under instrumentation. These are
# Monte Carlo batteries over the DSP kernels, so a sanitizer's per-access
# shadow-memory work lands on the hottest possible loop. Measured on one CI
# run (33132488070), the 23 validators against each leg's whole ctest time:
#
#   ASan    198.2s of 247.9s   80%
#   UBSan   216.8s of 270.7s   80%
#   TSan    751.5s of 834.8s   90%     (validate_rx_coding_gain alone: 258s)
#
# The same two harnesses cost 4.4s and 3.3s in an ordinary optimised build,
# so this is a ~60x instrumentation tax, not an oversized subset.
#
# wfmgen's own certification: the C leg of the four-API byte-identity claim.
# Renders canonical scenes through the STRUCT API and writes raw cf32 for
# validate.py to hash and compare against the CLI and the Python composer.
# Added ABOVE the label loop below so it inherits `sweep` like every other
# validator -- it is cheap, but the loop enumerates rather than lists, and
# sitting below it would silently opt out.
add_executable(validate_wfmgen_certify
               ${CMAKE_CURRENT_SOURCE_DIR}/wfmgen_certify.c)
target_include_directories(validate_wfmgen_certify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(validate_wfmgen_certify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME validate_wfmgen_certify COMMAND validate_wfmgen_certify --check)

# The Field parser's corpus (phase 7): generated, mutated and edge text
# through the one reader and writer of the grammar, with the recorded seed.
# The full corpus is `make validate-c`; `--check` is 1% of it, a few ms.
add_executable(validate_wfm_field_explore
               ${CMAKE_CURRENT_SOURCE_DIR}/wfm_field_explore.c)
target_include_directories(validate_wfm_field_explore
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_wfm_field_explore PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME validate_wfm_field_explore
         COMMAND validate_wfm_field_explore --check)

# One emitter on the acquisition engine's own surface: the sidelobe floor
# per tile distance and the CFAR reference it sets -- the number the
# continuous async-DSSS design forks on (docs/design/acq-surface.md §8;
# docs/design/async-dsss-receiver-measurements.md §12.2). Reads the
# engine's mag_buf after a single-look dwell.
add_executable(validate_acq_emitter_floor
               ${CMAKE_CURRENT_SOURCE_DIR}/acq_emitter_floor.c)
target_include_directories(validate_acq_emitter_floor
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_acq_emitter_floor PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_acq_emitter_floor PRIVATE -O3 -funroll-loops)
add_test(NAME validate_acq_emitter_floor
         COMMAND validate_acq_emitter_floor --check)

add_executable(validate_acq_block_coherent
               ${CMAKE_CURRENT_SOURCE_DIR}/acq_block_coherent.c)
target_include_directories(validate_acq_block_coherent
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_acq_block_coherent PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_acq_block_coherent PRIVATE -O3 -funroll-loops)
add_test(NAME validate_acq_block_coherent
         COMMAND validate_acq_block_coherent --check)

# The tracking receiver's release: samples from switch-off, fade and phase
# step to each lock flag dropping, and the per-block miss rate while on
# (docs/design/async-dsss-receiver.md §10;
# docs/design/async-dsss-receiver-measurements.md §12.3). The emitter is the
# shipped continuous-DSSS synth and the noise the shipped awgn; native/tests
# is reached for dp_test.h's assertions only.
add_executable(validate_async_dsss_receiver_release
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_release.c)
target_include_directories(validate_async_dsss_receiver_release
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_release
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_release
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_receiver_release
         COMMAND validate_async_dsss_receiver_release --check)

# How steep a Doppler rate the receiver's second-order carrier loop holds: at
# the limit create() takes, past it, and the slope of the detector the limit
# rests on, one draw a cell. `hold` and `slope` are the sweeps.
add_executable(validate_async_dsss_receiver_rate
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_rate.c)
target_include_directories(validate_async_dsss_receiver_rate
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_rate
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_rate
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_receiver_rate
         COMMAND validate_async_dsss_receiver_rate --check)

# Symbol lock through a signal's life at the parallel receivers' operating
# point, 3.069 Mcps with the receiver's own search over +/-1/T_E: arrival to
# tracking and to symbol lock, and lock through a dropout and after a loss
# (docs/design/async-dsss-receiver.md §6). The emitter is the shipped
# continuous-DSSS synth with the harness's own data bits, so every event is
# measured mid-data; the noise the shipped awgn. `--emit` is the record's
# data (docs/design/async-dsss-receiver-measurements/).
add_executable(validate_async_dsss_receiver_lock
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_lock.c)
target_include_directories(validate_async_dsss_receiver_lock
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_lock
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_lock
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_receiver_lock
         COMMAND validate_async_dsss_receiver_lock --check)
# `--telemetry DIR`: three receivers through a signal's whole life (arrival,
# three fades, departure), each captured from the receiver's own probes for
# scripts/plot_capture.py. Under a second; run here so the stories, their
# checks and the probes they read cannot rot unseen. `--check` removes a
# passing story's capture, so the run leaves nothing behind.
add_test(NAME validate_async_dsss_receiver_lock_telemetry
         COMMAND validate_async_dsss_receiver_lock --telemetry
                 ${CMAKE_CURRENT_BINARY_DIR} --check)

# From the hand-over to a link that holds, at the 415.1-B-1 point: the use
# case's grid on the use-case scene (native/tests/dp_air_test.h), 60 s draws.
# The spot check runs the contract's cells (2.8 GHz, 10 dB, static, both
# carrier windows, one 20 s draw each) and gates that each link works --
# sustained lock, no change of either flag over the data, not a false lock --
# aligns without a slip up to the end marker (about 0.2 s before the end;
# a symbol slip after it is not verified, #3294), and errs under the bound
# 3 dB lower; the 4 and 5 dB
# floor is printed with its intervals and not claimed.
add_executable(validate_async_dsss_receiver_pullin
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_pullin.c)
target_include_directories(validate_async_dsss_receiver_pullin
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_pullin
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_pullin
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_receiver_pullin
         COMMAND validate_async_dsss_receiver_pullin --check)

# The payload-bit BER trial of PLAN_dttl_ber_5s.md (rev 2): one trial per
# call, the per-frame record on stdout. Built beside the pull-in it shares
# its scene and receiver helpers with.
add_executable(validate_payload_ber_trial
               ${CMAKE_CURRENT_SOURCE_DIR}/payload_ber_trial.c)
target_include_directories(validate_payload_ber_trial
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(validate_payload_ber_trial
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_payload_ber_trial
                       PRIVATE -O3 -funroll-loops)

# Every trial below passes --start-on-edge: each is one seed's own case (an
# output to drop, a polarity at lock, a declaration's time), chosen with the
# signal starting on a symbol edge (doppler#4047). A sweep of trials draws it.
#
# The mapping proof as a gate (plan §4), noiseless at 10 dB: the clean
# mapping must score zero errors and move no frame's lag. The frames-delivered
# meter's failing case: one output dropped mid-payload of seed 980004's
# second scored frame (output 13400, about halfway through its 8,419
# symbols) loses that frame, and the flywheel delivers the next. A late
# slip, about 85 % through the same payload (output 16544, 554 errors
# against its k(n) of 11), loses it too: a fixed fraction of the payload
# would have called it delivered. The provenance variables
# are set for the test, never for a citable row.
#
# The genie (docs/design/payload-ber-genie.md) rides on the noiseless pins
# at both carriers: every decision right and its quadrature under
# PBT_GENIE_TOL of its mean (--assert-genie-clean). Its failing cases: the
# chip read one late, the carrier conjugated, the carrier off by 0.01
# cycle (errors 0, quadrature 0.063). The timing-error meter's zero rides
# on the same run (--assert-timing-rms): noiseless, the strobes sit at
# mid-symbol within 0.002 symbol rms. Its failing cases: the on-time
# reference one bank sample late, and the half not taken off.
add_test(NAME payload_ber_mapping_clean
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 970000
                 --start-on-edge
                 --esn0 10 --noiseless --assert-clean --assert-genie-clean
                 --assert-timing-rms 0.002
                 --assert-found 1)
add_test(NAME payload_ber_mapping_slip
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --noiseless --slip 13400
                 --assert-lost 1
                 --assert-found 3 --assert-fecf-failed 1)
add_test(NAME payload_ber_mapping_late_slip
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --noiseless --slip 16544
                 --assert-lost 1)
# The receiver resolves its own polarity (the code-only reference), so a
# frame that starts after its declaration is read as delivered and one that
# starts before it is read in either polarity, as a deframer searching both
# would. Seed 980004 starts inverted (its agreement at lock is negative,
# asserted) and declares at 0.59 s, before T0: its scored frame is read
# upright and delivered. The failing case is an orientation taken at lock,
# which loses it. The same trial with the reference off never declares:
# its frame is read before the declaration (asserted), inverted, and
# delivered only in either polarity; read upright, it is lost. A frame whose
# start sequence precedes a late declaration did not occur in seeds
# 980000-980030 at 10 dB: the receiver declares in the first scored
# frame's own gap.
# The alignment (doppler#3978): a frame's lag is detected on its own symbols
# or refused, never the best of a set. A frame with no lag of its own or its
# neighbors' is read where the finder put it, and --assert-by-finder counts
# those: each is a frame the detection refused. On seed 980004 its 8,000-bit frame is
# outputs 9197 to 17615:
#   a slip of 10 symbols in its gap, and one of 300, past the search's own
#   half-width: the lag is detected. The prediction moves with the outputs;
#   most of the frame missing: refused, the finder has no place for it
#   either, and the other two are read;
#   a prediction 40 symbols off: detected, and refused by its time. The
#   finder uses no prediction, so it reads all three;
#   bits nobody sent as the truth: every detection refused. The finder's
#   places read half wrong against them, and every frame is lost;
#   random decisions: neither has a place, and every frame stays refused.
# The finder (dp_s415_find_frame()) reads the decisions alone, on the same
# records: --assert-found counts the frames it puts where the truth has them,
# --assert-missed the one that is mostly gone, --assert-fecf-failed the one a
# slip breaks after its opening, and against a truth nobody sent every frame it
# finds is --assert-misplaced. So is one frame of the 300-symbol slip: that is
# more than its 275-symbol gap, so its opening would start inside the frame
# before, which the finder has already read. It is lost, though its bits read
# clean at the place the truth gives. A slip of 10 in the gap costs nothing.
add_test(NAME payload_ber_align_slip
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --noiseless --slip 9300 --slip-len 10
                 --assert-lost 0 --assert-unaligned 0
                 --assert-found 3 --assert-misplaced 0)
add_test(NAME payload_ber_align_long_slip
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --noiseless --slip 9210 --slip-len 300
                 --assert-lost 1 --assert-unaligned 0
                 --assert-found 2 --assert-misplaced 1)
add_test(NAME payload_ber_align_missing
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --noiseless --slip 9300 --slip-len 8200
                 --assert-lost 1 --assert-unaligned 1
                 --assert-by-finder 0
                 --assert-found 2 --assert-missed 1)
add_test(NAME payload_ber_align_off_time
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --noiseless --pred-off 40
                 --assert-lost 0 --assert-unaligned 0
                 --assert-by-finder 3)
add_test(NAME payload_ber_align_other_data
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --noiseless --other-data
                 --assert-lost 3 --assert-unaligned 0
                 --assert-by-finder 3 --assert-misplaced 3)
# A frame too short to be detected, seed 980040's of 112 bits: read at the
# lag its neighbors share, and delivered. The failing case drops one output
# inside it (22959), so the neighbors differ. It is read where the finder
# put it, and lost: its bits after the slip are wrong.
add_test(NAME payload_ber_align_between
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980040
                 --esn0 10 --secs 10 --assert-between 1
                 --assert-lost 0 --assert-unaligned 0
                 --assert-found 5 --assert-misplaced 0)
# Seed 980050 at 2.8 GHz: the 96-bit frame lies between a frame that began
# before the lock, detected at its end alone, and one after the declaration,
# which turned the outputs over. Its neighbors' lag is still one.
add_test(NAME payload_ber_align_between_declared
         COMMAND validate_payload_ber_trial --fc 2.8 --seed 980050
                 --esn0 4 --secs 5 --assert-between 1
                 --assert-lost 0 --assert-unaligned 0
                 --assert-found 3)
add_test(NAME payload_ber_align_between_slip
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980040
                 --esn0 10 --secs 10 --slip 22959 --assert-between 0
                 --assert-lost 1 --assert-unaligned 0
                 --assert-by-finder 1)
# Seed 980003's 144-bit frame has no detected lag, and no frame before it in
# the trial has one to share. The finder places it, and it is delivered.
add_test(NAME payload_ber_align_by_finder
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980003
                 --esn0 4 --secs 10 --assert-by-finder 1
                 --assert-lost 0 --assert-unaligned 0
                 --assert-found 5 --assert-misplaced 0)
# Seed 980014's second frame opens before the lock and reads right after it,
# 92 errors, within its bound. No receiver finds a frame whose opening it
# missed, so it is lost.
add_test(NAME payload_ber_align_early
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980014
                 --esn0 4 --secs 10 --assert-early 1
                 --assert-lost 1 --assert-unaligned 0)
add_test(NAME payload_ber_align_random_out
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --noiseless --random-out
                 --assert-by-finder 0 --assert-lost 3 --assert-unaligned 3
                 --assert-missed 3)
add_test(NAME payload_ber_polarity_declared
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 4 --noiseless --assert-inverted-at-lock
                 --assert-lost 0)
add_test(NAME payload_ber_polarity_pre_decl
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 4 --noiseless --no-reference
                 --assert-inverted-at-lock --assert-pre-decl 1
                 --assert-lost 0)
# Seed 980021 at 2.8 GHz starts inverted and declares upright 0.47 s later,
# so its outputs change sense inside the record. Each frame's lag is detected
# on its own symbols, so the change costs none of them.
add_test(NAME payload_ber_polarity_window
         COMMAND validate_payload_ber_trial --fc 2.8 --seed 980021 --esn0 10
                 --start-on-edge
                 --secs 5 --noiseless --assert-inverted-at-lock
                 --assert-lost 0 --assert-genie-clean)
# The recovery gates (plan §3, amendment D), on the four verdicts:
# slipped (any whole-symbol slip in a scored period, from the strobe trace),
# destroyed (the rest of the TC frames over the sound bound), degraded (the
# first N symbols over 1.5 times the rest), else recovered. The timing loop
# is pushed 0.2 symbol during each gap. With the period's acquisition
# sequence the dot pattern pulls it back: recovered. The same trial with
# the sequence sent as zeros (--no-acq) is the failing case: it does not
# recover, by degrading or by slipping.
# Measured on seeds 980003-980007: at 0.2 symbol all five recover with the
# dot pattern and all five degrade without it; seed 980004 reads 0.75 and
# 2.10, first N over rest.
#
# The same run holds the genie's band loss at 2.2 GHz
# (--assert-genie-loss): its mean^2 / (2 sd^2) within 3 sigma of the
# band's own loss, 20 log10 (1 / rho) with rho from this seed noiseless,
# 0.957610 (0.376 dB; the trial's "genie:" line with --noiseless added).
# The gap kick moves the receiver, not the genie. Measured: 0.353 dB,
# sigma 0.035 dB. The failing case: the emitter 0.83 dB under its stated
# C/N0, the noise amplitude 1.1 times what the Es/N0 says.
add_test(NAME payload_ber_recovery
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 4 --secs 20 --gap-kick 0.2
                 --assert-verdict recovered --assert-genie-loss 0.376)
add_test(NAME payload_ber_gap_kick
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 4 --secs 20 --gap-kick 0.2 --no-acq
                 --assert-not-recovered)
# The slip count's pin: one period's gap pushed a whole symbol reads as one
# slip, and the same trial undisturbed as none. 10 dB, so no slip of the
# loop's own can enter the count. A slip in the gap costs no frame: the
# meter delivers every one.
add_test(NAME payload_ber_slip_count
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --gap-kick 1 --kick-periods 1
                 --assert-slips 1 --assert-lost 0)
add_test(NAME payload_ber_slip_none
         COMMAND validate_payload_ber_trial --fc 2.2 --seed 980004
                 --start-on-edge
                 --esn0 10 --secs 10 --assert-slips 0)
# The genie's band loss at 2.8 GHz, as at 2.2 GHz in payload_ber_recovery:
# rho noiseless on this seed 0.919229 (0.731 dB); measured 0.775 dB, sigma
# 0.080 dB. Seed 980045 gives the most complete frames of 980000-980047 in
# 5 s (8,672 bits). The same run holds the interpolated genie to the
# per-sample one (--genie-check): one decision on every symbol, the sums
# within PBT_GENIE_TOL. Its failing case: the chip count's slope across
# the block dropped.
add_test(NAME payload_ber_genie_band
         COMMAND validate_payload_ber_trial --fc 2.8 --seed 980045
                 --start-on-edge
                 --esn0 4 --secs 5 --genie-check --assert-genie-loss 0.731)
set_tests_properties(payload_ber_mapping_clean payload_ber_mapping_slip
                     payload_ber_mapping_late_slip
                     payload_ber_align_slip payload_ber_align_long_slip
                     payload_ber_align_missing payload_ber_align_off_time
                     payload_ber_align_other_data payload_ber_align_between
                     payload_ber_align_between_declared
                     payload_ber_align_between_slip
                     payload_ber_align_by_finder payload_ber_align_random_out
                     payload_ber_align_early
                     payload_ber_polarity_declared
                     payload_ber_polarity_pre_decl
                     payload_ber_polarity_window
                     payload_ber_recovery payload_ber_gap_kick
                     payload_ber_slip_count payload_ber_slip_none
                     payload_ber_genie_band
    PROPERTIES ENVIRONMENT "LT_HARNESS_SHA=ctest;LT_BUILD_SHA=ctest;LT_HOST=ctest")
# --tlm-trace files every telemetry record and must not change the trial: the
# CSV rows and the --tau-trace file are byte-identical with it on and off, and
# the capture drops none (payload_ber_tlm_trace_check.cmake).
add_test(NAME payload_ber_tlm_trace
         COMMAND ${CMAKE_COMMAND}
                 -DBIN=$<TARGET_FILE:validate_payload_ber_trial>
                 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/payload_ber_tlm_trace
                 -P ${CMAKE_SOURCE_DIR}/native/validation/payload_ber_tlm_trace_check.cmake)
# The trial's scratch directory: the working directory the test runs in, so
# the leak check walks what the test wrote and nothing else.
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/payload_ber_tlm_trace)
set_tests_properties(payload_ber_tlm_trace PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/payload_ber_tlm_trace
    ENVIRONMENT "LT_HARNESS_SHA=ctest;LT_BUILD_SHA=ctest;LT_HOST=ctest")

# `--telemetry DIR --draw ...`: one draw's capture, the receiver's probes
# with the scene's truth beside them and the lock rules, the report's
# figures' source. A short window of a 2 s draw, so the capture path and
# the probes it reads cannot rot; `--check` removes the passing capture.
add_test(NAME validate_async_dsss_receiver_pullin_telemetry
         COMMAND validate_async_dsss_receiver_pullin --telemetry
                 ${CMAKE_CURRENT_BINARY_DIR} --draw 2.8,10,0,1 --secs 2
                 --from 1 --to 1.2 --check)

# The pool's ghosts at the 415.1-B-1 point: a forced sidelobe ghost at k
# lattice steps (released at k = 2, never at k = 0), a distinct emitter on a
# stronger one's carrier (never released; and how often the rule with
# k = 0 admitted would have), and the ghosts the pool takes on its own. The
# spot check: 2.8 GHz, k = 0 and 2, B at 38.8 and 50 dB-Hz, one draw each.
add_executable(validate_async_dsss_pool_ghosts
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_pool_ghosts.c)
target_include_directories(validate_async_dsss_pool_ghosts
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_pool_ghosts
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_pool_ghosts
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_pool_ghosts
         COMMAND validate_async_dsss_pool_ghosts --check)

# Twelve satellite passes over a pool of ten at the 415.1-B-1 point, scored
# against the truth (docs/design/pool-constellation-scene.md). A report: a
# whole scene is run by hand. The spot check holds the instrument only, the
# schedule, the render at any thread count and the scorer's controls.
add_executable(validate_async_dsss_pool_scene
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_pool_scene.c)
target_include_directories(validate_async_dsss_pool_scene
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_pool_scene
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_pool_scene
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_pool_scene
         COMMAND validate_async_dsss_pool_scene --check)

# How often two satellites of a real constellation meet in code phase at one
# station, from the two tables of data/ (scripts/starlink_orbits.py makes them)
# and no signal. The spot check: two days of passes against who is above the
# mask, the closed-form mean, and a small-step walk of the code phases.
add_executable(validate_async_dsss_pool_constellation
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_pool_constellation.c)
target_include_directories(validate_async_dsss_pool_constellation
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_pool_constellation
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_pool_constellation
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_pool_constellation
         COMMAND validate_async_dsss_pool_constellation --check)
foreach(t validate_async_dsss_pool_scene validate_async_dsss_pool_constellation)
  target_compile_definitions(
    ${t} PRIVATE CC_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
endforeach()

# The refine at the 415.1-B-1 point: its per-dwell false-alarm rate on
# noise against the design (one test an estimator, refine_sequential
# false: pfa each, 2 pfa the hand-over taking either), and the hand-over
# error of what it hands over and of each estimator on the same dwell. The
# spot check: 2.8 GHz, 300 noise dwells and the static 7 dB grid at one
# noise seed; gated that no dwell sticks and no rate is shown over its
# design.
add_executable(validate_async_dsss_receiver_refine
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_refine.c)
target_include_directories(validate_async_dsss_receiver_refine
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_refine
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_refine
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_receiver_refine
         COMMAND validate_async_dsss_receiver_refine --check)
# The fine estimate on the receiver's own search hits at the 4 dB floor
# (#4006): right on every one, and a range of seeds the same test must
# reject.
add_test(NAME validate_async_dsss_receiver_refine_hits
         COMMAND validate_async_dsss_receiver_refine --hits --check)

# How old the phase is that the receiver's carrier loop steers on, read off
# the built receiver with that loop frozen: 0.5 to 2.25 updates, by where the
# code period closes in the block and how far the look-back went. And that the
# loop is the same however a caller cuts the input. The spot check is four code phases at
# 2.8 GHz.
add_executable(validate_async_dsss_receiver_delay
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_delay.c)
target_include_directories(validate_async_dsss_receiver_delay
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_delay
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_delay PRIVATE -O3)
add_test(NAME validate_async_dsss_receiver_delay
         COMMAND validate_async_dsss_receiver_delay --check)

add_executable(validate_async_dsss_receiver_loss_frames
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_loss_frames.c)
target_include_directories(validate_async_dsss_receiver_loss_frames
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_loss_frames
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_loss_frames PRIVATE -O3)
add_test(NAME validate_async_dsss_receiver_loss_frames
         COMMAND validate_async_dsss_receiver_loss_frames --check)

# How far below a stronger emitter a weaker one is still taken, the weak
# one at the specification's floor and the strong one up to 20 dB above it,
# one epoch deep and on the deep frame (docs/design/async-dsss-receiver.md
# §7.2). The spot check runs D = 1 at 10 and 20 dB and gates that no
# sidelobe is ever taken, that rank 1 never takes the stronger emitter from
# 4 dB apart, and that the weak emitter is taken in every valid stream at
# 10 dB (at 20 dB it is measured, not gated); the sweep is the near-far table.
add_executable(validate_async_dsss_near_far
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_near_far.c)
target_include_directories(validate_async_dsss_near_far
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_near_far
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_near_far
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_near_far
         COMMAND validate_async_dsss_near_far --check)

# The same receiver's bit error rate against the BPSK bound, as an
# implementation loss in dB, on the same stimulus
# (async_dsss_receiver_common.h). `--emit` is the record's data
# (src/doppler/dsss/tests/validation/async_dsss_receiver/).
add_executable(validate_async_dsss_receiver_ber
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_ber.c)
target_include_directories(validate_async_dsss_receiver_ber
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_ber
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_ber
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_receiver_ber
         COMMAND validate_async_dsss_receiver_ber --check)

# Where the receiver's implementation loss goes, stage by stage, at known
# truth on the specification stimulus: the ideal despread, the cut into the Dll's
# partials, the shipped Dll held at truth, the RateConverter and the
# demodulator (docs/design/async-dsss-receiver.md §3.3; doppler#2495). The
# spot check gates the Dll's partials against the ideal ones; the sweep adds the
# K curve and the whole receiver on the same bursts.
add_executable(validate_async_dsss_receiver_loss
               ${CMAKE_CURRENT_SOURCE_DIR}/async_dsss_receiver_loss.c)
target_include_directories(validate_async_dsss_receiver_loss
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_async_dsss_receiver_loss
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_async_dsss_receiver_loss
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_async_dsss_receiver_loss
         COMMAND validate_async_dsss_receiver_loss --check)

# The tracking receiver through the frame's pure-code window: what each lock
# flag does while the symbol clock coasts, the pull-in when the data resumes,
# and whether the release rule ever fires
# (docs/design/async-dsss-receiver-measurements.md §12.9). The emitter is the
# shipped continuous-DSSS synth with its own window, the noise the shipped
# awgn, the receiver the searching flavor;
# native/tests is reached for dp_test.h's assertions only.
add_executable(validate_tracker_through_window
               ${CMAKE_CURRENT_SOURCE_DIR}/tracker_through_window.c)
target_include_directories(validate_tracker_through_window
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_tracker_through_window
                      PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_tracker_through_window
                       PRIVATE -O3 -funroll-loops)
add_test(NAME validate_tracker_through_window
         COMMAND validate_tracker_through_window --check)

# The refine stage's Doppler estimate on its own: its error against the
# seed's offset, the dwell, and the despread stream it estimates on
# (docs/design/async-dsss-receiver.md §4;
# docs/design/async-dsss-receiver-measurements.md §12.10, #1252). The capture
# is the shipped C stimulus at a chosen carrier offset, the receiver the
# searching flavor; native/tests is reached for dp_test.h and dp_dsss_test.h.
add_executable(validate_refine_bias ${CMAKE_CURRENT_SOURCE_DIR}/refine_bias.c)
target_include_directories(validate_refine_bias
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_refine_bias PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_refine_bias PRIVATE -O3 -funroll-loops)
add_test(NAME validate_refine_bias COMMAND validate_refine_bias --check)

# The code loop on the symbol-aided window against the per-epoch look-back:
# jitter, pull-in and the loop gain under a code-rate ramp at the continuous
# async-DSSS operating point (docs/design/async-dsss-receiver.md §3.7;
# docs/design/async-dsss-receiver-measurements.md §12.5).
# The emitter is the shipped continuous-DSSS synth, the noise the shipped
# awgn, the ramp the shipped doppler_channel; native/tests is reached for
# dp_test.h's assertions only.
add_executable(validate_dll_aid_jitter
               ${CMAKE_CURRENT_SOURCE_DIR}/dll_aid_jitter.c)
target_include_directories(validate_dll_aid_jitter
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_dll_aid_jitter PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_dll_aid_jitter PRIVATE -O3 -funroll-loops)
add_test(NAME validate_dll_aid_jitter
         COMMAND validate_dll_aid_jitter --check)

# The peak list on the searcher's surface: two emitters resolved, the
# power-spread knee against the weak emitter alone, and the false-alarm rate
# under the list (docs/design/async-dsss-receiver.md §7.1;
# docs/design/async-dsss-receiver-measurements.md §12.6).
# Emitters from the shipped continuous-DSSS synth, noise from the shipped
# awgn; native/tests is reached for dp_test.h's assertions only.
add_executable(validate_acq_peak_list
               ${CMAKE_CURRENT_SOURCE_DIR}/acq_peak_list.c)
target_include_directories(validate_acq_peak_list
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_acq_peak_list PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_acq_peak_list PRIVATE -O3 -funroll-loops)
add_test(NAME validate_acq_peak_list
         COMMAND validate_acq_peak_list --check)

# What one emitter puts on the continuous engine's surface by the code's
# ambiguity, what a window on either transform would buy, and what the
# engine's peak lists hold: docs/design/acq-surface.md §8, whose tables
# docs/design/acq-surface-measurements/record.py renders from this
# harness's --emit. native/tests for dp_test.h and the shared capture.
add_executable(validate_acq_surface
               ${CMAKE_CURRENT_SOURCE_DIR}/acq_surface.c)
target_include_directories(validate_acq_surface
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_acq_surface PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_acq_surface PRIVATE -O3 -funroll-loops)
add_test(NAME validate_acq_surface
         COMMAND validate_acq_surface --check)

# The Pd a TEMPLATE burst engine delivers against the Pd it predicts
# (doppler#1470): four kinds of repeated preamble at three design points
# each, the correlator report's §2.24 method, with the code as the control
# row. Noise from the
# shipped awgn; native/tests for dp_test.h and dp_rng_test.h only.
add_executable(validate_acq_template_pd
               ${CMAKE_CURRENT_SOURCE_DIR}/acq_template_pd.c)
target_include_directories(validate_acq_template_pd
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_acq_template_pd PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_acq_template_pd PRIVATE -O3 -funroll-loops)
add_test(NAME validate_acq_template_pd
         COMMAND validate_acq_template_pd --check)

# The Pd a burst CAPTURE delivers as its coherent depth grows past half the
# preamble (doppler#1470 phase 5): a dwell that can straddle the preamble's
# edge against the pd_predicted that assumes a whole one.
add_executable(validate_capture_dwell_pd
               ${CMAKE_CURRENT_SOURCE_DIR}/capture_dwell_pd.c)
target_include_directories(validate_capture_dwell_pd
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_capture_dwell_pd PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_capture_dwell_pd PRIVATE -O3 -funroll-loops)
add_test(NAME validate_capture_dwell_pd
         COMMAND validate_capture_dwell_pd --check)

# What Doppler-rate compensation buys a burst CAPTURE and costs in false
# alarms: Pd at each hypothesis count against the capped depth, the worst-case
# rate between two hypotheses, and the per-dwell Pfa, all with Wilson bounds.
add_executable(validate_acq_rate_pd
               ${CMAKE_CURRENT_SOURCE_DIR}/acq_rate_pd.c)
target_include_directories(validate_acq_rate_pd
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
# Threads::Threads: --pfa-check runs its noise rows across dp_parallel.h.
target_link_libraries(validate_acq_rate_pd
                      PRIVATE doppler_lib_static Threads::Threads ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_acq_rate_pd PRIVATE -O3 -funroll-loops)
add_test(NAME validate_acq_rate_pd
         COMMAND validate_acq_rate_pd --check)
# The per-dwell Pfa rows at the dwells that resolve a doubled rate where it
# would cross the target (doppler#2324): the --check run's 10000 dwells
# cannot, which is how a 2x false-alarm rate went unseen (doppler#2218).
add_test(NAME validate_acq_rate_pd_pfa
         COMMAND validate_acq_rate_pd --pfa-check)
# The same parallel rows on two chunks of dwells, each equal to itself run
# alone: what TSan runs of the fan-out (labelled `threaded` below).
add_test(NAME validate_acq_rate_pd_pfa_smoke
         COMMAND validate_acq_rate_pd --pfa-smoke)

# So `sweep` is what a sanitizer suite excludes (`ctest -LE sweep`). The spot
# check still runs on every PR in the ordinary C suite, which is where it is
# cheap and where it was always the point.
#
# The label is applied by ENUMERATING this directory's tests rather than by
# listing names, so a validator added later is covered without anyone
# remembering this block. A new one therefore defaults to "not re-run under
# sanitizers", which is the right default for a numeric sweep.
get_property(_dp_validators DIRECTORY PROPERTY TESTS)
foreach(_dp_v IN LISTS _dp_validators)
  set_tests_properties(${_dp_v} PROPERTIES LABELS sweep)
endforeach()
# The flag check is one 2 s trial and a byte comparison, not a sweep: it
# runs in the default make test, so the loop's sweep label is taken back.
set_tests_properties(payload_ber_tlm_trace PROPERTIES LABELS "")
# So is test_dp_rx: a self-test, and a fast one.
set_tests_properties(test_dp_rx PROPERTIES LABELS "")

# The exceptions, and the reason the label is not simply "validation": a
# validator that starts threads is one TSan can say something about, so it
# is labelled `threaded` INSTEAD of `sweep` and `-LE sweep` keeps it. A test
# with both labels would still be excluded, so a threaded validator whose
# --check is too heavy to instrument gets a short entry of its own.
# - rx_dynamics: dp_tlm_capture's writer thread (see the Threads::Threads
#   note above). It costs 0.34s under TSan.
# - acq_rate_pd_pfa_smoke: --pfa-check's rows fan out across dp_parallel.h,
#   and its 1e5-dwell rows would cost TSan about 60x their 20 s. The smoke
#   run is the same fan-out on two chunks of dwells (doppler#2324, #2328).
set_tests_properties(validate_rx_dynamics validate_acq_rate_pd_pfa_smoke
                     PROPERTIES LABELS threaded)

# What each ordering of a hypothesis bank costs: the full pipeline (every
# hypothesis through the shipped DelayDoppler) against the two exact ways to
# apply a fractional carrier offset, zero-pad then roll and mix per fraction
# (docs/design/corr2d-hypotheses.md §5, rendered by
# docs/design/corr2d-hypotheses-measurements/record.py from --emit). CTest
# runs --check only: the three pipelines agree, serial and pooled.
# native/tests for dp_rng_test.h's generator only.
add_executable(validate_corr2d_hypothesis_order
               ${CMAKE_CURRENT_SOURCE_DIR}/corr2d_hypothesis_order.c)
target_include_directories(validate_corr2d_hypothesis_order
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_corr2d_hypothesis_order PRIVATE doppler_lib_static ${DP_MATH_LIBRARY} Threads::Threads)
dp_gnu_compile_options(validate_corr2d_hypothesis_order PRIVATE -O3 -funroll-loops)
add_test(NAME validate_corr2d_hypothesis_order
         COMMAND validate_corr2d_hypothesis_order --check)

# dp_parallel_rod measures what dp_parallel_for() and dp_pool_run() cost and
# buy on the machine it runs on (docs/design/dp-parallel.md): overhead, wake
# latency, lifecycle and the break-even work per share. CTest runs --check:
# the structure, the calibration and a few cells, with no timing asserted.
# native/tests for dp_test.h, native/benchmarks for jm_bench.h's clock.
add_executable(validate_dp_parallel_rod
               ${CMAKE_CURRENT_SOURCE_DIR}/dp_parallel_rod.c)
target_include_directories(validate_dp_parallel_rod
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_link_libraries(validate_dp_parallel_rod PRIVATE Threads::Threads ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_dp_parallel_rod PRIVATE -O3)
add_test(NAME validate_dp_parallel_rod
         COMMAND validate_dp_parallel_rod --check)

# The OFDM modulator's float32 error per transform length (ofdm.md section 7,
# "the float32 error budget"). Links native/tests for dp_rng_test.h and
# dp_test.h; ctest runs the --check subset (N = 64 and 704, each against its
# derived bound), and src/doppler/ofdm/tests/validation/ofdm/ renders it.
add_executable(validate_ofdm_fft_error
               ${CMAKE_CURRENT_SOURCE_DIR}/ofdm_fft_error.c)
target_include_directories(validate_ofdm_fft_error
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ofdm_fft_error PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME validate_ofdm_fft_error
         COMMAND validate_ofdm_fft_error --check)

# 802.11 non-HT transmit quality against window and oversampling: the mask,
# the error a window adds at two receiver timings, L-LTF flatness and PAPR
# (wlan.md section 7, its fourth proof, and section 8). ctest runs the
# --check subset (the exact and Parseval EVM checks, and the mask pin);
# src/doppler/wlan/tests/validation/wlan/ renders it.
add_executable(validate_wlan_tx_quality
               ${CMAKE_CURRENT_SOURCE_DIR}/wlan_tx_quality.c)
target_include_directories(validate_wlan_tx_quality
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_wlan_tx_quality PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME validate_wlan_tx_quality
         COMMAND validate_wlan_tx_quality --check)

# The noise of a wfmgen ofdm source against its contract: variance
# 10^(-snr/10) referred to the full band, in the PPDU and the gap, read by the
# measure module's time_stats. ctest runs the --check cell (M = 2, 10 dB);
# src/doppler/wfm/tests/validation/wfm_synth/ renders the sweep.
add_executable(validate_wfm_synth_ofdm_noise
               ${CMAKE_CURRENT_SOURCE_DIR}/wfm_synth_ofdm_noise.c)
target_include_directories(validate_wfm_synth_ofdm_noise
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_wfm_synth_ofdm_noise PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME validate_wfm_synth_ofdm_noise
         COMMAND validate_wfm_synth_ofdm_noise --check)

# D9 §12 row 7: the two-sample on/mid lock statistic's moments and block-mean
# validity grid (run on purpose with `grid T` / `moments N`; the --check run
# is the CTest gate).
add_executable(detection_onmid ${CMAKE_CURRENT_SOURCE_DIR}/detection_onmid.c)
target_include_directories(detection_onmid
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(detection_onmid PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
add_test(NAME detection_onmid COMMAND detection_onmid --check)

# The RRC matched-filter key of the same sizer (D9 §12 row 7): run on purpose
# for the validity table, not a CTest gate.
add_executable(detection_rrc ${CMAKE_CURRENT_SOURCE_DIR}/detection_rrc.c)
target_include_directories(detection_rrc
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(detection_rrc PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})

# The delay-Doppler map's 16 surfaces (4 geometries x 2 schedules x
# weighted or not), written whole by --dump so two builds compare with
# `cmp`: the evidence that moving the column FFTs onto
# dp_fft_execute_many_cf32 moved no bit (#3746). CTest runs --check: the
# two schedules agree, and every value is finite. correlator_map.h is the
# map's internal header, hence the source include directory.
add_executable(validate_dd_map_surfaces
               ${CMAKE_CURRENT_SOURCE_DIR}/dd_map_surfaces.c)
target_include_directories(validate_dd_map_surfaces
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/src/correlator)
target_link_libraries(validate_dd_map_surfaces PRIVATE doppler_lib_static ${DP_MATH_LIBRARY} Threads::Threads)
add_test(NAME validate_dd_map_surfaces
         COMMAND validate_dd_map_surfaces --check)

# Where fanning the map's gated stages over a pool starts to pay: the
# measurement behind DP__DD_FAN_WORK and DP__DD_STRIP_WEIGHT
# (correlator_map.h). A timing, so it is run on purpose on a quiet machine;
# CTest runs --check, which holds the fanned stages to the serial ones' bits.
add_executable(validate_correlator_fan
               ${CMAKE_CURRENT_SOURCE_DIR}/correlator_fan.c)
target_include_directories(validate_correlator_fan
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks
                                   ${CMAKE_SOURCE_DIR}/native/src/correlator)
target_link_libraries(validate_correlator_fan PRIVATE doppler_lib_static ${DP_MATH_LIBRARY} Threads::Threads)
add_test(NAME validate_correlator_fan
         COMMAND validate_correlator_fan --check)

# The matrix DFT certification: measures the design page's bound, the stored
# phasors against the exact phase, and call and state independence. It reads
# the stored phasors through the object's private header, so it is built with
# native/src/dft_matrix on its include path. The CTest entry runs the regression
# subset and emits the blocks; validate.py asserts the limits on the blocks.
add_executable(validate_dft_matrix_certify
               ${CMAKE_CURRENT_SOURCE_DIR}/dft_matrix_certify.c)
target_include_directories(validate_dft_matrix_certify
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/src/dft_matrix)
target_link_libraries(validate_dft_matrix_certify PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_dft_matrix_certify PRIVATE -O2 -ffp-contract=off)
# clang notes that this overrides -ffast-math's contraction, which
# is the intent. Silenced rather than answered with -fno-fast-math, which would
# change the code the committed sweeps were recorded with.
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
  dp_gnu_compile_options(validate_dft_matrix_certify PRIVATE -Wno-overriding-option)
endif()
# The harness's environment block names the flags the numbers were built
# with: native (-march=native, DOPPLER_NATIVE) or portable.
target_compile_definitions(validate_dft_matrix_certify
                           PRIVATE DP_BUILD_NATIVE=$<BOOL:${DOPPLER_NATIVE}>)
add_test(NAME validate_dft_matrix_certify
         COMMAND validate_dft_matrix_certify --check --emit)

# threads_two_pass times a call of two FFT batches with threads on both, on
# the first alone and on neither: the worked example of docs/guide/threads.md
# (#3812). CTest runs --check: the bytes and the shares, no timing.
# The guide's records name the source by its hash, so ANY edit to it, a
# comment included, needs all four machines recorded again
# (docs/guide/threads-measurements/record.py).
# native/tests for dp_test.h, native/benchmarks for jm_bench.h's clock.
add_executable(validate_threads_two_pass
               ${CMAKE_CURRENT_SOURCE_DIR}/threads_two_pass.c)
target_include_directories(validate_threads_two_pass
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_link_libraries(validate_threads_two_pass PRIVATE doppler_lib_static ${DP_MATH_LIBRARY} Threads::Threads)
dp_gnu_compile_options(validate_threads_two_pass PRIVATE -O3)
add_test(NAME validate_threads_two_pass
         COMMAND validate_threads_two_pass --check)

# How often noise alone passes PolynomialPhaseEstimator's derived noise
# threshold (dp_ppe_noise_threshold_db(), doppler#3293), beside the threshold
# that counts a separate cell a sample. The noise is the shipped awgn;
# native/tests for dp_test.h and dp_stats_test.h only. CTest runs --check: one
# length at a pfa of 0.1. The report's committed run is `make
# validate-ppe-noise`.
add_executable(validate_ppe_noise_threshold
               ${CMAKE_CURRENT_SOURCE_DIR}/ppe_noise_threshold.c)
target_include_directories(validate_ppe_noise_threshold
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(validate_ppe_noise_threshold PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ppe_noise_threshold PRIVATE -O3)
add_test(NAME validate_ppe_noise_threshold
         COMMAND validate_ppe_noise_threshold --check)

# What PolynomialPhaseEstimator's first pass over the chirp rates can cost it
# (doppler#4148): how far under its own full row the full search's winner
# reads, against the margin, and that the answers are equal. The noise is the
# shipped awgn. CTest runs --check: two short lengths, 25 or 60 draws a row.
add_executable(validate_ppe_screen ${CMAKE_CURRENT_SOURCE_DIR}/ppe_screen.c)
target_include_directories(validate_ppe_screen
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_link_libraries(validate_ppe_screen PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
dp_gnu_compile_options(validate_ppe_screen PRIVATE -O3)
add_test(NAME validate_ppe_screen COMMAND validate_ppe_screen --check)
