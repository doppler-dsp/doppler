/**
 * @file RateConverter_private.h
 * @brief A matched RateConverter's sizing internals: the lone-symbol eye
 *        and the outputs as a linear map.
 *
 * Kept out of RateConverter_core.h because no caller outside the library
 * needs them: their users are RateSync's sizing and the receivers built on
 * it, in C, and the converter's own tests and validators. A `_private.h`
 * is not exported from the shared library (check_installed_headers.py); a
 * component reaches it through the static archive, as async_dsss_pool
 * reaches async_dsss_receiver_private.h. A public header, and so an
 * inline function in one, must not include it.
 */
#ifndef DP_RATE_CONVERTER_PRIVATE_H
#define DP_RATE_CONVERTER_PRIVATE_H

#include "doppler/RateConverter/RateConverter_core.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Say what dp_RateConverter_consumed() answers, for an owner whose
 *        call ended before the converter's.
 *
 * A down-converter answers with its cascade's count. A call that had no
 * memory for its mix has lost the block (0), and one whose sample the
 * halfband holds has lost nothing (1), and the cascade saw neither.
 *
 * @param s         Must be non-NULL.
 * @param consumed  The answer.
 */
static inline void
dp__RateConverter_set_consumed (dp_RateConverter_state_t *s, size_t consumed)
{
  s->consumed = consumed;
}

/**
 * @brief dp_RateConverter_get_data_eye() for a lone symbol: the same sum
 *        with no neighbor.
 *
 * The rectangle's optimum arms put a lone symbol at their designed place,
 * so on them it reads only what the group delay's instant differs from
 * that by, the arm truncation: under 0.0005 symbol on 1024 arms, 0.0039 on
 * 64 arms at 16 input samples a symbol and two outputs. The root-raised
 * cosine's is not near zero (+0.026 at span 4): its group delay names the
 * arms' centroid, not the pulse's center.
 *
 * @param s  Must be non-NULL.
 * @return As dp_RateConverter_get_data_eye().
 */
double dp_RateConverter_get_lone_eye (const dp_RateConverter_state_t *s);

/**
 * @brief The converter's outputs as a linear map of the symbols and the
 *        noise, from its tables: what a timing detector's statistics are
 *        computed from (docs/design/ratesync-timing.md, 9.4).
 *
 * Output `i` sits `at[i]` symbols after symbol 0's center on the timeline
 * dp_RateConverter_get_data_eye() uses: its instant is the one
 * dp_RateConverter_get_group_delay() names for that place, so the data
 * eye's own output has `at = dp_RateConverter_get_data_eye()`. @p phase
 * places symbol 0 on the bank's grid, a fraction of a bank sample; a loop
 * steered across the arms sees every phase, and a caller averages over
 * it. For symbols `a_j`, `j = n0 .. n0 + n_sym - 1`, of the transmitted
 * pulse at unit amplitude, and complex white noise of variance `s2` a
 * sample at the converter's input,
 *
 *     y_i = sum_j resp[i n_sym + j - n0] a_j + n_i,
 *     E[n_i conj(n_k)] = s2 cov[i n_out + k],
 *
 * exactly, for every symbol the output reads within the range given.
 * `deriv[i]` non-zero reads the derivative bank (the paired call's `dy`)
 * for output `i`; `arm[i]` returns the arm it reads, the index of
 * `ml_c`. `*es` returns the transmitted symbol's energy in input samples,
 * so Es/N0 `gamma` means `s2 = es / gamma`.
 *
 * Computed per call from the tables, as dp_RateConverter_get_data_eye()
 * is: a sizing call made at create, not on the hot path.
 *
 * @param s       A matched converter with derivative tables
 *                (dp_RateConverter_has_derivative()).
 * @param n_out   Outputs described, > 0.
 * @param at      Each output's place, in symbols after symbol 0's center.
 * @param deriv   Each output's bank: 0 the bank, non-zero the derivative
 *                bank; NULL for all 0.
 * @param phase   Symbol 0 on the bank's grid, in [0, 1).
 * @param n0      The first symbol described.
 * @param n_sym   Symbols described, > 0.
 * @param resp    `n_out x n_sym`, row-major.
 * @param cov     `n_out x n_out`, row-major.
 * @param arm     `n_out` arm indices; may be NULL.
 * @param es      The symbol's energy in input samples; may be NULL.
 * @return DP_OK; DP_ERR_INVALID for a bad argument or a converter with no
 *         derivative tables; DP_ERR_MEMORY when memory is refused.
 */
