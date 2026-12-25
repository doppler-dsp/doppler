/**
 * @file estimation_core.h
 * @brief Estimation module — public C API.
 */
#ifndef DP_ESTIMATION_CORE_H
#define DP_ESTIMATION_CORE_H

#include "doppler/clib_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The modified Cramér-Rao bound on symbol timing: the least
 *        variance, in symbols squared, of any unbiased timing estimate.
 *
 * For @p symbols iid unit-power symbols of a pulse in white noise at
 * Es/N0 @p esn0_db, the symbols' cross terms vanish in expectation and
 *
 *     MCRB(tau / T) = 1 / (8 pi^2 xi L gamma)
 *
 * with `gamma` the linear Es/N0, `L` the symbols and `xi` the pulse's
 * normalized mean-square bandwidth as the receiver samples it
 * (docs/design/timing-estimator.md, 4.5):
 *
 *  - DP_RC_PULSE_RRC, roll-off @p beta: `1/12 + beta^2 (1/4 - 2/pi^2)`, the
 *    raised-cosine spectrum's second moment; @p sps is not read.
 *  - DP_RC_PULSE_IANDD, the rectangle averaged over each sample's interval
 *    at @p sps samples a symbol: only the two samples a symbol edge falls
 *    in move with the timing, @p sps each per symbol, so
 *    `2 sps / (4 pi^2)`, against the transmitted symbol's unit energy
 *    that Es/N0 is referenced to; @p beta is not read.
 *
 * A loop of one-sided noise bandwidth `B_L T` (cycles a symbol) sees the
 * same bound with @p symbols `1 / (2 B_L T)`, so @p symbols is a double.
 *
 * @param pulse    DP_RC_PULSE_IANDD (0, the rectangle) or DP_RC_PULSE_RRC (1).
 * @param beta     The RRC's roll-off, from 0 to 1.
 * @param sps      The rectangle's samples a symbol, > 0.
 * @param esn0_db  Es/N0 in dB, finite.
 * @param symbols  The symbols observed, > 0.
 * @return The bound in symbols squared, or NaN for a bad argument.
 *
 * @code
 * >>> from doppler.estimation import timing_mcrb
 * >>> round(timing_mcrb(0, 0.0, 4.0, 4.0, 128.0) ** 0.5, 4)  # rectangle
 * 0.0139
 * >>> round(timing_mcrb(1, 0.35, 0.0, 4.0, 128.0) ** 0.5, 4)  # RRC 0.35
 * 0.021
 * @endcode
 */
double dp_timing_mcrb (int pulse, double beta, double sps, double esn0_db,
                       double symbols);

#ifdef __cplusplus
}
#endif

#endif /* DP_ESTIMATION_CORE_H */
