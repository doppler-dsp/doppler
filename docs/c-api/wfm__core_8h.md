

# File wfm\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_core.h**](wfm__core_8h.md)

[Go to the source code of this file](wfm__core_8h_source.md)

_Wfmgen module — public C API._ 

* `#include "doppler/clib_common.h"`
* `#include "doppler/wfm/wfm_frame.h"`
* `#include "doppler/wfm/wfm_dsp.h"`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_\_sweep\_ends**](#function-dp__sweep_ends) (double fs, double f\_mid, double rate, size\_t n, double center, double \* out) <br>_Start and end frequency of the chirp that sweeps about a center._  |
|  void | [**dp\_bpsk\_map**](#function-dp_bpsk_map) (const uint8\_t \* bits, size\_t bits\_len, float \_Complex \* out) <br>_Map binary bits {0, 1} to BPSK constellation symbols (cf32). The mapping is: 0 -&gt; +1 + 0j, 1 -&gt; -1 + 0j. Output is unit-power (each symbol has magnitude 1). The imaginary component is always zero. Typically used before a carrier multiply and noise addition to build a BPSK burst without the full Synth engine._  |
|  uint16\_t | [**dp\_crc16**](#function-dp_crc16) (const uint8\_t \* bits, size\_t bits\_len) <br>_CRC-16-CCITT (poly 0x1021, init 0xFFFF) over a bit stream, MSB-first. The one frame CRC doppler's DSSS burst convention uses: the_ `dsss` _waveform appends it over the payload bits on transmit and_`BurstDemod` _validates it as_`frame_valid` _on receive (both call the same C kernel,_[_**dp\_crc16.h**_](dp__crc16_8h.md) _). Each input byte carries one bit (0/1) in its LSB — an unpacked bit array, not a packed byte-stream CRC. Transmit the result MSB-first._ |
|  void | [**dp\_dsss\_spread**](#function-dp_dsss_spread) (const float \_Complex \* syms, size\_t syms\_len, const uint8\_t \* code, size\_t code\_len, int sf, float \_Complex \* out) <br>_Direct-sequence spread symbols by a binary chip code._  |
|  size\_t | [**dp\_field\_bits**](#function-dp_field_bits) (const char \* spec, uint8\_t \* out, const char \*\* why) <br>_A Field's bits from its text form_  _the one door from text to the bits every frame object takes._ |
|  uint64\_t | [**dp\_mls\_poly**](#function-dp_mls_poly) (uint32\_t n) <br>_Maximal-length-sequence primitive polynomial for a length-_ `n` _LFSR. Returns the tap mask (in the same bit convention the synth/PN engine uses for_`pn_poly = 0` _) that drives an_`n-stage` _Fibonacci LFSR through its full 2^n - 1 state period. Thin public alias over the synth engine's MLS table; valid for_`n` _in 2..64 and returns 0 otherwise._ |
|  void | [**dp\_qpsk\_map**](#function-dp_qpsk_map) (const uint8\_t \* syms, size\_t syms\_len, float \_Complex \* out) <br>_Map QPSK symbol indices {0, 1, 2, 3} to Gray-coded symbols (cf32). Gray coding: adjacent indices differ in exactly one bit, minimising BER at low SNR. Bit 0 (LSB) controls I, bit 1 controls Q: I = (1 - 2\*b\_i) / sqrt(2), Q = (1 - 2\*b\_q) / sqrt(2). Output is unit-power (\|sym\| = 1.0 exactly). The four constellation points lie at the cardinal diagonals of the IQ plane._  |
|  void | [**dp\_rc\_h**](#function-dp_rc_h) (const double \* t, size\_t t\_len, double \* out, double beta) <br>_Analytic raised-cosine (matched RRC pair) pulse at arbitrary times._  |
|  void | [**dp\_rrc\_h**](#function-dp_rrc_h) (const double \* t, size\_t t\_len, double \* out, double beta) <br>_Analytic root-raised-cosine pulse at arbitrary times._  |
|  void | [**dp\_rrc\_taps**](#function-dp_rrc_taps) (double beta, int sps, int span, float \* out) <br>_Unit-energy root-raised-cosine pulse-shaping taps._  |
|  float | [**dp\_wfm\_awgn\_amplitude**](#function-dp_wfm_awgn_amplitude) (float snr\_db, float signal\_power) <br>_Compute the per-component AWGN amplitude for a target SNR. The AWGN engine uses equal-power I and Q noise: complex noise power is 2 \* amplitude². This function inverts that relationship for a given_ `signal_power` _and_`snr_db` _(measured over the full sample-rate bandwidth): amplitude = sqrt(signal\_power / (2 \* 10^(snr\_db / 10))). Pass the result directly to_`dp_awgn_create` _to get the exact noise level that corresponds to the requested SNR._ |
|  float | [**dp\_wfm\_ebno\_to\_snr\_db**](#function-dp_wfm_ebno_to_snr_db) (float ebno\_db, int bits\_per\_symbol, float samples\_per\_symbol) <br>_Convert Eb/No (dB) to SNR (dB) over the full sample-rate band. Digital communication systems are typically specified in Eb/No; doppler uses an fs-band SNR internally. The conversion is: SNR\_fs = Eb/No + 10 log10(bits\_per\_symbol) - 10 log10(samples\_per\_symbol) For BPSK (bits\_per\_symbol=1, sps=8) at Eb/No=10 dB this gives ~0.97 dB. For QPSK (bits\_per\_symbol=2, sps=8) at Eb/No=10 dB this gives ~3.98 dB._  |
|  size\_t | [**dp\_zadoff\_chu**](#function-dp_zadoff_chu) (uint32\_t u, uint32\_t n\_zc, float \_Complex \* out, const char \*\* why) <br>_A Zadoff-Chu sequence of root_ `u` _and length_`n_zc` _._ |




























## Public Functions Documentation




### function dp\_\_sweep\_ends 

_Start and end frequency of the chirp that sweeps about a center._ 
```C++
void dp__sweep_ends (
    double fs,
    double f_mid,
    double rate,
    size_t n,
    double center,
    double * out
) 
```



A chirp from `f0` to `f_end` pinned over `n` samples has instantaneous frequency `f_mid + rate*u` Hz at sample `i`, `u = (i - center)/fs` seconds, so it multiplies a block by `exp(j*2*pi*(f_mid*u + rate*u**2/2))` up to one constant phase. This is the single copy of that arithmetic ([**dp\_wfm\_synth\_sweep\_ends()**](wfm__synth__core_8h.md#function-dp_wfm_synth_sweep_ends)); `doppler.wfm.rotate` takes it from here. Private: bound as `doppler.wfm._sweep_ends`. Pure arithmetic: no state, nothing allocated.




**Parameters:**


* `fs` Sample rate, Hz (&gt; 0). 
* `f_mid` Frequency at the center, Hz. 
* `rate` Sweep rate, Hz per second. 
* `n` Samples the sweep spans. 
* `center` Sample index of the sweep's center (need not be an integer). 
* `out` Two doubles: `out[0]` = start frequency f0 (Hz), `out[1]` = end frequency f\_end (Hz).


```C++
>>> from doppler.wfm import _sweep_ends
>>> f0, f_end = _sweep_ends(1.0, 0.0, 1e-4, 1001, 500.0)
>>> round(float(f0), 6), round(float(f_end), 6)
(-0.04995, 0.05015)
```
 


        

<hr>



### function dp\_bpsk\_map 

_Map binary bits {0, 1} to BPSK constellation symbols (cf32). The mapping is: 0 -&gt; +1 + 0j, 1 -&gt; -1 + 0j. Output is unit-power (each symbol has magnitude 1). The imaginary component is always zero. Typically used before a carrier multiply and noise addition to build a BPSK burst without the full Synth engine._ 
```C++
void dp_bpsk_map (
    const uint8_t * bits,
    size_t bits_len,
    float _Complex * out
) 
```





**Parameters:**


* `bits` Array of uint8 values; only the LSB of each byte is used. 
* `bits_len` Number of elements in `bits`. 
* `out` Output buffer of at least `bits_len` cf32 elements. 
```C++
>>> from doppler.wfm import bpsk_map
>>> import numpy as np
>>> bits = np.array([0, 1, 0, 1], dtype=np.uint8)
>>> bpsk_map(bits).tolist()
[(1+0j), (-1+0j), (1+0j), (-1+0j)]
```
 




        

<hr>



### function dp\_crc16 

_CRC-16-CCITT (poly 0x1021, init 0xFFFF) over a bit stream, MSB-first. The one frame CRC doppler's DSSS burst convention uses: the_ `dsss` _waveform appends it over the payload bits on transmit and_`BurstDemod` _validates it as_`frame_valid` _on receive (both call the same C kernel,_[_**dp\_crc16.h**_](dp__crc16_8h.md) _). Each input byte carries one bit (0/1) in its LSB — an unpacked bit array, not a packed byte-stream CRC. Transmit the result MSB-first._
```C++
uint16_t dp_crc16 (
    const uint8_t * bits,
    size_t bits_len
) 
```





**Parameters:**


* `bits` Array of 0/1 bit values (one per byte). 
* `bits_len` Number of bits in `bits`. 



**Returns:**

The 16-bit CRC. 
```C++
>>> import numpy as np
>>> from doppler.wfm import crc16
>>> ascii_bits = np.unpackbits(np.frombuffer(b"123456789", np.uint8))
>>> hex(crc16(ascii_bits))   # the standard CCITT check vector
'0x29b1'
```
 





        

<hr>



### function dp\_dsss\_spread 

_Direct-sequence spread symbols by a binary chip code._ 
```C++
void dp_dsss_spread (
    const float _Complex * syms,
    size_t syms_len,
    const uint8_t * code,
    size_t code_len,
    int sf,
    float _Complex * out
) 
```



The wfm-namespace alias of [**dp\_wfm\_dsss\_spread()**](wfm__dsp_8h.md#function-dp_wfm_dsss_spread): `out[i*sf + j] = syms[i] * (code[j] ? -1 : +1)`, so each symbol is repeated over `sf` chips with a per-chip sign flip. Only the first `sf` chips of `code` are used. If `sf` &lt; 1 or `code_len` &lt; `sf` the spread is refused and the output is zeroed instead (`syms_len * sf` slots, none when `sf` &lt; 1); no error is raised.




**Parameters:**


* `syms` Complex data symbols. 
* `syms_len` Number of symbols in `syms`. 
* `code` Chip code, one chip per byte, 0 or 1. 
* `code_len` Number of chips in `code` (must be &gt;= `sf`). 
* `sf` Spreading factor, chips per symbol (&gt;= 1). 
* `out` `syms_len * sf` chips. 




        

<hr>



### function dp\_field\_bits 

_A Field's bits from its text form_  _the one door from text to the bits every frame object takes._
```C++
size_t dp_field_bits (
    const char * spec,
    uint8_t * out,
    const char ** why
) 
```



The grammar is docs/design/frame-description.md §F.1, read once by [**dp\_wfm\_field\_parse**](wfm__frame_8h.md#function-dp_wfm_field_parse) and rendered once by [**dp\_wfm\_field\_render**](wfm__frame_8h.md#function-dp_wfm_field_render), both inside [**dp\_wfm\_field\_bits**](wfm__frame_8h.md#function-dp_wfm_field_bits); this is that call with the output sized to fit. `0101` and `0x1ACFFC1D` are literals, `pn:LEN:REG[:SEED [:POLY]][:galois|fibonacci]`, `gold:LEN:REG:TA:SA:TB:SB` and `dotted:LEN` are generated, and any of them takes `*REPS`. Text outside the grammar is refused, never repaired: `pn::10`, `12abc` and `0102` all raise.




**Parameters:**


* `spec` NUL-terminated Field text. 
* `out` receives the bits, one per byte, 0 or 1; sized by `dp_wfm_field_bits (spec, NULL, 0, NULL)`. 
* `why` optional; as [**dp\_wfm\_field\_bits**](wfm__frame_8h.md#function-dp_wfm_field_bits)  a STATIC sentence naming the refusal, NULL on success. The binding raises it as the ValueError's message. 



**Returns:**

the bits written, or 0 on refusal (the binding raises).



```C++
>>> from doppler.wfm import field_bits
>>> field_bits("0x1A").tolist()          # hex, MSB first
[0, 0, 0, 1, 1, 0, 1, 0]
>>> field_bits("dotted:4*2").tolist()    # a repeat is the same bits again
[1, 0, 1, 0, 1, 0, 1, 0]
>>> len(field_bits("pn:1023:10"))        # an m-sequence, 10-bit register
1023
>>> field_bits("pn::10")
Traceback (most recent call last):
    ...
ValueError: LEN, the output length in bits, must be a number > 0
```
 


        

<hr>



### function dp\_mls\_poly 

_Maximal-length-sequence primitive polynomial for a length-_ `n` _LFSR. Returns the tap mask (in the same bit convention the synth/PN engine uses for_`pn_poly = 0` _) that drives an_`n-stage` _Fibonacci LFSR through its full 2^n - 1 state period. Thin public alias over the synth engine's MLS table; valid for_`n` _in 2..64 and returns 0 otherwise._
```C++
uint64_t dp_mls_poly (
    uint32_t n
) 
```





**Parameters:**


* `n` LFSR length in stages (2..64). 



**Returns:**

Primitive-polynomial tap mask, or 0 if `n` is out of range. 
```C++
>>> from doppler.wfm import mls_poly
>>> hex(mls_poly(7))
'0x41'
```
 





        

<hr>



### function dp\_qpsk\_map 

_Map QPSK symbol indices {0, 1, 2, 3} to Gray-coded symbols (cf32). Gray coding: adjacent indices differ in exactly one bit, minimising BER at low SNR. Bit 0 (LSB) controls I, bit 1 controls Q: I = (1 - 2\*b\_i) / sqrt(2), Q = (1 - 2\*b\_q) / sqrt(2). Output is unit-power (\|sym\| = 1.0 exactly). The four constellation points lie at the cardinal diagonals of the IQ plane._ 
```C++
void dp_qpsk_map (
    const uint8_t * syms,
    size_t syms_len,
    float _Complex * out
) 
```





**Parameters:**


* `syms` Array of uint8 symbol indices; values must be in {0,1,2,3}. Bits above position 1 are ignored. 
* `syms_len` Number of elements in `syms`. 
* `out` Output buffer of at least `syms_len` cf32 elements. 
```C++
>>> from doppler.wfm import qpsk_map
>>> import numpy as np
>>> idx = np.array([0, 1, 2, 3], dtype=np.uint8)
>>> out = qpsk_map(idx)
>>> [round(float(v.real), 4) for v in out]
[0.7071, -0.7071, 0.7071, -0.7071]
>>> [round(float(v.imag), 4) for v in out]
[0.7071, 0.7071, -0.7071, -0.7071]
```
 




        

<hr>



### function dp\_rc\_h 

_Analytic raised-cosine (matched RRC pair) pulse at arbitrary times._ 
```C++
void dp_rc_h (
    const double * t,
    size_t t_len,
    double * out,
    double beta
) 
```



Evaluates the header-inline dp\_wfm\_rc\_h() at each `t[i]`: the full raised cosine, normalized to g(0) = 1 and zero at every nonzero integer t, i.e. the matched-filter output a TX/RX RRC pair delivers at timing offset t. The t = +-1/(2\*beta) singularity uses its closed-form limit. If `beta` is outside 0 to 1 (or NaN) the output is zeroed instead; no error is raised.




**Parameters:**


* `t` Times in symbol periods, relative to the pulse center. 
* `t_len` Number of entries in `t` (and in `out`). 
* `out` `t_len` values, `out[i] = g(t[i])`. 
* `beta` Roll-off factor, 0 to 1. 




        

<hr>



### function dp\_rrc\_h 

_Analytic root-raised-cosine pulse at arbitrary times._ 
```C++
void dp_rrc_h (
    const double * t,
    size_t t_len,
    double * out,
    double beta
) 
```



Evaluates the header-inline dp\_wfm\_rrc\_h() at each `t[i]`: the unnormalized RRC impulse response (peak `1 - beta + 4*beta/pi` at t = 0), with the t = 0 and t = +-1/(4\*beta) singularities replaced by their closed-form limits. Use it when the pulse is needed off the integer sample grid; [**dp\_rrc\_taps()**](wfm__core_8h.md#function-dp_rrc_taps) remains the call for filter taps. If `beta` is outside 0 to 1 (or NaN) the output is zeroed instead; no error is raised.




**Parameters:**


* `t` Times in symbol periods, relative to the pulse center. 
* `t_len` Number of entries in `t` (and in `out`). 
* `out` `t_len` values, `out[i] = h(t[i])`. 
* `beta` Roll-off factor, 0 to 1. 




        

<hr>



### function dp\_rrc\_taps 

_Unit-energy root-raised-cosine pulse-shaping taps._ 
```C++
void dp_rrc_taps (
    double beta,
    int sps,
    int span,
    float * out
) 
```



The wfm-namespace alias of [**dp\_wfm\_rrc\_taps()**](wfm__dsp_8h.md#function-dp_wfm_rrc_taps): fills `out` with `2*span*sps + 1` real taps, symmetric about the center tap and scaled so the sum of squares is 1 (cascading TX and RX gives a Nyquist raised cosine). If `sps` or `span` is below 1 the filter is refused and the `2*span*sps + 1` output slots are zeroed instead; no error is raised.




**Parameters:**


* `beta` Roll-off factor, 0 to 1. 
* `sps` Samples per symbol (&gt;= 1). 
* `span` One-sided filter span in symbols (&gt;= 1). 
* `out` `2*span*sps + 1` floats. 




        

<hr>



### function dp\_wfm\_awgn\_amplitude 

_Compute the per-component AWGN amplitude for a target SNR. The AWGN engine uses equal-power I and Q noise: complex noise power is 2 \* amplitude². This function inverts that relationship for a given_ `signal_power` _and_`snr_db` _(measured over the full sample-rate bandwidth): amplitude = sqrt(signal\_power / (2 \* 10^(snr\_db / 10))). Pass the result directly to_`dp_awgn_create` _to get the exact noise level that corresponds to the requested SNR._
```C++
float dp_wfm_awgn_amplitude (
    float snr_db,
    float signal_power
) 
```





**Parameters:**


* `snr_db` Target SNR in dB, referenced to the full sample rate. 
* `signal_power` RMS power of the signal (e.g. 1.0 for unit-power complex tones or unit-energy BPSK/QPSK symbols). 



**Returns:**

Per-component AWGN amplitude (sigma for one I or Q channel). 
```C++
>>> from doppler.wfm import wfm_awgn_amplitude
>>> round(float(wfm_awgn_amplitude(10.0, 1.0)), 6)
0.223607
>>> round(float(wfm_awgn_amplitude(0.0, 1.0)), 6)
0.707107
```
 





        

<hr>



### function dp\_wfm\_ebno\_to\_snr\_db 

_Convert Eb/No (dB) to SNR (dB) over the full sample-rate band. Digital communication systems are typically specified in Eb/No; doppler uses an fs-band SNR internally. The conversion is: SNR\_fs = Eb/No + 10 log10(bits\_per\_symbol) - 10 log10(samples\_per\_symbol) For BPSK (bits\_per\_symbol=1, sps=8) at Eb/No=10 dB this gives ~0.97 dB. For QPSK (bits\_per\_symbol=2, sps=8) at Eb/No=10 dB this gives ~3.98 dB._ 
```C++
float dp_wfm_ebno_to_snr_db (
    float ebno_db,
    int bits_per_symbol,
    float samples_per_symbol
) 
```





**Parameters:**


* `ebno_db` Eb/No in dB (energy per bit over noise spectral density). 
* `bits_per_symbol` Bits carried per modulation symbol: 1 for BPSK, 2 for QPSK. 
* `samples_per_symbol` Oversampling ratio (sps), e.g. 8.0. 



**Returns:**

SNR in dB measured over the full sample-rate bandwidth. 
```C++
>>> from doppler.wfm import wfm_ebno_to_snr_db
>>> round(float(wfm_ebno_to_snr_db(10.0, 2, 8.0)), 4)
3.9794
>>> round(float(wfm_ebno_to_snr_db(10.0, 1, 8.0)), 4)
0.9691
```
 





        

<hr>



### function dp\_zadoff\_chu 

_A Zadoff-Chu sequence of root_ `u` _and length_`n_zc` _._
```C++
size_t dp_zadoff_chu (
    uint32_t u,
    uint32_t n_zc,
    float _Complex * out,
    const char ** why
) 
```



The wfm-namespace door to [**dp\_wfm\_zadoff\_chu**](wfm__dsp_8h.md#function-dp_wfm_zadoff_chu), with the output sized to fit. Two public names for one function, because jm binds a module function through a symbol of its own name and signature: this one is the binding's, and C callers use the kernel, which takes a capacity. The sequence is `exp(-j pi u n (n + c) / n_zc)`, `c = 1` at an odd length and 0 at an even one. 3GPP defines odd lengths only, with `c = 1` (TS 36.211 6.11.1.1); the even case is the general Zadoff-Chu definition. Unit magnitude, and zero periodic autocorrelation at every nonzero lag when `u` is coprime to `n_zc`.




**Parameters:**


* `u` the root, 1 to `n_zc - 1`, coprime to `n_zc`. 
* `n_zc` the length, 2 to 2\*\*20. 
* `out` receives `n_zc` elements; sized by `dp_wfm_zadoff_chu (u, n_zc, NULL, 0, NULL)`. 
* `why` optional; the refusal as a static sentence, which the binding raises as the ValueError's message. 



**Returns:**

`n_zc`, or 0 on a refusal (the binding raises).



```C++
>>> import numpy as np
>>> from doppler.wfm import zadoff_chu
>>> zc = zadoff_chu(25, 63)                  # LTE PSS root 25
>>> zc.dtype, len(zc)
(dtype('complex64'), 63)
>>> bool(np.allclose(np.abs(zc), 1))
True
>>> lag1 = np.vdot(zc, np.roll(zc, -1)) / 63  # periodic autocorrelation
>>> bool(abs(lag1) < 1e-6)
True
>>> pss = np.delete(zc, 31)                  # the 62 subcarriers, DC dropped
>>> len(pss)
62
>>> zadoff_chu(21, 63)
Traceback (most recent call last):
    ...
ValueError: the root shares a factor with the length
```
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_core.h`

