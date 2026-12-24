# payload_ber_tlm_trace_check.cmake -- the --tlm-trace flag's two claims.
#
# Run as `cmake -DBIN=<validate_payload_ber_trial> -DWORK=<dir> -P <this>`.
# One short trial runs twice, without and with --tlm-trace, and the run
# fails unless:
#   - the CSV on stdout is byte-identical in every row but the first (the
#     provenance line, which records argv and so names the flag);
#   - the --tau-trace file is byte-identical in the two runs; and
#   - the filed capture's sidecar reports 0 dropped records, and the lock
#     rules file exists.
# The trial is seed 980043 at 2.8 GHz and 10 dB, 2 s: it locks by 0.33 s, so
# its frames and strobes are all there to compare.

cmake_minimum_required(VERSION 3.16)

foreach(v BIN WORK)
  if(NOT DEFINED ${v})
    message(FATAL_ERROR "pass -D${v}=...")
  endif()
endforeach()
file(MAKE_DIRECTORY "${WORK}")

# --start-on-edge: that lock time is this seed's with the start on an edge.
set(trial --fc 2.8 --esn0 10 --seed 980043 --secs 2 --start-on-edge)

execute_process(
  COMMAND "${BIN}" ${trial} --tau-trace "${WORK}/off.trace"
  OUTPUT_FILE "${WORK}/off.csv"
  RESULT_VARIABLE rc_off)
execute_process(
  COMMAND "${BIN}" ${trial} --tau-trace "${WORK}/on.trace"
          --tlm-trace "${WORK}/on.tlm"
  OUTPUT_FILE "${WORK}/on.csv"
  RESULT_VARIABLE rc_on)
if(NOT rc_off EQUAL 0 OR NOT rc_on EQUAL 0)
  message(FATAL_ERROR "trial exited ${rc_off} without and ${rc_on} with "
                      "--tlm-trace")
endif()

# The CSV rows, the provenance line aside. The newline is dropped with it,
# so the two strings are compared as the rows the trial prints.
file(READ "${WORK}/off.csv" csv_off)
file(READ "${WORK}/on.csv" csv_on)
string(REGEX REPLACE "^[^\n]*\n" "" csv_off "${csv_off}")
string(REGEX REPLACE "^[^\n]*\n" "" csv_on "${csv_on}")
if(NOT csv_off STREQUAL csv_on)
  message(FATAL_ERROR "the CSV rows differ with --tlm-trace on")
endif()

file(READ "${WORK}/off.trace" tau_off)
file(READ "${WORK}/on.trace" tau_on)
if(NOT tau_off STREQUAL tau_on)
  message(FATAL_ERROR "the --tau-trace file differs with --tlm-trace on")
endif()
if(tau_on STREQUAL "")
  message(FATAL_ERROR "the --tau-trace file is empty: no strobes to compare")
endif()

if(NOT EXISTS "${WORK}/on.tlm" OR NOT EXISTS "${WORK}/on.tlm-rules")
  message(FATAL_ERROR "--tlm-trace filed no capture or no rules file")
endif()
file(READ "${WORK}/on.tlm-meta" meta)
if(NOT meta MATCHES "\"dropped\": 0,")
  message(FATAL_ERROR "the capture dropped records: ${meta}")
endif()
# A passing run leaves nothing behind: its files go, and the directory stays,
# since it is the test's working directory and configure made it.
file(GLOB leftovers "${WORK}/*")
file(REMOVE ${leftovers})
message(STATUS "--tlm-trace: CSV, tau trace and capture agree")
