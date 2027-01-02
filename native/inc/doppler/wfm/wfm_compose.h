/**
 * @file wfm_compose.h
 * @brief Multi-segment waveform composer (Phase B).
 *
 * Sequences a list of segments — each one a `synth` configuration plus an
 * on-time and a trailing off-time gap — into a single IQ stream, optionally
 * repeating the whole sequence or running forever. The composer owns one
 * `synth` at a time (the active segment) and reuses the Phase-A engine
 * verbatim, so every waveform type / SNR mode / MLS behaviour is identical to
 * the single-waveform path; a one-segment spec is byte-identical to calling
 * `synth` directly.
 *
 * Lifecycle: dp_wfm_compose_create -> dp_wfm_compose_execute* -> dp_wfm_compose_destroy
 *
 * @code
 * dp_wfm_source_t tone = {.type = 0, .freq = 1e5, .snr = 100.0};
 * dp_wfm_source_t qpsk = {.type = 4, .sps = 8, .snr = 9.0};
 * dp_wfm_segment_t segs[2] = {
 *     {.sources = &tone, .n_sources = 1, .fs = 1e6,
 *      .num_samples = 1000, .off_samples = 500},          // tone, then a gap
 *     {.sources = &qpsk, .n_sources = 1, .fs = 1e6,
 *      .num_samples = 4096, .off_samples = 0},            // qpsk
 * };
 * dp_wfm_compose_state_t *c = dp_wfm_compose_create(segs, 2, 0, 0);
 * float _Complex buf[4096];
 * size_t n;
 * while ((n = dp_wfm_compose_execute(c, buf, 4096)) > 0) { ... }
 * dp_wfm_compose_destroy(c);
 * @endcode
 */
#ifndef DP_WFM_COMPOSE_H
#define DP_WFM_COMPOSE_H

#include "doppler/clib_common.h"
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "doppler/wfm/wfm_frame.h" /* dp_wfm_frame_desc_t — a source's frame, described */
#include "doppler/wfm/wfm_data.h" /* a data:LEN payload's source */
#include "doppler/wfm/wfm_stream.h" /* DP_STREAM_BLOCK */
#include "doppler/doppler_channel/doppler_channel_core.h" /* a source's clock Doppler */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Per-field "draw uniformly each repeat" flags (`ranged` bitmask).
 *
 * A scalar field is a constant; a *ranged* field carries a `[lo, hi]` span (the
 * scalar holds `lo`, a companion `*_hi` holds `hi`) and is redrawn uniformly in
 * `[lo, hi]` at the start of every repeat (composer epoch) — so a looped /
 * continuous stream can vary Doppler (`freq`), arrival jitter (`off_samples`),
 * etc. burst-to-burst while staying *reproducible*: the draw is a deterministic
 * hash of the source seed, the epoch, the segment/source index, and the field,
 * so `--record` stores the span (not a drawn value) and `--from-file` replays
 * the same sequence byte-for-byte. Bits 0–3 and 7–8 live on
 * `dp_wfm_source_t.ranged`; bits 4–6 on `dp_wfm_segment_t.ranged`.
 */
enum
{
  DP_WFM_RANGE_FREQ  = 1u << 0, /**< source.freq  → `[freq, freq_hi]` */
  DP_WFM_RANGE_SNR   = 1u << 1, /**< source.snr   → `[snr, snr_hi]`   */
  DP_WFM_RANGE_LEVEL = 1u << 2, /**< source.level → `[level, level_hi]` */
  DP_WFM_RANGE_FEND  = 1u << 3, /**< source.f_end → `[f_end, f_end_hi]` */
  DP_WFM_RANGE_NUM_SAMPLES = 1u << 4, /**< segment.num_samples span         */
  DP_WFM_RANGE_OFF_SAMPLES = 1u << 5, /**< segment.off_samples span         */
  DP_WFM_RANGE_DELAY_SAMPLES = 1u << 6, /**< segment.delay_samples span */
  /* Source again, continuing after the segment bits rather than renumbering
     them: the bit index is the draw's stream selector (dp_wfm_draw_range), so
     moving one would change every drawn value in every existing scene. */
  DP_WFM_RANGE_DOPPLER = 1u << 7, /**< source.doppler → `[lo, doppler_hi]` */
  DP_WFM_RANGE_DOPPLER_RATE = 1u << 8, /**< source.doppler_rate → `[lo, hi]` */
};

/**
 * @brief When a source's Doppler channel restarts.
 *
 * Neither is a superset of the other, so it is declared rather than defaulted
 * into an argument:
 *
 * - `PER_INSTANCE` (default) restarts the geometry for every burst instance,
 *   which is the repeated-trial shape — every burst sees the same pass, and
 *   it composes with the per-instance re-draw of a ranged `doppler`.
 * - `PERSIST` carries one emitter's motion across every REPEAT INSTANCE of
 *   its segment, and across the gaps between them, so burst *k* sees where
 *   the pass has got to. It is the only lifetime under which `doppler_rate`
 *   means anything over a multi-burst scene.
 *
 * The channel is keyed by (segment, source), because that is the only source
 * identity the composer has — a position. So a PERSIST source persists over
 * its own segment's instances; two DIFFERENT segments each get their own
 * pass, even where a reader might call them the same emitter. Sharing one
 * across segments needs a declared source id, which nothing in the scene
 * format carries yet; gh-942 says as much ("no per-source identity that
 * survives it ... the repeats/epoch machinery is where one would hang").
 */
typedef enum
{
  DP_WFM_DOPPLER_PER_INSTANCE = 0, /**< restart per burst instance (default) */
  DP_WFM_DOPPLER_PERSIST = 1, /**< one pass across the segment's instances */
} dp_wfm_doppler_lifetime_t;

/**
 * @brief What a source's `snr` is measured against.
 *
 * The scale a number in dB is quoted on is not a detail a caller can infer,
 * and it changes the noise by 10log10(sps) between `fs` and `esno`. Naming
 * the modes is what lets a downstream write the mode it means instead of a
 * literal whose meaning lives in a comment. Order IS the wire value — the
 * `[[enum]] snr_mode` manifest and `DP_MODE_NAMES[]` in wfm_names.h are held
 * to this by `make lint-wfm-enum-tables`.
 */
typedef enum
{
  DP_WFM_SNR_AUTO = 0, /**< the type's own convention (esno for modulated) */
  DP_WFM_SNR_FS   = 1, /**< against the noise in the WHOLE sampled band    */
  DP_WFM_SNR_EBNO = 2, /**< per information bit                           */
  DP_WFM_SNR_ESNO = 3, /**< per transmitted symbol                        */
} dp_wfm_snr_mode_t;

/**
 * @brief How a `DP_WFM_SYNTH_BITS` source maps its payload to symbols.
 *
 * Order IS the wire value; `DP_BITMOD_NAMES[]` and the `[[enum]] bitmod`
 * manifest are held to this by `make lint-wfm-enum-tables`.
 */
typedef enum
{
  DP_WFM_BITMOD_NONE = 0, /**< the payload is not modulated */
  DP_WFM_BITMOD_BPSK = 1, /**< one bit per +/-1 symbol */
  DP_WFM_BITMOD_QPSK = 2, /**< Gray-coded QPSK, two bits per symbol */
} dp_wfm_bitmod_t;

/**
 * @brief The `window` of an ofdm source that nobody set: the 100 ns
 *        default, `2 * fs / bandwidth` samples.
 *
 * It is the manifest default of `dp_wfm_source_t.window`, so a source a face
 * builds starts unset, and `0` stays the explicit rectangular window (a C
 * caller that zero-initializes a source gets it). A count of samples is never
 * this large: the range is 0 to `80 * fs / bandwidth`, at most
 * `80 * 128`. dp_wfm_source_window() turns it into the count.
 */
#define DP_WFM_WINDOW_UNSET SIZE_MAX

/**
 * @brief A segment's sample rate when none is given, Hz: 1.0, every
 *        frequency normalised. The manifest default of `dp_wfm_segment_t.fs`
 *        (`DP_WFM_SEGMENT_DEFAULTS`), named so the ofdm rule reads a name:
 *        for an ofdm source it reads as unset and becomes the bandwidth
 *        (dp_wfm_source_ofdm_defaults()). A test holds the two equal.
 */
#define DP_WFM_SEGMENT_FS_DEFAULT 1.0

/**
 * @brief One additive source within a segment: a `synth` config + its level.
 *
 * The nine synth fields mirror `dp_wfm_synth_create()` (minus `fs`, which is the
 * segment's — one receiver, one sample rate). `level` is the source's average
 * power in dBFS (≤0); the segment sums its sources, each scaled by
 * `10^(level/20)`.
 *
 * Any of `freq`/`snr`/`level`/`f_end` may be a per-repeat uniform draw: set the
 * matching `DP_WFM_RANGE_*` bit in `ranged`, leave the scalar as `lo`, and put `hi`
 * in the `*_hi` companion (see the `ranged` enum).
 */
