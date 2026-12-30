

# Struct dp\_frame\_reader\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md)



_Frame reader. Allocate with_ [_**dp\_frame\_reader\_create()**_](frame__reader__core_8h.md#function-dp_frame_reader_create) _._

* `#include <frame_reader_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**at**](#variable-at)  <br> |
|  uint64\_t | [**bad\_end**](#variable-bad_end)  <br> |
|  uint64\_t | [**ber\_bits**](#variable-ber_bits)  <br> |
|  uint64\_t | [**ber\_errors**](#variable-ber_errors)  <br> |
|  size\_t | [**cap\_out**](#variable-cap_out)  <br> |
|  size\_t | [**cap\_row**](#variable-cap_row)  <br> |
|  size\_t | [**cap\_start**](#variable-cap_start)  <br> |
|  size\_t | [**cap\_where**](#variable-cap_where)  <br> |
|  int | [**count**](#variable-count)  <br> |
|  [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) | [**d**](#variable-d)  <br> |
|  int | [**data**](#variable-data)  <br> |
|  uint8\_t \* | [**given**](#variable-given)  <br> |
|  size\_t | [**given\_off**](#variable-given_off)  <br> |
|  uint64\_t | [**good\_end**](#variable-good_end)  <br> |
|  size\_t | [**held**](#variable-held)  <br> |
|  int | [**known\_missing**](#variable-known_missing)  <br> |
|  size\_t | [**lead**](#variable-lead)  <br> |
|  size\_t | [**longest**](#variable-longest)  <br> |
|  uint8\_t \* | [**marker**](#variable-marker)  <br> |
|  int | [**max\_errors**](#variable-max_errors)  <br> |
|  [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) \* | [**meter**](#variable-meter)  <br> |
|  size\_t | [**n\_given**](#variable-n_given)  <br> |
|  size\_t | [**n\_marker**](#variable-n_marker)  <br> |
|  size\_t | [**n\_out**](#variable-n_out)  <br> |
|  size\_t | [**n\_row**](#variable-n_row)  <br> |
|  size\_t | [**n\_start**](#variable-n_start)  <br> |
|  [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) | [**ops**](#variable-ops)  <br> |
|  uint8\_t \* | [**out**](#variable-out)  <br> |
|  int | [**piece\_errors**](#variable-piece_errors)  <br> |
|  [**dp\_frame\_reader\_row\_t**](structdp__frame__reader__row__t.md) \* | [**row**](#variable-row)  <br> |
|  size\_t | [**shortest**](#variable-shortest)  <br> |
|  uint64\_t | [**since**](#variable-since)  <br> |
|  struct dp\_frame\_reader\_start \* | [**start**](#variable-start)  <br> |
|  uint8\_t \* | [**store**](#variable-store)  <br> |
|  [**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* | [**truth**](#variable-truth)  <br> |
|  size\_t \* | [**where**](#variable-where)  <br> |
|  uint8\_t \* | [**work**](#variable-work)  <br> |












































## Public Attributes Documentation




### variable at 

```C++
uint64_t dp_frame_reader_state_t::at;
```



running: bits pushed since reset 
 


        

<hr>



### variable bad\_end 

```C++
uint64_t dp_frame_reader_state_t::bad_end;
```



running: the same for a counted bad one 
 


        

<hr>



### variable ber\_bits 

```C++
uint64_t dp_frame_reader_state_t::ber_bits;
```



running: known bits compared 
 


        

<hr>



### variable ber\_errors 

```C++
uint64_t dp_frame_reader_state_t::ber_errors;
```



running: known bits wrong 
 


        

<hr>



### variable cap\_out 

```C++
size_t dp_frame_reader_state_t::cap_out;
```



allocated 
 


        

<hr>



### variable cap\_row 

```C++
size_t dp_frame_reader_state_t::cap_row;
```



allocated 
 


        

<hr>



### variable cap\_start 

```C++
size_t dp_frame_reader_state_t::cap_start;
```



allocated 
 


        

<hr>



### variable cap\_where 

```C++
size_t dp_frame_reader_state_t::cap_where;
```



allocated 
 


        

<hr>



### variable count 

```C++
int dp_frame_reader_state_t::count;
```



config: the length field, or -1 
 


        

<hr>



### variable d 

```C++
dp_wfm_frame_desc_t dp_frame_reader_state_t::d;
```



the frame, without a convolutional stage 
 


        

<hr>



### variable data 

```C++
int dp_frame_reader_state_t::data;
```



config: the data field, or -1 
 


        

<hr>



### variable given 

```C++
uint8_t* dp_frame_reader_state_t::given;
```



config: bits ahead of the marker, then those of the fixed fields 
 


        

<hr>



### variable given\_off 

```C++
size_t dp_frame_reader_state_t::given_off[DP_WFM_FRAME_MAX_FIELDS];
```



by field 
 


        

<hr>



### variable good\_end 

```C++
uint64_t dp_frame_reader_state_t::good_end;
```



running: end of the furthest good frame whose start has left the store 
 


        

<hr>



### variable held 

```C++
size_t dp_frame_reader_state_t::held;
```



running: how many are held 
 


        

<hr>



### variable known\_missing 

```C++
int dp_frame_reader_state_t::known_missing;
```



running, for `truth`: a good frame has shown that this stream comes without the known bits 
 


        

<hr>



### variable lead 

```C++
size_t dp_frame_reader_state_t::lead;
```



config: bits ahead of the marker 
 


        

<hr>



### variable longest 

```C++
size_t dp_frame_reader_state_t::longest;
```



config: longest frame, marker on 
 


        

<hr>



### variable marker 

```C++
uint8_t* dp_frame_reader_state_t::marker;
```



config: the marker's bits 
 


        

<hr>



### variable max\_errors 

```C++
int dp_frame_reader_state_t::max_errors;
```



config: errors allowed in it 
 


        

<hr>



### variable meter 

```C++
dp_frame_meter_state_t* dp_frame_reader_state_t::meter;
```



running: the counts 
 


        

<hr>



### variable n\_given 

```C++
size_t dp_frame_reader_state_t::n_given;
```



config: how many 
 


        

<hr>



### variable n\_marker 

```C++
size_t dp_frame_reader_state_t::n_marker;
```



config: its length 
 


        

<hr>



### variable n\_out 

```C++
size_t dp_frame_reader_state_t::n_out;
```



output: how many 
 


        

<hr>



### variable n\_row 

```C++
size_t dp_frame_reader_state_t::n_row;
```



output: how many 
 


        

<hr>



### variable n\_start 

```C++
size_t dp_frame_reader_state_t::n_start;
```



derived: how many 
 


        

<hr>



### variable ops 

```C++
dp_wfm_frame_ops_t dp_frame_reader_state_t::ops;
```



the kernels its stages are undone with 
 


        

<hr>



### variable out 

```C++
uint8_t* dp_frame_reader_state_t::out;
```



output: their bits 
 


        

<hr>



### variable piece\_errors 

```C++
int dp_frame_reader_state_t::piece_errors[DP_FRAME_READER_BER_PIECE];
```



config: errors a piece of 64, 65, ... bits may have 
 


        

<hr>



### variable row 

```C++
dp_frame_reader_row_t* dp_frame_reader_state_t::row;
```



output: the last push's 
 


        

<hr>



### variable shortest 

```C++
size_t dp_frame_reader_state_t::shortest;
```



config: shortest frame, marker on 
 


        

<hr>



### variable since 

```C++
uint64_t dp_frame_reader_state_t::since;
```



running: the first bit after the last end() 
 


        

<hr>



### variable start 

```C++
struct dp_frame_reader_start* dp_frame_reader_state_t::start;
```



derived: starts in the store 


        

<hr>



### variable store 

```C++
uint8_t* dp_frame_reader_state_t::store;
```



running: the last bits, 2 x longest and the lead 
 


        

<hr>



### variable truth 

```C++
dp_frame_truth_t* dp_frame_reader_state_t::truth;
```



running: what was sent, NULL when not known; not in the saved state 
 


        

<hr>



### variable where 

```C++
size_t* dp_frame_reader_state_t::where;
```



output: a row's bits and its data in `out`, in pairs 


        

<hr>



### variable work 

```C++
uint8_t* dp_frame_reader_state_t::work;
```



scratch: one frame 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_reader_core.h`

