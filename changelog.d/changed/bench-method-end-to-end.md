- **The benchmarking guide states the release method in one place.** A new
    section, "A release set, end to end", lists what has to hold for a
    published number to be comparable (commit, toolchain image, uv,
    interpreter, machine state, cores, groups), what holds each, and the
    order of the commands on the boxes and in the assembling clone. Release
    step 2b names `make bench-ready` as the step before a run, and its
    commands measure in the bench image (`make ci-bench-preflight`,
    `make ci-bench-interleaved`); the first set measured there is not
    comparable with the host-measured sets before it.