typedef struct {
    int type;        /**< Waveform type. tone: complex sinusoid. noise:
                          AWGN. pn: PN sequence (LFSR). bpsk/qpsk: PN-driven
                          modulation. chirp: linear-FM sweep. bits: a
                          caller's bit pattern, with selectable modulation.
                          symbols: a caller's complex constellation stream.
                          dsss: spread spectrum -- a two-code burst
                          (repeated preamble + data-code-spread frame) by
                          default, or a continuous asynchronous stream when
                          symbol_rate is set. */
    double freq;     /**< Carrier or offset frequency in Hz; for chirp, the
                          sweep start. With fs = 1 it is in normalised
                          cycles per sample. Past half of fs, of either
                          sign, it is refused. */
    double snr;      /**< Signal-to-noise ratio in dB, interpreted per
                          snr_mode. 100 or more is clean: no AWGN is added. */
    int snr_mode;    /**< How snr is interpreted. auto: Es/N0 for
                          bpsk/qpsk/dsss, and relative to full scale for
                          tone/noise/pn/chirp/bits/symbols -- bits included,
                          because a bits frame has no symbol rate the engine
                          can infer. fs: dB relative to full scale. ebno:
                          Eb/N0, per bit. esno: Es/N0, per symbol; for a
                          dsss burst the outer data symbol of len(data_code)
                          chips x sps samples, for a continuous dsss stream
                          the fs/symbol_rate samples the async symbol spans. */
    uint32_t seed;   /**< PRNG and LFSR seed for the noise and PN streams.
                          Deterministic: vary it for run-to-run change. For
                          a PN-sourced type it starts the pn_length-bit
                          register, masked: a seed whose low pn_length bits
                          are zero starts the register at 1, as seed 0
                          does. */
    int sps;         /**< Samples per symbol (PSK) or per chip (PN): the
                          oversampling factor. Unused by noise, which
                          records it as 0. */
    int pn_length;   /**< PN LFSR register length in bits, 2 to 64 for the
                          PN-bearing types; the sequence period is
                          2^pn_length - 1. Unused by noise, which records it
                          as 0. */
    uint64_t pn_poly;  /**< PN generator polynomial, in the Galois bit-vector
                            convention; 0 selects a maximal-length (MLS)
                            polynomial for pn_length. It must fit the
                            pn_length-bit register: a bit at or above it is
                            refused, not masked. A polynomial above 2^53
                            does not survive a JSON number, so a scene file
                            needs 0 (auto) for such a register. */
    int lfsr;        /**< PN LFSR realisation. Both give the same period;
                          fibonacci's chips are galois's in reverse order. */
    double level;    /**< Source power in dBFS (<= 0; 0 is unit power).
                          Applies when summed in a Segment or Composer, as a
                          gain of 10^(level/20); a standalone Synth.steps()
                          ignores it. */
    int background;  /**< Mark this source as part of the static background
                          field (0/1). Plan.prepare() folds a contiguous
                          leading run of background sources into ONE
                          pre-summed cache entry instead of caching each
                          separately, so a scene of many fixed emitters
                          costs one buffer rather than hundreds. The
                          composite is overridable as a unit: it takes a
                          single slot in gains/phases/enable and counts as
                          one in n_sources(), so scaling it trims the whole
                          field while its members keep their relative
                          levels. Background sources must come first in the
                          segment (a non-prefix ordering is rejected by
                          prepare, since the fold would no longer reproduce
                          compose bit-for-bit). Ignored by compose() and by
                          standalone Synth.steps(). */
    double f_end;    /**< Chirp end frequency in Hz; ignored by other types. */
    size_t span;     /**< Chirp sweep length in samples: the frequency ramps
                          from freq to f_end over this many samples, then
                          holds at f_end. 0 means the enclosing Segment's
                          num_samples. A standalone chirp (f_end != freq)
                          must declare it, so step(), steps(N) and any
                          chunking of reads produce the same waveform;
                          generating one without it raises. Ignored by
                          non-chirp types. */
    int modulation;  /**< Symbol mapping of a bits pattern. none: the
                          pattern shaped and output as-is (NRZ). bpsk: +/-1
                          symbols. qpsk: Gray-coded symbols from pairs of
                          bits. */
    float _Complex *symbols; /**< For type=symbols: a complex constellation
                                  stream. Each element is the output point
                                  itself, oversampled by sps, cycled, and
                                  RRC-shaped with pulse=rrc, which generalises
                                  any modulation (pi/4-QPSK, QAM, ...). */
    size_t n_symbols;      /**< type=symbols: stream length */
    int pulse;       /**< Pulse shape per symbol or chip, for
                          pn/bpsk/qpsk/bits/symbols/dsss. rect: rectangular,
                          no ISI filtering. rrc: root-raised cosine; see
                          rrc_beta and rrc_span. */
    double rrc_beta; /**< RRC roll-off factor, in (0, 1], when pulse=rrc. */
    int rrc_span;    /**< RRC filter support in symbols when pulse=rrc,
                          ONE-SIDED: the filter has 2*rrc_span*sps + 1 taps,
                          unit energy (sum of h^2 = 1). */
    unsigned
           ranged; /**< DP_WFM_RANGE_{FREQ,SNR,LEVEL,FEND,DOPPLER*} bitmask */
    double freq_hi;  /**< upper bound when DP_WFM_RANGE_FREQ is set */
    double snr_hi;   /**< upper bound when DP_WFM_RANGE_SNR is set */
    double level_hi; /**< upper bound when DP_WFM_RANGE_LEVEL is set */
    double f_end_hi; /**< upper bound when DP_WFM_RANGE_FEND is set */
    /* CLOCK DOPPLER, per source rather than per segment: it is a property of
       one emitter's motion, and two transmitters in a `sum` segment are on
       different geometries. `freq` cannot express it -- an offset moves the
       carrier alone, while Doppler rescales the whole received time base, so
       the symbol and chip rates move with it and a timing loop sees the error
       a carrier-only offset hides.

       Zero `doppler` AND zero `doppler_rate` means no channel is built at
       all, so a scene that does not ask for Doppler renders through exactly
       the code it always did. */
    double doppler;    /**< Clock Doppler in ppm: the received time base is
                            rescaled by 1 + doppler*1e-6, so the symbol and
                            chip rates move with the carrier and a timing
                            loop sees the error a carrier-only `freq` offset
                            hides. Accepts a (lo, hi) tuple drawn uniformly
                            per repeat, like freq/snr. Zero doppler AND zero
                            doppler_rate means no channel is built at all,
                            so a source that does not ask for Doppler
                            renders exactly as it always did. */
    double doppler_rate; /**< Linear ramp on `doppler`, in ppm per second of
                              elapsed stream time. The channel runs through a
                              segment's gaps as well as its on-time -- an
                              emitter does not stop moving because its burst
                              ended -- so this is per second, not per second
                              of on-time. Accepts a (lo, hi) tuple drawn
                              uniformly per repeat. */
    double carrier_hz; /**< RF carrier in Hz that the ppm figures are
                            referred to. It gives the coherent carrier
                            rotation that accompanies the time-base warp; 0
                            warps the clock alone, with no carrier rotation
                            -- a legitimate scene, not an unset field.
                            Independent of doppler/doppler_rate. */
    double doppler_hi;    /**< upper bound when DP_WFM_RANGE_DOPPLER is set */
    double doppler_rate_hi; /**< upper bound when DP_WFM_RANGE_DOPPLER_RATE */
    int doppler_lifetime; /**< How long this source's Doppler channel lives.
                               per_instance: the channel dies with each
                               `repeats` instance, so the geometry restarts
                               -- the repeated-trial shape, which composes
                               with a ranged doppler re-drawn per instance.
                               persist: one continuous pass carries across
                               the segment's gaps and repeat instances,
                               keyed by (segment, source) position -- the
                               only lifetime under which doppler_rate
                               accumulates across a multi-burst scene.
                               compose(), stream() and Plan.prepare() all
                               honour both. */
    /** A frame DESCRIPTION, the whole frame: fields in wire order, and
       stages that each name the span they cover (crc16, rs, randomise,
       interleave, conv, or a kind of your own). It is the only way a source
       says anything but the common frame: a coding stage, a field of the
       caller's own bits at a position of their choosing, a stage covering a
       span they name. `wfmgen --frame FILE`, a scene's
       `frame` key and Python's `frame=` (a FrameDesc or a Frame) all land
       here. When it is set it IS the frame, and an unspread acq_code
       beside it is refused. NULL means the common frame, `[preamble x
       reps | data]`, which `dp_wfm_frame_fixed()` builds from acq_code and
       the data source; a sync word or a CRC is a field or a stage of a
       description, never a flat field.
       A C caller's description is borrowed, exactly as `dp_wfm_seq_t` is
       borrowed elsewhere here, so it must outlive the source. The composer
       and a Python source hold their own copy (`dp_wfm_frame_copy()`), so
       a later change to the FrameDesc does not reach them. On the Python
       face `frame=` is an input: read it back from the composer's JSON
       (its getter is jm's, pending removal: doppler#1694).
       KERNELS stay in C by design. A description names a stage's KIND; the
       code that runs it is a `dp_wfm_frame_ops_t` entry, and a caller adding a
       genuinely new transform (convolutional interleaving, say) writes that
       kernel in C and hands it to `dp_wfm_frame_assemble` directly. */
    const dp_wfm_frame_desc_t *frame;

    /* type=dsss: the two-code burst geometry (dp_wfm_dsss_desc_chips). The
       payload is a data source (`data` / `data_from_file`, below). */
    /* The three sequences a framed source carries. `dp_wfm_seq_t` already
       names "a run of bits, however produced" -- LITERAL plus the generated PN
       / GOLD / DOTTED kinds and their parameters -- so carrying it here is
       what lets a face spell a generated one (gh-762). The literal case is
       `kind = DP_WFM_SEQ_LITERAL`, which is what every one of these was
       before, so today's callers describe exactly what they described.

       OWNERSHIP: a source OWNS its `.bits`. `dp_wfm_seq_t` declares them
       `const uint8_t *` because a frame DESCRIPTOR borrows them, and the
       borrowing consumer is the common one; the owner casts to free. */
    dp_wfm_seq_t acq_code;  /**< The preamble code, sent acq_reps times at the
                              head of the frame (a Field's *REPS on the
                              command line and in a scene) -- the coherent
                              pull-in target BurstDespreader.set_acq and
                              BurstDemod.set_preamble lock to. For type=dsss
                              it is unmodulated chips ahead of the spread
                              frame; for type=bits it is the head of the bit
                              pattern. Setting it is what makes a source
                              FRAMED. */
    size_t acq_reps;   /**< Preamble repetitions: periods of acq_code before
                            the sync word. On the command line and in a
                            scene it is acq_code's *REPS. */
    dp_wfm_seq_t data_code; /**< For type=dsss: the payload spreading code, a
                              second code distinct from acq_code. Every frame
                              bit (sync, payload, crc) is XOR-spread across
                              its full length, so len(data_code) is the
                              spreading factor. */
    /* type=dsss, CONTINUOUS mode: a data-symbol rate independent of the code
       epoch rate selects the continuous form (dp_wfm_synth_set_dsss_cont) over
       the burst form above -- one waveform type, one discriminator, rather
       than a tenth entry in five hand-maintained name tables. 0 = burst.
       The frame fields (acq_code/frame/data) are meaningless when this is
       set and are rejected by the caller rather than silently ignored. */
    double symbol_rate;  /**< For type=dsss: > 0 selects CONTINUOUS
                              asynchronous mode. The spreading code repeats
                              endlessly and data rides on it at this symbol
                              rate (Hz), independent of the code-epoch rate
                              (chips/symbol = fs/sps/symbol_rate,
                              non-integer). No preamble/sync/CRC frame of
                              its own: a carried `frame` is sent over and
                              over. Data comes from the payload when
                              supplied, else a seeded PN a receiver
                              regenerates. Absent/0 =
                              burst. */
    int dsss_code_only;  /**< Continuous dsss data source: 1 = code-only (the
                              pure spreading code, no data modulation); 0 =
                              data-modulated (the payload when supplied, else
                              the seeded PN). Ignored for burst dsss and
                              non-dsss types. */
    /* The data source a frame's payload is drawn from, `data_len` bits per
       frame (docs/design/frames.md; wfm/wfm_data.h is the one
       table of what a source is). It is EITHER `data` (a Field, or a bit
       array in Python) OR `data_from_file` (a file, or `-` for stdin):
       one declaration makes the pair exclusive on every face. */
    dp_wfm_seq_t data;  /**< A frame's payload drawn from a data source: a
    Field
                            on the command line and in a scene, a bit array in
                            Python. The source is split into data_len-bit
                            frames, one chunk per frame, and its last chunk is
                            padded from fill. For type=bits, bpsk/qpsk/pn
                            framed, a dsss burst (one burst per frame), and
                            continuous dsss (one bit per data symbol, or,
                            with a carried frame, one frame after another);
                            not with data_from_file. A type=ofdm source
                            given neither takes pn:768:15, 96 octets of the
                            PN15 m-sequence from its default seed, which with
                            the default mac's FCS is a 100-octet PSDU. */
    size_t data_len;   /**< Bits of the data source per frame: the
                          data:LEN field of the common frame (preamble x
                          reps, sync, data:LEN, crc). 0 takes a finite
                          source whole, as one frame. A carried frame
                          names its own data field, and this is then 0
                          or that field's LEN.
                          Continuous dsss has no common frame, and
                          refuses it unless a frame is carried. */
    dp_wfm_seq_t fill;  /**< The bits that pad a data source's last frame when
                          it does not divide into data_len-bit frames, tiled
                          from their first bit; stdin on a framed source
                          always needs them. Without them such a source is
                          refused before the first sample. A Field on the
                          command line and in a scene, a bit array in
                          Python. Continuous dsss with no carried frame
                          has none to pad, and refuses it. */
    const char *data_from_file; /**< A data source read from a file of packed
                            octets, MSB first, or `-` for stdin, instead of
                            data. Not on the Python face: there a file is
                            cvt.bytes_to_bin of its bytes, passed as data
                            (docs/design/frames.md, "Sending"). Borrowed,
                            so it must outlive the source. */
    dp_wfm_seq_t retired_bits; /**< RETIRED (doppler#1718): nothing reads it
    but
                            the refusal. A payload is drawn from a data
                            source, so bits=, and its aliases payload= and
                            pattern=, are refused naming data=; the CLI and a
                            scene refuse --bits and "payload" the same way. */
    dp_wfm_seq_t retired_sync; /**< RETIRED (doppler#1617): nothing reads it
    but
                            the refusal. The frame-sync word is a field of the
                            frame DESCRIPTION, so sync= is refused naming
                            frame=; the CLI's --sync builds that description
                            for you, and a scene refuses the "sync" key. */
    dp_wfm_seq_t retired_crc; /**< RETIRED (doppler#1617): nothing reads it but
                            the refusal. A CRC is a stage of the frame
                            DESCRIPTION, so crc= is refused naming frame=,
                            whatever its value (crc="none" included); the
                            CLI's --crc builds that description for you, and
                            a scene refuses the "crc" key. */
    dp_wfm_data_stats_t data_sent; /**< What this source's data sent in the
                            composer's latest instance: its frames, the fill
                            bits padding the last, its idle frames, the source
                            bits read and, for data_from_file, the dp_hash64
                            of the octets read. The truth --record and SigMF
                            carry (docs/design/frames.md, "Sending"), kept
                            by the composer, which clears it at create; zero
                            until an instance has sent a frame. Not an input:
                            no face sets it. */
    size_t code_only_symbols; /**< Continuous dsss: pure-code symbols opening
                            each frame of frame_symbols symbols. The data
                            pauses through them and runs on across frames,
                            so a searcher can integrate coherently over the
                            window; once a payload ends, no window is sent.
                            At most frame_symbols, and fewer when a data
                            source is set; 0 with frame_symbols 0 = no
                            window. */
    size_t frame_symbols; /**< Continuous dsss: the frame, in symbols, that
                            code_only_symbols opens; give it with
                            code_only_symbols, or both 0 for no window. The
                            frame runs on the stream's own symbol clock, so
                            its edges land at any chip phase. */
    int wlan; /**< For type=ofdm: the data rate at 20 MHz in Mb/s, as Table
                            17-6 prints it, one of 6, 9, 12, 18, 24, 36, 48,
                            54: a second spelling of constellation and
                            code_rate (--wlan 36 is --constellation qam16
                            --code-rate 3/4). 0 = not given. Refused beside
                            a given constellation or code_rate, at any other
                            bandwidth (where a 10 or 5 MHz source is spelled
                            by its constellation and code_rate), and on any
                            other type. Set on a live ofdm source, it is
                            refused at once beside a given pair (set
                            constellation or code_rate to auto first), when
                            no row of the table names it, and at a
                            bandwidth other than 20 MHz. */
    int constellation; /**< For type=ofdm: the subcarrier constellation. For
                            802.11 (standard auto), one of bpsk, qpsk, qam16,
                            qam64; the pair with code_rate must be a row of the
                            standard's rate table, and is given whole or not at
                            all. auto (the default) is the pair wlan names, or
                            with no wlan the 36 Mb/s pair, qam16 and 3/4 (18 or
                            9 Mb/s at a 10 or 5 MHz bandwidth). For lte or nr,
                            one of qpsk, qam16, qam64, qam256, with no code
                            rate; auto is qam64. In C the index 0 is bpsk, so a
                            zeroed source given standard lte or nr sets
                            constellation, to auto or a name. A Synth reads,
                            and a record holds, the resolved value, never auto.
                            Set on a live ofdm source, the pair stays whole:
                            with code_rate auto, code_rate is fixed at the
                            value it read; auto returns both halves to auto;
                            beside wlan it is refused; a pair the table lacks
                            is written and refused when the source builds
                            (dp_wfm_source_set_constellation). On any other
                            type it reads back what was given, auto unless
                            set. */
    int code_rate; /**< For type=ofdm: the convolutional code rate, one of
                            1/2, 2/3, 3/4, 5/6; given with constellation, or
                            neither is. auto (the default) as for
                            constellation. Set on a live ofdm source, the
                            pair stays whole by constellation's rules,
                            mirrored. On any other type it reads back what
                            was given, auto unless set. */
    int scrambler_init; /**< For type=ofdm: the 7-bit initial state of the data
                            scrambler, 1 to 127. 0 draws a fresh state for each
                            PPDU from seed, so a run is reproducible and a
                            resume re-renders the same PPDU. */
    size_t window; /**< For type=ofdm: the transition window in samples at the
                            output rate, 0 for none. For 802.11, at most 80
                            times fs over bandwidth (the shortest OFDM symbol),
                            and unset (DP_WFM_WINDOW_UNSET, 2**64 - 1) is the
                            100 ns default, 2 * fs / bandwidth samples; for lte
                            or nr, at most the shorter cyclic prefix, 144 n_fft
                            / 2048 samples, and unset is none. A scene or a
                            record written from the source holds the count. A
                            Synth reads that count at its fs: an unset 802.11
                            window reads 2, 4 or 8 at 1, 2 or 4 times the
                            bandwidth, and at an fs with no oversampling
                            DP_WFM_WINDOW_UNSET, 2**64 - 1, which the scene is
                            refused for; an unset lte or nr window reads 0.
                            What is stored, set and written is what was
                            given. */
    int mac; /**< For type=ofdm: how the caller's octets become the PSDU. none:
                            as given. fcs: an MPDU without its FCS, which the
                            PHY appends. data: a header (mac_header) and a
                            body, with the FCS appended. auto (the default) is
                            fcs; a Synth reads, and a record holds, fcs. On any
                            other type it reads back what was given, auto
                            unless set. */
    size_t gap; /**< For type=ofdm: idle samples after each PPDU, at the
                            output rate, filled with noise at the source's
                            noise variance. */
    double bandwidth; /**< For type=ofdm: the channel bandwidth in Hz; 0 is
                            20e6, the default. For 802.11a/g/p/j, 20e6, 10e6 or
                            5e6, and the segment's fs must be an integer
                            multiple of it, at most 128 times it; the multiple
                            is the oversampling M, done by a larger transform.
                            For lte or nr, a row of the standard's table (see
                            standard), and fs is n_fft * 15 kHz: unset, the
                            smallest power-of-two n_fft that holds the carrier
                            (30.72 MHz at 20 MHz). Set on a live ofdm source
                            whose rate wlan spells, a bandwidth other than 20
                            MHz is refused at once. */
    int standard; /**< For type=ofdm: the layout its frames are. auto (the
                            default) is 802.11's PPDUs. lte (TS 36.211) and nr
                            (TS 38.211, 15 kHz, normal prefix) are a continuous
                            downlink carrier, one frame of the data source a 10
                            ms radio frame of data_bits bits
                            (doppler.cellular.Downlink): data_len is that
                            count, and another is refused; constellation is
                            qpsk, qam16, qam64 or qam256, auto qam64; bandwidth
                            picks the resource blocks from the standard's
                            table, LTE 1.4e6, 3e6, 5e6, 10e6, 15e6 or 20e6 (6
                            to 100), NR 5e6, 7e6, 10e6 and every 5e6 to 50e6
                            (25 to 270); fs is n_fft * 15 kHz, n_fft a multiple
                            of 128 holding them, and unset it is the smallest
                            power of two that does (30.72 MHz at 20 MHz);
                            window unset is none. Refused beside wlan, a
                            code_rate other than 1/2, scrambler_init, a mac
                            other than none, mac_header, gap and bpsk:
                            code_rate 1/2 and mac none are 0, which a C source
                            that skipped the defaults holds, so they read as
                            not given, and a record omits them. With no data
                            source it sends one radio frame of the PN15
                            m-sequence. Set on a live ofdm source, moving to
                            lte or nr returns code_rate to auto (the carrier is
                            uncoded), and moving back to auto is refused while
                            the constellation is given without a code_rate
                            (dp_wfm_source_set_standard). */
    int cell_id; /**< For type=ofdm with standard lte or nr: N_ID^cell,
                            LTE 0 to 503, NR 0 to 1007; it selects the
                            reference signal and the primary sync signal's
                            root. Refused on any other source but 0. */
    int control_symbols; /**< For type=ofdm with standard lte or nr: OFDM
                            symbols of control region at the start of each
                            subframe (LTE) or slot (NR), 1 to 3, or 2 to 4 for
                            LTE at 10 resource blocks or fewer (TS 36.211 Table
                            6.7-1), carried as QPSK stand-ins; 0 (the default)
                            is LTE's 2 or NR's 1. A Synth reads, and a record
                            holds, the resolved value, never 0. Refused on any
                            other source but 0. */
    dp_wfm_seq_t mac_header; /**< For type=ofdm with mac=data: the MAC header, 24 or
                            30 octets (a data frame's header). A Field of whole
                            octets on the command line and in a scene, where a
                            hex Field such as 0x08020000 is the octets it
                            spells; a bit array in Python, 8 bits per octet,
                            each octet's first bit the most significant
                            (bytes.fromhex is not accepted:
                            np.unpackbits(np.frombuffer(octets, np.uint8))
                            makes the bits). The PHY appends the frame's octets
                            (the data source) and the FCS. Refused with mac
                            none or fcs, and without it for mac data. */
} dp_wfm_source_t;

/**
 * @brief One composer segment: one or more sources summed over the same span,
 * then a trailing off-time gap.
 *
 * A 1-source segment is byte-identical to driving that source's `synth`
 * directly. `num_samples` is the on-time; `off_samples` is a trailing gap of
 * zeros. Durations in seconds are `round(duration * fs)` — the caller resolves.
 */
typedef struct {
    dp_wfm_source_t *sources; /**< n_sources sources summed at the same time */
    size_t n_sources;      /**< number of entries in sources */
    double fs;           /**< Sample rate in Hz, one per segment and shared by
                            all its sources. At the default 1.0 every frequency
                            is normalised (cycles per sample); state it
                            whenever a scene is in real Hz. A segment with a
                            type=ofdm source reads the default 1.0 as unset and
                            takes that source's bandwidth (20e6 unless given),
                            which it then reads back and a record holds; ofdm
                            sources that differ in bandwidth leave it no one
                            rate, read back the 1.0 given and are refused. */
    size_t num_samples;  /**< Segment on-time in samples, before the
                              trailing gap: 0 derives it from the sources,
                              or 1024 when they set none. A finite data
                              source sets its frames, a lone dsss burst one
                              burst, and a stream runs to its end. A count beside a finite
                              data source or a lone dsss burst is refused
                              unless it is the length they set, which is
                              what a Composer's segments read back; give
                              repeats for more. */
    size_t off_samples;  /**< Trailing gap after the on-time, in samples. It
                              carries the noise floor or hard zeros, per
                              gap_noise. */
    unsigned ranged;     /**< DP_WFM_RANGE_{NUM,OFF}_SAMPLES bitmask */
    size_t num_samples_hi; /**< upper bound when DP_WFM_RANGE_NUM_SAMPLES is
                                set */
    size_t off_samples_hi; /**< upper bound when DP_WFM_RANGE_OFF_SAMPLES is
                                set */
    /** Play the segment this many times back-to-back (each instance = delay
       + on-time + trailing gap) before advancing. Ranged fields re-draw and
       the AWGN is fresh per instance; the signal (codes, payload, PN phase)
       stays fixed. 0 and 1 both mean one instance. */
    size_t repeats;
    /** Leading gap before the on-time, in samples: the burst arrives after
       this delay, and the gap carries the noise floor like off_samples.
       Ranged like off_samples and re-drawn per repeats instance, so a (lo,
       hi) delay is per-burst arrival jitter. Use off_samples for
       inter-burst spacing, delay_samples for arrival jitter. */
    size_t delay_samples;
    size_t
        delay_samples_hi; /**< upper bound when DP_WFM_RANGE_DELAY_SAMPLES */
    /** Gap policy for this segment's delay and trailing gap. auto: gaps
       carry the segment's noise floor -- the sources' AWGN keeps running
       while the signal stops (clean scenes still get exact-zero gaps). off:
       gaps are hard zeros. */
    int gap_noise;
} dp_wfm_segment_t;

