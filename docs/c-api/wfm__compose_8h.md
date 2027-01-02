

# File wfm\_compose.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_compose.h**](wfm__compose_8h.md)

[Go to the source code of this file](wfm__compose_8h_source.md)

_Multi-segment waveform composer (Phase B)._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/wfm_synth/wfm_synth_core.h"`
* `#include "doppler/wfm/wfm_frame.h"`
* `#include "doppler/wfm/wfm_data.h"`
* `#include "doppler/wfm/wfm_stream.h"`
* `#include "doppler/doppler_channel/doppler_channel_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_wfm\_draw\_t**](structdp__wfm__draw__t.md) <br>_One rendered source instance: its timing AND the values it was actually rendered with._  |
| struct | [**dp\_wfm\_scene\_ops**](structdp__wfm__scene__ops.md) <br>_The composer's own entry points, as a table its state starts with._  |
| struct | [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) <br>_One composer segment: one or more sources summed over the same span, then a trailing off-time gap._  |
| struct | [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) <br>_One additive source within a segment: a_ `synth` _config + its level._ |
| struct | [**dp\_wfm\_span\_t**](structdp__wfm__span__t.md) <br>_One rendered segment instance's exact timing: where it lands in the composed stream and how its_ `delay | on | off` _spans divide it._ |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_wfm\_bitmod\_t**](#enum-dp_wfm_bitmod_t)  <br>_How a_ `DP_WFM_SYNTH_BITS` _source maps its payload to symbols._ |
| typedef struct dp\_wfm\_compose\_state | [**dp\_wfm\_compose\_state\_t**](#typedef-dp_wfm_compose_state_t)  <br> |
| enum  | [**dp\_wfm\_doppler\_lifetime\_t**](#enum-dp_wfm_doppler_lifetime_t)  <br>_When a source's Doppler channel restarts._  |
| typedef void(\* | [**dp\_wfm\_feed\_fn**](#typedef-dp_wfm_feed_fn)  <br>_Where a channel renderer's INPUT comes from, when it is not a synth._  |
| typedef struct dp\_wfm\_render | [**dp\_wfm\_render\_t**](#typedef-dp_wfm_render_t)  <br>_One source's renderer: its synth, plus its Doppler channel._  |
| typedef struct [**dp\_wfm\_scene\_ops**](structdp__wfm__scene__ops.md) | [**dp\_wfm\_scene\_ops\_t**](#typedef-dp_wfm_scene_ops_t)  <br>_The composer's own entry points, as a table its state starts with._  |
| enum  | [**dp\_wfm\_seed\_advance\_t**](#enum-dp_wfm_seed_advance_t)  <br>_Per-repeat seed policy for a looped/continuous stream._  |
| enum  | [**dp\_wfm\_snr\_mode\_t**](#enum-dp_wfm_snr_mode_t)  <br>_What a source's_ `snr` _is measured against._ |
| enum  | [**wfm\_\_compose\_8h\_1a16af7b253440dadd46a80a4b9fddba4d**](#enum-wfm__compose_8h_1a16af7b253440dadd46a80a4b9fddba4d)  <br>_Per-field "draw uniformly each repeat" flags (_ `ranged` _bitmask)._ |




## Public Attributes

| Type | Name |
| ---: | :--- |
|  const char | [**dp\_wfm\_why\_count\_derived**](#variable-dp_wfm_why_count_derived)  <br>_The reason_ [_**dp\_wfm\_scene\_error()**_](wfm__compose_8h.md#function-dp_wfm_scene_error) _gives a count beside a segment whose sources set its length (_[_**dp\_wfm\_segment\_sets\_length()**_](wfm__compose_8h.md#function-dp_wfm_segment_sets_length) _)_ _exported so the wfmgen CLI can name its flag beside it._ |
|  const char | [**dp\_wfm\_why\_dsss\_cont\_no\_data\_code**](#variable-dp_wfm_why_dsss_cont_no_data_code)  <br>_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives a dsss source missing a code (doppler#1696): a burst whose frame has no data\_code to spread it, a burst with neither a preamble nor a frame, and a continuous stream with no data\_code. Exported so a test or a face can hold a refusal to its reason by identity._ |
|  const char | [**dp\_wfm\_why\_dsss\_cont\_rate**](#variable-dp_wfm_why_dsss_cont_rate)  <br>_The reason_ [_**dp\_wfm\_scene\_error()**_](wfm__compose_8h.md#function-dp_wfm_scene_error) _gives a continuous dsss source whose chip rate is below its symbol rate_ _exported so the wfmgen CLI can name the values beside it, by identity._ |
|  const char | [**dp\_wfm\_why\_dsss\_empty**](#variable-dp_wfm_why_dsss_empty)  <br>_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives a dsss source missing a code (doppler#1696): a burst whose frame has no data\_code to spread it, a burst with neither a preamble nor a frame, and a continuous stream with no data\_code. Exported so a test or a face can hold a refusal to its reason by identity._ |
|  const char | [**dp\_wfm\_why\_dsss\_frame\_no\_data\_code**](#variable-dp_wfm_why_dsss_frame_no_data_code)  <br>_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives a dsss source missing a code (doppler#1696): a burst whose frame has no data\_code to spread it, a burst with neither a preamble nor a frame, and a continuous stream with no data\_code. Exported so a test or a face can hold a refusal to its reason by identity._ |
|  const char | [**dp\_wfm\_why\_pn\_poly**](#variable-dp_wfm_why_pn_poly)  <br>_The reason_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives for a_`pn_poly` _wider than its register_ _exported so a face that knows the values (the wfmgen CLI) can name them beside it, by identity rather than by matching text._ |
|  const char | [**dp\_wfm\_why\_retired\_bits**](#variable-dp_wfm_why_retired_bits)  <br>_The reason_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives for_`retired_bits` _set: Python's retired_`bits=` _(and_`payload=` _,_`pattern=` _), named once. The CLI's and a scene's RETIRED tables say the same in their own spelling (doppler#1718)._ |
|  const char | [**dp\_wfm\_why\_retired\_crc**](#variable-dp_wfm_why_retired_crc)  <br>_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives for_`retired_sync` _and_`retired_crc` _set._ |
|  const char | [**dp\_wfm\_why\_retired\_sync**](#variable-dp_wfm_why_retired_sync)  <br>_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives for_`retired_sync` _and_`retired_crc` _set._ |
|  const char | [**dp\_wfm\_why\_snr\_and\_level**](#variable-dp_wfm_why_snr_and_level)  <br>_The reason_ [_**dp\_wfm\_scene\_error()**_](wfm__compose_8h.md#function-dp_wfm_scene_error) _gives a segment with a source that sets both_`snr` _and_`level` _beside a noise floor (_[_**dp\_wfm\_segment\_snr\_and\_level()**_](wfm__compose_8h.md#function-dp_wfm_segment_snr_and_level) _). Static, like every reason here: it names the rule, not the segment; the offending source's index is the predicate's return value (doppler#2834)._ |
















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_wfm\_render\_t**](wfm__compose_8h.md#typedef-dp_wfm_render_t) \* | [**dp\_wfm\_compose\_build\_render**](#function-dp_wfm_compose_build_render) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, size\_t on\_len, double freq, double snr, double f\_end, double doppler, double doppler\_rate, unsigned epoch, int seed\_advance, size\_t instance, [**dp\_doppler\_channel\_state\_t**](structdp__doppler__channel__state__t.md) \* borrow) <br>_Build a source's renderer —_ `dp_wfm_compose_build_synth` _plus the clock-Doppler channel the source declares, if it declares one._ |
|  [**dp\_wfm\_synth\_state\_t**](structdp__wfm__synth__state__t.md) \* | [**dp\_wfm\_compose\_build\_synth**](#function-dp_wfm_compose_build_synth) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, size\_t on\_len, double freq, double snr, double f\_end, unsigned epoch, int seed\_advance, size\_t instance) <br>_Construct + configure the synth for one resolved source._  |
|  [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* | [**dp\_wfm\_compose\_create**](#function-dp_wfm_compose_create) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs, int repeat, int continuous) <br>_Build a composer over a copy of_ `segs` _._ |
|  [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* | [**dp\_wfm\_compose\_create\_why**](#function-dp_wfm_compose_create_why) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs, int repeat, int continuous, const char \*\* why) <br>[_**dp\_wfm\_compose\_create()**_](wfm__compose_8h.md#function-dp_wfm_compose_create) _, able to say why the scene was refused._ |
|  void | [**dp\_wfm\_compose\_destroy**](#function-dp_wfm_compose_destroy) ([**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* state) <br>_Destroy a composer and its active synth._  |
|  size\_t | [**dp\_wfm\_compose\_draws**](#function-dp_wfm_compose_draws) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs, [**dp\_wfm\_draw\_t**](structdp__wfm__draw__t.md) \* out, size\_t cap) <br>_Replay the (epoch 0) instance timeline AND its drawn source values._  |
|  size\_t | [**dp\_wfm\_compose\_execute**](#function-dp_wfm_compose_execute) ([**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* state, float \_Complex \* out, size\_t max) <br>_Emit up to_ `max` _samples of the composed stream._ |
|  size\_t | [**dp\_wfm\_compose\_execute\_rate**](#function-dp_wfm_compose_execute_rate) ([**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* state, float \_Complex \* out, size\_t max, double \* fs) <br>_Emit up to_ `max` _samples, all at ONE sample rate, and say which._ |
|  [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* | [**dp\_wfm\_compose\_from\_file**](#function-dp_wfm_compose_from_file) (const char \* path) <br>_Build a composer from a JSON spec file._  |
|  [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* | [**dp\_wfm\_compose\_from\_file\_why**](#function-dp_wfm_compose_from_file_why) (const char \* path, const char \*\* why) <br>[_**dp\_wfm\_compose\_from\_file**_](wfm__compose_8h.md#function-dp_wfm_compose_from_file) _, able to say why a scene was refused._ |
|  [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* | [**dp\_wfm\_compose\_from\_json**](#function-dp_wfm_compose_from_json) (const char \* json) <br>_Build a composer from a JSON spec string (for_  _from-file)._ |
|  [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* | [**dp\_wfm\_compose\_from\_json\_at**](#function-dp_wfm_compose_from_json_at) (const char \* json, const char \* base, const char \*\* why) <br>[_**dp\_wfm\_compose\_from\_json\_why()**_](wfm__compose_8h.md#function-dp_wfm_compose_from_json_why) _, reading a scene that lives in_`base` _._ |
|  [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* | [**dp\_wfm\_compose\_from\_json\_data**](#function-dp_wfm_compose_from_json_data) (const char \* json, const char \* base, const char \* data\_file, const char \*\* why) <br>[_**dp\_wfm\_compose\_from\_json\_at()**_](wfm__compose_8h.md#function-dp_wfm_compose_from_json_at) _, replaying a record by its data._ |
|  [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* | [**dp\_wfm\_compose\_from\_json\_why**](#function-dp_wfm_compose_from_json_why) (const char \* json, const char \*\* why) <br>_The same, but able to say why a FRAME was refused._  |
|  [**dp\_doppler\_channel\_state\_t**](structdp__doppler__channel__state__t.md) \* | [**dp\_wfm\_compose\_persist\_channel**](#function-dp_wfm_compose_persist_channel) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, double doppler, double doppler\_rate, [**dp\_doppler\_channel\_state\_t**](structdp__doppler__channel__state__t.md) \*\* slot) <br>_The PERSIST channel for one (segment, source) slot, created on first use, or NULL when the source does not persist._  |
|  int | [**dp\_wfm\_compose\_seed\_advance**](#function-dp_wfm_compose_seed_advance) (const [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* state) <br>_The composer's current seed-advance mode (a_ `dp_wfm_seed_advance_t` _)._ |
|  const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* | [**dp\_wfm\_compose\_segments**](#function-dp_wfm_compose_segments) (const [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* state, size\_t \* n\_out, int \* repeat, int \* continuous) <br>_Borrow the composer's stored segment list (for_  _record / SigMF)._ |
|  void | [**dp\_wfm\_compose\_set\_data\_pacing**](#function-dp_wfm_compose_set_data_pacing) ([**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* state, [**dp\_wfm\_data\_pacing\_t**](wfm__data_8h.md#enum-dp_wfm_data_pacing_t) pacing) <br>_Pace a composer's data sources: DP\_WFM\_DATA\_PACED under_ `--realtime` _._ |
|  void | [**dp\_wfm\_compose\_set\_seed\_advance**](#function-dp_wfm_compose_set_seed_advance) ([**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* state, int mode) <br>_Choose how the seed advances on each repeat of a looped/continuous stream (a_ `dp_wfm_seed_advance_t` _):_ |
|  size\_t | [**dp\_wfm\_compose\_spans**](#function-dp_wfm_compose_spans) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs, [**dp\_wfm\_span\_t**](structdp__wfm__span__t.md) \* out, size\_t cap) <br>_Replay the (epoch 0) instance timeline of a resolved segment list._  |
|  char \* | [**dp\_wfm\_draws\_json**](#function-dp_wfm_draws_json) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs) <br>_The same rows_ [_**dp\_wfm\_compose\_draws()**_](wfm__compose_8h.md#function-dp_wfm_compose_draws) _reports, as a JSON array._ |
|  [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* | [**dp\_wfm\_frame\_copy**](#function-dp_wfm_frame_copy) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d) <br>_Deep-copy a description: the struct and each literal field's bits._  |
|  void | [**dp\_wfm\_frame\_free**](#function-dp_wfm_frame_free) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d) <br>_Free a description returned by_ [_**dp\_wfm\_frame\_from\_json()**_](wfm__compose_8h.md#function-dp_wfm_frame_from_json) _, bits and all. NULL is a no-op._ |
|  [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* | [**dp\_wfm\_frame\_from\_json**](#function-dp_wfm_frame_from_json) (const char \* json, const char \*\* why) <br>_Read a frame description from its JSON form._  |
|  [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* | [**dp\_wfm\_frame\_refuse\_text**](#function-dp_wfm_frame_refuse_text) (const char \* text, const char \*\* why) <br>_Refuse text for a source's_ `frame=` _: it takes a description._ |
|  char \* | [**dp\_wfm\_frame\_to\_json**](#function-dp_wfm_frame_to_json) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d) <br>_Write a description as its JSON frame object, the text_ [_**dp\_wfm\_frame\_from\_json()**_](wfm__compose_8h.md#function-dp_wfm_frame_from_json) _reads back._ |
|  const char \* | [**dp\_wfm\_framing\_flags\_error**](#function-dp_wfm_framing_flags_error) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_Why_ `--sync` _/_`--crc` _/_`--acq-code` _cannot frame this source, or NULL._ |
|  const char \* | [**dp\_wfm\_ofdm\_fs\_error**](#function-dp_wfm_ofdm_fs_error) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_The rules of an_ `ofdm` _source that need the segment's sample rate:_`fs` _is an integer multiple of_`bandwidth` _(the oversampling_`M` _, done by a larger transform),_`M` _is at most 128,_`window` _is within 80_`M` _samples, and a frame with its_`gap` _is at most 2^24 samples. Asked by_[_**dp\_wfm\_scene\_error()**_](wfm__compose_8h.md#function-dp_wfm_scene_error) _, so every face says the same sentence._ |
|  void | [**dp\_wfm\_render\_destroy**](#function-dp_wfm_render_destroy) ([**dp\_wfm\_render\_t**](wfm__compose_8h.md#typedef-dp_wfm_render_t) \* r) <br>_Free a renderer and everything it owns. NULL-safe._  |
|  [**dp\_wfm\_render\_t**](wfm__compose_8h.md#typedef-dp_wfm_render_t) \* | [**dp\_wfm\_render\_from\_feed**](#function-dp_wfm_render_from_feed) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, double doppler, double doppler\_rate, [**dp\_doppler\_channel\_state\_t**](structdp__doppler__channel__state__t.md) \* borrow, size\_t delay, size\_t on, [**dp\_wfm\_feed\_fn**](wfm__compose_8h.md#typedef-dp_wfm_feed_fn) feed, void \* feed\_ctx) <br>_A renderer whose input is a caller-supplied feed, not a live synth._  |
|  void | [**dp\_wfm\_render\_noise\_steps**](#function-dp_wfm_render_noise_steps) ([**dp\_wfm\_render\_t**](wfm__compose_8h.md#typedef-dp_wfm_render_t) \* r, float \_Complex \* dst, size\_t n) <br>_Pull_ `n` _samples of the source's NOISE FLOOR only, through the same channel._ |
|  void | [**dp\_wfm\_render\_set\_input\_timeline**](#function-dp_wfm_render_set_input_timeline) ([**dp\_wfm\_render\_t**](wfm__compose_8h.md#typedef-dp_wfm_render_t) \* r, size\_t delay, size\_t on) <br>_Tell a Doppler renderer where its INPUT's phases fall._  |
|  void | [**dp\_wfm\_render\_steps**](#function-dp_wfm_render_steps) ([**dp\_wfm\_render\_t**](wfm__compose_8h.md#typedef-dp_wfm_render_t) \* r, float \_Complex \* dst, size\_t n) <br>_Pull exactly_ `n` _samples from_`r` _, through its channel if any._ |
|  int | [**dp\_wfm\_resolve\_noise**](#function-dp_wfm_resolve_noise) ([**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n) <br>_Resolve a segment list's noise model in place (Phase 4b)._  |
|  const char \* | [**dp\_wfm\_scene\_error**](#function-dp_wfm_scene_error) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs, int repeat, int continuous) <br>_Why a scene cannot be composed, or NULL: the one validator._  |
|  double | [**dp\_wfm\_segment\_fs**](#function-dp_wfm_segment_fs) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* seg, double fs) <br>_The rate a segment renders at: the_ `get_fn` _behind a Segment's_`fs` _, so a segment whose ofdm sources set its rate reads it._ |
|  int | [**dp\_wfm\_segment\_sets\_length**](#function-dp_wfm_segment_sets_length) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* seg) <br>_Whether a segment's sources SET its on-time, so its_ `num_samples` _is derived and a count given beside them refused._ |
|  int | [**dp\_wfm\_segment\_snr\_and\_level**](#function-dp_wfm_segment_snr_and_level) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* g) <br>_The source in a segment that sets both_ `snr` _and a_`level` _where only one is allowed, or -1 when there is none._ |
|  double | [**dp\_wfm\_snr\_over\_fs**](#function-dp_wfm_snr_over_fs) (int snr\_mode, int type, int sps, size\_t sf, double sym\_span, double snr) <br>_SNR (dB) referred to fs, from a source's snr/snr\_mode/sps/type._  |
|  size\_t | [**dp\_wfm\_source\_acq\_code\_bits**](#function-dp_wfm_source_acq_code_bits) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, uint8\_t \* out, size\_t max) <br>_The bits a source's sequence field reads as: a literal's own, or the run its generator renders._  |
|  int | [**dp\_wfm\_source\_attach\_dsss**](#function-dp_wfm_source_attach_dsss) ([**dp\_wfm\_synth\_state\_t**](structdp__wfm__synth__state__t.md) \* syn, const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_Attach a dsss source's data to a freshly-created synth._  |
|  int | [**dp\_wfm\_source\_attach\_frame**](#function-dp_wfm_source_attach_frame) ([**dp\_wfm\_synth\_state\_t**](structdp__wfm__synth__state__t.md) \* syn, const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_Attach an unspread source's bit pattern, framed or not._  |
|  int | [**dp\_wfm\_source\_attach\_ofdm**](#function-dp_wfm_source_attach_ofdm) ([**dp\_wfm\_synth\_state\_t**](structdp__wfm__synth__state__t.md) \* syn, const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, uint32\_t seed) <br>_Install an_ `ofdm` _source's frame renderer and its data pull on a synth created with type DP\_WFM\_SYNTH\_FRAMES: the PPDU of each frame of the data source, built through_`wlan` _from the source's constellation and code rate (or_`wlan` _),_`window` _,_`mac` _,_`gap` _and the oversampling_`fs / bandwidth` _. A no-op for any other type._ |
|  double | [**dp\_wfm\_source\_bandwidth**](#function-dp_wfm_source_bandwidth) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_The channel bandwidth of an ofdm source, Hz: its_ `bandwidth` _, or the preset's 20e6 when that is 0 (a C source that skipped the defaults)._ |
|  size\_t | [**dp\_wfm\_source\_bits\_refuse\_text**](#function-dp_wfm_source_bits_refuse_text) (const char \* text, uint8\_t \* out, size\_t max\_out, const char \*\* why) <br>_Refuse text for a source's bit field: an object takes bits._  |
|  int | [**dp\_wfm\_source\_code\_rate**](#function-dp_wfm_source_code_rate) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_The code-rate index an ofdm source renders with, never_ `auto` _: the_`get_fn` _behind a Synth's_`code_rate` _, as_[_**dp\_wfm\_source\_constellation()**_](wfm__compose_8h.md#function-dp_wfm_source_constellation) _is for its constellation._ |
|  int | [**dp\_wfm\_source\_common\_frame**](#function-dp_wfm_source_common_frame) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* sync, int crc, [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d) <br>_The common frame as a description:_ `[preamble x reps | sync | data | crc]` _, built by the ONE function that builds it._ |
|  int | [**dp\_wfm\_source\_constellation**](#function-dp_wfm_source_constellation) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_The constellation index an ofdm source renders with, at_ `fs:` _the_`get_fn` _behind a Synth's_`constellation` _, so it reads the resolved value (the pair_`wlan` _names, or the default's), never_`auto` _._ |
|  int | [**dp\_wfm\_source\_control\_symbols**](#function-dp_wfm_source_control_symbols) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_An ofdm source's control region as it renders: the_ `get_fn` _behind a Synth's_`control_symbols` _._ |
|  size\_t | [**dp\_wfm\_source\_crc\_refuse\_text**](#function-dp_wfm_source_crc_refuse_text) (const char \* text, uint8\_t \* out, size\_t max\_out, const char \*\* why) <br>_Refuse text for the retired_ `crc=` _: a CRC is a stage of the frame description._ |
|  double | [**dp\_wfm\_source\_create\_snr**](#function-dp_wfm_source_create_snr) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, double snr, int \* snr\_mode) <br>_Resolve a source's (snr, snr\_mode) into the pair to hand to_ `dp_wfm_synth_create()` _._ |
|  size\_t | [**dp\_wfm\_source\_data\_bits**](#function-dp_wfm_source_data_bits) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, uint8\_t \* out, size\_t max) <br>_As_ [_**dp\_wfm\_source\_acq\_code\_bits()**_](wfm__compose_8h.md#function-dp_wfm_source_acq_code_bits) _, for_`data` _._ |
|  size\_t | [**dp\_wfm\_source\_data\_code\_bits**](#function-dp_wfm_source_data_code_bits) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, uint8\_t \* out, size\_t max) <br>_As_ [_**dp\_wfm\_source\_acq\_code\_bits()**_](wfm__compose_8h.md#function-dp_wfm_source_acq_code_bits) _, for_`data_code` _._ |
|  uint64\_t | [**dp\_wfm\_source\_data\_frames**](#function-dp_wfm_source_data_frames) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_Frames a FINITE data source makes,_ `ceil(bits / LEN)` _; 0 for a stream or none. On continuous dsss with no carried description, its bits._ |
|  int | [**dp\_wfm\_source\_data\_is\_stream**](#function-dp_wfm_source_data_is_stream) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_Whether a source's data is a stream:_ `data_from_file` _is_`-` _._ |
|  uint64\_t | [**dp\_wfm\_source\_data\_samples**](#function-dp_wfm_source_data_samples) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, uint64\_t frames) <br>_Samples the first_ `frames` _frames of a source's data occupy; 0 with no data._ |
|  double | [**dp\_wfm\_source\_dsss\_cps**](#function-dp_wfm_source_dsss_cps) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_Chips per data symbol of a CONTINUOUS dsss source at_ `fs` _._ |
|  size\_t | [**dp\_wfm\_source\_dsss\_nchips**](#function-dp_wfm_source_dsss_nchips) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_Chips one DSSS BURST from this source occupies, description and all._  |
|  const char \* | [**dp\_wfm\_source\_error**](#function-dp_wfm_source_error) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_NULL when this source can be built; else why not, as a sentence._  |
|  size\_t | [**dp\_wfm\_source\_fill\_bits**](#function-dp_wfm_source_fill_bits) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, uint8\_t \* out, size\_t max) <br>_As_ [_**dp\_wfm\_source\_acq\_code\_bits()**_](wfm__compose_8h.md#function-dp_wfm_source_acq_code_bits) _, for_`fill` _._ |
|  const char \* | [**dp\_wfm\_source\_frame\_error**](#function-dp_wfm_source_frame_error) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_NULL when this source's frame fields can be honoured; else why not._  |
|  double | [**dp\_wfm\_source\_fs**](#function-dp_wfm_source_fs) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_The rate an ofdm source renders at: its bandwidth when_ `fs` _is the default 1.0, else_`fs` _. The_`fs_get_fn` _behind a Synth's_`fs` _, and the per-source rule_[_**dp\_wfm\_source\_ofdm\_defaults()**_](wfm__compose_8h.md#function-dp_wfm_source_ofdm_defaults) _and_[_**dp\_wfm\_segment\_fs()**_](wfm__compose_8h.md#function-dp_wfm_segment_fs) _apply._ |
|  int | [**dp\_wfm\_source\_has\_frame**](#function-dp_wfm_source_has_frame) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_Non-zero when this source describes a FRAME._  |
|  int | [**dp\_wfm\_source\_mac**](#function-dp_wfm_source_mac) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_The MAC mode an ofdm source renders with:_ `auto` _reads_`fcs` _(dp\_wlan\_mac\_resolve()). The_`get_fn` _behind a Synth's_`mac` _._ |
|  size\_t | [**dp\_wfm\_source\_mac\_header\_bits**](#function-dp_wfm_source_mac_header_bits) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, uint8\_t \* out, size\_t max) <br>_As_ [_**dp\_wfm\_source\_acq\_code\_bits()**_](wfm__compose_8h.md#function-dp_wfm_source_acq_code_bits) _, for_`mac_header` _._ |
|  const char \* | [**dp\_wfm\_source\_ofdm\_defaults**](#function-dp_wfm_source_ofdm_defaults) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* out, double \* fs\_out) <br>_An ofdm source with its zero-config defaults filled in, and the rate it renders at: the one place those defaults are decided._  |
|  unsigned | [**dp\_wfm\_source\_oversample**](#function-dp_wfm_source_oversample) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs, const char \*\* why) <br>_The oversampling_ `M = fs / bandwidth` _of an ofdm source, 1 to_`DP_WLAN_OVERSAMPLE_MAX` _, or 0 with the reason it has none._ |
|  const char \* | [**dp\_wfm\_source\_rate\_why**](#function-dp_wfm_source_rate_why) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_Why a source's rate fields would be refused when it builds, by the build's own resolver, or NULL: the one check every setter of a source's rate and type writes through._  |
|  const char \* | [**dp\_wfm\_source\_set\_bandwidth**](#function-dp_wfm_source_set_bandwidth) ([**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double bandwidth) <br>_Set a source's_ `bandwidth` _: the_`set_fn` _behind a Synth's and a Segment's_`bandwidth` _._ |
|  const char \* | [**dp\_wfm\_source\_set\_code\_rate**](#function-dp_wfm_source_set_code_rate) ([**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, int code\_rate) <br>_Set an ofdm source's code\_rate so its rate pair stays whole: the_ `set_fn` _behind a Synth's and a Segment's_`code_rate` _, the mirror of_[_**dp\_wfm\_source\_set\_constellation()**_](wfm__compose_8h.md#function-dp_wfm_source_set_constellation) _, whose table is the rule._ |
|  const char \* | [**dp\_wfm\_source\_set\_constellation**](#function-dp_wfm_source_set_constellation) ([**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, int constellation) <br>_Set an ofdm source's constellation so its rate pair stays whole: the_ `set_fn` _behind a Synth's and a Segment's_`constellation` _._ |
|  const char \* | [**dp\_wfm\_source\_set\_standard**](#function-dp_wfm_source_set_standard) ([**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, int standard) <br>_Set a source's_ `standard` _: the_`set_fn` _behind a Synth's_`standard` _._ |
|  const char \* | [**dp\_wfm\_source\_set\_type**](#function-dp_wfm_source_set_type) ([**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, int type) <br>_Set a source's_ `type` _: the_`set_fn` _behind a Synth's and a Segment's_`type` _._ |
|  const char \* | [**dp\_wfm\_source\_set\_wlan**](#function-dp_wfm_source_set_wlan) ([**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, int wlan) <br>_Set an ofdm source's_ `wlan` _, the rate's second spelling: the_`set_fn` _behind a Synth's and a Segment's_`wlan` _._ |
|  size\_t | [**dp\_wfm\_source\_sync\_refuse\_text**](#function-dp_wfm_source_sync_refuse_text) (const char \* text, uint8\_t \* out, size\_t max\_out, const char \*\* why) <br>_Refuse text for the retired_ `sync=` _: a sync word is a field of the frame description._ |
|  int | [**dp\_wfm\_source\_synth\_type**](#function-dp_wfm_source_synth_type) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src) <br>_The synth type to create this source with._  |
|  const char \* | [**dp\_wfm\_source\_to\_synth\_error**](#function-dp_wfm_source_to_synth_error) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_Why_ [_**dp\_wfm\_source\_to\_synth()**_](wfm__compose__bridge_8h.md#function-dp_wfm_source_to_synth) _refused this source, or NULL._ |
|  size\_t | [**dp\_wfm\_source\_window**](#function-dp_wfm_source_window) (const [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) \* src, double fs) <br>_The window an ofdm source renders with, in samples at the output rate: the count it holds, or the standard's for an unset one._  |
|  double | [**dp\_wfm\_spec\_headroom**](#function-dp_wfm_spec_headroom) (const char \* json) <br>_The top-level_ `headroom` _(dB) from a spec JSON, or 0 if absent._ |
|  char \* | [**dp\_wfm\_spec\_template\_json**](#function-dp_wfm_spec_template_json) (void) <br>_A ready-to-edit example spec in the canonical_  _from-file schema._ |
|  char \* | [**dp\_wfm\_spec\_to\_json**](#function-dp_wfm_spec_to_json) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs, int repeat, int continuous, int seed\_advance, double headroom) <br>_Serialise a spec to a JSON string (for_  _record)._ |
|  int | [**dp\_wfm\_synth\_attach\_data**](#function-dp_wfm_synth_attach_data) ([**dp\_wfm\_synth\_state\_t**](structdp__wfm__synth__state__t.md) \* syn, const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) \* ops, [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* src, [**dp\_wfm\_data\_pacing\_t**](wfm__data_8h.md#enum-dp_wfm_data_pacing_t) pacing, int modulation) <br>_Drive a type=bits synth from a frame whose payload is a data source._  |
|  const [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* | [**dp\_wfm\_synth\_data\_source**](#function-dp_wfm_synth_data_source) (const [**dp\_wfm\_synth\_state\_t**](structdp__wfm__synth__state__t.md) \* syn) <br>_The data source a synth pulls from (dp\_wfm\_synth\_attach\_data), or NULL: its stats are the run's truth for scoring._  |
|  void | [**dp\_wfm\_synth\_set\_data\_pacing**](#function-dp_wfm_synth_set_data_pacing) ([**dp\_wfm\_synth\_state\_t**](structdp__wfm__synth__state__t.md) \* syn, [**dp\_wfm\_data\_pacing\_t**](wfm__data_8h.md#enum-dp_wfm_data_pacing_t) pacing) <br>_Pace a synth's data source: DP\_WFM\_DATA\_PACED for_ `--realtime` _._ |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_wfm\_scene\_fs**](#function-dp_wfm_scene_fs) (const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs) <br>_The ONE answer to "what is this stream's sample rate": the_ `fs` _every segment shares, or 0.0 when they differ._ |
|  const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* | [**dp\_wfm\_scene\_segments**](#function-dp_wfm_scene_segments) (const [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* scene, size\_t \* n\_out) <br>[_**dp\_wfm\_compose\_segments()**_](wfm__compose_8h.md#function-dp_wfm_compose_segments) _for a caller that does not link the composer: dispatched through the state's own dp\_wfm\_scene\_ops\_t._ |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_WFM\_NUM\_SAMPLES\_PLAIN**](wfm__compose_8h.md#define-dp_wfm_num_samples_plain)  `((size\_t)1024)`<br>_A plain segment's on-time when its_ `num_samples` _is 0 and no source sets one: what_`--count` _, a scene and_`Segment` _default to._ |
| define  | [**DP\_WFM\_SEGMENT\_FS\_DEFAULT**](wfm__compose_8h.md#define-dp_wfm_segment_fs_default)  `1.0`<br>_A segment's sample rate when none is given, Hz: 1.0, every frequency normalised. The manifest default of_ `dp_wfm_segment_t.fs` _(_`DP_WFM_SEGMENT_DEFAULTS` _), named so the ofdm rule reads a name: for an ofdm source it reads as unset and becomes the bandwidth (_[_**dp\_wfm\_source\_ofdm\_defaults()**_](wfm__compose_8h.md#function-dp_wfm_source_ofdm_defaults) _). A test holds the two equal._ |
| define  | [**DP\_WFM\_WINDOW\_UNSET**](wfm__compose_8h.md#define-dp_wfm_window_unset)  `SIZE\_MAX`<br>_The_ `window` _of an ofdm source that nobody set: the 100 ns default,_`2 * fs / bandwidth` _samples._ |

## Detailed Description


Sequences a list of segments — each one a `synth` configuration plus an on-time and a trailing off-time gap — into a single IQ stream, optionally repeating the whole sequence or running forever. The composer owns one `synth` at a time (the active segment) and reuses the Phase-A engine verbatim, so every waveform type / SNR mode / MLS behaviour is identical to the single-waveform path; a one-segment spec is byte-identical to calling `synth` directly.


Lifecycle: dp\_wfm\_compose\_create -&gt; dp\_wfm\_compose\_execute\* -&gt; dp\_wfm\_compose\_destroy



```C++
dp_wfm_source_t tone = {.type = 0, .freq = 1e5, .snr = 100.0};
dp_wfm_source_t qpsk = {.type = 4, .sps = 8, .snr = 9.0};
dp_wfm_segment_t segs[2] = {
    {.sources = &tone, .n_sources = 1, .fs = 1e6,
     .num_samples = 1000, .off_samples = 500},          // tone, then a gap
    {.sources = &qpsk, .n_sources = 1, .fs = 1e6,
     .num_samples = 4096, .off_samples = 0},            // qpsk
};
dp_wfm_compose_state_t *c = dp_wfm_compose_create(segs, 2, 0, 0);
float _Complex buf[4096];
size_t n;
while ((n = dp_wfm_compose_execute(c, buf, 4096)) > 0) { ... }
dp_wfm_compose_destroy(c);
```
 


    
## Public Types Documentation




### enum dp\_wfm\_bitmod\_t 

_How a_ `DP_WFM_SYNTH_BITS` _source maps its payload to symbols._
```C++
enum dp_wfm_bitmod_t {
    DP_WFM_BITMOD_NONE = 0,
    DP_WFM_BITMOD_BPSK = 1,
    DP_WFM_BITMOD_QPSK = 2
};
```



Order IS the wire value; `DP_BITMOD_NAMES[]` and the `[[enum]] bitmod` manifest are held to this by `make lint-wfm-enum-tables`. 


        

<hr>



### typedef dp\_wfm\_compose\_state\_t 

```C++
typedef struct dp_wfm_compose_state dp_wfm_compose_state_t;
```



Opaque composer state. 


        

<hr>



### enum dp\_wfm\_doppler\_lifetime\_t 

_When a source's Doppler channel restarts._ 
```C++
enum dp_wfm_doppler_lifetime_t {
    DP_WFM_DOPPLER_PER_INSTANCE = 0,
    DP_WFM_DOPPLER_PERSIST = 1
};
```



Neither is a superset of the other, so it is declared rather than defaulted into an argument:



* `PER_INSTANCE` (default) restarts the geometry for every burst instance, which is the repeated-trial shape — every burst sees the same pass, and it composes with the per-instance re-draw of a ranged `doppler`.
* `PERSIST` carries one emitter's motion across every REPEAT INSTANCE of its segment, and across the gaps between them, so burst _k_ sees where the pass has got to. It is the only lifetime under which `doppler_rate` means anything over a multi-burst scene.




The channel is keyed by (segment, source), because that is the only source identity the composer has — a position. So a PERSIST source persists over its own segment's instances; two DIFFERENT segments each get their own pass, even where a reader might call them the same emitter. Sharing one across segments needs a declared source id, which nothing in the scene format carries yet; gh-942 says as much ("no per-source identity that
survives it ... the repeats/epoch machinery is where one would hang"). 


        

<hr>



### typedef dp\_wfm\_feed\_fn 

_Where a channel renderer's INPUT comes from, when it is not a synth._ 
```C++
typedef void(* dp_wfm_feed_fn) (void *ctx, float _Complex *dst, size_t n, int signal);
```



Called with the next `n` input samples wanted, `signal` non-zero for ON samples and zero for noise-only ones (the delay and the gap), in INPUT order: the ON calls together cover the burst exactly once, front to back.




**Parameters:**


* `ctx` The pointer given to [**dp\_wfm\_render\_from\_feed()**](wfm__compose_8h.md#function-dp_wfm_render_from_feed). 
* `dst` Write `n` samples here. 
* `n` Samples wanted. 
* `signal` Non-zero: ON samples. Zero: noise-only. 




        

<hr>



### typedef dp\_wfm\_render\_t 

_One source's renderer: its synth, plus its Doppler channel._ 
```C++
typedef struct dp_wfm_render dp_wfm_render_t;
```




<hr>



### typedef dp\_wfm\_scene\_ops\_t 

_The composer's own entry points, as a table its state starts with._ 
```C++
typedef struct dp_wfm_scene_ops dp_wfm_scene_ops_t;
```



Every composer state's first member points at one of these, set at create. A component that holds a composer but does not link the composer engine (the SigMF writer, doppler#2564) reads the segments through it: dp\_wfm\_scene\_segments() calls the composer's OWN [**dp\_wfm\_compose\_segments()**](wfm__compose_8h.md#function-dp_wfm_compose_segments), so the code that runs is the code that built the scene, even when the two live in different extension modules. 


        

<hr>



### enum dp\_wfm\_seed\_advance\_t 

_Per-repeat seed policy for a looped/continuous stream._ 
```C++
enum dp_wfm_seed_advance_t {
    DP_WFM_SEED_ADVANCE_NONE = 0,
    DP_WFM_SEED_ADVANCE_NOISE = 1,
    DP_WFM_SEED_ADVANCE_ALL = 2
};
```



A source's single `seed` feeds two RNGs: the PN LFSR (spreading code _and_ data bits — one register) and the AWGN generator. The clean cut is therefore signal (code+data) vs. noise, exposed as an ordered, cumulative level. 


        

<hr>



### enum dp\_wfm\_snr\_mode\_t 

_What a source's_ `snr` _is measured against._
```C++
enum dp_wfm_snr_mode_t {
    DP_WFM_SNR_AUTO = 0,
    DP_WFM_SNR_FS = 1,
    DP_WFM_SNR_EBNO = 2,
    DP_WFM_SNR_ESNO = 3
};
```



The scale a number in dB is quoted on is not a detail a caller can infer, and it changes the noise by 10log10(sps) between `fs` and `esno`. Naming the modes is what lets a downstream write the mode it means instead of a literal whose meaning lives in a comment. Order IS the wire value — the `[[enum]] snr_mode` manifest and `DP_MODE_NAMES[]` in [**wfm\_names.h**](wfm__names_8h.md) are held to this by `make lint-wfm-enum-tables`. 


        

<hr>



### enum wfm\_\_compose\_8h\_1a16af7b253440dadd46a80a4b9fddba4d 

_Per-field "draw uniformly each repeat" flags (_ `ranged` _bitmask)._
```C++
enum wfm__compose_8h_1a16af7b253440dadd46a80a4b9fddba4d {
    DP_WFM_RANGE_FREQ = 1u << 0,
    DP_WFM_RANGE_SNR = 1u << 1,
    DP_WFM_RANGE_LEVEL = 1u << 2,
    DP_WFM_RANGE_FEND = 1u << 3,
    DP_WFM_RANGE_NUM_SAMPLES = 1u << 4,
    DP_WFM_RANGE_OFF_SAMPLES = 1u << 5,
    DP_WFM_RANGE_DELAY_SAMPLES = 1u << 6,
    DP_WFM_RANGE_DOPPLER = 1u << 7,
    DP_WFM_RANGE_DOPPLER_RATE = 1u << 8
};
```



A scalar field is a constant; a _ranged_ field carries a `[lo, hi]` span (the scalar holds `lo`, a companion `*_hi` holds `hi`) and is redrawn uniformly in `[lo, hi]` at the start of every repeat (composer epoch) — so a looped / continuous stream can vary Doppler (`freq`), arrival jitter (`off_samples`), etc. burst-to-burst while staying _reproducible_: the draw is a deterministic hash of the source seed, the epoch, the segment/source index, and the field, so `--record` stores the span (not a drawn value) and `--from-file` replays the same sequence byte-for-byte. Bits 0–3 and 7–8 live on `dp_wfm_source_t.ranged`; bits 4–6 on `dp_wfm_segment_t.ranged`. 


        

<hr>
## Public Attributes Documentation




### variable dp\_wfm\_why\_count\_derived 

_The reason_ [_**dp\_wfm\_scene\_error()**_](wfm__compose_8h.md#function-dp_wfm_scene_error) _gives a count beside a segment whose sources set its length (_[_**dp\_wfm\_segment\_sets\_length()**_](wfm__compose_8h.md#function-dp_wfm_segment_sets_length) _)_ _exported so the wfmgen CLI can name its flag beside it._
```C++
const char dp_wfm_why_count_derived[];
```




<hr>



### variable dp\_wfm\_why\_dsss\_cont\_no\_data\_code 

_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives a dsss source missing a code (doppler#1696): a burst whose frame has no data\_code to spread it, a burst with neither a preamble nor a frame, and a continuous stream with no data\_code. Exported so a test or a face can hold a refusal to its reason by identity._
```C++
const char dp_wfm_why_dsss_cont_no_data_code[];
```




<hr>



### variable dp\_wfm\_why\_dsss\_cont\_rate 

_The reason_ [_**dp\_wfm\_scene\_error()**_](wfm__compose_8h.md#function-dp_wfm_scene_error) _gives a continuous dsss source whose chip rate is below its symbol rate_ _exported so the wfmgen CLI can name the values beside it, by identity._
```C++
const char dp_wfm_why_dsss_cont_rate[];
```




<hr>



### variable dp\_wfm\_why\_dsss\_empty 

_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives a dsss source missing a code (doppler#1696): a burst whose frame has no data\_code to spread it, a burst with neither a preamble nor a frame, and a continuous stream with no data\_code. Exported so a test or a face can hold a refusal to its reason by identity._
```C++
const char dp_wfm_why_dsss_empty[];
```




<hr>



### variable dp\_wfm\_why\_dsss\_frame\_no\_data\_code 

_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives a dsss source missing a code (doppler#1696): a burst whose frame has no data\_code to spread it, a burst with neither a preamble nor a frame, and a continuous stream with no data\_code. Exported so a test or a face can hold a refusal to its reason by identity._
```C++
const char dp_wfm_why_dsss_frame_no_data_code[];
```




<hr>



### variable dp\_wfm\_why\_pn\_poly 

_The reason_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives for a_`pn_poly` _wider than its register_ _exported so a face that knows the values (the wfmgen CLI) can name them beside it, by identity rather than by matching text._
```C++
const char dp_wfm_why_pn_poly[];
```




<hr>



### variable dp\_wfm\_why\_retired\_bits 

_The reason_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives for_`retired_bits` _set: Python's retired_`bits=` _(and_`payload=` _,_`pattern=` _), named once. The CLI's and a scene's RETIRED tables say the same in their own spelling (doppler#1718)._
```C++
const char dp_wfm_why_retired_bits[];
```




<hr>



### variable dp\_wfm\_why\_retired\_crc 

_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives for_`retired_sync` _and_`retired_crc` _set._
```C++
const char dp_wfm_why_retired_crc[];
```



One sentence each, naming `frame=`; the CLI and a scene say the same in their own spelling. Exposed so a test can pin the wording once.   


        

<hr>



### variable dp\_wfm\_why\_retired\_sync 

_The reasons_ [_**dp\_wfm\_source\_error()**_](wfm__compose_8h.md#function-dp_wfm_source_error) _gives for_`retired_sync` _and_`retired_crc` _set._
```C++
const char dp_wfm_why_retired_sync[];
```



One sentence each, naming `frame=`; the CLI and a scene say the same in their own spelling. Exposed so a test can pin the wording once. 


        

<hr>



### variable dp\_wfm\_why\_snr\_and\_level 

_The reason_ [_**dp\_wfm\_scene\_error()**_](wfm__compose_8h.md#function-dp_wfm_scene_error) _gives a segment with a source that sets both_`snr` _and_`level` _beside a noise floor (_[_**dp\_wfm\_segment\_snr\_and\_level()**_](wfm__compose_8h.md#function-dp_wfm_segment_snr_and_level) _). Static, like every reason here: it names the rule, not the segment; the offending source's index is the predicate's return value (doppler#2834)._
```C++
const char dp_wfm_why_snr_and_level[];
```




<hr>
## Public Functions Documentation




### function dp\_wfm\_compose\_build\_render 

_Build a source's renderer —_ `dp_wfm_compose_build_synth` _plus the clock-Doppler channel the source declares, if it declares one._
```C++
dp_wfm_render_t * dp_wfm_compose_build_render (
    const dp_wfm_source_t * src,
    double fs,
    size_t on_len,
    double freq,
    double snr,
    double f_end,
    double doppler,
    double doppler_rate,
    unsigned epoch,
    int seed_advance,
    size_t instance,
    dp_doppler_channel_state_t * borrow
) 
```



THE pull path. Both faces go through `dp_wfm_render_steps()` rather than calling `dp_wfm_synth_steps()` themselves, because a Doppler channel is a RESAMPLER: it consumes about `n*(1+d)` inputs per `n` outputs, so "pull
`k`, get `k`" only holds if something keeps the remainder. Two implementations that agreed today would drift the moment either grew a holdover the other did not.


A source with `doppler == 0 && doppler_rate == 0` gets no channel and `dp_wfm_render_steps()` is then literally `dp_wfm_synth_steps()`, so every scene that does not ask for Doppler renders through exactly the path it always did — byte-identical, not merely equivalent.


`doppler`/`doppler_rate` arrive ranged-resolved, like `freq`/`snr`/`f_end`.


`borrow` is the channel a `DP_WFM_DOPPLER_PERSIST` source keeps ACROSS segments: the composer owns it for the life of the scene and passes it in here, so the renderer uses it without adopting it and the geometry does not restart when the synth is torn down at a segment boundary. NULL means the ordinary case — the renderer creates and owns a channel if the source declares Doppler, and destroys it with itself.




**Parameters:**


* `src` The source. 
* `fs` Segment sample rate, Hz. 
* `on_len` Segment on-time in samples (as [**dp\_wfm\_compose\_build\_synth()**](wfm__compose_8h.md#function-dp_wfm_compose_build_synth)). 
* `freq` Drawn carrier / sweep-start frequency, Hz. 
* `snr` Drawn SNR, dB. 
* `f_end` Drawn chirp end frequency, Hz. 
* `doppler` Drawn clock Doppler, ppm. 
* `doppler_rate` Drawn Doppler rate, ppm/s. 
* `epoch` Composer repeat epoch. 
* `seed_advance` A [**dp\_wfm\_seed\_advance\_t**](wfm__compose_8h.md#enum-dp_wfm_seed_advance_t). 
* `instance` The segment's `repeats` instance, 0-based. 
* `borrow` A scene-owned PERSIST channel, or NULL. 



**Returns:**

A heap renderer (caller [**dp\_wfm\_render\_destroy()**](wfm__compose_8h.md#function-dp_wfm_render_destroy)s it), or NULL when the synth does not build (as [**dp\_wfm\_compose\_build\_synth()**](wfm__compose_8h.md#function-dp_wfm_compose_build_synth)) or the channel cannot be created. 





        

<hr>



### function dp\_wfm\_compose\_build\_synth 

_Construct + configure the synth for one resolved source._ 
```C++
dp_wfm_synth_state_t * dp_wfm_compose_build_synth (
    const dp_wfm_source_t * src,
    double fs,
    size_t on_len,
    double freq,
    double snr,
    double f_end,
    unsigned epoch,
    int seed_advance,
    size_t instance
) 
```



THE single synth-construction path (create + chirp-span pin + bits/symbols/RRC attach + per-repeat NOISE reseed) shared by the streaming composer and the Plan stimulus cache, so a cached per-source render is byte-identical to the composed one. `freq/snr/f_end` are passed already ranged-resolved by the caller; `on_len` pins a chirp's sweep to the on-time; `epoch`/`seed_advance` (a [**dp\_wfm\_seed\_advance\_t**](wfm__compose_8h.md#enum-dp_wfm_seed_advance_t)) drive the per-repeat seed policy — `epoch == 0` yields the unmodified seed. `instance` is the segment's `repeats` counter (0-based): a non-zero instance always reseeds the AWGN (fresh noise per burst instance, signal fixed, regardless of `seed_advance`); instance 0 is byte-identical to the pre-`repeats` behaviour.




**Parameters:**


* `src` The source (resolved: [**dp\_wfm\_resolve\_noise()**](wfm__compose_8h.md#function-dp_wfm_resolve_noise) applied). 
* `fs` Segment sample rate, Hz. 
* `on_len` Segment on-time in samples; a chirp sweeps over it unless the source declares its own `span`. 
* `freq` Drawn carrier / sweep-start frequency, Hz. 
* `snr` Drawn SNR, dB, in the source's own `snr_mode`. 
* `f_end` Drawn chirp end frequency, Hz. 
* `epoch` Composer repeat epoch (0 = first pass). 
* `seed_advance` A [**dp\_wfm\_seed\_advance\_t**](wfm__compose_8h.md#enum-dp_wfm_seed_advance_t): ALL adds `epoch` to the whole seed; NOISE reseeds only the AWGN with seed + epoch. 
* `instance` The segment's `repeats` instance, 0-based. 



**Returns:**

A heap synth (caller [**dp\_wfm\_synth\_destroy()**](wfm__synth__core_8h.md#function-dp_wfm_synth_destroy)s it), or NULL on failure  allocation, or a frame / dsss geometry that does not build. 





        

<hr>



### function dp\_wfm\_compose\_create 

_Build a composer over a copy of_ `segs` _._
```C++
dp_wfm_compose_state_t * dp_wfm_compose_create (
    const dp_wfm_segment_t * segs,
    size_t n_segs,
    int repeat,
    int continuous
) 
```





**Parameters:**


* `segs` Segment list (copied; caller keeps ownership). 
* `n_segs` Number of segments (&gt;= 1). 
* `repeat` Non-zero: loop the whole sequence after the last segment. 
* `continuous` Non-zero: never finish (implies repeat); execute always returns `max`. 



**Returns:**

Heap state, or NULL on bad args / allocation / synth failure. 




**Note:**

Caller must [**dp\_wfm\_compose\_destroy()**](wfm__compose_8h.md#function-dp_wfm_compose_destroy) when done. 





        

<hr>



### function dp\_wfm\_compose\_create\_why 

[_**dp\_wfm\_compose\_create()**_](wfm__compose_8h.md#function-dp_wfm_compose_create) _, able to say why the scene was refused._
```C++
dp_wfm_compose_state_t * dp_wfm_compose_create_why (
    const dp_wfm_segment_t * segs,
    size_t n_segs,
    int repeat,
    int continuous,
    const char ** why
) 
```



The scene is asked [**dp\_wfm\_scene\_error()**](wfm__compose_8h.md#function-dp_wfm_scene_error) before anything is built, and its sentence is what `why` receives  the same sentence the wfmgen CLI, a scene read by [**dp\_wfm\_compose\_from\_json\_why()**](wfm__compose_8h.md#function-dp_wfm_compose_from_json_why) and the standalone `Synth` report, because it is the same validator. It is the create the generated `Composer([...])` calls (just-makeit's `create_why`), so a refused composer raises `ValueError(<the reason>)`.




**Parameters:**


* `segs` as for [**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create). 
* `n_segs` as for [**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create). 
* `repeat` as for [**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create). 
* `continuous` as for [**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create). 
* `why` optional; receives a STATIC reason when the scene is refused, and is left as it was in every other case (success, bad arguments, an allocation or synth failure). 



**Returns:**

Heap state, or NULL as for [**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create).



```C++
dp_wfm_source_t  src = { .type = DP_WFM_SYNTH_DSSS, .sps = 2 };   // no codes
dp_wfm_segment_t seg = { .sources = &src, .n_sources = 1, .fs = 1e6,
                      .num_samples = 64 };
