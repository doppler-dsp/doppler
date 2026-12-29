

# File ber\_core.h



[**FileList**](files.md) **>** [**ber**](dir_742028dd4040117c60c3f886fa044d64.md) **>** [**ber\_core.h**](ber__core_8h.md)

[Go to the source code of this file](ber__core_8h_source.md)

_Error-rate measurement: settled windows, detected alignment, and an exact confidence interval._ [More...](#detailed-description)

* `#include "doppler/dp_state.h"`
* `#include "doppler/dp_complex.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ber\_align\_t**](structdp__ber__align__t.md) <br>_Where the recovered stream sits against truth, and how sure._  |
| struct | [**dp\_ber\_lock\_window\_t**](structdp__ber__lock__window__t.md) <br>_When a link locked, and whether it then stayed locked._  |
| struct | [**dp\_ber\_loss\_t**](structdp__ber__loss__t.md) <br>_Es/N0 lost against the coherent bound, with its interval._  |
| struct | [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) <br>_A rate with its exact interval. Assert on_ `lo` _, never on_`p_hat` _._ |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**ber\_\_core\_8h\_1a06fc87d81c62e9abb8790b6e5713c55b**](#enum-ber__core_8h_1a06fc87d81c62e9abb8790b6e5713c55b)  <br>_Why an alignment was refused:_ [_**dp\_ber\_align\_t**_](structdp__ber__align__t.md) _'s_`refusal` _, and by name in Python,_`BerMeter.align_refusal` _._ |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) | [**dp\_ber\_confidence**](#function-dp_ber_confidence) (size\_t errors, size\_t symbols, double conf) <br>_Confidence interval for a run stopped on an ERROR count._  |
|  double | [**dp\_ber\_esn0\_db\_for\_ser**](#function-dp_ber_esn0_db_for_ser) (int m, double ser) <br>_Es/N0 (dB) at which the coherent bound equals_ `ser` _._ |
|  double | [**dp\_ber\_evm\_db**](#function-dp_ber_evm_db) (const float \_Complex \* rx, size\_t rx\_len, size\_t lo, size\_t hi, int m) <br>_Self-referenced EVM (dB) over an EXPLICIT window_ `[lo, hi)` _._ |
|  double | [**dp\_ber\_evm\_ideal\_db**](#function-dp_ber_evm_ideal_db) (double esn0\_db) <br>_What_ [_**dp\_ber\_evm\_db()**_](ber__core_8h.md#function-dp_ber_evm_db) _reads on an ideal stream at_`esn0_db` _._ |
|  double | [**dp\_ber\_evm\_scatter\_floor\_db**](#function-dp_ber_evm_scatter_floor_db) (int m) <br>_EVM (dB) of an M-PSK constellation at a UNIFORMLY RANDOM rotation._  |
|  int64\_t | [**dp\_ber\_lock\_all**](#function-dp_ber_lock_all) (const uint8\_t \*const \* flags, size\_t n\_flags, size\_t n, size\_t sustain, double min\_frac, size\_t limit, size\_t \* which) <br>_The error-rate window's start: every lock flag sustained, inside the lock allocation._  |
|  int64\_t | [**dp\_ber\_lock\_symbol**](#function-dp_ber_lock_symbol) (const uint8\_t \* flags, size\_t flags\_len, size\_t sustain, double min\_frac) <br>_First symbol from which a verify-counted flag is SUSTAINED._  |
|  size\_t | [**dp\_ber\_lock\_transitions**](#function-dp_ber_lock_transitions) (const uint8\_t \* flags, const uint8\_t \* count\_at, size\_t flags\_len, size\_t from, int64\_t \* first) <br>_How often a lock flag changes after a point, and where it first does._  |
|  [**dp\_ber\_lock\_window\_t**](structdp__ber__lock__window__t.md) | [**dp\_ber\_lock\_window**](#function-dp_ber_lock_window) (const uint8\_t \* flags, size\_t flags\_len, size\_t n\_flags, size\_t limit, size\_t sustain, double min\_frac) <br>_When a link locked, and whether it stayed locked, in one call._  |
|  double | [**dp\_ber\_loss\_db**](#function-dp_ber_loss_db) (int m, double esn0\_db, double ser) <br>_Implementation loss: the dB a receiver gives away against theory._  |
|  double | [**dp\_ber\_qfunc**](#function-dp_ber_qfunc) (double x) <br>_Gaussian tail_ `Q(x) = P(N(0,1) > x)` _._ |
|  size\_t | [**dp\_ber\_settle\_from**](#function-dp_ber_settle_from) (size\_t budget, int64\_t timing\_lock, int64\_t carrier\_lock) <br>_Combine an analytic settling budget with measured lock instants._  |
|  size\_t | [**dp\_ber\_settle\_syms**](#function-dp_ber_settle_syms) (double bn\_timing, double bn\_carrier) <br>_Symbols to discard before a steady-state measurement means anything._  |
|  double | [**dp\_ber\_theory\_ber**](#function-dp_ber_theory_ber) (int m, double esn0) <br>_Coherent GRAY-coded M-PSK bit error rate at Es/N0 (LINEAR). BPSK and Gray QPSK are exactly_ `Q(sqrt(2 Eb/N0))` _; 8PSK uses_`SER/log2 M` _, exact in the high-Es/N0 limit where an error lands on a neighbour. NAN for an M outside {2, 4, 8}._ |
|  double | [**dp\_ber\_theory\_ser**](#function-dp_ber_theory_ser) (int m, double esn0) <br>_Coherent M-PSK symbol error rate at matched-filter Es/N0 (LINEAR)._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_BER\_CONF**](ber__core_8h.md#define-dp_ber_conf)  `0.99`<br>_Default two-sided confidence level._  |
| define  | [**DP\_BER\_LAG\_SPAN**](ber__core_8h.md#define-dp_ber_lag_span)  `200`<br>_Default lag search half-width, symbols. Generous on purpose: group delay varies a lot with pulse shape and front end (RRC on the complex path needed -34), and a clipped search reported SER 0.48 on a perfect receiver._  |
| define  | [**DP\_BER\_MAX\_LAGS**](ber__core_8h.md#define-dp_ber_max_lags)  `2048`<br>_Largest lag search the fixed-size scratch supports._  |
| define  | [**DP\_BER\_SYNC\_PFA**](ber__core_8h.md#define-dp_ber_sync_pfa)  `1e-6`<br>_False-alarm probability of the meter's checks: the whole search of the align gate by default, and a report's "beats theory" verdict. One budget, so that neither is the weaker._  |
| define  | [**DP\_BER\_SYNC\_SYMS**](ber__core_8h.md#define-dp_ber_sync_syms)  `256u`<br>_Default marker length when aligning on a stretch of truth._  |
| define  | [**DP\_BER\_TARGET\_ERRORS**](ber__core_8h.md#define-dp_ber_target_errors)  `200u`<br>_Default error target: ~7% relative standard error (_ `1/sqrt(r)` _)._ |
| define  | [**DP\_BER\_TARGET\_SER**](ber__core_8h.md#define-dp_ber_target_ser)  `1e-3`<br>_Default operating point: the SER a characterisation anchors at._  |

## Detailed Description


**An error rate is a measurement, and this module is its instrument.** Every confidently-wrong receiver number this project has produced came from one of three places, and each has a gate here. A measurement that has not passed all three is not a result:



* **Is it SETTLED?** A second-order loop needs ~5/Bn symbols; two cascaded loops ADD their budgets; joint tracking DOUBLES the sum. So the floor is `2*(5/bn_timing + 5/bn_carrier)` — [**dp\_ber\_settle\_syms()**](ber__core_8h.md#function-dp_ber_settle_syms) — and the window must additionally clear every lock indicator the receiver publishes, plus the handover instant again when one is enabled. Measuring inside that window measures settling and reports it as steady state: measured cost, -9.0 dB EVM where the settled answer is -23.2 dB, and SER 5.9x the coherent bound where the settled answer is 1.7x.
* **Have we counted enough ERRORS?** Fix the ERROR count and let the symbol count fall out (inverse binomial sampling). The relative standard error is then `1/sqrt(r)` — a function of the error count ALONE — so the error target IS the precision. Stopping on a fixed symbol count makes precision depend on the very rate being measured: 20 000 symbols at SER 1e-3 gives ~20 errors and ~22% relative error, which reads as real seed-to-seed variation in the receiver and is not.
* **Does it MAKE SENSE?** Cross-check against measurements that cannot fail the same way: the truth-free EVM ([**dp\_ber\_evm\_scatter\_floor\_db()**](ber__core_8h.md#function-dp_ber_evm_scatter_floor_db) bounds what it can prove) and the coherent theory curve ([**dp\_ber\_theory\_ser()**](ber__core_8h.md#function-dp_ber_theory_ser)).




### The alignment is DETECTED, never searched



The historic footgun is scoring `min over (lag, rotation)` of the error count. That is not a measurement of the receiver, it is an optimisation over the answer, and it fails both ways: a wide search on a short window finds a lucky low-error alignment on garbage (false PASS), and a narrow one misses the true alignment on a healthy receiver and reports chance (false FLOOR). Both have shipped here — a committed "~12 dB floor" that was really ~5 dB, and an "SER 0.48" on a receiver running at 0.0000 that needed lag -34.


[**dp\_ber\_meter\_align()**](ber__meter__core_8h.md#function-dp_ber_meter_align) _detects_ the alignment instead, correlating against a known marker (a sync word, a PN code period, or — in a simulation, where truth exists — a stretch of the truth sequence itself). It returns the lag and the absolute carrier phase from the correlation peak, gated by a false-alarm probability through the canonical detection primitives and Sidak-corrected over the lags searched. A marker too short to identify an alignment reports `ok = 0` rather than a plausible wrong lag, and the marker's own symbols are excluded from scoring so the symbols that fixed the alignment cannot also flatter the rate.



### Reuse, not re-derivation



Nothing numeric is invented here. The confidence interval is the exact Gamma/chi-square one and its quantiles come from `dp_det_threshold()` / `dp_det_threshold_noncoherent()` — doppler's own inverse regularized incomplete gamma, already validated in the detection module — rather than a second copy of a series/continued-fraction kernel. Verified bit-identical to SciPy's `chi2.ppf` at r = 1, 2, 20, 200 and 1000. Gray coding comes from `mpsk`, the blind SNR from `snr`. 



    
## Public Types Documentation




### enum ber\_\_core\_8h\_1a06fc87d81c62e9abb8790b6e5713c55b 

_Why an alignment was refused:_ [_**dp\_ber\_align\_t**_](structdp__ber__align__t.md) _'s_`refusal` _, and by name in Python,_`BerMeter.align_refusal` _._
```C++
enum ber__core_8h_1a06fc87d81c62e9abb8790b6e5713c55b {
    DP_BER_REFUSAL_UNTRIED = 0,
    DP_BER_REFUSAL_NONE = 1,
    DP_BER_REFUSAL_TOO_SHORT = 2,
    DP_BER_REFUSAL_NOT_DETECTED = 3,
    DP_BER_REFUSAL_AT_EDGE = 4,
    DP_BER_REFUSAL_AMBIGUOUS = 5,
    DP_BER_REFUSAL_NO_MARKER = 6,
    DP_BER_REFUSAL_WRONG_TRUTH = 7
};
```




<hr>
## Public Functions Documentation




### function dp\_ber\_confidence 

_Confidence interval for a run stopped on an ERROR count._ 
```C++
dp_rate_interval_t dp_ber_confidence (
    size_t errors,
    size_t symbols,
    double conf
) 
```



Both quantiles come from doppler's own inverse regularized incomplete gamma rather than a second copy of one: `det_threshold_noncoherent(q, r)` returns the `b` with `marcum_q(r, 0, b) = q`, and `marcum_q(r, 0, b) = Q(r, b^2/2)`, so `chi2_q(2r)/2 = 0.5 * det_threshold_noncoherent(1-q, r)^2`. At `r = 1` that reduces to the closed form and the interval is `[-ln(1-a/2)/N, -ln(a/2)/N]` — no normal approximation anywhere, so it stays honest at the small error counts where a Wald interval is worst. Verified bit-identical to SciPy's `chi2.ppf` at r = 1, 2, 20, 200 and 1000.


With `r = 0` there is no point estimate, but the one-sided upper limit `-ln(alpha)/N` still holds and is returned — the honest way to report "no errors in N symbols".


The Gamma law is exact as errors become rare. Where they are not, as in a handful of frames, the interval is wider than it need be, and its upper limit is held at 1, which no rate exceeds (doppler#4120). For a rate over a FIXED number of trials use [**dp\_det\_rate\_interval()**](detection__core_8h.md#function-dp_det_rate_interval) instead.




**Parameters:**


* `errors` Errors counted, r. 
* `symbols` Trials counted, N (symbols, or bits for a BER). 
* `conf` Two-sided confidence level in (0, 1); anything else selects [**DP\_BER\_CONF**](ber__core_8h.md#define-dp_ber_conf) (0.99). 



**Returns:**

The interval. `p_hat` is `(r-1)/(N-1)` for r &gt;= 2 and the naive `r/N` at r = 1; at r = 0 it is 0 with `lo` 0 and `hi` the one-sided limit; with N = 0 it is NAN, `lo` 0, `hi` 1 and `rel` infinite. `rel` is `1/sqrt(r)` (infinite at r = 0). No limit is above 1. 
```C++
>>> from doppler.ber import ber_confidence
>>> r = ber_confidence(200, 100_000)
>>> round(r.p_hat, 5), round(r.lo, 5), round(r.hi, 5)
(0.00199, 0.00165, 0.00238)
>>> ber_confidence(1, 3).hi
1.0
```
 





        

<hr>



### function dp\_ber\_esn0\_db\_for\_ser 

_Es/N0 (dB) at which the coherent bound equals_ `ser` _._
```C++
double dp_ber_esn0_db_for_ser (
    int m,
    double ser
) 
```



How an implementation loss is quoted honestly: convert the MEASURED rate to the Es/N0 theory would need to produce it, and subtract. A loss in dB is comparable across M and across operating points; a ratio of rates is not.


Bisects [**dp\_ber\_theory\_ser()**](ber__core_8h.md#function-dp_ber_theory_ser), which is monotone decreasing, over -10 to 40 dB. The endpoints are in-bracket: a rate equal to the bound at either end returns that end.




**Parameters:**


* `m` Constellation order: 2, 4 or 8. 
* `ser` Measured symbol error rate, in (0, 1). 



**Returns:**

The Es/N0 in dB, or NAN when no Es/N0 from -10 to 40 dB produces the rate: `ser <= 0` (a zero SER is a perfect link, which no finite Es/N0 yields), `ser` above the bound at -10 dB (a rate the link cannot reach even at -10 dB), and `ser` below the bound at 40 dB, and an M outside {2, 4, 8}. Those are NOT clamped to -10 or 40: a bracket value reads like a measurement, so an out-of-range rate would fabricate an answer. Test for it with isnan(), and write gates as `!(loss <= limit)`: a `loss > limit` comparison is false for NaN and passes silently.


`dp_ber_esn0_db_for_ser (2, 0.0)` is NAN; `dp_ber_esn0_db_for_ser (2, 1e-3)` is 6.79 dB, the BPSK SER=1e-3 anchor. 


        

<hr>



### function dp\_ber\_evm\_db 

_Self-referenced EVM (dB) over an EXPLICIT window_ `[lo, hi)` _._
```C++
double dp_ber_evm_db (
    const float _Complex * rx,
    size_t rx_len,
    size_t lo,
    size_t hi,
    int m
) 
```



Scores each symbol against the stream's OWN hard decision, with the constellation rotation estimated from the data — so it references neither the transmitted symbols nor a lag, and cannot be fooled by an alignment search. At a matched-filter output the error vector IS the complex noise, so a locked stream reads near -(Es/N0)  exactly, the window being scaled to unit total power, [**dp\_ber\_evm\_ideal\_db()**](ber__core_8h.md#function-dp_ber_evm_ideal_db). EVM is an I/Q-plane quantity: there is no factor of two — that belongs to an I-only measurement, and quoting it flatters the result by 3 dB.


**Pass the real `m`**, and read the result against ber\_evm\_scatter\_floor\_db(m), never against 0 dB.


The window is EXPLICIT because BER and EVM must be measured on the SAME one. A convenience "back half" default silently scores a different window than the error rate did, and the two eventually disagree in a way that reads as a receiver defect rather than the harness bug it is.




**Parameters:**


* `rx` Symbol-rate complex samples (matched-filter output). NULL gives 0.0. 
* `rx_len` Number of samples in `rx`. 
* `lo` First symbol of the window (inclusive). 
* `hi` One past the last symbol; clamped to `rx_len`. 
* `m` Constellation order the stream carries (2, 4, 8, ...). 



**Returns:**

EVM in dB, 0.0 ("no lock") for a window under 20 symbols, or NAN for M &lt; 2, which is no constellation. 





        

<hr>



### function dp\_ber\_evm\_ideal\_db 

_What_ [_**dp\_ber\_evm\_db()**_](ber__core_8h.md#function-dp_ber_evm_db) _reads on an ideal stream at_`esn0_db` _._
```C++
double dp_ber_evm_ideal_db (
    double esn0_db
) 
```



The meter's NOISE floor, the counterpart of the scatter floor above: a perfectly synchronised stream at Es/N0 with no decision errors. The meter scales its window to unit TOTAL power, signal plus noise, so with `r = Es/N0` the error against the unit decision is `E|e|^2 = 2 - 2 sqrt(r/(1+r))`, which is NOT `1/r`: at 20 dB it reads -20.03 dB, at 10 dB -10.31 dB, at 5 dB -5.91 dB. A receiver's implementation loss is its EVM minus this, never its EVM plus Es/N0: against -Es/N0 an ideal receiver already reads 0.9 dB better at 5 dB, so that reference hides that much loss. Decision errors (below about 5 dB at BPSK) pull a real reading under this; it is the noise-only ideal, the same for every M.




**Parameters:**


* `esn0_db` Es/N0, dB. 



**Returns:**

The ideal reading in dB.



```C++
>>> from doppler.ber import ber_evm_ideal_db
>>> [round(ber_evm_ideal_db(e), 2) for e in (20.0, 10.0, 5.0)]
[-20.03, -10.31, -5.91]
```
 


        

<hr>



### function dp\_ber\_evm\_scatter\_floor\_db 

_EVM (dB) of an M-PSK constellation at a UNIFORMLY RANDOM rotation._ 
```C++
double dp_ber_evm_scatter_floor_db (
    int m
) 
```



The FLOOR of a self-referenced EVM: what a completely destroyed constant-modulus constellation reads. Slicing a unit-modulus point at a uniformly random phase to its nearest of M neighbours leaves `E|e|^2 = 2 - 2 sin(pi/M)/(pi/M)`: **-1.4 dB at BPSK, -7.0 at QPSK, -12.9 at 8PSK**.


**Any fixed EVM threshold must be stated against this, never against 0 dB.** "Scattered reads ~0 dB" is the BPSK limit only. At 8PSK a stream with no carrier recovery at all reads -12.9 dB — which is also what a perfectly healthy 13 dB link reads — so a `< -12.0` assertion is satisfied by pure noise. That was live in this repo's own receiver tests until 2026-07-27. The room between "on the bound at the SER=1e-3 anchor" and "completely broken" collapses as M grows: 5.4 dB at BPSK, 3.3 at QPSK, 2.8 at 8PSK, so at high M the EVM cannot carry a verdict by itself.




**Parameters:**


* `m` Constellation order; any M &gt;= 2. 



**Returns:**

The floor in dB, or NAN for M &lt; 2, which is no constellation. 





        

<hr>



### function dp\_ber\_lock\_all 

_The error-rate window's start: every lock flag sustained, inside the lock allocation._ 
```C++
int64_t dp_ber_lock_all (
    const uint8_t *const * flags,
    size_t n_flags,
    size_t n,
    size_t sustain,
    double min_frac,
    size_t limit,
    size_t * which
) 
```



A link is scored from the moment it is observed locked, not from an analytic settle budget. Each flag's sustained index is [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol)'s (`sustain` up in a row, then `min_frac` of the rest), and the window opens at the LATEST of them: every flag the link needs is up and stays up. A flag that never sustains, or a latest one past `limit`, is a link that did not lock inside its allocation; it is never scored, and the caller counts it as "not locked" instead (docs/design/async-dsss-receiver.md, "The error-rate window"). For AsyncDsssReceiver the flags are its status record's five: `locked`, `code_locked`, `carrier_locked`, `demod_carrier_locked` and `sync_locked`.


The flags share one time base, whatever it is (symbols or blocks), and `limit` is in it.




**Parameters:**


* `flags` `n_flags` arrays of `n` flags each, nonzero = up. 
* `n_flags` How many flags must all sustain (&gt;= 1). 
* `n` Length of every flag array. 
* `sustain` Indices up in a row that open a sustained run; 0 selects 200, as [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol). 
* `min_frac` Fraction of the rest that must stay up; &lt;= 0 selects 0.9, as [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol). 
* `limit` The last index the window may open at. 
* `which` Out, may be NULL: the flag that decided  the latest one when locked, else the first that never sustained or was late. 



**Returns:**

The index the window opens at, or -1 when the link did not lock by `limit`. 
```C++
#include "doppler/ber/ber_core.h"
#include <stdio.h>
#include <string.h>
int main (void)
{
  uint8_t a[1000], b[1000];
  memset (a, 0, sizeof a);
  memset (b, 0, sizeof b);
  memset (a + 100, 1, 900); // up from 100 on
  memset (b + 300, 1, 700); // up from 300 on
  const uint8_t *fl[2] = { a, b };
  size_t which;
  long long at = dp_ber_lock_all (fl, 2, 1000, 200, 0.9, 1000, &which);
  printf ("%lld %zu\n", at, which);                     // 300 1
  // the same flags with the window due by index 250: not locked
  at = dp_ber_lock_all (fl, 2, 1000, 200, 0.9, 250, &which);
  printf ("%lld %zu\n", at, which);                     // -1 1
  return 0;
}
```
 





        

<hr>



### function dp\_ber\_lock\_symbol 

_First symbol from which a verify-counted flag is SUSTAINED._ 
```C++
int64_t dp_ber_lock_symbol (
    const uint8_t * flags,
    size_t flags_len,
    size_t sustain,
    double min_frac
) 
```



"Sustained" is `sustain` consecutive symbols high AND at least `min_frac` of everything after that point high too. Both halves carry weight: the run rejects a single lucky decision, the fraction rejects a detector that declares early then flaps. Dating the lock by the FINAL contiguous run instead is right with no noise and badly wrong with it — one late dip once moved a reported lock from 415 to 2286 and left no measurement window.




**Parameters:**


* `flags` Per-symbol lock flags, nonzero = locked; NULL gives -1. 
* `flags_len` Number of entries in `flags`. 
* `sustain` Consecutive locked symbols required; 0 selects 200. 
* `min_frac` Fraction of the remaining record that must be locked, in (0, 1]; a value &lt;= 0 (or NaN) selects 0.9. 



**Returns:**

The symbol index, or -1 for "never locked" — the honest answer, which forces the caller to say so rather than measure a transient. 64-bit, so an index past 2^31 symbols is returned whole rather than truncated. 





        

<hr>



### function dp\_ber\_lock\_transitions 

_How often a lock flag changes after a point, and where it first does._ 
```C++
size_t dp_ber_lock_transitions (
    const uint8_t * flags,
    const uint8_t * count_at,
    size_t flags_len,
    size_t from,
    int64_t * first
) 
```



The second half of "does this link work": [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol) says when a flag became sustained, and a working link then holds it  every change after that point is a toggle a user of the flag acts on. Counts each change of `flags` (nonzero = up) from index `from` on.


`count_at` chooses which indices are LOOKED AT; NULL looks at all. An index not looked at is skipped, not compared: the flag is read only where the caller says it means something (the data symbols of a frame whose code-only stretch carries no data, say), so a drop and recovery wholly inside a skipped stretch counts nothing, and a drop there that is still down at the next index looked at counts once, there.




**Parameters:**


* `flags` Per-index lock flags; NULL counts nothing. 
* `count_at` Per-index nonzero = look here, same length; or NULL. 
* `flags_len` Entries in `flags` (and `count_at`). 
* `from` First index considered, usually the sustained-lock index; the flag's value at the first index looked at from here on is the reference, not a change. 
* `first` Out, may be NULL: the index of the first change counted, or -1 when there is none. 



**Returns:**

Changes counted. 
```C++
#include "doppler/ber/ber_core.h"
#include <stdio.h>
int main (void)
{
  const uint8_t up[10]   = { 0, 1, 1, 1, 0, 0, 1, 1, 1, 1 };
  const uint8_t data[10] = { 1, 1, 1, 1, 0, 0, 1, 1, 1, 1 };
  int64_t first;
  // every index: the drop at 4 and the recovery at 6
  size_t all = dp_ber_lock_transitions (up, NULL, 10, 1, &first);
  printf ("%zu %lld\n", all, (long long)first);       // 2 4
  // indices 4 and 5 carry no data: the dip is never seen
  size_t seen = dp_ber_lock_transitions (up, data, 10, 1, &first);
  printf ("%zu %lld\n", seen, (long long)first);      // 0 -1
  return 0;
}
```
 





        

<hr>



### function dp\_ber\_lock\_window 

_When a link locked, and whether it stayed locked, in one call._ 
```C++
dp_ber_lock_window_t dp_ber_lock_window (
    const uint8_t * flags,
    size_t flags_len,
    size_t n_flags,
    size_t limit,
    size_t sustain,
    double min_frac
) 
```



[**dp\_ber\_lock\_all()**](ber__core_8h.md#function-dp_ber_lock_all) over a table of flags, then [**dp\_ber\_lock\_transitions()**](ber__core_8h.md#function-dp_ber_lock_transitions) of each flag from the window's start. Score from `at`; `changes` above 0 means the lock did not hold through the record.




**Parameters:**


* `flags` The flags one after another, `flags_len` / `n_flags` entries each, nonzero = up. In Python, a 2-D array with one row a flag, and its row count as `n_flags`. 
* `flags_len` Entries in all. 
* `n_flags` How many flags; 0 selects 1. 
* `limit` The last index the window may open at; 0 selects the whole record. 
* `sustain` Indices up in a row that open a sustained run; 0 selects 200, as [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol). 
* `min_frac` Fraction of the rest that must stay up; &lt;= 0 selects 0.9, as [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol). 



**Returns:**

The window. When the link did not lock, `at` is -1, `which` is the first flag that never sustained or was late, and there are no changes to count. A length that is not a whole number of flags is refused the same way. 
```C++
>>> import numpy as np
>>> from doppler.ber import ber_lock_window
>>> flags = np.zeros((2, 1000), np.uint8)
>>> flags[0, 100:] = 1                  # timing, up from 100
>>> flags[1, 300:] = 1                  # carrier, up from 300
>>> flags[1, 600:610] = 0               # and lost for ten symbols
>>> w = ber_lock_window(flags, n_flags=2)
>>> w.at, w.which, w.changes, w.first_change
(300, 1, 2, 600)
>>> ber_lock_window(flags, n_flags=2, limit=250).at
-1
```
 





        

<hr>



### function dp\_ber\_loss\_db 

_Implementation loss: the dB a receiver gives away against theory._ 
```C++
double dp_ber_loss_db (
    int m,
    double esn0_db,
    double ser
) 
```



`esn0_db - dp_ber_esn0_db_for_ser(m, ser)`: how much less Es/N0 the coherent bound needs for the rate measured. Positive is a loss. A loss in dB is comparable across constellations and operating points; a ratio of rates is not. BerMeter.loss() gives the same with its interval.




**Parameters:**


* `m` Constellation order: 2, 4 or 8. 
* `esn0_db` Matched-filter Es/N0 of the measurement, dB. 
* `ser` Measured SYMBOL error rate. For BPSK it is the bit error rate too. 



**Returns:**

The loss in dB, or NAN wherever [**dp\_ber\_esn0\_db\_for\_ser()**](ber__core_8h.md#function-dp_ber_esn0_db_for_ser) is: a rate of 0 is not a loss of 0 dB, it is no measurement of one. 
```C++
>>> from doppler.ber import ber_loss_db, ber_theory_ser
>>> round(ber_loss_db(4, 10.0, ber_theory_ser(4, 10 ** 0.9)), 6)
1.0
>>> ber_loss_db(4, 10.0, 0.0)
nan
```
 





        

<hr>



### function dp\_ber\_qfunc 

_Gaussian tail_ `Q(x) = P(N(0,1) > x)` _._
```C++
double dp_ber_qfunc (
    double x
) 
```





**Parameters:**


* `x` Threshold in standard deviations; any real value. 



**Returns:**

`0.5 * erfc(x / sqrt(2))`, between 0 and 1. 
```C++
>>> from doppler.ber import ber_qfunc
>>> ber_qfunc(0.0), round(ber_qfunc(1.959964), 4)
(0.5, 0.025)
```
 





        

<hr>



### function dp\_ber\_settle\_from 

_Combine an analytic settling budget with measured lock instants._ 
```C++
size_t dp_ber_settle_from (
    size_t budget,
    int64_t timing_lock,
    int64_t carrier_lock
) 
```



The POLICY for where a steady-state window may start, in one place: `max(budget, timing lock, carrier lock)`. The analytic budget and the receiver's own indicators are both fallible in the SAME direction, so whichever settles last decides.


There was a fourth term until doppler#877. A receiver that handed the carrier from an NDA discriminator to a decision-directed one settled last of all — the handover fired after every lock indicator and the new loop then had its own transient, so it contributed `its instant + the budget again` (measured on 8PSK at its SER=1e-3 anchor: handover at symbol 2525 against a 2000-symbol budget, and 5.95x the coherent bound if the window started at 2000 rather than 4525). No receiver in this library hands over any more, so the term went with the handover rather than remaining as an argument that could only be passed -1.


Pass -1 for any indicator the receiver does not publish (which is what [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol) returns for "never locked"). **A -1 timing or carrier lock means there is NO valid steady-state window** — check that yourself before trusting the return.




**Parameters:**


* `budget` [**dp\_ber\_settle\_syms()**](ber__core_8h.md#function-dp_ber_settle_syms) of the loops in use. 
* `timing_lock` [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol) of the timing flag, or -1. 
* `carrier_lock` [**dp\_ber\_lock\_symbol()**](ber__core_8h.md#function-dp_ber_lock_symbol) of the carrier flag, or -1. 



**Returns:**

First symbol of the measurement window. 





        

<hr>



### function dp\_ber\_settle\_syms 

_Symbols to discard before a steady-state measurement means anything._ 
```C++
size_t dp_ber_settle_syms (
    double bn_timing,
    double bn_carrier
) 
```



`2 * (5/bn_timing + 5/bn_carrier)`. Three factors, and skipping any of them produces a confident wrong number: 5/Bn per loop is the standard second-order settling time (in symbols, because both `bn` are normalised to the SYMBOL rate); the two budgets ADD because the loops are CASCADED (the carrier discriminator reads the on-time strobe, so it cannot converge until timing has); and the sum DOUBLES for joint tracking, where each loop sees the other's transient as a disturbance.


This is a floor, not the answer — take the max of it and every lock indicator the receiver publishes, plus the handover instant again if one is enabled. Pass a loop's `bn` as 0 if it is not running.




**Parameters:**


* `bn_timing` Timing-loop noise bandwidth, normalized to the symbol rate; &lt;= 0 drops that loop's term. 
* `bn_carrier` Carrier-loop noise bandwidth, normalized to the symbol rate; &lt;= 0 drops that loop's term. 



**Returns:**

The budget in symbols, truncated to an integer; 0 when neither loop runs. 





        

<hr>



### function dp\_ber\_theory\_ber 

_Coherent GRAY-coded M-PSK bit error rate at Es/N0 (LINEAR). BPSK and Gray QPSK are exactly_ `Q(sqrt(2 Eb/N0))` _; 8PSK uses_`SER/log2 M` _, exact in the high-Es/N0 limit where an error lands on a neighbour. NAN for an M outside {2, 4, 8}._
```C++
double dp_ber_theory_ber (
    int m,
    double esn0
) 
```





**Parameters:**


* `m` Constellation order: 2, 4 or 8. 
* `esn0` Es/N0 as a LINEAR ratio (not dB), &gt;= 0. A value &lt;= 0 (no signal) gives the chance rate 0.5, as [**dp\_ber\_theory\_ser()**](ber__core_8h.md#function-dp_ber_theory_ser) gives its own chance rate there; a negative ratio no longer reaches `sqrt` and returns NaN. 0.5 is a chosen value, not the formulas' limit: BPSK and QPSK reach it as esn0 -&gt; 0+, but 8PSK's `SER/log2 M` reaches 1/3, so its curve steps from 0.5 to 1/3 just above 0. 



**Returns:**

The bit error rate, or NAN for an unsupported M. 





        

<hr>



### function dp\_ber\_theory\_ser 

_Coherent M-PSK symbol error rate at matched-filter Es/N0 (LINEAR)._ 
```C++
double dp_ber_theory_ser (
    int m,
    double esn0
) 
```



`BPSK: Q(sqrt(2 Es/N0))`, `QPSK: 2 Q(sqrt(Es/N0))`, `8PSK: 2 Q(sqrt(2 Es/N0) sin(pi/8))` — the nearest-neighbour union bound, tight to well under a percent at any Es/N0 worth testing at.


**This is a COHERENT bound.** A differentially-decoded rate is ~2x it, because a differential decision fails when either of its two symbols is wrong (measured 1.88-2.11 across M and both receiver paths). Pairing a differential measurement with this curve invents a factor of two of "implementation loss".




**Parameters:**


* `m` Constellation order: 2, 4 or 8. 
* `esn0` Matched-filter Es/N0 as a LINEAR ratio (not dB). At or below 0 the chance rate is returned: 0.5 for BPSK, `1 - 1/M` otherwise. 



**Returns:**

The rate, or NAN for an M outside {2, 4, 8}: there is no closed form for it here, and another M's rate would be a fabricated answer. 





        

<hr>
## Macro Definition Documentation





### define DP\_BER\_CONF 

_Default two-sided confidence level._ 
```C++
#define DP_BER_CONF `0.99`
```




<hr>



### define DP\_BER\_LAG\_SPAN 

_Default lag search half-width, symbols. Generous on purpose: group delay varies a lot with pulse shape and front end (RRC on the complex path needed -34), and a clipped search reported SER 0.48 on a perfect receiver._ 
```C++
#define DP_BER_LAG_SPAN `200`
```




<hr>



### define DP\_BER\_MAX\_LAGS 

_Largest lag search the fixed-size scratch supports._ 
```C++
#define DP_BER_MAX_LAGS `2048`
```




<hr>



### define DP\_BER\_SYNC\_PFA 

_False-alarm probability of the meter's checks: the whole search of the align gate by default, and a report's "beats theory" verdict. One budget, so that neither is the weaker._ 
```C++
#define DP_BER_SYNC_PFA `1e-6`
```




<hr>



### define DP\_BER\_SYNC\_SYMS 

_Default marker length when aligning on a stretch of truth._ 
```C++
#define DP_BER_SYNC_SYMS `256u`
```




<hr>



### define DP\_BER\_TARGET\_ERRORS 

_Default error target: ~7% relative standard error (_ `1/sqrt(r)` _)._
```C++
#define DP_BER_TARGET_ERRORS `200u`
```




<hr>



### define DP\_BER\_TARGET\_SER 

_Default operating point: the SER a characterisation anchors at._ 
```C++
#define DP_BER_TARGET_SER `1e-3`
```



Anchoring at a fixed error rate rather than a fixed Es/N0 asks "does the
receiver meet its bound" at the same place on the curve for every constellation (per-M, 6.8 / 10.3 / 15.7 dB for BPSK / QPSK / 8PSK). 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ber/ber_core.h`