/**
 * @brief One rendered segment instance's exact timing: where it lands in the
 * composed stream and how its `delay | on | off` spans divide it.
 *
 * Produced by dp_wfm_compose_spans() — the deterministic replay of the ranged
 * draws (same hash, epoch 0), so the reported positions match the rendered
 * capture sample-for-sample without rendering anything. This is the ground
 * truth a detector-scoring pipeline or a SigMF annotation needs: the burst
 * (on-time) of instance k starts at `start + delay` and runs `on` samples.
 */
typedef struct {
    size_t seg;      /**< segment index in the spec */
    size_t instance; /**< repeats instance, 0-based */
    size_t start;    /**< absolute sample index where the instance begins */
    size_t delay;    /**< leading gap length (samples) */
    size_t on;       /**< on-time length (samples) */
    size_t off;      /**< trailing gap length (samples) */
} dp_wfm_span_t;

/**
 * @brief Replay the (epoch 0) instance timeline of a resolved segment list.
 *
 * Walks every segment's `repeats` instances, re-deriving each instance's
 * drawn delay/on/off exactly as the streaming composer will (identical draw
 * hash), and fills `out` with up to `cap` spans in stream order. Returns the
 * TOTAL instance count regardless of `cap` — call once with cap 0 to size,
 * then again with a buffer. Pass the RESOLVED segments (dp_wfm_compose_segments()
 * on a live composer) so intrinsic on-times (dsss) are already folded in.
 *
 * Assumes every segment builds: a segment that fails at render time (invalid
 * burst geometry) degrades to its gaps only, so positions after it would
 * shift relative to this replay.
 *
 * @param segs   Resolved segment array.
 * @param n_segs Segment count.
 * @param out    Span buffer (may be NULL when cap is 0).
 * @param cap    Capacity of out in spans.
 * @return Total number of instances in one pass of the spec.
 */
size_t dp_wfm_compose_spans(const dp_wfm_segment_t *segs, size_t n_segs,
                         dp_wfm_span_t *out, size_t cap);

/**
 * @brief One rendered source instance: its timing AND the values it was
 * actually rendered with.
 *
 * A `dp_wfm_span_t` answers *when*; this answers *when and what*, for one
 * source of one instance. The distinction is not academic. The SigMF
 * sidecar used to build each annotation from two provenances -- timing
 * replayed through dp_wfm_compose_spans(), frequency and SNR read straight off
 * the source struct, which for a ranged field still holds `lo` -- so every
 * annotation of a `--freq 11200:12800 --snr 8:14` scene claimed 11200 Hz and
 * 8 dB beside a sample-accurate start. Measured against the capture itself:
 * up to 1224 Hz and 6.0 dB out (doppler#1086). A 6 dB error is a different
 * operating point, and nothing in the file revealed it.
 *
 * An un-ranged field reports its scalar, so a consumer never branches on the
 * `ranged` bitmask.
 *
 * The spec keeps storing `(lo, hi)`: replay is guaranteed by re-deriving the
 * draw hash, not by recording the draw. "What does this spec permit" and
 * "what did this run do" are different questions and one field cannot answer
 * both -- which is why this is a separate call rather than a resolved spec.
 */
typedef struct {
    size_t seg;      /**< segment index in the spec                        */
    size_t instance; /**< repeats instance, 0-based                        */
    size_t src;      /**< source index within the segment                  */
    size_t start;    /**< absolute sample index where the instance begins  */
    size_t delay;    /**< leading gap length (samples)                     */
    size_t on;       /**< on-time length (samples)                         */
    size_t off;      /**< trailing gap length (samples)                    */
    double freq;     /**< DRAWN carrier / sweep-start offset, Hz           */
    double f_end;    /**< DRAWN sweep-end offset, Hz (chirp)               */
    double snr;      /**< DRAWN SNR, dB, in the source's own snr_mode      */
    double level;    /**< DRAWN level, dB                                  */
    /* Clock Doppler is DRAWN like the four above, so it is reported like
       them. A ranged `doppler` recorded in the spec is a span; what this
       instance actually flew is only ever knowable here. */
    double doppler;      /**< DRAWN clock Doppler, ppm                     */
    double doppler_rate; /**< DRAWN Doppler rate, ppm/s                    */
} dp_wfm_draw_t;

/**
 * @brief Replay the (epoch 0) instance timeline AND its drawn source values.
 *
 * Same size-then-fill protocol as dp_wfm_compose_spans(): call once with `cap`
 * 0 to size, then again with a buffer. Emits one row per SOURCE per
 * instance, in stream order, because that is the granularity a per-source
 * annotation or a scoring pipeline needs. Pass the RESOLVED segments
 * (dp_wfm_compose_segments() on a live composer) so intrinsic on-times are
 * already folded in.
 *
 * The rows are produced by the same dp_wfm_draw_segment()/dp_wfm_draw_source()
 * calls the renderer resolves through, so a field added to the draw reaches
 * both by construction rather than by a reviewer noticing.
 *
 * @param segs   Resolved segment array.
 * @param n_segs Segment count.
 * @param out    Row buffer (may be NULL when cap is 0).
 * @param cap    Capacity of out in rows.
 * @return Total rows in one pass of the spec (sum of n_sources over
 *         instances), regardless of `cap`.
 */
size_t dp_wfm_compose_draws(const dp_wfm_segment_t *segs, size_t n_segs,
                         dp_wfm_draw_t *out, size_t cap);

/**
 * @brief The same rows dp_wfm_compose_draws() reports, as a JSON array.
 *
 * One object per source per instance, in stream order, with the keys named
 * after the `dp_wfm_draw_t` fields. Exists so a binding can hand a caller its
 * GROUND TRUTH without marshalling a struct array itself: a ranged field is
 * only usable if what it drew can be read back, and scoring a receiver
 * against a scene whose `freq` re-draws per instance means scoring against a
 * number the caller does not otherwise have (doppler#1112).
 *
 * Reads through dp_wfm_compose_draws(), so it cannot disagree with the SigMF
 * annotations, which read through it too.
 *
 * @param segs   Resolved segment array (dp_wfm_compose_segments()).
 * @param n_segs Segment count.
 * @return Heap JSON string the caller free()s; never NULL — the allocations
 *         go through the abort-on-OOM helpers. A spec with no rows yields
 *         `[]`.
 *
 * @code
 * size_t n; int rp, ct;
 * const dp_wfm_segment_t *segs = dp_wfm_compose_segments(c, &n, &rp, &ct);
 * char *js = dp_wfm_draws_json(segs, n);
 * puts(js);
 * free(js);
 * @endcode
 */
char *dp_wfm_draws_json(const dp_wfm_segment_t *segs, size_t n_segs);

/**
 * @brief Resolve a segment list's noise model in place (Phase 4b).
 *
 * No-op for 1-source segments (keeps the bundled-synth path byte-identical).
 * For a multi-source segment it sets one shared noise floor (from an explicit
 * DP_WFM_SYNTH_NOISE source, else the first snr-bearing source), cleans the signal
 * sources, and appends a DP_WFM_SYNTH_NOISE source at the floor — so the composer's
 * accumulator just sums. May `realloc` each segment's `sources`. Idempotent.
 *
 * `dp_wfm_compose_create()` calls this on its private copy, so every face (CLI,
 * JSON, Python) resolves identically.
 *
 * A source counts as snr-bearing when its `snr` is below the clean
 * threshold (100 dB). A non-anchor source's `snr` is turned into a `level`
 * of floor + snr dB, and every signal source's `snr` is then set clean so
 * its own synth adds no AWGN. A segment whose sources are all clean, with no
 * explicit noise source, is left alone. On a -1 return the segments may
 * already be partly rewritten.
 *
 * @param[in,out] segs  Segment array, rewritten in place.
 * @param n             Number of segments in @p segs.
 * @return 0 on success; -1 if a non-anchor source over-specifies (snr + level)
 *         or on allocation failure.
 */
int dp_wfm_resolve_noise(dp_wfm_segment_t *segs, size_t n);

/**
 * @brief The source in a segment that sets both `snr` and a `level` where
 *        only one is allowed, or -1 when there is none.
 *
 * One multi-source segment has one noise floor: an explicit noise source
 * sets it, else the first snr-bearing signal source anchors it. Every OTHER
 * snr-bearing source is placed `snr` dB above that floor, so its `level` is
 * derived, and giving it a nonzero `level` too says the same thing twice and
 * could disagree. dp_wfm_resolve_noise() refuses such a segment, and
 * dp_wfm_scene_error() reports it as dp_wfm_why_snr_and_level; both ask THIS
 * function, so they cannot disagree about which scene it is (doppler#2834).
 *
 * @param g  A segment, as the caller built it (before resolve).
 * @return Index into `g->sources` of the first offender, or -1: a lone
 *         source, a segment with no floor (all clean, no explicit noise),
 *         or one where no non-anchor source gives both.
 *
 * @code
 * #include <doppler/wfm/wfm_compose.h>
 * #include <stdio.h>
 *
 * int
 * main (void)
 * {
 *   // A tone beside an explicit noise source: the noise sets the floor, so
 *   // the tone may give its snr OR its level, not both.
 *   dp_wfm_source_t s[2] = {
 *     { .type = DP_WFM_SYNTH_TONE, .snr = 20.0, .level = -6.0 },
 *     { .type = DP_WFM_SYNTH_NOISE, .level = -40.0 },
 *   };
 *   dp_wfm_segment_t g = { .sources = s, .n_sources = 2, .fs = 2e6 };
 *
 *   printf ("both: source %d\n", dp_wfm_segment_snr_and_level (&g)); // 0
 *   puts (dp_wfm_scene_error (&g, 1, 0, 0) == dp_wfm_why_snr_and_level
 *             ? "scene refused with dp_wfm_why_snr_and_level"
 *             : "unexpected");
 *
 *   s[0].level = 0.0; // snr alone
 *   printf ("snr alone: %d\n", dp_wfm_segment_snr_and_level (&g)); // -1
 *   return 0;
 * }
 * @endcode
 */
int dp_wfm_segment_snr_and_level(const dp_wfm_segment_t *g);

/**
 * @brief SNR (dB) referred to fs, from a source's snr/snr_mode/sps/type.
 *
 * The single source of truth for the Es/No, Eb/No, and over-fs conventions
 * (`snr_mode` 0 auto / 1 fs / 2 ebno / 3 esno). `dp_wfm_resolve_noise()` uses it to
 * place the shared noise floor at `level(anchor) − dp_wfm_snr_over_fs(anchor)`, and
 * the Plan stimulus engine reuses it to recompute the floor at an arbitrary
 * swept SNR — so both agree to the bit.
 *
 * For `type=dsss` the symbol is the outer *data* symbol. For a BURST that
 * spans `sf * sps` samples (sf chips, sps samples per chip). For a CONTINUOUS
 * async stream the data clock is independent of the code, so the span is
 * `fs / symbol_rate` samples — passed as @p sym_span (non-integer), which
 * OVERRIDES the `sf·sps` reconstruction when non-zero. `auto` picks esno, and
 * esno/ebno convert as `snr − 10·log10(span)` (BPSK payload, so the two
 * coincide). Every other type ignores `sf` and `sym_span`.
 *
 * @param snr_mode 0 auto, 1 fs, 2 ebno, 3 esno.
 * @param type     A DP_WFM_SYNTH_* waveform type (selects the auto
 *   convention, and the bits per symbol of ebno: 2 for QPSK, else 1. For a
 *   `bits` source that carries QPSK, pass DP_WFM_SYNTH_QPSK with ebno).
 * @param sps      Samples per symbol/chip (≥1; <1 treated as 1).
 * @param sf       Spreading factor — chips per data symbol (burst dsss; ≥1,
 *                 <1 treated as 1).
 * @param sym_span Continuous-dsss symbol span in samples (`fs/symbol_rate`);
 *                 0 = burst/non-dsss, derive from `sf·sps`.
 * @param snr      The declared SNR in dB.
 * @return SNR over fs in dB.
 */
double dp_wfm_snr_over_fs(int snr_mode, int type, int sps, size_t sf,
                       double sym_span, double snr);

/**
 * @brief Resolve a source's (snr, snr_mode) into the pair to hand to
 * `dp_wfm_synth_create()`.
 *
 * `dp_wfm_synth_create()` runs before a dsss source's codes are attached, so it
 * cannot know the spreading factor its own esno would need. This helper — the
 * one create-time entry point shared by the composer (`dp_wfm_compose_build_synth`)
 * and the standalone-Synth bridge (`dp_wfm_source_to_synth`), so every face agrees
 * to the bit — converts a dsss source's SNR to the over-fs reference (via
 * `dp_wfm_snr_over_fs`; the burst span is `sf = n_data_code`, a continuous stream
 * uses `fs/symbol_rate`) and returns `snr_mode=fs`. A framed `bpsk`/`qpsk`/`pn`
 * is referred the same way, because its synth is created as BITS
 * (dp_wfm_source_synth_type()), and so is a `bits` source that carries QPSK at
 * an Eb/N0. Every other source passes through unchanged.
 *
 * @param src      The source (supplies type/sps/snr_mode/n_data_code/
 *                 symbol_rate).
 * @param fs       Segment sample rate (Hz) — needed for a continuous dsss
 *                 source's `fs/symbol_rate` span; ignored otherwise.
 * @param snr      The declared SNR in dB, already ranged-resolved.
 * @param snr_mode Receives the snr_mode for create.
 * @return The SNR in dB for create.
 */
double dp_wfm_source_create_snr (const dp_wfm_source_t *src, double fs,
                                 double snr, int *snr_mode);

/**
 * @brief Attach a dsss source's data to a freshly-created synth.
 *
 * The single dsss-attach path, called by BOTH synth-construction faces
 * (`dp_wfm_compose_build_synth` and the standalone `dp_wfm_source_to_synth`), so the
 * two cannot drift on how a dsss stream is configured. Selects on
 * `symbol_rate`: 0 → the burst form (`dp_wfm_synth_set_dsss_chips`); > 0 → the
 * continuous form (`dp_wfm_synth_set_dsss_cont`) with `chips_per_symbol =
 * (fs/sps)/symbol_rate`, taking the data from the payload when one is supplied
 * (`bits`) and otherwise from the seeded PN, and framing it with the per-frame
 * code-only window (`code_only_symbols` of every `frame_symbols`,
 * dp_wfm_synth_set_dsss_window) when one is set. A no-op for a non-dsss
 * source.
 *
 * @param syn  A synth from dp_wfm_synth_create() with `wtype == DP_WFM_SYNTH_DSSS`.
 * @param src  The source (codes, payload, symbol_rate, pn config).
 * @param fs   Segment sample rate (Hz) — the continuous chip rate is fs/sps.
 * @return 0 on success (or non-dsss no-op); -1 on invalid geometry.
 */
int dp_wfm_source_attach_dsss(dp_wfm_synth_state_t *syn, const dp_wfm_source_t *src,
                           double fs);

/**
 * @brief Non-zero when this source describes a FRAME.
 *
 * A carried description, a preamble or a data source is what says "framed".
 *
 * Lengths are tested, never pointers: a carried `frame`, an `acq_code` with
 * non-zero length AND `acq_reps`, a non-empty `data`, or a `data_from_file`.
 *
 * @param src  The source; NULL reads as unframed.
 * @return 1 when the source is framed, 0 otherwise (including NULL).
 */
int dp_wfm_source_has_frame(const dp_wfm_source_t *src);

/**
 * @brief Chips one DSSS BURST from this source occupies, description and all.
 *
 * What sizes a lone dsss segment's intrinsic on-time. It reads the same
 * description the burst is assembled from, so a stage that lengthens the frame
 * -- a rate-1/2 inner code doubles it -- lengthens the segment by the same
 * arithmetic instead of by a second copy of it.
 *
 * @param src  the source.
 * @return burst chips, or 0 for a non-dsss source, a CONTINUOUS dsss source
 *         (which has no intrinsic length), or an empty/refused geometry.
 */
size_t dp_wfm_source_dsss_nchips(const dp_wfm_source_t *src);

/**
 * @brief Chips per data symbol of a CONTINUOUS dsss source at @p fs.
 *
 * `sps` is samples per CHIP for dsss, so the chip rate is `fs / sps`, and
 * the data clock is `symbol_rate`: their ratio, non-integer in general,
 * which is the asynchronicity. It is the number the builder hands
 * dp_wfm_synth_set_dsss_cont(), and the one dp_wfm_scene_error() holds to
 * `>= 1` -- so the rule and the synth read the same value.
 *
 * @param src  the source.
 * @param fs   its segment's sample rate, in Hz.
 * @return chips per data symbol, or 0 for a source that is not continuous
 *         dsss (or has no `sps`).
 *
 * @code
 * dp_wfm_source_t s = { .type = DP_WFM_SYNTH_DSSS, .sps = 2,
 *                    .symbol_rate = 1000.0 };
 * if (dp_wfm_source_dsss_cps (&s, 1e6) != 500.0)   // 500 chips per symbol
 *   return 1;
 * @endcode
 */
