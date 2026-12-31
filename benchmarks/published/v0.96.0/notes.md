Some rows cannot be compared with v0.95.0's, and the library is not the
reason. Both versions were run in turn again on this kernel:

- **`FFT2D`, 1,024 x 1,024 on 4 threads and on all, and 512 x 512 on 2
    threads; `fft::many_cols64` at 4,096 points**: slower because of this
    version's benchmark program. With v0.95.0's program the library is level
    with v0.95.0 ([#4287](https://github.com/doppler-dsp/doppler/issues/4287)).
- **`FFT2D`, 128 x 1,024 on 2 threads, on 4 and on all, and the three buffer
    rows `write_some_view+peek_view`**: v0.95.0 is as slow on today's kernel.
    Its own set was taken on `7.4.0-1`, this one on `7.4.0-6`.
- **`mpsk_receiver::steps`, `agc=0`, portable**: a run has one of two speeds,
    about 5 % apart, with either version. The slow one came in 5 of 11 runs of
    v0.95.0 and 7 of 11 of this version: too few to say it is more frequent.
- **No difference beyond the scatter when run in turn**, though the two sets
    differ: `fft::many_cols_loop[256x4096]`,
    `fft::many_refine_full[64x800,threads=2]`, `wlan::test_bench_create`,
    `f32_buffer::test_bench_write_wait` and `test_bench_write_some_peek`,
    `dp_parallel::pool_create_destroy[threads=2]`, `frame::test_bench_bits_1`,
    `dft_matrix::test_bench_execute`, `detection::test_bench_det_pd_m1`,
    `ofdm::test_bench_modulate[64-0]` and `[64-2]`,
    `dp_interrupt_guard::interrupted`, `i16u64_to_f32::steps`,
    `wfm_synth::bits amplitude sps=1`, `ppe::rates_729[threads=4]` and
    `rates_1085[threads=4]`, `imdmeas::analyze[n=65536]` and
    `state_filter::test_bench_coast`.

Of the rows whose benchmark program did not change, four are slower when run
in turn, and the cause was not searched:
`wfm_synth::test_bench_cellular_frame`, `[nr]` and `[lte]`, by about 2 %
and `timing::stamp` by about 1 %, portable, and `frame::test_bench_crc_ok`
by about 2 %, native. The 13 % for `[nr]` and the 10 % for `timing::stamp`
between the two sets did not repeat. No other of these rows was slower by
more than 1.5 % beyond the scatter.
