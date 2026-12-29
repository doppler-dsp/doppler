

# File dp\_syncword.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_syncword.h**](dp__syncword_8h.md)

[Go to the source code of this file](dp__syncword_8h_source.md)

_Finding a known bit pattern in an unpacked bit stream — the sync word search, and the arithmetic for choosing its threshold._ [More...](#detailed-description)

* `#include <math.h>`
* `#include "doppler/clib_common.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_syncword\_hit\_t**](structdp__syncword__hit__t.md) <br>_Where a marker was found, and in which polarity._  |
























## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_syncword\_marker\_errors**](#function-dp_syncword_marker_errors) (const uint8\_t \* marker, size\_t n\_marker, double ber) <br>_The tolerance to use for a marker when nobody has chosen one: found as surely as CCSDS 231.0-B-4's, and no less safe than it._  |
|  int | [**dp\_syncword\_max\_errors**](#function-dp_syncword_max_errors) (size\_t n\_marker, size\_t window\_bits, double pfa) <br>_The largest tolerance whose false-frame rate over a search window still meets_ `pfa` _._ |
|  int | [**dp\_syncword\_over**](#function-dp_syncword_over) (double rate, double limit) <br>_Is a false-start rate over its limit, a tie apart (_ [_**DP\_SYNCWORD\_TIE**_](dp__syncword_8h.md#define-dp_syncword_tie) _)?_ |
|  int | [**dp\_syncword\_search**](#function-dp_syncword_search) (const uint8\_t \* bits, size\_t n\_bits, const uint8\_t \* marker, size\_t n\_marker, unsigned max\_errors, [**dp\_syncword\_hit\_t**](structdp__syncword__hit__t.md) \* hit) <br>_Find the first marker in a run of unpacked bits, either polarity._  |
|  double | [**dp\_syncword\_search\_pfa**](#function-dp_syncword_search_pfa) (size\_t n\_marker, unsigned max\_errors) <br>_Probability that ONE random offset false-hits an_ `n_marker` _-bit marker at a tolerance of_`max_errors` _._ |
|  int | [**dp\_syncword\_search\_span**](#function-dp_syncword_search_span) (const uint8\_t \* bits, size\_t n\_bits, const uint8\_t \* marker, size\_t n\_marker, unsigned max\_errors, size\_t span, [**dp\_syncword\_hit\_t**](structdp__syncword__hit__t.md) \* hit) <br>_Find a marker that resembles itself a few bits away._  |
|  int | [**dp\_syncword\_stream\_errors**](#function-dp_syncword_stream_errors) (const uint8\_t \* marker, size\_t n\_marker, double pfa) <br>_The largest tolerance for a marker that is looked for at EVERY offset of a stream, given what the marker's own bits allow._  |
|  double | [**dp\_syncword\_tail**](#function-dp_syncword_tail) (size\_t k, long t) <br>_Probability that_ `k` _random bits hold at most_`t` _errors: dp\_syncword\_tail\_at() with every bit as likely wrong as right._ |
|  double | [**dp\_syncword\_tail\_at**](#function-dp_syncword_tail_at) (size\_t k, long t, double ber) <br>_Probability that_ `k` _bits hold at most_`t` _errors, each wrong with probability_`ber` _._ |
|  double | [**dp\_syncword\_term\_**](#function-dp_syncword_term_) (double k, double i, double lgn1, double bad, double good) <br> |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_SYNCWORD\_REF\_BER**](dp__syncword_8h.md#define-dp_syncword_ref_ber)  `0.1`<br> |
| define  | [**DP\_SYNCWORD\_REF\_BITS**](dp__syncword_8h.md#define-dp_syncword_ref_bits)  `16u`<br> |
| define  | [**DP\_SYNCWORD\_REF\_ERRORS**](dp__syncword_8h.md#define-dp_syncword_ref_errors)  `1u`<br> |
| define  | [**DP\_SYNCWORD\_TIE**](dp__syncword_8h.md#define-dp_syncword_tie)  `1e-9`<br>_How far a rate may lie over its limit and still meet it, as a share of the limit: the room two computations of one number need._  |

## Detailed Description


A frame synchroniser correlates a marker it knows against the bits it is handed, in both polarities, and reports the first offset close enough to accept. That is one kernel, and every framing that has a sync word wants it: CCSDS calls its 32-bit marker an ASM and `dp_ccsds_tm_asm_find` is this function configured with `0x1ACFFC1D`, exactly as `dp_CCSDS_TM_CONV` configures `dp_conv_code_t`. The standard picks a pattern; the search is not the standard's.


Header-only (like `dp_crc16.h`) so no component grows a link-line dependency for a kernel this size — a receiver correlating a marker should not link a Reed-Solomon encoder to do it.


Bit convention: **unpacked** bits, one per byte in the LSB, which is what `dp_wfm_frame_assemble`, `dp_crc16_ccitt`, `dp_ccsds_tm_randomise` and the spreader already pass around.


### Choosing @p max\_errors — it is not a property of the marker



The threshold is the whole of the trade, and the number a caller needs is a function of **how much stream they search**, not of how long the marker is. A 32-bit marker invites "half of 32 is 16, so 8 sounds safe", and 8 finds the marker at its true offset only 58 % of the time on a stream with no channel errors at all — because each preceding offset is an independent chance to false-hit first, and the search reports the FIRST acceptable offset rather than the best one.


So the arithmetic ships beside the search. Per offset, a random window lands within `t` of an `n` -bit marker in one polarity or the other with


P\_fa(n, t) = 2 \* sum\_{i &lt;= t} C(n, i) / 2^n (`dp_syncword_search_pfa`)


and over `W` offsets tried ahead of the true marker the chance one of them wins the race is `1 - (1 - P_fa)^W`. `dp_syncword_max_errors` inverts that: give it the window and the false-frame rate you will accept and it returns the largest threshold that holds.


Measured for the 32-bit CCSDS marker (doppler#897, and `src/doppler/tests/validation/ccsds_tm/results.md` §2.2–2.3): the measured false-alarm rate tracks the closed form above to within 20 % at every threshold where the count supports a rate, `t <= 1` produced zero false markers in 2000000 random bits, and polarity was never once reported wrong in 155901 detections. 



    
## Public Static Functions Documentation




### function dp\_syncword\_marker\_errors 

_The tolerance to use for a marker when nobody has chosen one: found as surely as CCSDS 231.0-B-4's, and no less safe than it._ 
```C++
static inline int dp_syncword_marker_errors (
    const uint8_t * marker,
    size_t n_marker,
    double ber
) 
```



That standard allows one error in the 16 bits of `0xEB90`. This returns the fewest errors at which `marker` is missed no more often than that one is, with `ber` of the bits wrong. A longer marker spends the rest of its length on not starting in noise.


It is never more than dp\_syncword\_stream\_errors() allows at the false-start rate of `0xEB90`, one in 1,928 random bits. Where that is the smaller number the marker is missed more often.


At DP\_SYNCWORD\_REF\_BER: 1 for `0xEB90`, 2 for `0xFAF320`, 3 for `0x1ACFFC1D`, 6 for a marker of 64 bits.




**Parameters:**


* `marker` The pattern, unpacked bits, one per byte. 
* `n_marker` Its length in bits. 
* `ber` The bit error rate to compare at, 0 to 0.5; [**DP\_SYNCWORD\_REF\_BER**](dp__syncword_8h.md#define-dp_syncword_ref_ber) unless you know yours. More asks for the same tolerance or a larger one. 



**Returns:**

Tolerance in bits, or -1 for a marker that dp\_syncword\_stream\_errors() refuses: too short, or one that repeats itself.



```C++
static const uint8_t eb90[16]
    = { 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0 };
if (dp_syncword_marker_errors (eb90, 16, DP_SYNCWORD_REF_BER) != 1)
  return 1;
```
 


        

<hr>



### function dp\_syncword\_max\_errors 

_The largest tolerance whose false-frame rate over a search window still meets_ `pfa` _._
```C++
static inline int dp_syncword_max_errors (
    size_t n_marker,
    size_t window_bits,
    double pfa
) 
```



The counterpart of `det_threshold` for this detector, and the answer to the question the signature of `dp_syncword_search` cannot ask: a caller knows how much stream their synchroniser reads before the marker arrives, and that — not the marker length — is what sets the threshold.


Every offset ahead of the true marker is an independent chance to win the race, so `P = 1 - (1 - P_fa(n, t))^W`. `P` rises with `t`, so the largest `t` that holds is the most tolerant threshold that keeps the false-frame rate at or under `pfa`. A rate that is `pfa` itself meets it, whichever way `pfa` was worked out ([**DP\_SYNCWORD\_TIE**](dp__syncword_8h.md#define-dp_syncword_tie)).




**Parameters:**


* `n_marker` Marker length in bits. 
* `window_bits` Offsets tried AHEAD of the marker — the length of stream searched, not the length of the frame. 
* `pfa` Tolerated probability that the window produces a false frame. 



**Returns:**

Tolerance in bits, or -1 when even an exact match (`t = 0`) exceeds `pfa` over that window. 





        

<hr>



### function dp\_syncword\_over 

_Is a false-start rate over its limit, a tie apart (_ [_**DP\_SYNCWORD\_TIE**_](dp__syncword_8h.md#define-dp_syncword_tie) _)?_
```C++
static inline int dp_syncword_over (
    double rate,
    double limit
) 
```



The room is a share of `limit (1 - limit)` and not of the limit, so that a limit next to 1 keeps its meaning too.




**Parameters:**


* `rate` A probability. 
* `limit` The largest one allowed. 



**Returns:**

Non-zero when `rate` does not meet `limit`. 





        

<hr>



### function dp\_syncword\_search 

_Find the first marker in a run of unpacked bits, either polarity._ 
```C++
static inline int dp_syncword_search (
    const uint8_t * bits,
    size_t n_bits,
    const uint8_t * marker,
    size_t n_marker,
    unsigned max_errors,
    dp_syncword_hit_t * hit
) 
```



Correlates `marker` against every bit offset and against its complement, and reports the **first** offset whose Hamming distance is at most `max_errors`.


First rather than best, and the difference matters: a best-match search has to see the whole stream before it can answer, which a frame synchroniser reading a live capture cannot do. First-below-threshold is what is implementable in both settings, so it is what this promises — and it is why `max_errors` must be chosen against the search window, as the file comment sets out.




**Parameters:**


* `bits` Unpacked bits, one per byte. 
* `n_bits` Number of bits. 
* `marker` The pattern to find, unpacked bits, one per byte. 
* `n_marker` Length of `marker` in bits. 
* `max_errors` Largest tolerated Hamming distance, in bits. 
* `hit` Receives the location; untouched when nothing matched. 



**Returns:**

Non-zero if a marker was found. 





        

<hr>



### function dp\_syncword\_search\_pfa 

_Probability that ONE random offset false-hits an_ `n_marker` _-bit marker at a tolerance of_`max_errors` _._
```C++
static inline double dp_syncword_search_pfa (
    size_t n_marker,
    unsigned max_errors
) 
```



`P_fa = 2 * sum_{i <= max_errors} C(n, i) / 2^n` — the factor of two because `dp_syncword_search` searches the complement too, and a random window is as likely to land near one polarity as the other. The two events are disjoint while `2 * max_errors < n_marker`; at and above that every window matches in one polarity or the other, and the result is 1.


This is the per-offset number. What a synchroniser actually cares about is the whole window it searches — see `dp_syncword_max_errors`, which is this function inverted through `1 - (1 - P_fa)^W`.




**Parameters:**


* `n_marker` Marker length in bits; 0 gives 0. 
* `max_errors` Tolerance in bits. 



**Returns:**

Probability in &#91;0, 1&#93;. 





        

<hr>



### function dp\_syncword\_search\_span 

_Find a marker that resembles itself a few bits away._ 
```C++
static inline int dp_syncword_search_span (
    const uint8_t * bits,
    size_t n_bits,
    const uint8_t * marker,
    size_t n_marker,
    unsigned max_errors,
    size_t span,
    dp_syncword_hit_t * hit
) 
```



A marker that repeats, such as an alternating run ahead of a start word, is within tolerance at offsets before its true one, and `dp_syncword_search` stops at the first of them. This keeps looking for `span` offsets after that first acceptable one and reports the offset with the fewest errors, the earliest on a tie.


Whether anything is found does not depend on `span:` it is settled at the first acceptable offset, so `dp_syncword_max_errors` sizes `max_errors` for this search as it does for that one. Only the place, and the polarity with it, can move.


Take `span` as the length of the part that repeats. A live reader has to hold `span + n_marker` bits after the first acceptable offset before the answer is final.




**Parameters:**


* `bits` Unpacked bits, one per byte. 
* `n_bits` Number of bits. 
* `marker` The pattern to find, unpacked bits, one per byte. 
* `n_marker` Length of `marker` in bits. 
* `max_errors` Largest tolerated Hamming distance, in bits. 
* `span` Offsets compared after the first acceptable one; 0 is `dp_syncword_search`. 
* `hit` Receives the location; untouched when nothing matched. 



**Returns:**

Non-zero if a marker was found. 





        

<hr>



### function dp\_syncword\_stream\_errors 

_The largest tolerance for a marker that is looked for at EVERY offset of a stream, given what the marker's own bits allow._ 
```C++
static inline int dp_syncword_stream_errors (
    const uint8_t * marker,
    size_t n_marker,
    double pfa
) 
```



dp\_syncword\_max\_errors() knows a marker's length and nothing else, so it allows a run of alternating bits as many errors as any other 32 bits, although that marker is found again two bits later. This one reads the marker. It returns the largest tolerance at which both of these start a false frame at most once in `1 / pfa` offsets:



* random data, by dp\_syncword\_search\_pfa();
* the marker itself, sent once and looked for at each of the offsets that overlap it, early and late, with random bits around it: the mean over those offsets, either polarity.




With `pfa` taken from a marker whose tolerance is given, another marker gets the tolerance that is as safe. CCSDS 231.0-B-4 allows one error in the 16 bits of `0xEB90`; held to that, `0xFAF320` may have 3, `0x1ACFFC1D` may have 5, and an alternating run none at all.


It is the most a marker may have, not the best: a long one is found as surely with far fewer, and starts far less often in noise (dp\_syncword\_marker\_errors()).




**Parameters:**


* `marker` The pattern, unpacked bits, one per byte. 
* `n_marker` Its length in bits. 
* `pfa` Tolerated false starts per offset. 



**Returns:**

Tolerance in bits, or -1 when even an exact match exceeds `pfa:` the marker is too short, or repeats itself.



```C++
static const uint8_t eb90[16]
    = { 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0 };
static const uint8_t run[16]
    = { 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0 };
const double pfa = dp_syncword_search_pfa (16, 1); // one in 1,928
if (dp_syncword_stream_errors (eb90, 16, pfa) != 1
    || dp_syncword_stream_errors (run, 16, pfa) != -1)
  return 1;
```
 


        

<hr>



### function dp\_syncword\_tail 

_Probability that_ `k` _random bits hold at most_`t` _errors: dp\_syncword\_tail\_at() with every bit as likely wrong as right._
```C++
static inline double dp_syncword_tail (
    size_t k,
    long t
) 
```





**Parameters:**


* `k` Number of random bits; with 0 there is nothing to get wrong. 
* `t` Most errors allowed; below 0 nothing is. 



**Returns:**

Probability in &#91;0, 1&#93;. 





        

<hr>



### function dp\_syncword\_tail\_at 

_Probability that_ `k` _bits hold at most_`t` _errors, each wrong with probability_`ber` _._
```C++
static inline double dp_syncword_tail_at (
    size_t k,
    long t,
    double ber
) 
```



`sum_{i <= t} C(k, i) ber^i (1 - ber)^(k - i)`, summed in log space rather than as binomial coefficients, so a long marker (`C(1030, 515)` overflows a double) is no different from a short one.


One less this is how often a marker of `k` bits is missed at a tolerance of `t`.




**Parameters:**


* `k` Number of bits; with 0 there is nothing to get wrong. 
* `t` Most errors allowed; below 0 nothing is. 
* `ber` How often a bit is wrong, 0 to 1; 0.5 for random bits. 



**Returns:**

Probability in &#91;0, 1&#93;. 





        

<hr>



### function dp\_syncword\_term\_ 

```C++
static inline double dp_syncword_term_ (
    double k,
    double i,
    double lgn1,
    double bad,
    double good
) 
```




<hr>
## Macro Definition Documentation





### define DP\_SYNCWORD\_REF\_BER 

```C++
#define DP_SYNCWORD_REF_BER `0.1`
```



The bit error rate two markers are compared at when no better one is known. 1 in 10 is BPSK at an Es/N0 of -0.9 dB, worse than any uncoded link a marker is looked for on (1 in 80 at 4 dB). A worse channel only ever asks for more errors, so a number on the high side errs towards finding the marker. 


        

<hr>



### define DP\_SYNCWORD\_REF\_BITS 

```C++
#define DP_SYNCWORD_REF_BITS `16u`
```



Bits of the marker others are measured against: CCSDS 231.0-B-4's `0xEB90`. 


        

<hr>



### define DP\_SYNCWORD\_REF\_ERRORS 

```C++
#define DP_SYNCWORD_REF_ERRORS `1u`
```



Errors that standard allows in it. 


        

<hr>



### define DP\_SYNCWORD\_TIE 

_How far a rate may lie over its limit and still meet it, as a share of the limit: the room two computations of one number need._ 
```C++
#define DP_SYNCWORD_TIE `1e-9`
```



A limit is often the rate of another marker, so a rate can be the limit itself, and then the last digit would decide, which depends on the way the number was worked out and on the platform's logarithm.



* The sums above are good to about `4 n ln (n)` steps of a double for a marker of n bits: 1 in 1e11 at 1,024 bits, still under this at 100,000.
* One more error allowed raises the rate by a share of at least `2 / n` while it is a rate and not yet 1, since the new term is no smaller than any before it: 1 in 512 at 1,024 bits. So no other tolerance slips under a limit. 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_syncword.h`

