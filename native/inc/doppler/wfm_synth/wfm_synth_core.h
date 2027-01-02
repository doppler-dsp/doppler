/**
 * @file wfm_synth_core.h
 * @brief Synth component API.
 *
 * Lifecycle: create -> `[step / steps / reset]*` -> destroy
 *
 * Example:
 * @code
 * dp_wfm_synth_state_t *obj = dp_wfm_synth_create(0, 1000000.0, 0.0, 100.0, 0, 1, 8, 7, 0);
 * float _Complex y = dp_wfm_synth_step(obj);
 * dp_wfm_synth_destroy(obj);
 * @endcode
 */
#ifndef DP_WFM_SYNTH_CORE_H
#define DP_WFM_SYNTH_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#include "doppler/fir/fir_core.h"
#include "doppler/lo/lo_core.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/pn/pn_core.h"
#include "doppler/resamp/resamp_core.h"
#include <math.h> /* log10/powf/sqrtf in create_impl */
#include "doppler/gold/gold_core.h"
#include "doppler/wfm/wfm_dsp.h" /* dp_wfm_dsss_cont_edge: the symbol clock */
#include "doppler/mpsk/mpsk_core.h" /* dp_mpsk_constellation — the ONE bit->symbol map */
#include "doppler/cvt/cvt_core.h"
#ifdef __cplusplus
extern "C" {
#endif

/** Waveform type discriminant (the `type` create argument / --type choice). */
enum {
    DP_WFM_SYNTH_TONE = 0,  /* continuous-wave complex tone (LO)        */
    DP_WFM_SYNTH_NOISE = 1, /* complex AWGN only                        */
    DP_WFM_SYNTH_PN = 2,    /* BPSK-modulated PN m-sequence chips       */
    DP_WFM_SYNTH_BPSK = 3,  /* BPSK over PN-sourced data bits           */
    DP_WFM_SYNTH_QPSK = 4,  /* Gray-coded QPSK over PN-sourced data     */
    DP_WFM_SYNTH_CHIRP = 5, /* linear-FM sweep f_start→f_end (no symbols) */
    DP_WFM_SYNTH_BITS = 6,  /* user bit pattern, oversampled, sent once  */
    DP_WFM_SYNTH_SYMBOLS
    = 7,                /* user complex-symbol stream, oversampled + cycled */
    DP_WFM_SYNTH_DSSS = 8, /* two-code DSSS burst: repeated preamble +
                           spread frame, installed by
                           dp_wfm_synth_set_dsss_chips();
                           OR a continuous asynchronous stream when a
                           symbol_rate is supplied (dp_wfm_synth_set_dsss_cont).
                           The two modes share this one type — a symbol_rate
                           discriminates, no tenth waveform type. */
    DP_WFM_SYNTH_FRAMES = 9, /* finished frames of samples from a frame
                             callback, installed by dp_wfm_synth_attach_frames();
                             nothing in it is OFDM or any standard's: the
                             `ofdm` face type selects it */
};

/** Continuous-DSSS data-symbol source (dp_wfm_synth_set_dsss_cont's data_mode). */
enum
{
  DP_WFM_DSSS_DATA_NONE = 0, /* code-only: constant bit 0 -> the pure code */
  DP_WFM_DSSS_DATA_BITS = 1, /* a payload sent once, or a data source's bits */
  DP_WFM_DSSS_DATA_PRBS = 2, /* bits from the seeded PN LFSR (regenerable) */
};

/** `cur_data` once a continuous stream's data has ended: not a bit, so the
 *  chips are silent from then on, and it is a byte of the serialized state
 *  like the bit it replaces. */
#define DP_WFM_DSSS_ENDED 2u

/** SNR threshold, in dB, at and above which no AWGN is generated at all.
 *
 * snr >= this means "clean": no AWGN child is created (the common case — a
 * clean waveform shouldn't pay the noise cost). 100 dB SNR is the default
 * and is numerically clean anyway. Lower --snr to add noise. (type=noise
 * always generates AWGN regardless.) */
#define DP_WFM_SYNTH_SNR_CLEAN 100.0

/** The sample rate of a Synth that is given none: 1.0, so `freq` is in cycles
 *  a sample, as a segment's, the command line's and a scene file's are
 *  (#DP_WFM_SEGMENT_FS_DEFAULT). The `fs` init param's default
 *  (`default_raw`).
 *  For an ofdm source 1.0 means "not given", given on purpose or not, and
 *  becomes the bandwidth (dp_wfm_source_ofdm_defaults()): it is no whole
 *  multiple of 20, 10 or 5 MHz, so ofdm could never render at it. */
#define DP_WFM_SYNTH_FS_DEFAULT 1.0

/**
 * @brief Bits carried by one symbol of @p type — the `bps` an Eb/No needs.
 *
 * QPSK carries two, everything else one. DSSS is one because its payload is
 * BPSK, which is what makes `ebno == esno` for a DSSS source. For
 * DP_WFM_SYNTH_BITS the type alone cannot say: the modulation arrives with the
 * pattern, and dp_wfm_synth_set_bits() applies it.
 *
 * @param type  Waveform type, one of the DP_WFM_SYNTH_* values.
 * @return 2 for DP_WFM_SYNTH_QPSK, 1 for every other type (including an
 *         out-of-range value).
 */
JM_FORCEINLINE int
dp_wfm_synth_bps (int type)
{
  return (type == DP_WFM_SYNTH_QPSK) ? 2 : 1;
}

/**
 * @brief Convert a per-symbol or per-bit SNR to SNR over the full sample rate.
 *
 * **The one place this arithmetic lives.** A noise amplitude is always
 * referenced to fs, so every SNR mode is a conversion into that: an Es/N0
 * spreads the symbol's energy over @p span samples, and an Eb/No does the same
 * after first multiplying by the bits the symbol carries. Getting it wrong is
 * silent — the waveform is still a waveform, at an SNR nobody asked for — so
 * having it written twice is how a generator and a composer come to place
 * different noise for the same requested number.
 *
 * @param mode  RESOLVED mode: 1 fs, 2 Eb/No, 3 Es/No. Never 0 (auto) — see
 *              below.
 * @param bps   Bits per symbol, from dp_wfm_synth_bps().
 * @param span  Samples one symbol's energy is spread over. A value <= 0 is
 *              treated as 1 (no spreading).
 * @param snr   The requested figure, in dB, in @p mode's reference.
 * @return      SNR in dB over fs, ready for dp_awgn_amplitude_for_snr().
 *
 * **`auto` and `span` are deliberately the CALLER's**, and that is not an
 * oversight: they are the two things that legitimately differ. `wfm_synth`
 * resolves `auto` to fs for a DSSS source because at create() time it cannot
 * do better — the codes attach afterwards, so the spreading factor that sets
 * the symbol span is not yet known — while the composer resolves the same
 * source to Es/No and passes the true span (`sf * sps` for a burst, or
 * `fs/symbol_rate` for a continuous asynchronous stream, which coincide only
 * in the synchronous case that mode exists to avoid). Those differences are
 * inputs, not a second formula.
 * @code
 * // Es/No 12 dB at 8 samples/symbol -> 2.969 dB over fs
 * double fs_db = dp_wfm_synth_snr_over_fs (3, 1, 8.0, 12.0);
 * // the same figure read as Eb/No on QPSK is 3.010 dB hotter
 * double eb_db = dp_wfm_synth_snr_over_fs (2, dp_wfm_synth_bps (DP_WFM_SYNTH_QPSK),
 *                                       8.0, 12.0);
 * @endcode
 */
JM_FORCEINLINE double
dp_wfm_synth_snr_over_fs (int mode, int bps, double span, double snr)
{
  double s = (span > 0.0) ? span : 1.0;
  if (mode == 2) /* Eb/No */
    return snr + 10.0 * log10 ((double)bps) - 10.0 * log10 (s);
  if (mode == 3) /* Es/No */
    return snr - 10.0 * log10 (s);
  return snr; /* over fs */
}

/**
 * @brief The MLS primitive polynomial table — pn's, reached by its old name.
 *
 * The table itself moved to `pn/pn_core.h` (`dp_pn_mls_poly`), because the
 * convention it encodes is dp_pn_create()'s tap mask and not the synth's. This
 * spelling is retained for the call sites that already use it; it forwards and
 * holds no table of its own, so the two cannot disagree.
 *
 * @param n  LFSR register length in bits.
 * @return The canonical maximal-length tap polynomial for an @p n-bit
 *         register (dp_pn_create()'s tap-mask convention), or 0 for an
 *         @p n outside 2..64 (the table has no entry).
 */
JM_FORCEINLINE uint64_t
dp_wfm_synth_mls_poly(uint32_t n)
{
    return dp_pn_mls_poly(n);
}
/**
 * @brief Where a BITS synth's next frame (or a dsss burst's next burst)
 *        comes from, in place of the cycle.
 *
 * Called when the synth has read the last of its `n` bits: write the next
 * frame's `n` bits into @p bits and return 0, or return non-zero when the
 * data has ended. The frame length never changes, which is what lets the
 * synth refill its own buffer in place. See dp_wfm_synth_set_refill().
 */
typedef int (*dp_wfm_synth_refill_fn)(void *user, uint8_t *bits, size_t n);

/**
 * @brief A frame source's own state triplet, over its `user` pointer.
 *
 * What lets a synth that pulls its frames serialize: the synth carries the
 * frame in play, and nests the source's position as this triplet's
 * self-validating sub-blob (dp_state.h). `state_bytes` returning 0 is a
 * refusal, and `refusal` says why (a static sentence). A table, not four
 * arguments, because one is shared by every source of a kind (static
 * storage: the synth keeps the pointer). See dp_wfm_synth_set_refill_state().
 */
typedef struct {
    /** Bytes the source's position serializes to (envelope included), or 0
     *  to refuse serialization. */
    size_t (*state_bytes)(const void *user);
    /** Write the source's position into @p blob, which holds exactly
     *  state_bytes(user) bytes. */
    void (*get_state)(const void *user, void *blob);
    /** Restore the source's position from @p blob; DP_OK on success, any
     *  other value rejects the blob (the synth then returns
     *  DP_ERR_INVALID and keeps its frame). */
    int (*set_state)(void *user, const void *blob);
    /** A static sentence saying why state_bytes() returned 0; may be NULL
     *  (the synth then gives a generic reason). */
    const char *(*refusal)(const void *user);
} dp_wfm_synth_refill_state_t;

/** The most samples one frame may occupy: 2^24 (128 MB of cf32). A frame is
 *  allocated whole, at install and again, transiently, by set_state. */
#define DP_WFM_SYNTH_FRAME_MAX ((size_t)1 << 24)

/**
 * @brief Renders one frame: a frame's bits in, the frame's samples out.
 *
 * Called by the synth when it needs the next frame (see
 * dp_wfm_synth_attach_frames()): it has just drawn @p n_bits bits from the bit
 * refill and now asks for @p n_out samples. A pure function of the callback's
 * own configuration, @p bits and @p frame, and it may be called from
 * dp_wfm_synth_set_state() as well as in play: that call re-renders the frame
 * in play from the restored bits and index, so a callback must not assume it
 * is called only in play order, once per frame.
 *
 * A callback that carries configuration (a seed, a window, a rate) attaches a
 * dp_wfm_synth_refill_state_t through dp_wfm_synth_attach_frames_state() whose
 * get_state writes that configuration: without it a blob restored into a
 * source with another configuration re-renders a different frame and nothing
 * refuses. The triplet's bytes are configuration, never running state (a
 * callback has none beyond @p frame): dp_wfm_synth_set_state() compares the
 * blob's sub-blob byte for byte with the live renderer's get_state and refuses
 * any difference, and never calls the triplet's set_state, so a refusal leaves
 * the renderer as it was.
 *
 * **A frame that spills into the next** (an OFDM window's tail past a
 * continuous carrier's frame boundary) stays a pure function: the synth is
 * given the spill's length with dp_wfm_synth_attach_frames_overlap(), the
 * renderer then writes @p n_out = the frame's samples plus that many more,
 * and the synth adds those last samples onto the start of the next frame.
 * The tail is the synth's running state, carried in its blob, so a restore
 * reproduces the frame an unsplit run produced.
 *
 * @param user    The pointer given to dp_wfm_synth_attach_frames().
 * @param frame   The index of the frame being rendered: 0 for the first frame
 *                the callback renders. (The blob holds the count rendered.)
 * @param bits    The frame's @p n_bits bits, each 0 or 1.
 * @param n_bits  Their count, fixed at install.
 * @param out     Receives exactly @p n_out samples: the frame's, then its
 *                overlap's, if one is set. Unit mean power is this
 *                function's contract: the carrier and the noise are applied
 *                after it, and a frame's idle gap, if it has one, is zeros at
 *                its end, which the power does not count.
 * @param n_out   The samples one frame occupies plus the overlap, fixed at
 *                install.
 * @return 0 for a frame rendered, non-zero for a frame refused. A refusal ends
 *         the data as a refill's end does (`data_ended` latches, the output is
 *         silence from then on), and dp_wfm_synth_frames_refused() says it was
 *         a refusal.
 */
typedef int (*dp_wfm_synth_frame_fn)(void *user, uint64_t frame,
                                  const uint8_t *bits, size_t n_bits,
                                  float _Complex *out, size_t n_out);

/**
 * @brief Synth state: one streaming waveform source.
 *
 * Allocate with dp_wfm_synth_create(), configure with the set_* calls, and
 * release with dp_wfm_synth_destroy(). Fields are public for the inline
 * kernels in this header; treat them as read-only and change them through
 * the API. "config" fields are set by create() or a setter and survive
 * dp_wfm_synth_reset(); "running" fields are the stream position.
 */
typedef struct {
    int wtype;   /**< config: waveform type, a DP_WFM_SYNTH_* value */
    int nsps;    /**< config: samples per symbol (per chip for dsss), >= 1
                      after create() (a smaller `sps` is clamped to 1) */
    int sym_pos; /**< running: sample index within the held symbol,
                      0..nsps-1; 0 means the next sample latches a new
                      symbol (unused by the polyphase shaper path) */
    float cur_re; /**< running: real (I) part of the held symbol; 1.0 for
                       tone/chirp, else 0.0 until the first latch */
    float cur_im; /**< running: imaginary (Q) part of the held symbol */
    double chirp_f0;   /**< config: chirp start frequency, cycles/sample
                            (`freq / fs`) */
    double chirp_fend; /**< config: chirp end frequency, cycles/sample
                            (`f_end / fs`) */
    double chirp_k;    /**< config: chirp slope, cycles/sample per sample;
                            0 until dp_wfm_synth_set_chirp_span() pins it */
    double chirp_ph;   /**< running: chirp carrier phase, cycles, in [0, 1) */
    size_t chirp_n;    /**< running: samples generated into the sweep; the
                            frequency holds at the end once it reaches
                            chirp_span */
    size_t chirp_span; /**< config: sweep length in samples; 0 = not pinned
                            (the chirp holds its start frequency) */
    uint8_t * bits; /**< pattern buffer (0/1 per byte), owned: the bits
                         pattern, a dsss burst's chips, or a continuous dsss
                         payload; a refill rewrites it with each frame */
    size_t n_bits;  /**< config: length of `bits` (one frame), in bits */
    size_t bit_idx; /**< running: read cursor into `bits`; stops at
                         n_bits (never wraps) */
    int bit_mod;    /**< config: bits per symbol for the pattern: 0 = 0/1
                         amplitude line, 1 = BPSK, 2 = QPSK, 3 = 8PSK */
    int noise_bps;  /**< config: the SNR was given as Eb/N0, and the noise is
                         placed for this many bits per symbol (set_bits moves
                         it with the modulation); 0 = given any other way */
    float _Complex * symbols; /**< config: type=symbols stream, owned */
    size_t n_symbols;         /**< config: length of `symbols` */
    size_t sym_read_idx;      /**< running: read cursor into `symbols`;
                                   wraps (the stream cycles) */
    /* continuous asynchronous DSSS (type=dsss + symbol_rate > 0):
       chips_per_symbol == 0 means burst mode (the fields below are unused). */
    double chips_per_symbol; /**< config: chip_rate / symbol_rate
                                  (non-integer); 0 = burst mode */
    uint8_t * code;          /**< config: spreading code (0/1), owned */
    size_t n_code;           /**< config: spreading code length in chips */
    int data_mode;           /**< config: DP_WFM_DSSS_DATA_{NONE,BITS,PRBS} */
    size_t code_only_symbols; /**< config: pure-code symbols opening each
                                   frame */
    size_t frame_symbols;     /**< config: frame length in symbols;
                                   0 = no window */
    uint64_t chip_n;         /**< running: chips emitted so far */
    uint64_t sym_idx;        /**< running: current data-symbol index */
    uint64_t next_edge;      /**< derived: first chip of symbol sym_idx + 1
                                (dp_wfm_dsss_cont_edge); not serialized --
                                set_state recomputes it from sym_idx */
    uint8_t cur_data;        /**< running: data bit latched for this symbol
                                  (0/1), or DP_WFM_DSSS_ENDED */
    dp_fir_state_t * fir;    /**< dense RRC FIR (non-power-of-two sps
                                  fallback), owned; NULL = no shaping */
    /* Polyphase RRC pulse shaper: a resamp interpolate-by-sps view over the
       RRC bank, replacing the dense fir (impulse-train + full FIR) with ~sps×
       fewer MACs. Built by dp_wfm_synth_set_rrc when sps is a power of two; the
       dense `fir` is used otherwise. Exactly one of fir/shaper is ever set. */
    dp_resamp_state_t * shaper; /**< polyphase RRC shaper (power-of-two sps),
                                  owned; NULL when unused */
    uint8_t primed;          /**< running: shaper's sps-sample latency
                                  primed */
    dp_lo_state_t * lo;      /**< carrier LO, owned; NULL at freq 0 and
                                  for noise/chirp */
    dp_awgn_state_t * awgn;  /**< noise generator, owned; NULL for a clean
                                  synth (snr >= DP_WFM_SYNTH_SNR_CLEAN) */
    dp_pn_state_t * pn;      /**< PN LFSR, owned: chips/data for pn, bpsk,
                                  qpsk, and the dsss PRBS data; else NULL */
    /* A frame source (dp_wfm_synth_set_refill): NULL sends `bits` once.
       Once it reports the end, `data_ended` latches and every symbol after is zero --
       silence, never a held symbol (a line on the air nobody sent). */
    dp_wfm_synth_refill_fn refill; /**< frame source, or NULL */
    void *refill_user;          /**< argument passed to `refill` */
    void (*refill_free)(void *); /**< frees `refill_user` on detach or
                                      destroy, or NULL */
    /* The refill's state triplet (dp_wfm_synth_set_refill_state); NULL: a
       refill with none, which refuses serialization. */
    const dp_wfm_synth_refill_state_t *refill_state; /**< the refill's state
                                                       triplet, or NULL */
    uint8_t data_ended; /**< running: 1 once the data has ended (pattern
                             spent with no refill, or the refill reported
                             its end); output is silence from then on */
    /* type=frames (dp_wfm_synth_attach_frames): `symbols` holds the frame in play
       (`n_symbols` samples) and `sym_read_idx` is its cursor, which STOPS at
       n_symbols; `bits` (`n_bits`) holds the frame's bits, drawn from `refill`. */
    dp_wfm_synth_frame_fn frames; /**< frame renderer, or NULL */
    void *frames_user;         /**< argument passed to `frames` */
    void (*frames_free)(void *); /**< frees `frames_user`, or NULL */
    const dp_wfm_synth_refill_state_t *frames_state; /**< the renderer's state
                                                       triplet, or NULL */
    uint64_t frames_done; /**< running: frames rendered so far; 0 means no
                               frame is in play */
    uint8_t refused;      /**< running: 1 when the data ended by the renderer
                               refusing a frame (data_ended is 1 too) */
    /* type=frames with an overlap (dp_wfm_synth_attach_frames_overlap): `symbols`
       holds n_symbols + n_overlap samples, the frame in play then its tail,
       and `carry` the tail of the frame before, already added onto the
       frame in play's first n_overlap samples. */
    size_t n_overlap;      /**< config: samples a frame spills into the next */
    float _Complex *carry; /**< running: the previous frame's tail, in the
                                frame in play (n_overlap samples) */
} dp_wfm_synth_state_t;

/**
 * @brief Whether the data has a next bit, without taking it.
 *
 * The bounds check and refill dp_wfm_synth_bit_next() is built on, so the
 * two cannot disagree about where the data ends. A spent
 * pattern draws its next frame here, so a caller that asks ahead draws
 * that frame early: the continuous DSSS code-only window does, once a
 * window, because a window is sent only before more data
 * (dp_wfm_synth_cont_dsss_chip()).
 *
 * @param s  the synth; a type=bits synth with a pattern set.
 * @return 1 if a bit remains (the cursor at it), or 0: the data has ended.
 */
JM_FORCEINLINE int
dp_wfm_synth_bit_ahead(dp_wfm_synth_state_t *s)
{
    if (s->bit_idx < s->n_bits)
        return 1;
    if (s->data_ended)
        return 0;
    /* No source to refill from: the pattern was the whole of the data, sent
       once -- the same end as a source that reports one. */
    if (!s->refill || s->refill(s->refill_user, s->bits, s->n_bits) != 0) {
        s->data_ended = 1;
        return 0;
    }
    s->bit_idx = 0;
    return 1;
}

/**
 * @brief The next bit of the pattern, or none once the data has ended.
 *
 * The cursor STOPS at `n_bits`; it never wraps (doppler#1718: the cycle
 * that sent one pattern again and again is gone). With a refill, that one
 * bounds check finds the frame boundary: the next frame is drawn lazily,
 * when its first bit is due -- the source's counts are frames started, and
 * a paced source is asked when the frame is due. A refill that reports the
 * end latches `data_ended`, and so does the end of a pattern with no
 * refill: it was the whole of the data, sent once. Either way every later
 * call is the slow path's immediate "no bit", and the caller sends silence -- never a line nobody
 * sent. The one place the cursor moves, so the per-sample and block paths
 * cannot disagree about a frame boundary.
 *
 * @param s    the synth; a type=bits synth with a pattern set.
 * @param bit  receives the next bit, 0 or 1, when one is returned.
 * @return 1 with the bit in @p *bit, or 0: the data has ended.
 */
JM_FORCEINLINE int
dp_wfm_synth_bit_next(dp_wfm_synth_state_t *s, unsigned *bit)
{
    if (!dp_wfm_synth_bit_ahead(s))
        return 0;
    *bit = s->bits[s->bit_idx++] ? 1u : 0u;
    return 1;
}


/**
 * @brief Latch the end of a frames synth's data, and drop the tail.
 *
 * Silence follows the end, so the spent frame's tail is never played, and a
 * source attached again starts its first frame as the synth's first frame
 * starts: with no tail. The spent frame's bits may be gone (a source writes
 * its end over them), so a tail kept past the end could not be re-rendered
 * from a blob; none is kept, in a straight run or a restored one.
 *
 * @param s        a type=frames synth.
 * @param refused  1 if the renderer refused the frame, else 0.
 */
JM_FORCEINLINE void
dp_wfm_synth_frames_end(dp_wfm_synth_state_t *s, uint8_t refused)
{
    s->data_ended = 1;
    s->refused    = refused;
    for (size_t k = 0; k < s->n_overlap; k++)
        s->symbols[s->n_symbols + k] = 0.0f;
}

/**
 * @brief Whether the frames synth has a sample to play, drawing the next
 *        frame lazily when the one in play is spent.
 *
 * The sibling of dp_wfm_synth_bit_ahead() and, like it, the one place the
 * cursor moves, so the per-sample and block paths cannot disagree about a
 * frame boundary. The cursor STOPS at `n_symbols`; with it there, the next
 * frame is drawn when its first sample is due: the bit refill is asked for the
 * frame's bits (a refill that reports its end, or no refill or no renderer,
 * latches
 * `data_ended`),
 * then the renderer is called with the count of frames rendered as the index.
 * A renderer that refuses latches `data_ended` and `refused`.
 *
 * @param s  a type=frames synth.
 * @return 1 if a sample remains (the cursor at it), or 0: the data has ended.
 */
JM_FORCEINLINE int
dp_wfm_synth_frame_ahead(dp_wfm_synth_state_t *s)
{
    if (s->sym_read_idx < s->n_symbols)
        return 1;
    if (s->data_ended)
        return 0;
    if (!s->frames || !s->refill) {
        dp_wfm_synth_frames_end(s, 0);
        return 0;
    }
    const int ended = s->refill(s->refill_user, s->bits, s->n_bits) != 0;
    /* The synth's bits are 0 or 1 always: the renderer is promised them, and
       the blob carries them, whose restore refuses any other byte. A source
       may write any byte (the bits path normalises on read,
       dp_wfm_synth_bit_symbol), and may write some before it reports its end,
       so they are normalised whatever the refill returns. */
    for (size_t k = 0; k < s->n_bits; k++)
        s->bits[k] = s->bits[k] ? 1u : 0u;
    if (ended) {
        dp_wfm_synth_frames_end(s, 0);
        return 0;
    }
    /* the tail the frame before left, before the render overwrites it */
    for (size_t k = 0; k < s->n_overlap; k++)
        s->carry[k] = s->symbols[s->n_symbols + k];
    if (s->frames(s->frames_user, s->frames_done, s->bits, s->n_bits,
                  s->symbols, s->n_symbols + s->n_overlap) != 0) {
        dp_wfm_synth_frames_end(s, 1);
        return 0;
    }
    for (size_t k = 0; k < s->n_overlap; k++)
        s->symbols[k] += s->carry[k];
    s->frames_done++;
    s->sym_read_idx = 0;
    return 1;
}

/**
 * @brief Next symbol from the user bit pattern — one mapping, every M.
 *
 * **The single home for the bits->symbol map.** It had four copies: two in
 * this header (`dp_wfm_synth_next_symbol` and `dp_wfm_synth_step`) and two in
 * `dp_wfm_synth_steps()`. `dp_wfm_synth_next_symbol`'s own comment says the kernel
 * is shared "so the single-sample and block paths cannot diverge -- they call
 * the SAME function rather than each inlining the arithmetic", and the
 * arithmetic was inlined four times anyway.
 *
 * `bit_mod` is BITS PER SYMBOL, which is what its existing values already mean
 * (1 = BPSK, 2 = QPSK), so M = 1 << bit_mod and 3 = 8PSK extends the numbering
 * rather than reinterpreting it. One symbol's bits are read **MSB-first** into
 * a Gray label and handed to `dp_mpsk_constellation()` -- the library's
 * canonical mapping, and the one `dp_ber_score()` inverts to score bit errors.
 *
 * That shared mapping is the point. The QPSK branches this replaces put `b0`
 * on the I sign and `b1` on the Q sign: the same CONSTELLATION, but two of the
 * four labels swapped against `dp_mpsk_constellation()`. Nothing scored a QPSK
 * bit pattern against truth, so it never produced a wrong number -- but a
 * framed QPSK stream read through the canonical scorer would have shown about
 * half its symbols wrong on a perfectly working receiver, which is the
 * plausible-number failure docs/design/rx-test.md exists to stop.
 *
 * `bit_mod == 0` is not PSK -- it is the 0/1 amplitude line this type has
 * always emitted -- so it keeps its own branch.
 *
 * @param s  Synth state; `bits`/`n_bits` must be non-empty, `bit_idx` advances.
 * @return Unit-modulus constellation point (a unit-amplitude line at
 *         `bit_mod == 0`), which is what Synth's unit-power SNR reference needs.
 */
#ifndef __cplusplus
/* C only: the body uses the C99 complex library, which C++ does not have
   (dp_complex.h, "From C++"). A C++ caller uses dp_wfm_synth_steps(). */
JM_FORCEINLINE float _Complex
dp_wfm_synth_bit_symbol(dp_wfm_synth_state_t *s)
{
    unsigned g = 0u, b = 0u;
    int      k;
    if (s->bit_mod <= 0) {
        if (!dp_wfm_synth_bit_next(s, &b))
            return 0.0f + 0.0f * I; /* silence after the data */
        return (b ? 1.0f : 0.0f) + 0.0f * I;
    }
    for (k = 0; k < s->bit_mod; k++) { /* MSB-first within the symbol */
        if (!dp_wfm_synth_bit_next(s, &b)) {
            /* Silence once the data has ended -- never a held symbol, a
               line on the air nobody sent. A symbol the end cuts short is
               completed with zero bits: the frame did not divide into
               symbols, and the zeros only finish the symbol it started. */
            if (k == 0)
                return 0.0f + 0.0f * I;
            b = 0u;
        }
        g = (g << 1) | b;
    }
    return dp_mpsk_constellation(g, 1 << s->bit_mod);
}
#endif /* !__cplusplus */

/**
 * @brief One continuous-DSSS chip: `code[n % n_code] ^ data`, as a BPSK sign.
 *
 * The per-chip kernel shared by `dp_wfm_synth_step` and `dp_wfm_synth_steps` (and the
 * manifest `impl`), so the single-sample and block paths cannot diverge — they
 * call the SAME function rather than each inlining the arithmetic. Advances the
 * code clock (`n % n_code`) and the INDEPENDENT symbol clock (`floor(n /
 * chips_per_symbol)`) off one running chip counter; at each symbol boundary it
 * refreshes the data bit from the configured source (constant 0 for code-only,
 * the next payload bit, or the next PN bit). Non-integer `chips_per_symbol` is
 * what makes symbol edges land mid-epoch — the asynchronicity.
 *
 * With a frame set (`dp_wfm_synth_set_dsss_window`), the frame lives on the
 * SYMBOL clock: of every `frame_symbols` symbols, the first
 * `code_only_symbols` carry data 0 — the pure code — and the rest carry the
 * payload, whose index counts data symbols only, so the bits run on across
 * frames. The symbol clock never restarts: it is the same free-running
 * `floor(n / chips_per_symbol)` with or without a window, so a frame edge
 * falls at whatever chip phase that clock puts it — the chip and data clocks
 * have no fixed relation, and no frame edge is synchronous with a code epoch.
 * `frame_symbols == 0` is the windowless stream, bit for bit. A window opens
 * only before more data: once a payload has sent its last bit the stream is
 * silent from the next symbol on, window or not, so it ends where
 * dp_wfm_source_data_samples() says its run does.
 *
 * Requires `chips_per_symbol >= 1` (chip rate >= symbol rate, always true for a
 * real DSSS waveform), so the symbol index advances by 0 or 1 per chip and the
 * PN is never asked to skip.
 *
 * @param s  A type=dsss synth configured by dp_wfm_synth_set_dsss_cont()
 *           (`code` set, `chips_per_symbol >= 1`); `chip_n`, `sym_idx`,
 *           `next_edge`, `cur_data` and the data cursor advance.
 * @return The chip as a BPSK level: +1.0f for `code ^ data == 0`, -1.0f
 *         for 1, or 0.0f (silence) once the data has ended.
 */
JM_FORCEINLINE float
dp_wfm_synth_cont_dsss_chip(dp_wfm_synth_state_t *s)
{
    uint64_t n = s->chip_n;
    /* The symbol clock is dp_wfm_dsss_cont_edge's, the one every caller
       shares: a symbol opens on its edge chip, and cps >= 1 means at most
       one edge per chip. One call per symbol, not a division per chip. */
    if (n == 0 || n >= s->next_edge) {
        const uint64_t sym = n ? s->sym_idx + 1u : 0u;
        s->sym_idx         = sym;
        s->next_edge = dp_wfm_dsss_cont_edge(sym + 1u, s->chips_per_symbol);
        const uint64_t F = s->frame_symbols, W = s->code_only_symbols;
        if (n && s->cur_data == DP_WFM_DSSS_ENDED) {
            /* the data has ended: silent for good, window or not */
        } else if (F && sym % F < W) {
            /* The pure-code window, the code at +polarity -- but only
               before more data. A window after a payload's last bit is not
               sent (the run ends before it: dp_wfm_source_data_samples), so
               a payload asks ahead before opening one. */
            s->cur_data = (s->data_mode == DP_WFM_DSSS_DATA_BITS
                           && !dp_wfm_synth_bit_ahead(s))
                              ? DP_WFM_DSSS_ENDED
                              : 0u;
        } else if (s->data_mode == DP_WFM_DSSS_DATA_PRBS) {
            s->cur_data
                = s->pn ? dp_pn_step (s->pn) : 0u; /* data symbols only */
        } else if (s->data_mode == DP_WFM_DSSS_DATA_BITS) {
            /* the next bit through the one cursor, one per data symbol --
               the code-only window takes none -- from a data source
               (doppler#1719) or a payload sent once (doppler#1718); once
               there is none, DP_WFM_DSSS_ENDED: silence, for good */
            unsigned b  = 0u;
            s->cur_data = dp_wfm_synth_bit_next(s, &b) ? (uint8_t)b
                                                    : DP_WFM_DSSS_ENDED;
        } else {
            s->cur_data = 0u; /* code-only: the pure code, +code polarity */
        }
    }
    uint8_t code_bit = (uint8_t)(s->code[n % s->n_code] & 1u);
    s->chip_n        = n + 1;
    if (s->cur_data == DP_WFM_DSSS_ENDED)
        return 0.0f; /* silence after the data's last bit */
    return (code_bit ^ s->cur_data) ? -1.0f : 1.0f;
}

/**
 * @brief Pull the next constellation symbol from the active shaped source.
 *
 * The single symbol-generation point the polyphase pulse shaper feeds from,
 * dispatching on the waveform type exactly as `dp_wfm_synth_step`'s symbol latch
 * does — the PN LFSR (pn/bpsk one chip, qpsk two Gray chips), the user bit
 * pattern (bits, per bit_mod, sent once), the continuous asynchronous DSSS chip, or
 * the cycled complex-symbol stream — and advancing that source's read cursor by
 * one symbol. Only the shaped types (pn/bpsk/qpsk/bits/symbols/dsss, the set
 * `dp_wfm_synth_set_rrc` accepts) reach here, so the shaper draws the *same* symbol
 * sequence the dense-FIR path would; only the pulse-shaping filter differs.
 *
 * @param s  Synth state; the active source's cursor (or PN register)
 *           advances by one symbol.
 * @return The next symbol: a user symbol (symbols), a PSK/0-1 point from
 *         the bit pattern (bits/dsss burst), a ±1 chip (continuous dsss,
 *         pn, bpsk), or a ±1/√2 QPSK point. 0 when the source is empty or
 *         its data has ended.
 */
#ifndef __cplusplus
/* C only: the body uses the C99 complex library, which C++ does not have
   (dp_complex.h, "From C++"). A C++ caller uses dp_wfm_synth_steps(). */
JM_FORCEINLINE float _Complex
dp_wfm_synth_next_symbol(dp_wfm_synth_state_t *s)
{
    const float q = 0.70710678118654752f; /* 1/sqrt(2) — QPSK leg */
    if (s->wtype == DP_WFM_SYNTH_SYMBOLS) {
        float _Complex v = 0.0f + 0.0f * I;
        if (s->symbols && s->n_symbols) {
            v = s->symbols[s->sym_read_idx];
            s->sym_read_idx = (s->sym_read_idx + 1) % s->n_symbols;
        }
        return v;
    }
    if (s->wtype == DP_WFM_SYNTH_BITS || s->wtype == DP_WFM_SYNTH_DSSS) {
        if (s->chips_per_symbol > 0.0) /* continuous DSSS: lazy chip */
            return dp_wfm_synth_cont_dsss_chip(s) + 0.0f * I;
        if (s->bits && s->n_bits) {
            return dp_wfm_synth_bit_symbol(s);
        }
        return 0.0f + 0.0f * I;
    }
    /* pn / bpsk / qpsk: source symbols from the LFSR */
    if (s->wtype == DP_WFM_SYNTH_QPSK) {
        uint8_t b0 = dp_pn_step(s->pn);
        uint8_t b1 = dp_pn_step(s->pn);
        return (b0 ? -q : q) + (b1 ? -q : q) * I;
    }
    uint8_t b = dp_pn_step(s->pn);
    return (b ? -1.0f : 1.0f) + 0.0f * I;
}
#endif /* !__cplusplus */

/**
 * @brief Prime the shaper's delay line so its output aligns with the dense FIR.
 *
 * The polyphase interpolator emits its first meaningful sample only after the
 * delay line fills, so its output lags the dense-FIR path by exactly `nsps`
 * samples. Discarding that many leading outputs once, at stream start (which
 * consumes exactly the first source symbol into the delay line), realigns the
 * shaped waveform to the dense path to float precision — so switching a source
 * to polyphase shaping does not shift downstream sample timing. Idempotent via
 * the `primed` flag; re-armed by `dp_wfm_synth_reset`.
 *
 * @param s  Shaper-attached synth state (`s->shaper != NULL`); consumes
 *           the symbols the first `nsps` outputs need and sets `primed`.
 */
#ifndef __cplusplus
/* C only: calls dp_wfm_synth_next_symbol(), which is C only (dp_complex.h,
   "From C++"). A C++ caller uses dp_wfm_synth_steps(). */
JM_FORCEINLINE void
dp_wfm_synth_shaper_prime(dp_wfm_synth_state_t *s)
{
    size_t left = (size_t)s->nsps;
    while (left) {
        float _Complex syms[64], scratch[64];
        size_t pm = left < 64 ? left : 64;
        size_t need = dp_resamp_interp_inputs_needed(s->shaper, pm);
        for (size_t k = 0; k < need; k++)
            syms[k] = dp_wfm_synth_next_symbol(s);
        dp_resamp_interp_fill(s->shaper, syms, scratch, pm);
        left -= pm;
    }
    s->primed = 1;
}
#endif /* !__cplusplus */

/**
 * @brief Produce `m` polyphase-shaped baseband samples into `out`.
 *
 * The one shaping kernel shared by `dp_wfm_synth_step` (m == 1) and
 * `dp_wfm_synth_steps` (m == block): prime once, generate exactly the
 * `dp_resamp_interp_inputs_needed(shaper, m)` symbols this call consumes into the
 * caller's `syms` scratch, and fill `m` outputs. Because the resampler is
 * block-boundary invariant and both faces call this identical routine, a single
 * m-sample call and m one-sample calls produce bit-identical output — the
 * step()==steps() guarantee. Carrier mix and noise are applied by the caller.
 *
 * @param s     Shaper-attached synth state (`s->shaper != NULL`).
 * @param out   Output buffer, capacity >= @p m.
 * @param m     Number of baseband samples to produce.
 * @param syms  Caller scratch, capacity >= dp_resamp_interp_inputs_needed(s, m).
 */
#ifndef __cplusplus
/* C only: calls dp_wfm_synth_next_symbol(), which is C only (dp_complex.h,
   "From C++"). A C++ caller uses dp_wfm_synth_steps(). */
JM_FORCEINLINE void
dp_wfm_synth_shape(dp_wfm_synth_state_t *s, float _Complex *out, size_t m,
                float _Complex *syms)
{
    if (!s->primed)
        dp_wfm_synth_shaper_prime(s);
    size_t need = dp_resamp_interp_inputs_needed(s->shaper, m);
    for (size_t k = 0; k < need; k++)
        syms[k] = dp_wfm_synth_next_symbol(s);
    dp_resamp_interp_fill(s->shaper, syms, out, m);
}
#endif /* !__cplusplus */

/**
 * @brief Allocate and configure a waveform synthesiser.
 * The synthesiser combines a local oscillator (LO), optional AWGN, and an
 * optional PN LFSR into a single streaming source.  One call to
 * dp_wfm_synth_step() or dp_wfm_synth_steps() advances all sub-components in lock-step.
 * SNR >= DP_WFM_SYNTH_SNR_CLEAN (100 dB) skips AWGN entirely — clean waveforms
 * pay no noise overhead.  When ``snr_mode`` is "auto" the library picks the
 * natural reference: Es/No for modulated types (BPSK, QPSK), fs-band SNR
 * for tone/noise/PN.
 *
 * @param type  Waveform type: 0=tone, 1=noise, 2=pn, 3=bpsk, 4=qpsk,
 *              5=chirp, 6=bits, 7=symbols, 8=dsss, 9=frames (see
 *              dp_wfm_synth_attach_frames()).  The Python binding accepts
 *              strings
 *              "tone"|"noise"|"pn"|"bpsk"|"qpsk"|"chirp"|"bits"|"symbols"|"dsss".
 *              For "bits" attach the pattern with dp_wfm_synth_set_bits(); for
 *              "symbols" attach the complex stream with dp_wfm_synth_set_symbols();
 *              for "dsss" attach the burst with dp_wfm_synth_set_dsss_chips()
 *              after create().
 * @param fs  Sample rate in Hz.  Sets the carrier frequency normalisation
 *              and the noise bandwidth.  Default 1 000 000.0.
 * @param freq  Carrier frequency offset in Hz (−fs/2 … fs/2).  A
 *              complex LO is created only when freq != 0.  For a chirp this
 *              is the start frequency f_start (the instantaneous frequency at
 *              t=0).  Default 0.0.
 * @param snr  Target SNR in dB, interpreted per ``snr_mode``.  Values >=
 *              DP_WFM_SYNTH_SNR_CLEAN (100) disable AWGN.  Default 100.0.
 * @param snr_mode  SNR reference: 0=auto, 1=fs (full-band), 2=ebno,
 *              3=esno.  The Python binding accepts strings
 *              "auto"|"fs"|"ebno"|"esno".  Default 0.
 * @param seed  PRNG seed shared by AWGN and the PN LFSR.  Default 1.
 * @param sps  Samples per symbol for modulated types (BPSK, QPSK, PN; per
 *              chip for dsss).  Ignored for tone/noise.  Values < 1 are
 *              clamped to 1.  Default 8.
 * @param pn_length  LFSR register length; period = 2^pn_length - 1.
 *              With @p pn_poly 0 it must be 2..64 (the MLS table's range).
 *              Default 7 (period 127).
 * @param pn_poly  Galois tap polynomial for the LFSR.  0 means "look up
 *              the canonical MLS polynomial for pn_length" from the
 *              dp_wfm_synth_mls_poly table.  Default 0.
 * @param lfsr  LFSR realization: DP_PN_GALOIS (0) or DP_PN_FIBONACCI (1).
 * @param f_end  Chirp end frequency in Hz (type=chirp only; ignored otherwise).
 *              With ``freq`` as the start, the instantaneous frequency sweeps
 *              linearly from ``freq`` to ``f_end`` over the span set by
 *              dp_wfm_synth_set_chirp_span(), then holds at ``f_end``.  Until a
 *              span is pinned the slope is 0 (a CW tone at ``freq``).
 *              ``f_end < freq`` is a down-chirp.
 *              Default 0.0.
 * @return Heap-allocated state, or NULL on allocation failure, or (for
 *         pn/bpsk/qpsk) when no tap polynomial results — @p pn_poly 0 with
 *         a @p pn_length outside the MLS table — or @p pn_poly has a bit
 *         above the @p pn_length register.  A dsss synth tolerates a bad
 *         PN (it gets none; continuous PRBS data then fails in
 *         dp_wfm_synth_set_dsss_cont()).
 * @note Caller must call dp_wfm_synth_destroy() when done.
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> import numpy as np
 * >>> s = _SynthEngine(type="tone", fs=1.0, freq=0.0, snr=100.0)
 * >>> x = s.steps(4)
 * >>> x.dtype
 * dtype('complex64')
 * >>> x.tolist()
 * [(1+0j), (1+0j), (1+0j), (1+0j)]
 * @endcode
 */
dp_wfm_synth_state_t *dp_wfm_synth_create(int type, double fs, double freq, double snr, int snr_mode, uint32_t seed, int sps, int pn_length, uint64_t pn_poly, int lfsr, double f_end);

/**
 * @brief Pin a chirp's sweep span to @p span samples (no-op for non-chirp).
 *
 * A linear chirp's slope is `(f_end − f_start) / span`, so the span — the
 * number of samples the sweep occupies — must be known before generation. The
 * composer calls this with the source's declared span or the segment length.
 * A synth that is never pinned does not sweep: it holds the start frequency on
 * dp_wfm_synth_step() and dp_wfm_synth_steps() alike, so the waveform never depends
 * on how reads are chunked.  Only the first pin (while the span is still 0)
 * takes effect, so it is safe to call unconditionally after
 * dp_wfm_synth_create(); @p span 0 is a no-op.
 *
 * The span is configuration, not running state: dp_wfm_synth_get_state() does not
 * carry it, so pin a resumed instance exactly as the original was pinned.
 *
 * @param state  Must be non-NULL.
 * @param span   Sweep length in samples (> 0).
 */
void dp_wfm_synth_set_chirp_span(dp_wfm_synth_state_t *state, size_t span);

/**
 * @brief Attach a user bit pattern to a type=bits synth (no-op otherwise).
 *
 * Copies @p n bits (each 0/1) into the synth; @p modulation is the bits per
 * symbol, mapping them to symbols (0=none → 0/1 amplitude, 1=bpsk → ±1,
 * 2=qpsk, 3=8psk: each symbol's bits read MSB-first as a Gray label into
 * `dp_mpsk_constellation()`, see `dp_wfm_synth_bit_symbol`). The pattern is
 * oversampled by the create-time `sps` and sent ONCE: one pass is `n * sps`
 * samples (`n / modulation * sps` for a PSK), and the output is silent after
 * it (doppler#1718 deleted the cycle; a payload that goes on is a data
 * source, dp_wfm_synth_set_refill). Replaces any previous pattern; resets
 * the read position. Safe to call repeatedly.
 *
 * On a synth created with `snr_mode` 2 (Eb/N0) the noise follows
 * @p modulation: at one Eb/N0, QPSK has twice the Es/N0 of BPSK, and 8PSK
 * three times.
 *
 * @param state  Must be non-NULL.
 * @param bits   Array of @p n bytes, each 0 or 1.
 * @param n      Number of bits (> 0).
 * @param modulation  0=none, 1=bpsk, 2=qpsk, 3=8psk.
 * @return 0 on success; -1 on bad args or allocation failure.
 */
int dp_wfm_synth_set_bits(dp_wfm_synth_state_t *state, const uint8_t *bits, size_t n,
                       int modulation);

/**
 * @brief Pull each frame from @p fn instead of cycling the pattern.
 *
 * The pattern set by dp_wfm_synth_set_bits() is the FIRST frame; when its
 * last bit has been read, @p fn writes the next frame's bits into the synth's
 * buffer (the same `n`), and so on. When @p fn reports the end, the synth
 * latches it (dp_wfm_synth_data_ended()) and emits zero -- silence -- from
 * then on. A later dp_wfm_synth_set_bits() detaches the refill.
 *
 * A dsss BURST plays its chips through the same cursor, so it takes a refill
 * too: the pattern is the burst dp_wfm_synth_set_dsss_chips() installed, and
 * @p fn writes the next burst's chips (doppler#1719). A later
 * dp_wfm_synth_set_dsss_chips() detaches it. A CONTINUOUS dsss stream set
 * up with `DP_WFM_DSSS_DATA_BITS` takes one as well: each data symbol reads
 * the next bit through the cursor instead of cycling its payload, the refill
 * writing the next `n` bits, and the chips are silent once it reports the
 * end.
 *
 * A refill attached here has no state of its own, so the synth REFUSES
 * serialization -- dp_wfm_synth_state_bytes() returns 0 and
 * dp_wfm_synth_set_state() is DP_ERR_INVALID -- until the source's
 * triplet is attached with dp_wfm_synth_set_refill_state(): the pulled
 * frame and the source's position are state, and a blob without them
 * would resume the wrong data. dp_wfm_synth_state_refusal() says why.
 *
 * @param state      a type=bits synth with a pattern set, a type=dsss
 *                   burst with its chips set, a continuous one whose
 *                   data_mode is `DP_WFM_DSSS_DATA_BITS`, or a
 *                   DP_WFM_SYNTH_FRAMES synth with its frames installed.
 * @param fn         the frame source; NULL detaches.
 * @param user       passed to @p fn; owned by the synth when @p free_user
 *                   is given, which it calls on detach or destroy.
 * @param free_user  frees @p user, or NULL.
 * @return 0, or -1 if the synth is none of those, or has no pattern (or, for a
 *         DP_WFM_SYNTH_FRAMES synth, has no frames installed).
 *
 * @code
 * #include "doppler/wfm_synth/wfm_synth_core.h"
 * #include <complex.h>
 *
 * // One more 4-bit frame of ones after the first, then the end.
 * static int
 * one_more (void *u, uint8_t *bits, size_t n)
 * {
 *   int *left = u;
 *   if ((*left)-- <= 0)
 *     return 1; // the end
 *   for (size_t i = 0; i < n; i++)
 *     bits[i] = 1;
 *   return 0;
 * }
 *
 * int
 * main (void)
 * {
 *   dp_wfm_synth_state_t *s = dp_wfm_synth_create (
 *       DP_WFM_SYNTH_BITS, 1e6, 0.0, 200.0, 0, 1, 1, 7, 0, 0, 0.0);
 *   int left = 1;
 *   dp_wfm_synth_set_bits (s, (const uint8_t[]){ 0, 1, 0, 1 }, 4, 0);
 *   dp_wfm_synth_set_refill (s, one_more, &left, NULL);
 *   float _Complex x[12];
 *   dp_wfm_synth_steps (s, x, 12); // 0101, then 1111, then silence
 *   const int ok = crealf (x[1]) > 0.5f && crealf (x[4]) > 0.5f
 *                  && cabsf (x[11]) < 1e-3f && dp_wfm_synth_data_ended (s);
 *   dp_wfm_synth_destroy (s);
 *   return ok ? 0 : 1;
 * }
 * @endcode
 */
int dp_wfm_synth_set_refill(dp_wfm_synth_state_t *state, dp_wfm_synth_refill_fn fn,
                         void *user, void (*free_user)(void *));

/**
 * @brief Give the attached refill its state triplet, so the synth serializes.
 *
 * The blob then carries the frame in play (`bits`, which a refill rewrites
 * and so is state, not config) and nests @p ops' sub-blob over the
 * refill's `user`. A later dp_wfm_synth_set_refill() -- any attach or
 * detach -- drops @p ops with the refill it belonged to.
 *
 * @param state  a synth with a refill attached.
 * @param ops    the triplet, in static storage; NULL takes it away.
 * @return 0, or -1 when no refill is attached.
 */
int dp_wfm_synth_set_refill_state(dp_wfm_synth_state_t *state,
                                  const dp_wfm_synth_refill_state_t *ops);

/**
 * @brief Install a frame renderer on a DP_WFM_SYNTH_FRAMES synth.
 *
 * The sample-domain sibling of dp_wfm_synth_set_refill(). set_refill hands the
 * synth bits that its own mapper and pulse shaper turn into samples;
 * dp_wfm_synth_set_symbols() hands it one fixed buffer of symbols to cycle;
 * this hands it a callback that renders a whole frame of finished samples,
 * played as they are (the carrier and the noise applied after), one frame after
 * another, each played once. Nothing here is OFDM or any standard's: it is bits
 * in, samples out.
 *
 * Install order: the synth is created with type DP_WFM_SYNTH_FRAMES, then this
 * call allocates `bits` (@p n_bits bytes) and `symbols` (@p n_out samples) and
 * leaves the cursor at @p n_out (no frame drawn), then dp_wfm_synth_set_refill()
 * installs the bit source (it accepts a DP_WFM_SYNTH_FRAMES synth that has its
 * frames installed), then dp_wfm_synth_set_refill_state() its triplet.
 * `bit_idx` is not used by this type. A shaper, dp_wfm_synth_set_rrc() and
 * dp_wfm_synth_set_symbols() are no-ops for it.
 *
 * The cursor stops at @p n_out and never wraps. The next frame is drawn lazily,
 * when its first sample is due: the bit refill is asked for @p n_bits bits (a
 * refill that reports the end latches `data_ended`), then @p fn renders them.
 * A NULL @p fn detaches the renderer and keeps the frame in play, as
 * dp_wfm_synth_set_refill() with NULL keeps the pattern: the frame plays out
 * and the data ends.
 *
 * Serialization (version 7): the blob holds the frame in play's bits, the count
 * of frames rendered, the cursor, `data_ended` and `refused`; the samples are
 * not in it, and dp_wfm_synth_set_state() re-renders the frame in play from the
 * bits and the count (index count - 1) before it commits, holding two frames of
 * memory while it does, and it refuses before any write a blob whose children,
 * bit source or renderer envelope, bits (a byte above 1), frame length or bit
 * count do not match this synth. The renderer's sub-blob, if it has a triplet,
 * must equal the live renderer's get_state byte for byte; its set_state is not
 * called. Bit-exact for the same build, machine and
 * FFT dispatch. A refusal leaves the bit source and the frame as they were:
 * the carrier and noise children restore before the bit source moves, so a
 * child that refuses can leave only the children before it restored (#2104).
 * dp_wfm_synth_reset() rewinds the cursor to the start of the frame in play,
 * the cursor below @p n_out as set_state defines it, and rewinds neither the
 * frame count nor the data source. With no frame in play (none drawn yet, the
 * frame spent at @p n_out, a refusal or the end of the data) it replays
 * nothing, and a frames synth has no pattern, so reset never clears
 * `data_ended`; `refused` stays with it: both are cleared together when a bit
 * source is attached or detached.
 *
 * The renderer is given bits of 0 and 1 only, and the synth's bits are 0 or 1
 * always: the synth normalises the source's bytes after each draw, including
 * one that reports the end. With a frame in play and no renderer or no bit source
 * attached the synth cannot serialize (dp_wfm_synth_state_refusal()), because a
 * restore could not re-render the frame.
 *
 * @param state      A DP_WFM_SYNTH_FRAMES synth.
 * @param fn         The renderer; NULL detaches.
 * @param user       Passed to @p fn; owned by the synth when @p free_user is
 *                   given, which it calls on detach or destroy.
 * @param free_user  Frees @p user, or NULL.
 * @param n_bits     Bits one frame is rendered from, > 0.
 * @param n_out      Samples one frame occupies, 1 to 2^24 (128 MB of cf32): it
 *                   includes any idle gap, and a larger value is refused.
 * @return 0, or -1 if the synth is not DP_WFM_SYNTH_FRAMES, @p n_bits is 0, @p n_out
 *         is outside its range or an allocation fails.
 */
int dp_wfm_synth_attach_frames(dp_wfm_synth_state_t *state, dp_wfm_synth_frame_fn fn,
                            void *user, void (*free_user)(void *),
                            size_t n_bits, size_t n_out);

/**
 * @brief Give the installed renderer its state triplet.
 *
 * For a renderer that carries configuration: the blob nests @p ops' get_state
 * over the renderer's `user`, and dp_wfm_synth_set_state() refuses a blob whose
 * sub-blob differs from the live renderer's by a byte. The bytes are the
 * renderer's reject keys, never running state: @p ops' set_state is not called
 * (it may be NULL), and a state_bytes of 0 makes
 * the synth refuse to serialize.
 *
 * @param state  a synth with a renderer installed.
 * @param ops    the triplet, in static storage; NULL takes it away.
 * @return 0, or -1 when no renderer is installed.
 */
int dp_wfm_synth_attach_frames_state(dp_wfm_synth_state_t *state,
                                  const dp_wfm_synth_refill_state_t *ops);

/**
 * @brief Let each frame spill @p n_overlap samples into the next.
 *
 * For a continuous signal whose frames overlap at their boundary, as an OFDM
 * window's tail does. The renderer then writes its frame's @p n_out samples
 * (dp_wfm_synth_attach_frames()) followed by @p n_overlap more, and the
 * synth adds those onto the first @p n_overlap samples of the next frame, so
 * the stream is the sum an unsplit render would give. The first frame has
 * nothing added; the last frame's tail is never played. The tail is running
 * state in the synth's blob, and a restore with a frame drawn re-renders it,
 * so a split anywhere resumes bit for bit.
 *
 * @code
 * #include <doppler/wfm_synth/wfm_synth_core.h>
 * #include <string.h>
 *
 * // Each frame is 4 samples of 1, then a 2-sample tail of 0.5.
 * static int
 * ramp (void *u, uint64_t f, const uint8_t *b, size_t nb,
 *       float _Complex *out, size_t n)
 * {
 *   (void)u; (void)f; (void)b; (void)nb;
 *   for (size_t k = 0; k < n; k++)
 *     out[k] = k < 4 ? 1.0f : 0.5f;
 *   return 0;
 * }
 *
 * static int
 * ones (void *u, uint8_t *bits, size_t n)
 * {
 *   (void)u;
 *   memset (bits, 1, n);
 *   return 0;
 * }
 *
 * int
 * main (void)
 * {
 *   // clean (SNR 100 dB or more adds no noise), no carrier
 *   dp_wfm_synth_state_t *s = dp_wfm_synth_create (
 *       DP_WFM_SYNTH_FRAMES, 1e6, 0.0, 100.0, 0, 1, 1, 7, 0, 0, 0.0);
 *   dp_wfm_synth_attach_frames (s, ramp, NULL, NULL, 1, 4);
 *   dp_wfm_synth_attach_frames_overlap (s, 2);
 *   dp_wfm_synth_set_refill (s, ones, NULL, NULL);
 *   float _Complex x[8];
 *   dp_wfm_synth_steps (s, x, 8);
 *   // the second frame starts 1.5, 1.5: its own 1 plus the first's tail
 *   int bad = x[3] != 1.0f || x[4] != 1.5f || x[5] != 1.5f || x[6] != 1.0f;
 *   dp_wfm_synth_destroy (s);
 *   return bad;
 * }
 * @endcode
 *
 * @param state      a DP_WFM_SYNTH_FRAMES synth with a renderer attached and
 *                   no frame drawn yet.
 * @param n_overlap  samples a frame spills, 0 (none, the default) to the
 *                   frame's length.
 * @return 0, or -1 with no renderer, a frame already drawn, or @p n_overlap
 *         past the frame's length.
 */
int dp_wfm_synth_attach_frames_overlap(dp_wfm_synth_state_t *state,
                                    size_t n_overlap);

/**
 * @brief Whether the data ended by the renderer refusing a frame.
 * @param state  the synth.
 * @return 1 if the renderer refused a frame, 0 if not (the data may still have
 *         ended by the bit source's end).
 */
int dp_wfm_synth_frames_refused(const dp_wfm_synth_state_t *state);

/**
 * @brief Why the synth's state cannot be serialized, or NULL when it can.
 *
 * A refill with no triplet (dp_wfm_synth_set_refill_state()), or a source
 * whose triplet refuses -- a pipe, whose delivered octets are gone. The
 * reason is static, as every refusal's is.
 *
 * @param state  Must be non-NULL.
 * @return NULL when the synth can serialize (always, with no refill
 *         attached), else a static, NUL-terminated sentence the caller
 *         must not free: the synth's own text for a refill with no
 *         triplet, or the triplet's `refusal()` (a generic sentence when
 *         that is NULL) when its `state_bytes()` returns 0.
 */
const char *dp_wfm_synth_state_refusal(const dp_wfm_synth_state_t *state);

/**
 * @brief Whether the synth's data has ended.
 *
 * Latches when an attached frame source reports its end, or when a
 * pattern with no refill has sent its last bit; the output is silence from
 * then on. dp_wfm_synth_reset() clears it only when no refill is attached;
 * dp_wfm_synth_set_refill() (attach or detach) clears it too.
 *
 * @param state  Must be non-NULL.
 * @return 1 once the data has ended, else 0 (always 0 before the first
 *         sample).
 */
int dp_wfm_synth_data_ended(const dp_wfm_synth_state_t *state);

/**
 * @brief Install an assembled two-code DSSS burst as the chip pattern.
 *
 * The burst is assembled from a frame DESCRIPTION by
 * `dp_wfm_dsss_desc_chips()` (`wfm/wfm_frame.h`) -- an unmodulated preamble
 * (`acq_code` repeated `acq_reps` times, the coherent acquisition target)
 * followed by every bit of the assembled frame XOR-spread by the distinct
 * `data_code` -- and installed here as the synth's BPSK chip stream, each
 * chip held for the create-time `sps` samples, i.e. `sps` is samples per
 * *chip* here. The common frame `sync | payload | CRC-16` is
 * `dp_wfm_frame_fixed()`; a coded burst is any other description. This is
 * the transmit side of `BurstDemod`'s frame contract: the same codes, sync
 * word, and payload length hand to `dp_burst_demod_create_desc` (as a frame
 * description) and `dp_burst_demod_set_preamble` on receive.
 *
 * One pass of the pattern is one burst (`n_chips * sps` samples), sent once
 * like the bits pattern, and silence after it -- the composer sizes a dsss
 * segment's on-time to exactly one burst, or one per frame of a data source
 * (dp_wfm_synth_set_refill). Replaces any previous
 * pattern; resets the read position. Chips are copied; @p chips stays the
 * caller's.
 *
 * NOTE: `snr_mode` semantics — the raw engine's create-time esno refers to
 * the *chip* (the output symbol). The Segment/Synth faces convert a
 * data-symbol Es/N0 (`snr_mode="esno"`) to the over-fs value with
 * `10*log10(sf*sps)` before create; see `dp_wfm_snr_over_fs()`.
 *
 * @param state    Synth (no-op unless `wtype == DP_WFM_SYNTH_DSSS`).
 * @param chips    Burst chips, one per byte (0/1), BPSK-mapped by the synth.
 * @param n_chips  Chip count; must be non-zero.
 * @return 0 on success, -1 on a NULL/empty pattern or allocation failure.
 */
int dp_wfm_synth_set_dsss_chips(dp_wfm_synth_state_t *state, const uint8_t *chips,
                             size_t n_chips);


/**
 * @brief Configure a type=dsss synth for CONTINUOUS ASYNCHRONOUS generation.
 *
 * The continuous counterpart to dp_wfm_synth_set_dsss_chips(): the same `type="dsss"`
 * waveform, switched to the endless mode by supplying `chips_per_symbol` (=
 * `chip_rate / symbol_rate`). One waveform type, one discriminator — no tenth
 * entry in the five hand-maintained name tables `wfm_names.h` records rotting
 * once already.
 *
 * **Lazy, not materialised.** Chips are generated per sample by
 * `dp_wfm_synth_cont_dsss_chip` off a running counter, so the stream is
 * genuinely endless — there is no pattern length to pick and the standalone
 * `Synth` face works unbounded. The data-symbol source is chosen by @p
 * data_mode:
 *   - `DP_WFM_DSSS_DATA_NONE` — code-only: the pure spreading code, no data.
 *   - `DP_WFM_DSSS_DATA_BITS` — @p data, one bit per data symbol, sent ONCE:
 *     the chips are silent after its last bit (doppler#1718).
 *   - `DP_WFM_DSSS_DATA_PRBS` — the synth's own seeded PN (create it in
 *   create();
 *     a receiver regenerates the bits via `doppler.wfm.PN`).
 *
 * The burst frame parameters have no meaning here (no preamble, sync, or CRC);
 * the caller rejects that combination upstream rather than ignoring it (see
 * wfmgen's `--symbol-rate` validation), so this function does not revisit it.
 *
 * @param state       Synth (no-op unless `wtype == DP_WFM_SYNTH_DSSS`).
 * @param code        Spreading code chips (0/1), length @p code_len; copied.
 * @param code_len    Spreading code length in chips (> 0) — the SF.
 * @param chips_per_symbol  Chips per data symbol (>= 1), `chip_rate /
 *                    symbol_rate`. Non-integer is the normal, asynchronous case.
 * @param data_mode   DP_WFM_DSSS_DATA_{NONE,BITS,PRBS}.
 * @param data        Payload bits (0/1) for DP_WFM_DSSS_DATA_BITS, length
 *                    @p n_data; copied. Ignored (may be NULL) otherwise.
 * @param n_data      Payload length in bits (> 0 for DP_WFM_DSSS_DATA_BITS).
 * @return 0 on success; -1 on invalid geometry or allocation failure.
 */
int dp_wfm_synth_set_dsss_cont(dp_wfm_synth_state_t *state, const uint8_t *code,
                            size_t code_len, double chips_per_symbol,
                            int data_mode, const uint8_t *data, size_t n_data);

/**
 * @brief Give the continuous DSSS stream a frame with a pure-code window.
 *
 * The frame is on the DATA clock: of every @p frame_symbols symbols, the
 * first @p code_only_symbols carry the pure spreading code and no data, and
 * the rest carry the payload, running on from the previous frame. The symbol
 * clock is the stream's own free-running one (see
 * dp_wfm_synth_cont_dsss_chip), so a frame edge lands at whatever chip phase
 * it lands at: the chip and data clocks have no fixed relation, and no frame
 * edge is synchronous with a code epoch. This is the multi-emitter waveform's
 * frame — 450 code-only symbols then 4500 of data in the application it was
 * written for — and the searcher's coherent depth is what the window makes
 * possible.
 * Configuration, not running state: reset() keeps it. Like every setter's
 * value it travels in the state blob (v5), so a synth restored without this
 * call resumes the framed stream; a blob whose window breaks the rule below
 * is refused. The order against dp_wfm_synth_set_dsss_cont() does not
 * matter.
 *
 * @param state              Synth (no-op unless `wtype == DP_WFM_SYNTH_DSSS`).
 * @param code_only_symbols  Pure-code symbols opening each frame, at most
 *                           @p frame_symbols. Equal to it means code only,
 *                           for ever.
 * @param frame_symbols      Frame length in symbols; **0 means no window** —
 *                           the stream exactly as without this call.
 * @return 0 on success (and for a non-dsss synth); -1 if
 *         @p code_only_symbols exceeds a non-zero @p frame_symbols.
 */
int dp_wfm_synth_set_dsss_window(dp_wfm_synth_state_t *state,
                              size_t code_only_symbols, size_t frame_symbols);

/**
 * @brief Attach a complex-symbol stream to a type=symbols synth (no-op else).
 *
 * Copies @p n complex symbols into the synth. Each symbol **is** the
 * constellation point — there is no bit→symbol mapping, so this generalises
 * every modulation (pi/4-QPSK, QAM, custom shaping) into "compute the symbols,
 * pass them in". The stream is oversampled by the create-time `sps` and
 * **cycled** to fill whatever length `dp_wfm_synth_steps()` requests (one pass is
 * `n * sps` samples), and is RRC-shaped when `dp_wfm_synth_set_rrc()` is active.
 * Replaces any previous stream; resets the read position. Safe to call
 * repeatedly.
 *
 * @param state    Must be non-NULL.
 * @param symbols  Array of @p n complex symbols (copied).
 * @param n        Number of symbols (> 0).
 * @return 0 on success; -1 on bad args or allocation failure.
 * @code
 * >>> import numpy as np
 * >>> from doppler.wfm import _SynthEngine, rrc_taps
 * >>> s = _SynthEngine(
 * ...     type="symbols", fs=1.0, freq=0.0, snr=100.0, sps=4)
 * >>> syms = np.array([1+0j, 1j, -1+0j, -1j], np.complex64)
 * >>> s.set_symbols(syms)
 * >>> np.array_equal(s.steps(16)[::4], syms)  # each held for sps samples
 * True
 * @endcode
 */
int dp_wfm_synth_set_symbols(dp_wfm_synth_state_t *state,
                          const float _Complex *symbols, size_t n);

/**
 * @brief Enable RRC pulse shaping on a symbol synth
 *        (pn/bpsk/qpsk/bits/symbols/dsss).
 *
 * Replaces the default rectangular sample-and-hold with a root-raised-cosine
 * pulse: the symbol-rate impulse train is filtered by @p taps (a real FIR of
 * @p ntaps coefficients, typically `dp_wfm_rrc_taps(beta, sps, span)`). The taps
 * are scaled by sqrt(sps) internally for unit transmit power, so every caller
 * passes the raw taps and gets byte-identical shaping. No-op for types with no
 * symbol stream (tone/noise/chirp). Replaces any existing shaper and clears its
 * delay line.
 *
 * A power-of-two `sps` builds a polyphase interpolator (`shaper`, the same
 * convolution at ~sps× fewer MACs); any other `sps` builds the dense FIR
 * (`fir`). The `sps` used is the synth's `nsps` at the time of this call.
 *
 * @param state  Must be non-NULL.
 * @param taps   Real FIR taps (copied).
 * @param ntaps  Number of taps (> 0).
 * @return 0 on success (and, doing nothing, for tone/noise/chirp); -1 on
 *         NULL/empty taps or allocation failure, leaving any previous
 *         shaper in place.
 */
int dp_wfm_synth_set_rrc(dp_wfm_synth_state_t *state, const float *taps,
                      size_t ntaps);

/**
 * @brief Destroy a synth instance and release all memory.
 * Frees the FIR/shaper, LO, AWGN and PN sub-objects and the pattern,
 * symbol and code buffers, calls an attached refill's `free_user`, then
 * frees the struct itself.  NOT NULL-safe: the implementation dereferences
 * @p state unconditionally.
 *
 * @param state  Pointer to heap-allocated state; must be non-NULL.
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> s = _SynthEngine(type="tone", fs=1.0, freq=0.0, snr=100.0)
 * >>> s.destroy()   # explicit teardown; no exception
 * @endcode
 */
void dp_wfm_synth_destroy(dp_wfm_synth_state_t *state);

/**
 * @brief Reset Synth to its post-create state.
 * Resets the LO phase accumulator, AWGN internal state, and PN LFSR
 * register to their initial values so the output sequence is perfectly
 * reproducible from sample 0.  Also rewinds the bit/symbol cursors, the
 * chirp phase and the continuous-DSSS clocks, and clears the shaper's
 * delay line.  Configuration (patterns, codes, window, RRC taps, chirp
 * span) is kept.  With a refill attached the data-ended latch is NOT
 * cleared and the rewound cursor replays the frame in the buffer (the
 * last one pulled), since a pulled source cannot rewind what it consumed.
 * A frames synth replays only a frame in play and never clears the latch
 * (dp_wfm_synth_attach_frames()).
 *
 * @param state  Must be non-NULL.
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> import numpy as np
 * >>> s = _SynthEngine(type="qpsk", sps=4, seed=1, snr=100.0)
 * >>> a = s.steps(16).copy()
 * >>> s.reset()
 * >>> np.array_equal(a, s.steps(16))
 * True
 * @endcode
 */
void dp_wfm_synth_reset(dp_wfm_synth_state_t *state);

/**
 * @brief Reseed only the additive-noise (AWGN) generator, leaving the signal
 * (LO / PN code / data / pulse shaping) untouched. A no-op for a synth with no
 * noise. Used by the composer to give each repeat a fresh noise realization
 * while the underlying waveform stays bit-identical.
 * @param state  Synth state (may be NULL).
 * @param seed   New noise RNG seed.
 */
void dp_wfm_synth_reseed_noise(dp_wfm_synth_state_t *state, uint32_t seed);

/**
 * @brief Generate n noise-only samples — the synth's additive-AWGN term with
 * no signal — continuing the same noise RNG stream dp_wfm_synth_steps() draws
 * from (no reseed, identical chunked awgn call pattern, so a gap rendered
 * here is the seamless continuation of the on-time noise). Writes exact
 * zeros and advances nothing for a clean synth (no AWGN child). Used by the
 * composer to carry a segment's noise floor through its off-time gap.
 * @param state   Synth state (may be NULL — no-op).
 * @param output  n complex samples out.
 * @param n       Sample count.
 */
void dp_wfm_synth_noise_steps(dp_wfm_synth_state_t *state, float _Complex *output,
                           size_t n);

/**
 * @brief Generate one output sample from internal state.
 * Advances the PN LFSR (modulated types only, on symbol boundaries), the
 * LO phase accumulator, and the AWGN engine, then returns the mixed
 * result: ``sym * carrier + noise``.  Inlined and hot-path annotated so
 * tight per-sample loops pay no call overhead.
 *
 * @param state  Must be non-NULL.
 * @return Next output sample (float _Complex).
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> s = _SynthEngine(type="tone", fs=1.0, freq=0.0, snr=100.0)
 * >>> s.step()
 * (1+0j)
 * @endcode
 */
#ifndef __cplusplus
JM_FORCEINLINE JM_HOT float _Complex
dp_wfm_synth_step(dp_wfm_synth_state_t *state)
{
    /* jm: body sourced from [wfm_synth] impl/impl_file in
     * objects/wfm_synth.toml — edit there, not here; `jm apply` overwrites
     * this. */
    float _Complex sym;
    if (state->shaper) {
        /* Polyphase RRC pulse shaping (power-of-two sps). The single shaping
         * kernel dp_wfm_synth_steps() also drives, one output at a time, so step()
         * and the block path agree bit-for-bit (the resampler is block-boundary
         * invariant). Covers every shaped type — the symbol source is dispatched
         * inside dp_wfm_synth_next_symbol(). */
        float _Complex s1[1];
        dp_wfm_synth_shape(state, &sym, 1, s1);
    } else if (state->wtype == DP_WFM_SYNTH_BITS || state->wtype == DP_WFM_SYNTH_DSSS) {
        /* User bit pattern, oversampled sps and sent once: it never wraps, and
         * once it ends (with no refill source) the output is silence. The
         * symbol latch mirrors the PN path but sources bits from bits[bit_idx]
         * instead of the LFSR; bit_mod picks the mapping. A dsss burst is the
         * same machinery over the chip pattern set_dsss_chips() installed. */
        if (state->sym_pos == 0) {
            if (state->chips_per_symbol > 0.0) { /* continuous DSSS: lazy chip */
                state->cur_re = dp_wfm_synth_cont_dsss_chip(state);
                state->cur_im = 0.0f;
            } else if (state->bits && state->n_bits) {
                /* ONE bits->symbol map for every order, shared with
                 * dp_wfm_synth_next_symbol() and dp_wfm_synth_steps(). Inlining it
                 * here is what let the QPSK copy drift into a different label
                 * assignment than dp_mpsk_constellation() -- see
                 * dp_wfm_synth_bit_symbol(). */
                float _Complex bs = dp_wfm_synth_bit_symbol(state);
                state->cur_re     = crealf(bs);
                state->cur_im     = cimagf(bs);
            }
        }
        if (state->fir) {
            /* RRC pulse shaping: the same matched-FIR impulse train as the
             * PN/PSK path, sourced from the bit latch instead of the LFSR. The
             * FIR carries its delay line across calls, so this is chunk-invariant
             * — step() and the block path agree bit-for-bit. */
            float _Complex imp = (state->sym_pos == 0)
                                    ? (state->cur_re + state->cur_im * I)
                                    : (0.0f + 0.0f * I);
            dp_fir_execute(state->fir, &imp, 1, &sym);
        } else {
            sym = state->cur_re + state->cur_im * I; /* rect sample-and-hold */
        }
        if (++state->sym_pos >= state->nsps)
            state->sym_pos = 0;
    } else if (state->wtype == DP_WFM_SYNTH_SYMBOLS) {
        /* User complex-symbol stream: the symbol IS the constellation point (no
         * bit->symbol mapping), oversampled sps and cycled. Generalises every
         * modulation — pi/4-QPSK, QAM, custom — into "compute symbols, pass them".
         * Shares the bits path's latch + FIR/rect machinery; only the source of
         * cur_re/cur_im differs (symbols[sym_read_idx] instead of a bit map). */
        if (state->sym_pos == 0 && state->symbols && state->n_symbols) {
            state->cur_re = crealf (state->symbols[state->sym_read_idx]);
            state->cur_im = cimagf (state->symbols[state->sym_read_idx]);
            state->sym_read_idx
                = (state->sym_read_idx + 1) % state->n_symbols;
        }
        if (state->fir) {
            float _Complex imp = (state->sym_pos == 0)
                                    ? (state->cur_re + state->cur_im * I)
                                    : (0.0f + 0.0f * I);
            dp_fir_execute(state->fir, &imp, 1, &sym);
        } else {
            sym = state->cur_re + state->cur_im * I; /* rect sample-and-hold */
        }
        if (++state->sym_pos >= state->nsps)
            state->sym_pos = 0;
    } else if (state->wtype == DP_WFM_SYNTH_FRAMES) {
        /* A finished frame, played as it is: the helper draws the next one when
         * the cursor reaches the end, and silence follows the data's end. */
        sym = dp_wfm_synth_frame_ahead(state)
                  ? state->symbols[state->sym_read_idx++]
                  : (0.0f + 0.0f * I);
    } else if (state->wtype >= DP_WFM_SYNTH_PN && state->wtype <= DP_WFM_SYNTH_QPSK) {
        if (state->sym_pos == 0) {
            if (state->wtype == DP_WFM_SYNTH_QPSK) {
                uint8_t b0 = dp_pn_step(state->pn);
                uint8_t b1 = dp_pn_step(state->pn);
                const float s = 0.70710678118654752f;
                state->cur_re = b0 ? -s : s;
                state->cur_im = b1 ? -s : s;
            } else { /* pn or bpsk: +-1 */
                uint8_t b = dp_pn_step(state->pn);
                state->cur_re = b ? -1.0f : 1.0f;
                state->cur_im = 0.0f;
            }
        }
        if (state->fir) {
            /* RRC pulse shaping: feed the symbol-rate impulse train (the held
             * symbol at a boundary, zero between) through the matched FIR. The
             * FIR carries its delay line across calls, so this is chunk-invariant
             * — step() and the block path agree bit-for-bit. */
            float _Complex imp = (state->sym_pos == 0)
                                    ? (state->cur_re + state->cur_im * I)
                                    : (0.0f + 0.0f * I);
            dp_fir_execute(state->fir, &imp, 1, &sym);
        } else {
            sym = state->cur_re + state->cur_im * I; /* rect sample-and-hold */
        }
        if (++state->sym_pos >= state->nsps)
            state->sym_pos = 0;
    } else {
        sym = state->cur_re + state->cur_im * I;
    }
    float _Complex carrier = 1.0f + 0.0f * I;
    if (state->lo) {
        dp_lo_steps(state->lo, 1, &carrier, 1);
    } else if (state->wtype == DP_WFM_SYNTH_CHIRP) {
        /* Sweeping carrier: f(n) = f0 + k*n (normalised cycles/sample), held at
         * f_end once the span is reached. Phase accumulates in cycles, wrapped to
         * [0,1) each step so the double keeps precision over a long sweep. The
         * fused sym*carrier + noise below is the *same* expression the tone path
         * (and dp_wfm_synth_steps) uses, so step()/steps() stay byte-identical. */
        double nf = (state->chirp_span && state->chirp_n >= state->chirp_span)
                        ? (double)state->chirp_span
                        : (double)state->chirp_n;
        double w   = state->chirp_f0 + state->chirp_k * nf;
        carrier    = cexpf((float)(6.283185307179586 * state->chirp_ph) * I);
        state->chirp_ph += w;
        state->chirp_ph -= floor(state->chirp_ph);
        state->chirp_n++;
    }
    float _Complex noise = 0.0f + 0.0f * I;
    if (state->awgn)
        dp_awgn_generate(state->awgn, 1, &noise, 1);
    return sym * carrier + noise;
}
/* dp_wfm_synth_step() above is C only: the body uses the C99 complex
   library and calls dp_wfm_synth_shape(), which is C only (dp_complex.h,
   "From C++"). A C++ caller uses dp_wfm_synth_steps(). A plain comment, and
   here rather than above it, because its Doxygen is also the Python
   docstring. */
#endif /* !__cplusplus */

/**
 * @brief Generate a block of output samples.
 * Produces the same stream as @p n calls of dp_wfm_synth_step(), writing
 * each cf32 sample into ``output``, but batched: the LO, AWGN and PN are
 * generated a chunk at a time and the symbol map, carrier mix and noise add
 * are separate passes.  Because the mix and the add round separately, the
 * result can differ from step() by an ULP under -ffast-math on FMA targets
 * (arm64, QPSK); drive one path where byte-for-byte agreement matters.
 * The Python binding returns a freshly allocated NumPy complex64 array;
 * ownership is transferred to the caller.
 *
 * @param state   Initialised Synth state returned by ``dp_wfm_synth_create``.
 * @param output  Output buffer of at least ``n`` cf32 elements.
 * @param n       Number of samples to generate.
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> import numpy as np
 * >>> s = _SynthEngine(type="tone", fs=1.0, freq=0.0, snr=100.0)
 * >>> x = s.steps(4)
 * >>> x.shape, x.dtype
 * ((4,), dtype('complex64'))
 * >>> x.tolist()
 * [(1+0j), (1+0j), (1+0j), (1+0j)]
 * @endcode
 */
void dp_wfm_synth_steps(
    dp_wfm_synth_state_t *state,
    float _Complex          *output,
    size_t               n);

/**
 * @brief Multiply a block by the synth's next output samples.
 * ``out[i] = in[i] * y[i]`` for ``i = 0 .. n-1``, where ``y`` is exactly
 * what dp_wfm_synth_steps() would emit next.  The synth advances by ``n``
 * samples just as dp_wfm_synth_steps(state, ., n) would, EXACTLY: a split call
 * sequence (3 + 5 + n) leaves the same synth state as one call, and the
 * synth samples ``y`` are the same, and ``n == 0`` is a no-op that does not
 * advance it.  The PRODUCT agrees across such sequences to rounding, not to
 * the bit: the compiler may contract the multiply differently on the vector
 * body and the scalar tail, split calls and in place vs out of place (the
 * -ffast-math builds do on arm64; see the note in dp_wfm_synth_steps()), so
 * compare products with a few ulp of ``|in| * |y|``, and drive a single call
 * path where byte-for-byte matters.  ``out`` may equal ``in`` (in place).  No
 * new state, so the state blob is unchanged.
 *
 * This is the general waveform-multiplication operator: with a tone synth it
 * is a rotation, with a chirp synth a swept rotation, with noise a noise
 * multiplier, with PN/BPSK a modulation.
 *
 * @param state  Initialized Synth state returned by ``dp_wfm_synth_create``.
 * @param in     Input block of ``n`` cf32 samples.
 * @param n      Number of samples.
 * @param out    Output block of ``n`` cf32 samples (may be the input block itself).
 * @code
 * >>> from doppler.wfm import Synth
 * >>> import numpy as np
 * >>> s = Synth(type="tone", fs=1.0, freq=0.25)
 * >>> y = s.prod(np.ones(4, np.complex64))
 * >>> bool(np.allclose(y, [1, 1j, -1, -1j], atol=1e-5))
 * True
 * @endcode
 */
void dp_wfm_synth_prod(
    dp_wfm_synth_state_t *state,
    const float _Complex *in,
    size_t                n,
    float _Complex       *out);

/**
 * @brief Start and end frequency of the chirp that sweeps about a center.
 * A chirp with ``freq = *f0``, ``f_end = *f_end`` and
 * dp_wfm_synth_set_chirp_span(n) has instantaneous frequency
 * ``f_mid + rate*u`` (Hz) at sample ``i``, ``u = (i - center)/fs`` seconds,
 * and so multiplies a block by ``exp(j*2*pi*(f_mid*u + rate*u^2/2))`` up to
 * one constant phase (the synth's phase is 0 at sample 0, the formula's at
 * ``u = 0``).  The synth's increment lands after its sample, hence the
 * half-sample in ``*f0``.  Pure arithmetic: no state, nothing allocated.
 *
 * @param fs      Sample rate, Hz (> 0).
 * @param f_mid   Frequency at the center, Hz.
 * @param rate    Sweep, Hz per second.
 * @param n       Samples the sweep spans (pass to set_chirp_span).
 * @param center  Sample index of ``u = 0`` (need not be an integer).
 * @param f0      Out: chirp start frequency, Hz.
 * @param f_end   Out: chirp end frequency, Hz.
 */
void dp_wfm_synth_sweep_ends(double fs, double f_mid, double rate, size_t n,
                             double center, double *f0, double *f_end);

/**
 * @brief Return the active waveform type discriminant.
 * Maps to the DP_WFM_SYNTH_* enum: 0=tone, 1=noise, 2=pn, 3=bpsk, 4=qpsk,
 * 5=chirp, 6=bits, 7=symbols, 8=dsss, 9=frames.
 * Use this to inspect which synthesis path is active at runtime.
 *
 * @param state  Must be non-NULL.
 * @return Integer waveform type index (DP_WFM_SYNTH_TONE ..
 *         DP_WFM_SYNTH_FRAMES), the create-time `type` unless overridden.
 *
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> s = _SynthEngine(type="tone", fs=1e6, freq=1e3, snr=100.0)
 * >>> s.get_wtype()
 * 0
 * @endcode
 */
int dp_wfm_synth_get_wtype(const dp_wfm_synth_state_t *state);

/**
 * @brief Override the waveform type discriminant in-place.
 * Changing wtype does not reinitialise sub-objects (no PN, LO, AWGN or
 * pattern is created or freed), so a type that would read a PN source this
 * engine lacks is refused: PN, BPSK and QPSK read it, and so does every type
 * but symbols, bits and dsss once set_rrc has attached a shaper. create()
 * builds the source only for PN, BPSK and QPSK, and for dsss when its length
 * has an MLS polynomial. A value that is not a waveform type is refused too.
 * set_state asks the same rule of the type a blob carries.
 *
 * @param state  Must be non-NULL.
 * @param val    New wtype value (DP_WFM_SYNTH_TONE .. DP_WFM_SYNTH_FRAMES); a
 *               synth neither enters nor leaves DP_WFM_SYNTH_FRAMES by this
 *               call, which has its buffers and renderer installed or not.
 * @return DP_OK, or DP_ERR_INVALID with @p state unchanged.
 *
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> s = _SynthEngine(type="tone", fs=1e6, freq=1e3, snr=100.0)
 * >>> s.set_wtype(1)
 * >>> s.get_wtype()
 * 1
 * >>> s.set_wtype(2)
 * Traceback (most recent call last):
 *     ...
 * ValueError: set_wtype failed (rc=-4)
 * >>> s.get_wtype()
 * 1
 * @endcode
 */
int dp_wfm_synth_set_wtype(dp_wfm_synth_state_t *state, int val);

/**
 * @brief Return the samples-per-symbol count.
 * For symbol types (PN, BPSK, QPSK, bits, symbols, dsss chips) each
 * symbol is held for nsps consecutive output samples.  For tone/noise/chirp
 * this field is present but unused by the synthesis path.
 *
 * @param state  Must be non-NULL.
 * @return Samples per symbol: the create-time `sps` clamped to >= 1, or
 *         whatever dp_wfm_synth_set_nsps() last stored.
 *
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> s = _SynthEngine(type="qpsk", sps=8, snr=100.0)
 * >>> s.get_nsps()
 * 8
 * @endcode
 */
int dp_wfm_synth_get_nsps(const dp_wfm_synth_state_t *state);

/**
 * @brief Override the samples-per-symbol count in-place.
 * Does not flush the symbol-position counter (sym_pos). A hold at or below
 * the current sym_pos is refused, so when changing sps mid-stream set
 * sym_pos first (0 is always legal), then this: refusing the other order
 * keeps sym_pos inside the hold. Does not rebuild an attached RRC shaper
 * (whose taps and polyphase split were fixed for the nsps at
 * dp_wfm_synth_set_rrc() time) or rescale the noise.
 *
 * @param state  Must be non-NULL.
 * @param val    New nsps value: at least 1, and above the current sym_pos.
 * @return DP_OK, or DP_ERR_INVALID with @p state unchanged.
 *
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> s = _SynthEngine(type="qpsk", sps=8, snr=100.0)
 * >>> s.set_nsps(4)
 * >>> s.get_nsps()
 * 4
 * >>> s.set_nsps(0)
 * Traceback (most recent call last):
 *     ...
 * ValueError: set_nsps failed (rc=-4)
 * @endcode
 */
int dp_wfm_synth_set_nsps(dp_wfm_synth_state_t *state, int val);

/**
 * @brief Return the current position within the current symbol (0..nsps-1).
 * Reaches nsps and wraps to 0 each time a new symbol is latched from the
 * active source (PN LFSR, bit pattern, symbol stream or DSSS chip).
 * Useful for frame alignment: sym_pos==0 on a step boundary means the very
 * next sample begins a fresh symbol.  Not advanced on the polyphase-shaper
 * path (power-of-two sps with RRC), nor for tone/noise/chirp.
 *
 * @param state  Must be non-NULL.
 * @return Symbol position counter (0 <= sym_pos < nsps); 0 after create.
 *
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> s = _SynthEngine(type="qpsk", sps=8, snr=100.0)
 * >>> s.get_sym_pos()
 * 0
 * >>> _ = s.steps(3)
 * >>> s.get_sym_pos()
 * 3
 * @endcode
 */
int dp_wfm_synth_get_sym_pos(const dp_wfm_synth_state_t *state);

/**
 * @brief Override the symbol-position counter in-place.
 * Injecting 0 forces the next dp_wfm_synth_step() to latch a new symbol; any
 * other value fast-forwards into the middle of the current symbol hold.
 *
 * @param state  Must be non-NULL.
 * @param val    New sym_pos value: 0 <= val < nsps.
 * @return DP_OK, or DP_ERR_INVALID with @p state unchanged.
 *
 * @code
 * >>> from doppler.wfm import _SynthEngine
 * >>> s = _SynthEngine(type="qpsk", sps=8, snr=100.0)
 * >>> s.set_sym_pos(3)
 * >>> s.get_sym_pos()
 * 3
 * >>> s.set_sym_pos(8)
 * Traceback (most recent call last):
 *     ...
 * ValueError: set_sym_pos failed (rc=-4)
 * @endcode
 */
int dp_wfm_synth_set_sym_pos(dp_wfm_synth_state_t *state, int val);

/**
 * @brief Return the real part of the current held symbol.
 * For modulated types this is the I component latched at the last symbol
 * boundary (±1 for BPSK/PN, ±1/√2 for QPSK).  For tone the synthesiser
 * initialises cur_re to 1.0 so that the held symbol is a clean unit-power
 * carrier (chirp too); for noise it is 0.0 (noise has no held symbol), as
 * it is for every symbol type before its first latch.
 *
 * @param state  Must be non-NULL.
 * @return Current symbol real (I) component.
 */
float dp_wfm_synth_get_cur_re(const dp_wfm_synth_state_t *state);

/**
 * @brief Override the held-symbol real (I) component in-place.
 * Takes effect on the next dp_wfm_synth_step() within the current symbol hold.
 *
 * @param state  Must be non-NULL.
 * @param val    New cur_re value.
 */
void dp_wfm_synth_set_cur_re(dp_wfm_synth_state_t *state, float val);

/**
 * @brief Return the imaginary part of the current held symbol.
 * For QPSK this is the Q component (±1/√2); for BPSK/PN it is always 0;
 * for tone/noise it is 0.
 *
 * @param state  Must be non-NULL.
 * @return Current symbol imaginary (Q) component.
 */
float dp_wfm_synth_get_cur_im(const dp_wfm_synth_state_t *state);

/**
 * @brief Override the held-symbol imaginary (Q) component in-place.
 * Takes effect on the next dp_wfm_synth_step() within the current symbol hold.
 *
 * @param state  Must be non-NULL.
 * @param val    New cur_im value.
 */
void dp_wfm_synth_set_cur_im(dp_wfm_synth_state_t *state, float val);



/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * composition of optional fir/lo/awgn/pn children (presence-flagged) +
 * running waveform-position scalars + the data-ended latch; a pattern's
 * bits are config restored by create, but a PULLED frame is state: with a
 * refill the blob carries it and nests the refill's own sub-blob. */
/** Magic of a synth state blob's envelope ("WFMS"). */
#define DP_WFM_SYNTH_STATE_MAGIC DP_FOURCC ('W','F','M','S')
/** Layout version of the synth state blob; any other version is refused.
 *
 * v2: + continuous-DSSS chip/symbol clocks; v3: + data_ended, the pulled
   frame and the refill's sub-blob (doppler#1681); v4: the embedded AWGN
   blob is v2, which carries its seed and amplitude, so the synth blob grew
   (#2084). A v3 blob is refused by its version (a clean one has the same
   length, so the version alone refuses it; a noisy one is also refused by
   its length). v5: + the DSSS window (code_only_symbols, frame_symbols),
   dp_wfm_synth_set_dsss_window's value (#2022); a v4 blob is shorter, so
   its length refuses it as well as its version. v6: + wtype, the first
   payload word, set_wtype's value (#2095); a v5 blob is shorter, so its
   length refuses it as well as its version. v7: + frames_done, refused and
   n_out (the frame length), and a presence byte for the frame renderer's triplet with its sub-blob (a v6
   blob is shorter, so its length refuses it as well as its version). v8: +
   the tail carried into the frame in play, n_overlap samples
   (dp_wfm_synth_attach_frames_overlap): a blob from another overlap has
   another length, which refuses it (a v7 blob refuses by its version, and
   by its length when it had an overlap, which v7 could not). v9: + the
   modulation of a bits synth, a reject key: the noise level in the blob was
   placed for it (#4326). A v8 blob is shorter, so its length refuses it as
   well as its version. */
#define DP_WFM_SYNTH_STATE_VERSION 9u
/**
 * @brief Size of this synth's serialized state blob.
 *
 * Envelope + running position (symbol/bit/symbol-stream cursors, chirp
 * phase, DSSS clocks, data-ended latch, DSSS window) + a self-validating
 * sub-blob for each present child (FIR or shaper, LO, AWGN, PN) + with a
 * refill, the frame in play and the refill's own sub-blob. Patterns,
 * codes, RRC taps and chirp geometry are config and are not carried.
 *
 * @param state  Must be non-NULL.
 * @return Blob size in bytes, or 0 when serialization is refused
 *         (dp_wfm_synth_state_refusal() is non-NULL).
 */
size_t dp_wfm_synth_state_bytes (const dp_wfm_synth_state_t *state);
/**
 * @brief Serialize the synth's running state into @p blob.
 *
 * @param state  Must be non-NULL.
 * @param blob   Caller buffer of exactly dp_wfm_synth_state_bytes() bytes.
 *               Nothing is written when serialization is refused.
 */
void dp_wfm_synth_get_state (const dp_wfm_synth_state_t *state, void *blob);
/**
 * @brief Restore running state from a blob made by
 *        dp_wfm_synth_get_state().
 *
 * The blob must come from a synth with the same configuration: same type,
 * the same set of children (FIR/shaper, LO, AWGN, PN) and a refill if and
 * only if this one has one. The DSSS window is restored from the blob.
 * A blob that fails the envelope check (magic, version, endianness, size),
 * carries an invalid window, or whose child set or sub-blobs do not match
 * is rejected; the synth may then be partly overwritten, so reset or
 * re-restore it before use.
 *
 * @param state  Must be non-NULL.
 * @param blob   A blob of dp_wfm_synth_state_bytes(state) bytes.
 * @return DP_OK, or DP_ERR_INVALID on a rejected blob or when the synth
 *         refuses serialization.
 */
int dp_wfm_synth_set_state (dp_wfm_synth_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* WFM_SYNTH_CORE_H */
