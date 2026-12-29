

# File util\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**util**](dir_7dd94ac9e5a2e34ed236c6361f93c476.md) **>** [**util\_core.h**](util__core_8h.md)

[Go to the source code of this file](util__core_8h_source.md)

_Util module — public C API._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include <limits.h>`
* `#include <math.h>`
* `#include <stddef.h>`
* `#include <stdint.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_complement\_power**](#function-dp_complement_power) (double p, double x) <br>`1 - (1 - p)^x` _, accurate for small_`p` _: the probability that at least one of_`x` _independent trials succeeds, each with probability_`p` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_ema\_alpha\_decim**](#function-dp_ema_alpha_decim) (double alpha, size\_t d) <br>_The EMA coefficient that advances_ `d` _samples in one step:_`1 - (1 - alpha)^d` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_ema\_step**](#function-dp_ema_step) (double state, double x, double alpha) <br>_One step of a first-order exponential moving average:_ `state <- state + alpha * (x - state)` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int | [**dp\_gauss\_hermite**](#function-dp_gauss_hermite) (double \* z, size\_t z\_len, double \* p, size\_t p\_len) <br>_Fill_ `z` _and_`p` _with the n-point Gauss-Hermite rule for a STANDARD NORMAL._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_mean\_sinc**](#function-dp_mean_sinc) (double umax) <br>_The mean of sinc(u) over_ `u` _in_`[0, umax]` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) void | [**dp\_midpoint\_nodes**](#function-dp_midpoint_nodes) (double \* u, size\_t u\_len) <br>_Fill_ `u` _with the midpoint-rule nodes on_`[0, 1]` _:_`u[k] = (k + 1/2) / n` _for_`n = u_len` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) size\_t | [**dp\_next\_pow\_two**](#function-dp_next_pow_two) (size\_t n) <br>_Smallest power of two greater than or equal to_ `n` _._ |
|  void | [**dp\_random\_bytes**](#function-dp_random_bytes) (size\_t n, uint64\_t seed, uint8\_t \* out) <br>_Random bytes for test data: the same for a seed on every machine._  |
|  size\_t | [**dp\_random\_ints**](#function-dp_random_ints) (size\_t n, int64\_t low, int64\_t high, uint64\_t seed, int64\_t \* out, const char \*\* why) <br>_Random whole numbers from_ `low` _to_`high` _, both included._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_saturate**](#function-dp_saturate) (double v, double lo, double hi, double nan\_to) <br>_Saturate a value into_ `[lo, hi]` _,_**total over every double** _— including NaN and both infinities._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int | [**dp\_simpson\_weights**](#function-dp_simpson_weights) (double \* w, size\_t w\_len) <br>_Fill_ `w` _with composite Simpson weights for the MEAN of a function over an interval._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_sinc**](#function-dp_sinc) (double u) <br>_Normalized sinc,_ `sin(pi u) / (pi u)` _, with_`sinc(0) = 1` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) float \_Complex | [**dp\_square\_clip**](#function-dp_square_clip) (float \_Complex y, float lin) <br>_Square-clip a complex sample: clip the real and imaginary parts independently to_ `[-lin, lin]` _(a square region in the IQ plane, not a circular magnitude limit). Each component is passed through unchanged when its magnitude is within the threshold and clamped to the nearest boundary otherwise._ |




























## Detailed Description


The numeric helpers are header-only and JM\_FORCEINLINE: any caller that includes this header inlines them with zero call overhead, and the util Python extension module exposes the very same definitions. There is one source of truth per function, here. [**dp\_random\_bytes()**](util__core_8h.md#function-dp_random_bytes) and [**dp\_random\_ints()**](util__core_8h.md#function-dp_random_ints) fill whole arrays and are ordinary functions. 


    
## Public Functions Documentation




### function dp\_complement\_power 

`1 - (1 - p)^x` _, accurate for small_`p` _: the probability that at least one of_`x` _independent trials succeeds, each with probability_`p` _._
```C++
JM_FORCEINLINE double dp_complement_power (
    double p,
    double x
) 
```



Written directly, `1 - pow(1 - p, x)` loses everything `1 - p` rounded away: at `p = 1e-5` it is 26865 ulps off. `-expm1(x * log1p(-p))` is the same quantity with nothing cancelled.


Two library quantities are this one expression, and both call it:
* the EMA coefficient that advances `d` samples in one step, ema\_alpha\_decim(alpha, d) (`x = d`);
* the per-cell false-alarm probability that splits a search's `pfa` over `n` independent cells, det\_pfa\_cell(pfa, n) (`x = 1/n`, Šidák).






**Parameters:**


* `p` Per-trial probability, in `[0, 1]`. 
* `x` Number of trials, any real `x >= 0`. 



**Returns:**

`1 - (1 - p)^x`; exactly `p` at `x == 1`, 0 at `x == 0` or `p <= 0`, and 1 at `p >= 1` (for `x > 0`). 
```C++
>>> from doppler.util import complement_power
>>> complement_power(0.05, 1.0)          # one trial is p exactly
0.05
>>> round(complement_power(0.5, 2.0), 12)  # 1 - 0.25
0.75
>>> round(complement_power(1e-3, 1 / 1000) * 1e6, 6)  # Sidak split
1.0005
>>> complement_power(0.3, 0.0)
0.0
```
 





        

<hr>



### function dp\_ema\_alpha\_decim 

_The EMA coefficient that advances_ `d` _samples in one step:_`1 - (1 - alpha)^d` _._
```C++
JM_FORCEINLINE double dp_ema_alpha_decim (
    double alpha,
    size_t d
) 
```



A decimated loop updates its average once per chunk of `d` samples and must not thereby change its own time constant. Compounding the pole exactly is what makes `decim` a performance knob instead of a retune.


#### Why &lt;tt&gt;expm1&lt;/tt&gt;/&lt;tt&gt;log1p&lt;/tt&gt; rather than the direct expression



`1.0 - pow(1.0 - alpha, d)` cancels catastrophically for small `alpha`, and the damage is worst exactly where a narrow-band estimator lives. Measured at `d == 1`, where the answer must be `alpha` itself:



|`alpha`   |direct `1-(1-alpha)^1`   |this function    |
|-----|-----|-----|
|0.05   |6 ulps off   |exact    |
|1e-5   |26865 ulps off   |exact   |






`dp_agc_steps` used the repeated-multiply form and had this defect; it now forms BOTH its per-chunk coefficients with this function. Being exact at `d == 1` is the property that lets a caller set `decim = 1` and get bit-for-bit the undecimated recursion, so the decimated and per-sample paths can be compared at all.




**Parameters:**


* `alpha` Per-sample coefficient in `[0, 1]`. 
* `d` Chunk length in samples, `>= 1`. 



**Returns:**

The per-chunk coefficient, in `[0, 1]`. 
```C++
>>> from doppler.util import ema_alpha_decim
>>> ema_alpha_decim(0.05, 1)         # d == 1 returns alpha exactly
0.05
>>> round(ema_alpha_decim(0.05, 8), 12)
0.336579568711
>>> ema_alpha_decim(1.0, 4)          # pass-through stays pass-through
1.0
>>> ema_alpha_decim(0.0, 8)          # frozen stays frozen
0.0
```
 






        

<hr>



### function dp\_ema\_step 

_One step of a first-order exponential moving average:_ `state <- state + alpha * (x - state)` _._
```C++
JM_FORCEINLINE double dp_ema_step (
    double state,
    double x,
    double alpha
) 
```



The canonical EMA for the whole library. It was written out four times before this existed — `agc` (power detector), `async_dsss_receiver` (its symbol lock, now a block's sums), `acc_trace` (DP\_ACC\_TRACE\_EXP) and the recursion `det_ema_alpha` sizes — in **two different algebraic forms**, which are identical on paper and not in floating point. Duplicated implementations drift; this is the one.


#### Why this form, and not &lt;tt&gt;alpha\*x + (1-alpha)\*state&lt;/tt&gt;



Both were measured against a 60-digit reference over 5000 steps. The incremental form written here is the more accurate one everywhere the library actually operates, by a margin that grows as the average gets longer — which is the direction a narrow-band estimator moves:



|`alpha`   |this form   |`alpha*x + (1-alpha)*state`    |
|-----|-----|-----|
|0.05   |9.0e-17   |6.5e-16    |
|1e-3   |3.1e-16   |1.6e-15    |
|1e-5   |2.7e-17   |5.4e-15   |






The other form wins exactly one case, and it is a boundary rather than a regime: at `alpha == 1` it returns `x` bit-exactly while the incremental form does not (measured inexact for 9.6% of random `(state, x)` pairs, because `state + 1*(x - state)` rounds twice). That case is real — `det_ema_alpha` returns exactly 1.0 for "no gain
requested, so no averaging" — so it is handled explicitly below rather than paid for at every alpha.




**Parameters:**


* `state` Current EMA state. 
* `x` New observation. 
* `alpha` Coefficient in `[0, 1]`. `1` is pass-through (no averaging) and is exact; `0` freezes the state and is exact. A value above 1 saturates to pass-through rather than overshooting. 



**Returns:**

The updated state.




**Note:**

NOT total in `x`: a non-finite observation poisons the state permanently, because an EMA remembers. That is deliberate — the guard belongs at the boundary where an untrusted value first becomes persistent state, which is this function's input. Use [**dp\_saturate**](util__core_8h.md#function-dp_saturate) there, as `dp_agc_steps` does. See `agc_core.h` for what one unguarded non-finite sample cost. 
```C++
>>> from doppler.util import ema_step
>>> ema_step(0.0, 1.0, 0.5)          # halfway to the observation
0.5
>>> ema_step(2.0, 2.0, 0.25)         # at its fixed point, no motion
2.0
>>> ema_step(1.0, 7.0, 1.0)          # alpha 1 is exact pass-through
7.0
>>> ema_step(1.0, 7.0, 0.0)          # alpha 0 freezes the state
1.0
```
 






        

<hr>



### function dp\_gauss\_hermite 

_Fill_ `z` _and_`p` _with the n-point Gauss-Hermite rule for a STANDARD NORMAL._
```C++
JM_FORCEINLINE int dp_gauss_hermite (
    double * z,
    size_t z_len,
    double * p,
    size_t p_len
) 
```



`sum(p[i] * f(z[i]))` approximates `E[f(Z)]`, `Z ~ N(0, 1)`, and is exact for any polynomial `f` of degree up to `2n - 1`. For `X ~ N(mu, sigma^2)`, evaluate `f(mu + sigma * z[i])`. The nodes ascend and are symmetric about 0; the weights sum to 1.


The nodes are the roots of the probabilists' Hermite polynomial `He_n`, found by Newton's method on its orthonormal recurrence `h[k+1] = (z h[k] - sqrt(k) h[k-1]) / sqrt(k+1)`, which cannot overflow the way `He_n` and `n!` do. Each starts from the classical asymptotic guesses (Numerical Recipes' `gauher`). The weight of a root is `1 / (n h[n-1](z)^2)`.




**Parameters:**


* `z` Output, `n` nodes. 
* `z_len` `n`, at least 1. 
* `p` Output, `n` weights. 
* `p_len` Must equal `z_len`. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (outputs untouched) for mismatched or zero lengths. 
```C++
>>> import numpy as np
>>> from doppler.util import gauss_hermite
>>> z, p = np.empty(2), np.empty(2)
>>> gauss_hermite(z, p)
>>> z, p                                 # +-1, each half
(array([-1.,  1.]), array([0.5, 0.5]))
>>> z, p = np.empty(5), np.empty(5)
>>> gauss_hermite(z, p)
>>> round(float(p @ z**4), 12)           # E[Z^4] = 3
3.0
```
 





        

<hr>



### function dp\_mean\_sinc 

_The mean of sinc(u) over_ `u` _in_`[0, umax]` _._
```C++
JM_FORCEINLINE double dp_mean_sinc (
    double umax
) 
```



The average amplitude loss of a signal whose offset from the nearest bin centre is uniform over `umax` bins: the scalloping a Pd model averages over, where sinc(umax) would be only the worst case. 64-interval Simpson ([**dp\_simpson\_weights()**](util__core_8h.md#function-dp_simpson_weights)) over segments of at most half a bin: within 3e-10 at any umax, far below any model this feeds.




**Parameters:**


* `umax` Upper end of the offset, in bins. 



**Returns:**

The mean; 1 for `umax <= 0`. 
```C++
>>> from doppler.util import mean_sinc
>>> mean_sinc(0.0)
1.0
>>> round(mean_sinc(0.5), 9)             # uniform over half a bin
0.8726543
```
 





        

<hr>



### function dp\_midpoint\_nodes 

_Fill_ `u` _with the midpoint-rule nodes on_`[0, 1]` _:_`u[k] = (k + 1/2) / n` _for_`n = u_len` _._
```C++
JM_FORCEINLINE void dp_midpoint_nodes (
    double * u,
    size_t u_len
) 
```



The points a uniform average over `n` equal cells is evaluated at, each weighted `1/n`. Scale to `[a, b]` as `a + (b - a) * u[k]`.




**Parameters:**


* `u` Output, `u_len` nodes, ascending. 
* `u_len` Number of cells. 
```C++
>>> import numpy as np
>>> from doppler.util import midpoint_nodes
>>> u = np.empty(4)
>>> midpoint_nodes(u)
>>> u
array([0.125, 0.375, 0.625, 0.875])
```
 




        

<hr>



### function dp\_next\_pow\_two 

_Smallest power of two greater than or equal to_ `n` _._
```C++
JM_FORCEINLINE size_t dp_next_pow_two (
    size_t n
) 
```



The transform-sizing primitive. A zero-padded FFT length, a ring capacity, a grow-on-demand buffer  all of them want the same "round up to a power of two", and all of them had been writing the doubling loop out where they stood. FIVE identical private copies were in the tree when this landed  `detector/det_private.h`, `delay_core.c`, `psd_core.c`, `specan_core.c` and `ppe_core.c`, each a `static` one none of the others could reach  alongside bare `while (c < n) c *= 2` loops seeded from whatever each caller happened to start at, which is the shape that lets one quietly start at 4 and another at 1 and neither be wrong until they are compared. None of the four guarded the overflow below.


Saturating rather than wrapping: a doubling loop run past the top of `size_t` shifts to zero and spins forever, so the one case that cannot be expressed returns 0 instead of hanging. A caller sizing an allocation gets a refusal it can see.




**Parameters:**


* `n` Value to round up. 0 and 1 both give 1. 



**Returns:**

The smallest power of two &gt;= `n`, or 0 if that exceeds `SIZE_MAX`. 
```C++
>>> from doppler.util import next_pow_two
>>> next_pow_two(0), next_pow_two(1), next_pow_two(2)
(1, 1, 2)
>>> next_pow_two(3), next_pow_two(4), next_pow_two(5)
(4, 4, 8)
>>> next_pow_two(1000)        # a zero-padded transform length
1024
>>> next_pow_two(1 << 20)     # already a power of two, unchanged
1048576
```
 





        

<hr>



### function dp\_random\_bytes 

_Random bytes for test data: the same for a seed on every machine._ 
```C++
void dp_random_bytes (
    size_t n,
    uint64_t seed,
    uint8_t * out
) 
```



Each byte is 0 to 255, all equally likely. The same seed gives the same bytes in C, C++ and Python, on every platform, and a longer call begins with what a shorter one gave. Neighboring seeds give unrelated bytes, so give frame `i` of a stream the seed `seed + i`.


Not for keys or passwords: whoever knows the seed has the bytes.


For random bits, one a byte, call random\_ints(n, 0, 1), or unpack these bytes. For a sequence a receiver can make again bit by bit, use `PN`.




**Parameters:**


* `n` How many bytes. 
* `seed` Any whole number from 0 to 2^64 - 1. 
* `out` Room for `n` bytes. May be NULL when `n` is 0. 
```C++
>>> from doppler.util import random_bytes
>>> random_bytes(8)
array([ 30,  97,  57, 116,   8, 171,  65,  94], dtype=uint8)
>>> random_bytes(4)                  # the same seed: the same start
array([ 30,  97,  57, 116], dtype=uint8)
>>> random_bytes(4, seed=2)
array([180, 132, 215,  15], dtype=uint8)
```
 




        

<hr>



### function dp\_random\_ints 

_Random whole numbers from_ `low` _to_`high` _, both included._
```C++
size_t dp_random_ints (
    size_t n,
    int64_t low,
    int64_t high,
    uint64_t seed,
    int64_t * out,
    const char ** why
) 
```



Every number in the range is equally likely: a draw outside it is drawn again, never wrapped into it. The same seed gives the same numbers in C, C++ and Python, on every platform, and a longer call begins with what a shorter one gave. Neighboring seeds give unrelated numbers, and so do random\_bytes() and this with the same seed.


Use it for what varies from one test to the next, a frame's length say. Not for keys or passwords.




**Parameters:**


* `n` How many numbers, 1 or more. 
* `low` The smallest number that can come up. 
* `high` The largest. Equal to `low` it gives that number each time; below it, the call is refused. 
* `seed` Any whole number from 0 to 2^64 - 1. 
* `out` Room for `n` numbers. Left as it was on a refusal. 
* `why` The reason for a refusal, a sentence never freed; may be NULL. 



**Returns:**

All `n` numbers, or none when `low` is above `high` or `n` is 0: Python then raises ValueError. C returns how many, `n` or 0. 
```C++
>>> from doppler.util import random_ints
>>> random_ints(5, 1, 1017)          # five frame lengths
array([105, 728, 123, 599, 590])
>>> random_ints(10, 0, 1, seed=3)    # ten bits
array([1, 1, 0, 1, 1, 1, 1, 0, 1, 1])
>>> random_ints(5, 10, 1)
Traceback (most recent call last):
    ...
