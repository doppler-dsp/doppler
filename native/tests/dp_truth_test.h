/*
 * dp_truth_test.h -- a scene's truth beside a receiver's own telemetry.
 *
 * A capture of an AsyncDsssReceiver shows what the receiver believes. A
 * harness that rendered the scene (dp_air_test.h) also knows what is true, and
 * this puts both on one time axis: the emitter's carrier and code, and
 * the loops' errors against them, once a block on the block's stamp.
 *
 * - truth.car (cycles), truth.code (chips), truth.hz, and truth.data (1
 *   over the frame's data symbols, 0 over its code-only ones);
 * - err.car_deg: the pre-despread carrier NCO less the channel's own phase,
 *   folded to half a cycle, the detector's period;
 * - err.car_unwrapped: the same before that fold, unwrapped block to block
 *   from the hand-over (degrees), so a pi slip is a 180-degree step;
 * - err.demod_car_deg: the carrier error the demodulator decides on: the
 *   pre-despread loop's error less the LO phase of its matched front end,
 *   folded to half a cycle. The LO is read at the block's start, so
 *   it lags the samples it mixes by the cascade's own delay;
 * - err.code_chip: the code NCO's prompt less the emitter's code phase,
 *   folded to a code period.
 *
 * rx.phase.code is the code NCO's word, the START of a sample's dwell,
 * where the Dll takes its prompt at the dwell's centre half an increment
 * later (dp_dll_tap_base(), dp_nco_dwell_center()). So a prompt on the code
 * reads half a receive sample before it, with no correlation lost -- measured
 * at 30 dB, -0.186 chip at 2.69 samples a chip (0.500 sample) and -0.148 at
 * 3.42 (0.505). The error adds that half sample back.
 */
#ifndef DP_TRUTH_TEST_H
#define DP_TRUTH_TEST_H

#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "dp_air_test.h"
#include "dp_s415_test.h"
#include <math.h>
#include <stdint.h>

/** A tracking receiver's errors against emitter 0 at one sample. */
typedef struct
{
  double car;       /**< Carrier NCO less the channel's phase, cycles,
                         not folded.                                     */
  double car_fold;  /**< The same, folded to half a cycle.               */
  double code_chip; /**< Code error, chips, folded to a period.          */
} dp_rx_err_t;

/** The errors at sample @p at, the first of the call that is about to run:
 *  read with the getters rx.phase.car and rx.phase.code are read with. */
static inline dp_rx_err_t
dp_rx_err (const dp_async_dsss_receiver_state_t *rx, const dp_air_t *air,
           uint64_t at)
{
  const dp_air_truth_t t  = dp_air_truth (air, 0, at);
  const double         sf = (double)rx->code_len;
  dp_rx_err_t          e;
  e.car      = dp_carrier_nda_get_nco_phase_ahead (&rx->car, rx->car_carry_len)
               - (t.car_cycles - floor (t.car_cycles));
  e.car_fold = e.car - 0.5 * floor (e.car / 0.5 + 0.5);
  e.code_chip = dp_dll_get_code_phase_ahead (rx->dll, rx->car_carry_len)
                - t.code_chips + 0.5 / rx->spc;
  e.code_chip -= sf * floor (e.code_chip / sf + 0.5);
  return e;
}

/** The probes, and what unwraps the carrier error. */
typedef struct
{
  int    car, code, hz, data;
  int    e_car, e_unw, e_demod, e_code;
  double unw;  /* err.car_unwrapped, cycles              */
  double prev; /* the last block's error; NAN: none yet  */
} dp_truth_tlm_t;

/** Register the eight probes; false when the table has no room. */
static inline int
dp_truth_tlm_init (dp_truth_tlm_t *p, dp_tlm_t *tlm)
{
  p->car     = dp_tlm_probe (tlm, "truth.car", 1);
  p->code    = dp_tlm_probe (tlm, "truth.code", 1);
  p->hz      = dp_tlm_probe (tlm, "truth.hz", 1);
  p->data    = dp_tlm_probe (tlm, "truth.data", 1);
  p->e_car   = dp_tlm_probe (tlm, "err.car_deg", 1);
  p->e_unw   = dp_tlm_probe (tlm, "err.car_unwrapped", 1);
  p->e_demod = dp_tlm_probe (tlm, "err.demod_car_deg", 1);
  p->e_code  = dp_tlm_probe (tlm, "err.code_chip", 1);
  p->unw     = 0.0;
  p->prev    = NAN;
  return p->car >= 0 && p->code >= 0 && p->hz >= 0 && p->data >= 0
         && p->e_car >= 0 && p->e_unw >= 0 && p->e_demod >= 0
         && p->e_code >= 0;
}

/** Emit the block's records, stamped @p at, its first sample: call it
 *  before the receiver runs on the block. The errors are emitted only while
 *  @p tracking, when there is a loop to have one. */
static inline void
dp_truth_tlm_emit (dp_truth_tlm_t *p, dp_tlm_t *tlm, const dp_air_t *air,
                   const dp_async_dsss_receiver_state_t *rx, uint64_t at,
                   int tracking)
{
  const dp_air_truth_t t = dp_air_truth (air, 0, at);
  dp_tlm_set_now (tlm, at);
  dp_tlm_emit (tlm, p->car, t.car_cycles - floor (t.car_cycles));
  dp_tlm_emit (tlm, p->code, t.code_chips);
  dp_tlm_emit (tlm, p->hz, t.car_hz);
  dp_tlm_emit (tlm, p->data,
               (double)(t.symbol >= 0
                        && t.symbol % DP_CCSDS_415_FRAME_SYM
                               >= DP_CCSDS_415_CODE_ONLY_SYM));
  if (!tracking)
    return;
  const dp_rx_err_t e = dp_rx_err (rx, air, at);
  /* Unwrapped: each block's step is folded to a whole cycle, so the sum
     is continuous and a pi slip stays. */
  if (isnan (p->prev))
    p->unw = e.car - floor (e.car + 0.5);
  else
    {
      const double d = e.car - p->prev;
      p->unw += d - floor (d + 0.5);
    }
  p->prev = e.car;
  dp_tlm_emit (tlm, p->e_car, 360.0 * e.car_fold);
  dp_tlm_emit (tlm, p->e_code, e.code_chip);
  dp_tlm_emit (tlm, p->e_unw, 360.0 * p->unw);
  if (rx->rx && !rx->rx->real && rx->rx->fe.c)
    {
      /* The residual the demodulator sees is truth - NCO = -car; its LO
         multiplies it by exp(j 2 pi lo), so what is left at its
         decisions is lo - car, cycles. */
      const double lo
          = (double)dp_lo_get_phase (rx->rx->fe.c->lo) / 4294967296.0;
      double ed = lo - e.car;
      ed -= 0.5 * floor (ed / 0.5 + 0.5);
      dp_tlm_emit (tlm, p->e_demod, 360.0 * ed);
    }
}

#endif /* DP_TRUTH_TEST_H */
