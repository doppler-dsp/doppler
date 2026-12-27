

# Struct dp\_dll\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_dll\_state\_t**](structdp__dll__state__t.md)



_DLL state._ [More...](#detailed-description)

* `#include <dll_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  float \_Complex | [**acc\_e**](#variable-acc_e)  <br> |
|  float \_Complex | [**acc\_l**](#variable-acc_l)  <br> |
|  float \_Complex | [**acc\_o**](#variable-acc_o)  <br> |
|  float \_Complex | [**acc\_p**](#variable-acc_p)  <br> |
|  double | [**aid\_alpha**](#variable-aid_alpha)  <br> |
|  size\_t | [**aid\_best**](#variable-aid_best)  <br> |
|  uint64\_t | [**aid\_count**](#variable-aid_count)  <br> |
|  uint64\_t | [**aid\_last\_end**](#variable-aid_last_end)  <br> |
|  size\_t | [**aid\_len**](#variable-aid_len)  <br> |
|  size\_t | [**aid\_nhyp**](#variable-aid_nhyp)  <br> |
|  double \* | [**aid\_power**](#variable-aid_power)  <br> |
|  size\_t | [**aid\_ring**](#variable-aid_ring)  <br> |
|  float \_Complex \* | [**aid\_ring\_e**](#variable-aid_ring_e)  <br> |
|  float \_Complex \* | [**aid\_ring\_l**](#variable-aid_ring_l)  <br> |
|  float \_Complex \* | [**aid\_ring\_o**](#variable-aid_ring_o)  <br> |
|  float \_Complex \* | [**aid\_ring\_p**](#variable-aid_ring_p)  <br> |
|  double | [**bn**](#variable-bn)  <br> |
|  double | [**call\_n**](#variable-call_n)  <br> |
|  double | [**call\_ph0**](#variable-call_ph0)  <br> |
|  double | [**call\_ph1**](#variable-call_ph1)  <br> |
|  double | [**chip\_pos**](#variable-chip_pos)  <br> |
|  int64\_t \* | [**chunk\_at**](#variable-chunk_at)  <br> |
|  float \_Complex \* | [**chunk\_e**](#variable-chunk_e)  <br> |
|  float \_Complex \* | [**chunk\_l**](#variable-chunk_l)  <br> |
|  float \_Complex \* | [**chunk\_p**](#variable-chunk_p)  <br> |
|  int | [**coast**](#variable-coast)  <br> |
|  const uint8\_t \* | [**code**](#variable-code)  <br> |
|  [**dp\_nco\_state\_t**](structdp__nco__state__t.md) | [**code\_nco**](#variable-code_nco)  <br> |
|  double | [**code\_rate**](#variable-code_rate)  <br> |
|  double | [**ctrl\_i**](#variable-ctrl_i)  <br> |
|  double | [**ctrl\_p**](#variable-ctrl_p)  <br> |
|  double | [**disc\_pwr**](#variable-disc_pwr)  <br> |
|  uint64\_t | [**err\_n**](#variable-err_n)  <br> |
|  double | [**err\_sum**](#variable-err_sum)  <br> |
|  int | [**have\_prev\_epoch**](#variable-have_prev_epoch)  <br> |
|  uint32\_t | [**held\_inc**](#variable-held_inc)  <br> |
|  [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) | [**held\_lf**](#variable-held_lf)  <br> |
|  double | [**inc\_resid**](#variable-inc_resid)  <br> |
|  double | [**inv\_sps**](#variable-inv_sps)  <br> |
|  double | [**inv\_tsamps**](#variable-inv_tsamps)  <br> |
|  double | [**inv\_tsamps2**](#variable-inv_tsamps2)  <br> |
|  double | [**inv\_tsamps\_sf**](#variable-inv_tsamps_sf)  <br> |
|  double | [**inv\_upd**](#variable-inv_upd)  <br> |
|  float \_Complex \* | [**last\_backward\_p**](#variable-last_backward_p)  <br> |
|  float \_Complex \* | [**last\_e**](#variable-last_e)  <br> |
|  double | [**last\_error**](#variable-last_error)  <br> |
|  float \_Complex \* | [**last\_l**](#variable-last_l)  <br> |
|  [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) | [**lf**](#variable-lf)  <br> |
|  [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) | [**lock**](#variable-lock)  <br> |
|  double | [**lock\_alpha**](#variable-lock_alpha)  <br> |
|  size\_t | [**lock\_count**](#variable-lock_count)  <br> |
|  uint64\_t | [**lock\_n**](#variable-lock_n)  <br> |
|  size\_t | [**lock\_nz**](#variable-lock_nz)  <br> |
|  double | [**lock\_stat**](#variable-lock_stat)  <br> |
|  double | [**lock\_sum**](#variable-lock_sum)  <br> |
|  double | [**look\_offset\_pwr**](#variable-look_offset_pwr)  <br> |
|  double | [**look\_prompt\_amp**](#variable-look_prompt_amp)  <br> |
|  size\_t | [**n\_looks**](#variable-n_looks)  <br> |
|  double | [**noise\_ema**](#variable-noise_ema)  <br> |
|  double | [**noise\_guard**](#variable-noise_guard)  <br> |
|  double | [**off\_chips**](#variable-off_chips)  <br> |
|  double | [**out\_level**](#variable-out_level)  <br> |
|  uint32\_t | [**out\_level\_n**](#variable-out_level_n)  <br> |
|  int | [**owns\_code**](#variable-owns_code)  <br> |
|  double | [**rate\_aid**](#variable-rate_aid)  <br> |
|  double | [**rate\_i**](#variable-rate_i)  <br> |
|  double | [**rate\_p**](#variable-rate_p)  <br> |
|  uint32\_t | [**rng**](#variable-rng)  <br> |
|  float \* | [**rtab**](#variable-rtab)  <br> |
|  double | [**seed\_chip**](#variable-seed_chip)  <br> |
|  double | [**seg\_chips**](#variable-seg_chips)  <br> |
|  size\_t | [**seg\_idx**](#variable-seg_idx)  <br> |
|  double | [**seg\_norm**](#variable-seg_norm)  <br> |
|  size\_t | [**segments**](#variable-segments)  <br> |
|  size\_t | [**sf**](#variable-sf)  <br> |
|  double | [**spacing**](#variable-spacing)  <br> |
|  double | [**sps**](#variable-sps)  <br> |
|  float \_Complex \* | [**sums**](#variable-sums)  <br> |
|  double | [**sym\_period**](#variable-sym_period)  <br> |
|  uint32\_t | [**tap\_grid**](#variable-tap_grid)  <br> |
|  uint32\_t | [**tap\_off**](#variable-tap_off)  <br> |
|  uint32\_t | [**tap\_spacing**](#variable-tap_spacing)  <br> |
|  [**dp\_dll\_tlm\_t**](structdp__dll__tlm__t.md) | [**tlm**](#variable-tlm)  <br> |
|  float \_Complex | [**win\_p**](#variable-win_p)  <br> |
|  int | [**wrap\_await**](#variable-wrap_await)  <br> |
|  int | [**wrap\_pending**](#variable-wrap_pending)  <br> |
|  double | [**zeta**](#variable-zeta)  <br> |












































## Detailed Description


Allocate with [**dp\_dll\_create()**](dll__core_8h.md#function-dp_dll_create) (copies the code), or embed by value and [**dp\_dll\_init()**](dll__core_8h.md#function-dp_dll_init) (borrows the caller's code). The loop filter `lf` is a public sub-component so the inline composition helpers can drive it; treat the correlator accumulators and code-phase fields as internal. 


    
## Public Attributes Documentation




### variable acc\_e 

```C++
float _Complex dp_dll_state_t::acc_e;
```



early correlator accumulator. 
 


        

<hr>



### variable acc\_l 

```C++
float _Complex dp_dll_state_t::acc_l;
```



late correlator accumulator. 
 


        

<hr>



### variable acc\_o 

```C++
float _Complex dp_dll_state_t::acc_o;
```



offset (noise) correlator accumulator. 
 


        

<hr>



### variable acc\_p 

```C++
float _Complex dp_dll_state_t::acc_p;
```



prompt correlator accumulator. 
 


        

<hr>



### variable aid\_alpha 

```C++
double dp_dll_state_t::aid_alpha;
```



EMA over symbols of each window's power. 
 


        

<hr>



### variable aid\_best 

```C++
size_t dp_dll_state_t::aid_best;
```



current best hypothesis (the timing). 
 


        

<hr>



### variable aid\_count 

```C++
uint64_t dp_dll_state_t::aid_count;
```



partials seen since enable (ring index). 


        

<hr>



### variable aid\_last\_end 

```C++
uint64_t dp_dll_state_t::aid_last_end;
```



one past the last look's last partial; the next look's window must start there or later, so no two looks share noise (the best hypothesis flips between overlapping neighbours on noise, #1264). 
 


        

<hr>



### variable aid\_len 

```C++
size_t dp_dll_state_t::aid_len;
```



coherent window length L, partials. 
 


        

<hr>



### variable aid\_nhyp 

```C++
size_t dp_dll_state_t::aid_nhyp;
```



boundary-phase hypotheses Q = ceil(P). 
 


        

<hr>



### variable aid\_power 

```C++
double* dp_dll_state_t::aid_power;
```



per-hypothesis window-power EMA (Q). 
 


        

<hr>



### variable aid\_ring 

```C++
size_t dp_dll_state_t::aid_ring;
```



ring capacity, partials (power of two). 
 


        

<hr>



### variable aid\_ring\_e 

```C++
float _Complex* dp_dll_state_t::aid_ring_e;
```



last `aid_ring` early partials. 
 


        

<hr>



### variable aid\_ring\_l 

```C++
float _Complex* dp_dll_state_t::aid_ring_l;
```



last `aid_ring` late partials. 
 


        

<hr>



### variable aid\_ring\_o 

```C++
float _Complex* dp_dll_state_t::aid_ring_o;
```



last `aid_ring` offset (noise) partials. 


        

<hr>



### variable aid\_ring\_p 

```C++
float _Complex* dp_dll_state_t::aid_ring_p;
```



last `aid_ring` partial prompts. 
 


        

<hr>



### variable bn 

```C++
double dp_dll_state_t::bn;
```



loop noise bandwidth (retained). 
 


        

<hr>



### variable call\_n 

```C++
double dp_dll_state_t::call_n;
```



... its samples; the three are what [**dp\_dll\_get\_code\_wraps()**](dll__core_8h.md#function-dp_dll_get_code_wraps) reads. 
 


        

<hr>



### variable call\_ph0 

```C++
double dp_dll_state_t::call_ph0;
```



Scratch, as win\_p: the code phase the last steps() call began at, chips ... 
 


        

<hr>



### variable call\_ph1 

```C++
double dp_dll_state_t::call_ph1;
```



... and ended at ... 
 


        

<hr>



### variable chip\_pos 

```C++
double dp_dll_state_t::chip_pos;
```



current prompt code phase, chips; DERIVED from code\_nco.phase on every dp\_dll\_accumulate, never independently accumulated. 
 


        

<hr>



### variable chunk\_at 

```C++
int64_t* dp_dll_state_t::chunk_at;
```



The sample each of this epoch's partials closed on, counted from the last call's first: below 0 from the next call on. 
 


        

<hr>



### variable chunk\_e 

```C++
float _Complex* dp_dll_state_t::chunk_e;
```



this epoch's per-chunk early sums. 
 


        

<hr>



### variable chunk\_l 

```C++
float _Complex* dp_dll_state_t::chunk_l;
```



this epoch's per-chunk late sums. 
 


        

<hr>



### variable chunk\_p 

```C++
float _Complex* dp_dll_state_t::chunk_p;
```



this epoch's per-chunk prompt sums; Python's `partial_sums`. 
 


        

<hr>



### variable coast 

```C++
int dp_dll_state_t::coast;
```



1: the loop holds  the discriminator is not filtered and phase\_inc is not steered, the NCO advances at the rate of the last [**dp\_dll\_hold\_here()**](dll__core_8h.md#function-dp_dll_hold_here) (its filter restored on entry), the lock detector still looks. See [**dp\_dll\_set\_coast()**](dll__core_8h.md#function-dp_dll_set_coast). 
 


        

<hr>



### variable code 

```C++
const uint8_t* dp_dll_state_t::code;
```



spreading code, one period (0/1 chips). 
 


        

<hr>



### variable code\_nco 

```C++
dp_nco_state_t dp_dll_state_t::code_nco;
```



fixed-point code-phase NCO (phase/phase\_inc). 


        

<hr>



### variable code\_rate 

```C++
double dp_dll_state_t::code_rate;
```



the loop's own rate, chips per nominal chip (~1.0): 1 + the loop filter output (its integrator alone at segments == 1), without the rate aid, so the code runs at code\_rate + rate\_aid. It is read before the NCO truncates its command to a whole phase step of sf\*sps/2^32 chips per chip, so a settled reading sits up to one step above the rate the loop carries. 
 


        

<hr>



### variable ctrl\_i 

```C++
double dp_dll_state_t::ctrl_i;
```



integrator -&gt; phase\_inc, per inv\_upd. 
 


        

<hr>



### variable ctrl\_p 

```C++
double dp_dll_state_t::ctrl_p;
```



kp\*e -&gt; phase\_inc, per inv\_upd. 
 


        

<hr>



### variable disc\_pwr 

```C++
double dp_dll_state_t::disc_pwr[3];
```



\|E\|^2, \|L\|^2 and \|P\|^2 the last steer read. 


        

<hr>



### variable err\_n 

```C++
uint64_t dp_dll_state_t::err_n;
```



steers in err\_sum. 
 


        

<hr>



### variable err\_sum 

```C++
double dp_dll_state_t::err_sum;
```



the discriminator summed since the last [**dp\_dll\_take\_error()**](dll__core_8h.md#function-dp_dll_take_error): every steer, coasting or not  the block-mean read a holder corrects a coasting loop on (§12.22). 
 


        

<hr>



### variable have\_prev\_epoch 

```C++
int dp_dll_state_t::have_prev_epoch;
```



0 until one full epoch has completed. 
 


        

<hr>



### variable held\_inc 

```C++
uint32_t dp_dll_state_t::held_inc;
```



phase\_inc as of the last [**dp\_dll\_hold\_here()**](dll__core_8h.md#function-dp_dll_hold_here). 


        

<hr>



### variable held\_lf 

```C++
dp_loop_filter_state_t dp_dll_state_t::held_lf;
```



the filter as of the last [**dp\_dll\_hold\_here()**](dll__core_8h.md#function-dp_dll_hold_here). 


        

<hr>



### variable inc\_resid 

```C++
double dp_dll_state_t::inc_resid;
```



the fraction of a phase-word step the last steer's conversion to `phase_inc` dropped, cycles per sample, from 0 to 2^-32 inclusive (see [**dp\_dll\_apply\_inc()**](dll__core_8h.md#function-dp_dll_apply_inc)): carried into the next steer, so a command under one step still moves the mean increment (the conversion truncates). 
 


        

<hr>



### variable inv\_sps 

```C++
double dp_dll_state_t::inv_sps;
```



1 / sps (per-sample chip advance scale). 
 


        

<hr>



### variable inv\_tsamps 

```C++
double dp_dll_state_t::inv_tsamps;
```



1 / (sf\*sps)  the nominal phase\_inc, cycles/sample; precomputed once (sf/sps are create-time invariants) so the tracking loop never divides by tsamps. 
 


        

<hr>



### variable inv\_tsamps2 

```C++
double dp_dll_state_t::inv_tsamps2;
```



1 / (sf\*sps)^2  segments&gt;1's ctrl scale. 


        

<hr>



### variable inv\_tsamps\_sf 

```C++
double dp_dll_state_t::inv_tsamps_sf;
```



1 / (sf\*sps\*sf)  segments&lt;=1's kp\*e/(sf) ctrl term's scale. 
 


        

<hr>



### variable inv\_upd 

```C++
double dp_dll_state_t::inv_upd;
```



1 / lf.t: one over the loop's update interval in epochs (1 per epoch; the symbol period in epochs once the aid is on). The filter's output is a correction per update; this turns it into the rate held over the interval. Precomputed with the gains, never in the loop. 
 


        

<hr>



### variable last\_backward\_p 

```C++
float _Complex* dp_dll_state_t::last_backward_p;
```



prev epoch's reversed-cumsum prompt; Python's `backward_sums`, saved from the PREVIOUS epoch's call. 
 


        

<hr>



### variable last\_e 

```C++
float _Complex* dp_dll_state_t::last_e;
```



prev epoch's per-chunk early sums. 
 


        

<hr>



### variable last\_error 

```C++
double dp_dll_state_t::last_error;
```



last discriminator output (loop stress). 


        

<hr>



### variable last\_l 

```C++
float _Complex* dp_dll_state_t::last_l;
```



prev epoch's per-chunk late sums. 
 


        

<hr>



### variable lf 

```C++
dp_loop_filter_state_t dp_dll_state_t::lf;
```



2nd-order code PI loop. 
 


        

<hr>



### variable lock 

```C++
dp_lockdet_state_t dp_dll_state_t::lock;
```



decision rule: thresholds + verify counters stepped on R at each N-look decision. 
 


        

<hr>



### variable lock\_alpha 

```C++
double dp_dll_state_t::lock_alpha;
```



EMA coefficient 1/L\_eff (L\_eff &gt;&gt; n\_looks). 


        

<hr>



### variable lock\_count 

```C++
size_t dp_dll_state_t::lock_count;
```



looks accumulated in the current window. 
 


        

<hr>



### variable lock\_n 

```C++
uint64_t dp_dll_state_t::lock_n;
```



decisions made since the detector's clear. 
 


        

<hr>



### variable lock\_nz 

```C++
size_t dp_dll_state_t::lock_nz;
```



noise looks folded in (cumulative-mean boot). 


        

<hr>



### variable lock\_stat 

```C++
double dp_dll_state_t::lock_stat;
```



last statistic R = sqrt(2 sum\|P\|^2/E\|O\|^2). 


        

<hr>



### variable lock\_sum 

```C++
double dp_dll_state_t::lock_sum;
```



running sum\|P\_k\|^2 over the current window. 


        

<hr>



### variable look\_offset\_pwr 

```C++
double dp_dll_state_t::look_offset_pwr;
```



the last look's offset-tap power \|O\|^2. 
 


        

<hr>



### variable look\_prompt\_amp 

```C++
double dp_dll_state_t::look_prompt_amp;
```



the last look's prompt magnitude \|P\|. 
 


        

<hr>



### variable n\_looks 

```C++
size_t dp_dll_state_t::n_looks;
```



non-coherent integration depth N. 
 


        

<hr>



### variable noise\_ema 

```C++
double dp_dll_state_t::noise_ema;
```



EMA of offset power; estimates E\|O\|^2. 
 


        

<hr>



### variable noise\_guard 

```C++
double dp_dll_state_t::noise_guard;
```



chips around P/E/L the offset must avoid. 
 


        

<hr>



### variable off\_chips 

```C++
double dp_dll_state_t::off_chips;
```



this look's offset code phase, whole chips. 


        

<hr>



### variable out\_level 

```C++
double dp_dll_state_t::out_level;
```



Running: the slowly tracked level the output is divided by, a mean of the look-back magnitude over DP\_DLL\_OUT\_LEVEL\_PERIODS periods (#2495). 


        

<hr>



### variable out\_level\_n 

```C++
uint32_t dp_dll_state_t::out_level_n;
```



Running: periods in out\_level, saturating at DP\_DLL\_OUT\_LEVEL\_PERIODS (its plain-mean start). Beside the int above, so the double below needs no padding. 
 


        

<hr>



### variable owns\_code 

```C++
int dp_dll_state_t::owns_code;
```



1 if [**dp\_dll\_destroy()**](dll__core_8h.md#function-dp_dll_destroy) frees `code`. 
 


        

<hr>



### variable rate\_aid 

```C++
double dp_dll_state_t::rate_aid;
```



carrier-aiding code-rate deviation (ratio, 0 = off): a fixed fractional bias summed into the sample-and-hold phase\_inc every epoch, on top of the loop's own ctrl. For physically-coupled Doppler, the caller sets this to carrier\_offset/carrier\_freq so the code NCO rides the code-rate dilation the code discriminator alone can't pull in at low SNR. See [**dp\_dll\_set\_rate\_aid()**](dll__core_8h.md#function-dp_dll_set_rate_aid). 
 


        

<hr>



### variable rate\_i 

```C++
double dp_dll_state_t::rate_i;
```



integrator -&gt; code\_rate - 1, per inv\_upd. 


        

<hr>



### variable rate\_p 

```C++
double dp_dll_state_t::rate_p;
```



kp\*e -&gt; code\_rate - 1, per inv\_upd. 


        

<hr>



### variable rng 

```C++
uint32_t dp_dll_state_t::rng;
```



xorshift32 state for the random offset. 
 


        

<hr>



### variable rtab 

```C++
float* dp_dll_state_t::rtab;
```



The replica's +-1 values on its half-chip grid, laid out for the correlate (dll\_core.c), so a tap reads its grid points without the wrap test or the chip-to-sign step [**dp\_dll\_replica\_word()**](dll__core_8h.md#function-dp_dll_replica_word) takes. Owned: [**dp\_dll\_create()**](dll__core_8h.md#function-dp_dll_create) builds it from the code when it can (a failed allocation leaves NULL), and [**dp\_dll\_destroy()**](dll__core_8h.md#function-dp_dll_destroy) frees it. NULL means none: [**dp\_dll\_init()**](dll__core_8h.md#function-dp_dll_init) allocates nothing, and [**dp\_dll\_steps()**](dll__core_8h.md#function-dp_dll_steps) reads the code instead, to the same values. Derived from `code`, so zeroed in blobs and kept across set\_state like it. 


        

<hr>



### variable seed\_chip 

```C++
double dp_dll_state_t::seed_chip;
```



create-time code phase, for reset. 
 


        

<hr>



### variable seg\_chips 

```C++
double dp_dll_state_t::seg_chips;
```



code phase per partial segment = sf/segments. 


        

<hr>



### variable seg\_idx 

```C++
size_t dp_dll_state_t::seg_idx;
```



samples integrated into the current chunk. 


        

<hr>



### variable seg\_norm 

```C++
double dp_dll_state_t::seg_norm;
```



nominal samples per segment (prompt scale). 


        

<hr>



### variable segments 

```C++
size_t dp_dll_state_t::segments;
```



partial correlations per epoch (1 = full). 


        

<hr>



### variable sf 

```C++
size_t dp_dll_state_t::sf;
```



code length (chips per period). 
 


        

<hr>



### variable spacing 

```C++
double dp_dll_state_t::spacing;
```



early/late tap offset, chips (e.g. 0.5). 
 


        

<hr>



### variable sps 

```C++
double dp_dll_state_t::sps;
```



samples per chip, finite and &gt;= 1. 
 


        

<hr>



### variable sums 

```C++
float _Complex* dp_dll_state_t::sums;
```



this epoch's running cumulative sum of chunk\_p; Python's `partial_sums .cumsum()`. Pure scratch (rebuilt every epoch boundary, never read across calls)  not part of the serialized state. 
 


        

<hr>



### variable sym\_period 

```C++
double dp_dll_state_t::sym_period;
```



data-symbol period, partials (0 = off). 
 


        

<hr>



### variable tap\_grid 

```C++
uint32_t dp_dll_state_t::tap_grid;
```



the grid origin, a quarter chip. 
 


        

<hr>



### variable tap\_off 

```C++
uint32_t dp_dll_state_t::tap_off;
```



`off_chips`. 
 


        

<hr>



### variable tap\_spacing 

```C++
uint32_t dp_dll_state_t::tap_spacing;
```



`spacing`. 
 


        

<hr>



### variable tlm 

```C++
dp_dll_tlm_t dp_dll_state_t::tlm;
```



live telemetry attachment; zeroed in blobs 


        

<hr>



### variable win\_p 

```C++
float _Complex dp_dll_state_t::win_p;
```



Scratch: the prompt's coherent sum over the code-period window the last epoch's look-back picked (find\_max\_power's winner), with or without the symbol-period aid; [**dp\_dll\_get\_window\_sum()**](dll__core_8h.md#function-dp_dll_get_window_sum). Written and read within one steps() call, so not state: zero in the blob. 
 


        

<hr>



### variable wrap\_await 

```C++
int dp_dll_state_t::wrap_await;
```



1: a put moved the phase BACKWARD across the wrap, so the samples up to the next wrap are the tail of an epoch already closed  the kernel dumps nothing until that wrap, discards the tail there and starts the epoch clean (#1287). 
 


        

<hr>



### variable wrap\_pending 

```C++
int dp_dll_state_t::wrap_pending;
```



1: a [**dp\_dll\_set\_code\_phase()**](dll__core_8h.md#function-dp_dll_set_code_phase) moved the phase FORWARD across the period wrap, so the wrap the epoch in progress was waiting for has in effect happened  the kernel closes that epoch on the next sample instead of folding a second period into it (#1287). 
 


        

<hr>



### variable zeta 

```C++
double dp_dll_state_t::zeta;
```



damping factor (retained). 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dll/dll_core.h`

