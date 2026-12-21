

# File fft\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**fft**](dir_1dec96a47631eec21a10469aab3e9a96.md) **>** [**fft\_private.h**](fft__private_8h.md)

[Go to the source code of this file](fft__private_8h_source.md)

[_**dp\_fft\_execute\_many\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_many_cf32) _/\_cf64()'s gather width and its float lanes, shared with the correlator's row and column stages._[More...](#detailed-description)

* `#include "doppler/fft/fft_core.h"`
* `#include "doppler/pocketfft/pocketfft_private.h"`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_fft\_many\_has\_lanes**](#function-dp_fft_many_has_lanes) (const [**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* state) <br>_Does_ [_**dp\_fft\_execute\_many\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_many_cf32) _run this plan in float lanes?_ |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_FFT\_MANY\_ALONE**](fft__private_8h.md#define-dp_fft_many_alone)  `0`<br> |
| define  | [**DP\_FFT\_MANY\_GATHER**](fft__private_8h.md#define-dp_fft_many_gather)  `16`<br> |
| define  | [**DP\_FFT\_MANY\_LANES**](fft__private_8h.md#define-dp_fft_many_lanes)  `4`<br> |

## Detailed Description


Not part of the public API. The FFT's batched path, the correlator, and their tests and benches include it (docs/design/fft-many.md). 


    
## Public Static Functions Documentation




### function dp\_fft\_many\_has\_lanes 

_Does_ [_**dp\_fft\_execute\_many\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_many_cf32) _run this plan in float lanes?_
```C++
static inline int dp_fft_many_has_lanes (
    const dp_fft_state_t * state
) 
```



Where it does, a sequence's last bits depend on whether its group of DP\_FFT\_MANY\_LANES was full; where it does not, a sequence is the same bytes alone or in any batch. A caller that promises one answer per sequence fixes the groups itself.




**Parameters:**


* `state` Allocated FFT engine (non-NULL). 



**Returns:**

1 if groups of four run in lanes, else 0. 





        

<hr>
## Macro Definition Documentation





### define DP\_FFT\_MANY\_ALONE 

```C++
#define DP_FFT_MANY_ALONE `0`
```



CF32 sequences a batch may hold and still run one at a time, when they are the packed columns of a grid (in\_dist 1, in\_stride equal to the count): each is a batch of one, copied in, transformed and copied out as a caller's loop would, with no gather of several and no float lanes.


The criterion, on every x86-64 CPU it was measured on: one at a time is never SLOWER than the batch on a `bench_fft_core` `many_cols[Nx3]` row, N from 16 to 4096, and FASTER from N = 64 (`make bench-ab`, K-pass, confirmed); at 4 columns it is not. `make bench-fft-alone-sweep` prints the ratio for every count, length and row stride. "Packed" is the bound because of its rows: at a row stride of 8 elements one at a time already lost at 1024 and 4096 points, and at 16 from 256 points. aarch64 is 0: one at a time was never faster there, at any count, length or stride. A target not measured is 0. CF64 always gathers: one at a time gained it under 10%, and not at every length (docs/design/fft-many.md). 


        

<hr>



### define DP\_FFT\_MANY\_GATHER 

```C++
#define DP_FFT_MANY_GATHER `16`
```



CF32 sequences [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) gathers side by side (CF64: half as many), and the column count the correlator's slow-time and 2-D column stages take at a time. A strided transform reads down columns a row apart; gathering this many neighbouring columns per row turns each strided read into one contiguous run. Measured, one thread:
* the correlator's column stage at (ny, nx) = (256, 4096) (#2666): a gather of 1, 81 ms; 4, 8.0 ms; 8, 3.9 ms; 16, 2.2 ms; 32, 3.6 ms; 64, 6.1 ms;
* 512 columns of length n = 256 to 65536 (`bench_fft_core`'s many\_cols\_gather rows, aarch64): 16 is the fastest at n = 16384 and 65536, and within 11% of the fastest at every smaller n. The scratch therefore grows with n: 16 \* n \* 8 bytes for the gather, and as much again for the scatter when the bins are strided. Capping it by bytes instead cost 1.8x at n = 16384 and 2.9x at n = 65536 in the same rows. 




        

<hr>



### define DP\_FFT\_MANY\_LANES 

```C++
#define DP_FFT_MANY_LANES `4`
```



CF32 sequences one group of float lanes transforms together. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/fft/fft_private.h`

