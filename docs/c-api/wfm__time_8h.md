

# File wfm\_time.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_time.h**](wfm__time_8h.md)

[Go to the source code of this file](wfm__time_8h_source.md)

_The one BLUE timecode &lt;-&gt; UNIX epoch conversion._ [More...](#detailed-description)

* `#include <stdint.h>`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_wfm\_j1950\_to\_unix\_ns**](#function-dp_wfm_j1950_to_unix_ns) (double t\_j1950, uint64\_t \* out\_ns) <br> |
|  double | [**dp\_wfm\_j1950\_to\_unix\_sec**](#function-dp_wfm_j1950_to_unix_sec) (double t\_j1950) <br> |
|  int | [**dp\_wfm\_timecode\_is\_set**](#function-dp_wfm_timecode_is_set) (double timecode) <br> |
|  double | [**dp\_wfm\_unix\_to\_j1950\_sec**](#function-dp_wfm_unix_to_j1950_sec) (double t\_unix) <br> |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_WFM\_J1950\_UNIX\_OFFSET\_SEC**](wfm__time_8h.md#define-dp_wfm_j1950_unix_offset_sec)  `631152000.0`<br> |
| define  | [**DP\_WFM\_TIMECODE\_UNSET**](wfm__time_8h.md#define-dp_wfm_timecode_unset)  `0.0`<br> |

## Detailed Description


A BLUE type-1000 header carries its capture time at byte 56 as a `double` of seconds since the **J1950** epoch (1950-01-01T00:00:00Z), which is 631152000 seconds before the UNIX epoch. Nothing in doppler converted it: `wfm_reader_core.c` reads the field through and hands back the raw double, so a caller wanting an absolute time had to know the offset itself — which is how a magic 631152000 ends up pasted into three call sites.


This is the feed into `dp_sample_clock_track()`. The sample clock already owns the time base and the `t0 + n/fs` arithmetic ([**timing/timing\_core.h**](timing__core_8h.md)); all that was missing was a way to get a capture's own epoch into it. Only the wfm family knows what J1950 is — telemetry consumes UNIX epochs and must never learn.


Header-only, like [**dp\_crc16.h**](dp__crc16_8h.md): wfm\_reader and wfm\_writer are separate components and neither should grow a link-line dependency for an offset. 


    
## Public Static Functions Documentation




### function dp\_wfm\_j1950\_to\_unix\_ns 

```C++
static inline int dp_wfm_j1950_to_unix_ns (
    double t_j1950,
    uint64_t * out_ns
) 
```



Convert a BLUE timecode to UNIX nanoseconds, the form `dp_sample_clock_track()` takes.


Fails rather than wrapping for the two cases a `uint64_t` cannot express: an unset timecode, and any instant before 1970. A 1950s capture is real BLUE data, so this returning nonzero is a normal answer, not an error to paper over — the caller has an epoch it simply cannot hand to the sample clock.




**Note:**

**Nanosecond precision is not available from BLUE.** The timecode is a `double` of seconds, so near the present its own resolution is about half a microsecond (`2^-52 * 2^31`). The nanosecond result is exact arithmetic on an input that is not itself nanosecond-accurate; treat the bottom three digits as padding.




**Parameters:**


* `t_j1950` Seconds since 1950-01-01T00:00:00Z. 
* `out_ns` Receives nanoseconds since the UNIX epoch; untouched on failure. 



**Returns:**

0 on success, -1 if the timecode is unset or predates 1970. 





        

<hr>



### function dp\_wfm\_j1950\_to\_unix\_sec 

```C++
static inline double dp_wfm_j1950_to_unix_sec (
    double t_j1950
) 
```



Convert a BLUE timecode to seconds since the UNIX epoch.


No range check: the result is simply shifted, and a pre-1970 capture is a legitimate negative. Guard with dp\_wfm\_timecode\_is\_set first if a zero would be meaningless to the caller.




**Parameters:**


* `t_j1950` Seconds since 1950-01-01T00:00:00Z. 



**Returns:**

Seconds since 1970-01-01T00:00:00Z. 





        

<hr>



### function dp\_wfm\_timecode\_is\_set 

```C++
static inline int dp_wfm_timecode_is_set (
    double timecode
) 
```



Nonzero if `timecode` carries a real capture time.




**Parameters:**


* `timecode` Raw BLUE header timecode, J1950 seconds. 




        

<hr>



### function dp\_wfm\_unix\_to\_j1950\_sec 

```C++
static inline double dp_wfm_unix_to_j1950_sec (
    double t_unix
) 
```



Convert seconds since the UNIX epoch to a BLUE timecode.




**Parameters:**


* `t_unix` Seconds since 1970-01-01T00:00:00Z. 



**Returns:**

Seconds since 1950-01-01T00:00:00Z. 





        

<hr>
## Macro Definition Documentation





### define DP\_WFM\_J1950\_UNIX\_OFFSET\_SEC 

```C++
#define DP_WFM_J1950_UNIX_OFFSET_SEC `631152000.0`
```



Seconds from the J1950 epoch to the UNIX epoch.


20 years, of which 1952/56/60/64/68 were leap: `20*365 + 5 = 7305` days, `7305 * 86400 = 631152000`. 


        

<hr>



### define DP\_WFM\_TIMECODE\_UNSET 

```C++
#define DP_WFM_TIMECODE_UNSET `0.0`
```



The value a BLUE header carries when nothing set a capture time.


**A zero timecode is "unset", not 1950-01-01.** doppler's own writer leaves the field zero unless it is given a `t0` (`wfm_writer_core.c` zeroes bytes 54-96), and so do many producers, so converting a zero straight through would date every such capture to 1950 — confidently, and wrongly. Same ambiguity `dp_wfm_fc_source_t` exists to resolve for centre frequency: ask whether it was set before trusting what it says. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_time.h`