int dp_RateConverter_output_model (const dp_RateConverter_state_t *s,
                                   size_t n_out, const double *at,
                                   const int *deriv, double phase, int n0,
                                   size_t n_sym, double *resp, double *cov,
                                   uint32_t *arm, double *es);

/**
 * @brief The stages ahead of a matched converter's bank as one filter at
 *        its input rate: output `q` of the last of them is
 *        `sum_j g[j] x[a q + b - j]`.
 */
typedef struct
{
  double *g;    /**< the response, `len` taps; owned by its holder */
  size_t  len;  /**< taps in `g` */
  int64_t a; /**< the stages' decimation: output q reads input a q + b */
  int64_t b; /**< the offset of output q's newest input */
} dp_rc_pre_t;

/**
 * @brief What the output model and the eyes read from a matched converter,
 *        built once for a group of reads (#3514).
 *
 * dp_RateConverter_output_model(), dp_RateConverter_get_data_eye() and
 * dp_RateConverter_get_lone_eye() each open one of these, read once and
 * close it. A caller that reads the model many times from one converter
 * opens one with dp_rc_reader_open(), reads it with
 * dp_rc_reader_output_model(), and closes it with dp_rc_reader_close(): the
 * same arithmetic on the same values, so the same bytes, without the
 * per-call build of the stages' response, the root-raised cosine's pulse
 * table and the noise table.
 *
 * **Current.** A reader holds values derived from its converter and
 * pointers into it (the terminal stage's bank, derivative bank and `ml_c`).
 * It is current while the converter's `reader_gen` equals the value it was
 * opened at. The converter changes that counter whenever anything a reader
 * holds may have changed: a set_rate() that rebuilds the plan, and a
 * set_state() that succeeds. A read of a reader that is not current returns
 * DP_ERR_INVALID before it reads any pointer it holds; reopen it.
 * dp_RateConverter_reset(), execute, the CIC word's setters and the AGC's
 * change nothing a reader holds and leave it current.
 *
 * **Lifetime.** Close a reader before its converter is destroyed: a reader
 * cannot tell that its converter is gone, and reading one after is reading
 * freed memory. A reader is never copied, moved or assigned once open: it
 * owns its tables, and a copy would free them twice. dp_rc_reader_open()
 * takes a zeroed or closed reader; one that is open is refused.
 *
 * **Threads.** An open reader is not changed by a read, and each read
 * allocates its own scratch, so several threads may read one reader at once
 * while no thread changes the converter. Open and close are one thread's.
 *
 * Fields are the library's; a caller reads none of them.
 */
typedef struct
{
  const dp_RateConverter_state_t *rc; /**< the converter; NULL when closed */
  uint64_t gen; /**< the converter's reader_gen at open; 0 when closed */
  dp_rc_pre_t p;   /**< the stages ahead of the bank; owns `p.g` */
  const dp_resamp_state_t *rs; /**< the terminal stage, in the converter */
  const double         *c;  /**< the converter's ml_c */
  double cg;       /**< the stages' response's centroid, input samples */
  double S;        /**< one symbol in input samples */
  double bank_sps; /**< one symbol in the terminal stage's inputs */
  double margin;   /**< bank samples the optimum arms' symbol sits deeper */
  int    nn; /**< the neighbors a data eye counts each side */
  double *r; /**< the root-raised cosine's pulse through the stages,
                  r(v0 + i dv); owned; NULL on the rectangle */
  double  v0;     /**< v of `r`'s first sample, input samples */
  double  dv;     /**< `r`'s step, input samples */
  double  center; /**< the bank's content behind its newest tap, less held */
  double  beta;   /**< the pulse's roll-off, for r(v) at its cut */
  double  span;   /**< the pulse's one-sided support, symbols */
  size_t  nr;         /**< samples in `r` */
  double  held;       /**< bank samples get_group_delay() has counted */
  double *rb; /**< the noise ahead of the bank, `nrb` lags; owned; NULL on
                   a reader opened without it */
  size_t  nrb; /**< lags in `rb` */
} dp_rc_reader_t;

