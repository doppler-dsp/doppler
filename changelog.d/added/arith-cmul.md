- **`doppler.arith.cmul_cf32` / `cmul_cf64`** (C: `dp_cmul_cf32` /
    `dp_cmul_cf64`): an elementwise complex multiply at the speed of the
    plain loop (1.00x to 1.02x), whose result for an element does not
    depend on the array's length, its offset in it, or whether the call is
    in place, so a stream's output does not depend on its chunking
    ([#2805](https://github.com/doppler-dsp/doppler/issues/2805)). Each
    part is within 2 u |a| |b| of the exact product.
