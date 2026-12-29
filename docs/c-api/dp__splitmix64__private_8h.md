

# File dp\_splitmix64\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_splitmix64\_private.h**](dp__splitmix64__private_8h.md)

[Go to the source code of this file](dp__splitmix64__private_8h_source.md)

_SplitMix64: the library's one step from a counter to 64 random bits._ [More...](#detailed-description)

* `#include <stdint.h>`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**dp\_splitmix64**](#function-dp_splitmix64) (uint64\_t \* state) <br>_Advance the counter and return the next 64 random bits._  |


























## Detailed Description


Three things draw with it: `awgn` fills its generator's state from a seed, the composer draws a ranged field from a key (native/src/wfm/wfm\_draw.c), and [**dp\_random\_bytes()**](util__core_8h.md#function-dp_random_bytes) and [**dp\_random\_ints()**](util__core_8h.md#function-dp_random_ints) make test data. Each had, or would have had, its own copy.


The state is a counter: a call adds a fixed odd number to it and returns a hash of the sum. So any 64-bit value is a good start, and the sequence repeats only after 2^64 calls. Two starts that differ by a multiple of that number give the same sequence, shifted: hash a seed once before you walk from it, where two seeds must not meet.


Changing one bit of this changes the noise and the scenes of every seed.


Steele, Lea and Flood, "Fast Splittable Pseudorandom Number Generators", OOPSLA 2014. Not for keys or passwords. 


    
## Public Static Functions Documentation




### function dp\_splitmix64 

_Advance the counter and return the next 64 random bits._ 
```C++
static inline uint64_t dp_splitmix64 (
    uint64_t * state
) 
```





**Parameters:**


* `state` the counter; any value is a good start. 



**Returns:**

the hash of the counter's new value. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_splitmix64_private.h`

