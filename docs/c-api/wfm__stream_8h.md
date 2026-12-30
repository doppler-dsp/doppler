

# File wfm\_stream.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_stream.h**](wfm__stream_8h.md)

[Go to the source code of this file](wfm__stream_8h_source.md)

_How large a chunk is when a signal is read or made piece by piece._ [More...](#detailed-description)

































































## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_STREAM\_BLOCK**](wfm__stream_8h.md#define-dp_stream_block)  `65536`<br> |
| define  | [**DP\_STREAM\_LATENCY\_S**](wfm__stream_8h.md#define-dp_stream_latency_s)  `0.1`<br> |

## Detailed Description


Python's `Composer.stream()` and `Reader.stream()` take their defaults from here. A C loop over [**dp\_wfm\_reader\_read()**](wfm__reader__core_8h.md#function-dp_wfm_reader_read) or [**dp\_wfm\_compose\_execute()**](wfm__compose_8h.md#function-dp_wfm_compose_execute) can size its buffer with the same constant. 


    
## Macro Definition Documentation





### define DP\_STREAM\_BLOCK 

```C++
#define DP_STREAM_BLOCK `65536`
```



Samples in a chunk, unless told otherwise. `make bench-chunk-size` prints the speed and the memory at each size. On an x86 laptop and on an ARM Cortex-A53 it is the smallest size within 5 % of the fastest. 


        

<hr>



### define DP\_STREAM\_LATENCY\_S 

```C++
#define DP_STREAM_LATENCY_S `0.1`
```



Seconds of signal in a chunk handed out in real time, unless told otherwise: at most DP\_STREAM\_BLOCK samples. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_stream.h`

