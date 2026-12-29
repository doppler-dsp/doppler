/**
 * error_rate_demo.c — measure a bit error rate and a frame error rate, and
 * know whether to believe them.
 *
 * BPSK symbols in white noise stand in for a receiver's output, 11 symbols
 * late, as a real one's would be.
 *
 *   dp_ber_meter_measure()  finds where the burst sits in what was sent, or
 *                           refuses it, and scores the rest
 *   dp_ber_meter_get_enough()  stops the loop on ERRORS, which fixes the
 *                           precision whatever the rate turns out to be
 *   dp_frame_meter_add()    one frame: was it found, and did it check
 *
 * The caller owns both meters, and the meter keeps its own copy of the truth.
 *
 * Build:
 *   make build
 *   ./build/native/examples/error_rate_demo
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/ber_meter/ber_meter_core.h"
#include "doppler/frame_meter/frame_meter_core.h"

#include <math.h>
#include <stdio.h>

enum
{
  BURST = 20000, /* symbols a burst                                  */
  LATE  = 11,    /* the delay the meter has to find                  */
  FRAME = 100    /* bits a frame, for the second half                */
};

#define ESN0_DB 5.0

static uint8_t sent[BURST];
static float _Complex rx[BURST];
static float _Complex noise[BURST];

/* A small generator of known bits: a linear congruential one is plenty. */
static uint8_t
next_bit (uint32_t *s)
{
  *s = *s * 1664525u + 1013904223u;
  return (uint8_t)(*s >> 31);
}

int
main (void)
{
  uint32_t         seed = 1u;
  dp_awgn_state_t *awgn
      = dp_awgn_create (7u, dp_awgn_amplitude_for_snr ((float)ESN0_DB, 1.0f));
  dp_ber_meter_state_t   *ber = dp_ber_meter_create (2, 200, 0.99);
  dp_frame_meter_state_t *fer = dp_frame_meter_create (200, 0.99);
  dp_ber_meter_report_t   rep = { 0 };
  int                     rc  = 1;
  if (!awgn || !ber || !fer)
    goto done;

  while (!dp_ber_meter_get_enough (ber))
    {
      for (size_t i = 0; i < BURST; i++)
        sent[i] = next_bit (&seed);
      dp_awgn_generate (awgn, BURST, noise, BURST);
      for (size_t i = 0; i < BURST; i++)
        rx[i] = noise[i]
                + (i >= LATE ? 1.0f - 2.0f * (float)sent[i - LATE] : 0.0f);

      if (dp_ber_meter_set_truth (ber, sent, BURST) != 0)
        goto done;
      /* DP_BER_ESN0_NONE in place of ESN0_DB where it is not known: the rate
         is the same, and the theory and the loss are left out. The zeros
         select the defaults. */
      rep = dp_ber_meter_measure (ber, rx, BURST, ESN0_DB, 0, 0, 0, 0.0);
      if (rep.refused)
        {
          printf ("refused: %s\n", dp_ber_align_why (ber->last.refusal));
          goto done;
        }

      /* The same symbols cut into frames. A frame counts as found here, and
         checks when every bit of it is right; a link has a sync word and a
         CRC to say so. */
      for (size_t f = 0; f + FRAME + LATE <= BURST; f += FRAME)
        {
          int good = 1;
          for (size_t i = f; i < f + FRAME; i++)
            good &= (crealf (rx[i + LATE]) < 0.0f) == sent[i];
          dp_frame_meter_add (fer, 1, good);
        }
    }

  printf ("found %d symbols late, verdict: %s\n", -dp_ber_meter_get_lag (ber),
          dp_ber_verdict_why (rep.verdict));
  printf ("bit error rate   %.2e (%.2e to %.2e), theory %.2e\n", rep.ber,
          rep.ber_lo, rep.ber_hi, rep.theory_ber);
  printf ("lost             %+.2f dB (%+.2f to %+.2f)\n", rep.loss_db,
          rep.loss_lo, rep.loss_hi);
  {
    const dp_rate_interval_t r    = dp_frame_meter_fer (fer);
    const double             want = 1.0 - pow (1.0 - rep.theory_ber, FRAME);
    printf ("frame error rate %.3f (%.3f to %.3f), expected %.3f\n", r.p_hat,
            r.lo, r.hi, want);
    /* Nothing is lost in an ideal channel, and the meters say so. */
    rc = !(rep.ok && dp_ber_meter_get_lag (ber) == -LATE && rep.loss_lo < 0.0
           && 0.0 < rep.loss_hi && r.lo < want && want < r.hi);
  }
done:
  dp_frame_meter_destroy (fer);
  dp_ber_meter_destroy (ber);
  dp_awgn_destroy (awgn);
  puts (rc ? "error_rate_demo: FAILED" : "error_rate_demo: OK");
  return rc;
}
