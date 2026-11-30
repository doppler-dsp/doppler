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
#ifndef RATE_CONVERTER_PRIVATE_H
#define RATE_CONVERTER_PRIVATE_H

#include "doppler/RateConverter/RateConverter_core.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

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

#ifdef __cplusplus
}
#endif

#endif /* RATE_CONVERTER_PRIVATE_H */
