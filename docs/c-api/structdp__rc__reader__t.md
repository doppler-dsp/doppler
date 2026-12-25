

# Struct dp\_rc\_reader\_t



[**ClassList**](annotated.md) **>** [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md)



_What the output model and the eyes read from a matched converter, built once for a group of reads (#3514)._ [More...](#detailed-description)

* `#include <RateConverter_private.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**S**](#variable-s)  <br> |
|  double | [**bank\_sps**](#variable-bank_sps)  <br> |
|  double | [**beta**](#variable-beta)  <br> |
|  const double \* | [**c**](#variable-c)  <br> |
|  double | [**center**](#variable-center)  <br> |
|  double | [**cg**](#variable-cg)  <br> |
|  double | [**dv**](#variable-dv)  <br> |
|  uint64\_t | [**gen**](#variable-gen)  <br> |
|  double | [**held**](#variable-held)  <br> |
|  double | [**margin**](#variable-margin)  <br> |
|  int | [**nn**](#variable-nn)  <br> |
|  size\_t | [**nr**](#variable-nr)  <br> |
|  size\_t | [**nrb**](#variable-nrb)  <br> |
|  [**dp\_rc\_pre\_t**](structdp__rc__pre__t.md) | [**p**](#variable-p)  <br> |
|  double \* | [**r**](#variable-r)  <br> |
|  double \* | [**rb**](#variable-rb)  <br> |
|  const [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) \* | [**rc**](#variable-rc)  <br> |
|  const [**dp\_resamp\_state\_t**](structdp__resamp__state__t.md) \* | [**rs**](#variable-rs)  <br> |
|  double | [**span**](#variable-span)  <br> |
|  double | [**v0**](#variable-v0)  <br> |












































## Detailed Description


[**dp\_RateConverter\_output\_model()**](RateConverter__private_8h.md#function-dp_rateconverter_output_model), [**dp\_RateConverter\_get\_data\_eye()**](RateConverter__core_8h.md#function-dp_rateconverter_get_data_eye) and [**dp\_RateConverter\_get\_lone\_eye()**](RateConverter__private_8h.md#function-dp_rateconverter_get_lone_eye) each open one of these, read once and close it. A caller that reads the model many times from one converter opens one with [**dp\_rc\_reader\_open()**](RateConverter__private_8h.md#function-dp_rc_reader_open), reads it with [**dp\_rc\_reader\_output\_model()**](RateConverter__private_8h.md#function-dp_rc_reader_output_model), and closes it with [**dp\_rc\_reader\_close()**](RateConverter__private_8h.md#function-dp_rc_reader_close): the same arithmetic on the same values, so the same bytes, without the per-call build of the stages' response, the root-raised cosine's pulse table and the noise table.


**Current.** A reader holds values derived from its converter and pointers into it (the terminal stage's bank, derivative bank and `ml_c`). It is current while the converter's `reader_gen` equals the value it was opened at. The converter changes that counter whenever anything a reader holds may have changed: a set\_rate() that rebuilds the plan, and a set\_state() that succeeds. A read of a reader that is not current returns DP\_ERR\_INVALID before it reads any pointer it holds; reopen it. [**dp\_RateConverter\_reset()**](RateConverter__core_8h.md#function-dp_rateconverter_reset), execute, the CIC word's setters and the AGC's change nothing a reader holds and leave it current.


**Lifetime.** Close a reader before its converter is destroyed: a reader cannot tell that its converter is gone, and reading one after is reading freed memory. A reader is never copied, moved or assigned once open: it owns its tables, and a copy would free them twice. [**dp\_rc\_reader\_open()**](RateConverter__private_8h.md#function-dp_rc_reader_open) takes a zeroed or closed reader; one that is open is refused.


**Threads.** An open reader is not changed by a read, and each read allocates its own scratch, so several threads may read one reader at once while no thread changes the converter. Open and close are one thread's.


Fields are the library's; a caller reads none of them. 


    
## Public Attributes Documentation




### variable S 

```C++
double dp_rc_reader_t::S;
```



one symbol in input samples 


        

<hr>



### variable bank\_sps 

```C++
double dp_rc_reader_t::bank_sps;
```



one symbol in the terminal stage's inputs 


        

<hr>



### variable beta 

```C++
double dp_rc_reader_t::beta;
```



the pulse's roll-off, for [**r(v)**](structdp__rc__reader__t.md#variable-r) at its cut 


        

<hr>



### variable c 

```C++
const double* dp_rc_reader_t::c;
```



the converter's ml\_c 


        

<hr>



### variable center 

```C++
double dp_rc_reader_t::center;
```



the bank's content behind its newest tap, less held 


        

<hr>



### variable cg 

```C++
double dp_rc_reader_t::cg;
```



the stages' response's centroid, input samples 


        

<hr>



### variable dv 

```C++
double dp_rc_reader_t::dv;
```



`r`'s step, input samples 


        

<hr>



### variable gen 

```C++
uint64_t dp_rc_reader_t::gen;
```



the converter's reader\_gen at open; 0 when closed 


        

<hr>



### variable held 

```C++
double dp_rc_reader_t::held;
```



bank samples get\_group\_delay() has counted 


        

<hr>



### variable margin 

```C++
double dp_rc_reader_t::margin;
```



bank samples the optimum arms' symbol sits deeper 


        

<hr>



### variable nn 

```C++
int dp_rc_reader_t::nn;
```



the neighbors a data eye counts each side 


        

<hr>



### variable nr 

```C++
size_t dp_rc_reader_t::nr;
```



samples in `r` 


        

<hr>



### variable nrb 

```C++
size_t dp_rc_reader_t::nrb;
```



lags in `rb` 


        

<hr>



### variable p 

```C++
dp_rc_pre_t dp_rc_reader_t::p;
```



the stages ahead of the bank; owns `p.g` 


        

<hr>



### variable r 

```C++
double* dp_rc_reader_t::r;
```



the root-raised cosine's pulse through the stages, r(v0 + i dv); owned; NULL on the rectangle 


        

<hr>



### variable rb 

```C++
double* dp_rc_reader_t::rb;
```



the noise ahead of the bank, `nrb` lags; owned; NULL on a reader opened without it 


        

<hr>



### variable rc 

```C++
const dp_RateConverter_state_t* dp_rc_reader_t::rc;
```



the converter; NULL when closed 


        

<hr>



### variable rs 

```C++
const dp_resamp_state_t* dp_rc_reader_t::rs;
```



the terminal stage, in the converter 


        

<hr>



### variable span 

```C++
double dp_rc_reader_t::span;
```



the pulse's one-sided support, symbols 


        

<hr>



### variable v0 

```C++
double dp_rc_reader_t::v0;
```



v of `r`'s first sample, input samples 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/RateConverter/RateConverter_private.h`

