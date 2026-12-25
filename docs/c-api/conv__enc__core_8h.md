

# File conv\_enc\_core.h



[**FileList**](files.md) **>** [**conv\_enc**](dir_c22965c7b72380eff65e84661867f314.md) **>** [**conv\_enc\_core.h**](conv__enc__core_8h.md)

[Go to the source code of this file](conv__enc__core_8h_source.md)

_The convolutional encoder, as a stateful object over_ `conv` _._[More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/conv/conv_core.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) <br>_A code and the register encoding it, together._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  const [**dp\_conv\_code\_t**](structdp__conv__code__t.md) \* | [**dp\_conv\_enc\_code**](#function-dp_conv_enc_code) (const [**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* s) <br>_The code this encoder was built for._  |
|  [**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* | [**dp\_conv\_enc\_create**](#function-dp_conv_enc_create) (const uint32\_t \* poly, size\_t poly\_len, uint32\_t k, uint32\_t invert, uint32\_t punct\_period, uint32\_t punct\_mask) <br>_Build an encoder for the code the polynomials describe._  |
|  [**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* | [**dp\_conv\_enc\_create\_code**](#function-dp_conv_enc_create_code) (const [**dp\_conv\_code\_t**](structdp__conv__code__t.md) \* c) <br>_Build an encoder from a code already assembled._  |
|  void | [**dp\_conv\_enc\_destroy**](#function-dp_conv_enc_destroy) ([**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* state) <br>_Free an encoder. NULL is a no-op._  |
|  size\_t | [**dp\_conv\_enc\_encode**](#function-dp_conv_enc_encode) ([**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* state, const uint8\_t \* in, size\_t n\_in, uint8\_t \* out, size\_t max\_out) <br>_Encode information bits into channel symbols._  |
|  size\_t | [**dp\_conv\_enc\_encode\_max\_out**](#function-dp_conv_enc_encode_max_out) (const [**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* state, size\_t n\_in) <br>_Symbols_ [_**dp\_conv\_enc\_encode**_](conv__enc__core_8h.md#function-dp_conv_enc_encode) _writes for_`n_in` _input bits._ |
|  void | [**dp\_conv\_enc\_get\_state**](#function-dp_conv_enc_get_state) (const [**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* s, void \* blob) <br>_Serialize the register into_ `blob` _._ |
|  void | [**dp\_conv\_enc\_reset**](#function-dp_conv_enc_reset) ([**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* state) <br>_Return the register to all-zero, keeping the code._  |
|  int | [**dp\_conv\_enc\_set\_state**](#function-dp_conv_enc_set_state) ([**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* s, const void \* blob) <br>_Restore a register from_ `blob` _._ |
|  size\_t | [**dp\_conv\_enc\_state\_bytes**](#function-dp_conv_enc_state_bytes) (const [**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) \* s) <br>_Bytes_ [_**dp\_conv\_enc\_get\_state**_](conv__enc__core_8h.md#function-dp_conv_enc_get_state) _writes: envelope, code identity (puncturing pattern included), the register and the pattern phase._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CONV\_ENC\_STATE\_MAGIC**](conv__enc__core_8h.md#define-dp_conv_enc_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('C', 'V', 'E', 'N')`<br>_Blob type tag: "CVEN"._  |
| define  | [**DP\_CONV\_ENC\_STATE\_VERSION**](conv__enc__core_8h.md#define-dp_conv_enc_state_version)  `2u`<br>_Blob format version._  |

## Detailed Description


`conv` owns the CODE — the description, the trellis arithmetic, and the `dp_conv_encode` kernel that turns bits into symbols. This owns the ENCODER built over one: a code and the shift register that must survive between calls, bound together so a caller cannot pair the wrong two.


**It is not a second implementation.** [**dp\_conv\_enc\_encode**](conv__enc__core_8h.md#function-dp_conv_enc_encode) calls `dp_conv_encode`, exactly as [**dp\_viterbi\_decode**](viterbi__core_8h.md#function-dp_viterbi_decode)'s object calls its own kernel. Two encoders for one code family is how a rounding rule or an inversion comes to differ between them.


### Why this exists at all



`Viterbi` accepts any rate-1/n code, and until this the library could produce symbols for exactly one of them — CCSDS's, and only inside a `dp_wfm_frame_desc_t`, whose stage kinds bind to `dp_ccsds_tm_frame_ops` and carry a depth rather than a polynomial. Nothing in doppler exposed an `encode()` at all (doppler#900). A decoder whose matching encoder cannot be reached is a decoder that can only be tested against itself, which is the failure `conv`'s own tests are built to refuse.



### The register is the whole state, and it is load-bearing



3.3.2's shape, in the general case: the output is one uninterrupted symbol sequence, so encoding a long record in chunks must carry the `k-1` previous inputs across every boundary. An encoder that restarted per chunk emits `k-1` wrong symbols at each one — self-consistent, decodable by a receiver of one's own construction, and not what any standard says. That is why the register lives here rather than being passed in, and why this object serializes.


Bit convention follows `conv` and the rest of the coding chain: **unpacked** bits, one per byte in the LSB, in and out.




**See also:** [**conv/conv\_core.h**](conv__core_8h.md) for the code description and the kernel. 


**See also:** [**viterbi/viterbi\_core.h**](viterbi__core_8h.md) for the other direction.

```C++
const uint32_t poly[2] = { 0171u, 0133u };
dp_conv_enc_state_t *e = dp_conv_enc_create (poly, 2, 7u, 0x2u, 0u, 0u); // CCSDS
uint8_t sym[2 * N];
const size_t n = dp_conv_enc_encode (e, bits, N, sym, sizeof sym);
dp_conv_enc_destroy (e);
```
 



    
## Public Functions Documentation




### function dp\_conv\_enc\_code 

_The code this encoder was built for._ 
```C++
const dp_conv_code_t * dp_conv_enc_code (
    const dp_conv_enc_state_t * s
) 
```





**Parameters:**


* `s` The encoder; must be non-NULL. 



**Returns:**

Pointer to the code stored inside `s` (generators, constraint length, output inversion mask). Borrowed: valid until [**dp\_conv\_enc\_destroy()**](conv__enc__core_8h.md#function-dp_conv_enc_destroy); never freed by the caller. 





        

<hr>



### function dp\_conv\_enc\_create 

_Build an encoder for the code the polynomials describe._ 
```C++
dp_conv_enc_state_t * dp_conv_enc_create (
    const uint32_t * poly,
    size_t poly_len,
    uint32_t k,
    uint32_t invert,
    uint32_t punct_period,
    uint32_t punct_mask
) 
```



The array IS the code: its length gives the number of outputs per input bit, so `[0o171, 0o133]` is a rate-1/2 code and a three-element array is rate 1/3. `k` is the constraint length, which fixes the register width at `k - 1`.


`invert` is a mask over the outputs, and it is not decoration: CCSDS complements G2 and most codes complement nothing. An encoder built without it round-trips perfectly against a decoder built without it, and interoperates with nothing — which is why it is a parameter here rather than a property of any one standard's configuration.


**Puncturing is part of the encoder, and it is fixed at create.** The pattern deletes mother-code symbols to raise the rate; the encoder's output shortens accordingly and its phase in the pattern is running state that survives between calls. The pattern is a constructor argument and not a setter because it sizes what a blob means: a blob from an encoder with another pattern is refused.



```C++
>>> import numpy as np
>>> from doppler.coding import ConvEncoder
>>> e = ConvEncoder([0o171, 0o133], k=7, invert=0x2)
>>> e.encode(np.zeros(8, dtype=np.uint8)).size
16
>>> p = ConvEncoder([0o171, 0o133], k=7, punct_period=3,
...                 punct_mask=0b100111)
>>> p.encode(np.zeros(6, dtype=np.uint8)).size
8
```





**Parameters:**


* `poly` Generator polynomials, one per output. The array IS the code; `poly_len` gives `n`. 
* `poly_len` Number of polynomials, 1 to `DP_CONV_N_MAX`. 
* `k` Constraint length, 2 to `DP_CONV_K_MAX`. 
* `invert` Bit `j` complements output `j`. 
* `punct_period` Input bits per puncturing pattern, 0 for none (default: 0). See [**dp\_conv\_code\_t**](structdp__conv__code__t.md) for the pattern. 
* `punct_mask` Bit `i * n + j` transmits output `j` of input `i` of the period (default: 0). Both zero is the unpunctured code; one without the other is refused. 



**Returns:**

Heap-allocated state, or NULL if the code is unusable. 




**Note:**

Caller must call [**dp\_conv\_enc\_destroy()**](conv__enc__core_8h.md#function-dp_conv_enc_destroy) when done. 





        

<hr>



### function dp\_conv\_enc\_create\_code 

_Build an encoder from a code already assembled._ 
```C++
dp_conv_enc_state_t * dp_conv_enc_create_code (
    const dp_conv_code_t * c
) 
```



The declared `dp_conv_enc_create` takes the polynomials directly, because a struct pointer is not expressible in a manifest. Callers that already hold a [**dp\_conv\_code\_t**](structdp__conv__code__t.md) — the CCSDS configuration, the validators — use this.




**Parameters:**


* `c` The code. Copied, so the caller's may be temporary. 



**Returns:**

The encoder, or NULL if `c` is invalid. 





        

<hr>



### function dp\_conv\_enc\_destroy 

_Free an encoder. NULL is a no-op._ 
```C++
void dp_conv_enc_destroy (
    dp_conv_enc_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_conv\_enc\_encode 

_Encode information bits into channel symbols._ 
```C++
size_t dp_conv_enc_encode (
    dp_conv_enc_state_t * state,
    const uint8_t * in,
    size_t n_in,
    uint8_t * out,
    size_t max_out
) 
```



The register carries across calls, so a long record may be fed in blocks and the symbol sequence is identical to one call — which is the property a standard fixes and a chunked encoder silently breaks.


Outputs are emitted in polynomial order per input bit: for `[G1, G2]`, `out[2i]` is `G1`'s symbol for input bit `i` and `out[2i+1]` is `G2`'s. A punctured encoder omits the symbols its pattern deletes, so the indexing above holds only for the unpunctured code; the pattern position carries across calls like the register does.




**Parameters:**


* `state` The encoder. 
* `in` `n_in` unpacked input bits, one per byte. 
* `n_in` Number of input bits. 
* `out` Receives `n_in * n` unpacked symbols, one per byte. 
* `max_out` Capacity of `out`. Short is a refusal, not a truncation: half a codeword is not a shorter codeword. 



**Returns:**

Symbols written, or 0 if `max_out` is too small — in which case `out` is untouched.



```C++
>>> import numpy as np
>>> from doppler.coding import ConvEncoder, Viterbi
>>> bits = np.array([1, 0, 1, 1, 0, 0, 1, 0] * 40, dtype=np.uint8)
>>> sym = ConvEncoder([0o171, 0o133], k=7).encode(bits)
>>> llr = np.where(sym, -8.0, 8.0).astype(np.float32)
>>> out = Viterbi([0o171, 0o133], k=7, depth=35).decode(llr)
>>> bool(np.array_equal(out, bits[: out.size]))
True
```
 


        

<hr>



### function dp\_conv\_enc\_encode\_max\_out 

_Symbols_ [_**dp\_conv\_enc\_encode**_](conv__enc__core_8h.md#function-dp_conv_enc_encode) _writes for_`n_in` _input bits._
```C++
size_t dp_conv_enc_encode_max_out (
    const dp_conv_enc_state_t * state,
    size_t n_in
) 
```



Exactly `n_in * n` unpunctured — a convolutional code has no fill and no latency on the encode side, which is the asymmetry with [**dp\_viterbi\_decode\_max\_out**](viterbi__core_8h.md#function-dp_viterbi_decode_max_out), where the traceback still owes bits at the start of a stream. Punctured, it is [**dp\_conv\_coded\_len**](conv__core_8h.md#function-dp_conv_coded_len) from the encoder's current place in the pattern, so it depends on what has been encoded already.




**Parameters:**


* `state` The encoder. 
* `n_in` Number of input bits. 



**Returns:**

Symbols that call will write. 





        

<hr>



### function dp\_conv\_enc\_get\_state 

_Serialize the register into_ `blob` _._
```C++
void dp_conv_enc_get_state (
    const dp_conv_enc_state_t * s,
    void * blob
) 
```





**Parameters:**


* `s` The encoder. 
* `blob` At least [**dp\_conv\_enc\_state\_bytes**](conv__enc__core_8h.md#function-dp_conv_enc_state_bytes) bytes. 




        

<hr>



### function dp\_conv\_enc\_reset 

_Return the register to all-zero, keeping the code._ 
```C++
void dp_conv_enc_reset (
    dp_conv_enc_state_t * state
) 
```



The boundary between two independent records, not a reconfiguration. The next encode starts from the same state a freshly created encoder is in, which is what makes a reset stream byte-identical to a fresh one.




**Parameters:**


* `state` Must be non-NULL.


```C++
>>> import numpy as np
>>> from doppler.coding import ConvEncoder
>>> e = ConvEncoder([0o171, 0o133], k=7)
>>> e.reset()
```
 


        

<hr>



### function dp\_conv\_enc\_set\_state 

_Restore a register from_ `blob` _._
```C++
int dp_conv_enc_set_state (
    dp_conv_enc_state_t * s,
    const void * blob
) 
```



The code identity travels in the blob and is CHECKED rather than restored: `create()` already fixed the code, and a blob from a different one describes a register that means something else. Refusing is the only answer that cannot silently produce a stream no decoder matches.




**Parameters:**


* `s` The encoder. 
* `blob` A blob from [**dp\_conv\_enc\_get\_state**](conv__enc__core_8h.md#function-dp_conv_enc_get_state). 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` for a blob that is not this encoder's. 





        

<hr>



### function dp\_conv\_enc\_state\_bytes 

_Bytes_ [_**dp\_conv\_enc\_get\_state**_](conv__enc__core_8h.md#function-dp_conv_enc_get_state) _writes: envelope, code identity (puncturing pattern included), the register and the pattern phase._
```C++
size_t dp_conv_enc_state_bytes (
    const dp_conv_enc_state_t * s
) 
```



A constant for this object, unlike the decoder's, whose ring is sized from the configuration.




**Parameters:**


* `s` The encoder; must be non-NULL. 



**Returns:**

Blob size in bytes. 





        

<hr>
## Macro Definition Documentation





### define DP\_CONV\_ENC\_STATE\_MAGIC 

_Blob type tag: "CVEN"._ 
```C++
#define DP_CONV_ENC_STATE_MAGIC `DP_FOURCC ('C', 'V', 'E', 'N')`
```




<hr>



### define DP\_CONV\_ENC\_STATE\_VERSION 

_Blob format version._ 
```C++
#define DP_CONV_ENC_STATE_VERSION `2u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/conv_enc/conv_enc_core.h`

