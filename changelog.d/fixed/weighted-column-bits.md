- **A weighted column of a batched FFT gives the same bits in any batch.**
    On aarch64, `execute_many_cf32` / `_cf64` with weights could round a
    column differently depending on its place in the batch, so the last bits
    of a bin changed with the batch size. The weights are now applied by the
    library's position-independent multiply. Weighted batched columns
    change in their last bits on that platform; the error bound is the same.