double dp_wfm_source_dsss_cps(const dp_wfm_source_t *src, double fs);

/**
 * @brief NULL when this source's frame fields can be honoured; else why not.
 *
 * ONE rule, asked by all three faces — the wfmgen CLI before it generates, the
 * standalone `Synth` through `dp_wfm_source_to_synth`, and the composer through
 * `dp_wfm_compose_create` — because the alternative is what shipped: the flags
 * were accepted, stored and readable back on every face, and applied on none
 * of them, so a caller who asked for a framed waveform silently got an
 * unframed one.
 *
 * A frame needs a payload. `type=bits` and the PN-sourced `bpsk`/`qpsk`/`pn`
 * carry one when a payload is given (literal or generated, gh-762); the
 * latter are then built as a BITS synth (dp_wfm_source_synth_type()).
 * Types with no bit stream (tone, noise, chirp, symbols) are refused with a
 * reason.
 *
 * @param src  The source.
 * @return NULL if there is nothing wrong, else a static message.
 */
const char *dp_wfm_source_frame_error(const dp_wfm_source_t *src);

/**
 * @brief NULL when this source can be built; else why not, as a sentence.
 *
 * The question every face asks before it builds -- the wfmgen CLI, a scene
 * read by dp_wfm_compose_from_json_why(), the standalone `Synth` through
 * dp_wfm_source_to_synth() and the composer through dp_wfm_compose_create()
 * -- so all four refuse the same sources for the same reason. It checks the
 * source's own parameters, then asks dp_wfm_source_frame_error() about its
 * frame:
 *
 * - `pn_poly` must fit the `pn_length`-bit register (dp_pn_fits_register()).
 *   The generator masks a wider one, silently, so `pn_poly = 0x40` on a
 *   5-bit register is a register with no feedback: the seed, then zeros,
 *   a constant waveform that still looks like a PN source (doppler#1636).
 *   0 selects the maximal-length polynomial and always fits.
 * - No two members the surface table declares exclusive may both be set
 *   (`DP_WFM_SURFACE_EXCLUSIVE`, wfm_surface.h): a carried `frame` is the
 *   whole frame, so a `payload` beside it would be dropped (doppler#1683). The
 *   CLI and a scene refuse the same pair first, naming their own spelling.
 * - A dsss source has the codes it needs (doppler#1696): a burst whose
 *   frame has bits to spread needs `data_code`
 *   (dp_wfm_why_dsss_frame_no_data_code), a burst needs a preamble or a
 *   frame (dp_wfm_why_dsss_empty), and a continuous stream needs
 *   `data_code` (dp_wfm_why_dsss_cont_no_data_code). A preamble alone is a
 *   valid burst: an acquisition stimulus.
 *
 * A rule that needs the segment's sample rate is not here -- a source does
 * not carry it -- but in dp_wfm_scene_error(), which asks this first.
 *
 * @param src  The source.
 * @return NULL if there is nothing wrong, else a static message.
 *
 * @code
 * dp_wfm_source_t s = { .type = DP_WFM_SYNTH_PN, .sps = 1, .pn_length = 5,
 *                    .pn_poly = 0x40 };
 * dp_wfm_source_error (&s);   // "pn_poly has a bit above ..."
 * s.pn_poly = 0x12;
 * dp_wfm_source_error (&s);   // NULL: x^5 + x^2 + 1 fits
 * @endcode
 */
const char *dp_wfm_source_error(const dp_wfm_source_t *src);

/**
 * @brief The reason dp_wfm_source_error() gives for a `pn_poly` wider than
 *        its register -- exported so a face that knows the values (the
 *        wfmgen CLI) can name them beside it, by identity rather than by
 *        matching text.
 */
extern const char dp_wfm_why_pn_poly[];

/**
 * @brief The reasons dp_wfm_source_error() gives a dsss source missing a
 *        code (doppler#1696): a burst whose frame has no data_code to
 *        spread it, a burst with neither a preamble nor a frame, and a
 *        continuous stream with no data_code. Exported so a test or a face
 *        can hold a refusal to its reason by identity.
 */
extern const char dp_wfm_why_dsss_frame_no_data_code[];
/** @copydoc dp_wfm_why_dsss_frame_no_data_code */
extern const char dp_wfm_why_dsss_empty[];
/** @copydoc dp_wfm_why_dsss_frame_no_data_code */
extern const char dp_wfm_why_dsss_cont_no_data_code[];

/**
 * @brief The reason dp_wfm_source_error() gives for `retired_bits` set:
 *        Python's retired `bits=` (and `payload=`, `pattern=`), named once.
 *        The CLI's and a scene's RETIRED tables say the same in their own
 *        spelling (doppler#1718).
 */
extern const char dp_wfm_why_retired_bits[];

/**
 * @brief The reasons dp_wfm_source_error() gives for `retired_sync` and
 *        `retired_crc` set.
 *
 * One sentence each, naming `frame=`; the CLI and a scene say the same in
 * their own spelling. Exposed so a test can pin the wording once.
 */
extern const char dp_wfm_why_retired_sync[];
/** @copydoc dp_wfm_why_retired_sync */
extern const char dp_wfm_why_retired_crc[];

/**
 * @brief Why dp_wfm_source_to_synth() refused this source, or NULL.
 *
 * The standalone `Synth`'s reason channel (just-makeit's `bridge_error_fn`,
 * which takes the bridge's own arguments): dp_wfm_scene_error() of a scene
 * of one segment at @p fs, so a refused Synth raises the same sentence as
 * every other face, including a rule that needs the rate. NULL leaves the
 * binding's generic error, for a refusal that is not the source's.
 *
 * @param src  The source.
 * @param fs   The sample rate the bridge was given.
 * @return A static sentence, or NULL.
 *
 * @code
 * dp_wfm_source_t s = { .type = DP_WFM_SYNTH_PN, .sps = 1, .pn_length = 5,
 *                    .pn_poly = 0x40 };
 * dp_wfm_source_to_synth_error (&s, 1e6);   // dp_wfm_why_pn_poly
 * @endcode
 */
const char *dp_wfm_source_to_synth_error (const dp_wfm_source_t *src,
                                          double                 fs);

/**
 * @brief The rules of an `ofdm` source that need the segment's sample rate:
 *        `fs` is an integer multiple of `bandwidth` (the oversampling `M`,
 *        done by a larger transform), `M` is at most 128, `window` is within
 *        80 `M` samples, and a frame with its `gap` is at most 2^24 samples.
 *        Asked by
 *        dp_wfm_scene_error(), so every face says the same sentence.
 *
 * @param src  The source; any other type, or one that fails its rate-free
 *             rules (dp_wfm_source_error()), answers NULL.
 * @param fs   The segment's sample rate (Hz).
 * @return A static sentence, or NULL.
 *
 * @code
 * dp_wfm_source_t s = { .type = DP_WFM_SYNTH_FRAMES, .sps = 1, .bandwidth = 20e6 };
 * dp_wfm_ofdm_fs_error (&s, 30e6);   // not an integer multiple, or NULL
 * @endcode
 */
const char *dp_wfm_ofdm_fs_error(const dp_wfm_source_t *src, double fs);

/**
 * @brief The window an ofdm source renders with, in samples at the output
 *        rate: the count it holds, or the standard's for an unset one.
 *
 * `DP_WFM_WINDOW_UNSET` gives `2 * fs / bandwidth` (the 100 ns transition,
 * 17.3.2.5, which `dp_wlan_window_resolve` gives `Wlan` at the same
 * oversampling); any other count, `0` included, is returned as it is, so the
 * explicit rectangular window stays. When `fs` is not a whole multiple of the
 * bandwidth, or the multiple is above 128 (`DP_WLAN_OVERSAMPLE_MAX`), there is
 * no oversampling to scale by, and the unset value comes back unchanged for
 * dp_wfm_ofdm_fs_error() to refuse; a count it returns is never above
 * `2 * 128`. A source whose type is not ofdm (`DP_WFM_SYNTH_FRAMES`) and whose
 * window is unset returns `0`: it renders with no window. The one place the
 * default is defined for this face: the renderer, the scene and the record
 * each call it, so none holds an unset window.
 *
 * @param src  The source.
 * @param fs   The segment's sample rate, Hz.
 * @return The count of samples.
 *
 * @code
 * #include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS
 *
 * dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;   // window unset
 * printf ("%zu\n", dp_wfm_source_window (&s, 80e6));   // 8: 2 * (80 / 20)
 * s.window = 0;
 * printf ("%zu\n", dp_wfm_source_window (&s, 80e6));   // 0: rectangular
 * @endcode
 */
size_t dp_wfm_source_window(const dp_wfm_source_t *src, double fs);

/**
 * @brief An ofdm source with its zero-config defaults filled in, and the
 *        rate it renders at: the one place those defaults are decided.
 *
 * For a source of type ofdm (`DP_WFM_SYNTH_FRAMES`), on a copy:
 *
 * - **the rate**: with `wlan` 0, a `constellation` and `code_rate` at `auto`
 *   become the 36 Mb/s pair (#DP_WLAN_MBPS_DEFAULT) by dp_wlan_rate_resolve(),
 *   which refuses half a pair and `wlan` beside a given half in its own
 *   words. A `wlan` source keeps its pair at `auto`: `wlan` is how it was
 *   spelled, and a record writes it alone;
 * - **the MAC**: `auto` is `fcs` (dp_wlan_mac_resolve());
 * - **the payload**: a source with neither `data` nor `data_from_file` takes
 *   `pn:768:15`, 96 octets of the PN15 m-sequence from the data field's
 *   default polynomial and seed, which with the FCS is a 100-octet PSDU;
 * - **the rate it renders at**: an `fs` at the default, 1.0
 *   (#DP_WFM_SEGMENT_FS_DEFAULT, and #DP_WFM_SYNTH_FS_DEFAULT, which is the
 *   same), is read as unset and becomes the source's bandwidth (M = 1). It is
 *   a whole multiple of no bandwidth ofdm takes, so no source could render
 *   at it. A 1.0 given on purpose is read the same way, and the read-back
 *   and the record show the bandwidth.
 *
 * Any other source is copied unchanged, as is @p fs. The result is resolved:
 * resolving it again changes nothing, so a composer's own segments, which
 * hold it, compose again. The composer, the standalone synth, the scene
 * validator and the record each work on what this returns, so none holds,
 * writes or reads `auto`.
 *
 * @param src          The source as given.
 * @param fs           The segment's sample rate, Hz, as given.
 * @param[out] out     The resolved copy. It shares @p src's pointers, so it
 *                     is read, never freed.
 * @param[out] fs_out  The rate it renders at. May be NULL.
 * @return NULL, or the sentence of the refusal, with @p out a plain copy.
 *
 * @code
 * #include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS
 *
 * dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS, r;
 * s.type         = DP_WFM_SYNTH_FRAMES;      // ofdm, nothing else given
 * double fs;
 * dp_wfm_source_ofdm_defaults (&s, 1.0, &r, &fs);
 * // r: qam16, 3/4, fcs, pn:768:15; fs: 20e6
 * @endcode
 */
const char *dp_wfm_source_ofdm_defaults(const dp_wfm_source_t *src, double fs,
                                        dp_wfm_source_t *out, double *fs_out);

/**
 * @brief The constellation index an ofdm source renders with, at @p fs:
 *        the `get_fn` behind a Synth's `constellation`, so it reads the
 *        resolved value (the pair `wlan` names, or the default's), never
 *        `auto`.
 * @param src  The source.
 * @param fs   Unused: the rate does not change the pair. The signature is
 *             the one every `get_fn` has.
 * @return The index, or the stored value when the rate does not resolve
 *         (a source whose build is then refused naming why).
 */
int dp_wfm_source_constellation(const dp_wfm_source_t *src, double fs);

/**
 * @brief An ofdm source's control region as it renders: the `get_fn`
 *        behind a Synth's `control_symbols`.
 *
 * An lte or nr source given 0 reads the standard's region,
 * dp_cellular_control_symbols_default(): 2 for LTE, 1 for NR. Any other
 * value, and any other source, reads back as given.
 * @param src  The source.
 * @param fs   Unused; the signature every `get_fn` shares.
 * @return The control region in OFDM symbols, or the value given.
 */
int dp_wfm_source_control_symbols(const dp_wfm_source_t *src, double fs);

/**
 * @brief The code-rate index an ofdm source renders with, never `auto`: the
 *        `get_fn` behind a Synth's `code_rate`, as
 *        dp_wfm_source_constellation() is for its constellation.
 * @param src  The source.
 * @param fs   Unused; the signature every `get_fn` has.
 * @return The index (0 for 1/2 ... 3 for 5/6), or the stored value when the
 *         rate does not resolve.
 */
int dp_wfm_source_code_rate(const dp_wfm_source_t *src, double fs);

/**
 * @brief Set an ofdm source's constellation so its rate pair stays whole:
 *        the `set_fn` behind a Synth's and a Segment's `constellation`.
 *
 * An ofdm rate is a pair, constellation and code_rate, given whole or left
 * at `auto` whole (docs/design/wlan.md, "A live object's pair stays
 * whole"). A setter writes one half, so on an ofdm source it keeps the
 * pair whole by these rules, the same for both halves
 * (dp_wfm_source_set_code_rate() is the mirror):
 *
 * | the pair before            | set a half to a value                 | set a half to `auto`  |
 * | -------------------------- | ------------------------------------- | --------------------- |
 * | `auto`, no `wlan`          | the other half is FIXED at the value it read before the write: the default pair's, (qam16, 3/4) at 20 MHz | stays `auto` |
 * | `auto`, rate set by `wlan` | refused, the struct untouched: "the rate is set by wlan: set wlan to 0 before setting constellation or code_rate" | stays `auto` |
 * | given                      | written; the other half is kept as given | BOTH halves return to `auto` |
 *
 * `auto` is a property of the pair, never of one half: setting either half
 * to `auto` returns both, so no write leaves one half `auto` beside a
 * given other. A given pair the standard's rate table lacks, as
 * (qam16, 5/6), is written: the setter returns NULL, and the source is
 * refused when it builds, by dp_wfm_source_error(), with "this
 * constellation and code_rate have no SIGNAL RATE bits (Table 17-6 lists
 * eight of the sixteen pairs)". On any other type the value is stored as
 * given, as it reads back.
 *
 * Every setter, this one, dp_wfm_source_set_code_rate(),
 * dp_wfm_source_set_wlan() and dp_wfm_source_set_type(), writes only a
 * source that dp_wfm_source_rate_why() accepts, so no write leaves a
 * source that reads as a valid pair and is refused when it builds. A
 * record and `from_json` set every field at once and refuse half a pair
 * when they are read.
 *
 * @param src            The source.
 * @param constellation  The index, or #DP_WLAN_CONSTELLATION_AUTO.
 * @return NULL after writing, or a static sentence with @p src untouched.
 *
 * @code
 * #include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS
 *
 * dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
 * s.type         = DP_WFM_SYNTH_FRAMES;                    // ofdm
 * dp_wfm_source_set_constellation (&s, 0);              // bpsk
 * // s.constellation == 0, s.code_rate == DP_WLAN_CODE_3_4: fixed at its read
 * @endcode
 */
const char *dp_wfm_source_set_constellation(dp_wfm_source_t *src,
                                            int           constellation);

/**
 * @brief Set an ofdm source's code_rate so its rate pair stays whole: the
 *        `set_fn` behind a Synth's and a Segment's `code_rate`, the mirror
 *        of dp_wfm_source_set_constellation(), whose table is the rule.
 * @param src        The source.
 * @param code_rate  The index (0 for 1/2 ... 3 for 5/6), or
 *                   #DP_WLAN_CODE_AUTO.
 * @return NULL after writing, or a static sentence with @p src untouched.
 */
const char *dp_wfm_source_set_code_rate(dp_wfm_source_t *src, int code_rate);

/**
 * @brief Set an ofdm source's `wlan`, the rate's second spelling: the
 *        `set_fn` behind a Synth's and a Segment's `wlan`.
 *
 * On an ofdm source whose pair is given, a nonzero `wlan` is refused, the
 * struct untouched: "the rate is set by constellation and code_rate: set
 * either to auto (which returns the pair to auto) before setting wlan".
 * It is the mirror of a half set beside `wlan`
 * (dp_wfm_source_set_constellation()). 0 is always written, and so is any
 * value on another type. On an ofdm source, a `wlan` no row of the table
 * names is refused at the write, the struct untouched, with
 * dp_wfm_source_rate_why()'s sentence.
 * @param src   The source.
 * @param wlan  0, or a data rate at 20 MHz in Mb/s.
 * @return NULL after writing, or a static sentence with @p src untouched.
 */
const char *dp_wfm_source_set_wlan(dp_wfm_source_t *src, int wlan);