ValueError: low is above high, so there is no number to draw
```
 





        

<hr>



### function dp\_saturate 

_Saturate a value into_ `[lo, hi]` _,_**total over every double** _— including NaN and both infinities._
```C++
JM_FORCEINLINE double dp_saturate (
    double v,
    double lo,
    double hi,
    double nan_to
) 
```



`fmin`/`fmax` are not enough for this job. A plain `fmin(fmax(v, lo), hi)` propagates NaN on some platforms and silently returns a bound on others, and a hand-written `v > hi ? hi : v` leaves NaN untouched, because every comparison against NaN is false. This function has no fall-through: a value that is neither inside the interval, nor below it, nor above it can only be NaN.




**
**

Which end is _safe_ is domain knowledge, not arithmetic. A gain control guarding a measured power wants NaN at the **ceiling** — an unknown level must drive the gain down, because too little gain loses a signal while too much rails everything downstream. A lock statistic wants NaN at the **floor** — an unknown lock is not a lock. Baking either choice in would hand the wrong default to half its callers, so `nan_to` is a parameter and each call site states its own safe direction.




**
**

At the boundary where an untrusted value first becomes **persistent state** — the input of an EMA, an accumulator, or an integrator. Ahead of that boundary a bad value corrupts one output and is gone; past it, it is remembered and every quantity derived from it inherits the damage. One guard there makes the whole downstream chain total, where a clamp at each stage is several chances to miss one.




**Parameters:**


* `v` Value to saturate. Any double. 
* `lo` Lower bound, returned for any `v < lo`. 
* `hi` Upper bound, returned for any `v > hi`. 
* `nan_to` Returned when `v` is NaN. Pick the end that is safe in the caller's own terms; it is usually `lo` or `hi`. 



**Returns:**

`v` when `lo <= v <= hi`, otherwise `lo`, `hi` or `nan_to`. 
```C++
>>> from doppler.util import saturate
>>> saturate(0.5, 0.0, 1.0, 1.0)     # inside the interval
0.5
>>> saturate(2.0, 0.0, 1.0, 1.0)     # above the ceiling
1.0
>>> saturate(-3.0, 0.0, 1.0, 1.0)    # below the floor
0.0
>>> saturate(float("inf"), 0.0, 1.0, 1.0)   # infinity is just above
1.0
>>> saturate(float("nan"), 0.0, 1.0, 1.0)   # NaN takes the caller's end
1.0
>>> saturate(float("nan"), 0.0, 1.0, 0.0)   # ... which may be the other
0.0
```
 





        

<hr>



### function dp\_simpson\_weights 

_Fill_ `w` _with composite Simpson weights for the MEAN of a function over an interval._
```C++
JM_FORCEINLINE int dp_simpson_weights (
    double * w,
    size_t w_len
) 
```



With `n = w_len` points, `sum(w[i] * f(a + i*(b - a)/(n - 1)))` is the mean of `f` over `[a, b]` (multiply by `b - a` for the integral). The weights are `1, 4, 2, 4, ..., 2, 4, 1` over `3 (n - 1)` and sum to 1. Exact for any cubic; the error falls as `(n - 1)^-4` for a smooth `f`.




**Parameters:**


* `w` Output, `w_len` weights. 
* `w_len` Number of points: odd and at least 3. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (and `w` untouched) for any other length. 
```C++
>>> import numpy as np
>>> from doppler.util import simpson_weights
>>> w = np.empty(5)
>>> simpson_weights(w)
>>> w * 12                               # 1, 4, 2, 4, 1 over 12
array([1., 4., 2., 4., 1.])
>>> u = np.linspace(0.0, 1.0, 5)
>>> round(float(w @ u**3), 12)           # mean of u^3 over [0, 1]
0.25
```
 





        

<hr>



### function dp\_sinc 

_Normalized sinc,_ `sin(pi u) / (pi u)` _, with_`sinc(0) = 1` _._
```C++
JM_FORCEINLINE double dp_sinc (
    double u
) 
```



The amplitude response of a rectangular window, which makes it the straddle loss of every correlator and DFT: a signal `u` bins off a bin's centre keeps `sinc(u)` of its amplitude in that bin.




**Parameters:**


* `u` Offset, in bins (any real). 



**Returns:**

`sin(pi u) / (pi u)`, and exactly 1 at `u == 0`. 
```C++
>>> from doppler.util import sinc
>>> sinc(0.0)
1.0
>>> round(sinc(0.5), 12)                 # half a bin: 2/pi
0.636619772368
>>> abs(sinc(1.0)) < 1e-15               # the first null
True
```
 





        

<hr>



### function dp\_square\_clip 

_Square-clip a complex sample: clip the real and imaginary parts independently to_ `[-lin, lin]` _(a square region in the IQ plane, not a circular magnitude limit). Each component is passed through unchanged when its magnitude is within the threshold and clamped to the nearest boundary otherwise._
```C++
JM_FORCEINLINE float _Complex dp_square_clip (
    float _Complex y,
    float lin
) 
```





**Parameters:**


* `y` Complex CF32 input sample. 
* `lin` Per-component clip threshold (linear amplitude, &gt;= 0). Values outside `[-lin, lin]` are clamped; values on the boundary are preserved exactly. 



**Returns:**

Sample with each component limited to `[-lin, lin]`. 
```C++
>>> from doppler.util import square_clip
>>> square_clip(0.5+0.25j, 1.0)   # within bounds, passed through
(0.5+0.25j)
>>> square_clip(2.0+0.5j, 1.0)    # real clipped, imag unchanged
(1+0.5j)
>>> square_clip(3.0-4.0j, 1.0)    # both components clipped
(1-1j)
>>> square_clip(0.5+0.5j, 0.25)   # smaller threshold clips both
(0.25+0.25j)
>>> square_clip(-2.0+0.0j, 1.0)   # negative real clipped
(-1+0j)
```
 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/util/util_core.h`

