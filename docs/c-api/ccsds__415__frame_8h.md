

# File ccsds\_415\_frame.h



[**FileList**](files.md) **>** [**ccsds**](dir_c033bcb1c91e23f54b625bfe2cf0448c.md) **>** [**ccsds\_415\_frame.h**](ccsds__415__frame_8h.md)

[Go to the source code of this file](ccsds__415__frame_8h_source.md)

_One period of the CCSDS 415.1-B-1 point's stimulus as a frame description: the gap, the acquisition sequence, the start sequence and one CCSDS TC transfer frame (232.0-B-4), field by field._ [More...](#detailed-description)

* `#include "doppler/ccsds/ccsds_415.h"`
* `#include "doppler/ccsds_tc/ccsds_tc.h"`
* `#include "doppler/wfm/wfm_frame.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ccsds\_415\_frame\_cfg\_t**](structdp__ccsds__415__frame__cfg__t.md) <br> |
| struct | [**dp\_ccsds\_415\_frame\_t**](structdp__ccsds__415__frame__t.md) <br> |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* | [**dp\_ccsds\_415\_frame\_default**](#function-dp_ccsds_415_frame_default) (void) <br>_The 415.1-B-1 frame as a receiver needs it: one description, shared by every caller, of a frame whose length each header gives._  |
|  int | [**dp\_ccsds\_415\_frame\_desc**](#function-dp_ccsds_415_frame_desc) ([**dp\_ccsds\_415\_frame\_t**](structdp__ccsds__415__frame__t.md) \* f, const [**dp\_ccsds\_415\_frame\_cfg\_t**](structdp__ccsds__415__frame__cfg__t.md) \* cfg, size\_t data\_octets, const char \*\* why) <br>_Describe one period of the 415.1-B-1 stimulus with a frame of_ `data_octets` _data octets._ |
|  size\_t | [**dp\_ccsds\_415\_period**](#function-dp_ccsds_415_period) (const [**dp\_ccsds\_415\_frame\_cfg\_t**](structdp__ccsds__415__frame__cfg__t.md) \* cfg, const uint8\_t \* data, size\_t data\_octets, uint8\_t \* out, size\_t max\_out, size\_t \* data\_off, const char \*\* why) <br>_Assemble one period of the 415.1-B-1 stimulus: the gap, the acquisition and start sequences and one TC transfer frame whose data field is_ `data` _._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CCSDS\_415\_ACQ\_BITS**](ccsds__415__frame_8h.md#define-dp_ccsds_415_acq_bits)  `128u`<br> |
| define  | [**DP\_CCSDS\_415\_DATA\_MAX**](ccsds__415__frame_8h.md#define-dp_ccsds_415_data_max)  `1017u`<br> |
| define  | [**DP\_CCSDS\_415\_DATA\_MIN**](ccsds__415__frame_8h.md#define-dp_ccsds_415_data_min)  `1u`<br> |
| define  | [**DP\_CCSDS\_415\_FRAME\_CFG\_DEFAULTS**](ccsds__415__frame_8h.md#define-dp_ccsds_415_frame_cfg_defaults)  `{ 42u, 1u, 0u, [**DP\_CCSDS\_415\_CODE\_ONLY\_SYM**](ccsds__415_8h.md#define-dp_ccsds_415_code_only_sym) }`<br> |
| define  | [**DP\_CCSDS\_415\_HEADER\_BITS**](ccsds__415__frame_8h.md#define-dp_ccsds_415_header_bits)  `40u`<br> |
| define  | [**DP\_CCSDS\_415\_START\_BITS**](ccsds__415__frame_8h.md#define-dp_ccsds_415_start_bits)  `[**DP\_CCSDS\_TC\_START\_BITS**](ccsds__tc_8h.md#define-dp_ccsds_tc_start_bits)`<br> |
| define  | [**DP\_CCSDS\_415\_START\_SEQ**](ccsds__415__frame_8h.md#define-dp_ccsds_415_start_seq)  `[**DP\_CCSDS\_TC\_START\_SEQ**](ccsds__tc_8h.md#define-dp_ccsds_tc_start_seq)`<br> |

## Detailed Description


docs/design/async-dsss-receiver.md §1.4 states the period; this is that table as DATA, a configuration of the general description in `wfm/wfm_frame.h` (which knows nothing about CCSDS), as [**dp\_ccsds\_tm\_frame\_describe()**](ccsds__tm__frame_8h.md#function-dp_ccsds_tm_frame_describe) is 131.0-B's. Every field is named, so a caller reads a field's place by name ([**dp\_wfm\_frame\_field\_index()**](wfm__frame_8h.md#function-dp_wfm_frame_field_index), [**dp\_wfm\_frame\_desc\_layout()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_layout)) and checks the frame with [**dp\_wfm\_frame\_desc\_crc\_ok()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_crc_ok) or [**dp\_wfm\_frame\_check()**](wfm__frame_8h.md#function-dp_wfm_frame_check).



|field   |bits   |content    |
|-----|-----|-----|
|`gap`   |`gap_sym`   |zeros: the code alone (415.1-B-1 §6.1)    |
|`acq`   |128   |1010...: the acquisition sequence (231.0-B-4 §7.2.2), DP\_WFM\_SEQ\_DOTTED    |
|`start`   |16   |EB90, bit 0 first (231.0-B-4 §5.2.2.2)    |
|`version`   |2   |`00` (232.0-B-4 §4.1.2.2.2)    |
|`bypass`   |1   |`1`, Type-B (§4.1.2.3.1)    |
|`ctrl_cmd`   |1   |`0`, Type-D (§4.1.2.3.2)    |
|`spare`   |2   |`00` (§4.1.2.4.2)    |
|`scid`   |10   |the spacecraft identifier (§4.1.2.5)    |
|`vcid`   |6   |the virtual channel identifier (§4.1.2.6)    |
|`length`   |10   |the frame's octets minus one (§4.1.2.7.2)    |
|`seq`   |8   |the frame sequence number (§4.1.2.8)    |
|`data`   |8 x octets   |the frame's data source (DP\_WFM\_SEQ\_DATA)    |
|`fecf`   |16   |CRC-16 over `version` .. `data` (§4.1.4)   |






The FECF is the description's own CRC stage, DP\_WFM\_STAGE\_CRC16: CRC-16 with G(X) = X^16 + X^12 + X^5 + 1, preset to all ones, no final inversion (dp\_crc16\_ccitt(), DP\_CRC\_16\_IBM\_3740), which is 232.0-B-4 §4.1.4.2's.


`version` and `spare` are marked as the same in every frame ([**dp\_wfm\_frame\_set\_fixed()**](wfm__frame_8h.md#function-dp_wfm_frame_set_fixed)), so a receiver takes a start with other bits there for no frame.


**Field 0 is the gap, not the start sequence**, so [**dp\_wfm\_frame\_desc\_rx()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_rx), which reads a receiver's sync word from field 0, refuses this description (test\_ccsds\_415\_frame.c pins the refusal). A receiver takes its marker from [**dp\_wfm\_frame\_desc\_marker()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_marker): the `start` field's 16 bits.


The description BORROWS the bit arrays in its [**dp\_ccsds\_415\_frame\_t**](structdp__ccsds__415__frame__t.md), so use it in place: a copy of the struct points into the original.



```C++
#include <doppler/ccsds/ccsds_415_frame.h>

dp_ccsds_415_frame_t        f;
dp_ccsds_415_frame_cfg_t    cfg = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
dp_wfm_frame_desc_layout_t     lay;
if (dp_ccsds_415_frame_desc (&f, &cfg, 17, NULL) != 0
    || dp_wfm_frame_desc_layout (&f.desc, &lay) != 0)
  return 1;
// lay.frame_bits == 275 + 128 + 16 + 40 + 17 * 8 + 16
```
 


    
## Public Functions Documentation




### function dp\_ccsds\_415\_frame\_default 

_The 415.1-B-1 frame as a receiver needs it: one description, shared by every caller, of a frame whose length each header gives._ 
```C++
const dp_wfm_frame_desc_t * dp_ccsds_415_frame_default (
    void
) 
```



It is what [**dp\_ccsds\_415\_frame\_desc()**](ccsds__415__frame_8h.md#function-dp_ccsds_415_frame_desc) builds with [**DP\_CCSDS\_415\_FRAME\_CFG\_DEFAULTS**](ccsds__415__frame_8h.md#define-dp_ccsds_415_frame_cfg_defaults). It is built on the first call, by whichever thread that is, and stays for the life of the program: there is nothing to free, and it cannot fail.


It is for reading frames. A frame reader or a receiver takes the length of each frame from its header, so the [**DP\_CCSDS\_415\_DATA\_MIN**](ccsds__415__frame_8h.md#define-dp_ccsds_415_data_min) octet this one is built with does not matter. To send a frame, use [**dp\_ccsds\_415\_period()**](ccsds__415__frame_8h.md#function-dp_ccsds_415_period), or [**dp\_ccsds\_415\_frame\_desc()**](ccsds__415__frame_8h.md#function-dp_ccsds_415_frame_desc) with your own length.




**Returns:**

The description; never NULL. The bits its fields borrow last as long as it does.



```C++
#include <doppler/doppler.h>
#include <stdio.h>

int
main (void)
{
  dp_frame_reader_state_t *reader = dp_frame_reader_create (
      dp_ccsds_415_frame_default (), -1, 0, 0.0, NULL);
  printf ("%d\n", dp_frame_reader_get_max_errors (reader)); // 1
  dp_frame_reader_destroy (reader);
  return 0;
}
```
 


        

<hr>



### function dp\_ccsds\_415\_frame\_desc 

_Describe one period of the 415.1-B-1 stimulus with a frame of_ `data_octets` _data octets._
```C++
int dp_ccsds_415_frame_desc (
    dp_ccsds_415_frame_t * f,
    const dp_ccsds_415_frame_cfg_t * cfg,
    size_t data_octets,
    const char ** why
) 
```



Fills `f` in place (see the file comment for the fields). The data field is a DP\_WFM\_SEQ\_DATA field: its bits come from the caller at assembly ([**dp\_wfm\_frame\_assemble\_data()**](wfm__frame_8h.md#function-dp_wfm_frame_assemble_data)). The header's `length` is a count of the fields `version` .. `fecf` ([**dp\_wfm\_frame\_set\_count()**](wfm__frame_8h.md#function-dp_wfm_frame_set_count)), so it follows `data_octets`, and a receiver sets the length it reads with [**dp\_wfm\_frame\_desc\_resize()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_resize). [**dp\_wfm\_frame\_desc\_layout()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_layout) gives the frame's length and where each field is.




**Parameters:**


* `f` receives the description and the bits it borrows. 
* `cfg` the arbitrary values and the gap; NULL takes [**DP\_CCSDS\_415\_FRAME\_CFG\_DEFAULTS**](ccsds__415__frame_8h.md#define-dp_ccsds_415_frame_cfg_defaults). 
* `data_octets` the data field's octets, [**DP\_CCSDS\_415\_DATA\_MIN**](ccsds__415__frame_8h.md#define-dp_ccsds_415_data_min) to [**DP\_CCSDS\_415\_DATA\_MAX**](ccsds__415__frame_8h.md#define-dp_ccsds_415_data_max). 
* `why` on refusal, receives a static sentence naming the fix; may be NULL. 



**Returns:**

0, or -1 with `why` set: data octets out of range, a value that does not fit its field, a gap of zero or more than [**DP\_WFM\_FIELD\_MAX\_BITS**](wfm__frame_8h.md#define-dp_wfm_field_max_bits) symbols, or NULL `f`.



```C++
dp_ccsds_415_frame_t f;
const char          *why = NULL;
if (dp_ccsds_415_frame_desc (&f, NULL, 1018, &why) != 0)
  puts (why);   // the data field holds 1 to 1,017 octets ...
```
 


        

<hr>



### function dp\_ccsds\_415\_period 

_Assemble one period of the 415.1-B-1 stimulus: the gap, the acquisition and start sequences and one TC transfer frame whose data field is_ `data` _._
```C++
size_t dp_ccsds_415_period (
    const dp_ccsds_415_frame_cfg_t * cfg,
    const uint8_t * data,
    size_t data_octets,
    uint8_t * out,
    size_t max_out,
    size_t * data_off,
    const char ** why
) 
```



The one place a period becomes bits: [**dp\_ccsds\_415\_frame\_desc()**](ccsds__415__frame_8h.md#function-dp_ccsds_415_frame_desc) describes it and [**dp\_wfm\_frame\_assemble\_data()**](wfm__frame_8h.md#function-dp_wfm_frame_assemble_data) assembles it, the FECF computed over the header and `data`. The rpm-consumer example sends its stimulus through this and the specification point's draw certifies against it, so the two cannot send different periods.




**Parameters:**


* `cfg` the arbitrary values and the gap; NULL takes [**DP\_CCSDS\_415\_FRAME\_CFG\_DEFAULTS**](ccsds__415__frame_8h.md#define-dp_ccsds_415_frame_cfg_defaults). 
* `data` the data field, `8 x data_octets` bits, one a byte (0 or 1), first bit on the wire first. May be NULL only when `out` is NULL. 
* `data_octets` [**DP\_CCSDS\_415\_DATA\_MIN**](ccsds__415__frame_8h.md#define-dp_ccsds_415_data_min) to [**DP\_CCSDS\_415\_DATA\_MAX**](ccsds__415__frame_8h.md#define-dp_ccsds_415_data_max). 
* `out` receives the period, one bit a byte; NULL asks for its length alone. 
* `max_out` bits `out` holds. 
* `data_off` receives the data field's first bit within the period; may be NULL. 
* `why` on refusal, receives a static sentence naming the fix; may be NULL. 



**Returns:**

the period's length in bits (written to `out` unless it is NULL), or 0 with `why` set: [**dp\_ccsds\_415\_frame\_desc()**](ccsds__415__frame_8h.md#function-dp_ccsds_415_frame_desc)'s refusals, NULL `data` with a non-NULL `out`, or `max_out` shorter than the period.



```C++
uint8_t      data[8 * 17] = { 0 }, period[1024];
size_t       at = 0;
const size_t n  = dp_ccsds_415_period (NULL, data, 17, period,
                                       sizeof period, &at, NULL);
// n == 275 + 128 + 16 + 40 + 17 * 8 + 16, at == 275 + 184
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_CCSDS\_415\_ACQ\_BITS 

```C++
#define DP_CCSDS_415_ACQ_BITS `128u`
```



Bits of the acquisition sequence (231.0-B-4 §7.2.2's preferred minimum, 16 octets). 


        

<hr>



### define DP\_CCSDS\_415\_DATA\_MAX 

```C++
#define DP_CCSDS_415_DATA_MAX `1017u`
```



The most data octets a frame carries with its FECF present (232.0-B-4 §4.1.3.1.2): a 1,024-octet frame. 


        

<hr>



### define DP\_CCSDS\_415\_DATA\_MIN 

```C++
#define DP_CCSDS_415_DATA_MIN `1u`
```



The fewest data octets a frame carries (232.0-B-4 §4.1.3.1.2). 


        

<hr>



### define DP\_CCSDS\_415\_FRAME\_CFG\_DEFAULTS 

```C++
#define DP_CCSDS_415_FRAME_CFG_DEFAULTS `{ 42u, 1u, 0u, DP_CCSDS_415_CODE_ONLY_SYM }`
```



§1.4's values: SCID 42, VCID 1, sequence 0, and a gap of the point's code-only symbols ([**DP\_CCSDS\_415\_CODE\_ONLY\_SYM**](ccsds__415_8h.md#define-dp_ccsds_415_code_only_sym)). 


        

<hr>



### define DP\_CCSDS\_415\_HEADER\_BITS 

```C++
#define DP_CCSDS_415_HEADER_BITS `40u`
```



Bits of the transfer frame's primary header (232.0-B-4 §4.1.2). 


        

<hr>



### define DP\_CCSDS\_415\_START\_BITS 

```C++
#define DP_CCSDS_415_START_BITS `DP_CCSDS_TC_START_BITS`
```



Bits of the start sequence. 


        

<hr>



### define DP\_CCSDS\_415\_START\_SEQ 

```C++
#define DP_CCSDS_415_START_SEQ `DP_CCSDS_TC_START_SEQ`
```



The start sequence, EB90, sent from its most significant bit. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ccsds/ccsds_415_frame.h`

