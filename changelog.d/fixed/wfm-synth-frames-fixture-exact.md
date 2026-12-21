- **`test_wfm_synth_frames` passes on a native AVX-512 build**: its fixture
    writes only values exact in float, so two compiled copies of it cannot
    round differently
    ([#3782](https://github.com/doppler-dsp/doppler/issues/3782)).
