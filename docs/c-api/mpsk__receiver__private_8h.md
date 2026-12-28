

# File mpsk\_receiver\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**mpsk\_receiver**](dir_7dd9db0064eee02f2344cc7ae60c611e.md) **>** [**mpsk\_receiver\_private.h**](mpsk__receiver__private_8h.md)

[Go to the source code of this file](mpsk__receiver__private_8h_source.md)

_MpskReceiver's steps() with each symbol's strobe time._ [More...](#detailed-description)

* `#include "doppler/mpsk_receiver/mpsk_receiver_core.h"`
* `#include <stddef.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* | [**dp\_\_mpsk\_receiver\_create\_ted**](#function-dp__mpsk_receiver_create_ted) (int m, double sps, size\_t m\_out, int pulse, double rrc\_beta, int rrc\_span, double bn\_carrier, double zeta, double bn\_timing, double lock\_thresh, double init\_norm\_freq, int differential, size\_t num\_phases, int agc, double bn\_agc\_ratio, int ted) <br>[_**dp\_mpsk\_receiver\_create()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create) _with the timing detector chosen._ |
|  int | [**dp\_\_mpsk\_receiver\_set\_block\_lock**](#function-dp__mpsk_receiver_set_block_lock) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, uint32\_t len, double pfa, uint32\_t n\_up, uint32\_t n\_down) <br>_Decide the carrier lock on blocks of symbols, for a composer that sizes it._  |
|  size\_t | [**dp\_\_mpsk\_receiver\_steps\_at**](#function-dp__mpsk_receiver_steps_at) ([**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, double \* at, size\_t max\_out) <br>[_**dp\_mpsk\_receiver\_steps()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps) _, also returning where each symbol's strobe sits on the input clock._ |




























## Detailed Description


Kept out of [**mpsk\_receiver\_core.h**](mpsk__receiver__core_8h.md) because its one caller is AsyncDsssReceiver's strobe-time probe (doppler#3177), in C. The same time on a standalone MpskReceiver's telemetry is doppler#3564. A `_private.h` is not exported from the shared library (check\_installed\_headers.py), and a public header must not include it. 


    
## Public Functions Documentation




### function dp\_\_mpsk\_receiver\_create\_ted 

[_**dp\_mpsk\_receiver\_create()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create) _with the timing detector chosen._
```C++
dp_mpsk_receiver_state_t * dp__mpsk_receiver_create_ted (
    int m,
    double sps,
    size_t m_out,
    int pulse,
    double rrc_beta,
    int rrc_span,
    double bn_carrier,
    double zeta,
    double bn_timing,
    double lock_thresh,
    double init_norm_freq,
    int differential,
    size_t num_phases,
    int agc,
    double bn_agc_ratio,
    int ted
) 
```



The public creates build the Gardner detector, and the public face has no `ted`: its one DTTL user is AsyncDsssReceiver, which passes DP\_RATESYNC\_TED\_DTTL here and exposes no knob of its own, and a knob nobody is asked to turn is not built. Adding it is a trailing `ted` init param on BOTH flavors' tomls (objects/mpsk\_receiver.toml and the real flavor's), so the two faces stay one declaration.


DTTL decides each rail by its sign: the nearest decision for BPSK and QPSK, so `m` = 2 and `m` = 4 are built with it, and not for 8PSK, so DTTL at `m` = 8 is refused (returns NULL). At `m` = 2 the DTTL built is the in-phase one (DP\_RATESYNC\_TED\_DTTL\_INPHASE): the carrier loop puts BPSK on the real rail, and the other rail's noise would only be added. The detector is packed in the timing loop's state blob as a reject key: a blob from a receiver on the other detector is refused by set\_state().




**Parameters:**


* `m` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create); 8 is refused with DP\_RATESYNC\_TED\_DTTL. 
* `sps` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `m_out` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `pulse` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `rrc_beta` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `rrc_span` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `bn_carrier` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `zeta` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `bn_timing` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `lock_thresh` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `init_norm_freq` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `differential` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `num_phases` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `agc` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `bn_agc_ratio` As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create). 
* `ted` DP\_RATESYNC\_TED\_GARDNER or DP\_RATESYNC\_TED\_DTTL; anything else is refused (returns NULL). 



**Returns:**

As [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create), or NULL on a refusal above. 





        

<hr>



### function dp\_\_mpsk\_receiver\_set\_block\_lock 

_Decide the carrier lock on blocks of symbols, for a composer that sizes it._ 
```C++
int dp__mpsk_receiver_set_block_lock (
    dp_mpsk_receiver_state_t * state,
    uint32_t len,
    double pfa,
    uint32_t n_up,
    uint32_t n_down
) 
```



[**dp\_mpsk\_receiver\_get\_lock()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_get_lock) is then the last block's ratio of sums of `I^2 - Q^2` over `I^2 + Q^2` ([**dp\_carrier\_nda\_block\_step()**](carrier__nda__core_8h.md#function-dp_carrier_nda_block_step)), and the lock detector takes one look a block, against the exact threshold at `pfa` both ways. The default is the EMA of the per-symbol statistic. The length is a reject key in the state blob. Its one caller is AsyncDsssReceiver (doppler#4040), so there is no public knob.




**Parameters:**


* `state` Must be non-NULL; BPSK only. 
* `len` Symbols a block, 2 to DP\_CARRIER\_NDA\_BLOCK\_MAX\_LEN. 
* `pfa` A block's false-alarm rate on noise, in (0, 0.5). 
* `n_up` Blocks in a row over it to declare, &gt;= 1. 
* `n_down` Blocks in a row under it to drop, &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID with nothing changed. 





        

<hr>



### function dp\_\_mpsk\_receiver\_steps\_at 

[_**dp\_mpsk\_receiver\_steps()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps) _, also returning where each symbol's strobe sits on the input clock._
```C++
size_t dp__mpsk_receiver_steps_at (
    dp_mpsk_receiver_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    double * at,
    size_t max_out
) 
```



The symbols, and everything the call does to the loops and their telemetry, are [**dp\_mpsk\_receiver\_steps()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps)'s bit for bit: both are the one steps body, this with its `at` and steps() with a literal NULL, through the same push and the one fold. `_test_strobes_change_nothing` (test\_async\_dsss\_receiver\_core.c) holds that through the one caller: its symbols and records are byte-identical with and without this path.


Beside each `out[k]`, `at[k]` is the input-sample time of its strobe's CONTENT, relative to `x`[0]: the terminal resampler's tick (its newest loaded sample plus the accumulator's fraction), carried through the decimation ahead of it, less the cascade's group delay (dp\_\_RateConverter\_pos\_to\_input()). So it is where in the input stream the decided symbol's energy sits, not when it was computed, and it moves with everything the timing loop has steered. An I&D symbol's content is its centre: a strobe on time reads half a symbol past the symbol's first sample.


The complex face only, as [**dp\_mpsk\_receiver\_steps()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps): the real face ([**dp\_mpsk\_receiver\_create\_real()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create_real), [**dp\_mpsk\_receiver\_steps\_real()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps_real)) has an R2C stage this does not place yet (doppler#3564).




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input samples. 
* `x_len` Their count. 
* `out` Symbols, as [**dp\_mpsk\_receiver\_steps()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps). 
* `at` Their strobe times, parallel to `out`. Must be non-NULL. 
* `max_out` Capacity of `out` and `at`. 



**Returns:**

Number of symbols written. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/mpsk_receiver/mpsk_receiver_private.h`

