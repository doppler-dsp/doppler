

# File RateConverter\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**RateConverter**](dir_f243cfbf2f82d96e6953dd99cc2498dd.md) **>** [**RateConverter\_private.h**](RateConverter__private_8h.md)

[Go to the source code of this file](RateConverter__private_8h_source.md)

_A matched RateConverter's sizing internals: the lone-symbol eye and the outputs as a linear map._ [More...](#detailed-description)

* `#include "doppler/RateConverter/RateConverter_core.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_rc\_pre\_t**](structdp__rc__pre__t.md) <br>_The stages ahead of a matched converter's bank as one filter at its input rate: output_ `q` _of the last of them is_`sum_j g[j] x[a q + b - j]` _._ |
| struct | [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) <br>_What the output model and the eyes read from a matched converter, built once for a group of reads (#3514)._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_RateConverter\_derivative\_error**](#function-dp_rateconverter_derivative_error) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, size\_t n, const double \* delta, double \* e) <br>_The derivative detector's mean error at stated places, from the converter's tables: the curve_ [_**dp\_RateConverter\_derivative\_ted()**_](RateConverter__private_8h.md#function-dp_rateconverter_derivative_ted) _finds the zero and slope of._ |
|  int | [**dp\_RateConverter\_derivative\_ted**](#function-dp_rateconverter_derivative_ted) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, double \* zero, double \* slope) <br>_The derivative detector's zero and slope at lock, from the converter's tables: what RATESYNC\_TED\_DERIVATIVE divides by._  |
|  double | [**dp\_RateConverter\_get\_lone\_eye**](#function-dp_rateconverter_get_lone_eye) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s) <br>[_**dp\_RateConverter\_get\_data\_eye()**_](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) _for a lone symbol: the same sum with no neighbor._ |
|  int | [**dp\_RateConverter\_output\_model**](#function-dp_rateconverter_output_model) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, size\_t n\_out, const double \* at, const int \* deriv, double phase, int n0, size\_t n\_sym, double \* resp, double \* cov, uint32\_t \* arm, double \* es) <br>_The converter's outputs as a linear map of the symbols and the noise, from its tables: what a timing detector's statistics are computed from (docs/design/ratesync-timing.md, 9.4)._  |
|  void | [**dp\_rc\_reader\_close**](#function-dp_rc_reader_close) ([**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) \* r) <br>_Release what a reader holds and zero it. A NULL, zeroed or closed reader is a no-op; closing twice is safe._  |
|  int | [**dp\_rc\_reader\_open**](#function-dp_rc_reader_open) (const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* s, int with\_noise, [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) \* r) <br>_Open a reader on a matched converter with derivative tables._  |
|  int | [**dp\_rc\_reader\_output\_model**](#function-dp_rc_reader_output_model) (const [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) \* r, size\_t n\_out, const double \* at, const int \* deriv, double phase, int n0, size\_t n\_sym, double \* resp, double \* cov, uint32\_t \* arm, double \* es) <br>[_**dp\_RateConverter\_output\_model()**_](RateConverter__private_8h.md#function-dp_rateconverter_output_model) _from an open reader._ |




























## Detailed Description


Kept out of [**RateConverter\_core.h**](RateConverter__core_8h.md) because no caller outside the library needs them: their users are RateSync's sizing and the receivers built on it, in C, and the converter's own tests and validators. A `_private.h` is not exported from the shared library (check\_installed\_headers.py); a component reaches it through the static archive, as async\_dsss\_pool reaches [**async\_dsss\_receiver\_private.h**](async__dsss__receiver__private_8h.md). A public header, and so an inline function in one, must not include it. 


    
## Public Functions Documentation




### function dp\_RateConverter\_derivative\_error 

_The derivative detector's mean error at stated places, from the converter's tables: the curve_ [_**dp\_RateConverter\_derivative\_ted()**_](RateConverter__private_8h.md#function-dp_rateconverter_derivative_ted) _finds the zero and slope of._
```C++
int dp_RateConverter_derivative_error (
    const dp_RateConverter_state_t * s,
    size_t n,
    const double * delta,
    double * e
) 
```



`e[i]` is the mean of `Re{ conj(c_u y) dy }` with the strobe `delta[i]` symbols past the symbol's center, on the same timeline, the same walk and the same averaging as [**dp\_RateConverter\_derivative\_ted()**](RateConverter__private_8h.md#function-dp_rateconverter_derivative_ted): independent symbols of unit power, every neighbor the arm reaches counted, meaned over the arms and the places in them as a loop steered across them visits them. For a pin or a validator that holds a measured error curve to the tables.




**Parameters:**


* `s` Must be non-NULL. 
* `n` How many places. 
* `delta` `n` places, in symbols. 
* `e` Receives `n` mean errors. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a converter with no derivative tables; DP\_ERR\_MEMORY. 





        

<hr>



### function dp\_RateConverter\_derivative\_ted 

_The derivative detector's zero and slope at lock, from the converter's tables: what RATESYNC\_TED\_DERIVATIVE divides by._ 
```C++
int dp_RateConverter_derivative_ted (
    const dp_RateConverter_state_t * s,
    double * zero,
    double * slope
) 
```



The detector reads `e = Re{ conj(c_u y) dy }` on an on-time strobe: `c_u y` the unit-noise arm and `dy` its derivative bank ([**dp\_RateConverter\_execute\_ctrl\_push\_pair()**](RateConverter__core_8h.md#function-dp_rateconverter_execute_ctrl_push_pair)). For independent symbols of unit power, its mean is a function of `delta`, how many symbols the strobe reads past the symbol's center on the timeline [**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) uses (an output's `at` in [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model)), averaged over the arms and the places in them as a loop steered across them visits them, with every neighbor the arm reaches counted. `*zero` is where that mean is 0, found from the data eye ([**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye)); `*slope` is its derivative there, in error per symbol of delta. A stable zero has a negative slope: a strobe late of the symbol reads a negative error.


Computed per call from the tables, as the data eye is: read once, when a detector is built.




**Parameters:**


* `s` Must be non-NULL. 
* `zero` Receives the zero, in symbols; may be NULL. 
* `slope` Receives the slope there; may be NULL. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a converter with no derivative tables or no stable zero near the data eye; DP\_ERR\_MEMORY. 





        

<hr>



### function dp\_RateConverter\_get\_lone\_eye 

[_**dp\_RateConverter\_get\_data\_eye()**_](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) _for a lone symbol: the same sum with no neighbor._
```C++
double dp_RateConverter_get_lone_eye (
    const dp_RateConverter_state_t * s
) 
```



The rectangle's optimum arms put a lone symbol at their designed place, so on them it reads only what the group delay's instant differs from that by, the arm truncation: under 0.0005 symbol on 1024 arms, 0.0039 on 64 arms at 16 input samples a symbol and two outputs. The root-raised cosine's is not near zero (+0.026 at span 4): its group delay names the arms' centroid, not the pulse's center.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

As [**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye). 





        

<hr>



### function dp\_RateConverter\_output\_model 

_The converter's outputs as a linear map of the symbols and the noise, from its tables: what a timing detector's statistics are computed from (docs/design/ratesync-timing.md, 9.4)._ 
```C++
int dp_RateConverter_output_model (
    const dp_RateConverter_state_t * s,
    size_t n_out,
    const double * at,
    const int * deriv,
    double phase,
    int n0,
    size_t n_sym,
    double * resp,
    double * cov,
    uint32_t * arm,
    double * es
) 
```



Output `i` sits `at[i]` symbols after symbol 0's center on the timeline [**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) uses: its instant is the one [**dp\_RateConverter\_get\_group\_delay()**](RateConverter__core_8h.md#function-dp_rateconverter_get_group_delay) names for that place, so the data eye's own output has `at =  dp_RateConverter_get_data_eye()`. `phase` places symbol 0 on the bank's grid, a fraction of a bank sample; a loop steered across the arms sees every phase, and a caller averages over it. For symbols `a_j`, `j = n0 .. n0 + n_sym - 1`, of the transmitted pulse at unit amplitude, and complex white noise of variance `s2` a sample at the converter's input,  exactly, for every symbol the output reads within the range given. `deriv[i]` non-zero reads the derivative bank (the paired call's `dy`) for output `i`; `arm[i]` returns the arm it reads, the index of `ml_c`. `*es` returns the transmitted symbol's energy in input samples, so Es/N0 `gamma` means `s2 = es / gamma`.


Computed per call from the tables, as [**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) is: a sizing call made at create, not on the hot path.




**Parameters:**


* `s` A matched converter with derivative tables ([**dp\_RateConverter\_has\_derivative()**](RateConverter__core_8h.md#function-dp_rateconverter_has_derivative)). 
* `n_out` Outputs described, &gt; 0. 
* `at` Each output's place, in symbols after symbol 0's center. 
* `deriv` Each output's bank: 0 the bank, non-zero the derivative bank; NULL for all 0. 
* `phase` Symbol 0 on the bank's grid, in [0, 1). 
* `n0` The first symbol described. 
* `n_sym` Symbols described, &gt; 0. 
* `resp` `n_out x n_sym`, row-major. 
* `cov` `n_out x n_out`, row-major. 
* `arm` `n_out` arm indices; may be NULL. 
* `es` The symbol's energy in input samples; may be NULL. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a bad argument or a converter with no derivative tables; DP\_ERR\_MEMORY when memory is refused. 





        

<hr>



### function dp\_rc\_reader\_close 

_Release what a reader holds and zero it. A NULL, zeroed or closed reader is a no-op; closing twice is safe._ 
```C++
void dp_rc_reader_close (
    dp_rc_reader_t * r
) 
```





**Parameters:**


* `r` The reader; may be NULL. 




        

<hr>



### function dp\_rc\_reader\_open 

_Open a reader on a matched converter with derivative tables._ 
```C++
int dp_rc_reader_open (
    const dp_RateConverter_state_t * s,
    int with_noise,
    dp_rc_reader_t * r
) 
```





**Parameters:**


* `s` The converter. Must outlive the reader. 
* `with_noise` Non-zero to build the noise table the output model reads; the eyes read none. 
* `r` A zeroed or closed reader. 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a NULL argument, a reader that is already open (it is left as it was), or a converter with no derivative tables ([**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model)'s refusal); DP\_ERR\_MEMORY when memory is refused. On a refusal `r` holds nothing and is closed. 





        

<hr>



### function dp\_rc\_reader\_output\_model 

[_**dp\_RateConverter\_output\_model()**_](RateConverter__private_8h.md#function-dp_rateconverter_output_model) _from an open reader._
```C++
int dp_rc_reader_output_model (
    const dp_rc_reader_t * r,
    size_t n_out,
    const double * at,
    const int * deriv,
    double phase,
    int n0,
    size_t n_sym,
    double * resp,
    double * cov,
    uint32_t * arm,
    double * es
) 
```



The same arguments, checks, outputs and bytes, `r` in place of the converter. The arguments are checked first, as the one-call function checks them; then whether the reader is current and opened with the noise table. Both refusals are DP\_ERR\_INVALID, and nothing is written.




**Parameters:**


* `r` An open reader. 
* `n_out` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `at` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `deriv` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `phase` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `n0` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `n_sym` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `resp` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `cov` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `arm` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 
* `es` As [**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model). 



**Returns:**

DP\_OK; DP\_ERR\_INVALID for a bad argument, a reader that is closed, not current or opened without the noise table; DP\_ERR\_MEMORY when its scratch is refused, with nothing written. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/RateConverter/RateConverter_private.h`

