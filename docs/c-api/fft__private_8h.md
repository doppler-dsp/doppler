

# File fft\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**fft**](dir_1dec96a47631eec21a10469aab3e9a96.md) **>** [**fft\_private.h**](fft__private_8h.md)

[Go to the source code of this file](fft__private_8h_source.md)

[_**dp\_fft\_execute\_many\_cf32()**_](fft__core_8h.md#function-dp_fft_execute_many_cf32) _/\_cf64()'s gather width, shared with the correlator's column stages._[More...](#detailed-description)

































































## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_FFT\_MANY\_GATHER**](fft__private_8h.md#define-dp_fft_many_gather)  `16`<br> |

## Detailed Description


Not part of the public API. The FFT's batched path, the correlator, and their tests and benches include it (docs/design/fft-many.md). 


    
## Macro Definition Documentation





### define DP\_FFT\_MANY\_GATHER 

```C++
#define DP_FFT_MANY_GATHER `16`
```



CF32 sequences [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) gathers side by side (CF64: half as many), and the column count the correlator's slow-time and 2-D column stages take at a time. A strided transform reads down columns a row apart; gathering this many neighbouring columns per row turns each strided read into one contiguous run. Measured, one thread:
* the correlator's column stage at (ny, nx) = (256, 4096) (#2666): a gather of 1, 81 ms; 4, 8.0 ms; 8, 3.9 ms; 16, 2.2 ms; 32, 3.6 ms; 64, 6.1 ms;
* 512 columns of length n = 256 to 65536 (`bench_fft_core`'s many\_cols\_gather rows, aarch64): 16 is the fastest at n = 16384 and 65536, and within 11% of the fastest at every smaller n. The scratch therefore grows with n: 16 \* n \* 8 bytes for the gather, and as much again for the scatter when the bins are strided. Capping it by bytes instead cost 1.8x at n = 16384 and 2.9x at n = 65536 in the same rows. 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/fft/fft_private.h`

