

# Struct dp\_wfm\_source\_t



[**ClassList**](annotated.md) **>** [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md)



_One additive source within a segment: a_ `synth` _config + its level._[More...](#detailed-description)

* `#include <wfm_compose.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**acq\_code**](#variable-acq_code)  <br> |
|  size\_t | [**acq\_reps**](#variable-acq_reps)  <br> |
|  int | [**background**](#variable-background)  <br> |
|  double | [**bandwidth**](#variable-bandwidth)  <br> |
|  double | [**carrier\_hz**](#variable-carrier_hz)  <br> |
|  int | [**cell\_id**](#variable-cell_id)  <br> |
|  size\_t | [**code\_only\_symbols**](#variable-code_only_symbols)  <br> |
|  int | [**code\_rate**](#variable-code_rate)  <br> |
|  int | [**constellation**](#variable-constellation)  <br> |
|  int | [**control\_symbols**](#variable-control_symbols)  <br> |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**data**](#variable-data)  <br> |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**data\_code**](#variable-data_code)  <br> |
|  const char \* | [**data\_from\_file**](#variable-data_from_file)  <br> |
|  size\_t | [**data\_len**](#variable-data_len)  <br> |
|  [**dp\_wfm\_data\_stats\_t**](structdp__wfm__data__stats__t.md) | [**data\_sent**](#variable-data_sent)  <br> |
|  double | [**doppler**](#variable-doppler)  <br> |
|  double | [**doppler\_hi**](#variable-doppler_hi)  <br> |
|  int | [**doppler\_lifetime**](#variable-doppler_lifetime)  <br> |
|  double | [**doppler\_rate**](#variable-doppler_rate)  <br> |
|  double | [**doppler\_rate\_hi**](#variable-doppler_rate_hi)  <br> |
|  int | [**dsss\_code\_only**](#variable-dsss_code_only)  <br> |
|  double | [**f\_end**](#variable-f_end)  <br> |
|  double | [**f\_end\_hi**](#variable-f_end_hi)  <br> |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**fill**](#variable-fill)  <br> |
|  const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* | [**frame**](#variable-frame)  <br> |
|  size\_t | [**frame\_symbols**](#variable-frame_symbols)  <br> |
|  double | [**freq**](#variable-freq)  <br> |
|  double | [**freq\_hi**](#variable-freq_hi)  <br> |
|  size\_t | [**gap**](#variable-gap)  <br> |
|  double | [**level**](#variable-level)  <br> |
|  double | [**level\_hi**](#variable-level_hi)  <br> |
|  int | [**lfsr**](#variable-lfsr)  <br> |
|  int | [**mac**](#variable-mac)  <br> |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**mac\_header**](#variable-mac_header)  <br> |
|  int | [**modulation**](#variable-modulation)  <br> |
|  size\_t | [**n\_symbols**](#variable-n_symbols)  <br> |
|  int | [**pn\_length**](#variable-pn_length)  <br> |
|  uint64\_t | [**pn\_poly**](#variable-pn_poly)  <br> |
|  int | [**pulse**](#variable-pulse)  <br> |
|  unsigned | [**ranged**](#variable-ranged)  <br> |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**retired\_bits**](#variable-retired_bits)  <br> |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**retired\_crc**](#variable-retired_crc)  <br> |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**retired\_sync**](#variable-retired_sync)  <br> |
|  double | [**rrc\_beta**](#variable-rrc_beta)  <br> |
|  int | [**rrc\_span**](#variable-rrc_span)  <br> |
|  int | [**scrambler\_init**](#variable-scrambler_init)  <br> |
|  uint32\_t | [**seed**](#variable-seed)  <br> |
|  double | [**snr**](#variable-snr)  <br> |
|  double | [**snr\_hi**](#variable-snr_hi)  <br> |
|  int | [**snr\_mode**](#variable-snr_mode)  <br> |
|  size\_t | [**span**](#variable-span)  <br> |
|  int | [**sps**](#variable-sps)  <br> |
|  int | [**standard**](#variable-standard)  <br> |
|  double | [**symbol\_rate**](#variable-symbol_rate)  <br> |
|  float \_Complex \* | [**symbols**](#variable-symbols)  <br> |
|  int | [**type**](#variable-type)  <br> |
|  size\_t | [**window**](#variable-window)  <br> |
|  int | [**wlan**](#variable-wlan)  <br> |












































## Detailed Description


The nine synth fields mirror `dp_wfm_synth_create()` (minus `fs`, which is the segment's — one receiver, one sample rate). `level` is the source's average power in dBFS (≤0); the segment sums its sources, each scaled by `10^(level/20)`.


Any of `freq`/`snr`/`level`/`f_end` may be a per-repeat uniform draw: set the matching `DP_WFM_RANGE_*` bit in `ranged`, leave the scalar as `lo`, and put `hi` in the `*_hi` companion (see the `ranged` enum). 


    
## Public Attributes Documentation




### variable acq\_code 

```C++
dp_wfm_seq_t dp_wfm_source_t::acq_code;
```



The preamble code, sent acq\_reps times at the head of the frame (a Field's \*REPS on the command line and in a scene)  the coherent pull-in target BurstDespreader.set\_acq and BurstDemod.set\_preamble lock to. For type=dsss it is unmodulated chips ahead of the spread frame; for type=bits it is the head of the bit pattern. Setting it is what makes a source FRAMED. 


        

<hr>



### variable acq\_reps 

```C++
size_t dp_wfm_source_t::acq_reps;
```



Preamble repetitions: periods of acq\_code before the sync word. On the command line and in a scene it is acq\_code's \*REPS. 


        

<hr>



### variable background 

```C++
int dp_wfm_source_t::background;
```



Mark this source as part of the static background field (0/1). Plan.prepare() folds a contiguous leading run of background sources into ONE pre-summed cache entry instead of caching each separately, so a scene of many fixed emitters costs one buffer rather than hundreds. The composite is overridable as a unit: it takes a single slot in gains/phases/enable and counts as one in n\_sources(), so scaling it trims the whole field while its members keep their relative levels. Background sources must come first in the segment (a non-prefix ordering is rejected by prepare, since the fold would no longer reproduce compose bit-for-bit). Ignored by compose() and by standalone Synth.steps(). 


        

<hr>



### variable bandwidth 

```C++
double dp_wfm_source_t::bandwidth;
```



For type=ofdm: the channel bandwidth in Hz; 0 is 20e6, the default. For 802.11a/g/p/j, 20e6, 10e6 or 5e6, and the segment's fs must be an integer multiple of it, at most 128 times it; the multiple is the oversampling M, done by a larger transform. For lte or nr, a row of the standard's table (see standard), and fs is n\_fft \* 15 kHz: unset, the smallest power-of-two n\_fft that holds the carrier (30.72 MHz at 20 MHz). Set on a live ofdm source whose rate wlan spells, a bandwidth other than 20 MHz is refused at once. 


        

<hr>



### variable carrier\_hz 

```C++
double dp_wfm_source_t::carrier_hz;
```



RF carrier in Hz that the ppm figures are referred to. It gives the coherent carrier rotation that accompanies the time-base warp; 0 warps the clock alone, with no carrier rotation  a legitimate scene, not an unset field. Independent of doppler/doppler\_rate. 


        

<hr>



### variable cell\_id 

```C++
int dp_wfm_source_t::cell_id;
```



For type=ofdm with standard lte or nr: N\_ID^cell, LTE 0 to 503, NR 0 to 1007; it selects the reference signal and the primary sync signal's root. Refused on any other source but 0. 


        

<hr>



### variable code\_only\_symbols 

```C++
size_t dp_wfm_source_t::code_only_symbols;
```



Continuous dsss: pure-code symbols opening each frame of frame\_symbols symbols. The data pauses through them and runs on across frames, so a searcher can integrate coherently over the window; once a payload ends, no window is sent. At most frame\_symbols, and fewer when a data source is set; 0 with frame\_symbols 0 = no window. 


        

<hr>



### variable code\_rate 

```C++
int dp_wfm_source_t::code_rate;
```



For type=ofdm: the convolutional code rate, one of 1/2, 2/3, 3/4, 5/6; given with constellation, or neither is. auto (the default) as for constellation. Set on a live ofdm source, the pair stays whole by constellation's rules, mirrored. On any other type it reads back what was given, auto unless set. 


        

<hr>



### variable constellation 

```C++
int dp_wfm_source_t::constellation;
```



For type=ofdm: the subcarrier constellation. For 802.11 (standard auto), one of bpsk, qpsk, qam16, qam64; the pair with code\_rate must be a row of the standard's rate table, and is given whole or not at all. auto (the default) is the pair wlan names, or with no wlan the 36 Mb/s pair, qam16 and 3/4 (18 or 9 Mb/s at a 10 or 5 MHz bandwidth). For lte or nr, one of qpsk, qam16, qam64, qam256, with no code rate; auto is qam64. In C the index 0 is bpsk, so a zeroed source given standard lte or nr sets constellation, to auto or a name. A Synth reads, and a record holds, the resolved value, never auto. Set on a live ofdm source, the pair stays whole: with code\_rate auto, code\_rate is fixed at the value it read; auto returns both halves to auto; beside wlan it is refused; a pair the table lacks is written and refused when the source builds (dp\_wfm\_source\_set\_constellation). On any other type it reads back what was given, auto unless set. 


        

<hr>



### variable control\_symbols 

```C++
int dp_wfm_source_t::control_symbols;
```



For type=ofdm with standard lte or nr: OFDM symbols of control region at the start of each subframe (LTE) or slot (NR), 1 to 3, or 2 to 4 for LTE at 10 resource blocks or fewer (TS 36.211 Table 6.7-1), carried as QPSK stand-ins; 0 (the default) is LTE's 2 or NR's 1. A Synth reads, and a record holds, the resolved value, never 0. Refused on any other source but 0. 


        

<hr>



### variable data 

```C++
dp_wfm_seq_t dp_wfm_source_t::data;
```



A frame's payload drawn from a data source: a Field on the command line and in a scene, a bit array in Python. The source is split into data\_len-bit frames, one chunk per frame, and its last chunk is padded from fill. For type=bits, bpsk/qpsk/pn framed, a dsss burst (one burst per frame), and continuous dsss (one bit per data symbol, or, with a carried frame, one frame after another); not with data\_from\_file. A type=ofdm source given neither takes pn:768:15, 96 octets of the PN15 m-sequence from its default seed, which with the default mac's FCS is a 100-octet PSDU. 


        

<hr>



### variable data\_code 

```C++
dp_wfm_seq_t dp_wfm_source_t::data_code;
```



For type=dsss: the payload spreading code, a second code distinct from acq\_code. Every frame bit (sync, payload, crc) is XOR-spread across its full length, so len(data\_code) is the spreading factor. 


        

<hr>



### variable data\_from\_file 

```C++
const char* dp_wfm_source_t::data_from_file;
```



A data source read from a file of packed octets, MSB first, or `-` for stdin, instead of data. Not on the Python face: there a file is cvt.bytes\_to\_bin of its bytes, passed as data (payload-data-source.md section 4.9). Borrowed, so it must outlive the source. 


        

<hr>



### variable data\_len 

```C++
size_t dp_wfm_source_t::data_len;
```



Bits of the data source per frame: the data:LEN field of the common frame (preamble x reps, sync, data:LEN, crc). 0 takes a finite source whole, as one frame. A carried frame names its own data field, and this is then 0 or that field's LEN. Continuous dsss has no common frame, and refuses it unless a frame is carried. 


        

<hr>



### variable data\_sent 

```C++
dp_wfm_data_stats_t dp_wfm_source_t::data_sent;
```



What this source's data sent in the composer's latest instance: its frames, the fill bits padding the last, its idle frames, the source bits read and, for data\_from\_file, the dp\_hash64 of the octets read. The truth record and SigMF carry (payload-data-source.md section 4.8), kept by the composer, which clears it at create; zero until an instance has sent a frame. Not an input: no face sets it. 


        

<hr>



### variable doppler 

```C++
double dp_wfm_source_t::doppler;
```



Clock Doppler in ppm: the received time base is rescaled by 1 + doppler\*1e-6, so the symbol and chip rates move with the carrier and a timing loop sees the error a carrier-only `freq` offset hides. Accepts a (lo, hi) tuple drawn uniformly per repeat, like freq/snr. Zero doppler AND zero doppler\_rate means no channel is built at all, so a source that does not ask for Doppler renders exactly as it always did. 


        

<hr>



### variable doppler\_hi 

```C++
double dp_wfm_source_t::doppler_hi;
```



upper bound when DP\_WFM\_RANGE\_DOPPLER is set 


        

<hr>



### variable doppler\_lifetime 

```C++
int dp_wfm_source_t::doppler_lifetime;
```



How long this source's Doppler channel lives. per\_instance: the channel dies with each `repeats` instance, so the geometry restarts  the repeated-trial shape, which composes with a ranged doppler re-drawn per instance. persist: one continuous pass carries across the segment's gaps and repeat instances, keyed by (segment, source) position  the only lifetime under which doppler\_rate accumulates across a multi-burst scene. compose(), stream() and Plan.prepare() all honour both. 


        

<hr>



### variable doppler\_rate 

```C++
double dp_wfm_source_t::doppler_rate;
```



Linear ramp on `doppler`, in ppm per second of elapsed stream time. The channel runs through a segment's gaps as well as its on-time  an emitter does not stop moving because its burst ended  so this is per second, not per second of on-time. Accepts a (lo, hi) tuple drawn uniformly per repeat. 


        

<hr>



### variable doppler\_rate\_hi 

```C++
double dp_wfm_source_t::doppler_rate_hi;
```



upper bound when DP\_WFM\_RANGE\_DOPPLER\_RATE 


        

<hr>



### variable dsss\_code\_only 

```C++
int dp_wfm_source_t::dsss_code_only;
```



Continuous dsss data source: 1 = code-only (the pure spreading code, no data modulation); 0 = data-modulated (the payload when supplied, else the seeded PN). Ignored for burst dsss and non-dsss types. 


        

<hr>



### variable f\_end 

```C++
double dp_wfm_source_t::f_end;
```



Chirp end frequency in Hz; ignored by other types. 


        

<hr>



### variable f\_end\_hi 

```C++
double dp_wfm_source_t::f_end_hi;
```



upper bound when DP\_WFM\_RANGE\_FEND is set 


        

<hr>



### variable fill 

```C++
dp_wfm_seq_t dp_wfm_source_t::fill;
```



The bits that pad a data source's last frame when it does not divide into data\_len-bit frames, tiled from their first bit; stdin on a framed source always needs them. Without them such a source is refused before the first sample. A Field on the command line and in a scene, a bit array in Python. Continuous dsss with no carried frame has none to pad, and refuses it. 


        

<hr>



### variable frame 

```C++
const dp_wfm_frame_desc_t* dp_wfm_source_t::frame;
```



A frame DESCRIPTION, the whole frame: fields in wire order, and stages that each name the span they cover (crc16, rs, randomise, interleave, conv, or a kind of your own). It is the only way a source says anything but the common frame: a coding stage, a field of the caller's own bits at a position of their choosing, a stage covering a span they name. `wfmgen --frame FILE`, a scene's `frame` key and Python's `frame=` (a FrameDesc or a Frame) all land here. When it is set it IS the frame, and an unspread acq\_code beside it is refused. NULL means the common frame, `[preamble x reps | data]`, which `dp_wfm_frame_fixed()` builds from acq\_code and the data source; a sync word or a CRC is a field or a stage of a description, never a flat field. A C caller's description is borrowed, exactly as `dp_wfm_seq_t` is borrowed elsewhere here, so it must outlive the source. The composer and a Python source hold their own copy (`dp_wfm_frame_copy()`), so a later change to the FrameDesc does not reach them. On the Python face `frame=` is an input: read it back from the composer's JSON (its getter is jm's, pending removal: doppler#1694). KERNELS stay in C by design. A description names a stage's KIND; the code that runs it is a `dp_wfm_frame_ops_t` entry, and a caller adding a genuinely new transform (convolutional interleaving, say) writes that kernel in C and hands it to `dp_wfm_frame_assemble` directly. 


        

<hr>



### variable frame\_symbols 

```C++
size_t dp_wfm_source_t::frame_symbols;
```



Continuous dsss: the frame, in symbols, that code\_only\_symbols opens; give it with code\_only\_symbols, or both 0 for no window. The frame runs on the stream's own symbol clock, so its edges land at any chip phase. 


        

<hr>



### variable freq 

```C++
double dp_wfm_source_t::freq;
```



Carrier or offset frequency in Hz; for chirp, the sweep start. With fs = 1 it is in normalised cycles per sample. Past half of fs, of either sign, it is refused. 


        

<hr>



### variable freq\_hi 

```C++
double dp_wfm_source_t::freq_hi;
```



upper bound when DP\_WFM\_RANGE\_FREQ is set 


        

<hr>



### variable gap 

```C++
size_t dp_wfm_source_t::gap;
```



For type=ofdm: idle samples after each PPDU, at the output rate, filled with noise at the source's noise variance. 


        

<hr>



### variable level 

```C++
double dp_wfm_source_t::level;
```



Source power in dBFS (&lt;= 0; 0 is unit power). Applies when summed in a Segment or Composer, as a gain of 10^(level/20); a standalone Synth.steps() ignores it. 


        

<hr>



### variable level\_hi 

```C++
double dp_wfm_source_t::level_hi;
```



upper bound when DP\_WFM\_RANGE\_LEVEL is set 


        

<hr>



### variable lfsr 

```C++
int dp_wfm_source_t::lfsr;
```



PN LFSR realisation. Both give the same period; fibonacci's chips are galois's in reverse order. 


        

<hr>



### variable mac 

```C++
int dp_wfm_source_t::mac;
```



For type=ofdm: how the caller's octets become the PSDU. none: as given. fcs: an MPDU without its FCS, which the PHY appends. data: a header (mac\_header) and a body, with the FCS appended. auto (the default) is fcs; a Synth reads, and a record holds, fcs. On any other type it reads back what was given, auto unless set. 


        

<hr>



### variable mac\_header 

```C++
dp_wfm_seq_t dp_wfm_source_t::mac_header;
```



For type=ofdm with mac=data: the MAC header, 24 or 30 octets (a data frame's header). A Field of whole octets on the command line and in a scene, where a hex Field such as 0x08020000 is the octets it spells; a bit array in Python, 8 bits per octet, each octet's first bit the most significant (bytes.fromhex is not accepted: np.unpackbits(np.frombuffer(octets, np.uint8)) makes the bits). The PHY appends the frame's octets (the data source) and the FCS. Refused with mac none or fcs, and without it for mac data. 


        

<hr>



### variable modulation 

```C++
int dp_wfm_source_t::modulation;
```



Symbol mapping of a bits pattern. none: the pattern shaped and output as-is (NRZ). bpsk: +/-1 symbols. qpsk: Gray-coded symbols from pairs of bits. 


        

<hr>



### variable n\_symbols 

```C++
size_t dp_wfm_source_t::n_symbols;
```



type=symbols: stream length 


        

<hr>



### variable pn\_length 

```C++
int dp_wfm_source_t::pn_length;
```



PN LFSR register length in bits, 2 to 64 for the PN-bearing types; the sequence period is 2^pn\_length - 1. Unused by noise, which records it as 0. 


        

<hr>



### variable pn\_poly 

```C++
uint64_t dp_wfm_source_t::pn_poly;
```



PN generator polynomial, in the Galois bit-vector convention; 0 selects a maximal-length (MLS) polynomial for pn\_length. It must fit the pn\_length-bit register: a bit at or above it is refused, not masked. A polynomial above 2^53 does not survive a JSON number, so a scene file needs 0 (auto) for such a register. 


        

<hr>



### variable pulse 

```C++
int dp_wfm_source_t::pulse;
```



Pulse shape per symbol or chip, for pn/bpsk/qpsk/bits/symbols/dsss. rect: rectangular, no ISI filtering. rrc: root-raised cosine; see rrc\_beta and rrc\_span. 


        

<hr>



### variable ranged 

```C++
unsigned dp_wfm_source_t::ranged;
```



DP\_WFM\_RANGE\_{FREQ,SNR,LEVEL,FEND,DOPPLER\*} bitmask 


        

<hr>



### variable retired\_bits 

```C++
dp_wfm_seq_t dp_wfm_source_t::retired_bits;
```



RETIRED (doppler#1718): nothing reads it but the refusal. A payload is drawn from a data source, so bits=, and its aliases payload= and pattern=, are refused naming data=; the CLI and a scene refuse bits and "payload" the same way. 


        

<hr>



### variable retired\_crc 

```C++
dp_wfm_seq_t dp_wfm_source_t::retired_crc;
```



RETIRED (doppler#1617): nothing reads it but the refusal. A CRC is a stage of the frame DESCRIPTION, so crc= is refused naming frame=, whatever its value (crc="none" included); the CLI's crc builds that description for you, and a scene refuses the "crc" key. 


        

<hr>



### variable retired\_sync 

```C++
dp_wfm_seq_t dp_wfm_source_t::retired_sync;
```



RETIRED (doppler#1617): nothing reads it but the refusal. The frame-sync word is a field of the frame DESCRIPTION, so sync= is refused naming frame=; the CLI's sync builds that description for you, and a scene refuses the "sync" key. 


        

<hr>



### variable rrc\_beta 

```C++
double dp_wfm_source_t::rrc_beta;
```



RRC roll-off factor, in (0, 1], when pulse=rrc. 


        

<hr>



### variable rrc\_span 

```C++
int dp_wfm_source_t::rrc_span;
```



RRC filter support in symbols when pulse=rrc, ONE-SIDED: the filter has 2\*rrc\_span\*sps + 1 taps, unit energy (sum of h^2 = 1). 


        

<hr>



### variable scrambler\_init 

```C++
int dp_wfm_source_t::scrambler_init;
```



For type=ofdm: the 7-bit initial state of the data scrambler, 1 to 127. 0 draws a fresh state for each PPDU from seed, so a run is reproducible and a resume re-renders the same PPDU. 


        

<hr>



### variable seed 

```C++
uint32_t dp_wfm_source_t::seed;
```



PRNG and LFSR seed for the noise and PN streams. Deterministic: vary it for run-to-run change. For a PN-sourced type it starts the pn\_length-bit register, masked: a seed whose low pn\_length bits are zero starts the register at 1, as seed 0 does. 


        

<hr>



### variable snr 

```C++
double dp_wfm_source_t::snr;
```



Signal-to-noise ratio in dB, interpreted per snr\_mode. 100 or more is clean: no AWGN is added. 


        

<hr>



### variable snr\_hi 

```C++
double dp_wfm_source_t::snr_hi;
```



upper bound when DP\_WFM\_RANGE\_SNR is set 


        

<hr>



### variable snr\_mode 

```C++
int dp_wfm_source_t::snr_mode;
```



How snr is interpreted. auto: Es/N0 for bpsk/qpsk/dsss, and relative to full scale for tone/noise/pn/chirp/bits/symbols  bits included, because a bits frame has no symbol rate the engine can infer. fs: dB relative to full scale. ebno: Eb/N0, per bit. esno: Es/N0, per symbol; for a dsss burst the outer data symbol of len(data\_code) chips x sps samples, for a continuous dsss stream the fs/symbol\_rate samples the async symbol spans. 


        

<hr>



### variable span 

```C++
size_t dp_wfm_source_t::span;
```



Chirp sweep length in samples: the frequency ramps from freq to f\_end over this many samples, then holds at f\_end. 0 means the enclosing Segment's num\_samples. A standalone chirp (f\_end != freq) must declare it, so step(), steps(N) and any chunking of reads produce the same waveform; generating one without it raises. Ignored by non-chirp types. 


        

<hr>



### variable sps 

```C++
int dp_wfm_source_t::sps;
```



Samples per symbol (PSK) or per chip (PN): the oversampling factor. Unused by noise, which records it as 0. 


        

<hr>



### variable standard 

```C++
int dp_wfm_source_t::standard;
```



For type=ofdm: the layout its frames are. auto (the default) is 802.11's PPDUs. lte (TS 36.211) and nr (TS 38.211, 15 kHz, normal prefix) are a continuous downlink carrier, one frame of the data source a 10 ms radio frame of data\_bits bits (doppler.cellular.Downlink): data\_len is that count, and another is refused; constellation is qpsk, qam16, qam64 or qam256, auto qam64; bandwidth picks the resource blocks from the standard's table, LTE 1.4e6, 3e6, 5e6, 10e6, 15e6 or 20e6 (6 to 100), NR 5e6, 7e6, 10e6 and every 5e6 to 50e6 (25 to 270); fs is n\_fft \* 15 kHz, n\_fft a multiple of 128 holding them, and unset it is the smallest power of two that does (30.72 MHz at 20 MHz); window unset is none. Refused beside wlan, a code\_rate other than 1/2, scrambler\_init, a mac other than none, mac\_header, gap and bpsk: code\_rate 1/2 and mac none are 0, which a C source that skipped the defaults holds, so they read as not given, and a record omits them. With no data source it sends one radio frame of the PN15 m-sequence. Set on a live ofdm source, moving to lte or nr returns code\_rate to auto (the carrier is uncoded), and moving back to auto is refused while the constellation is given without a code\_rate (dp\_wfm\_source\_set\_standard). 


        

<hr>



### variable symbol\_rate 

```C++
double dp_wfm_source_t::symbol_rate;
```



For type=dsss: &gt; 0 selects CONTINUOUS asynchronous mode. The spreading code repeats endlessly and data rides on it at this symbol rate (Hz), independent of the code-epoch rate (chips/symbol = fs/sps/symbol\_rate, non-integer). No preamble/sync/CRC frame of its own: a carried `frame` is sent over and over. Data comes from the payload when supplied, else a seeded PN a receiver regenerates. Absent/0 = burst. 


        

<hr>



### variable symbols 

```C++
float _Complex* dp_wfm_source_t::symbols;
```



For type=symbols: a complex constellation stream. Each element is the output point itself, oversampled by sps, cycled, and RRC-shaped with pulse=rrc, which generalises any modulation (pi/4-QPSK, QAM, ...). 


        

<hr>



### variable type 

```C++
int dp_wfm_source_t::type;
```



Waveform type. tone: complex sinusoid. noise: AWGN. pn: PN sequence (LFSR). bpsk/qpsk: PN-driven modulation. chirp: linear-FM sweep. bits: a caller's bit pattern, with selectable modulation. symbols: a caller's complex constellation stream. dsss: spread spectrum  a two-code burst (repeated preamble + data-code-spread frame) by default, or a continuous asynchronous stream when symbol\_rate is set. 


        

<hr>



### variable window 

```C++
size_t dp_wfm_source_t::window;
```



For type=ofdm: the transition window in samples at the output rate, 0 for none. For 802.11, at most 80 times fs over bandwidth (the shortest OFDM symbol), and unset (DP\_WFM\_WINDOW\_UNSET, 2\*\*64 - 1) is the 100 ns default, 2 \* fs / bandwidth samples; for lte or nr, at most the shorter cyclic prefix, 144 n\_fft / 2048 samples, and unset is none. A scene or a record written from the source holds the count. A Synth reads that count at its fs: an unset 802.11 window reads 2, 4 or 8 at 1, 2 or 4 times the bandwidth, and at an fs with no oversampling DP\_WFM\_WINDOW\_UNSET, 2\*\*64 - 1, which the scene is refused for; an unset lte or nr window reads 0. What is stored, set and written is what was given. 


        

<hr>



### variable wlan 

```C++
int dp_wfm_source_t::wlan;
```



For type=ofdm: the data rate at 20 MHz in Mb/s, as Table 17-6 prints it, one of 6, 9, 12, 18, 24, 36, 48, 54: a second spelling of constellation and code\_rate (wlan 36 is constellation qam16 code-rate 3/4). 0 = not given. Refused beside a given constellation or code\_rate, at any other bandwidth (where a 10 or 5 MHz source is spelled by its constellation and code\_rate), and on any other type. Set on a live ofdm source, it is refused at once beside a given pair (set constellation or code\_rate to auto first), when no row of the table names it, and at a bandwidth other than 20 MHz. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_compose.h`

