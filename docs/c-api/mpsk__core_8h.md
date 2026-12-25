

# File mpsk\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**mpsk**](dir_c69176d330fb67baeda366bef5232651.md) **>** [**mpsk\_core.h**](mpsk__core_8h.md)

[Go to the source code of this file](mpsk__core_8h_source.md)

_M-PSK constellation: Gray-coded map / demap for BPSK, QPSK, 8PSK._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/dp_complex.h"`
* `#include <math.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_mpsk\_bits\_per\_symbol**](#function-dp_mpsk_bits_per_symbol) (int m) <br>_Bits per M-PSK symbol = log2(M)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int | [**dp\_mpsk\_bps**](#function-dp_mpsk_bps) (int m) <br>_Bits per M-PSK symbol = log2(M)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint8\_t | [**dp\_mpsk\_bpsk\_bit**](#function-dp_mpsk_bpsk_bit) (double re) <br>_BPSK hard decision on a real value: negative is bit 1._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) float \_Complex | [**dp\_mpsk\_constellation**](#function-dp_mpsk_constellation) (unsigned g, int m) <br>_Constellation point for Gray label_ `g` _(M-PSK), unit amplitude._ |
|  void | [**dp\_mpsk\_demap**](#function-dp_mpsk_demap) (const float \_Complex \* x, size\_t x\_len, uint8\_t \* out, int m) <br>_Hard-decide M-PSK symbols to their Gray-coded label bytes._  |
|  void | [**dp\_mpsk\_diff\_demap**](#function-dp_mpsk_diff_demap) (const float \_Complex \* x, size\_t x\_len, uint8\_t \* out, int m) <br>_Differential M-PSK demap: decide from the phase DIFFERENCE._  |
|  void | [**dp\_mpsk\_diff\_map**](#function-dp_mpsk_diff_map) (const uint8\_t \* sym, size\_t sym\_len, float \_Complex \* out, int m) <br>_Differential M-PSK map: the label selects a phase INCREMENT._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) unsigned | [**dp\_mpsk\_gray\_decode**](#function-dp_mpsk_gray_decode) (unsigned g) <br>_Gray code -&gt; binary index (inverse of dp\_mpsk\_gray\_encode)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) unsigned | [**dp\_mpsk\_gray\_encode**](#function-dp_mpsk_gray_encode) (unsigned k) <br>_Binary index -&gt; Gray code (k ^ k&gt;&gt;1)._  |
|  void | [**dp\_mpsk\_map**](#function-dp_mpsk_map) (const uint8\_t \* sym, size\_t sym\_len, float \_Complex \* out, int m) <br>_Map Gray-coded M-PSK labels to unit-amplitude constellation points._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_mpsk\_phi0**](#function-dp_mpsk_phi0) (int m) <br>_Constellation phase offset of the M-PSK alphabet._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) unsigned | [**dp\_mpsk\_slice**](#function-dp_mpsk_slice) (float \_Complex y, int m, float \_Complex \* ahat) <br>_Hard-decide_ `y` _to the nearest M-PSK point; return its Gray label._ |
|  void | [**dp\_mpsk\_soft\_demap**](#function-dp_mpsk_soft_demap) (const float \_Complex \* x, size\_t x\_len, float \* llr, size\_t llr\_len, int m, float n0) <br>_Soft-demap M-PSK symbols to per-bit log-likelihood ratios._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) unsigned | [**dp\_qam\_axis\_gray**](#function-dp_qam_axis_gray) (unsigned r, int b) <br>_The first_ `b` _bits of_`r` _as a number, first bit most significant (the reverse of how the label packs them)._ |
|  int | [**dp\_qam\_bits\_per\_symbol**](#function-dp_qam_bits_per_symbol) (int m) <br>_Bits per QAM symbol = log2(M)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int | [**dp\_qam\_bps**](#function-dp_qam_bps) (int m) <br>_Bits per QAM symbol = log2(M)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) float \_Complex | [**dp\_qam\_constellation**](#function-dp_qam_constellation) (unsigned g, int m) <br>_Constellation point for label_ `g` _(square QAM), unit average energy._ |
|  void | [**dp\_qam\_demap**](#function-dp_qam_demap) (const float \_Complex \* x, size\_t x\_len, uint16\_t \* out, int m) <br>_Hard-decide QAM symbols to their labels._  |
|  void | [**dp\_qam\_map**](#function-dp_qam_map) (const uint16\_t \* sym, size\_t sym\_len, float \_Complex \* out, int m) <br>_Map QAM labels to unit-average-energy constellation points._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_qam\_scale**](#function-dp_qam_scale) (int m) <br>_The factor that gives a square M-QAM unit average energy._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) unsigned | [**dp\_qam\_slice**](#function-dp_qam_slice) (float \_Complex y, int m, float \_Complex \* ahat) <br>_Hard-decide_ `y` _to the nearest QAM point; return its label._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_MPSK\_PI**](mpsk__core_8h.md#define-dp_mpsk_pi)  `3.14159265358979323846`<br>_pi, in double precision, for the M-PSK phase arithmetic._  |
| define  | [**DP\_QAM\_BPS\_MAX**](mpsk__core_8h.md#define-dp_qam_bps_max)  `10`<br>_Largest QAM bits per symbol (1024-QAM)._  |

## Detailed Description


The receive-side decision primitive (and its transmit inverse) for M-ary phase-shift keying. A symbol carries `log2(M)` bits packed LSB-first into one byte (0..M-1); the byte IS the **Gray-coded** label, so a slip to an adjacent constellation point flips exactly one bit. Unit amplitude; constellation:



* BPSK (M=2): {+1, -1} (phi0 = 0)
* QPSK (M=4): (+-1 +- j)/sqrt(2) (phi0 = pi/4, axis-separable I/Q)
* 8PSK (M=8): exp(j\*k\*pi/4) (phi0 = 0)




The inline helpers (dp\_mpsk\_constellation, dp\_mpsk\_slice) are the C composition API a carrier loop / receiver inlines per symbol; the module free functions (mpsk\_map/mpsk\_demap and the differential variants) are the array Python face. Memoryless functions are element-wise (one byte &lt;-&gt; one cf32); the differential variants carry phase state across the array (info on phase _differences_, which removes the M-fold carrier ambiguity).



```C++
// C: round-trip one QPSK symbol through the inline slicer
float _Complex ahat;
unsigned g = dp_mpsk_slice((1.0f + 1.0f*I) * 0.70710678f, 4, &ahat); // -> 0
```
 


    
## Public Functions Documentation




### function dp\_mpsk\_bits\_per\_symbol 

_Bits per M-PSK symbol = log2(M)._ 
```C++
int dp_mpsk_bits_per_symbol (
    int m
) 
```





**Parameters:**


* `m` M in {2,4,8}. 



**Returns:**

1, 2, or 3 (0 for an unsupported M).



```C++
>>> from doppler.mpsk import mpsk_bits_per_symbol
>>> [mpsk_bits_per_symbol(m) for m in (2, 4, 8)]
[1, 2, 3]
```
 


        

<hr>



### function dp\_mpsk\_bps 

_Bits per M-PSK symbol = log2(M)._ 
```C++
JM_FORCEINLINE int dp_mpsk_bps (
    int m
) 
```





**Parameters:**


* `m` Modulation order M; 2, 4 or 8. 



**Returns:**

1, 2 or 3 for M = 2, 4, 8; 0 for any other `m` (unsupported). 





        

<hr>



### function dp\_mpsk\_bpsk\_bit 

_BPSK hard decision on a real value: negative is bit 1._ 
```C++
JM_FORCEINLINE uint8_t dp_mpsk_bpsk_bit (
    double re
) 
```



The library's ONE bit &lt;-&gt; symbol polarity, stated where every caller can inline it. A bit `b` is sent as `1 - 2*b`  bit 0 is +1, bit 1 is -1, which is [**dp\_mpsk\_constellation()**](mpsk__core_8h.md#function-dp_mpsk_constellation) at m = 2  so the decision that inverts it maps a NEGATIVE value to 1 and zero or positive to 0. Exactly zero decides to 0, so the rule is total and a round trip through [**dp\_bin\_to\_nrz()**](cvt__core_8h.md#function-dp_bin_to_nrz) is exact.


Every object that turns a real correlation into a bit calls this rather than writing its own comparison: [**dp\_nrz\_to\_bin()**](cvt__core_8h.md#function-dp_nrz_to_bin), and the despreaders' bits(). Two copies of a one-line comparison are how two objects came to emit opposite bits for the same signal (doppler#2654), and test\_bit\_polarity.py runs one known-phase BPSK stream through every bit emitter and requires they agree.




**Parameters:**


* `re` The real part of a carrier-wiped prompt, an NRZ symbol, or any sum of them. 



**Returns:**

1 if `re` &lt; 0, else 0. 





        

<hr>



### function dp\_mpsk\_constellation 

_Constellation point for Gray label_ `g` _(M-PSK), unit amplitude._
```C++
JM_FORCEINLINE float _Complex dp_mpsk_constellation (
    unsigned g,
    int m
) 
```



Maps the Gray-coded label byte (0..M-1) to its complex point `exp(j*(2*pi*k/M + phi0))`, where `k = gray_decode(g)` is the constellation index. Inverse of [**dp\_mpsk\_slice()**](mpsk__core_8h.md#function-dp_mpsk_slice)'s returned label.




**Parameters:**


* `g` Gray label, masked to the low log2(M) bits. 
* `m` M in {2,4,8}. 



**Returns:**

Unit-amplitude constellation point.




**Note:**

C only, with [**dp\_mpsk\_slice()**](mpsk__core_8h.md#function-dp_mpsk_slice): both bodies use the C99 complex library, which C++ does not have ([**dp\_complex.h**](dp__complex_8h.md), "From C++"). A C++ caller uses the array functions, mpsk\_map() and mpsk\_demap(). 





        

<hr>



### function dp\_mpsk\_demap 

_Hard-decide M-PSK symbols to their Gray-coded label bytes._ 
```C++
void dp_mpsk_demap (
    const float _Complex * x,
    size_t x_len,
    uint8_t * out,
    int m
) 
```



Element-wise inverse of [**dp\_mpsk\_map()**](mpsk__core_8h.md#function-dp_mpsk_map): each cf32 symbol is sliced to the nearest constellation point and its Gray label (0..M-1) is written out. A slip to an adjacent point flips exactly one bit (Gray). `out` must hold `x_len` bytes.




**Parameters:**


* `x` Received symbols (any amplitude; phase only). 
* `x_len` Number of symbols. 
* `out` Out: `x_len` Gray label bytes. 
* `m` M in {2,4,8}.


```C++
>>> import numpy as np
>>> from doppler.mpsk import mpsk_demap
>>> x = np.array([1+0j, 1j, -1+0j, -1j], dtype=np.complex64)  # 8PSK
>>> mpsk_demap(x, 8).tolist()   # Gray labels of indices 0, 2, 4, 6
[0, 3, 6, 5]
```
 


        

<hr>



### function dp\_mpsk\_diff\_demap 

_Differential M-PSK demap: decide from the phase DIFFERENCE._ 
```C++
void dp_mpsk_diff_demap (
    const float _Complex * x,
    size_t x_len,
    uint8_t * out,
    int m
) 
```



Inverse of [**dp\_mpsk\_diff\_map()**](mpsk__core_8h.md#function-dp_mpsk_diff_map): the Gray label of each symbol is decided from the phase difference between consecutive sliced indices (the first references an implicit zero-phase start). Invariant to an unknown constant carrier phase.




**Parameters:**


* `x` Received symbols (any amplitude; phase only). 
* `x_len` Number of symbols. 
* `out` Out: `x_len` Gray label bytes. 
* `m` M in {2,4,8}.


```C++
>>> import numpy as np
>>> from doppler.mpsk import mpsk_diff_demap, mpsk_diff_map
>>> sym = np.array([2, 2, 1, 0], dtype=np.uint8)
>>> np.array_equal(mpsk_diff_demap(mpsk_diff_map(sym, 8), 8), sym)
True
```
 


        

<hr>



### function dp\_mpsk\_diff\_map 

_Differential M-PSK map: the label selects a phase INCREMENT._ 
```C++
void dp_mpsk_diff_map (
    const uint8_t * sym,
    size_t sym_len,
    float _Complex * out,
    int m
) 
```



Information rides on phase _differences_: the running constellation index accumulates `gray_decode(label)` each symbol (starting from an implicit zero-phase reference), so an unknown constant carrier phase cancels at the receiver (mpsk\_diff\_demap) — resolving the M-fold ambiguity. Sequential over the array.


The cost is up to **2x the symbol-error rate** of coherent map(). That factor is a high-SNR asymptote, not a constant: measured, BPSK and QPSK reach it by ~8 dB Es/N0 while 8PSK pays only 1.44x at 4 dB and 2.03x by 14 dB. A caller sizing a link at low Es/N0 is charged less than the round number suggests (native/validation/mpsk\_diff\_penalty.c).




**Parameters:**


* `sym` Gray label bytes (0..M-1), one per symbol. 
* `sym_len` Number of symbols. 
* `out` Out: `sym_len` constellation points. 
* `m` M in {2,4,8}.


```C++
>>> import numpy as np
>>> from doppler.mpsk import mpsk_diff_map, mpsk_diff_demap
>>> sym = np.array([1, 0, 3, 2, 1], dtype=np.uint8)
>>> pts = mpsk_diff_map(sym, 4)
>>> np.array_equal(mpsk_diff_demap(pts, 4), sym)   # exact round-trip
True
>>> rot = (pts * np.exp(1j * np.pi / 2)).astype(np.complex64)  # slip
>>> np.array_equal(mpsk_diff_demap(rot, 4)[1:], sym[1:])  # invariant
True
```
 


        

<hr>



### function dp\_mpsk\_gray\_decode 

_Gray code -&gt; binary index (inverse of dp\_mpsk\_gray\_encode)._ 
```C++
JM_FORCEINLINE unsigned dp_mpsk_gray_decode (
    unsigned g
) 
```





**Parameters:**


* `g` Gray-coded label. 



**Returns:**

Binary index k with dp\_mpsk\_gray\_encode(k) == `g`. 





        

<hr>



### function dp\_mpsk\_gray\_encode 

_Binary index -&gt; Gray code (k ^ k&gt;&gt;1)._ 
```C++
JM_FORCEINLINE unsigned dp_mpsk_gray_encode (
    unsigned k
) 
```





**Parameters:**


* `k` Binary constellation index. 



**Returns:**

Gray code of `k`; adjacent indices differ in one bit. 





        

<hr>



### function dp\_mpsk\_map 

_Map Gray-coded M-PSK labels to unit-amplitude constellation points._ 
```C++
void dp_mpsk_map (
    const uint8_t * sym,
    size_t sym_len,
    float _Complex * out,
    int m
) 
```



Element-wise inverse of [**dp\_mpsk\_demap()**](mpsk__core_8h.md#function-dp_mpsk_demap): each input byte is one symbol's log2(M) Gray-coded bits (0..M-1), each output is its cf32 point. Memoryless (absolute phase). `out` must hold `sym_len` points.




**Parameters:**


* `sym` Gray label bytes (0..M-1), one per symbol. 
* `sym_len` Number of symbols. 
* `out` Out: `sym_len` constellation points. 
* `m` M in {2,4,8}.


```C++
>>> import numpy as np
>>> from doppler.mpsk import mpsk_map, mpsk_demap
>>> sym = np.array([0, 1, 2, 3], dtype=np.uint8)   # QPSK labels
>>> pts = mpsk_map(sym, 4)
>>> np.round(np.abs(pts), 5)
array([1., 1., 1., 1.], dtype=float32)
>>> np.array_equal(mpsk_demap(pts, 4), sym)
True
```
 


        

<hr>



### function dp\_mpsk\_phi0 

_Constellation phase offset of the M-PSK alphabet._ 
```C++
JM_FORCEINLINE double dp_mpsk_phi0 (
    int m
) 
```





**Parameters:**


* `m` Modulation order M. 



**Returns:**

pi/4 rad for M = 4 (QPSK points on the diagonals); 0 rad for every other `m`. 





        

<hr>



### function dp\_mpsk\_slice 

_Hard-decide_ `y` _to the nearest M-PSK point; return its Gray label._
```C++
JM_FORCEINLINE unsigned dp_mpsk_slice (
    float _Complex y,
    int m,
    float _Complex * ahat
) 
```



Picks the constellation index nearest in phase, writes that unit-amplitude point to `ahat` (the decision, for a decision-directed carrier error `Im(y * conj(ahat))`), and returns the Gray-coded label byte. Inverse of [**dp\_mpsk\_constellation()**](mpsk__core_8h.md#function-dp_mpsk_constellation). One atan2 per call (symbol-rate, not the sample loop).




**Parameters:**


* `y` Received symbol (any amplitude; only the phase is used). 
* `m` M in {2,4,8}. 
* `ahat` Out: the nearest unit-amplitude constellation point. 



**Returns:**

Gray-coded label (0..M-1). 





        

<hr>



### function dp\_mpsk\_soft\_demap 

_Soft-demap M-PSK symbols to per-bit log-likelihood ratios._ 
```C++
void dp_mpsk_soft_demap (
    const float _Complex * x,
    size_t x_len,
    float * llr,
    size_t llr_len,
    int m,
    float n0
) 
```



The soft counterpart of [**dp\_mpsk\_demap()**](mpsk__core_8h.md#function-dp_mpsk_demap): instead of one label byte per symbol it writes `log2(M)` LLRs, one per bit, which is what a soft-input decoder (a Viterbi, for the CCSDS inner code) needs. A hard decision throws away roughly 2 dB of the coding gain such a decoder exists to deliver.


The convention, which every consumer has to agree with:  so **positive means bit 0** and the hard decision is `L < 0`. That is not a separate rule: `dp_mpsk_demap()` is what this reproduces, and the sign agreeing with it at every M and every SNR is asserted in test\_mpsk\_core.c rather than assumed. The repository has ONE decision rule; this is a second view of it, not a second copy.


Bits are LSB-first within a symbol, matching how the Gray label packs them, and symbols run in order: `llr[i * log2(M) + b]` is bit `b` of symbol `i`.


Computed by the max-log rule over the constellation `L_i = (min_{b_i=1} |y-a|^2 - min_{b_i=0} |y-a|^2) / n0`. For BPSK and QPSK this is EXACT — QPSK's `phi0 = pi/4` grid is axis-separable, so its two bits are independent BPSK decisions and each subset holds one point. Only 8PSK is an approximation; what that costs in dB is not measured yet and is therefore not claimed here (docs/design/mpsk.md §9.7).


`n0` is the noise power `E[|n|^2]` for unit-amplitude symbols, and it scales the output exactly: `L(n0) = L(1) / n0`. A **Viterbi is invariant to it**, since scaling every branch metric by a positive constant cannot move the maximum-likelihood path — so a caller with no SNR estimate may pass 1.0 and get correctly ordered, unscaled soft values.




**Parameters:**


* `x` Received symbols (amplitude matters here — unlike the hard path, which uses phase only). 
* `x_len` Number of symbols. 
* `llr` Out: `x_len` \* log2(M) LLRs. 
* `llr_len` Capacity of `llr`. Nothing is written if it is short, or if `m` is unsupported. 
* `m` M in {2,4,8}. 
* `n0` Noise power `E[|n|^2]`; must be positive.


```C++
>>> import numpy as np
>>> from doppler.mpsk import mpsk_soft_demap, mpsk_demap
>>> x = np.array([0.9+0.1j, -0.8-0.2j], dtype=np.complex64)   # BPSK
>>> llr = np.empty(2, dtype=np.float32)
>>> mpsk_soft_demap(x, llr, 2, 1.0)
>>> np.round(llr, 3)                       # 4*Re(y)/n0
array([ 3.6, -3.2], dtype=float32)
>>> np.array_equal((llr < 0).astype(np.uint8), mpsk_demap(x, 2))
True
```
 


        

<hr>



### function dp\_qam\_axis\_gray 

_The first_ `b` _bits of_`r` _as a number, first bit most significant (the reverse of how the label packs them)._
```C++
JM_FORCEINLINE unsigned dp_qam_axis_gray (
    unsigned r,
    int b
) 
```



The axis's bits sit LSB-first in the label, in transmission order; the Gray code of a level index reads with the first transmitted bit as its top bit. This is the one place that reversal is written, used by both [**dp\_qam\_constellation()**](mpsk__core_8h.md#function-dp_qam_constellation) and [**dp\_qam\_slice()**](mpsk__core_8h.md#function-dp_qam_slice).




**Parameters:**


* `r` Label bits for one axis (only the low `b` are read). 
* `b` Bits per axis, log2(M) / 2. 



**Returns:**

The `b` bits reversed, as an integer in `[0, 2^b)`. 





        

<hr>



### function dp\_qam\_bits\_per\_symbol 

_Bits per QAM symbol = log2(M)._ 
```C++
int dp_qam_bits_per_symbol (
    int m
) 
```





**Parameters:**


* `m` M in {4, 16, 64, 256, 1024}. 



**Returns:**

2, 4, 6, 8 or 10 (0 for an unsupported M).



```C++
>>> from doppler.mpsk import qam_bits_per_symbol
>>> [qam_bits_per_symbol(m) for m in (4, 16, 64, 256, 1024)]
[2, 4, 6, 8, 10]
```
 


        

<hr>



### function dp\_qam\_bps 

_Bits per QAM symbol = log2(M)._ 
```C++
JM_FORCEINLINE int dp_qam_bps (
    int m
) 
```





**Parameters:**


* `m` Constellation size: 4, 16, 64, 256 or 1024. 



**Returns:**

2, 4, 6, 8 or 10; 0 for any other `m` (unsupported). 





        

<hr>



### function dp\_qam\_constellation 

_Constellation point for label_ `g` _(square QAM), unit average energy._
```C++
JM_FORCEINLINE float _Complex dp_qam_constellation (
    unsigned g,
    int m
) 
```





**Parameters:**


* `g` Label, masked to the low log2(M) bits. 
* `m` M in {4, 16, 64, 256, 1024}. 



**Returns:**

The point; 0 for an unsupported `m`.




**Note:**

C only, with [**dp\_qam\_slice()**](mpsk__core_8h.md#function-dp_qam_slice): both bodies use the C99 complex library, which C++ does not have ([**dp\_complex.h**](dp__complex_8h.md), "From C++"). A C++ caller uses the array functions, [**dp\_qam\_map()**](mpsk__core_8h.md#function-dp_qam_map) and [**dp\_qam\_demap()**](mpsk__core_8h.md#function-dp_qam_demap). 





        

<hr>



### function dp\_qam\_demap 

_Hard-decide QAM symbols to their labels._ 
```C++
void dp_qam_demap (
    const float _Complex * x,
    size_t x_len,
    uint16_t * out,
    int m
) 
```



Element-wise inverse of [**dp\_qam\_map()**](mpsk__core_8h.md#function-dp_qam_map). Each axis is decided on its own to the nearest level, so a received point outside the constellation lands on the nearest edge point. For an unsupported `m` every label is 0.




**Parameters:**


* `x` Received symbols; amplitude matters. 
* `x_len` Number of symbols. 
* `out` Out: `x_len` labels. 
* `m` M in {4, 16, 64, 256, 1024}.


```C++
>>> import numpy as np
>>> from doppler.mpsk import qam_demap
>>> v = np.array([3.2, -0.9, 0.2, -2.7]) / np.sqrt(10)
>>> x = (v + 1j * v[::-1]).astype(np.complex64)
>>> qam_demap(x, 16).tolist()
[4, 11, 14, 1]
```
 


        

<hr>



### function dp\_qam\_map 

_Map QAM labels to unit-average-energy constellation points._ 
```C++
void dp_qam_map (
    const uint16_t * sym,
    size_t sym_len,
    float _Complex * out,
    int m
) 
```



Element-wise inverse of [**dp\_qam\_demap()**](mpsk__core_8h.md#function-dp_qam_demap): each input is one symbol's `log2(M)` bits packed LSB-first in transmission order, each output its cf32 point. `out` must hold `sym_len` points. For an unsupported `m` every output is 0, which is not a constellation point of any supported M, so check [**dp\_qam\_bits\_per\_symbol()**](mpsk__core_8h.md#function-dp_qam_bits_per_symbol) first.




**Parameters:**


* `sym` Labels (0 .. M-1), one per symbol, 16-bit. 
* `sym_len` Number of symbols. 
* `out` Out: `sym_len` constellation points. 
* `m` M in {4, 16, 64, 256, 1024}.


```C++
>>> import numpy as np
>>> from doppler.mpsk import qam_map, qam_demap
>>> sym = np.array([0, 1, 3, 2], dtype=np.uint16)   # 16-QAM, I axis
>>> np.round(qam_map(sym, 16).real * np.sqrt(10), 3)
array([ 3., -3., -1.,  1.])
>>> np.array_equal(qam_demap(qam_map(sym, 16), 16), sym)
True
```
 


        

<hr>



### function dp\_qam\_scale 

_The factor that gives a square M-QAM unit average energy._ 
```C++
JM_FORCEINLINE double dp_qam_scale (
    int m
) 
```





**Parameters:**


* `m` Constellation size. 



**Returns:**

`1 / sqrt (2 (M - 1) / 3)`. 





        

<hr>



### function dp\_qam\_slice 

_Hard-decide_ `y` _to the nearest QAM point; return its label._
```C++
JM_FORCEINLINE unsigned dp_qam_slice (
    float _Complex y,
    int m,
    float _Complex * ahat
) 
```



The axes decide independently: each is quantized to the nearest level and clamped to the outermost, which for a square constellation IS the nearest point. Writes that point to `ahat`. Inverse of [**dp\_qam\_constellation()**](mpsk__core_8h.md#function-dp_qam_constellation).




**Parameters:**


* `y` Received symbol; amplitude matters (unlike M-PSK). 
* `m` M in {4, 16, 64, 256, 1024}. 
* `ahat` Out: the nearest constellation point; 0 for an unsupported m. 



**Returns:**

The label (0 .. M-1); 0 for an unsupported `m`. 





        

<hr>
## Macro Definition Documentation





### define DP\_MPSK\_PI 

_pi, in double precision, for the M-PSK phase arithmetic._ 
```C++
#define DP_MPSK_PI `3.14159265358979323846`
```




<hr>



### define DP\_QAM\_BPS\_MAX 

_Largest QAM bits per symbol (1024-QAM)._ 
```C++
#define DP_QAM_BPS_MAX `10`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/mpsk/mpsk_core.h`