/**
 * @brief Open a reader on a matched converter with derivative tables.
 *
 * @param s          The converter. Must outlive the reader.
 * @param with_noise Non-zero to build the noise table the output model
 *                   reads; the eyes read none.
 * @param r          A zeroed or closed reader.
 * @return DP_OK; DP_ERR_INVALID for a NULL argument, a reader that is
 *         already open (it is left as it was), or a converter with no
 *         derivative tables (dp_RateConverter_output_model()'s refusal);
 *         DP_ERR_MEMORY when memory is refused. On a refusal `r` holds
 *         nothing and is closed.
 */
int dp_rc_reader_open (const dp_RateConverter_state_t *s, int with_noise,
                       dp_rc_reader_t *r);

/**
 * @brief Release what a reader holds and zero it. A NULL, zeroed or closed
 *        reader is a no-op; closing twice is safe.
 *
 * @param r  The reader; may be NULL.
 */
void dp_rc_reader_close (dp_rc_reader_t *r);

/**
 * @brief dp_RateConverter_output_model() from an open reader.
 *
 * The same arguments, checks, outputs and bytes, @p r in place of the
 * converter. The arguments are checked first, as the one-call function
 * checks them; then whether the reader is current and opened with the noise
 * table. Both refusals are DP_ERR_INVALID, and nothing is written.
 *
 * @param r      An open reader.
 * @param n_out  As dp_RateConverter_output_model().
 * @param at     As dp_RateConverter_output_model().
 * @param deriv  As dp_RateConverter_output_model().
 * @param phase  As dp_RateConverter_output_model().
 * @param n0     As dp_RateConverter_output_model().
 * @param n_sym  As dp_RateConverter_output_model().
 * @param resp   As dp_RateConverter_output_model().
 * @param cov    As dp_RateConverter_output_model().
 * @param arm    As dp_RateConverter_output_model().
 * @param es     As dp_RateConverter_output_model().
 * @return DP_OK; DP_ERR_INVALID for a bad argument, a reader that is closed,
 *         not current or opened without the noise table; DP_ERR_MEMORY
 *         when its scratch is refused, with nothing written.
 */
int dp_rc_reader_output_model (const dp_rc_reader_t *r, size_t n_out,
                               const double *at, const int *deriv,
                               double phase, int n0, size_t n_sym,
                               double *resp, double *cov, uint32_t *arm,
                               double *es);

/**
 * @brief dp_RateConverter_execute_ctrl_push_tap() with no taps, also
 *        returning where each output sits on the terminal stage's input.
 *
 * `out` is bit for bit the tap form's from the same state and input.
 * `pos[j]` is dp_resamp_execute_ctrl_push_pos()'s for the terminal stage:
 * the tick's place in terminal-stage inputs, relative to the one this call
 * offers it, group delay not included. A call whose sample the integer
 * stages swallow emits nothing and writes nothing. A plan with no
 * fractional tail reports -1: its last stage emits on the input that
 * completes it.
 *
 * dp__RateConverter_pos_to_input() turns it into the converter's own input
 * clock. Kept private: its caller is MpskReceiver's strobe time
 * (doppler#3177), and the place it names is only as good as the group
 * delay that converts it.
 *
 * @param s        State. Must be non-NULL.
 * @param x        One input sample.
 * @param ctrl     As dp_RateConverter_execute_ctrl_push_tap().
 * @param out      Terminal outputs.
 * @param pos      Their places, parallel to @p out. Must be non-NULL.
 * @param max_out  Capacity of @p out and @p pos.
 * @return Number of outputs written.
 */
size_t dp__RateConverter_execute_ctrl_push_pos (dp_RateConverter_state_t *s,
                                                float _Complex x, double ctrl,
                                                float _Complex *out,
                                                double *pos, size_t max_out);

