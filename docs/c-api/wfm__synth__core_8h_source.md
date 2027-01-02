

# File wfm\_synth\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm\_synth**](dir_3fd4fbfbc7cedac951bbaaf096533da9.md) **>** [**wfm\_synth\_core.h**](wfm__synth__core_8h.md)

[Go to the documentation of this file](wfm__synth__core_8h.md)


```C++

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

enum
{
  DP_WFM_DSSS_DATA_NONE = 0, /* code-only: constant bit 0 -> the pure code */
  DP_WFM_DSSS_DATA_BITS = 1, /* a payload sent once, or a data source's bits */
  DP_WFM_DSSS_DATA_PRBS = 2, /* bits from the seeded PN LFSR (regenerable) */
};

#define DP_WFM_DSSS_ENDED 2u

#define DP_WFM_SYNTH_SNR_CLEAN 100.0

#define DP_WFM_SYNTH_FS_DEFAULT 1.0

JM_FORCEINLINE int
dp_wfm_synth_bps (int type)
{
  return (type == DP_WFM_SYNTH_QPSK) ? 2 : 1;
}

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

JM_FORCEINLINE uint64_t
dp_wfm_synth_mls_poly(uint32_t n)
{
    return dp_pn_mls_poly(n);
}
typedef int (*dp_wfm_synth_refill_fn)(void *user, uint8_t *bits, size_t n);

typedef struct {
    size_t (*state_bytes)(const void *user);
    void (*get_state)(const void *user, void *blob);
    int (*set_state)(void *user, const void *blob);
    const char *(*refusal)(const void *user);
} dp_wfm_synth_refill_state_t;

#define DP_WFM_SYNTH_FRAME_MAX ((size_t)1 << 24)

typedef int (*dp_wfm_synth_frame_fn)(void *user, uint64_t frame,
                                  const uint8_t *bits, size_t n_bits,
                                  float _Complex *out, size_t n_out);

typedef struct {
    int wtype;   
    int nsps;    
    int sym_pos; 
    float cur_re; 
    float cur_im; 
    double chirp_f0;   
    double chirp_fend; 
    double chirp_k;    
    double chirp_ph;   
    size_t chirp_n;    
    size_t chirp_span; 
    uint8_t * bits; 
    size_t n_bits;  
    size_t bit_idx; 
    int bit_mod;    
    int noise_bps;  
    float _Complex * symbols; 
    size_t n_symbols;         
    size_t sym_read_idx;      
    /* continuous asynchronous DSSS (type=dsss + symbol_rate > 0):
       chips_per_symbol == 0 means burst mode (the fields below are unused). */
    double chips_per_symbol; 
    uint8_t * code;          
    size_t n_code;           
    int data_mode;           
    size_t code_only_symbols; 
    size_t frame_symbols;     
    uint64_t chip_n;         
    uint64_t sym_idx;        
    uint64_t next_edge;      
    uint8_t cur_data;        
    dp_fir_state_t * fir;    
    /* Polyphase RRC pulse shaper: a resamp interpolate-by-sps view over the
       RRC bank, replacing the dense fir (impulse-train + full FIR) with ~sps×
       fewer MACs. Built by dp_wfm_synth_set_rrc when sps is a power of two; the
       dense `fir` is used otherwise. Exactly one of fir/shaper is ever set. */
    dp_resamp_state_t * shaper; 
    uint8_t primed;          
    dp_lo_state_t * lo;      
    dp_awgn_state_t * awgn;  
    dp_pn_state_t * pn;      
    /* A frame source (dp_wfm_synth_set_refill): NULL sends `bits` once.
       Once it reports the end, `data_ended` latches and every symbol after is zero --
       silence, never a held symbol (a line on the air nobody sent). */
    dp_wfm_synth_refill_fn refill; 
    void *refill_user;          
    void (*refill_free)(void *); 
    /* The refill's state triplet (dp_wfm_synth_set_refill_state); NULL: a
       refill with none, which refuses serialization. */
    const dp_wfm_synth_refill_state_t *refill_state; 
    uint8_t data_ended; 
    /* type=frames (dp_wfm_synth_attach_frames): `symbols` holds the frame in play
       (`n_symbols` samples) and `sym_read_idx` is its cursor, which STOPS at
       n_symbols; `bits` (`n_bits`) holds the frame's bits, drawn from `refill`. */
    dp_wfm_synth_frame_fn frames; 
    void *frames_user;         
    void (*frames_free)(void *); 
    const dp_wfm_synth_refill_state_t *frames_state; 
    uint64_t frames_done; 
    uint8_t refused;      
    /* type=frames with an overlap (dp_wfm_synth_attach_frames_overlap): `symbols`
       holds n_symbols + n_overlap samples, the frame in play then its tail,
       and `carry` the tail of the frame before, already added onto the
       frame in play's first n_overlap samples. */
    size_t n_overlap;      
    float _Complex *carry; 
} dp_wfm_synth_state_t;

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

JM_FORCEINLINE int
dp_wfm_synth_bit_next(dp_wfm_synth_state_t *s, unsigned *bit)
{
    if (!dp_wfm_synth_bit_ahead(s))
        return 0;
    *bit = s->bits[s->bit_idx++] ? 1u : 0u;
    return 1;
}


JM_FORCEINLINE void
dp_wfm_synth_frames_end(dp_wfm_synth_state_t *s, uint8_t refused)
{
    s->data_ended = 1;
    s->refused    = refused;
    for (size_t k = 0; k < s->n_overlap; k++)
        s->symbols[s->n_symbols + k] = 0.0f;
}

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

dp_wfm_synth_state_t *dp_wfm_synth_create(int type, double fs, double freq, double snr, int snr_mode, uint32_t seed, int sps, int pn_length, uint64_t pn_poly, int lfsr, double f_end);

void dp_wfm_synth_set_chirp_span(dp_wfm_synth_state_t *state, size_t span);

int dp_wfm_synth_set_bits(dp_wfm_synth_state_t *state, const uint8_t *bits, size_t n,
                       int modulation);

int dp_wfm_synth_set_refill(dp_wfm_synth_state_t *state, dp_wfm_synth_refill_fn fn,
                         void *user, void (*free_user)(void *));

int dp_wfm_synth_set_refill_state(dp_wfm_synth_state_t *state,
                                  const dp_wfm_synth_refill_state_t *ops);

int dp_wfm_synth_attach_frames(dp_wfm_synth_state_t *state, dp_wfm_synth_frame_fn fn,
                            void *user, void (*free_user)(void *),
                            size_t n_bits, size_t n_out);

int dp_wfm_synth_attach_frames_state(dp_wfm_synth_state_t *state,
                                  const dp_wfm_synth_refill_state_t *ops);

int dp_wfm_synth_attach_frames_overlap(dp_wfm_synth_state_t *state,
                                    size_t n_overlap);

int dp_wfm_synth_frames_refused(const dp_wfm_synth_state_t *state);

const char *dp_wfm_synth_state_refusal(const dp_wfm_synth_state_t *state);

int dp_wfm_synth_data_ended(const dp_wfm_synth_state_t *state);

int dp_wfm_synth_set_dsss_chips(dp_wfm_synth_state_t *state, const uint8_t *chips,
                             size_t n_chips);


int dp_wfm_synth_set_dsss_cont(dp_wfm_synth_state_t *state, const uint8_t *code,
                            size_t code_len, double chips_per_symbol,
                            int data_mode, const uint8_t *data, size_t n_data);

int dp_wfm_synth_set_dsss_window(dp_wfm_synth_state_t *state,
                              size_t code_only_symbols, size_t frame_symbols);

int dp_wfm_synth_set_symbols(dp_wfm_synth_state_t *state,
                          const float _Complex *symbols, size_t n);

int dp_wfm_synth_set_rrc(dp_wfm_synth_state_t *state, const float *taps,
                      size_t ntaps);

void dp_wfm_synth_destroy(dp_wfm_synth_state_t *state);

void dp_wfm_synth_reset(dp_wfm_synth_state_t *state);

void dp_wfm_synth_reseed_noise(dp_wfm_synth_state_t *state, uint32_t seed);

void dp_wfm_synth_noise_steps(dp_wfm_synth_state_t *state, float _Complex *output,
                           size_t n);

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

void dp_wfm_synth_steps(
    dp_wfm_synth_state_t *state,
    float _Complex          *output,
    size_t               n);

void dp_wfm_synth_prod(
    dp_wfm_synth_state_t *state,
    const float _Complex *in,
    size_t                n,
    float _Complex       *out);

void dp_wfm_synth_sweep_ends(double fs, double f_mid, double rate, size_t n,
                             double center, double *f0, double *f_end);

int dp_wfm_synth_get_wtype(const dp_wfm_synth_state_t *state);

int dp_wfm_synth_set_wtype(dp_wfm_synth_state_t *state, int val);

int dp_wfm_synth_get_nsps(const dp_wfm_synth_state_t *state);

int dp_wfm_synth_set_nsps(dp_wfm_synth_state_t *state, int val);

int dp_wfm_synth_get_sym_pos(const dp_wfm_synth_state_t *state);

int dp_wfm_synth_set_sym_pos(dp_wfm_synth_state_t *state, int val);

float dp_wfm_synth_get_cur_re(const dp_wfm_synth_state_t *state);

void dp_wfm_synth_set_cur_re(dp_wfm_synth_state_t *state, float val);

float dp_wfm_synth_get_cur_im(const dp_wfm_synth_state_t *state);

void dp_wfm_synth_set_cur_im(dp_wfm_synth_state_t *state, float val);



/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * composition of optional fir/lo/awgn/pn children (presence-flagged) +
 * running waveform-position scalars + the data-ended latch; a pattern's
 * bits are config restored by create, but a PULLED frame is state: with a
 * refill the blob carries it and nests the refill's own sub-blob. */
#define DP_WFM_SYNTH_STATE_MAGIC DP_FOURCC ('W','F','M','S')
#define DP_WFM_SYNTH_STATE_VERSION 9u
size_t dp_wfm_synth_state_bytes (const dp_wfm_synth_state_t *state);
void dp_wfm_synth_get_state (const dp_wfm_synth_state_t *state, void *blob);
int dp_wfm_synth_set_state (dp_wfm_synth_state_t *state, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* WFM_SYNTH_CORE_H */
```