/**
 * @brief Set a source's `type`: the `set_fn` behind a Synth's and a
 *        Segment's `type`.
 *
 * The rate fields of another type are stored as given, so a source can
 * hold half a pair, or `wlan` beside a pair, until it becomes ofdm. A
 * write to ofdm is refused, the struct untouched, when
 * dp_wfm_source_rate_why() refuses the source it would leave: half a pair
 * ("constellation and code_rate are one rate: give both, or neither"),
 * `wlan` beside a given pair ("a data rate in Mb/s is a spelling of
 * constellation and code_rate: give the rate, or constellation and
 * code_rate, not both"), or a `wlan` no row names. A write to any other
 * type is always made.
 * @param src   The source.
 * @param type  A waveform type, #DP_WFM_SYNTH_TONE to #DP_WFM_SYNTH_FRAMES.
 * @return NULL after writing, or a static sentence with @p src untouched.
 *
 * @code
 * #include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS
 *
 * dp_wfm_source_t s  = DP_WFM_SOURCE_DEFAULTS;           // tone
 * s.constellation = 0;                             // bpsk, stored as given
 * const char *why = dp_wfm_source_set_type (&s, DP_WFM_SYNTH_FRAMES);
 * // why names half a pair; s.type is still tone
 * @endcode
 */
const char *dp_wfm_source_set_type(dp_wfm_source_t *src, int type);

/**
 * @brief Set a source's `bandwidth`: the `set_fn` behind a Synth's and a
 *        Segment's `bandwidth`.
 *
 * On an ofdm source whose rate is spelled by `wlan`, a bandwidth other than
 * 20 MHz is refused, the struct untouched, with dp_wfm_source_rate_why()'s
 * sentence: `wlan` is the data rate at 20 MHz. Any other value is written,
 * and one the build refuses (not 20e6, 10e6 or 5e6) reads back as written.
 * @param src        The source.
 * @param bandwidth  Hz; 0 is 20e6.
 * @return NULL after writing, or a static sentence with @p src untouched.
 */
const char *dp_wfm_source_set_bandwidth (dp_wfm_source_t *src,
                                         double           bandwidth);

/**
 * @brief Set a source's `standard`: the `set_fn` behind a Synth's
 *        `standard`.
 *
 * Moving an ofdm source from 802.11 to lte or nr returns its `code_rate` to
 * auto: the carrier is uncoded, and the half dp_wfm_source_set_constellation()
 * fixed to keep the 802.11 pair whole was never the caller's. The
 * constellation stays. Moving back to 802.11 is refused, the struct
 * untouched, when dp_wfm_source_rate_why() refuses the source it would
 * leave, as half a pair. On any other type the value is written.
 * @param src       The source.
 * @param standard  An ofdm_standard index: 0 auto, 1 lte, 2 nr.
 * @return NULL after writing, or a static sentence with @p src untouched.
 */
const char *dp_wfm_source_set_standard(dp_wfm_source_t *src, int standard);

/**
 * @brief Why a source's rate fields would be refused when it builds, by
 *        the build's own resolver, or NULL: the one check every setter
 *        of a source's rate and type writes through.
 *
 * Another type has no rate, so it is always NULL. An ofdm source is
 * refused for half a pair, for `wlan` beside a given half, and for a
 * `wlan` no row of Table 17-6 names, each in dp_wlan_rate_resolve()'s
 * words. A given pair the table lacks, as (qam16, 5/6), reads back as
 * written, so it is not refused here: the build refuses it with "no
 * SIGNAL RATE bits". `wlan` at a bandwidth other than 20 MHz is refused
 * here too, since it reads only those two fields. The rules that need a
 * sample rate or a data source are the build's, dp_wfm_source_error().
 * @param src  The source.
 * @return NULL, or a static sentence.
 */
const char *dp_wfm_source_rate_why(const dp_wfm_source_t *src);

/**
 * @brief The MAC mode an ofdm source renders with: `auto` reads `fcs`
 *        (dp_wlan_mac_resolve()). The `get_fn` behind a Synth's `mac`.
 * @param src  The source.
 * @param fs   Unused; the signature every `get_fn` has.
 * @return A dp_wlan_mac_t value other than #DP_WLAN_MAC_AUTO.
 */
int dp_wfm_source_mac(const dp_wfm_source_t *src, double fs);

/**
 * @brief The rate an ofdm source renders at: its bandwidth when @p fs is the
 *        default 1.0, else @p fs. The `fs_get_fn` behind a Synth's
 *        `fs`, and the per-source rule dp_wfm_source_ofdm_defaults() and
 *        dp_wfm_segment_fs() apply.
 *
 * 1.0 (#DP_WFM_SEGMENT_FS_DEFAULT and #DP_WFM_SYNTH_FS_DEFAULT) reads as
 * unset, given on purpose or not. It is never a legal ofdm rate (1.0 / 5e6 is
 * below M = 1), so nothing could render at it. A source of any other type, or
 * ofdm at any other rate, reads @p fs. The rate needs no pair, so a live half
 * pair reads it too.
 *
 * @param src  The source.
 * @param fs   The stored sample rate, Hz.
 * @return The rate the source renders at, Hz.
 *
 * @code
 * #include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS
 *
 * dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
 * s.type         = DP_WFM_SYNTH_FRAMES;      // ofdm
 * printf ("%g\n", dp_wfm_source_fs (&s, 1.0));   // 2e+07
 * printf ("%g\n", dp_wfm_source_fs (&s, 40e6));  // 4e+07
 * s.bandwidth = 10e6;
 * printf ("%g\n", dp_wfm_source_fs (&s, 1.0));   // 1e+07
 * @endcode
 */
double dp_wfm_source_fs(const dp_wfm_source_t *src, double fs);

/**
 * @brief The rate a segment renders at: the `get_fn` behind a Segment's
 *        `fs`, so a segment whose ofdm sources set its rate reads it.
 *
 * Every source is asked with dp_wfm_source_fs() at @p fs, so their order
 * never changes the answer: the rate the ofdm sources at a default name,
 * when they agree, else @p fs. Sources that name differing rates read
 * @p fs, and the composer refuses the segment naming both (the read never
 * claims a rate the segment cannot render at).
 *
 * @param seg  The segment; its sources are read, its own `fs` is not.
 * @param fs   The segment's stored sample rate, Hz.
 * @return The rate the segment renders at, Hz.
 *
 * @code
 * #include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS
 *
 * dp_wfm_source_t  s = DP_WFM_SOURCE_DEFAULTS;
 * s.type          = DP_WFM_SYNTH_FRAMES;    // ofdm, 20 MHz
 * dp_wfm_segment_t g = { .sources = &s, .n_sources = 1 };
 * printf ("%g\n", dp_wfm_segment_fs (&g, 1.0));    // 2e+07
 * printf ("%g\n", dp_wfm_segment_fs (&g, 40e6));   // 4e+07
 * @endcode
 */
double dp_wfm_segment_fs(const dp_wfm_segment_t *seg, double fs);

/**
 * @brief The bits a source's sequence field reads as: a literal's own, or the
 *        run its generator renders.
 *
 * A `dp_wfm_seq_t` field is a literal (`bits` non-NULL) or a generated one (a
 * PN, Gold or dotted description with `bits` NULL and `len` its output
 * length).
 * These five are the Python read of `acq_code`, `data_code`, `data`, `fill`
 * and `mac_header`: they write the field's bits through dp_wfm_seq_bits(), so a
 * generated field reads as the bits it renders and not as nothing. A field
 * that is absent (`len` 0) or draws its bits from the frame's data source
 * (`DP_WFM_SEQ_DATA`) has none and returns 0. What is stored, set and written
 * to a record is unchanged.
 *
 * @param src  The source.
 * @param fs   The segment's sample rate, Hz; unused, a read of bits has no
 *             rate.
 * @param out  Receives the bits, one per byte; NULL with @p max 0 only asks
 *             how many there are.
 * @param max  Capacity of @p out.
 * @return The bits the field holds, or 0.
 *
 * @code
 * #include <doppler/wfm/wfm_defaults.h>   // DP_WFM_SOURCE_DEFAULTS
 *
 * dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
 * s.mac_header = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_PN, .len = 192, .reg_bits = 15 };
 * printf ("%zu\n", dp_wfm_source_mac_header_bits (&s, 20e6, NULL, 0)); // 192
 * @endcode
 */
size_t dp_wfm_source_acq_code_bits(const dp_wfm_source_t *src, double fs,
                                   uint8_t *out, size_t max);
/**
 * @brief As dp_wfm_source_acq_code_bits(), for `data_code`.
 * @param src  The source.
 * @param fs   Unused.
 * @param out  Receives the bits, or NULL to count.
 * @param max  Capacity of @p out.
 * @return The bits the field holds, or 0.
 */
size_t dp_wfm_source_data_code_bits(const dp_wfm_source_t *src, double fs,
                                    uint8_t *out, size_t max);
/**
 * @brief As dp_wfm_source_acq_code_bits(), for `data`.
 * @param src  The source.
 * @param fs   Unused.
 * @param out  Receives the bits, or NULL to count.
 * @param max  Capacity of @p out.
 * @return The bits the field holds, or 0.
 */
size_t dp_wfm_source_data_bits(const dp_wfm_source_t *src, double fs,
                               uint8_t *out, size_t max);
/**
 * @brief As dp_wfm_source_acq_code_bits(), for `fill`.
 * @param src  The source.
 * @param fs   Unused.
 * @param out  Receives the bits, or NULL to count.
 * @param max  Capacity of @p out.
 * @return The bits the field holds, or 0.
 */
size_t dp_wfm_source_fill_bits(const dp_wfm_source_t *src, double fs,
                               uint8_t *out, size_t max);
/**
 * @brief As dp_wfm_source_acq_code_bits(), for `mac_header`.
 * @param src  The source.
 * @param fs   Unused.
 * @param out  Receives the bits, or NULL to count.
 * @param max  Capacity of @p out.
 * @return The bits the field holds, or 0.
 */
size_t dp_wfm_source_mac_header_bits(const dp_wfm_source_t *src, double fs,
                                     uint8_t *out, size_t max);

/**
 * @brief The channel bandwidth of an ofdm source, Hz: its `bandwidth`, or the
 *        preset's 20e6 when that is 0 (a C source that skipped the defaults).
 *
 * A negative value is not repaired here: dp_wfm_source_error() refuses it by
 * name.
 *
 * @param src  The source.
 * @return Hz.
 */
double dp_wfm_source_bandwidth(const dp_wfm_source_t *src);

/**
 * @brief The oversampling `M = fs / bandwidth` of an ofdm source, 1 to
 *        `DP_WLAN_OVERSAMPLE_MAX`, or 0 with the reason it has none.
 *
 * The one derivation: dp_wfm_ofdm_fs_error() and the renderer take their
 * geometry from it, and dp_wfm_source_window() scales by it. `fs` must be a
 * whole multiple of the bandwidth (the transform is longer, not resampled)
 * and at most 128 times it.
 *
 * @param src  The source.
 * @param fs   The segment's sample rate, Hz.
 * @param why  Receives the refusal's sentence, or NULL on success; may be
 *             NULL.
 * @return `M`, or 0.
 */
unsigned dp_wfm_source_oversample(const dp_wfm_source_t *src, double fs,
                                  const char **why);

/**
 * @brief Install an `ofdm` source's frame renderer and its data pull on a
 *        synth created with type DP_WFM_SYNTH_FRAMES: the PPDU of each frame
 *        of the data source, built through `wlan` from the source's
 *        constellation and code rate (or `wlan`), `window`, `mac`, `gap` and
 *        the oversampling
 *        `fs / bandwidth`. A no-op for any other type.
 *
 * Called by every face's build, as dp_wfm_source_attach_dsss() is, so the
 * standalone and the composed source cannot drift. The renderer's
 * configuration, @p seed included, is the state triplet's reject keys.
 *
 * @param syn   The synth.
 * @param src   The source; it must pass dp_wfm_source_error() and
 *              dp_wfm_ofdm_fs_error().
 * @param fs    The segment's sample rate (Hz).
 * @param seed  The seed the scrambler's per-PPDU draw uses when
 *              `scrambler_init` is 0 (the composer's epoch-advanced seed).
 * @return 0 on success or for another type, -1 if a refused source reached
 *         here or a build failed.
 *
 * @code
 * dp_wfm_synth_state_t *syn = dp_wfm_synth_create (
 *     DP_WFM_SYNTH_FRAMES, 20e6, 0.0, 100.0, 0, 1u, 1, 0, 0, 0, 0.0);
 * // dp_wfm_source_attach_ofdm (syn, &src, 20e6, 1u) installs the renderer
 * @endcode
 */
int dp_wfm_source_attach_ofdm(dp_wfm_synth_state_t *syn,
                              const dp_wfm_source_t *src, double fs,
                              uint32_t seed);

/**
 * @brief Attach an unspread source's bit pattern, framed or not.
 *
 * The `type=bits` counterpart of dp_wfm_source_attach_dsss(), and called from the
 * same two places for the same reason. When the source carries a frame, the
 * pattern handed to `dp_wfm_synth_set_bits()` is `dp_wfm_frame_assemble()` of
 * `[preamble x reps | sync | payload | crc]` rather than the payload alone —
 * so the layout, the CRC's position and its bit order come from the one
 * descriptor that the DSSS path and the receiver already read.
 *
 * The frame CYCLES, exactly as an unframed pattern does: one descriptor fills
 * whatever length is asked for, which is what turns a one-frame description
 * into a multi-frame record.
 *
 * @param syn  A synth from dp_wfm_synth_create() with `wtype == DP_WFM_SYNTH_BITS`.
 * @param src  The source (pattern, modulation, and any frame fields).
 * @return 0 on success (or a non-bits/no-pattern no-op); -1 on failure.
 */
int dp_wfm_source_attach_frame(dp_wfm_synth_state_t *syn, const dp_wfm_source_t *src);

/**
 * @brief Drive a type=bits synth from a frame whose payload is a data source.
 *
 * The pull that replaces the cycle (docs/design/frames.md, "Sending").
 * Each frame is @p d assembled over the next chunk of @p src
 * (dp_wfm_frame_assemble_data): the first now, and each one after at the
 * previous frame's last bit, so every stage over the payload covers its own
 * frame's chunk. Under @p pacing, a source with nothing yet sends an idle
 * frame (dp_wfm_data_frame, the one rule). When @p src ends, the synth goes
 * silent and dp_wfm_synth_data_ended() says so.
 *
 * @param syn         a synth created with type=bits.
 * @param d           the frame; exactly one field is `data:LEN`, and LEN is
 *                    the source's.
 * @param ops         stage kernels, as dp_wfm_frame_assemble(); may be NULL.
 * @param src         the data source; the synth OWNS it from here, success or
 *                    not, and frees it with the synth.
 * @param pacing      DP_WFM_DATA_PACED for `--realtime`, else
 *   DP_WFM_DATA_UNPACED.
 * @param modulation  as dp_wfm_synth_set_bits().
 * @return 0, or -1: not a bits synth, no data field in @p d, a frame that
 *         does not assemble, or a source that failed its first read.
 *
 * @code
 * dp_wfm_frame_desc_t d;
 * const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 16 };
 * dp_wfm_frame_fixed (&d, NULL, 0, NULL, &data, 1);        // [data:16 | crc]
 * dp_wfm_data_src_t *src = dp_wfm_data_create ("0x0123456789AB", NULL, 16, NULL,
 *                                           NULL);
 * dp_wfm_synth_state_t *s
 *     = dp_wfm_synth_create (DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 8, 7, 0,
 *                            0, 0.0);
 * dp_wfm_synth_attach_data (s, &d, NULL, src, DP_WFM_DATA_UNPACED, 1); // bpsk
 * // three 32-bit frames, each over its own 16-bit chunk, then silence
 * dp_wfm_synth_destroy (s);                 // frees src too
 * @endcode
 */
int dp_wfm_synth_attach_data (dp_wfm_synth_state_t      *syn,
                              const dp_wfm_frame_desc_t *d,
                              const dp_wfm_frame_ops_t  *ops,
                              dp_wfm_data_src_t         *src,
                              dp_wfm_data_pacing_t pacing, int modulation);

/**
 * @brief Pace a synth's data source: DP_WFM_DATA_PACED for `--realtime`.
 *
 * A synth attached by dp_wfm_source_attach_frame() pulls UNPACED -- it
 * waits for its data, as `cat` does. A paced caller (the composer under
 * `--realtime`) sets this after the build, so a source with nothing yet
 * sends an idle frame instead (dp_wfm_data_frame, the one rule). A synth
 * with no data source ignores it, and so does a NULL @p syn.
 *
 * @param syn     The synth; NULL, or one with no data source, is a no-op.
 * @param pacing  DP_WFM_DATA_PACED to send idle frames while the source has
 *                nothing, DP_WFM_DATA_UNPACED to wait for it.
 *
 * @code
 * dp_wfm_synth_state_t *s = dp_wfm_synth_create (
 *     DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
 * dp_wfm_synth_set_data_pacing (s, DP_WFM_DATA_PACED); // no source: no-op
 * dp_wfm_synth_destroy (s);
 * @endcode
 */
void dp_wfm_synth_set_data_pacing(dp_wfm_synth_state_t *syn,
                                  dp_wfm_data_pacing_t pacing);

