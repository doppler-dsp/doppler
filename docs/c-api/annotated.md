
# Class List


Here are the classes, structs, unions and interfaces with brief descriptions:

* **struct** [**dp\_RateConverter\_state\_t**](structdp__RateConverter__state__t.md) _Cascade state_  _owns all sub-stage C objects._    
* **struct** [**dp\_acc\_cf64\_state\_t**](structdp__acc__cf64__state__t.md) _AccCf64 state: the single running complex sum._     
* **struct** [**dp\_acc\_f32\_state\_t**](structdp__acc__f32__state__t.md) _AccF32 state: one float running sum._     
* **struct** [**dp\_acc\_q15\_state\_t**](structdp__acc__q15__state__t.md) _AccQ15 state: one 64-bit integer running sum._     
* **struct** [**dp\_acc\_q8\_state\_t**](structdp__acc__q8__state__t.md) _AccQ8 state._     
* **struct** [**dp\_acc\_trace\_state\_t**](structdp__acc__trace__state__t.md) _AccTrace state. Allocate with_ [_**dp\_acc\_trace\_create()**_](acc__trace__core_8h.md#function-dp_acc_trace_create) _._    
* **struct** [**dp\_adc\_state\_t**](structdp__adc__state__t.md) _ADC state._     
* **struct** [**dp\_agc\_state\_t**](structdp__agc__state__t.md) _AGC state._     
* **struct** [**dp\_agc\_tlm\_t**](structdp__agc__tlm__t.md) _Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then a single predicted-not-taken branch. Zeroed in state blobs and preserved across set\_state (DP\_DEFINE\_POD\_STATE\_TLM); telemetry is observation, not DSP state that migrates._     
* **struct** [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) _AsyncDsssPool state._     
* **struct** [**dp\_async\_dsss\_receiver\_extra\_t**](structdp__async__dsss__receiver__extra__t.md) _The receiver's own fields in its state blob, after the envelope and before the children._     
* **struct** [**dp\_async\_dsss\_receiver\_fine\_t**](structdp__async__dsss__receiver__fine__t.md)     
* **struct** [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) _Composed receiver state._     
* **struct** [**dp\_async\_dsss\_receiver\_status\_t**](structdp__async__dsss__receiver__status__t.md) _One consistent picture of what the receiver is doing, by value._     
* **struct** [**dp\_awgn\_state\_t**](structdp__awgn__state__t.md) _AWGN generator state (opaque to callers; use the API)._     
* **struct** [**dp\_bch\_code\_t**](structdp__bch__code__t.md) _A single-error-correcting BCH code, and how it is sent._     
* **struct** [**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) _One code, and whether its decoder corrects._     
* **struct** [**dp\_bch\_t**](structdp__bch__t.md) _A code and the sizes that follow from it._     
* **struct** [**dp\_ber\_align\_t**](structdp__ber__align__t.md) _Where the recovered stream sits against truth, and how sure._     
* **struct** [**dp\_ber\_lock\_window\_t**](structdp__ber__lock__window__t.md) _When a link locked, and whether it then stayed locked._     
* **struct** [**dp\_ber\_loss\_t**](structdp__ber__loss__t.md) _Es/N0 lost against the coherent bound, with its interval._     
* **struct** [**dp\_ber\_meter\_report\_t**](structdp__ber__meter__report__t.md) _An error rate with what is needed to believe it._     
* **struct** [**dp\_ber\_meter\_state\_t**](structdp__ber__meter__state__t.md) _BerMeter state._     
* **struct** [**dp\_boxcar\_state\_t**](structdp__boxcar__state__t.md) _Boxcar moving-average state (cf32)._     
* **struct** [**dp\_burst\_capture\_detection\_t**](structdp__burst__capture__detection__t.md) _One raw detection, as the search reported it._     
* **struct** [**dp\_burst\_capture\_event\_t**](structdp__burst__capture__event__t.md) _One captured burst's event, as_ `events()` _hands it back._    
* **struct** [**dp\_burst\_capture\_pending\_t**](structdp__burst__capture__pending__t.md) _One detection between acquisition and emission._     
* **struct** [**dp\_burst\_capture\_state\_t**](structdp__burst__capture__state__t.md) _BurstCapture state._     
* **struct** [**dp\_burst\_demod\_state\_t**](structdp__burst__demod__state__t.md) _BurstDemod state. Allocate with_ [_**dp\_burst\_demod\_create\_desc()**_](burst__demod__core_8h.md#function-dp_burst_demod_create_desc) _._    
* **struct** [**dp\_burst\_despreader\_state\_t**](structdp__burst__despreader__state__t.md) _BurstDespreader state._     
* **struct** [**dp\_carrier\_acq\_state\_t**](structdp__carrier__acq__state__t.md) _CarrierAcquisition state: owned PSD and detector children, scratch, config and the running detection result._     
* **struct** [**dp\_carrier\_acq\_tlm\_t**](structdp__carrier__acq__tlm__t.md) _Telemetry attachment: a borrowed context and this object's probe ids. NULL ctx (the default) means detached: every probe site is one predicted-not-taken branch per tested block. Not part of the state blob, and kept across reset() and set\_state()._     
* **struct** [**dp\_carrier\_mpsk\_state\_t**](structdp__carrier__mpsk__state__t.md) _M-PSK carrier loop state._     
* **struct** [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md) _NDA M-th-power carrier loop state._     
* **struct** [**dp\_carrier\_nda\_tlm\_t**](structdp__carrier__nda__tlm__t.md) _Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — the probe site is then a single predicted-not-taken branch per block loop. Zeroed in state blobs and preserved across set\_state (DP\_DEFINE\_POD\_STATE\_TLM)._     
* **struct** [**dp\_ccsds\_415\_frame\_cfg\_t**](structdp__ccsds__415__frame__cfg__t.md)     
* **struct** [**dp\_ccsds\_415\_frame\_t**](structdp__ccsds__415__frame__t.md)     
* **struct** [**dp\_ccsds\_415\_point\_t**](structdp__ccsds__415__point__t.md) _The specification point at one carrier and capture rate: what a program needs to build a signal at the point, or to size an object for it. What_ [_**dp\_ccsds\_415\_point()**_](ccsds__415_8h.md#function-dp_ccsds_415_point) _returns._    
* **struct** [**dp\_ccsds\_415\_rx\_t**](structdp__ccsds__415__rx__t.md) _The async DSSS receiver's create arguments at the point, every one but the code: what_ [_**dp\_ccsds\_415\_rx()**_](ccsds__415_8h.md#function-dp_ccsds_415_rx) _fills._    
* **struct** [**dp\_ccsds\_415\_scene\_t**](structdp__ccsds__415__scene__t.md) _The numbers a scene at the point is built from, at one carrier: what_ [_**dp\_ccsds\_415\_scene()**_](ccsds__415_8h.md#function-dp_ccsds_415_scene) _returns._    
* **struct** [**dp\_ccsds\_tm\_frame\_cfg\_t**](structdp__ccsds__tm__frame__cfg__t.md) _Which coding is applied to one Transfer Frame._     
* **struct** [**dp\_ccsds\_tm\_frame\_layout\_t**](structdp__ccsds__tm__frame__layout__t.md) _The shape of one CADU, and what each stage covered._     
* **struct** [**dp\_ccsds\_tm\_frame\_rx\_t**](structdp__ccsds__tm__frame__rx__t.md) _What_ [_**dp\_ccsds\_tm\_frame\_decode**_](ccsds__tm__frame_8h.md#function-dp_ccsds_tm_frame_decode) _found on the way through._    
* **struct** [**dp\_ccsds\_tm\_frame\_span\_t**](structdp__ccsds__tm__frame__span__t.md) _A run of CADU bits, as a half-open range_ `[first, first + n)` _._    
* **struct** [**dp\_ccsds\_tm\_rand\_state\_t**](structdp__ccsds__tm__rand__state__t.md) _A generator part-way through a run._     
* **struct** [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) _A pseudo-randomiser: a maximal-length generator and its preset._     
* **struct** [**dp\_ccsds\_tm\_rs\_block\_rx\_t**](structdp__ccsds__tm__rs__block__rx__t.md) _What_ [_**dp\_ccsds\_tm\_rs\_decode\_block**_](ccsds__tm__rs_8h.md#function-dp_ccsds_tm_rs_decode_block) _found in one codeblock._    
* **struct** [**dp\_cellular\_state\_t**](structdp__cellular__state__t.md) _Downlink state: the configuration, the layout it built, and what follows from them. Every field is set by_ [_**dp\_cellular\_create()**_](cellular__core_8h.md#function-dp_cellular_create) _and read-only after._    
* **struct** [**dp\_chunk\_t**](structdp__chunk__t.md) _Reassembly geometry, present only when_ [_**DP\_FLAG\_CHUNKED**_](group__wire.md#define-dp_flag_chunked) _._    
* **struct** [**dp\_cic\_state\_t**](structdp__cic__state__t.md) _CIC filter state._     
* **struct** [**dp\_conv\_code\_t**](structdp__conv__code__t.md) _A rate-1/n convolutional code._     
* **struct** [**dp\_conv\_enc\_state\_t**](structdp__conv__enc__state__t.md) _A code and the register encoding it, together._     
* **struct** [**dp\_conv\_enc\_t**](structdp__conv__enc__t.md) _Encoder state: the shift register, and nothing else._     
* **struct** [**dp\_correlator\_fold\_t**](structdp__correlator__fold__t.md) _A C reducer: called once per map, in h order, by_ [_**dp\_correlator\_execute\_fold()**_](correlator__core_8h.md#function-dp_correlator_execute_fold) _._    
* **struct** [**dp\_correlator\_handoff\_t**](structdp__correlator__handoff__t.md) _Wire-ready hand-off record built from one_ [_**dp\_correlator\_hit\_t**_](structdp__correlator__hit__t.md) _hit._    
* **struct** [**dp\_correlator\_hit\_t**](structdp__correlator__hit__t.md) _One detection, from any detector or search flavor's_ [_**dp\_correlator\_push()**_](correlator__core_8h.md#function-dp_correlator_push) _._    
* **struct** [**dp\_correlator\_part\_t**](structdp__correlator__part__t.md) _One tile's share of a decided surface (docs/design/acq-surface.md §13): the surface is cut into_ `window_bins` _chunks of whole rows, and the per-cell passes after the fan_ _the magnitude, the CFAR reference, the mask copy, the first pass of the peak list_ _run per chunk into one of these, merged serially in tile order. The merge is bit-identical at any thread count because the chunks never move._    
* **struct** [**dp\_correlator\_search**](structdp__correlator__search.md) _The search flavors' policy: everything the two search constructors add on top of the four layers (docs/design/archive/correlator-step3.md section 7, 3.4b). Held by_ [_**dp\_correlator\_state\_t::search**_](structdp__correlator__state__t.md#variable-search) _, allocated once at create; NULL in every other flavor._    
* **struct** [**dp\_correlator\_shape\_t**](structdp__correlator__shape__t.md) _What the engine knows about the SHAPE of the repeated preamble, beyond its samples (doppler#1470)._     
* **struct** [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) _Correlator state, every flavor._     
* **struct** [**dp\_correlator\_tlm\_t**](structdp__correlator__tlm__t.md) _Telemetry attachment: a borrowed context + this engine's probe ids (docs/design/async-dsss-receiver.md §2.4). NULL ctx (the default) means detached — the one probe site is then a single predicted-not-taken branch per decided dwell. Never in a state blob; preserved across_ [_**dp\_correlator\_set\_state()**_](correlator__core_8h.md#function-dp_correlator_set_state) _like the borrowed code._    
* **struct** [**dp\_costas\_state\_t**](structdp__costas__state__t.md) _Costas loop state._     
* **struct** [**dp\_costas\_tlm\_t**](structdp__costas__tlm__t.md) _Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then a single predicted-not-taken branch per symbol. Zeroed in state blobs and preserved across set\_state (DP\_DEFINE\_POD\_STATE\_TLM)._     
* **struct** [**dp\_crc\_t**](structdp__crc__t.md) _A CRC model: width, polynomial, initial register, output reflection, output XOR and input reflection._     
* **struct** [**dp\_ddc\_extra\_t**](structdp__ddc__extra__t.md) _DDC-specific blob header, written after the envelope and before the LO and RateConverter child blobs._     
* **struct** [**dp\_ddc\_state**](structdp__ddc__state.md) _Ddc state — an LO and the cascade it feeds._     
* **struct** [**dp\_ddcr\_extra\_t**](structdp__ddcr__extra__t.md) _DDCR-level payload that follows the state envelope: the one config value the blob layout depends on, checked on restore._     
* **struct** [**dp\_ddcr\_state**](structdp__ddcr__state.md) _DdcR state — the real-to-complex front end, an LO and a cascade._     
* **struct** [**dp\_delay\_state\_t**](structdp__delay__state__t.md) _Delay state._     
* **struct** [**dp\_despreader\_state\_t**](structdp__despreader__state__t.md) _Despreader state._     
* **struct** [**dp\_det\_onmid\_t**](structdp__det__onmid__t.md) _Block lock sizing for one operating point (see_ [_**dp\_det\_size\_onmid()**_](detection__core_8h.md#function-dp_det_size_onmid) _)._    
* **struct** [**dp\_det\_peak\_pick\_t**](structdp__det__peak__pick__t.md)     
* **struct** [**dp\_det\_peak\_t**](structdp__det__peak__t.md) _One listed peak of a surface: a cell and its value, in the surface's own units (a magnitude on a coherent surface, a power on a non-coherent one). What dp\_det\_peak\_list() (_ [_**correlator\_private.h**_](correlator__private_8h.md) _) returns, and what the acquisition engine keeps per dwell._    
* **struct** [**dp\_det\_rate\_t**](structdp__det__rate__t.md) _A rate from a fixed number of trials, with its interval._     
* **struct** [**dp\_dft\_axis\_t**](structdp__dft__axis__t.md) _One axis of the section: its centre, spacing and bin count._     
* **struct** [**dp\_dll\_state\_t**](structdp__dll__state__t.md) _DLL state._     
* **struct** [**dp\_dll\_tlm\_t**](structdp__dll__tlm__t.md) _Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then a single predicted-not-taken branch per code epoch. Zeroed in state blobs and preserved across set\_state (the hand-written triplet treats it like the borrowed_ `code` _)._    
* **struct** [**dp\_doppler\_channel\_state\_t**](structdp__doppler__channel__state__t.md) _DopplerChannel state._     
* **struct** [**dp\_dsss\_br\_event\_t**](structdp__dsss__br__event__t.md) _One completed burst's event, as_ `events()` _hands it back._    
* **struct** [**dp\_dsss\_burst\_receiver\_state\_t**](structdp__dsss__burst__receiver__state__t.md) _DsssBurstReceiver state._     
* **struct** [**dp\_dsss\_receiver\_extra\_t**](structdp__dsss__receiver__extra__t.md) _Receiver-level payload that follows the state envelope: the routing flag, cached hit estimates, the grid (layout key) and the carrier-carry depth._     
* **struct** [**dp\_dsss\_receiver\_state\_t**](structdp__dsss__receiver__state__t.md) _Composed receiver state._     
* **struct** [**dp\_f32\_to\_i16\_state\_t**](structdp__f32__to__i16__state__t.md) _F32ToI16 state._     
* **struct** [**dp\_f32\_to\_i16u32\_state\_t**](structdp__f32__to__i16u32__state__t.md) _F32ToI16U32 state._     
* **struct** [**dp\_f32\_to\_i16u64\_state\_t**](structdp__f32__to__i16u64__state__t.md) _F32ToI16U64 state._     
* **struct** [**dp\_f32\_to\_i32\_state\_t**](structdp__f32__to__i32__state__t.md) _F32ToI32 state._     
* **struct** [**dp\_f32\_to\_i8\_state\_t**](structdp__f32__to__i8__state__t.md) _F32ToI8 state._     
* **struct** [**dp\_f32\_to\_uq15\_state\_t**](structdp__f32__to__uq15__state__t.md) _F32ToUQ15 state._     
* **struct** [**dp\_farrow\_state\_t**](structdp__farrow__state__t.md) _Farrow interpolator state (4-tap delay line + order)._     
* **struct** [**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md) _2-D FFT engine state: a row and a column 1-D engine plus scratch._     
* **struct** [**dp\_fft\_state**](structdp__fft__state.md) _FFT engine state: two fixed-length pocketfft plans (CF64, CF32) plus a lazily allocated truncation scratch._     
* **struct** [**dp\_fir\_state\_t**](structdp__fir__state__t.md) _Direct-form FIR filter state (opaque to callers; use the API)._     
* **struct** [**dp\_frame\_check\_t**](structdp__frame__check__t.md) _What_ [_**dp\_frame\_check**_](frame__core_8h.md#function-dp_frame_check) _found, summed across the stages it reversed._    
* **struct** [**dp\_frame\_meter\_state\_t**](structdp__frame__meter__state__t.md) _Frame-outcome accumulator. Allocate with_ [_**dp\_frame\_meter\_create()**_](frame__meter__core_8h.md#function-dp_frame_meter_create) _._    
* **struct** [**dp\_frame\_reader\_row\_t**](structdp__frame__reader__row__t.md) _One frame given out by_ [_**dp\_frame\_reader\_push()**_](frame__reader__core_8h.md#function-dp_frame_reader_push) _._    
* **struct** [**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md) _Frame reader. Allocate with_ [_**dp\_frame\_reader\_create()**_](frame__reader__core_8h.md#function-dp_frame_reader_create) _._    
* **struct** [**dp\_frame\_state\_t**](structdp__frame__state__t.md) _Frame state._     
* **struct** [**dp\_frame\_truth\_counts\_t**](structdp__frame__truth__counts__t.md) _How the frames came out, and what could not be told._     
* **struct** [**dp\_frame\_truth\_geometry\_t**](structdp__frame__truth__geometry__t.md) _What the part asks of its owner._     
* **struct** [**dp\_frame\_truth\_row\_t**](structdp__frame__truth__row__t.md) _One sent frame, decided._     
* **struct** [**dp\_frame\_truth\_start\_t**](structdp__frame__truth__start__t.md) _A marker that was found, and what its owner made of it._     
* **struct** [**dp\_gold\_state\_t**](structdp__gold__state__t.md) _Gold state._     
* **struct** [**dp\_hbdecim\_q15\_state\_t**](structdp__hbdecim__q15__state__t.md) _HalfbandDecimatorQ15 state: Q15 FIR-branch coefficients, four dual-write int16 delay rings and a one-sample carry._     
* **struct** [**dp\_hbdecim\_state\_t**](structdp__hbdecim__state__t.md) _State of a CF32 halfband 2:1 decimator._     
* **struct** [**dp\_header\_t**](structdp__header__t.md) _Frame metadata carried in every stream message._     
* **struct** [**dp\_i16\_to\_f32\_state\_t**](structdp__i16__to__f32__state__t.md) _I16ToF32 state._     
* **struct** [**dp\_i16u32\_to\_f32\_state\_t**](structdp__i16u32__to__f32__state__t.md) _I16U32ToF32 state._     
* **struct** [**dp\_i16u64\_to\_f32\_state\_t**](structdp__i16u64__to__f32__state__t.md) _I16U64ToF32 state: the precomputed reciprocal scale._     
* **struct** [**dp\_i32\_to\_f32\_state\_t**](structdp__i32__to__f32__state__t.md) _I32ToF32 state._     
* **struct** [**dp\_i8\_to\_f32\_state\_t**](structdp__i8__to__f32__state__t.md) _I8ToF32 state._     
* **struct** [**dp\_imd\_meas\_t**](structdp__imd__meas__t.md) _Two-tone intermodulation result (IMD2/IMD3/TOI)._     
* **struct** [**dp\_imdmeas\_state\_t**](structdp__imdmeas__state__t.md) _IMDMeasure state: owned window, FFT plan and one-sided power scratch._     
* **struct** [**dp\_interleaver\_state\_t**](structdp__interleaver__state__t.md) _A block interleaver's geometry._     
* **struct** [**dp\_interp\_table\_state\_t**](structdp__interp__table__state__t.md) _InterpolatedTable state._     
* **struct** [**dp\_iq16\_t**](structdp__iq16__t.md) _One q15 complex sample: the element the i16 ring's view hands back._     
* **struct** [**dp\_lo\_state\_t**](structdp__lo__state__t.md) _LO state._     
* **struct** [**dp\_lock\_budget\_t**](structdp__lock__budget__t.md) _What the caller will accept. A field of 0 takes its default, so_ `{ .drop = 1e-4 }` _changes one thing._    
* **struct** [**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) _The flags one answer is made of._     
* **struct** [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) _One flag, and what turns its samples into seconds._     
* **struct** [**dp\_lock\_report\_t**](structdp__lock__report__t.md) _What a set of counts gives, for one flag or for several._     
* **struct** [**dp\_lockdet\_rule\_t**](structdp__lockdet__rule__t.md) _A lock detector's RULE: its levels and verify counts, without its running count or decision._     
* **struct** [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) _Lock-detector state (embeddable by value; pointer-free POD)._     
* **struct** [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) _Second-order PI loop filter state (embeddable by value)._     
* **struct** [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) _M-PSK receiver state._     
* **struct** [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) _The receiver's loops: timing, carrier, demapper._     
* **struct** [**dp\_mpsk\_rx\_tlm\_t**](structdp__mpsk__rx__tlm__t.md) _Telemetry attachment for the receiver's own seven probes._     
* **struct** [**dp\_nco\_state\_t**](structdp__nco__state__t.md) _NCO state._     
* **struct** [**dp\_node\_sync\_t**](structdp__node__sync__t.md) _What one alignment hypothesis scored, and what the runner-up did._     
* **struct** [**dp\_npr\_meas\_t**](structdp__npr__meas__t.md) _Noise Power Ratio (notched-noise loading) result._     
* **struct** [**dp\_nprmeas\_state\_t**](structdp__nprmeas__state__t.md) _NPRMeasure state: owned window, FFT plan and one-sided power scratch._     
* **struct** [**dp\_ofdm\_class\_t**](structdp__ofdm__class__t.md) _One kind of OFDM symbol. The arrays are owned by the modulator, copied in by_ [_**dp\_ofdm\_add\_class()**_](ofdm__core_8h.md#function-dp_ofdm_add_class) _and_[_**dp\_ofdm\_add\_fixed()**_](ofdm__core_8h.md#function-dp_ofdm_add_fixed) _._    
* **struct** [**dp\_ofdm\_fixed\_t**](structdp__ofdm__fixed__t.md) _One entry of a class's fixed pattern._     
* **struct** [**dp\_ofdm\_run\_t**](structdp__ofdm__run__t.md) _A run of OFDM symbols of one class._     
* **struct** [**dp\_ofdm\_state\_t**](structdp__ofdm__state__t.md) _Ofdm state: the layout (configuration) and the position in it (state)._     
* **struct** [**dp\_once\_t**](structdp__once__t.md) _The state of one one-time build; start it at_ [_**DP\_ONCE\_INIT**_](dp__once_8h.md#define-dp_once_init) _._    
* **struct** [**dp\_peak\_t**](structdp__peak__t.md) _One spectral peak returned by_ [_**dp\_find\_peaks\_f32()**_](spectral__core_8h.md#function-dp_find_peaks_f32) _._    
* **struct** [**dp\_pf\_shared\_t**](structdp__pf__shared__t.md) _One parallel-for run: the range, the work, and the shared cursor._     
* **struct** [**dp\_pn\_state\_t**](structdp__pn__state__t.md) _PN state._     
* **struct** [**dp\_pool**](structdp__pool.md) _dp\_pool\_t's fields; all internal._     
* **struct** [**dp\_ppe\_performance\_t**](structdp__ppe__performance__t.md) _What one estimate can be expected to do, before it is made._     
* **struct** [**dp\_ppe\_result\_t**](structdp__ppe__result__t.md) _Polynomial-phase estimate (one search)._     
* **struct** [**dp\_ppe\_share\_t**](structdp__ppe__share__t.md)     
* **struct** [**dp\_ppe\_state\_t**](structdp__ppe__state__t.md) _PolynomialPhaseEstimator state (FFT plan + rate grid + scratch)._     
* **struct** [**dp\_psd\_kernel\_t**](structdp__psd__kernel__t.md) _PSD's per-frame kernel: one frame of n samples in, nfft DC-centred power bins out, and their reading against the full-scale reference._     
* **struct** [**dp\_psd\_state\_t**](structdp__psd__state__t.md) _PSD state. Allocate with_ [_**dp\_psd\_create()**_](psd__core_8h.md#function-dp_psd_create) _._    
* **struct** [**dp\_rate\_interval\_t**](structdp__rate__interval__t.md) _A rate with its exact interval. Assert on_ `lo` _, never on_`p_hat` _._    
* **struct** [**dp\_ratesync\_loop\_t**](structdp__ratesync__loop__t.md) _The symbol-timing loop, independent of what feeds it._     
* **struct** [**dp\_ratesync\_state\_t**](structdp__ratesync__state__t.md) _RateSync state: a matched-filter cascade and the timing loop._     
* **struct** [**dp\_ratesync\_tlm\_t**](structdp__ratesync__tlm__t.md) _Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then one predicted-not-taken branch per recovered symbol._     
* **struct** [**dp\_rc\_pre\_t**](structdp__rc__pre__t.md) _The stages ahead of a matched converter's bank as one filter at its input rate: output_ `q` _of the last of them is_`sum_j g[j] x[a q + b - j]` _._    
* **struct** [**dp\_rc\_reader\_t**](structdp__rc__reader__t.md) _What the output model and the eyes read from a matched converter, built once for a group of reads (#3514)._     
* **struct** [**dp\_reader\_t**](structdp__reader__t.md) _Bounds-checked read cursor over a state blob; the mirror of_ [_**dp\_writer\_t**_](structdp__writer__t.md) _with the same sticky-error model (an overrun sets_`err` _, and later reads leave their destination untouched)._    
* **struct** [**dp\_reasm\_stats\_t**](structdp__reasm__stats__t.md) _What reassembling chunked frames has lost on a receiving context._     
* **struct** [**dp\_resamp\_state\_t**](structdp__resamp__state__t.md) _Polyphase resampler state._     
* **struct** [**dp\_rs\_code\_t**](structdp__rs__code__t.md) _A Reed-Solomon code over_ `GF(2^J)` _._    
* **struct** [**dp\_rs\_codec\_state\_t**](structdp__rs__codec__state__t.md) _A code and the tables derived from it._     
* **struct** [**dp\_rs\_t**](structdp__rs__t.md) _A code plus the tables derived from it._     
* **struct** [**dp\_sample\_clock\_t**](structdp__sample__clock__t.md)     
* **struct** [**dp\_search\_extra\_t**](structdp__search__extra__t.md) _Per-object extra header for an engine's cross-call state._     
* **struct** [**dp\_specan\_state\_t**](structdp__specan__state__t.md) _Specan state. Allocate with_ [_**dp\_specan\_create()**_](specan__core_8h.md#function-dp_specan_create) _._    
* **struct** [**dp\_spectrogram\_state\_t**](structdp__spectrogram__state__t.md) _Spectrogram state. Allocate with_ [_**dp\_spectrogram\_create()**_](spectrogram__core_8h.md#function-dp_spectrogram_create) _._    
* **struct** [**dp\_state\_filter\_kalman\_state\_t**](structdp__state__filter__kalman__state__t.md) _A third-order loop whose gains come from a covariance recursion._     
* **struct** [**dp\_state\_filter\_margins\_t**](structdp__state__filter__margins__t.md) _How far a loop is from losing stability, from_ [_**dp\_state\_filter\_loop\_margins()**_](state__filter__core_8h.md#function-dp_state_filter_loop_margins) _._    
* **struct** [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) _Third-order tracking-loop filter state (embeddable by value)._     
* **struct** [**dp\_state\_hdr\_t**](structdp__state__hdr__t.md) _Common 16-byte envelope at the head of every state blob._     
* **struct** [**dp\_symsync\_state\_t**](structdp__symsync__state__t.md) _SymbolSync state._     
* **struct** [**dp\_symsync\_tlm\_t**](structdp__symsync__tlm__t.md) _Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then a single predicted-not-taken branch per recovered symbol. Zeroed in state blobs and preserved across set\_state (DP\_DEFINE\_POD\_STATE\_TLM)._     
* **struct** [**dp\_syncword\_hit\_t**](structdp__syncword__hit__t.md) _Where a marker was found, and in which polarity._     
* **struct** [**dp\_syncword\_result\_t**](structdp__syncword__result__t.md) _What_ [_**dp\_syncword\_find**_](syncword__core_8h.md#function-dp_syncword_find) _found._    
* **struct** [**dp\_syncword\_state\_t**](structdp__syncword__state__t.md) _A searcher for one marker._     
* **struct** [**dp\_time\_stats\_t**](structdp__time__stats__t.md) _Time-domain capture statistics (AC-coupled crest/PAPR)._     
* **struct** [**dp\_timing\_est\_state\_t**](structdp__timing__est__state__t.md) _SymbolTimingEstimator state._     
* **struct** [**dp\_timing\_estimate\_t**](structdp__timing__estimate__t.md) _One feedforward symbol-timing estimate._     
* **struct** [**dp\_tlm**](structdp__tlm.md) _Telemetry context: probe registry + SPSC record ring._     
* **struct** [**dp\_tlm\_enable\_t**](structdp__tlm__enable__t.md) _One enable: its latest event, and the count of its object's input._     
* **struct** [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) _One of an object's events: the enable its probes are on._     
* **struct** [**dp\_tlm\_probe\_t**](structdp__tlm__probe__t.md) _Per-probe registry entry: name, enable, thinning and accounting._     
* **struct** [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) _One telemetry sample: a probe's scalar value at an input sample._     
* **struct** [**dp\_tlm\_stats\_t**](structdp__tlm__stats__t.md) _Context-wide counters, snapshotted together._     
* **struct** [**dp\_tone\_meas\_t**](structdp__tone__meas__t.md) _Single-tone dynamic-measurement bag._     
* **struct** [**dp\_tonemeas\_state\_t**](structdp__tonemeas__state__t.md) _ToneMeasure state: owned window, FFT plan and analysis scratch._     
* **struct** [**dp\_u8\_to\_f32\_state\_t**](structdp__u8__to__f32__state__t.md) _U8ToF32 state._     
* **struct** [**dp\_uq15\_to\_f32\_state\_t**](structdp__uq15__to__f32__state__t.md) _UQ15ToF32 state._     
* **struct** [**dp\_viterbi\_state\_t**](structdp__viterbi__state__t.md) _A streaming maximum-likelihood (Viterbi) decoder._     
* **struct** [**dp\_wfm\_data\_stats\_t**](structdp__wfm__data__stats__t.md) _What a source has done so far: the truth a record carries._     
* **struct** [**dp\_wfm\_draw\_t**](structdp__wfm__draw__t.md) _One rendered source instance: its timing AND the values it was actually rendered with._     
* **struct** [**dp\_wfm\_field\_t**](structdp__wfm__field__t.md) _One field of a frame — a run of bits that appears on the wire._     
* **struct** [**dp\_wfm\_frame\_desc\_layout\_t**](structdp__wfm__frame__desc__layout__t.md) _Where every field and every stage landed._     
* **struct** [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) _A frame as a description: what is on the wire, and what covers it._     
* **struct** [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) _The kernels an assembly runs, and whatever state they carry._     
* **struct** [**dp\_wfm\_frame\_rx\_t**](structdp__wfm__frame__rx__t.md) _What_ [_**dp\_wfm\_frame\_check**_](wfm__frame_8h.md#function-dp_wfm_frame_check) _found, stage by stage._    
* **struct** [**dp\_wfm\_frame\_span\_t**](structdp__wfm__frame__span__t.md) _A run of bits inside the assembled frame,_ `[first, first + n)` _._    
* **struct** [**dp\_wfm\_frame\_stage\_rx\_t**](structdp__wfm__frame__stage__rx__t.md) _What undoing one stage found._     
* **struct** [**dp\_wfm\_keyword\_t**](structdp__wfm__keyword__t.md)     
* **struct** [**dp\_wfm\_reader\_info\_t**](structdp__wfm__reader__info__t.md)     
* **struct** [**dp\_wfm\_scene\_ops**](structdp__wfm__scene__ops.md) _The composer's own entry points, as a table its state starts with._     
* **struct** [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) _One composer segment: one or more sources summed over the same span, then a trailing off-time gap._     
* **struct** [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) _A run of bits, however it is produced._     
* **struct** [**dp\_wfm\_source\_t**](structdp__wfm__source__t.md) _One additive source within a segment: a_ `synth` _config + its level._    
* **struct** [**dp\_wfm\_span\_t**](structdp__wfm__span__t.md) _One rendered segment instance's exact timing: where it lands in the composed stream and how its_ `delay | on | off` _spans divide it._    
* **struct** [**dp\_wfm\_stage\_op\_t**](structdp__wfm__stage__op__t.md) _How one kind of stage actually transforms bits._     
* **struct** [**dp\_wfm\_stage\_t**](structdp__wfm__stage__t.md) _One transform, and — the whole point — the fields it covers._     
* **struct** [**dp\_wfm\_surface\_exclusive\_t**](structdp__wfm__surface__exclusive__t.md)     
* **struct** [**dp\_wfm\_surface\_row\_t**](structdp__wfm__surface__row__t.md)     
* **struct** [**dp\_wfm\_synth\_refill\_state\_t**](structdp__wfm__synth__refill__state__t.md) _A frame source's own state triplet, over its_ `user` _pointer._    
* **struct** [**dp\_wfm\_synth\_state\_t**](structdp__wfm__synth__state__t.md) _Synth state: one streaming waveform source._     
* **struct** [**dp\_wlan\_rate\_t**](structdp__wlan__rate__t.md) _A non-HT rate, by the two columns of Table 17-4 that do not change with the clocking: a constellation and a code rate._     
* **struct** [**dp\_wlan\_signal\_rate\_t**](structdp__wlan__signal__rate__t.md) _A row of_ [_**dp\_wlan\_tables\_t**_](structdp__wlan__tables__t.md) _: Table 17-6 as printed, the data rate and the SIGNAL RATE bits of one pair._    
* **struct** [**dp\_wlan\_state\_t**](structdp__wlan__state__t.md) _A non-HT rate, held with what follows from it._     
* **struct** [**dp\_wlan\_tables\_t**](structdp__wlan__tables__t.md) _What the standard supplies: the Clause 17 literals._     
* **struct** [**dp\_writer\_t**](structdp__writer__t.md) _Bounds-checked write cursor over a caller-owned state blob._     

