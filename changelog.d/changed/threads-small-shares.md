- **The threads guide says when a small pass should stay on one thread.** It
    adds an 18-core ARM laptop under WSL2 to its tables and a worked example
    with two passes, one of them too small to split. The benchmarks page says
    that a threaded row is the best of its passes, and `validate_threads_two_pass`
    prints the example's times for your machine
    ([#3812](https://github.com/doppler-dsp/doppler/issues/3812)).