/**
 * @brief Why a scene cannot be composed, or NULL: the one validator.
 *
 * Every source's dp_wfm_source_error(), then what only the scene can say:
 *
 * - A continuous dsss source's chip rate `fs / sps`, at its segment's
 *   `fs`, is at least its `symbol_rate` -- one chip per data symbol, the
 *   synth's own floor (dp_wfm_source_dsss_cps()). The default `fs = 1.0`
 *   with a `symbol_rate` in Hz is the case that finds it (doppler#1706);
 *   the reason is dp_wfm_why_dsss_cont_rate.
 * - A frequency past half its segment's `fs`, of either sign, is refused:
 *   `freq`, and a chirp's `f_end`, at both ends of a range. Exactly half is
 *   accepted. The reason names the source's place in the scene, the field,
 *   its value and the rate. A Doppler is applied after the source and is not
 *   counted, and a noise source's `freq` is not read.
 * - A count (`num_samples`, non-zero or ranged) beside sources that set
 *   the segment's length (dp_wfm_segment_sets_length()) is refused with
 *   dp_wfm_why_count_derived: the length is theirs, so it would be dropped
 *   (doppler#1729). A count equal to the length they derive is not: it is
 *   what a composer's segments read back, and it composes the same.
 * - A data STREAM (`--data-from-file -`) has no end to repeat, so
 *   `repeat`, `continuous` and a segment's `repeats > 1` are refused, and
 *   stdin feeds at most one source.
 *
 * dp_wfm_compose_create() refuses exactly these, and
 * dp_wfm_compose_create_why() says which; a face calls this to say why.
 *
 * The first fault found wins: sources are checked in segment order, and the
 * count rule runs only after every source has passed.
 *
 * @param segs        The segments, as the caller gave them (unresolved).
 * @param n_segs      Number of segments in @p segs.
 * @param repeat      Non-zero when the scene loops (as for
 *                    dp_wfm_compose_create()).
 * @param continuous  Non-zero when the scene never finishes.
 * @return a sentence naming the fault and its fix, or NULL. One that names
 *         numbers is in a buffer of the calling thread, good until that
 *         thread's next refusal.
 */
const char *dp_wfm_scene_error(const dp_wfm_segment_t *segs, size_t n_segs,
                               int repeat, int continuous);

/**
 * @brief The reason dp_wfm_scene_error() gives a continuous dsss source
 *        whose chip rate is below its symbol rate -- exported so the wfmgen
 *        CLI can name the values beside it, by identity.
 */
extern const char dp_wfm_why_dsss_cont_rate[];

/**
 * @brief The reason dp_wfm_scene_error() gives a segment with a source that
 *        sets both `snr` and `level` beside a noise floor
 *        (dp_wfm_segment_snr_and_level()). Static, like every reason here:
 *        it names the rule, not the segment; the offending source's index is
 *        the predicate's return value (doppler#2834).
 */
extern const char dp_wfm_why_snr_and_level[];

/**
 * @brief A plain segment's on-time when its `num_samples` is 0 and no
 *        source sets one: what `--count`, a scene and `Segment` default
 *        to.
 */
#define DP_WFM_NUM_SAMPLES_PLAIN ((size_t)1024)

/**
 * @brief Whether a segment's sources SET its on-time, so its
 *        `num_samples` is derived and a count given beside them refused.
 *
 * Two kinds of source set a length (docs/design/frames.md, "Sending"):
 *
 * - **A finite data source** -- `data`, a finite file, or a carried frame
 *   of fixed bits -- is its frames (dp_wfm_source_data_frames()); the
 *   longest of a segment's sets it.
 * - **A lone dsss burst** -- one dsss source, no `symbol_rate`, no data
 *   source -- is one burst (dp_wfm_source_dsss_nchips() times `sps`).
 *
 * A stream sets none: it runs to its end, and a count may bound it. A
 * non-zero `num_samples` (or a ranged one) beside a segment this answers
 * 1 for is refused by dp_wfm_scene_error() with
 * dp_wfm_why_count_derived, on every face.
 *
 * @code
 * static const uint8_t bits[16] = { 1 };
 * dp_wfm_source_t  src  = { .type       = DP_WFM_SYNTH_BITS,
 *                        .modulation = 1, // bpsk
 *                        .sps        = 1,
 *                        .pn_length  = 7 };
 * src.data = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits,
 *                         .len = 16 };
 * dp_wfm_segment_t seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
 * if (!dp_wfm_segment_sets_length (&seg)) // its frames are the run
 *   return 1;
 * seg.num_samples = 1000;                 // so a count is refused
 * if (dp_wfm_scene_error (&seg, 1, 0, 0) != dp_wfm_why_count_derived)
 *   return 1;
 * @endcode
 *
 * @param seg  the segment, as the caller gave it.
 * @return 1 when its sources set its on-time, else 0.
 */
int dp_wfm_segment_sets_length(const dp_wfm_segment_t *seg);

/**
 * @brief The reason dp_wfm_scene_error() gives a count beside a segment
 *        whose sources set its length (dp_wfm_segment_sets_length()) --
 *        exported so the wfmgen CLI can name its flag beside it.
 */
extern const char dp_wfm_why_count_derived[];


/**
 * @brief Whether a source's data is a stream: `data_from_file` is `-`.
 *
 * A stream has no length up front and no end to repeat, so a scene refuses
 * it with `repeat`, `continuous` or `repeats > 1`, Plan refuses it, and a
 * segment carrying one runs until it ends (dp_wfm_scene_error()).
 *
 * @param src  The source; NULL reads as not a stream.
 * @return 1 when `data_from_file` is exactly `"-"`, else 0.
 */
int dp_wfm_source_data_is_stream(const dp_wfm_source_t *src);

/**
 * @brief Samples the first @p frames frames of a source's data occupy; 0
 *        with no data.
 *
 * The one length a run with a data source is measured in: a finite run is
 * this over dp_wfm_source_data_frames(), and a stream ends at this over the
 * frames it sent.
 *
 * - **A frame** (bits, bpsk/qpsk/pn): its output bits at the mapping's bits
 *   per symbol (rounded up), times `sps`, per frame.
 * - **A dsss burst**: its chips times `sps` (samples per chip), per burst.
 * - **Continuous dsss**: a frame is the carried description's bits, and
 *   with no description one data bit. Each bit is one data symbol, and the
 *   run is every chip up to the symbol after the last of them, at
 *   `fs / sps / symbol_rate` chips per symbol -- not a whole number, so not
 *   a product -- times `sps`. Every symbol
 *   carries data unless a code-only window is set; then the data pauses
 *   through each frame's first `code_only_symbols`, and the run counts
 *   every window before the last data symbol (not one after it).
 *
 * @param src     the source.
 * @param fs      the segment's sample rate (only continuous dsss reads it).
 * @param frames  frames (data bits, for continuous dsss with no
 *                description) sent.
 * @return samples, in the segment's sample clock; 0 for a NULL source, a
 *         source with no data source and no carried frame, a frame that
 *         does not lay out, or a continuous dsss source under one chip per
 *         symbol.
 */
uint64_t dp_wfm_source_data_samples(const dp_wfm_source_t *src, double fs,
                                    uint64_t frames);

/**
 * @brief Frames a FINITE data source makes, `ceil(bits / LEN)`; 0 for a
 *        stream or none. On continuous dsss with no carried description,
 *        its bits.
 *
 * Known before the first sample (a file's length from fstat), which is
 * what lets a finite run's length be derived rather than given (§4.6).
 *
 * @code
 * static const uint8_t bits[40] = { 1 };
 * dp_wfm_source_t src = { .type = DP_WFM_SYNTH_BPSK, .sps = 4 };
 * src.data      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits,
 *                              .len = 40 };
 * src.data_len  = 16;
 * src.fill      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_DOTTED, .len = 2 };
 * if (dp_wfm_source_data_frames (&src) != 3) // 40 bits in 16-bit frames
 *   return 1;
 * if (dp_wfm_source_data_samples (&src, 1e6, 3) != 3 * 16 * 4) // bpsk
 *   return 1;
 * @endcode
 *
 * A carried `frame` with no data source (`data` / `data_from_file`), on a
 * type that can carry a frame, counts as one frame, sent once.
 *
 * @param src  The source; NULL gives 0.
 * @return frames (bits, for continuous dsss with no description); 0
 *         for a stream, a source with
 *         no data, or a frame with no non-empty data field.
 */
uint64_t dp_wfm_source_data_frames(const dp_wfm_source_t *src);

/**
 * @brief The data source a synth pulls from (dp_wfm_synth_attach_data), or
 *  NULL: its stats are the run's truth for scoring.
 *
 * @param syn  The synth; NULL gives NULL.
 * @return The source, still owned by the synth (valid until it is
 *         destroyed), or NULL when the synth has no data source attached.
 */
const dp_wfm_data_src_t *dp_wfm_synth_data_source(const dp_wfm_synth_state_t *syn);

/**
 * @brief The synth type to create this source with.
 *
 * The source's own type, except for a FRAMED `bpsk`/`qpsk`/`pn`: that one
 * transmits its frame, and the only synth that plays a bit pattern is a
 * `DP_WFM_SYNTH_BITS` one (`dp_wfm_synth_set_bits()` is a no-op on any other),
 * so it is created as BITS and dp_wfm_source_attach_frame() hands it the
 * frame with the mapping the type names (bpsk for `bpsk`/`pn`, Gray QPSK for
 * `qpsk`). Created with its own type it played the LFSR stream and dropped
 * the frame (doppler#1616).
 *
 * Asked by both construction faces (`dp_wfm_compose_build_synth` and the
 * standalone `dp_wfm_source_to_synth`) and by dp_wfm_source_create_snr(),
 * which refers such a source's SNR to fs so its noise stays in the reference
 * its type names.
 *
 * @code
 * dp_wfm_source_t s = { .type = DP_WFM_SYNTH_BPSK };
 * int t = dp_wfm_source_synth_type (&s); // unframed: DP_WFM_SYNTH_BPSK
 * @endcode
 *
 * @param src  The source.
 * @return A `DP_WFM_SYNTH_*` type.
 */
int dp_wfm_source_synth_type(const dp_wfm_source_t *src);

/**
 * @brief Construct + configure the synth for one resolved source.
 *
 * THE single synth-construction path (create + chirp-span pin + bits/symbols/RRC
 * attach + per-repeat NOISE reseed) shared by the streaming composer and the
 * Plan stimulus cache, so a cached per-source render is byte-identical to the
 * composed one. `freq/snr/f_end` are passed already ranged-resolved by the
 * caller; `on_len` pins a chirp's sweep to the on-time; `epoch`/`seed_advance`
 * (a ::dp_wfm_seed_advance_t) drive the per-repeat seed policy — `epoch == 0`
 * yields the unmodified seed. `instance` is the segment's `repeats` counter
 * (0-based): a non-zero instance always reseeds the AWGN (fresh noise per
 * burst instance, signal fixed, regardless of `seed_advance`); instance 0 is
 * byte-identical to the pre-`repeats` behaviour.
 *
 * @param src           The source (resolved: dp_wfm_resolve_noise() applied).
 * @param fs            Segment sample rate, Hz.
 * @param on_len        Segment on-time in samples; a chirp sweeps over it
 *                      unless the source declares its own `span`.
 * @param freq          Drawn carrier / sweep-start frequency, Hz.
 * @param snr           Drawn SNR, dB, in the source's own `snr_mode`.
 * @param f_end         Drawn chirp end frequency, Hz.
 * @param epoch         Composer repeat epoch (0 = first pass).
 * @param seed_advance  A ::dp_wfm_seed_advance_t: ALL adds @p epoch to the
 *                      whole seed; NOISE reseeds only the AWGN with seed +
 *                      epoch.
 * @param instance      The segment's `repeats` instance, 0-based.
 * @return A heap synth (caller dp_wfm_synth_destroy()s it), or NULL on failure
 *         -- allocation, or a frame / dsss geometry that does not build.
 */
dp_wfm_synth_state_t *dp_wfm_compose_build_synth(const dp_wfm_source_t *src, double fs,
                                           size_t on_len, double freq,
                                           double snr, double f_end,
                                           unsigned epoch, int seed_advance,
                                           size_t instance);

/** @brief One source's renderer: its synth, plus its Doppler channel. */
typedef struct dp_wfm_render dp_wfm_render_t;

/**
 * @brief Build a source's renderer — `dp_wfm_compose_build_synth` plus the
 * clock-Doppler channel the source declares, if it declares one.
 *
 * THE pull path. Both faces go through `dp_wfm_render_steps()` rather than
 * calling `dp_wfm_synth_steps()` themselves, because a Doppler channel is a
 * RESAMPLER: it consumes about `n*(1+d)` inputs per `n` outputs, so "pull
 * `k`, get `k`" only holds if something keeps the remainder. Two
 * implementations that agreed today would drift the moment either grew a
 * holdover the other did not.
 *
 * A source with `doppler == 0 && doppler_rate == 0` gets no channel and
 * `dp_wfm_render_steps()` is then literally `dp_wfm_synth_steps()`, so every scene
 * that does not ask for Doppler renders through exactly the path it always
 * did — byte-identical, not merely equivalent.
 *
 * `doppler`/`doppler_rate` arrive ranged-resolved, like `freq`/`snr`/`f_end`.
 *
 * @p borrow is the channel a `DP_WFM_DOPPLER_PERSIST` source keeps ACROSS
 * segments: the composer owns it for the life of the scene and passes it in
 * here, so the renderer uses it without adopting it and the geometry does not
 * restart when the synth is torn down at a segment boundary. NULL means the
 * ordinary case — the renderer creates and owns a channel if the source
 * declares Doppler, and destroys it with itself.
 *
 * @param src           The source.
 * @param fs            Segment sample rate, Hz.
 * @param on_len        Segment on-time in samples (as
 *                      dp_wfm_compose_build_synth()).
 * @param freq          Drawn carrier / sweep-start frequency, Hz.
 * @param snr           Drawn SNR, dB.
 * @param f_end         Drawn chirp end frequency, Hz.
 * @param doppler       Drawn clock Doppler, ppm.
 * @param doppler_rate  Drawn Doppler rate, ppm/s.
 * @param epoch         Composer repeat epoch.
 * @param seed_advance  A ::dp_wfm_seed_advance_t.
 * @param instance      The segment's `repeats` instance, 0-based.
 * @param borrow        A scene-owned PERSIST channel, or NULL.
 * @return A heap renderer (caller dp_wfm_render_destroy()s it), or NULL when
 *         the synth does not build (as dp_wfm_compose_build_synth()) or the
 *         channel cannot be created.
 */
dp_wfm_render_t *
dp_wfm_compose_build_render (const dp_wfm_source_t *src, double fs,
                             size_t on_len, double freq, double snr,
                             double f_end, double doppler, double doppler_rate,
                             unsigned epoch, int seed_advance, size_t instance,
                             dp_doppler_channel_state_t *borrow);

/**
 * @brief Pull exactly @p n samples from @p r, through its channel if any.
 *
 * With no channel this is dp_wfm_synth_steps(). With one, the channel's
 * leftover output (the holdover) is drained first and the input is refilled
 * as needed, following the input timeline when one is set
 * (dp_wfm_render_set_input_timeline()).
 *
 * @param r    Renderer from dp_wfm_compose_build_render() or
 *             dp_wfm_render_from_feed(); not NULL.
 * @param dst  Receives @p n samples.
 * @param n    Samples to produce.
 */
void dp_wfm_render_steps(dp_wfm_render_t *r, float _Complex *dst, size_t n);

/**
 * @brief Pull @p n samples of the source's NOISE FLOOR only, through the
 * same channel.
 *
 * What a gap renders (gh-409). The channel runs here too, and deliberately:
 * an emitter does not stop moving because its burst ended, so a pass is
 * continuous and during a gap the thing propagating is the noise floor. Skip
 * the channel over gaps and `doppler_rate` across a multi-burst scene
 * quietly means "rate per unit of ON time" instead of per second.
 *
 * With an input timeline set (dp_wfm_render_set_input_timeline()) the
 * timeline, not this call, decides which input samples are noise-only.
 *
 * @param r    Renderer; not NULL.
 * @param dst  Receives @p n samples.
 * @param n    Samples to produce.
 */
void dp_wfm_render_noise_steps (dp_wfm_render_t *r, float _Complex *dst,
                                size_t n);

/**
 * @brief Where a channel renderer's INPUT comes from, when it is not a synth.
 *
 * Called with the next @p n input samples wanted, `signal` non-zero for ON
 * samples and zero for noise-only ones (the delay and the gap), in INPUT
 * order: the ON calls together cover the burst exactly once, front to back.
 *
 * @param ctx     The pointer given to dp_wfm_render_from_feed().
 * @param dst     Write @p n samples here.
 * @param n       Samples wanted.
 * @param signal  Non-zero: ON samples. Zero: noise-only.
 */
typedef void (*dp_wfm_feed_fn)(void *ctx, float _Complex *dst, size_t n,
                            int signal);

