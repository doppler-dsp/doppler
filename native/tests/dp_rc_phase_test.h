/**
 * @file dp_rc_phase_test.h
 * @brief Time a RateConverter's outputs the way the converter does, for a
 *        test that predicts them (dp_RateConverter_output_model()).
 *
 * Output k's instant is k / rate in exact arithmetic, but the converter's
 * terminal stage runs a uint32 phase word, whose step 2^32 / rate is
 * truncated: the word drifts from k / r_t (r_t the terminal stage's rate)
 * by up to one word a step, so after k steps by up to k 2^-32 of a
 * terminal input, times the decimation ahead of it in input samples (1.7e-7
 * terminal inputs, 5.5e-6 input samples, at sps 50.3, m 2 behind a CIC of
 * 32, over the outputs a test reads). That is far under anything a
 * detector sees, but a root-raised-cosine sample sitting exactly on the
 * pulse's cut falls on one side of it or the other by that much (6e-5 of
 * the output at that plan). A test that times its outputs from k / rate
 * can therefore disagree with the converter where the converter is right.
 *
 * dp_rc_phase_offset() reads the drift off one output's phase word: the
 * converter's instant for output k is k / rate - offset input samples.
 * A test reads the word before a push that emits one output
 * (ctrl_phase, as a fraction of an interval) and applies the offset to a
 * short run of outputs after it, over which the drift moves by under one
 * word a step.
 */
#ifndef DP_RC_PHASE_TEST_H
#define DP_RC_PHASE_TEST_H

#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/resamp/resamp_core.h"

#include <math.h>
#include <stddef.h>

/** The input samples output k's instant lies before k / rate: `u` is the
 *  terminal stage's phase word for output k as a fraction of an interval,
 *  `S` the symbol's input samples and `bank_sps` its terminal-input
 *  samples (their ratio is the decimation ahead of the bank). */
static inline double
dp_rc_phase_offset (const dp_resamp_state_t *rs, size_t k, double u, double S,
                    double bank_sps)
{
  double drift = (double)k / dp_resamp_get_rate (rs) - u;
  drift -= floor (drift + 0.5);
  return drift * S / bank_sps;
}

#endif /* DP_RC_PHASE_TEST_H */
