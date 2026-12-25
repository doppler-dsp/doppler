- **Examples and guides use a doppler result as it is returned.** They wrapped
    typed arrays in `np.asarray(x, dtype)` or `.astype(dtype)` that changed
    nothing. Three gallery blocks also gain the import they lacked: pasted on
    their own they raised `NameError`
    ([#4116](https://github.com/doppler-dsp/doppler/issues/4116)).