/**
 * @brief A renderer whose input is a caller-supplied feed, not a live synth.
 *
 * This is what lets the Plan run a Doppler channel over its CACHED clean
 * on-time through the one renderer the composer uses, so the dilation, the
 * holdover and the input timeline are the same code rather than a second
 * implementation of them. dp_wfm_render_steps() then yields the channel's
 * output exactly as it does for a synth-backed renderer.
 *
 * @param src           Source whose `carrier_hz` the channel uses.
 * @param fs            Sample rate, Hz.
 * @param doppler       Drawn Doppler, ppm.
 * @param doppler_rate  Drawn Doppler rate, ppm/s.
 * @param borrow        A PERSIST channel the caller owns, or NULL to make one
 *                      that dies with the renderer.
 * @param delay         Leading noise-only INPUT samples (0 if the gaps are
 *                      never pulled: see dp_wfm_render_set_input_timeline()).
 * @param on            ON input samples.
 * @param feed          Input source.
 * @param feed_ctx      Passed to @p feed.
 * @return A renderer (dp_wfm_render_destroy() it), or NULL if the source has
 *         no Doppler to apply (@p doppler and @p doppler_rate both zero and
 *         no @p borrow) or the channel could not be built.
 */
dp_wfm_render_t *dp_wfm_render_from_feed(
    const dp_wfm_source_t *src, double fs, double doppler, double doppler_rate,
    dp_doppler_channel_state_t *borrow, size_t delay, size_t on,
    dp_wfm_feed_fn feed, void *feed_ctx);

/**
 * @brief The PERSIST channel for one (segment, source) slot, created on first
 * use, or NULL when the source does not persist.
 *
 * The one place that decides "does this instance borrow a scene-owned
 * channel": the composer and the Plan both call it, so they cannot disagree.
 * NULL for a `per_instance` source, for a NULL @p slot, and for an instance
 * that drew no Doppler at all (the channel then does not exist for it).
 *
 * @param src           The source.
 * @param fs            Sample rate, Hz.
 * @param doppler       This instance's drawn Doppler, ppm.
 * @param doppler_rate  This instance's drawn Doppler rate, ppm/s.
 * @param slot          The scene-owned slot for this (segment, source).
 * @return The slot's channel (created on first use with this instance's
 *         geometry, and owned by the slot's holder, not the caller), or
 *         NULL as above or when creation fails.
 */
dp_doppler_channel_state_t *dp_wfm_compose_persist_channel(
    const dp_wfm_source_t *src, double fs, double doppler, double doppler_rate,
    dp_doppler_channel_state_t **slot);

/**
 * @brief Tell a Doppler renderer where its INPUT's phases fall.
 *
 * A renderer with a channel pulls the synth in refills sized to the channel's
 * input, not to what the caller asked for, so it cannot learn the phase
 * boundaries from the pull calls: the channel's input and output clocks are
 * decoupled. This states them, in INPUT samples -- `delay` noise-only, then
 * `on` signal, then noise-only for ever -- and the renderer follows that
 * timeline however the output is drained (doppler#1858).
 *
 * Without it a channel renderer falls back to choosing per refill from the
 * phase of the output being drained, which is wrong at every phase boundary.
 * No effect on a renderer with no channel.
 *
 * @param r      Renderer from dp_wfm_compose_build_render().
 * @param delay  Leading noise-only samples.
 * @param on     Signal samples after the delay.
 */
void dp_wfm_render_set_input_timeline(dp_wfm_render_t *r, size_t delay,
                                      size_t on);

/**
 * @brief Free a renderer and everything it owns. NULL-safe.
 *
 * A borrowed PERSIST channel is not freed: its owner frees it.
 *
 * @param r  The renderer, or NULL.
 */
void dp_wfm_render_destroy(dp_wfm_render_t *r);

/**
 * @brief Per-repeat seed policy for a looped/continuous stream.
 *
 * A source's single `seed` feeds two RNGs: the PN LFSR (spreading code *and*
 * data bits — one register) and the AWGN generator. The clean cut is therefore
 * signal (code+data) vs. noise, exposed as an ordered, cumulative level.
 */
typedef enum
{
  DP_WFM_SEED_ADVANCE_NONE  = 0, /**< byte-identical repeats (default) */
  DP_WFM_SEED_ADVANCE_NOISE = 1, /**< signal fixed, AWGN fresh per repeat */
  DP_WFM_SEED_ADVANCE_ALL   = 2, /**< whole seed advances (code+data+noise) */
} dp_wfm_seed_advance_t;

/** Opaque composer state. */
typedef struct dp_wfm_compose_state dp_wfm_compose_state_t;

/**
 * @brief Build a composer over a copy of `segs`.
 *
 * @param segs        Segment list (copied; caller keeps ownership).
 * @param n_segs      Number of segments (>= 1).
 * @param repeat      Non-zero: loop the whole sequence after the last segment.
 * @param continuous  Non-zero: never finish (implies repeat); execute always
 *                    returns `max`.
 * @return Heap state, or NULL on bad args / allocation / synth failure.
 * @note Caller must dp_wfm_compose_destroy() when done.
 */
dp_wfm_compose_state_t *dp_wfm_compose_create(
    const dp_wfm_segment_t *segs, size_t n_segs, int repeat, int continuous);

/**
 * @brief dp_wfm_compose_create(), able to say why the scene was refused.
 *
 * The scene is asked dp_wfm_scene_error() before anything is built, and its
 * sentence is what @p why receives -- the same sentence the wfmgen CLI, a
 * scene read by dp_wfm_compose_from_json_why() and the standalone `Synth`
 * report, because it is the same validator. It is the create the generated
 * `Composer([...])` calls (just-makeit's `create_why`), so a refused
 * composer raises `ValueError(<the reason>)`.
 *
 * @param segs        as for dp_wfm_compose_create().
 * @param n_segs      as for dp_wfm_compose_create().
 * @param repeat      as for dp_wfm_compose_create().
 * @param continuous  as for dp_wfm_compose_create().
 * @param why         optional; receives a STATIC reason when the scene is
 *                    refused, and is left as it was in every other case
 *                    (success, bad arguments, an allocation or synth
 *                    failure).
 * @return Heap state, or NULL as for dp_wfm_compose_create().
 *
 * @code
 * dp_wfm_source_t  src = { .type = DP_WFM_SYNTH_DSSS, .sps = 2 };   // no codes
 * dp_wfm_segment_t seg = { .sources = &src, .n_sources = 1, .fs = 1e6,
 *                       .num_samples = 64 };
 * const char   *why = NULL;
 * dp_wfm_compose_state_t *c = dp_wfm_compose_create_why (&seg, 1, 0, 0, &why);
 * if (c != NULL || why != dp_wfm_why_dsss_empty)   // refused, and says why
 *   return 1;
 * @endcode
 */
dp_wfm_compose_state_t *dp_wfm_compose_create_why(const dp_wfm_segment_t *segs,
                                                  size_t n_segs, int repeat,
                                                  int continuous,
                                                  const char **why);

/**
 * @brief Choose how the seed advances on each repeat of a looped/continuous
 * stream (a `dp_wfm_seed_advance_t`):
 *  - `DP_WFM_SEED_ADVANCE_NONE` (default): byte-identical repeats.
 *  - `DP_WFM_SEED_ADVANCE_NOISE`: advance only the AWGN seed → a fresh noise
 *    realization each pass while the signal (LO / PN code / data / pulse) stays
 *    bit-identical (so a fixed preamble/code re-acquires every burst).
 *  - `DP_WFM_SEED_ADVANCE_ALL`: advance the whole seed → code, data, and noise all
 *    change (a fully stochastic stream).
 *
 * Set before the first execute(); the first pass is always unchanged. An
 * out-of-range mode is ignored.
 * @param state  Compose state (may be NULL).
 * @param mode   A dp_wfm_seed_advance_t value.
 */
void dp_wfm_compose_set_seed_advance(dp_wfm_compose_state_t *state, int mode);

/**
 * @brief Pace a composer's data sources: DP_WFM_DATA_PACED under `--realtime`.
 *
 * Applied to the synths already built -- create builds the first
 * segment's, before this can be called -- and to every synth built from here
 * on, so a data stream with nothing yet sends an idle frame of fill rather
 * than waiting (dp_wfm_data_frame, the one rule). The default,
 * DP_WFM_DATA_UNPACED, waits.
 *
 * @param state   The composer; NULL is a no-op.
 * @param pacing  DP_WFM_DATA_PACED or DP_WFM_DATA_UNPACED.
 */
void dp_wfm_compose_set_data_pacing(dp_wfm_compose_state_t *state,
                                    dp_wfm_data_pacing_t pacing);

/**
 * @brief The composer's current seed-advance mode (a `dp_wfm_seed_advance_t`).
 *
 * The composer is the SSOT for it: `--from-file` sets it from the spec and the
 * flag path sets it from `--seed-advance`, so a serialiser must read it back
 * from here rather than from whichever half happened to supply it.
 * @param state  Compose state (may be NULL → `DP_WFM_SEED_ADVANCE_NONE`).
 * @return The mode, a ::dp_wfm_seed_advance_t value;
 *         `DP_WFM_SEED_ADVANCE_NONE` until dp_wfm_compose_set_seed_advance()
 *         sets another.
 */
int dp_wfm_compose_seed_advance(const dp_wfm_compose_state_t *state);

/**
 * @brief Emit up to `max` samples of the composed stream.
 *
 * Segments run back to back, each as delay + on-time + trailing gap per
 * `repeats` instance; a segment whose synth fails to build renders as its
 * gaps only. Segments with different `fs` are concatenated without a rate
 * marker: use dp_wfm_compose_execute_rate() to learn each block's rate.
 *
 * @param state  The composer; NULL writes nothing and returns 0.
 * @param out    Destination for up to @p max complex samples.
 * @param max    Capacity of @p out, in samples.
 * @return Number of samples written: < `max` (or 0) signals the sequence
 *         finished (never, when `continuous`).
 */
size_t dp_wfm_compose_execute(
    dp_wfm_compose_state_t *state, float _Complex *out, size_t max);

/**
 * @brief Emit up to `max` samples, all at ONE sample rate, and say which.
 *
 * dp_wfm_compose_execute() for an output that states a rate per block: it
 * stops early where the next segment's `fs` differs from the samples
 * already written, so every block it returns has one rate. A scene whose
 * segments share an `fs` never stops early, and its samples are the same,
 * byte for byte, as dp_wfm_compose_execute()'s. A short return therefore
 * does NOT mean the scene finished; 0 does.
 *
 * @code
 * dp_wfm_source_t  src     = { .type = DP_WFM_SYNTH_TONE, .snr = 100.0 };
 * dp_wfm_segment_t segs[2] = {
 *   { .sources = &src, .n_sources = 1, .fs = 6e6, .num_samples = 8 },
 *   { .sources = &src, .n_sources = 1, .fs = 2e6, .num_samples = 8 },
 * };
 * dp_wfm_compose_state_t *c = dp_wfm_compose_create (segs, 2, 0, 0);
 * float _Complex buf[64];
 * double         fs = 0.0;
 * size_t a = dp_wfm_compose_execute_rate (c, buf, 64, &fs); // 8 at 6e6
 * int    ok = a == 8 && fs == 6e6;
 * size_t b = dp_wfm_compose_execute_rate (c, buf, 64, &fs); // 8 at 2e6
 * ok = ok && b == 8 && fs == 2e6;
 * ok = ok && dp_wfm_compose_execute_rate (c, buf, 64, &fs) == 0;
 * dp_wfm_compose_destroy (c);
 * return ok ? 0 : 1;
 * @endcode
 *
 * @param state the composer; NULL writes nothing and returns 0.
 * @param out   destination, `max` samples.
 * @param max   capacity of @p out.
 * @param fs    receives the rate of the samples written (left untouched
 *              when none are).
 * @return samples written; 0 when the scene has finished.
 */
size_t dp_wfm_compose_execute_rate(dp_wfm_compose_state_t *state,
                                   float _Complex *out, size_t max,
                                   double *fs);

/**
 * @brief The ONE answer to "what is this stream's sample rate": the `fs`
 *        every segment shares, or 0.0 when they differ.
 *
 * `fs` is per segment, and a scene whose segments differ is legal: no
 * single rate is true of it. 0.0 is the library's "not stated" (a Writer
 * opened at `fs=0.0`, a SigMF document without `core:sample_rate`), so an
 * output asks this and either states the rate it returns or, given 0.0,
 * says nothing -- or refuses, if its format cannot say nothing (a BLUE
 * header has one `xdelta`). Every output asks here rather than reading
 * `segs[0].fs`, which is a rate only when they agree (doppler#1733).
 *
 * @code
 * dp_wfm_segment_t s[2] = { { .fs = 6e6 }, { .fs = 6e6 } };
 * int ok = dp_wfm_scene_fs (s, 2) == 6e6;
 * s[1].fs = 2e6;
 * ok = ok && dp_wfm_scene_fs (s, 2) == 0.0 && dp_wfm_scene_fs (s, 0) == 0.0;
 * return ok ? 0 : 1;
 * @endcode
 *
 * @param segs   the segments; may be NULL when @p n_segs is 0.
 * @param n_segs their count.
 * @return the shared fs, or 0.0 when the segments differ or there are none.
 */
static inline double dp_wfm_scene_fs(const dp_wfm_segment_t *segs,
                                     size_t n_segs)
{
    if (!segs || n_segs == 0)
        return 0.0;
    for (size_t i = 1; i < n_segs; i++)
        if (segs[i].fs != segs[0].fs)
            return 0.0;
    return segs[0].fs;
}

/** @brief Destroy a composer and its active synth. @param state May be NULL. */
void dp_wfm_compose_destroy(dp_wfm_compose_state_t *state);

/**
 * @brief Borrow the composer's stored segment list (for --record / SigMF).
 *
 * Each source's `data_sent` holds what its data source has sent so far in
 * the latest instance, brought up to date by this call, so a record or a
 * SigMF sidecar written after a run carries the run's truth.
 * @param state      the composer; NULL returns NULL with a count of 0 and
 *                   both flags 0.
 * @param n_out      receives the segment count (may be NULL).
 * @param repeat     receives the repeat flag (may be NULL).
 * @param continuous receives the continuous flag (may be NULL).
 * @return Pointer to the internal segments (owned by the composer; valid until
 *         dp_wfm_compose_destroy), or NULL for a NULL @p state.
 */
const dp_wfm_segment_t *dp_wfm_compose_segments(const dp_wfm_compose_state_t *state,
                                          size_t *n_out, int *repeat,
                                          int *continuous);

/**
 * @brief The composer's own entry points, as a table its state starts with.
 *
 * Every composer state's first member points at one of these, set at
 * create. A component that holds a composer but does not link the composer
 * engine (the SigMF writer, doppler#2564) reads the segments through it:
 * dp_wfm_scene_segments() calls the composer's OWN dp_wfm_compose_segments(),
 * so the code that runs is the code that built the scene, even when the two
 * live in different extension modules.
 */
typedef struct dp_wfm_scene_ops
{
  /** dp_wfm_compose_segments(), as the composer that owns the state has it. */
  const dp_wfm_segment_t *(*segments)(const dp_wfm_compose_state_t *state,
                                   size_t *n_out, int *repeat,
                                   int *continuous);
} dp_wfm_scene_ops_t;

/**
 * @brief dp_wfm_compose_segments() for a caller that does not link the
 *        composer: dispatched through the state's own dp_wfm_scene_ops_t.
 * @param scene a composer (dp_wfm_compose_create() or a JSON reader).
 * @param n_out receives the segment count.
 * @return the composer's internal segments, as dp_wfm_compose_segments().
 */
static inline const dp_wfm_segment_t *
dp_wfm_scene_segments(const dp_wfm_compose_state_t *scene, size_t *n_out)
{
  const dp_wfm_scene_ops_t *ops
      = *(const dp_wfm_scene_ops_t *const *)(const void *)scene;
  return ops->segments(scene, n_out, NULL, NULL);
}

/* ── JSON spec (the shared --from-file / --record format) ─────────────────── */
/*
 * Canonical schema: docs/schema/wfmgen.schema.json (JSON Schema 2020-12).
 * A recorded run reproduces byte-for-byte when fed back via --from-file.
 * Use `wfmgen json-template` for a ready-to-edit example covering all fields.
 */

/**
 * @brief Serialise a spec to a JSON string (for --record).
 *
 * `seed_advance` (a `dp_wfm_seed_advance_t`) and `headroom` (dB of output
 * backoff applied at the writer, not the composer) are each emitted as a
 * top-level field only when non-default, so an unrecorded run and any older
 * spec stay byte-identical. Read `headroom` back with dp_wfm_spec_headroom();
 * the parser reads `seed_advance` straight onto the composer.
 *
 * `seed_advance` is a parameter rather than something read from `segs` because
 * it is a property of the whole stream, like `repeat`/`continuous`. Omitting it
 * is what made a recorded run replay a DIFFERENT waveform (doppler#978): the
 * key was parsed and never written, so the round-trip silently fell back to
 * NONE and every loop after the first came out identical.
 *
 * @param segs          The segments to write (typically
 *                      dp_wfm_compose_segments() of a live composer).
 * @param n_segs        Number of segments.
 * @param repeat        Written as the top-level boolean `repeat`.
 * @param continuous    Written as the top-level boolean `continuous`.
 * @param seed_advance  A ::dp_wfm_seed_advance_t; written as `"noise"` /
 *                      `"all"`, omitted at NONE or an out-of-range value.
 * @param headroom      Output backoff in dB; omitted when exactly 0.
 * @return malloc'd JSON (caller frees), or NULL on allocation failure.
 */