/**
 * @brief The stages ahead of the last one, on a block.
 *
 * With dp__RateConverter_last_push() on each sample this leaves, in order, it
 * is dp_RateConverter_execute_ctrl_push() on each input, output and state, for
 * a loop that steers the last stage by what came out of it: the control
 * reaches no stage ahead. One sample is left on every D-th input since create
 * or reset (D is dp__RateConverter_pre_decim()).
 *
 * @param s  State. Must be non-NULL, its last stage a resampler.
 * @param x  In: the samples. Out: what was left of them, in place when no stage
 *           is ahead, else in a buffer of the converter's, good until its next
 *           call on a block.
 * @param n  In: how many. Out: how many were left.
 * @return 1, or 0 with nothing run when memory is refused.
 */
int dp__RateConverter_run_ahead (dp_RateConverter_state_t *s,
                                 const float _Complex **x, size_t *n);

/**
 * @brief One sample of dp__RateConverter_run_ahead()'s through the AGC and the
 *        last stage.
 * @param s        State. Must be non-NULL, its last stage a resampler.
 * @param v        The sample.
 * @param ctrl     As dp_RateConverter_execute_ctrl_push_tap().
 * @param out      Outputs.
 * @param max_out  Capacity of @p out.
 * @return Number of outputs written.
 */
size_t dp__RateConverter_last_push (dp_RateConverter_state_t *s,
                                    float _Complex v, double ctrl,
                                    float _Complex *out, size_t max_out);

/**
 * @brief The inputs until the @p k-th output from here, that one's included.
 *
 * With @p ctrl on every one of them, the k-th output comes on that input or
 * later, and on no input before.
 *
 * @param s     State. Must be non-NULL, its last stage a resampler.
 * @param k     Which output, 1 for the next.
 * @param ctrl  As dp_RateConverter_execute_ctrl_push_tap().
 * @return The count, 1 or more.
 */
size_t dp__RateConverter_inputs_until (const dp_RateConverter_state_t *s,
                                       size_t k, double ctrl);

/**
 * @brief dp_RateConverter_execute_ctrl_push() on each of @p n samples, at one
 *        control: the same outputs and the same state.
 *
 * No sample is lost: where the stages ahead have no memory for the block, the
 * samples go through one by one.
 *
 * @param s        State. Must be non-NULL, its last stage a resampler.
 * @param x        The samples.
 * @param n        How many.
 * @param ctrl     As dp_RateConverter_execute_ctrl_push_tap().
 * @param out      Outputs.
 * @param max_out  Capacity of @p out. Must be room for all of them.
 * @return Number of outputs written.
 */
size_t dp__RateConverter_push_block (dp_RateConverter_state_t *s,
                                     const float _Complex *x, size_t n,
                                     double ctrl, float _Complex *out,
                                     size_t max_out);

/**
 * @brief The converter inputs one terminal-stage input stands for: the
 *        decimation of the integer stages ahead of the terminal resampler,
 *        or of the whole plan when it has no fractional tail.
 * @param s  State. Must be non-NULL.
 * @return The decimation, >= 1.
 */
double dp__RateConverter_pre_decim (const dp_RateConverter_state_t *s);

/**
 * @brief A dp__RateConverter_execute_ctrl_push_pos() place on the
 *        converter's own input clock, where the output's CONTENT sits.
 *
 * `D pos + 1 - G`, relative to the input the call offered, with `D` the
 * decimation ahead of the terminal stage (dp__RateConverter_pre_decim())
 * and `G` the group delay (dp_RateConverter_get_group_delay()). On an
 * unsteered stream this is the converter's own contract: output `k` of a
 * fresh stream carries the input at `k / rate - G`, which
 * test_RateConverter_core.c holds output by output. Steered, it moves by
 * what the steering has accumulated, which is the point.
 *
 * @param pos    A place from dp__RateConverter_execute_ctrl_push_pos().
 * @param decim  dp__RateConverter_pre_decim(), read once.
 * @param gd     dp_RateConverter_get_group_delay(), read once.
 * @return The content's input-sample time, relative to the offered input.
 */
static inline double
dp__RateConverter_pos_to_input (double pos, double decim, double gd)
{
  return decim * pos + 1.0 - gd;
}

#ifdef __cplusplus
}
#endif

#endif /* DP_RATE_CONVERTER_PRIVATE_H */
