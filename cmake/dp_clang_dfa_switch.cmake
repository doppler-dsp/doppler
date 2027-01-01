# Turns off a Clang optimizer pass that compiles some loops into wrong code.
#
# Clang 23.1 turned on dfa-jump-threading. With it FrameReader, in
# take_events(), lost up to one good frame in five (doppler#4318). It looks
# like llvm/llvm-project#247035, whose fix is in no release up to 23.1.8. The
# pass also changes one function of the vendored nats.c, and nothing else that
# ships. It is off in every older Clang, so the library loses no speed.
#
# Included ahead of every target, twice: by doppler's own CMakeLists.txt, and
# by nats-vendor-quiet.cmake, because nats.c is configured as a project of its
# own and gets none of doppler's options.
#
# The compiler is asked, not its version: Apple counts its own. One word with
# "=", which clang-cl takes too: of two, CMake would drop a repeated -mllvm.
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
  include(CheckCCompilerFlag)
  check_c_compiler_flag("-mllvm=-enable-dfa-jump-thread=false"
                        DP_HAVE_DFA_SWITCH)
  if(DP_HAVE_DFA_SWITCH)
    add_compile_options(-mllvm=-enable-dfa-jump-thread=false)
  endif()
endif()