char *dp_wfm_spec_to_json (const dp_wfm_segment_t *segs, size_t n_segs,
                           int repeat, int continuous, int seed_advance,
                           double headroom);

/**
 * @brief The top-level `headroom` (dB) from a spec JSON, or 0 if absent.
 *
 * Lets `--from-file` reproduce a recorded `--headroom`; the value is a writer
 * gain, so it lives outside the composer state.
 *
 * @param json  The spec text, NUL-terminated.
 * @return The `headroom` value in dB; 0.0 when the key is absent or the
 *         text does not parse as JSON.
 */
double dp_wfm_spec_headroom(const char *json);

/**
 * @brief A ready-to-edit example spec in the canonical --from-file schema.
 *
 * Returns a representative multi-segment template — an inline tone, an
 * RRC-shaped QPSK-from-bits burst with a trailing gap, and a two-source
 * additive `sum` mix — serialised with dp_wfm_spec_to_json(), so it is valid by
 * construction and round-trips through dp_wfm_compose_from_json() unchanged. It
 * therefore doubles as a working starting point for `wfmgen --from-file`, not
 * just documentation: dump it, edit the fields, feed it back.
 *
 * @return malloc'd JSON (caller frees), or NULL on allocation failure.
 */
char *dp_wfm_spec_template_json(void);

/**
 * @brief Read a frame description from its JSON form.
 *
 * The form a scene's `"frame"` key holds, and what `wfmgen --frame FILE`
 * reads — one reader for both: `{"fields": [...], "stages": [...]}`. A field
 * with bits is its Field text, `"spec"` (`"0x1ACFFC1D"`, `"pn:31:5*4"`); a
 * derived field is its `"bits"` and the `"derived_by"` stage (index plus
 * one). A stage names its `"kind"` (`"crc16"`, `"rs"`, `"randomise"`,
 * `"conv"`, `"interleave"`, or a number from `DP_WFM_STAGE_USER` up) and its
 * cover as `"first_field"`/`"n_fields"`, plus `"depth"`, `"unit_bits"` and
 * `"emit_num"`/`"emit_den"` where the kind uses them.
 *
 * A malformed description is REFUSED, never salvaged: a frame read wrong
 * builds a waveform that looks fine and is not the one described. Whether
 * it lays out is a separate question, asked by `dp_wfm_source_frame_error()`
 * once a source carries it.
 *
 * @param json  the frame object, NUL-terminated.
 * @param why   receives a static reason on failure; may be NULL.
 * @return the description, owning its literal bits (free it with
 *         dp_wfm_frame_free()), or NULL if the text is not a frame object.
 *
 * @code
 * const char       *why;
 * dp_wfm_frame_desc_t *d = dp_wfm_frame_from_json (
 *     "{\"fields\": [{\"name\": \"sync\", \"spec\": \"0x1ACFFC1D\"},"
 *     "              {\"name\": \"data\", \"spec\": \"pn:31:5*4\"}]}",
 *     &why);
 * if (!d)
 *   fprintf (stderr, "error: %s\n", why);
 * // d->n_fields == 2; d->field[1].reps == 4
 * dp_wfm_frame_free (d);
 * @endcode
 */
dp_wfm_frame_desc_t *dp_wfm_frame_from_json (const char  *json,
                                             const char **why);

/**
 * @brief Free a description returned by dp_wfm_frame_from_json(), bits and
 *        all. NULL is a no-op.
 *
 * Also frees a copy from dp_wfm_frame_copy(). It frees every field's `bits`
 * and then @p d itself, so never pass a description the caller filled in
 * its own storage (dp_wfm_frame_fixed()).
 *
 * @param d  The description, or NULL.
 *
 * @code
 * dp_wfm_frame_free (dp_wfm_frame_from_json ("{\"fields\": []}", NULL));
 * dp_wfm_frame_free (NULL);   // nothing to free
 * @endcode
 */
void dp_wfm_frame_free(dp_wfm_frame_desc_t *d);

/**
 * @brief Refuse text for the retired `sync=`: a sync word is a field of the
 *        frame description.
 *
 * The coercion hook of the `sync` tombstone: ANY `str` reaching it is
 * refused, and a non-empty array is refused by @ref dp_wfm_source_error, so
 * `sync=` fails whatever it is given and the sentence names `frame=`.
 *
 * @param text    the str (unused: every str is refused).
 * @param out     unused.
 * @param max_out unused.
 * @param why     receives the sentence.
 * @return 0.
 */
size_t dp_wfm_source_sync_refuse_text(const char *text, uint8_t *out,
                                      size_t max_out, const char **why);

/**
 * @brief Refuse text for the retired `crc=`: a CRC is a stage of the frame
 *        description.
 *
 * As @ref dp_wfm_source_sync_refuse_text, for `crc=`. `crc="none"` is
 * refused too: it would otherwise be a spelling that works forever with no
 * way to retire it.
 *
 * @param text    the str (unused: every str is refused).
 * @param out     unused.
 * @param max_out unused.
 * @param why     receives the sentence.
 * @return 0.
 */
size_t dp_wfm_source_crc_refuse_text(const char *text, uint8_t *out,
                                     size_t max_out, const char **why);

/**
 * @brief Why `--sync` / `--crc` / `--acq-code` cannot frame this source, or
 *        NULL.
 *
 * The CLI's flags spell the common frame, which needs a waveform that carries
 * a bit stream and, off dsss, a data source to fill it. Said once here and
 * used by the same refusal inside @ref dp_wfm_source_frame_error, so the
 * flags and a bare source give one answer. A dsss burst needs neither.
 *
 * @param src  the source.
 * @return a static sentence naming the fix, or NULL.
 */
const char *dp_wfm_framing_flags_error(const dp_wfm_source_t *src);

/**
 * @brief The common frame as a description: `[preamble x reps | sync |
 *        data | crc]`, built by the ONE function that builds it.
 *
 * Used by the bridge (a scene's or Python's `acq_code` + data, with no sync
 * word and no CRC) and by `wfmgen` for `--sync` and `--crc`, which are sugar
 * for these fields. The preamble is a field for an unspread source and is
 * NOT one for a spread burst: a DSSS preamble is sent unspread outside the
 * description. The description borrows `src`'s and `sync`'s sequences.
 *
 * @param src   the source (its `acq_code`, `acq_reps`, `data`,
 *              `data_from_file` and `data_len` are read).
 * @param sync  the sync word, or NULL for none.
 * @param crc   non-zero appends a CRC-16 over the payload.
 * @param d     receives the description.
 * @return 0, or -1 when it does not lay out.
 */
int dp_wfm_source_common_frame (const dp_wfm_source_t *src,
                                const dp_wfm_seq_t *sync, int crc,
                                dp_wfm_frame_desc_t *d);

/**
 * @brief Refuse text for a source's bit field: an object takes bits.
 *
 * A composer source's bit fields (`payload`, `sync`, `acq_code`,
 * `data_code`) take BITS on the Python face -- a `uint8` array, bytes or a
 * sequence of 0/1 -- and module helpers make them from other forms:
 * `field_bits(text)` for the Field grammar, `cvt.hex_to_bin`,
 * `cvt.bytes_to_bin`. A `str` is refused rather than read, so the object
 * has one shape and the Field grammar one door. The text faces (the CLI, a
 * scene) keep reading a Field through dp_wfm_field_parse().
 *
 * It has the shape of dp_wfm_field_bits() because the binding calls it
 * where that would be called (just-makeit's `coerce_str_fn`), and it always
 * refuses: it returns 0 and sets @p why to its one static reason.
 *
 * @param text     ignored.
 * @param out      never written.
 * @param max_out  ignored.
 * @param why      receives the static reason; may be NULL.
 * @return 0, always.
 *
 * @code
 * const char *why;
 * size_t      n = dp_wfm_source_bits_refuse_text ("0101", NULL, 0, &why);
 * // n == 0; why names field_bits()
 * @endcode
 */
size_t dp_wfm_source_bits_refuse_text(const char *text, uint8_t *out,
                                      size_t max_out, const char **why);

/**
 * @brief Refuse text for a source's `frame=`: it takes a description.
 *
 * The frame face of dp_wfm_source_bits_refuse_text(). A source's `frame=`
 * takes a `FrameDesc` or a `Frame` on the Python face, and a `str` is
 * refused rather than read as JSON; a description written as JSON is a
 * scene's `"frame"` key, read by dp_wfm_frame_from_json(). It has the shape
 * of that reader because the binding calls it where the reader would be
 * called (just-makeit's owned-pointer `parse_fn` with `parse_why`).
 *
 * @param text  ignored.
 * @param why   receives the static reason; may be NULL.
 * @return NULL, always.
 *
 * @code
 * const char *why;
 * dp_wfm_frame_desc_t *d = dp_wfm_frame_refuse_text ("{\"fields\": []}", &why);
 * // d == NULL; why names FrameDesc
 * @endcode
 */
dp_wfm_frame_desc_t *dp_wfm_frame_refuse_text (const char  *text,
                                               const char **why);

/**
 * @brief Write a description as its JSON frame object, the text
 *        dp_wfm_frame_from_json() reads back.
 *
 * The same writer a scene's `"frame"` key uses, so the two cannot spell a
 * description differently: a literal field is its Field text, a derived
 * field its `bits` and `derived_by`, a stage its kind and cover.
 *
 * @param d  the description; NULL gives NULL.
 * @return a NUL-terminated string the caller releases with free().
 *
 * @code
 * dp_wfm_frame_desc_t *d
 *     = dp_wfm_frame_from_json ("{\"fields\": [{\"spec\": \"1010\"}]}", NULL);
 * char *text = dp_wfm_frame_to_json (d);
 * // text: {"fields":[{"spec":"0xa"}],"stages":[]}
 * free (text);
 * dp_wfm_frame_free (d);
 * @endcode
 */
char *dp_wfm_frame_to_json(const dp_wfm_frame_desc_t *d);

/**
 * @brief Deep-copy a description: the struct and each literal field's bits.
 *
 * A source borrows its description; a holder that must outlive the
 * caller's (the composer, a Python `Synth`) takes a copy instead, and
 * releases it with dp_wfm_frame_free(). A later change to the original,
 * or freeing it, does not reach the copy.
 *
 * @param d  the description to copy; NULL gives NULL.
 * @return the owned copy.
 *
 * @code
 * dp_wfm_frame_desc_t *a
 *     = dp_wfm_frame_from_json ("{\"fields\": [{\"spec\": \"1010\"}]}", NULL);
 * dp_wfm_frame_desc_t *b = dp_wfm_frame_copy (a);
 * dp_wfm_frame_free (a);   // b is unaffected
 * // b->field[0].seq.len == 4
 * dp_wfm_frame_free (b);
 * @endcode
 */
dp_wfm_frame_desc_t *dp_wfm_frame_copy(const dp_wfm_frame_desc_t *d);

/**
 * @brief Build a composer from a JSON spec string (for --from-file).
 *
 * dp_wfm_compose_from_json_why() with no reason channel. A relative
 * `data_from_file` resolves against the caller's working directory.
 *
 * @param json  The spec text, NUL-terminated (docs/schema/wfmgen.schema.json).
 * @return Composer state (caller dp_wfm_compose_destroy()s it), or NULL on
 *         parse error / bad type / no segments / a refused scene.
 */
dp_wfm_compose_state_t *dp_wfm_compose_from_json(const char *json);

/**
 * @brief The same, but able to say why a FRAME was refused.
 *
 * A spec is the interface most likely to be hand-written, and a NULL return
 * is the one answer that cannot teach anything. This runs
 * @ref dp_wfm_source_frame_error over every parsed source before handing them to
 * the composer — which asks the same question and would refuse either way —
 * so the reason survives the boundary as a sentence instead of a pointer.
 *
 * Beyond the frame rule, every dp_wfm_scene_error() rule reports this way,
 * as do the reader's own refusals: an unknown or retired key, a source with
 * no known `"type"`, a Field that does not parse, an `"fs"` at the top
 * level instead of per segment. Text that is not JSON at all, or has no
 * non-empty `"segments"` array, is still a bare NULL: those are cJSON's to
 * describe, and duplicating its diagnostics here would be a second opinion
 * about the same text. So, for now, are a segment carrying both `"sum"`
 * and `"type"`, an empty `"sum"` array, and an allocation or synth
 * failure: each returns NULL with @p why left NULL.
 *
 * @param json  the spec.
 * @param why   optional; set to NULL first, then to the reason when the
 *              scene is refused. Most reasons are static; two kinds are
 *              formatted into a thread-local buffer, valid until this
 *              thread reads another scene: one naming the caller's text
 *              (an unknown key), and a `"data_from_file"` that cannot be
 *              read or is not the data its record sent. Never freed by
 *              the caller. Passing NULL makes this exactly
 *              @ref dp_wfm_compose_from_json.
 * @return Composer state, or NULL on parse error / bad type / no segments /
 *         a refused frame.
 */
dp_wfm_compose_state_t *dp_wfm_compose_from_json_why(const char *json,
                                               const char **why);

/**
 * @brief dp_wfm_compose_from_json_why(), reading a scene that lives in @p base.
 *
 * A source's relative `"data_from_file"` is the scene's: it resolves against
 * @p base, the directory the scene was read from, so a scene and its data
 * move together and replay from anywhere. NULL (as from_json_why passes)
 * leaves a relative path relative to the caller's working directory.
 *
 * @param json  the scene's text.
 * @param base  the scene's directory, or NULL.
 * @param why   optional; receives a static reason for a refusal.
 * @return the composer, or NULL.
 *
 * @code
 * const char *why = NULL;
 * dp_wfm_compose_state_t *c = dp_wfm_compose_from_json_at (
 *     "{\"segments\":[{\"type\":\"tone\",\"num_samples\":8}]}", ".",
 *     &why);
 * if (!c)
 *   return 1;
 * dp_wfm_compose_destroy (c);
 * @endcode
 */
dp_wfm_compose_state_t *dp_wfm_compose_from_json_at(const char *json,
                                                    const char *base,
                                                    const char **why);

/**
 * @brief dp_wfm_compose_from_json_at(), replaying a record by its data.
 *
 * A `--record` stores each data source's truth as `"data_sent"`: the
 * frames, the fill bits padding the last, the idle frames, and for a file
 * or stdin the bits read and their `dp_hash64` (docs/design/frames.md,
 * "Sending"). A replay identifies a file by that content, not by its name:
 *
 * - a `"data_from_file"` whose `"data_sent"` carries a hash is refused
 *   unless the file's length in bits and hash are the record's. The reason
 *   names the file and both hashes;
 * - a `"data_from_file": "-"` is a run read from stdin, whose octets are
 *   gone. It is refused unless @p data_file names the file that held
 *   them, which is then checked the same way. `-` again is refused: a pipe
 *   could only be checked after it had been sent;
 * - a @p data_file that no `"-"` source takes is refused: a scene carries
 *   its own data.
 *
 * Every check is made before anything is built. A scene with no hash (one
 * written by hand) replays its files unchecked.
 *
 * @param json       the scene's text.
 * @param base       the scene's directory, or NULL.
 * @param data_file  the file a record's stdin is replayed from
 *                   (`--data-from-file` given again), as typed: relative to
 *                   the working directory, not to @p base. NULL for none.
 * @param why        optional; receives the reason for a refusal. A
 *                   mismatch's names the numbers, so it is formatted into
 *                   a thread-local buffer, valid until this thread reads
 *                   another scene; never freed by the caller.
 * @return the composer, or NULL.
 *
 * @code
 * const char *why = NULL;
 * dp_wfm_compose_state_t *c = dp_wfm_compose_from_json_data (
 *     "{\"segments\":[{\"type\":\"bits\",\"data_from_file\":\"-\"}]}",
 *     NULL, NULL, &why);
 * if (c || !why) // stdin with no file given again: refused, with a reason
 *   return 1;
 * @endcode
 */
dp_wfm_compose_state_t *dp_wfm_compose_from_json_data(const char *json,
                                                      const char *base,
                                                      const char *data_file,
                                                      const char **why);

/**
 * @brief Build a composer from a JSON spec file.
 *
 * @ref dp_wfm_compose_from_file_why with no reason channel. A relative
 * `data_from_file` in the scene resolves against the scene file's own
 * directory.
 *
 * @param path  The spec file.
 * @return Composer state (caller dp_wfm_compose_destroy()s it), or NULL on
 *         read/parse error or a refused scene.
 */
dp_wfm_compose_state_t *dp_wfm_compose_from_file(const char *path);

/**
 * @brief @ref dp_wfm_compose_from_file, able to say why a scene was refused.
 *
 * Reads @p path and hands its text to @ref dp_wfm_compose_from_json_at with
 * the file's directory as the base, so the reason is that function's: a
 * retired key or a refused frame, named. A file that cannot be opened gives
 * NULL and leaves @p why untouched.
 *
 * @param path  the spec file.
 * @param why   optional; as for @ref dp_wfm_compose_from_json_why.
 * @return Composer state, or NULL on read/parse error / a refused scene.
 */
dp_wfm_compose_state_t *dp_wfm_compose_from_file_why(const char *path,
                                                     const char **why);

#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_COMPOSE_H */