const char   *why = NULL;
dp_wfm_compose_state_t *c = dp_wfm_compose_create_why (&seg, 1, 0, 0, &why);
if (c != NULL || why != dp_wfm_why_dsss_empty)   // refused, and says why
  return 1;
```
 


        

<hr>



### function dp\_wfm\_compose\_destroy 

_Destroy a composer and its active synth._ 
```C++
void dp_wfm_compose_destroy (
    dp_wfm_compose_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_wfm\_compose\_draws 

_Replay the (epoch 0) instance timeline AND its drawn source values._ 
```C++
size_t dp_wfm_compose_draws (
    const dp_wfm_segment_t * segs,
    size_t n_segs,
    dp_wfm_draw_t * out,
    size_t cap
) 
```



Same size-then-fill protocol as [**dp\_wfm\_compose\_spans()**](wfm__compose_8h.md#function-dp_wfm_compose_spans): call once with `cap` 0 to size, then again with a buffer. Emits one row per SOURCE per instance, in stream order, because that is the granularity a per-source annotation or a scoring pipeline needs. Pass the RESOLVED segments ([**dp\_wfm\_compose\_segments()**](wfm__compose_8h.md#function-dp_wfm_compose_segments) on a live composer) so intrinsic on-times are already folded in.


The rows are produced by the same dp\_wfm\_draw\_segment()/dp\_wfm\_draw\_source() calls the renderer resolves through, so a field added to the draw reaches both by construction rather than by a reviewer noticing.




**Parameters:**


* `segs` Resolved segment array. 
* `n_segs` Segment count. 
* `out` Row buffer (may be NULL when cap is 0). 
* `cap` Capacity of out in rows. 



**Returns:**

Total rows in one pass of the spec (sum of n\_sources over instances), regardless of `cap`. 





        

<hr>



### function dp\_wfm\_compose\_execute 

_Emit up to_ `max` _samples of the composed stream._
```C++
size_t dp_wfm_compose_execute (
    dp_wfm_compose_state_t * state,
    float _Complex * out,
    size_t max
) 
```



Segments run back to back, each as delay + on-time + trailing gap per `repeats` instance; a segment whose synth fails to build renders as its gaps only. Segments with different `fs` are concatenated without a rate marker: use [**dp\_wfm\_compose\_execute\_rate()**](wfm__compose_8h.md#function-dp_wfm_compose_execute_rate) to learn each block's rate.




**Parameters:**


* `state` The composer; NULL writes nothing and returns 0. 
* `out` Destination for up to `max` complex samples. 
* `max` Capacity of `out`, in samples. 



**Returns:**

Number of samples written: &lt; `max` (or 0) signals the sequence finished (never, when `continuous`). 





        

<hr>



### function dp\_wfm\_compose\_execute\_rate 

_Emit up to_ `max` _samples, all at ONE sample rate, and say which._
```C++
size_t dp_wfm_compose_execute_rate (
    dp_wfm_compose_state_t * state,
    float _Complex * out,
    size_t max,
    double * fs
) 
```



[**dp\_wfm\_compose\_execute()**](wfm__compose_8h.md#function-dp_wfm_compose_execute) for an output that states a rate per block: it stops early where the next segment's `fs` differs from the samples already written, so every block it returns has one rate. A scene whose segments share an `fs` never stops early, and its samples are the same, byte for byte, as [**dp\_wfm\_compose\_execute()**](wfm__compose_8h.md#function-dp_wfm_compose_execute)'s. A short return therefore does NOT mean the scene finished; 0 does.



```C++
dp_wfm_source_t  src     = { .type = DP_WFM_SYNTH_TONE, .snr = 100.0 };
dp_wfm_segment_t segs[2] = {
  { .sources = &src, .n_sources = 1, .fs = 6e6, .num_samples = 8 },
  { .sources = &src, .n_sources = 1, .fs = 2e6, .num_samples = 8 },
};
dp_wfm_compose_state_t *c = dp_wfm_compose_create (segs, 2, 0, 0);
float _Complex buf[64];
double         fs = 0.0;
size_t a = dp_wfm_compose_execute_rate (c, buf, 64, &fs); // 8 at 6e6
int    ok = a == 8 && fs == 6e6;
size_t b = dp_wfm_compose_execute_rate (c, buf, 64, &fs); // 8 at 2e6
ok = ok && b == 8 && fs == 2e6;
ok = ok && dp_wfm_compose_execute_rate (c, buf, 64, &fs) == 0;
dp_wfm_compose_destroy (c);
return ok ? 0 : 1;
```





**Parameters:**


* `state` the composer; NULL writes nothing and returns 0. 
* `out` destination, `max` samples. 
* `max` capacity of `out`. 
* `fs` receives the rate of the samples written (left untouched when none are). 



**Returns:**

samples written; 0 when the scene has finished. 





        

<hr>



### function dp\_wfm\_compose\_from\_file 

_Build a composer from a JSON spec file._ 
```C++
dp_wfm_compose_state_t * dp_wfm_compose_from_file (
    const char * path
) 
```



[**dp\_wfm\_compose\_from\_file\_why**](wfm__compose_8h.md#function-dp_wfm_compose_from_file_why) with no reason channel. A relative `data_from_file` in the scene resolves against the scene file's own directory.




**Parameters:**


* `path` The spec file. 



**Returns:**

Composer state (caller [**dp\_wfm\_compose\_destroy()**](wfm__compose_8h.md#function-dp_wfm_compose_destroy)s it), or NULL on read/parse error or a refused scene. 





        

<hr>



### function dp\_wfm\_compose\_from\_file\_why 

[_**dp\_wfm\_compose\_from\_file**_](wfm__compose_8h.md#function-dp_wfm_compose_from_file) _, able to say why a scene was refused._
```C++
dp_wfm_compose_state_t * dp_wfm_compose_from_file_why (
    const char * path,
    const char ** why
) 
```



Reads `path` and hands its text to [**dp\_wfm\_compose\_from\_json\_at**](wfm__compose_8h.md#function-dp_wfm_compose_from_json_at) with the file's directory as the base, so the reason is that function's: a retired key or a refused frame, named. A file that cannot be opened gives NULL and leaves `why` untouched.




**Parameters:**


* `path` the spec file. 
* `why` optional; as for [**dp\_wfm\_compose\_from\_json\_why**](wfm__compose_8h.md#function-dp_wfm_compose_from_json_why). 



**Returns:**

Composer state, or NULL on read/parse error / a refused scene. 





        

<hr>



### function dp\_wfm\_compose\_from\_json 

_Build a composer from a JSON spec string (for_  _from-file)._
```C++
dp_wfm_compose_state_t * dp_wfm_compose_from_json (
    const char * json
) 
```



[**dp\_wfm\_compose\_from\_json\_why()**](wfm__compose_8h.md#function-dp_wfm_compose_from_json_why) with no reason channel. A relative `data_from_file` resolves against the caller's working directory.




**Parameters:**


* `json` The spec text, NUL-terminated (docs/schema/wfmgen.schema.json). 



**Returns:**

Composer state (caller [**dp\_wfm\_compose\_destroy()**](wfm__compose_8h.md#function-dp_wfm_compose_destroy)s it), or NULL on parse error / bad type / no segments / a refused scene. 





        

<hr>



### function dp\_wfm\_compose\_from\_json\_at 

[_**dp\_wfm\_compose\_from\_json\_why()**_](wfm__compose_8h.md#function-dp_wfm_compose_from_json_why) _, reading a scene that lives in_`base` _._
```C++
dp_wfm_compose_state_t * dp_wfm_compose_from_json_at (
    const char * json,
    const char * base,
    const char ** why
) 
```



A source's relative `"data_from_file"` is the scene's: it resolves against `base`, the directory the scene was read from, so a scene and its data move together and replay from anywhere. NULL (as from\_json\_why passes) leaves a relative path relative to the caller's working directory.




**Parameters:**


* `json` the scene's text. 
* `base` the scene's directory, or NULL. 
* `why` optional; receives a static reason for a refusal. 



**Returns:**

the composer, or NULL.



```C++
const char *why = NULL;
dp_wfm_compose_state_t *c = dp_wfm_compose_from_json_at (
    "{\"segments\":[{\"type\":\"tone\",\"num_samples\":8}]}", ".",
    &why);
if (!c)
  return 1;
dp_wfm_compose_destroy (c);
```
 


        

<hr>



### function dp\_wfm\_compose\_from\_json\_data 

[_**dp\_wfm\_compose\_from\_json\_at()**_](wfm__compose_8h.md#function-dp_wfm_compose_from_json_at) _, replaying a record by its data._
```C++
dp_wfm_compose_state_t * dp_wfm_compose_from_json_data (
    const char * json,
    const char * base,
    const char * data_file,
    const char ** why
) 
```



A `--record` stores each data source's truth as `"data_sent"`: the frames, the fill bits padding the last, the idle frames, and for a file or stdin the bits read and their `dp_hash64` (docs/design/frames.md, "Sending"). A replay identifies a file by that content, not by its name:



* a `"data_from_file"` whose `"data_sent"` carries a hash is refused unless the file's length in bits and hash are the record's. The reason names the file and both hashes;
* a `"data_from_file": "-"` is a run read from stdin, whose octets are gone. It is refused unless `data_file` names the file that held them, which is then checked the same way. `-` again is refused: a pipe could only be checked after it had been sent;
* a `data_file` that no `"-"` source takes is refused: a scene carries its own data.




Every check is made before anything is built. A scene with no hash (one written by hand) replays its files unchecked.




**Parameters:**


* `json` the scene's text. 
* `base` the scene's directory, or NULL. 
* `data_file` the file a record's stdin is replayed from (`--data-from-file` given again), as typed: relative to the working directory, not to `base`. NULL for none. 
* `why` optional; receives the reason for a refusal. A mismatch's names the numbers, so it is formatted into a thread-local buffer, valid until this thread reads another scene; never freed by the caller. 



**Returns:**

the composer, or NULL.



```C++
const char *why = NULL;
dp_wfm_compose_state_t *c = dp_wfm_compose_from_json_data (
    "{\"segments\":[{\"type\":\"bits\",\"data_from_file\":\"-\"}]}",
    NULL, NULL, &why);
if (c || !why) // stdin with no file given again: refused, with a reason
  return 1;
```
 


        

<hr>



### function dp\_wfm\_compose\_from\_json\_why 

_The same, but able to say why a FRAME was refused._ 
```C++
dp_wfm_compose_state_t * dp_wfm_compose_from_json_why (
    const char * json,
    const char ** why
) 
```



A spec is the interface most likely to be hand-written, and a NULL return is the one answer that cannot teach anything. This runs [**dp\_wfm\_source\_frame\_error**](wfm__compose_8h.md#function-dp_wfm_source_frame_error) over every parsed source before handing them to the composer — which asks the same question and would refuse either way — so the reason survives the boundary as a sentence instead of a pointer.


Beyond the frame rule, every [**dp\_wfm\_scene\_error()**](wfm__compose_8h.md#function-dp_wfm_scene_error) rule reports this way, as do the reader's own refusals: an unknown or retired key, a source with no known `"type"`, a Field that does not parse, an `"fs"` at the top level instead of per segment. Text that is not JSON at all, or has no non-empty `"segments"` array, is still a bare NULL: those are cJSON's to describe, and duplicating its diagnostics here would be a second opinion about the same text. So, for now, are a segment carrying both `"sum"` and `"type"`, an empty `"sum"` array, and an allocation or synth failure: each returns NULL with `why` left NULL.




**Parameters:**


* `json` the spec. 
* `why` optional; set to NULL first, then to the reason when the scene is refused. Most reasons are static; two kinds are formatted into a thread-local buffer, valid until this thread reads another scene: one naming the caller's text (an unknown key), and a `"data_from_file"` that cannot be read or is not the data its record sent. Never freed by the caller. Passing NULL makes this exactly [**dp\_wfm\_compose\_from\_json**](wfm__compose_8h.md#function-dp_wfm_compose_from_json). 



**Returns:**

Composer state, or NULL on parse error / bad type / no segments / a refused frame. 





        

<hr>



### function dp\_wfm\_compose\_persist\_channel 

_The PERSIST channel for one (segment, source) slot, created on first use, or NULL when the source does not persist._ 
```C++
dp_doppler_channel_state_t * dp_wfm_compose_persist_channel (
    const dp_wfm_source_t * src,
    double fs,
    double doppler,
    double doppler_rate,
    dp_doppler_channel_state_t ** slot
) 
```



The one place that decides "does this instance borrow a scene-owned
channel": the composer and the Plan both call it, so they cannot disagree. NULL for a `per_instance` source, for a NULL `slot`, and for an instance that drew no Doppler at all (the channel then does not exist for it).




**Parameters:**


* `src` The source. 
* `fs` Sample rate, Hz. 
* `doppler` This instance's drawn Doppler, ppm. 
* `doppler_rate` This instance's drawn Doppler rate, ppm/s. 
* `slot` The scene-owned slot for this (segment, source). 



**Returns:**

The slot's channel (created on first use with this instance's geometry, and owned by the slot's holder, not the caller), or NULL as above or when creation fails. 





        

<hr>



### function dp\_wfm\_compose\_seed\_advance 

_The composer's current seed-advance mode (a_ `dp_wfm_seed_advance_t` _)._
```C++
int dp_wfm_compose_seed_advance (
    const dp_wfm_compose_state_t * state
) 
```



The composer is the SSOT for it: `--from-file` sets it from the spec and the flag path sets it from `--seed-advance`, so a serialiser must read it back from here rather than from whichever half happened to supply it. 

**Parameters:**


* `state` Compose state (may be NULL → `DP_WFM_SEED_ADVANCE_NONE`). 



**Returns:**

The mode, a [**dp\_wfm\_seed\_advance\_t**](wfm__compose_8h.md#enum-dp_wfm_seed_advance_t) value; `DP_WFM_SEED_ADVANCE_NONE` until [**dp\_wfm\_compose\_set\_seed\_advance()**](wfm__compose_8h.md#function-dp_wfm_compose_set_seed_advance) sets another. 





        

<hr>



### function dp\_wfm\_compose\_segments 

_Borrow the composer's stored segment list (for_  _record / SigMF)._
```C++
const dp_wfm_segment_t * dp_wfm_compose_segments (
    const dp_wfm_compose_state_t * state,
    size_t * n_out,
    int * repeat,
    int * continuous
) 
```



Each source's `data_sent` holds what its data source has sent so far in the latest instance, brought up to date by this call, so a record or a SigMF sidecar written after a run carries the run's truth. 

**Parameters:**


* `state` the composer; NULL returns NULL with a count of 0 and both flags 0. 
* `n_out` receives the segment count (may be NULL). 
* `repeat` receives the repeat flag (may be NULL). 
* `continuous` receives the continuous flag (may be NULL). 



**Returns:**

Pointer to the internal segments (owned by the composer; valid until dp\_wfm\_compose\_destroy), or NULL for a NULL `state`. 





        

<hr>



### function dp\_wfm\_compose\_set\_data\_pacing 

_Pace a composer's data sources: DP\_WFM\_DATA\_PACED under_ `--realtime` _._
```C++
void dp_wfm_compose_set_data_pacing (
    dp_wfm_compose_state_t * state,
    dp_wfm_data_pacing_t pacing
) 
```



Applied to the synths already built  create builds the first segment's, before this can be called  and to every synth built from here on, so a data stream with nothing yet sends an idle frame of fill rather than waiting (dp\_wfm\_data\_frame, the one rule). The default, DP\_WFM\_DATA\_UNPACED, waits.




**Parameters:**


* `state` The composer; NULL is a no-op. 
* `pacing` DP\_WFM\_DATA\_PACED or DP\_WFM\_DATA\_UNPACED. 




        

<hr>



### function dp\_wfm\_compose\_set\_seed\_advance 

_Choose how the seed advances on each repeat of a looped/continuous stream (a_ `dp_wfm_seed_advance_t` _):_
```C++
void dp_wfm_compose_set_seed_advance (
    dp_wfm_compose_state_t * state,
    int mode
) 
```




* `DP_WFM_SEED_ADVANCE_NONE` (default): byte-identical repeats.
* `DP_WFM_SEED_ADVANCE_NOISE`: advance only the AWGN seed → a fresh noise realization each pass while the signal (LO / PN code / data / pulse) stays bit-identical (so a fixed preamble/code re-acquires every burst).
* `DP_WFM_SEED_ADVANCE_ALL`: advance the whole seed → code, data, and noise all change (a fully stochastic stream).




Set before the first execute(); the first pass is always unchanged. An out-of-range mode is ignored. 

**Parameters:**


* `state` Compose state (may be NULL). 
* `mode` A dp\_wfm\_seed\_advance\_t value. 




        

<hr>



### function dp\_wfm\_compose\_spans 

_Replay the (epoch 0) instance timeline of a resolved segment list._ 
```C++
size_t dp_wfm_compose_spans (
    const dp_wfm_segment_t * segs,
    size_t n_segs,
    dp_wfm_span_t * out,
    size_t cap
) 
```



Walks every segment's `repeats` instances, re-deriving each instance's drawn delay/on/off exactly as the streaming composer will (identical draw hash), and fills `out` with up to `cap` spans in stream order. Returns the TOTAL instance count regardless of `cap` — call once with cap 0 to size, then again with a buffer. Pass the RESOLVED segments ([**dp\_wfm\_compose\_segments()**](wfm__compose_8h.md#function-dp_wfm_compose_segments) on a live composer) so intrinsic on-times (dsss) are already folded in.


Assumes every segment builds: a segment that fails at render time (invalid burst geometry) degrades to its gaps only, so positions after it would shift relative to this replay.




**Parameters:**


* `segs` Resolved segment array. 
* `n_segs` Segment count. 
* `out` Span buffer (may be NULL when cap is 0). 
* `cap` Capacity of out in spans. 



**Returns:**

Total number of instances in one pass of the spec. 





        

<hr>



### function dp\_wfm\_draws\_json 

_The same rows_ [_**dp\_wfm\_compose\_draws()**_](wfm__compose_8h.md#function-dp_wfm_compose_draws) _reports, as a JSON array._
```C++
char * dp_wfm_draws_json (
    const dp_wfm_segment_t * segs,
    size_t n_segs
) 
```



One object per source per instance, in stream order, with the keys named after the `dp_wfm_draw_t` fields. Exists so a binding can hand a caller its GROUND TRUTH without marshalling a struct array itself: a ranged field is only usable if what it drew can be read back, and scoring a receiver against a scene whose `freq` re-draws per instance means scoring against a number the caller does not otherwise have (doppler#1112).


Reads through [**dp\_wfm\_compose\_draws()**](wfm__compose_8h.md#function-dp_wfm_compose_draws), so it cannot disagree with the SigMF annotations, which read through it too.




**Parameters:**


* `segs` Resolved segment array ([**dp\_wfm\_compose\_segments()**](wfm__compose_8h.md#function-dp_wfm_compose_segments)). 
* `n_segs` Segment count. 



**Returns:**

Heap JSON string the caller free()s; never NULL — the allocations go through the abort-on-OOM helpers. A spec with no rows yields `[]`.



```C++
size_t n; int rp, ct;
const dp_wfm_segment_t *segs = dp_wfm_compose_segments(c, &n, &rp, &ct);
char *js = dp_wfm_draws_json(segs, n);
puts(js);
free(js);
```
 


        

<hr>



### function dp\_wfm\_frame\_copy 

_Deep-copy a description: the struct and each literal field's bits._ 
```C++
dp_wfm_frame_desc_t * dp_wfm_frame_copy (
    const dp_wfm_frame_desc_t * d
) 
```



A source borrows its description; a holder that must outlive the caller's (the composer, a Python `Synth`) takes a copy instead, and releases it with [**dp\_wfm\_frame\_free()**](wfm__compose_8h.md#function-dp_wfm_frame_free). A later change to the original, or freeing it, does not reach the copy.




**Parameters:**


* `d` the description to copy; NULL gives NULL. 



**Returns:**

the owned copy.



```C++
dp_wfm_frame_desc_t *a
    = dp_wfm_frame_from_json ("{\"fields\": [{\"spec\": \"1010\"}]}", NULL);
dp_wfm_frame_desc_t *b = dp_wfm_frame_copy (a);
dp_wfm_frame_free (a);   // b is unaffected
// b->field[0].seq.len == 4
dp_wfm_frame_free (b);
```
 


        

<hr>



### function dp\_wfm\_frame\_free 

_Free a description returned by_ [_**dp\_wfm\_frame\_from\_json()**_](wfm__compose_8h.md#function-dp_wfm_frame_from_json) _, bits and all. NULL is a no-op._
```C++
void dp_wfm_frame_free (
    dp_wfm_frame_desc_t * d
) 
```



Also frees a copy from [**dp\_wfm\_frame\_copy()**](wfm__compose_8h.md#function-dp_wfm_frame_copy). It frees every field's `bits` and then `d` itself, so never pass a description the caller filled in its own storage ([**dp\_wfm\_frame\_fixed()**](wfm__frame_8h.md#function-dp_wfm_frame_fixed)).




**Parameters:**


* `d` The description, or NULL.


```C++
dp_wfm_frame_free (dp_wfm_frame_from_json ("{\"fields\": []}", NULL));
dp_wfm_frame_free (NULL);   // nothing to free
```
 


        

<hr>



### function dp\_wfm\_frame\_from\_json 

_Read a frame description from its JSON form._ 
```C++
dp_wfm_frame_desc_t * dp_wfm_frame_from_json (
    const char * json,
    const char ** why
) 
```



The form a scene's `"frame"` key holds, and what `wfmgen --frame FILE` reads — one reader for both: `{"fields": [...], "stages": [...]}`. A field with bits is its Field text, `"spec"` (`"0x1ACFFC1D"`, `"pn:31:5*4"`); a derived field is its `"bits"` and the `"derived_by"` stage (index plus one). A stage names its `"kind"` (`"crc16"`, `"rs"`, `"randomise"`, `"conv"`, `"interleave"`, or a number from `DP_WFM_STAGE_USER` up) and its cover as `"first_field"`/`"n_fields"`, plus `"depth"`, `"unit_bits"` and `"emit_num"`/`"emit_den"` where the kind uses them.


A malformed description is REFUSED, never salvaged: a frame read wrong builds a waveform that looks fine and is not the one described. Whether it lays out is a separate question, asked by `dp_wfm_source_frame_error()` once a source carries it.




**Parameters:**


* `json` the frame object, NUL-terminated. 
* `why` receives a static reason on failure; may be NULL. 



**Returns:**

the description, owning its literal bits (free it with [**dp\_wfm\_frame\_free()**](wfm__compose_8h.md#function-dp_wfm_frame_free)), or NULL if the text is not a frame object.



```C++
const char       *why;
dp_wfm_frame_desc_t *d = dp_wfm_frame_from_json (
    "{\"fields\": [{\"name\": \"sync\", \"spec\": \"0x1ACFFC1D\"},"
    "              {\"name\": \"data\", \"spec\": \"pn:31:5*4\"}]}",
    &why);
if (!d)
  fprintf (stderr, "error: %s\n", why);
// d->n_fields == 2; d->field[1].reps == 4
dp_wfm_frame_free (d);
```
 


        

<hr>



### function dp\_wfm\_frame\_refuse\_text 

_Refuse text for a source's_ `frame=` _: it takes a description._
```C++
dp_wfm_frame_desc_t * dp_wfm_frame_refuse_text (
    const char * text,
    const char ** why
) 
```



The frame face of [**dp\_wfm\_source\_bits\_refuse\_text()**](wfm__compose_8h.md#function-dp_wfm_source_bits_refuse_text). A source's `frame=` takes a `FrameDesc` or a `Frame` on the Python face, and a `str` is refused rather than read as JSON; a description written as JSON is a scene's `"frame"` key, read by [**dp\_wfm\_frame\_from\_json()**](wfm__compose_8h.md#function-dp_wfm_frame_from_json). It has the shape of that reader because the binding calls it where the reader would be called (just-makeit's owned-pointer `parse_fn` with `parse_why`).




**Parameters:**


* `text` ignored. 
* `why` receives the static reason; may be NULL. 



**Returns:**

NULL, always.



```C++
const char *why;
dp_wfm_frame_desc_t *d = dp_wfm_frame_refuse_text ("{\"fields\": []}", &why);
// d == NULL; why names FrameDesc
```
 


        

<hr>



### function dp\_wfm\_frame\_to\_json 

_Write a description as its JSON frame object, the text_ [_**dp\_wfm\_frame\_from\_json()**_](wfm__compose_8h.md#function-dp_wfm_frame_from_json) _reads back._
```C++
char * dp_wfm_frame_to_json (
    const dp_wfm_frame_desc_t * d
) 
```



The same writer a scene's `"frame"` key uses, so the two cannot spell a description differently: a literal field is its Field text, a derived field its `bits` and `derived_by`, a stage its kind and cover.




**Parameters:**


* `d` the description; NULL gives NULL. 



**Returns:**

a NUL-terminated string the caller releases with free().



```C++
dp_wfm_frame_desc_t *d
    = dp_wfm_frame_from_json ("{\"fields\": [{\"spec\": \"1010\"}]}", NULL);
char *text = dp_wfm_frame_to_json (d);
// text: {"fields":[{"spec":"0xa"}],"stages":[]}
free (text);
dp_wfm_frame_free (d);
```
 


        

<hr>



### function dp\_wfm\_framing\_flags\_error 

_Why_ `--sync` _/_`--crc` _/_`--acq-code` _cannot frame this source, or NULL._
```C++
const char * dp_wfm_framing_flags_error (
    const dp_wfm_source_t * src
) 
```



The CLI's flags spell the common frame, which needs a waveform that carries a bit stream and, off dsss, a data source to fill it. Said once here and used by the same refusal inside [**dp\_wfm\_source\_frame\_error**](wfm__compose_8h.md#function-dp_wfm_source_frame_error), so the flags and a bare source give one answer. A dsss burst needs neither.




**Parameters:**


* `src` the source. 



**Returns:**

a static sentence naming the fix, or NULL. 





        

<hr>



### function dp\_wfm\_ofdm\_fs\_error 

_The rules of an_ `ofdm` _source that need the segment's sample rate:_`fs` _is an integer multiple of_`bandwidth` _(the oversampling_`M` _, done by a larger transform),_`M` _is at most 128,_`window` _is within 80_`M` _samples, and a frame with its_`gap` _is at most 2^24 samples. Asked by_[_**dp\_wfm\_scene\_error()**_](wfm__compose_8h.md#function-dp_wfm_scene_error) _, so every face says the same sentence._
```C++
const char * dp_wfm_ofdm_fs_error (
    const dp_wfm_source_t * src,
    double fs
) 
```





**Parameters:**


* `src` The source; any other type, or one that fails its rate-free rules ([**dp\_wfm\_source\_error()**](wfm__compose_8h.md#function-dp_wfm_source_error)), answers NULL. 
* `fs` The segment's sample rate (Hz). 



**Returns:**

A static sentence, or NULL.



```C++
dp_wfm_source_t s = { .type = DP_WFM_SYNTH_FRAMES, .sps = 1, .bandwidth = 20e6 };
dp_wfm_ofdm_fs_error (&s, 30e6);   // not an integer multiple, or NULL
```
 


        

<hr>



### function dp\_wfm\_render\_destroy 

_Free a renderer and everything it owns. NULL-safe._ 
```C++
void dp_wfm_render_destroy (
    dp_wfm_render_t * r
) 
```



A borrowed PERSIST channel is not freed: its owner frees it.




**Parameters:**


* `r` The renderer, or NULL. 




        

<hr>



### function dp\_wfm\_render\_from\_feed 

_A renderer whose input is a caller-supplied feed, not a live synth._ 
```C++
dp_wfm_render_t * dp_wfm_render_from_feed (
    const dp_wfm_source_t * src,
    double fs,
    double doppler,
    double doppler_rate,
    dp_doppler_channel_state_t * borrow,
    size_t delay,
    size_t on,
    dp_wfm_feed_fn feed,
    void * feed_ctx
) 
```



This is what lets the Plan run a Doppler channel over its CACHED clean on-time through the one renderer the composer uses, so the dilation, the holdover and the input timeline are the same code rather than a second implementation of them. [**dp\_wfm\_render\_steps()**](wfm__compose_8h.md#function-dp_wfm_render_steps) then yields the channel's output exactly as it does for a synth-backed renderer.




**Parameters:**


* `src` Source whose `carrier_hz` the channel uses. 
* `fs` Sample rate, Hz. 
* `doppler` Drawn Doppler, ppm. 
* `doppler_rate` Drawn Doppler rate, ppm/s. 
* `borrow` A PERSIST channel the caller owns, or NULL to make one that dies with the renderer. 
* `delay` Leading noise-only INPUT samples (0 if the gaps are never pulled: see [**dp\_wfm\_render\_set\_input\_timeline()**](wfm__compose_8h.md#function-dp_wfm_render_set_input_timeline)). 
* `on` ON input samples. 
* `feed` Input source. 
* `feed_ctx` Passed to `feed`. 



**Returns:**

A renderer ([**dp\_wfm\_render\_destroy()**](wfm__compose_8h.md#function-dp_wfm_render_destroy) it), or NULL if the source has no Doppler to apply (`doppler` and `doppler_rate` both zero and no `borrow`) or the channel could not be built. 





        

<hr>



### function dp\_wfm\_render\_noise\_steps 

_Pull_ `n` _samples of the source's NOISE FLOOR only, through the same channel._
```C++
void dp_wfm_render_noise_steps (
    dp_wfm_render_t * r,
    float _Complex * dst,
    size_t n
) 
```



What a gap renders (gh-409). The channel runs here too, and deliberately: an emitter does not stop moving because its burst ended, so a pass is continuous and during a gap the thing propagating is the noise floor. Skip the channel over gaps and `doppler_rate` across a multi-burst scene quietly means "rate per unit of ON time" instead of per second.


With an input timeline set ([**dp\_wfm\_render\_set\_input\_timeline()**](wfm__compose_8h.md#function-dp_wfm_render_set_input_timeline)) the timeline, not this call, decides which input samples are noise-only.




**Parameters:**


* `r` Renderer; not NULL. 
* `dst` Receives `n` samples. 
* `n` Samples to produce. 




        

<hr>



### function dp\_wfm\_render\_set\_input\_timeline 

_Tell a Doppler renderer where its INPUT's phases fall._ 
```C++
void dp_wfm_render_set_input_timeline (
    dp_wfm_render_t * r,
    size_t delay,
    size_t on
) 
```



A renderer with a channel pulls the synth in refills sized to the channel's input, not to what the caller asked for, so it cannot learn the phase boundaries from the pull calls: the channel's input and output clocks are decoupled. This states them, in INPUT samples  `delay` noise-only, then `on` signal, then noise-only for ever  and the renderer follows that timeline however the output is drained (doppler#1858).


Without it a channel renderer falls back to choosing per refill from the phase of the output being drained, which is wrong at every phase boundary. No effect on a renderer with no channel.




**Parameters:**


* `r` Renderer from [**dp\_wfm\_compose\_build\_render()**](wfm__compose_8h.md#function-dp_wfm_compose_build_render). 
* `delay` Leading noise-only samples. 
* `on` Signal samples after the delay. 




        

<hr>



### function dp\_wfm\_render\_steps 

_Pull exactly_ `n` _samples from_`r` _, through its channel if any._
```C++
void dp_wfm_render_steps (
    dp_wfm_render_t * r,
    float _Complex * dst,
    size_t n
) 
```



With no channel this is [**dp\_wfm\_synth\_steps()**](wfm__synth__core_8h.md#function-dp_wfm_synth_steps). With one, the channel's leftover output (the holdover) is drained first and the input is refilled as needed, following the input timeline when one is set ([**dp\_wfm\_render\_set\_input\_timeline()**](wfm__compose_8h.md#function-dp_wfm_render_set_input_timeline)).




**Parameters:**


* `r` Renderer from [**dp\_wfm\_compose\_build\_render()**](wfm__compose_8h.md#function-dp_wfm_compose_build_render) or [**dp\_wfm\_render\_from\_feed()**](wfm__compose_8h.md#function-dp_wfm_render_from_feed); not NULL. 
* `dst` Receives `n` samples. 
* `n` Samples to produce. 




        

<hr>



### function dp\_wfm\_resolve\_noise 

_Resolve a segment list's noise model in place (Phase 4b)._ 
```C++
int dp_wfm_resolve_noise (
    dp_wfm_segment_t * segs,
    size_t n
) 
```



No-op for 1-source segments (keeps the bundled-synth path byte-identical). For a multi-source segment it sets one shared noise floor (from an explicit DP\_WFM\_SYNTH\_NOISE source, else the first snr-bearing source), cleans the signal sources, and appends a DP\_WFM\_SYNTH\_NOISE source at the floor — so the composer's accumulator just sums. May `realloc` each segment's `sources`. Idempotent.


`dp_wfm_compose_create()` calls this on its private copy, so every face (CLI, JSON, Python) resolves identically.


A source counts as snr-bearing when its `snr` is below the clean threshold (100 dB). A non-anchor source's `snr` is turned into a `level` of floor + snr dB, and every signal source's `snr` is then set clean so its own synth adds no AWGN. A segment whose sources are all clean, with no explicit noise source, is left alone. On a -1 return the segments may already be partly rewritten.




**Parameters:**


* `segs` Segment array, rewritten in place. 
* `n` Number of segments in `segs`. 



**Returns:**

0 on success; -1 if a non-anchor source over-specifies (snr + level) or on allocation failure. 





        

<hr>



### function dp\_wfm\_scene\_error 

_Why a scene cannot be composed, or NULL: the one validator._ 
```C++
const char * dp_wfm_scene_error (
    const dp_wfm_segment_t * segs,
    size_t n_segs,
    int repeat,
    int continuous
) 
```



Every source's [**dp\_wfm\_source\_error()**](wfm__compose_8h.md#function-dp_wfm_source_error), then what only the scene can say:



* A continuous dsss source's chip rate `fs / sps`, at its segment's `fs`, is at least its `symbol_rate`  one chip per data symbol, the synth's own floor ([**dp\_wfm\_source\_dsss\_cps()**](wfm__compose_8h.md#function-dp_wfm_source_dsss_cps)). The default `fs = 1.0` with a `symbol_rate` in Hz is the case that finds it (doppler#1706); the reason is dp\_wfm\_why\_dsss\_cont\_rate.
* A frequency past half its segment's `fs`, of either sign, is refused: `freq`, and a chirp's `f_end`, at both ends of a range. Exactly half is accepted. The reason names the source's place in the scene, the field, its value and the rate. A Doppler is applied after the source and is not counted, and a noise source's `freq` is not read.
* A count (`num_samples`, non-zero or ranged) beside sources that set the segment's length ([**dp\_wfm\_segment\_sets\_length()**](wfm__compose_8h.md#function-dp_wfm_segment_sets_length)) is refused with dp\_wfm\_why\_count\_derived: the length is theirs, so it would be dropped (doppler#1729). A count equal to the length they derive is not: it is what a composer's segments read back, and it composes the same.
* A data STREAM (`--data-from-file -`) has no end to repeat, so `repeat`, `continuous` and a segment's `repeats > 1` are refused, and stdin feeds at most one source.




[**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create) refuses exactly these, and [**dp\_wfm\_compose\_create\_why()**](wfm__compose_8h.md#function-dp_wfm_compose_create_why) says which; a face calls this to say why.


The first fault found wins: sources are checked in segment order, and the count rule runs only after every source has passed.




**Parameters:**


* `segs` The segments, as the caller gave them (unresolved). 
* `n_segs` Number of segments in `segs`. 
* `repeat` Non-zero when the scene loops (as for [**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create)). 
* `continuous` Non-zero when the scene never finishes. 



**Returns:**

a sentence naming the fault and its fix, or NULL. One that names numbers is in a buffer of the calling thread, good until that thread's next refusal. 





        

<hr>



### function dp\_wfm\_segment\_fs 

_The rate a segment renders at: the_ `get_fn` _behind a Segment's_`fs` _, so a segment whose ofdm sources set its rate reads it._
```C++
double dp_wfm_segment_fs (
    const dp_wfm_segment_t * seg,
    double fs
) 
```



Every source is asked with [**dp\_wfm\_source\_fs()**](wfm__compose_8h.md#function-dp_wfm_source_fs) at `fs`, so their order never changes the answer: the rate the ofdm sources at a default name, when they agree, else `fs`. Sources that name differing rates read `fs`, and the composer refuses the segment naming both (the read never claims a rate the segment cannot render at).




**Parameters:**


* `seg` The segment; its sources are read, its own `fs` is not. 
* `fs` The segment's stored sample rate, Hz. 



**Returns:**

The rate the segment renders at, Hz.



```C++
#include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS

dp_wfm_source_t  s = DP_WFM_SOURCE_DEFAULTS;
s.type          = DP_WFM_SYNTH_FRAMES;    // ofdm, 20 MHz
dp_wfm_segment_t g = { .sources = &s, .n_sources = 1 };
printf ("%g\n", dp_wfm_segment_fs (&g, 1.0));    // 2e+07
printf ("%g\n", dp_wfm_segment_fs (&g, 40e6));   // 4e+07
```
 


        

<hr>



### function dp\_wfm\_segment\_sets\_length 

_Whether a segment's sources SET its on-time, so its_ `num_samples` _is derived and a count given beside them refused._
```C++
int dp_wfm_segment_sets_length (
    const dp_wfm_segment_t * seg
) 
```



Two kinds of source set a length (docs/design/frames.md, "Sending"):



* **A finite data source**  `data`, a finite file, or a carried frame of fixed bits  is its frames ([**dp\_wfm\_source\_data\_frames()**](wfm__compose_8h.md#function-dp_wfm_source_data_frames)); the longest of a segment's sets it.
* **A lone dsss burst**  one dsss source, no `symbol_rate`, no data source  is one burst ([**dp\_wfm\_source\_dsss\_nchips()**](wfm__compose_8h.md#function-dp_wfm_source_dsss_nchips) times `sps`).




A stream sets none: it runs to its end, and a count may bound it. A non-zero `num_samples` (or a ranged one) beside a segment this answers 1 for is refused by [**dp\_wfm\_scene\_error()**](wfm__compose_8h.md#function-dp_wfm_scene_error) with dp\_wfm\_why\_count\_derived, on every face.



```C++
static const uint8_t bits[16] = { 1 };
dp_wfm_source_t  src  = { .type       = DP_WFM_SYNTH_BITS,
                       .modulation = 1, // bpsk
                       .sps        = 1,
                       .pn_length  = 7 };
src.data = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits,
                        .len = 16 };
dp_wfm_segment_t seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
if (!dp_wfm_segment_sets_length (&seg)) // its frames are the run
  return 1;
seg.num_samples = 1000;                 // so a count is refused
if (dp_wfm_scene_error (&seg, 1, 0, 0) != dp_wfm_why_count_derived)
  return 1;
```





**Parameters:**


* `seg` the segment, as the caller gave it. 



**Returns:**

1 when its sources set its on-time, else 0. 





        

<hr>



### function dp\_wfm\_segment\_snr\_and\_level 

_The source in a segment that sets both_ `snr` _and a_`level` _where only one is allowed, or -1 when there is none._
```C++
int dp_wfm_segment_snr_and_level (
    const dp_wfm_segment_t * g
) 
```



One multi-source segment has one noise floor: an explicit noise source sets it, else the first snr-bearing signal source anchors it. Every OTHER snr-bearing source is placed `snr` dB above that floor, so its `level` is derived, and giving it a nonzero `level` too says the same thing twice and could disagree. [**dp\_wfm\_resolve\_noise()**](wfm__compose_8h.md#function-dp_wfm_resolve_noise) refuses such a segment, and [**dp\_wfm\_scene\_error()**](wfm__compose_8h.md#function-dp_wfm_scene_error) reports it as dp\_wfm\_why\_snr\_and\_level; both ask THIS function, so they cannot disagree about which scene it is (doppler#2834).




**Parameters:**


* `g` A segment, as the caller built it (before resolve). 



**Returns:**

Index into `g->sources` of the first offender, or -1: a lone source, a segment with no floor (all clean, no explicit noise), or one where no non-anchor source gives both.



```C++
#include <doppler/wfm/wfm_compose.h>
#include <stdio.h>

int
main (void)
{
  // A tone beside an explicit noise source: the noise sets the floor, so
  // the tone may give its snr OR its level, not both.
  dp_wfm_source_t s[2] = {
    { .type = DP_WFM_SYNTH_TONE, .snr = 20.0, .level = -6.0 },
    { .type = DP_WFM_SYNTH_NOISE, .level = -40.0 },
  };
  dp_wfm_segment_t g = { .sources = s, .n_sources = 2, .fs = 2e6 };

  printf ("both: source %d\n", dp_wfm_segment_snr_and_level (&g)); // 0
  puts (dp_wfm_scene_error (&g, 1, 0, 0) == dp_wfm_why_snr_and_level
            ? "scene refused with dp_wfm_why_snr_and_level"
            : "unexpected");

  s[0].level = 0.0; // snr alone
  printf ("snr alone: %d\n", dp_wfm_segment_snr_and_level (&g)); // -1
  return 0;
}
```
 


        

<hr>



### function dp\_wfm\_snr\_over\_fs 

_SNR (dB) referred to fs, from a source's snr/snr\_mode/sps/type._ 
```C++
double dp_wfm_snr_over_fs (
    int snr_mode,
    int type,
    int sps,
    size_t sf,
    double sym_span,
    double snr
) 
```



The single source of truth for the Es/No, Eb/No, and over-fs conventions (`snr_mode` 0 auto / 1 fs / 2 ebno / 3 esno). `dp_wfm_resolve_noise()` uses it to place the shared noise floor at `level(anchor) − dp_wfm_snr_over_fs(anchor)`, and the Plan stimulus engine reuses it to recompute the floor at an arbitrary swept SNR — so both agree to the bit.


For `type=dsss` the symbol is the outer _data_ symbol. For a BURST that spans `sf * sps` samples (sf chips, sps samples per chip). For a CONTINUOUS async stream the data clock is independent of the code, so the span is `fs / symbol_rate` samples — passed as `sym_span` (non-integer), which OVERRIDES the `sf·sps` reconstruction when non-zero. `auto` picks esno, and esno/ebno convert as `snr − 10·log10(span)` (BPSK payload, so the two coincide). Every other type ignores `sf` and `sym_span`.




**Parameters:**


* `snr_mode` 0 auto, 1 fs, 2 ebno, 3 esno. 
* `type` A DP\_WFM\_SYNTH\_\* waveform type (selects the auto convention, and the bits per symbol of ebno: 2 for QPSK, else 1. For a `bits` source that carries QPSK, pass DP\_WFM\_SYNTH\_QPSK with ebno). 
* `sps` Samples per symbol/chip (≥1; &lt;1 treated as 1). 
* `sf` Spreading factor — chips per data symbol (burst dsss; ≥1, &lt;1 treated as 1). 
* `sym_span` Continuous-dsss symbol span in samples (`fs/symbol_rate`); 0 = burst/non-dsss, derive from `sf·sps`. 
* `snr` The declared SNR in dB. 



**Returns:**

SNR over fs in dB. 





        

<hr>



### function dp\_wfm\_source\_acq\_code\_bits 

_The bits a source's sequence field reads as: a literal's own, or the run its generator renders._ 
```C++
size_t dp_wfm_source_acq_code_bits (
    const dp_wfm_source_t * src,
    double fs,
    uint8_t * out,
    size_t max
) 
```



A `dp_wfm_seq_t` field is a literal (`bits` non-NULL) or a generated one (a PN, Gold or dotted description with `bits` NULL and `len` its output length). These five are the Python read of `acq_code`, `data_code`, `data`, `fill` and `mac_header`: they write the field's bits through [**dp\_wfm\_seq\_bits()**](wfm__frame_8h.md#function-dp_wfm_seq_bits), so a generated field reads as the bits it renders and not as nothing. A field that is absent (`len` 0) or draws its bits from the frame's data source (`DP_WFM_SEQ_DATA`) has none and returns 0. What is stored, set and written to a record is unchanged.




**Parameters:**


* `src` The source. 
* `fs` The segment's sample rate, Hz; unused, a read of bits has no rate. 
* `out` Receives the bits, one per byte; NULL with `max` 0 only asks how many there are. 
* `max` Capacity of `out`. 



**Returns:**

The bits the field holds, or 0.



```C++
#include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS

dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
s.mac_header = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_PN, .len = 192, .reg_bits = 15 };
printf ("%zu\n", dp_wfm_source_mac_header_bits (&s, 20e6, NULL, 0)); // 192
```
 


        

<hr>



### function dp\_wfm\_source\_attach\_dsss 

_Attach a dsss source's data to a freshly-created synth._ 
```C++
int dp_wfm_source_attach_dsss (
    dp_wfm_synth_state_t * syn,
    const dp_wfm_source_t * src,
    double fs
) 
```



The single dsss-attach path, called by BOTH synth-construction faces (`dp_wfm_compose_build_synth` and the standalone `dp_wfm_source_to_synth`), so the two cannot drift on how a dsss stream is configured. Selects on `symbol_rate`: 0 → the burst form (`dp_wfm_synth_set_dsss_chips`); &gt; 0 → the continuous form (`dp_wfm_synth_set_dsss_cont`) with `chips_per_symbol = (fs/sps)/symbol_rate`, taking the data from the payload when one is supplied (`bits`) and otherwise from the seeded PN, and framing it with the per-frame code-only window (`code_only_symbols` of every `frame_symbols`, dp\_wfm\_synth\_set\_dsss\_window) when one is set. A no-op for a non-dsss source.




**Parameters:**


* `syn` A synth from [**dp\_wfm\_synth\_create()**](wfm__synth__core_8h.md#function-dp_wfm_synth_create) with `wtype == DP_WFM_SYNTH_DSSS`. 
* `src` The source (codes, payload, symbol\_rate, pn config). 
* `fs` Segment sample rate (Hz) — the continuous chip rate is fs/sps. 



**Returns:**

0 on success (or non-dsss no-op); -1 on invalid geometry. 





        

<hr>



### function dp\_wfm\_source\_attach\_frame 

_Attach an unspread source's bit pattern, framed or not._ 
```C++
int dp_wfm_source_attach_frame (
    dp_wfm_synth_state_t * syn,
    const dp_wfm_source_t * src
) 
```



The `type=bits` counterpart of [**dp\_wfm\_source\_attach\_dsss()**](wfm__compose_8h.md#function-dp_wfm_source_attach_dsss), and called from the same two places for the same reason. When the source carries a frame, the pattern handed to `dp_wfm_synth_set_bits()` is `dp_wfm_frame_assemble()` of `[preamble x reps | sync | payload | crc]` rather than the payload alone — so the layout, the CRC's position and its bit order come from the one descriptor that the DSSS path and the receiver already read.


The frame CYCLES, exactly as an unframed pattern does: one descriptor fills whatever length is asked for, which is what turns a one-frame description into a multi-frame record.




**Parameters:**


* `syn` A synth from [**dp\_wfm\_synth\_create()**](wfm__synth__core_8h.md#function-dp_wfm_synth_create) with `wtype == DP_WFM_SYNTH_BITS`. 
* `src` The source (pattern, modulation, and any frame fields). 



**Returns:**

0 on success (or a non-bits/no-pattern no-op); -1 on failure. 





        

<hr>



### function dp\_wfm\_source\_attach\_ofdm 

_Install an_ `ofdm` _source's frame renderer and its data pull on a synth created with type DP\_WFM\_SYNTH\_FRAMES: the PPDU of each frame of the data source, built through_`wlan` _from the source's constellation and code rate (or_`wlan` _),_`window` _,_`mac` _,_`gap` _and the oversampling_`fs / bandwidth` _. A no-op for any other type._
```C++
int dp_wfm_source_attach_ofdm (
    dp_wfm_synth_state_t * syn,
    const dp_wfm_source_t * src,
    double fs,
    uint32_t seed
) 
```



Called by every face's build, as [**dp\_wfm\_source\_attach\_dsss()**](wfm__compose_8h.md#function-dp_wfm_source_attach_dsss) is, so the standalone and the composed source cannot drift. The renderer's configuration, `seed` included, is the state triplet's reject keys.




**Parameters:**


* `syn` The synth. 
* `src` The source; it must pass [**dp\_wfm\_source\_error()**](wfm__compose_8h.md#function-dp_wfm_source_error) and [**dp\_wfm\_ofdm\_fs\_error()**](wfm__compose_8h.md#function-dp_wfm_ofdm_fs_error). 
* `fs` The segment's sample rate (Hz). 
* `seed` The seed the scrambler's per-PPDU draw uses when `scrambler_init` is 0 (the composer's epoch-advanced seed). 



**Returns:**

0 on success or for another type, -1 if a refused source reached here or a build failed.



```C++
dp_wfm_synth_state_t *syn = dp_wfm_synth_create (
    DP_WFM_SYNTH_FRAMES, 20e6, 0.0, 100.0, 0, 1u, 1, 0, 0, 0, 0.0);
// dp_wfm_source_attach_ofdm (syn, &src, 20e6, 1u) installs the renderer
```
 


        

<hr>



### function dp\_wfm\_source\_bandwidth 

_The channel bandwidth of an ofdm source, Hz: its_ `bandwidth` _, or the preset's 20e6 when that is 0 (a C source that skipped the defaults)._
```C++
double dp_wfm_source_bandwidth (
    const dp_wfm_source_t * src
) 
```



A negative value is not repaired here: [**dp\_wfm\_source\_error()**](wfm__compose_8h.md#function-dp_wfm_source_error) refuses it by name.




**Parameters:**


* `src` The source. 



**Returns:**

Hz. 





        

<hr>



### function dp\_wfm\_source\_bits\_refuse\_text 

_Refuse text for a source's bit field: an object takes bits._ 
```C++
size_t dp_wfm_source_bits_refuse_text (
    const char * text,
    uint8_t * out,
    size_t max_out,
    const char ** why
) 
```



A composer source's bit fields (`payload`, `sync`, `acq_code`, `data_code`) take BITS on the Python face  a `uint8` array, bytes or a sequence of 0/1  and module helpers make them from other forms: `field_bits(text)` for the Field grammar, `cvt.hex_to_bin`, `cvt.bytes_to_bin`. A `str` is refused rather than read, so the object has one shape and the Field grammar one door. The text faces (the CLI, a scene) keep reading a Field through [**dp\_wfm\_field\_parse()**](wfm__frame_8h.md#function-dp_wfm_field_parse).


It has the shape of [**dp\_wfm\_field\_bits()**](wfm__frame_8h.md#function-dp_wfm_field_bits) because the binding calls it where that would be called (just-makeit's `coerce_str_fn`), and it always refuses: it returns 0 and sets `why` to its one static reason.




**Parameters:**


* `text` ignored. 
* `out` never written. 
* `max_out` ignored. 
* `why` receives the static reason; may be NULL. 



**Returns:**

0, always.



```C++
const char *why;
size_t      n = dp_wfm_source_bits_refuse_text ("0101", NULL, 0, &why);
// n == 0; why names field_bits()
```
 


        

<hr>



### function dp\_wfm\_source\_code\_rate 

_The code-rate index an ofdm source renders with, never_ `auto` _: the_`get_fn` _behind a Synth's_`code_rate` _, as_[_**dp\_wfm\_source\_constellation()**_](wfm__compose_8h.md#function-dp_wfm_source_constellation) _is for its constellation._
```C++
int dp_wfm_source_code_rate (
    const dp_wfm_source_t * src,
    double fs
) 
```





**Parameters:**


* `src` The source. 
* `fs` Unused; the signature every `get_fn` has. 



**Returns:**

The index (0 for 1/2 ... 3 for 5/6), or the stored value when the rate does not resolve. 





        

<hr>



### function dp\_wfm\_source\_common\_frame 

_The common frame as a description:_ `[preamble x reps | sync | data | crc]` _, built by the ONE function that builds it._
```C++
int dp_wfm_source_common_frame (
    const dp_wfm_source_t * src,
    const dp_wfm_seq_t * sync,
    int crc,
    dp_wfm_frame_desc_t * d
) 
```



Used by the bridge (a scene's or Python's `acq_code` + data, with no sync word and no CRC) and by `wfmgen` for `--sync` and `--crc`, which are sugar for these fields. The preamble is a field for an unspread source and is NOT one for a spread burst: a DSSS preamble is sent unspread outside the description. The description borrows `src`'s and `sync`'s sequences.




**Parameters:**


* `src` the source (its `acq_code`, `acq_reps`, `data`, `data_from_file` and `data_len` are read). 
* `sync` the sync word, or NULL for none. 
* `crc` non-zero appends a CRC-16 over the payload. 
* `d` receives the description. 



**Returns:**

0, or -1 when it does not lay out. 





        

<hr>



### function dp\_wfm\_source\_constellation 

_The constellation index an ofdm source renders with, at_ `fs:` _the_`get_fn` _behind a Synth's_`constellation` _, so it reads the resolved value (the pair_`wlan` _names, or the default's), never_`auto` _._
```C++
int dp_wfm_source_constellation (
    const dp_wfm_source_t * src,
    double fs
) 
```





**Parameters:**


* `src` The source. 
* `fs` Unused: the rate does not change the pair. The signature is the one every `get_fn` has. 



**Returns:**

The index, or the stored value when the rate does not resolve (a source whose build is then refused naming why). 





        

<hr>



### function dp\_wfm\_source\_control\_symbols 

_An ofdm source's control region as it renders: the_ `get_fn` _behind a Synth's_`control_symbols` _._
```C++
int dp_wfm_source_control_symbols (
    const dp_wfm_source_t * src,
    double fs
) 
```



An lte or nr source given 0 reads the standard's region, [**dp\_cellular\_control\_symbols\_default()**](cellular__core_8h.md#function-dp_cellular_control_symbols_default): 2 for LTE, 1 for NR. Any other value, and any other source, reads back as given. 

**Parameters:**


* `src` The source. 
* `fs` Unused; the signature every `get_fn` shares. 



**Returns:**

The control region in OFDM symbols, or the value given. 





        

<hr>



### function dp\_wfm\_source\_crc\_refuse\_text 

_Refuse text for the retired_ `crc=` _: a CRC is a stage of the frame description._
```C++
size_t dp_wfm_source_crc_refuse_text (
    const char * text,
    uint8_t * out,
    size_t max_out,
    const char ** why
) 
```



As [**dp\_wfm\_source\_sync\_refuse\_text**](wfm__compose_8h.md#function-dp_wfm_source_sync_refuse_text), for `crc=`. `crc="none"` is refused too: it would otherwise be a spelling that works forever with no way to retire it.




**Parameters:**


* `text` the str (unused: every str is refused). 
* `out` unused. 
* `max_out` unused. 
* `why` receives the sentence. 



**Returns:**

0. 





        

<hr>



### function dp\_wfm\_source\_create\_snr 

_Resolve a source's (snr, snr\_mode) into the pair to hand to_ `dp_wfm_synth_create()` _._
```C++
double dp_wfm_source_create_snr (
    const dp_wfm_source_t * src,
    double fs,
    double snr,
    int * snr_mode
) 
```



`dp_wfm_synth_create()` runs before a dsss source's codes are attached, so it cannot know the spreading factor its own esno would need. This helper — the one create-time entry point shared by the composer (`dp_wfm_compose_build_synth`) and the standalone-Synth bridge (`dp_wfm_source_to_synth`), so every face agrees to the bit — converts a dsss source's SNR to the over-fs reference (via `dp_wfm_snr_over_fs`; the burst span is `sf = n_data_code`, a continuous stream uses `fs/symbol_rate`) and returns `snr_mode=fs`. A framed `bpsk`/`qpsk`/`pn` is referred the same way, because its synth is created as BITS ([**dp\_wfm\_source\_synth\_type()**](wfm__compose_8h.md#function-dp_wfm_source_synth_type)), and so is a `bits` source that carries QPSK at an Eb/N0. Every other source passes through unchanged.




**Parameters:**


* `src` The source (supplies type/sps/snr\_mode/n\_data\_code/ symbol\_rate). 
* `fs` Segment sample rate (Hz) — needed for a continuous dsss source's `fs/symbol_rate` span; ignored otherwise. 
* `snr` The declared SNR in dB, already ranged-resolved. 
* `snr_mode` Receives the snr\_mode for create. 



**Returns:**

The SNR in dB for create. 





        

<hr>



### function dp\_wfm\_source\_data\_bits 

_As_ [_**dp\_wfm\_source\_acq\_code\_bits()**_](wfm__compose_8h.md#function-dp_wfm_source_acq_code_bits) _, for_`data` _._
```C++
size_t dp_wfm_source_data_bits (
    const dp_wfm_source_t * src,
    double fs,
    uint8_t * out,
    size_t max
) 
```





**Parameters:**


* `src` The source. 
* `fs` Unused. 
* `out` Receives the bits, or NULL to count. 
* `max` Capacity of `out`. 



**Returns:**

The bits the field holds, or 0. 





        

<hr>



### function dp\_wfm\_source\_data\_code\_bits 

_As_ [_**dp\_wfm\_source\_acq\_code\_bits()**_](wfm__compose_8h.md#function-dp_wfm_source_acq_code_bits) _, for_`data_code` _._
```C++
size_t dp_wfm_source_data_code_bits (
    const dp_wfm_source_t * src,
    double fs,
    uint8_t * out,
    size_t max
) 
```





**Parameters:**


* `src` The source. 
* `fs` Unused. 
* `out` Receives the bits, or NULL to count. 
* `max` Capacity of `out`. 



**Returns:**

The bits the field holds, or 0. 





        

<hr>



### function dp\_wfm\_source\_data\_frames 

_Frames a FINITE data source makes,_ `ceil(bits / LEN)` _; 0 for a stream or none. On continuous dsss with no carried description, its bits._
```C++
uint64_t dp_wfm_source_data_frames (
    const dp_wfm_source_t * src
) 
```



Known before the first sample (a file's length from fstat), which is what lets a finite run's length be derived rather than given (§4.6).



```C++
static const uint8_t bits[40] = { 1 };
dp_wfm_source_t src = { .type = DP_WFM_SYNTH_BPSK, .sps = 4 };
src.data      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits,
                             .len = 40 };
src.data_len  = 16;
src.fill      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_DOTTED, .len = 2 };
if (dp_wfm_source_data_frames (&src) != 3) // 40 bits in 16-bit frames
  return 1;
if (dp_wfm_source_data_samples (&src, 1e6, 3) != 3 * 16 * 4) // bpsk
  return 1;
```



A carried `frame` with no data source (`data` / `data_from_file`), on a type that can carry a frame, counts as one frame, sent once.




**Parameters:**


* `src` The source; NULL gives 0. 



**Returns:**

frames (bits, for continuous dsss with no description); 0 for a stream, a source with no data, or a frame with no non-empty data field. 





        

<hr>



### function dp\_wfm\_source\_data\_is\_stream 

_Whether a source's data is a stream:_ `data_from_file` _is_`-` _._
```C++
int dp_wfm_source_data_is_stream (
    const dp_wfm_source_t * src
) 
```



A stream has no length up front and no end to repeat, so a scene refuses it with `repeat`, `continuous` or `repeats > 1`, Plan refuses it, and a segment carrying one runs until it ends ([**dp\_wfm\_scene\_error()**](wfm__compose_8h.md#function-dp_wfm_scene_error)).




**Parameters:**


* `src` The source; NULL reads as not a stream. 



**Returns:**

1 when `data_from_file` is exactly `"-"`, else 0. 





        

<hr>



### function dp\_wfm\_source\_data\_samples 

_Samples the first_ `frames` _frames of a source's data occupy; 0 with no data._
```C++
uint64_t dp_wfm_source_data_samples (
    const dp_wfm_source_t * src,
    double fs,
    uint64_t frames
) 
```



The one length a run with a data source is measured in: a finite run is this over [**dp\_wfm\_source\_data\_frames()**](wfm__compose_8h.md#function-dp_wfm_source_data_frames), and a stream ends at this over the frames it sent.



* **A frame** (bits, bpsk/qpsk/pn): its output bits at the mapping's bits per symbol (rounded up), times `sps`, per frame.
* **A dsss burst**: its chips times `sps` (samples per chip), per burst.
* **Continuous dsss**: a frame is the carried description's bits, and with no description one data bit. Each bit is one data symbol, and the run is every chip up to the symbol after the last of them, at `fs / sps / symbol_rate` chips per symbol  not a whole number, so not a product  times `sps`. Every symbol carries data unless a code-only window is set; then the data pauses through each frame's first `code_only_symbols`, and the run counts every window before the last data symbol (not one after it).






**Parameters:**


* `src` the source. 
* `fs` the segment's sample rate (only continuous dsss reads it). 
* `frames` frames (data bits, for continuous dsss with no description) sent. 



**Returns:**

samples, in the segment's sample clock; 0 for a NULL source, a source with no data source and no carried frame, a frame that does not lay out, or a continuous dsss source under one chip per symbol. 





        

<hr>



### function dp\_wfm\_source\_dsss\_cps 

_Chips per data symbol of a CONTINUOUS dsss source at_ `fs` _._
```C++
double dp_wfm_source_dsss_cps (
    const dp_wfm_source_t * src,
    double fs
) 
```



`sps` is samples per CHIP for dsss, so the chip rate is `fs / sps`, and the data clock is `symbol_rate`: their ratio, non-integer in general, which is the asynchronicity. It is the number the builder hands [**dp\_wfm\_synth\_set\_dsss\_cont()**](wfm__synth__core_8h.md#function-dp_wfm_synth_set_dsss_cont), and the one [**dp\_wfm\_scene\_error()**](wfm__compose_8h.md#function-dp_wfm_scene_error) holds to `>= 1`  so the rule and the synth read the same value.




**Parameters:**


* `src` the source. 
* `fs` its segment's sample rate, in Hz. 



**Returns:**

chips per data symbol, or 0 for a source that is not continuous dsss (or has no `sps`).



```C++
dp_wfm_source_t s = { .type = DP_WFM_SYNTH_DSSS, .sps = 2,
                   .symbol_rate = 1000.0 };
if (dp_wfm_source_dsss_cps (&s, 1e6) != 500.0)   // 500 chips per symbol
  return 1;
```
 


        

<hr>



### function dp\_wfm\_source\_dsss\_nchips 

_Chips one DSSS BURST from this source occupies, description and all._ 
```C++
size_t dp_wfm_source_dsss_nchips (
    const dp_wfm_source_t * src
) 
```



What sizes a lone dsss segment's intrinsic on-time. It reads the same description the burst is assembled from, so a stage that lengthens the frame  a rate-1/2 inner code doubles it  lengthens the segment by the same arithmetic instead of by a second copy of it.




**Parameters:**


* `src` the source. 



**Returns:**

burst chips, or 0 for a non-dsss source, a CONTINUOUS dsss source (which has no intrinsic length), or an empty/refused geometry. 





        

<hr>



### function dp\_wfm\_source\_error 

_NULL when this source can be built; else why not, as a sentence._ 
```C++
const char * dp_wfm_source_error (
    const dp_wfm_source_t * src
) 
```



The question every face asks before it builds  the wfmgen CLI, a scene read by [**dp\_wfm\_compose\_from\_json\_why()**](wfm__compose_8h.md#function-dp_wfm_compose_from_json_why), the standalone `Synth` through [**dp\_wfm\_source\_to\_synth()**](wfm__compose__bridge_8h.md#function-dp_wfm_source_to_synth) and the composer through [**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create)  so all four refuse the same sources for the same reason. It checks the source's own parameters, then asks [**dp\_wfm\_source\_frame\_error()**](wfm__compose_8h.md#function-dp_wfm_source_frame_error) about its frame:



* `pn_poly` must fit the `pn_length`-bit register ([**dp\_pn\_fits\_register()**](pn__core_8h.md#function-dp_pn_fits_register)). The generator masks a wider one, silently, so `pn_poly = 0x40` on a 5-bit register is a register with no feedback: the seed, then zeros, a constant waveform that still looks like a PN source (doppler#1636). 0 selects the maximal-length polynomial and always fits.
* No two members the surface table declares exclusive may both be set (`DP_WFM_SURFACE_EXCLUSIVE`, [**wfm\_surface.h**](wfm__surface_8h.md)): a carried `frame` is the whole frame, so a `payload` beside it would be dropped (doppler#1683). The CLI and a scene refuse the same pair first, naming their own spelling.
* A dsss source has the codes it needs (doppler#1696): a burst whose frame has bits to spread needs `data_code` (dp\_wfm\_why\_dsss\_frame\_no\_data\_code), a burst needs a preamble or a frame (dp\_wfm\_why\_dsss\_empty), and a continuous stream needs `data_code` (dp\_wfm\_why\_dsss\_cont\_no\_data\_code). A preamble alone is a valid burst: an acquisition stimulus.




A rule that needs the segment's sample rate is not here  a source does not carry it  but in [**dp\_wfm\_scene\_error()**](wfm__compose_8h.md#function-dp_wfm_scene_error), which asks this first.




**Parameters:**


* `src` The source. 



**Returns:**

NULL if there is nothing wrong, else a static message.



```C++
dp_wfm_source_t s = { .type = DP_WFM_SYNTH_PN, .sps = 1, .pn_length = 5,
                   .pn_poly = 0x40 };
dp_wfm_source_error (&s);   // "pn_poly has a bit above ..."
s.pn_poly = 0x12;
dp_wfm_source_error (&s);   // NULL: x^5 + x^2 + 1 fits
```
 


        

<hr>



### function dp\_wfm\_source\_fill\_bits 

_As_ [_**dp\_wfm\_source\_acq\_code\_bits()**_](wfm__compose_8h.md#function-dp_wfm_source_acq_code_bits) _, for_`fill` _._
```C++
size_t dp_wfm_source_fill_bits (
    const dp_wfm_source_t * src,
    double fs,
    uint8_t * out,
    size_t max
) 
```





**Parameters:**


* `src` The source. 
* `fs` Unused. 
* `out` Receives the bits, or NULL to count. 
* `max` Capacity of `out`. 



**Returns:**

The bits the field holds, or 0. 





        

<hr>



### function dp\_wfm\_source\_frame\_error 

_NULL when this source's frame fields can be honoured; else why not._ 
```C++
const char * dp_wfm_source_frame_error (
    const dp_wfm_source_t * src
) 
```



ONE rule, asked by all three faces — the wfmgen CLI before it generates, the standalone `Synth` through `dp_wfm_source_to_synth`, and the composer through `dp_wfm_compose_create` — because the alternative is what shipped: the flags were accepted, stored and readable back on every face, and applied on none of them, so a caller who asked for a framed waveform silently got an unframed one.


A frame needs a payload. `type=bits` and the PN-sourced `bpsk`/`qpsk`/`pn` carry one when a payload is given (literal or generated, gh-762); the latter are then built as a BITS synth ([**dp\_wfm\_source\_synth\_type()**](wfm__compose_8h.md#function-dp_wfm_source_synth_type)). Types with no bit stream (tone, noise, chirp, symbols) are refused with a reason.




**Parameters:**


* `src` The source. 



**Returns:**

NULL if there is nothing wrong, else a static message. 





        

<hr>



### function dp\_wfm\_source\_fs 

_The rate an ofdm source renders at: its bandwidth when_ `fs` _is the default 1.0, else_`fs` _. The_`fs_get_fn` _behind a Synth's_`fs` _, and the per-source rule_[_**dp\_wfm\_source\_ofdm\_defaults()**_](wfm__compose_8h.md#function-dp_wfm_source_ofdm_defaults) _and_[_**dp\_wfm\_segment\_fs()**_](wfm__compose_8h.md#function-dp_wfm_segment_fs) _apply._
```C++
double dp_wfm_source_fs (
    const dp_wfm_source_t * src,
    double fs
) 
```



1.0 ([**DP\_WFM\_SEGMENT\_FS\_DEFAULT**](wfm__compose_8h.md#define-dp_wfm_segment_fs_default) and [**DP\_WFM\_SYNTH\_FS\_DEFAULT**](wfm__synth__core_8h.md#define-dp_wfm_synth_fs_default)) reads as unset, given on purpose or not. It is never a legal ofdm rate (1.0 / 5e6 is below M = 1), so nothing could render at it. A source of any other type, or ofdm at any other rate, reads `fs`. The rate needs no pair, so a live half pair reads it too.




**Parameters:**


* `src` The source. 
* `fs` The stored sample rate, Hz. 



**Returns:**

The rate the source renders at, Hz.



```C++
#include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS

dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
s.type         = DP_WFM_SYNTH_FRAMES;      // ofdm
printf ("%g\n", dp_wfm_source_fs (&s, 1.0));   // 2e+07
printf ("%g\n", dp_wfm_source_fs (&s, 40e6));  // 4e+07
s.bandwidth = 10e6;
printf ("%g\n", dp_wfm_source_fs (&s, 1.0));   // 1e+07
```
 


        

<hr>



### function dp\_wfm\_source\_has\_frame 

_Non-zero when this source describes a FRAME._ 
```C++
int dp_wfm_source_has_frame (
    const dp_wfm_source_t * src
) 
```



A carried description, a preamble or a data source is what says "framed".


Lengths are tested, never pointers: a carried `frame`, an `acq_code` with non-zero length AND `acq_reps`, a non-empty `data`, or a `data_from_file`.




**Parameters:**


* `src` The source; NULL reads as unframed. 



**Returns:**

1 when the source is framed, 0 otherwise (including NULL). 





        

<hr>



### function dp\_wfm\_source\_mac 

_The MAC mode an ofdm source renders with:_ `auto` _reads_`fcs` _(dp\_wlan\_mac\_resolve()). The_`get_fn` _behind a Synth's_`mac` _._
```C++
int dp_wfm_source_mac (
    const dp_wfm_source_t * src,
    double fs
) 
```





**Parameters:**


* `src` The source. 
* `fs` Unused; the signature every `get_fn` has. 



**Returns:**

A dp\_wlan\_mac\_t value other than DP\_WLAN\_MAC\_AUTO. 





        

<hr>



### function dp\_wfm\_source\_mac\_header\_bits 

_As_ [_**dp\_wfm\_source\_acq\_code\_bits()**_](wfm__compose_8h.md#function-dp_wfm_source_acq_code_bits) _, for_`mac_header` _._
```C++
size_t dp_wfm_source_mac_header_bits (
    const dp_wfm_source_t * src,
    double fs,
    uint8_t * out,
    size_t max
) 
```





**Parameters:**


* `src` The source. 
* `fs` Unused. 
* `out` Receives the bits, or NULL to count. 
* `max` Capacity of `out`. 



**Returns:**

The bits the field holds, or 0. 





        

<hr>



### function dp\_wfm\_source\_ofdm\_defaults 

_An ofdm source with its zero-config defaults filled in, and the rate it renders at: the one place those defaults are decided._ 
```C++
const char * dp_wfm_source_ofdm_defaults (
    const dp_wfm_source_t * src,
    double fs,
    dp_wfm_source_t * out,
    double * fs_out
) 
```



For a source of type ofdm (`DP_WFM_SYNTH_FRAMES`), on a copy:



* **the rate**: with `wlan` 0, a `constellation` and `code_rate` at `auto` become the 36 Mb/s pair ([**DP\_WLAN\_MBPS\_DEFAULT**](wlan__core_8h.md#define-dp_wlan_mbps_default)) by [**dp\_wlan\_rate\_resolve()**](wlan__core_8h.md#function-dp_wlan_rate_resolve), which refuses half a pair and `wlan` beside a given half in its own words. A `wlan` source keeps its pair at `auto`: `wlan` is how it was spelled, and a record writes it alone;
* **the MAC**: `auto` is `fcs` (dp\_wlan\_mac\_resolve());
* **the payload**: a source with neither `data` nor `data_from_file` takes `pn:768:15`, 96 octets of the PN15 m-sequence from the data field's default polynomial and seed, which with the FCS is a 100-octet PSDU;
* **the rate it renders at**: an `fs` at the default, 1.0 ([**DP\_WFM\_SEGMENT\_FS\_DEFAULT**](wfm__compose_8h.md#define-dp_wfm_segment_fs_default), and [**DP\_WFM\_SYNTH\_FS\_DEFAULT**](wfm__synth__core_8h.md#define-dp_wfm_synth_fs_default), which is the same), is read as unset and becomes the source's bandwidth (M = 1). It is a whole multiple of no bandwidth ofdm takes, so no source could render at it. A 1.0 given on purpose is read the same way, and the read-back and the record show the bandwidth.




Any other source is copied unchanged, as is `fs`. The result is resolved: resolving it again changes nothing, so a composer's own segments, which hold it, compose again. The composer, the standalone synth, the scene validator and the record each work on what this returns, so none holds, writes or reads `auto`.




**Parameters:**


* `src` The source as given. 
* `fs` The segment's sample rate, Hz, as given. 
* `out` The resolved copy. It shares `src's` pointers, so it is read, never freed. 
* `fs_out` The rate it renders at. May be NULL. 



**Returns:**

NULL, or the sentence of the refusal, with `out` a plain copy.



```C++
#include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS

dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS, r;
s.type         = DP_WFM_SYNTH_FRAMES;      // ofdm, nothing else given
double fs;
dp_wfm_source_ofdm_defaults (&s, 1.0, &r, &fs);
// r: qam16, 3/4, fcs, pn:768:15; fs: 20e6
```
 


        

<hr>



### function dp\_wfm\_source\_oversample 

_The oversampling_ `M = fs / bandwidth` _of an ofdm source, 1 to_`DP_WLAN_OVERSAMPLE_MAX` _, or 0 with the reason it has none._
```C++
unsigned dp_wfm_source_oversample (
    const dp_wfm_source_t * src,
    double fs,
    const char ** why
) 
```



The one derivation: [**dp\_wfm\_ofdm\_fs\_error()**](wfm__compose_8h.md#function-dp_wfm_ofdm_fs_error) and the renderer take their geometry from it, and [**dp\_wfm\_source\_window()**](wfm__compose_8h.md#function-dp_wfm_source_window) scales by it. `fs` must be a whole multiple of the bandwidth (the transform is longer, not resampled) and at most 128 times it.




**Parameters:**


* `src` The source. 
* `fs` The segment's sample rate, Hz. 
* `why` Receives the refusal's sentence, or NULL on success; may be NULL. 



**Returns:**

`M`, or 0. 





        

<hr>



### function dp\_wfm\_source\_rate\_why 

_Why a source's rate fields would be refused when it builds, by the build's own resolver, or NULL: the one check every setter of a source's rate and type writes through._ 
```C++
const char * dp_wfm_source_rate_why (
    const dp_wfm_source_t * src
) 
```



Another type has no rate, so it is always NULL. An ofdm source is refused for half a pair, for `wlan` beside a given half, and for a `wlan` no row of Table 17-6 names, each in [**dp\_wlan\_rate\_resolve()**](wlan__core_8h.md#function-dp_wlan_rate_resolve)'s words. A given pair the table lacks, as (qam16, 5/6), reads back as written, so it is not refused here: the build refuses it with "no
SIGNAL RATE bits". `wlan` at a bandwidth other than 20 MHz is refused here too, since it reads only those two fields. The rules that need a sample rate or a data source are the build's, [**dp\_wfm\_source\_error()**](wfm__compose_8h.md#function-dp_wfm_source_error). 

**Parameters:**


* `src` The source. 



**Returns:**

NULL, or a static sentence. 





        

<hr>



### function dp\_wfm\_source\_set\_bandwidth 

_Set a source's_ `bandwidth` _: the_`set_fn` _behind a Synth's and a Segment's_`bandwidth` _._
```C++
const char * dp_wfm_source_set_bandwidth (
    dp_wfm_source_t * src,
    double bandwidth
) 
```



On an ofdm source whose rate is spelled by `wlan`, a bandwidth other than 20 MHz is refused, the struct untouched, with [**dp\_wfm\_source\_rate\_why()**](wfm__compose_8h.md#function-dp_wfm_source_rate_why)'s sentence: `wlan` is the data rate at 20 MHz. Any other value is written, and one the build refuses (not 20e6, 10e6 or 5e6) reads back as written. 

**Parameters:**


* `src` The source. 
* `bandwidth` Hz; 0 is 20e6. 



**Returns:**

NULL after writing, or a static sentence with `src` untouched. 





        

<hr>



### function dp\_wfm\_source\_set\_code\_rate 

_Set an ofdm source's code\_rate so its rate pair stays whole: the_ `set_fn` _behind a Synth's and a Segment's_`code_rate` _, the mirror of_[_**dp\_wfm\_source\_set\_constellation()**_](wfm__compose_8h.md#function-dp_wfm_source_set_constellation) _, whose table is the rule._
```C++
const char * dp_wfm_source_set_code_rate (
    dp_wfm_source_t * src,
    int code_rate
) 
```





**Parameters:**


* `src` The source. 
* `code_rate` The index (0 for 1/2 ... 3 for 5/6), or [**DP\_WLAN\_CODE\_AUTO**](wlan__core_8h.md#define-dp_wlan_code_auto). 



**Returns:**

NULL after writing, or a static sentence with `src` untouched. 





        

<hr>



### function dp\_wfm\_source\_set\_constellation 

_Set an ofdm source's constellation so its rate pair stays whole: the_ `set_fn` _behind a Synth's and a Segment's_`constellation` _._
```C++
const char * dp_wfm_source_set_constellation (
    dp_wfm_source_t * src,
    int constellation
) 
```



An ofdm rate is a pair, constellation and code\_rate, given whole or left at `auto` whole (docs/design/wlan.md, "A live object's pair stays
whole"). A setter writes one half, so on an ofdm source it keeps the pair whole by these rules, the same for both halves ([**dp\_wfm\_source\_set\_code\_rate()**](wfm__compose_8h.md#function-dp_wfm_source_set_code_rate) is the mirror):



|the pair before   |set a half to a value   |set a half to `auto`    |
|-----|-----|-----|
|`auto`, no `wlan`   |the other half is FIXED at the value it read before the write: the default pair's, (qam16, 3/4) at 20 MHz   |stays `auto`    |
|`auto`, rate set by `wlan`   |refused, the struct untouched: "the rate is set by wlan: set wlan to 0 before setting constellation or code\_rate"   |stays `auto`    |
|given   |written; the other half is kept as given   |BOTH halves return to `auto`   |






`auto` is a property of the pair, never of one half: setting either half to `auto` returns both, so no write leaves one half `auto` beside a given other. A given pair the standard's rate table lacks, as (qam16, 5/6), is written: the setter returns NULL, and the source is refused when it builds, by [**dp\_wfm\_source\_error()**](wfm__compose_8h.md#function-dp_wfm_source_error), with "this
constellation and code\_rate have no SIGNAL RATE bits (Table 17-6 lists
eight of the sixteen pairs)". On any other type the value is stored as given, as it reads back.


Every setter, this one, [**dp\_wfm\_source\_set\_code\_rate()**](wfm__compose_8h.md#function-dp_wfm_source_set_code_rate), [**dp\_wfm\_source\_set\_wlan()**](wfm__compose_8h.md#function-dp_wfm_source_set_wlan) and [**dp\_wfm\_source\_set\_type()**](wfm__compose_8h.md#function-dp_wfm_source_set_type), writes only a source that [**dp\_wfm\_source\_rate\_why()**](wfm__compose_8h.md#function-dp_wfm_source_rate_why) accepts, so no write leaves a source that reads as a valid pair and is refused when it builds. A record and `from_json` set every field at once and refuse half a pair when they are read.




**Parameters:**


* `src` The source. 
* `constellation` The index, or [**DP\_WLAN\_CONSTELLATION\_AUTO**](wlan__core_8h.md#define-dp_wlan_constellation_auto). 



**Returns:**

NULL after writing, or a static sentence with `src` untouched.



```C++
#include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS

dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
s.type         = DP_WFM_SYNTH_FRAMES;                    // ofdm
dp_wfm_source_set_constellation (&s, 0);              // bpsk
// s.constellation == 0, s.code_rate == DP_WLAN_CODE_3_4: fixed at its read
```
 


        

<hr>



### function dp\_wfm\_source\_set\_standard 

_Set a source's_ `standard` _: the_`set_fn` _behind a Synth's_`standard` _._
```C++
const char * dp_wfm_source_set_standard (
    dp_wfm_source_t * src,
    int standard
) 
```



Moving an ofdm source from 802.11 to lte or nr returns its `code_rate` to auto: the carrier is uncoded, and the half [**dp\_wfm\_source\_set\_constellation()**](wfm__compose_8h.md#function-dp_wfm_source_set_constellation) fixed to keep the 802.11 pair whole was never the caller's. The constellation stays. Moving back to 802.11 is refused, the struct untouched, when [**dp\_wfm\_source\_rate\_why()**](wfm__compose_8h.md#function-dp_wfm_source_rate_why) refuses the source it would leave, as half a pair. On any other type the value is written. 

**Parameters:**


* `src` The source. 
* `standard` An ofdm\_standard index: 0 auto, 1 lte, 2 nr. 



**Returns:**

NULL after writing, or a static sentence with `src` untouched. 





        

<hr>



### function dp\_wfm\_source\_set\_type 

_Set a source's_ `type` _: the_`set_fn` _behind a Synth's and a Segment's_`type` _._
```C++
const char * dp_wfm_source_set_type (
    dp_wfm_source_t * src,
    int type
) 
```



The rate fields of another type are stored as given, so a source can hold half a pair, or `wlan` beside a pair, until it becomes ofdm. A write to ofdm is refused, the struct untouched, when [**dp\_wfm\_source\_rate\_why()**](wfm__compose_8h.md#function-dp_wfm_source_rate_why) refuses the source it would leave: half a pair ("constellation and code\_rate are one rate: give both, or neither"), `wlan` beside a given pair ("a data rate in Mb/s is a spelling of
constellation and code\_rate: give the rate, or constellation and
code\_rate, not both"), or a `wlan` no row names. A write to any other type is always made. 

**Parameters:**


* `src` The source. 
* `type` A waveform type, DP\_WFM\_SYNTH\_TONE to DP\_WFM\_SYNTH\_FRAMES. 



**Returns:**

NULL after writing, or a static sentence with `src` untouched.



```C++
#include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS

dp_wfm_source_t s  = DP_WFM_SOURCE_DEFAULTS;           // tone
s.constellation = 0;                             // bpsk, stored as given
const char *why = dp_wfm_source_set_type (&s, DP_WFM_SYNTH_FRAMES);
// why names half a pair; s.type is still tone
```
 


        

<hr>



### function dp\_wfm\_source\_set\_wlan 

_Set an ofdm source's_ `wlan` _, the rate's second spelling: the_`set_fn` _behind a Synth's and a Segment's_`wlan` _._
```C++
const char * dp_wfm_source_set_wlan (
    dp_wfm_source_t * src,
    int wlan
) 
```



On an ofdm source whose pair is given, a nonzero `wlan` is refused, the struct untouched: "the rate is set by constellation and code\_rate: set
either to auto (which returns the pair to auto) before setting wlan". It is the mirror of a half set beside `wlan` ([**dp\_wfm\_source\_set\_constellation()**](wfm__compose_8h.md#function-dp_wfm_source_set_constellation)). 0 is always written, and so is any value on another type. On an ofdm source, a `wlan` no row of the table names is refused at the write, the struct untouched, with [**dp\_wfm\_source\_rate\_why()**](wfm__compose_8h.md#function-dp_wfm_source_rate_why)'s sentence. 

**Parameters:**


* `src` The source. 
* `wlan` 0, or a data rate at 20 MHz in Mb/s. 



**Returns:**

NULL after writing, or a static sentence with `src` untouched. 





        

<hr>



### function dp\_wfm\_source\_sync\_refuse\_text 

_Refuse text for the retired_ `sync=` _: a sync word is a field of the frame description._
```C++
size_t dp_wfm_source_sync_refuse_text (
    const char * text,
    uint8_t * out,
    size_t max_out,
    const char ** why
) 
```



The coercion hook of the `sync` tombstone: ANY `str` reaching it is refused, and a non-empty array is refused by [**dp\_wfm\_source\_error**](wfm__compose_8h.md#function-dp_wfm_source_error), so `sync=` fails whatever it is given and the sentence names `frame=`.




**Parameters:**


* `text` the str (unused: every str is refused). 
* `out` unused. 
* `max_out` unused. 
* `why` receives the sentence. 



**Returns:**

0. 





        

<hr>



### function dp\_wfm\_source\_synth\_type 

_The synth type to create this source with._ 
```C++
int dp_wfm_source_synth_type (
    const dp_wfm_source_t * src
) 
```



The source's own type, except for a FRAMED `bpsk`/`qpsk`/`pn`: that one transmits its frame, and the only synth that plays a bit pattern is a `DP_WFM_SYNTH_BITS` one (`dp_wfm_synth_set_bits()` is a no-op on any other), so it is created as BITS and [**dp\_wfm\_source\_attach\_frame()**](wfm__compose_8h.md#function-dp_wfm_source_attach_frame) hands it the frame with the mapping the type names (bpsk for `bpsk`/`pn`, Gray QPSK for `qpsk`). Created with its own type it played the LFSR stream and dropped the frame (doppler#1616).


Asked by both construction faces (`dp_wfm_compose_build_synth` and the standalone `dp_wfm_source_to_synth`) and by [**dp\_wfm\_source\_create\_snr()**](wfm__compose_8h.md#function-dp_wfm_source_create_snr), which refers such a source's SNR to fs so its noise stays in the reference its type names.



```C++
dp_wfm_source_t s = { .type = DP_WFM_SYNTH_BPSK };
int t = dp_wfm_source_synth_type (&s); // unframed: DP_WFM_SYNTH_BPSK
```





**Parameters:**


* `src` The source. 



**Returns:**

A `DP_WFM_SYNTH_*` type. 





        

<hr>



### function dp\_wfm\_source\_to\_synth\_error 

_Why_ [_**dp\_wfm\_source\_to\_synth()**_](wfm__compose__bridge_8h.md#function-dp_wfm_source_to_synth) _refused this source, or NULL._
```C++
const char * dp_wfm_source_to_synth_error (
    const dp_wfm_source_t * src,
    double fs
) 
```



The standalone `Synth`'s reason channel (just-makeit's `bridge_error_fn`, which takes the bridge's own arguments): [**dp\_wfm\_scene\_error()**](wfm__compose_8h.md#function-dp_wfm_scene_error) of a scene of one segment at `fs`, so a refused Synth raises the same sentence as every other face, including a rule that needs the rate. NULL leaves the binding's generic error, for a refusal that is not the source's.




**Parameters:**


* `src` The source. 
* `fs` The sample rate the bridge was given. 



**Returns:**

A static sentence, or NULL.



```C++
dp_wfm_source_t s = { .type = DP_WFM_SYNTH_PN, .sps = 1, .pn_length = 5,
                   .pn_poly = 0x40 };
dp_wfm_source_to_synth_error (&s, 1e6);   // dp_wfm_why_pn_poly
```
 


        

<hr>



### function dp\_wfm\_source\_window 

_The window an ofdm source renders with, in samples at the output rate: the count it holds, or the standard's for an unset one._ 
```C++
size_t dp_wfm_source_window (
    const dp_wfm_source_t * src,
    double fs
) 
```



`DP_WFM_WINDOW_UNSET` gives `2 * fs / bandwidth` (the 100 ns transition, 17.3.2.5, which `dp_wlan_window_resolve` gives `Wlan` at the same oversampling); any other count, `0` included, is returned as it is, so the explicit rectangular window stays. When `fs` is not a whole multiple of the bandwidth, or the multiple is above 128 (`DP_WLAN_OVERSAMPLE_MAX`), there is no oversampling to scale by, and the unset value comes back unchanged for [**dp\_wfm\_ofdm\_fs\_error()**](wfm__compose_8h.md#function-dp_wfm_ofdm_fs_error) to refuse; a count it returns is never above `2 * 128`. A source whose type is not ofdm (`DP_WFM_SYNTH_FRAMES`) and whose window is unset returns `0`: it renders with no window. The one place the default is defined for this face: the renderer, the scene and the record each call it, so none holds an unset window.




**Parameters:**


* `src` The source. 
* `fs` The segment's sample rate, Hz. 



**Returns:**

The count of samples.



```C++
#include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS

dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;   // window unset
printf ("%zu\n", dp_wfm_source_window (&s, 80e6));   // 8: 2 * (80 / 20)
s.window = 0;
printf ("%zu\n", dp_wfm_source_window (&s, 80e6));   // 0: rectangular
```
 


        

<hr>



### function dp\_wfm\_spec\_headroom 

_The top-level_ `headroom` _(dB) from a spec JSON, or 0 if absent._
```C++
double dp_wfm_spec_headroom (
    const char * json
) 
```



Lets `--from-file` reproduce a recorded `--headroom`; the value is a writer gain, so it lives outside the composer state.




**Parameters:**


* `json` The spec text, NUL-terminated. 



**Returns:**

The `headroom` value in dB; 0.0 when the key is absent or the text does not parse as JSON. 





        

<hr>



### function dp\_wfm\_spec\_template\_json 

_A ready-to-edit example spec in the canonical_  _from-file schema._
```C++
char * dp_wfm_spec_template_json (
    void
) 
```



Returns a representative multi-segment template — an inline tone, an RRC-shaped QPSK-from-bits burst with a trailing gap, and a two-source additive `sum` mix — serialised with [**dp\_wfm\_spec\_to\_json()**](wfm__compose_8h.md#function-dp_wfm_spec_to_json), so it is valid by construction and round-trips through [**dp\_wfm\_compose\_from\_json()**](wfm__compose_8h.md#function-dp_wfm_compose_from_json) unchanged. It therefore doubles as a working starting point for `wfmgen --from-file`, not just documentation: dump it, edit the fields, feed it back.




**Returns:**

malloc'd JSON (caller frees), or NULL on allocation failure. 





        

<hr>



### function dp\_wfm\_spec\_to\_json 

_Serialise a spec to a JSON string (for_  _record)._
```C++
char * dp_wfm_spec_to_json (
    const dp_wfm_segment_t * segs,
    size_t n_segs,
    int repeat,
    int continuous,
    int seed_advance,
    double headroom
) 
```



`seed_advance` (a `dp_wfm_seed_advance_t`) and `headroom` (dB of output backoff applied at the writer, not the composer) are each emitted as a top-level field only when non-default, so an unrecorded run and any older spec stay byte-identical. Read `headroom` back with [**dp\_wfm\_spec\_headroom()**](wfm__compose_8h.md#function-dp_wfm_spec_headroom); the parser reads `seed_advance` straight onto the composer.


`seed_advance` is a parameter rather than something read from `segs` because it is a property of the whole stream, like `repeat`/`continuous`. Omitting it is what made a recorded run replay a DIFFERENT waveform (doppler#978): the key was parsed and never written, so the round-trip silently fell back to NONE and every loop after the first came out identical.




**Parameters:**


* `segs` The segments to write (typically [**dp\_wfm\_compose\_segments()**](wfm__compose_8h.md#function-dp_wfm_compose_segments) of a live composer). 
* `n_segs` Number of segments. 
* `repeat` Written as the top-level boolean `repeat`. 
* `continuous` Written as the top-level boolean `continuous`. 
* `seed_advance` A [**dp\_wfm\_seed\_advance\_t**](wfm__compose_8h.md#enum-dp_wfm_seed_advance_t); written as `"noise"` / `"all"`, omitted at NONE or an out-of-range value. 
* `headroom` Output backoff in dB; omitted when exactly 0. 



**Returns:**

malloc'd JSON (caller frees), or NULL on allocation failure. 





        

<hr>



### function dp\_wfm\_synth\_attach\_data 

_Drive a type=bits synth from a frame whose payload is a data source._ 
```C++
int dp_wfm_synth_attach_data (
    dp_wfm_synth_state_t * syn,
    const dp_wfm_frame_desc_t * d,
    const dp_wfm_frame_ops_t * ops,
    dp_wfm_data_src_t * src,
    dp_wfm_data_pacing_t pacing,
    int modulation
) 
```



The pull that replaces the cycle (docs/design/frames.md, "Sending"). Each frame is `d` assembled over the next chunk of `src` (dp\_wfm\_frame\_assemble\_data): the first now, and each one after at the previous frame's last bit, so every stage over the payload covers its own frame's chunk. Under `pacing`, a source with nothing yet sends an idle frame (dp\_wfm\_data\_frame, the one rule). When `src` ends, the synth goes silent and [**dp\_wfm\_synth\_data\_ended()**](wfm__synth__core_8h.md#function-dp_wfm_synth_data_ended) says so.




**Parameters:**


* `syn` a synth created with type=bits. 
* `d` the frame; exactly one field is `data:LEN`, and LEN is the source's. 
* `ops` stage kernels, as [**dp\_wfm\_frame\_assemble()**](wfm__frame_8h.md#function-dp_wfm_frame_assemble); may be NULL. 
* `src` the data source; the synth OWNS it from here, success or not, and frees it with the synth. 
* `pacing` DP\_WFM\_DATA\_PACED for `--realtime`, else DP\_WFM\_DATA\_UNPACED. 
* `modulation` as [**dp\_wfm\_synth\_set\_bits()**](wfm__synth__core_8h.md#function-dp_wfm_synth_set_bits). 



**Returns:**

0, or -1: not a bits synth, no data field in `d`, a frame that does not assemble, or a source that failed its first read.



```C++
dp_wfm_frame_desc_t d;
const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 16 };
dp_wfm_frame_fixed (&d, NULL, 0, NULL, &data, 1);        // [data:16 | crc]
dp_wfm_data_src_t *src = dp_wfm_data_create ("0x0123456789AB", NULL, 16, NULL,
                                          NULL);
dp_wfm_synth_state_t *s
    = dp_wfm_synth_create (DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 8, 7, 0,
                           0, 0.0);
dp_wfm_synth_attach_data (s, &d, NULL, src, DP_WFM_DATA_UNPACED, 1); // bpsk
// three 32-bit frames, each over its own 16-bit chunk, then silence
dp_wfm_synth_destroy (s);                 // frees src too
```
 


        

<hr>



### function dp\_wfm\_synth\_data\_source 

_The data source a synth pulls from (dp\_wfm\_synth\_attach\_data), or NULL: its stats are the run's truth for scoring._ 
```C++
const dp_wfm_data_src_t * dp_wfm_synth_data_source (
    const dp_wfm_synth_state_t * syn
) 
```





**Parameters:**


* `syn` The synth; NULL gives NULL. 



**Returns:**

The source, still owned by the synth (valid until it is destroyed), or NULL when the synth has no data source attached. 





        

<hr>



### function dp\_wfm\_synth\_set\_data\_pacing 

_Pace a synth's data source: DP\_WFM\_DATA\_PACED for_ `--realtime` _._
```C++
void dp_wfm_synth_set_data_pacing (
    dp_wfm_synth_state_t * syn,
    dp_wfm_data_pacing_t pacing
) 
```



A synth attached by [**dp\_wfm\_source\_attach\_frame()**](wfm__compose_8h.md#function-dp_wfm_source_attach_frame) pulls UNPACED  it waits for its data, as `cat` does. A paced caller (the composer under `--realtime`) sets this after the build, so a source with nothing yet sends an idle frame instead (dp\_wfm\_data\_frame, the one rule). A synth with no data source ignores it, and so does a NULL `syn`.




**Parameters:**


* `syn` The synth; NULL, or one with no data source, is a no-op. 
* `pacing` DP\_WFM\_DATA\_PACED to send idle frames while the source has nothing, DP\_WFM\_DATA\_UNPACED to wait for it.


```C++
dp_wfm_synth_state_t *s = dp_wfm_synth_create (
    DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
dp_wfm_synth_set_data_pacing (s, DP_WFM_DATA_PACED); // no source: no-op
dp_wfm_synth_destroy (s);
```
 


        

<hr>
## Public Static Functions Documentation




### function dp\_wfm\_scene\_fs 

_The ONE answer to "what is this stream's sample rate": the_ `fs` _every segment shares, or 0.0 when they differ._
```C++
static inline double dp_wfm_scene_fs (
    const dp_wfm_segment_t * segs,
    size_t n_segs
) 
```



`fs` is per segment, and a scene whose segments differ is legal: no single rate is true of it. 0.0 is the library's "not stated" (a Writer opened at `fs=0.0`, a SigMF document without `core:sample_rate`), so an output asks this and either states the rate it returns or, given 0.0, says nothing  or refuses, if its format cannot say nothing (a BLUE header has one `xdelta`). Every output asks here rather than reading `segs[0].fs`, which is a rate only when they agree (doppler#1733).



```C++
dp_wfm_segment_t s[2] = { { .fs = 6e6 }, { .fs = 6e6 } };
int ok = dp_wfm_scene_fs (s, 2) == 6e6;
s[1].fs = 2e6;
ok = ok && dp_wfm_scene_fs (s, 2) == 0.0 && dp_wfm_scene_fs (s, 0) == 0.0;
return ok ? 0 : 1;
```





**Parameters:**


* `segs` the segments; may be NULL when `n_segs` is 0. 
* `n_segs` their count. 



**Returns:**

the shared fs, or 0.0 when the segments differ or there are none. 





        

<hr>



### function dp\_wfm\_scene\_segments 

[_**dp\_wfm\_compose\_segments()**_](wfm__compose_8h.md#function-dp_wfm_compose_segments) _for a caller that does not link the composer: dispatched through the state's own dp\_wfm\_scene\_ops\_t._
```C++
static inline const dp_wfm_segment_t * dp_wfm_scene_segments (
    const dp_wfm_compose_state_t * scene,
    size_t * n_out
) 
```





**Parameters:**


* `scene` a composer ([**dp\_wfm\_compose\_create()**](wfm__compose_8h.md#function-dp_wfm_compose_create) or a JSON reader). 
* `n_out` receives the segment count. 



**Returns:**

the composer's internal segments, as [**dp\_wfm\_compose\_segments()**](wfm__compose_8h.md#function-dp_wfm_compose_segments). 





        

<hr>
## Macro Definition Documentation





### define DP\_WFM\_NUM\_SAMPLES\_PLAIN 

_A plain segment's on-time when its_ `num_samples` _is 0 and no source sets one: what_`--count` _, a scene and_`Segment` _default to._
```C++
#define DP_WFM_NUM_SAMPLES_PLAIN `((size_t)1024)`
```




<hr>



### define DP\_WFM\_SEGMENT\_FS\_DEFAULT 

_A segment's sample rate when none is given, Hz: 1.0, every frequency normalised. The manifest default of_ `dp_wfm_segment_t.fs` _(_`DP_WFM_SEGMENT_DEFAULTS` _), named so the ofdm rule reads a name: for an ofdm source it reads as unset and becomes the bandwidth (_[_**dp\_wfm\_source\_ofdm\_defaults()**_](wfm__compose_8h.md#function-dp_wfm_source_ofdm_defaults) _). A test holds the two equal._
```C++
#define DP_WFM_SEGMENT_FS_DEFAULT `1.0`
```




<hr>



### define DP\_WFM\_WINDOW\_UNSET 

_The_ `window` _of an ofdm source that nobody set: the 100 ns default,_`2 * fs / bandwidth` _samples._
```C++
#define DP_WFM_WINDOW_UNSET `SIZE_MAX`
```



It is the manifest default of `dp_wfm_source_t.window`, so a source a face builds starts unset, and `0` stays the explicit rectangular window (a C caller that zero-initializes a source gets it). A count of samples is never this large: the range is 0 to `80 * fs / bandwidth`, at most `80 * 128`. [**dp\_wfm\_source\_window()**](wfm__compose_8h.md#function-dp_wfm_source_window) turns it into the count. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_compose.h`

