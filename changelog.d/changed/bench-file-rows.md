- **The benchmarks page says where a file row wrote its file.** From the next
    release each benchmark that writes a file has two rows, *in memory* and *on
    disk*. The history of the old rows is split where the releases moved from
    the one to the other, at v0.90.0. The page also lists the functions whose
    speed is about half or more the system's math library
    ([#4129](https://github.com/doppler-dsp/doppler/issues/4129)).
