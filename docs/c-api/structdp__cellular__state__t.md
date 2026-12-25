

# Struct dp\_cellular\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_cellular\_state\_t**](structdp__cellular__state__t.md)



_Downlink state: the configuration, the layout it built, and what follows from them. Every field is set by_ [_**dp\_cellular\_create()**_](cellular__core_8h.md#function-dp_cellular_create) _and read-only after._[More...](#detailed-description)

* `#include <cellular_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint32\_t | [**bits**](#variable-bits)  <br> |
|  uint32\_t | [**cell\_id**](#variable-cell_id)  <br> |
|  int | [**constellation**](#variable-constellation)  <br> |
|  uint32\_t | [**control\_symbols**](#variable-control_symbols)  <br> |
|  size\_t | [**data\_bits**](#variable-data_bits)  <br> |
|  size\_t | [**frame\_len**](#variable-frame_len)  <br> |
|  double | [**fs**](#variable-fs)  <br> |
|  uint8\_t \* | [**kind**](#variable-kind)  <br> |
|  uint32\_t | [**n\_fft**](#variable-n_fft)  <br> |
|  uint32\_t | [**n\_occ**](#variable-n_occ)  <br> |
|  size\_t | [**n\_points**](#variable-n_points)  <br> |
|  uint32\_t | [**n\_rb**](#variable-n_rb)  <br> |
|  [**dp\_ofdm\_state\_t**](structdp__ofdm__state__t.md) \* | [**ofdm**](#variable-ofdm)  <br> |
|  float \_Complex \* | [**pts**](#variable-pts)  <br> |
|  int | [**standard**](#variable-standard)  <br> |
|  uint32\_t | [**window**](#variable-window)  <br> |












































## Detailed Description


Allocate with [**dp\_cellular\_create()**](cellular__core_8h.md#function-dp_cellular_create). 


    
## Public Attributes Documentation




### variable bits 

```C++
uint32_t dp_cellular_state_t::bits;
```



payload bits an element: 2, 4, 6 or 8 


        

<hr>



### variable cell\_id 

```C++
uint32_t dp_cellular_state_t::cell_id;
```



N\_ID^cell 


        

<hr>



### variable constellation 

```C++
int dp_cellular_state_t::constellation;
```



a DP\_CELLULAR\_QPSK.. value 


        

<hr>



### variable control\_symbols 

```C++
uint32_t dp_cellular_state_t::control_symbols;
```



control region, the default resolved 


        

<hr>



### variable data\_bits 

```C++
size_t dp_cellular_state_t::data_bits;
```



payload bits a radio frame takes 


        

<hr>



### variable frame\_len 

```C++
size_t dp_cellular_state_t::frame_len;
```



samples in a radio frame, fs \* 10 ms 


        

<hr>



### variable fs 

```C++
double dp_cellular_state_t::fs;
```



sample rate in Hz, n\_fft \* 15 kHz 


        

<hr>



### variable kind 

```C++
uint8_t* dp_cellular_state_t::kind;
```



`DP_CELLULAR_N_SYM * n_occ` DP\_CELLULAR\_RE\_\* values, symbol-major, ascending subcarrier 


        

<hr>



### variable n\_fft 

```C++
uint32_t dp_cellular_state_t::n_fft;
```



transform length, the default resolved 


        

<hr>



### variable n\_occ 

```C++
uint32_t dp_cellular_state_t::n_occ;
```



occupied subcarriers, `12 n_rb` 


        

<hr>



### variable n\_points 

```C++
size_t dp_cellular_state_t::n_points;
```



points a frame takes: payload and stand-in elements 


        

<hr>



### variable n\_rb 

```C++
uint32_t dp_cellular_state_t::n_rb;
```



resource blocks, the default resolved 


        

<hr>



### variable ofdm 

```C++
dp_ofdm_state_t* dp_cellular_state_t::ofdm;
```



the layout, built at create 


        

<hr>



### variable pts 

```C++
float _Complex* dp_cellular_state_t::pts;
```



scratch: one frame's points 


        

<hr>



### variable standard 

```C++
int dp_cellular_state_t::standard;
```



DP\_CELLULAR\_LTE or DP\_CELLULAR\_NR 


        

<hr>



### variable window 

```C++
uint32_t dp_cellular_state_t::window;
```



cross-fade, samples 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/cellular/cellular_core.h`

