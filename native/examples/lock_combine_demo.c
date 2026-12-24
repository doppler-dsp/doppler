/**
 * lock_combine_demo.c -- one lock answer from two lock flags.
 *
 * Demonstrates:
 *   1. Two lock detectors that check at different times, each stating how
 *      often its checks are wrong.
 *   2. One call that sizes both, so the combined answer drops falsely at most
 *      once in 1,000 spans of 600 s.
 *   3. Reading the answer, and which flag is down, as the signal goes away.
 *
 * It checks its own result: the answer must hold while the signal is there
 * and fall within ten times the average time the report gives.
 *
 * Build:
 *   make build
 *   ./build/native/examples/lock_combine_demo
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/lock_combine/lock_combine_core.h"
#include <inttypes.h>
#include <stdio.h>

#define FS 1e6       /* samples a second into both objects          */
#define P_MISS 0.01  /* chance that one check misses a good signal  */
#define P_FALSE 1e-3 /* chance that one check passes on noise       */
#define TICK 1000    /* samples between turns of the loop below     */
#define STOP 200000  /* the turn at which the signal goes: 200 s    */

int
main (void)
{
  /* A check is one Gaussian value of unit deviation: this threshold passes
     noise P_FALSE of the time, and this mean misses it P_MISS of the time. */
  const double thr  = dp_det_q_inv (P_FALSE);
  const double mean = thr + dp_det_q_inv (P_MISS);

  dp_lockdet_state_t *code   = dp_lockdet_create (thr, thr, 1, 1);
  dp_lockdet_state_t *timing = dp_lockdet_create (thr, thr, 1, 1);
  dp_awgn_state_t    *noise  = dp_awgn_create (1u, 1.0f);
  if (!code || !timing || !noise)
    return 1;
  dp_lockdet_set_rates (code, 4 * TICK, P_MISS, P_FALSE);
  dp_lockdet_set_rates (timing, 30 * TICK, P_MISS, P_FALSE);

  dp_lock_flag_t   flags[] = { { code, FS }, { timing, FS } };
  dp_lock_report_t r       = dp_lock_combine_size (flags, 2, NULL);
  if (r.status != DP_OK)
    {
      fprintf (stderr, "flag %zu could not be sized\n", r.bad);
      return 1;
    }
  printf ("a false drop in 600 s:   chance %.1e\n", r.drop_chance);
  printf ("time to report a loss:   %.1f ms\n", r.loss_time * 1e3);
  printf ("time to declare:         %.1f ms\n", r.declare_time * 1e3);

  int      was = 0, ok = 0;
  uint64_t down = 0;
  for (int t = 1; t <= STOP + 1000; t++)
    {
      float _Complex z[1];
      dp_awgn_generate (noise, 1, z, 1);
      const double signal = t < STOP ? mean : 0.0;
      if (t % 4 == 0)
        dp_lockdet_step (code, signal + crealf (z[0]));
      if (t % 30 == 0)
        dp_lockdet_step (timing, signal + cimagf (z[0]));
      const int now = dp_lock_combine (flags, 2, &down);
      if (now == was)
        continue;
      printf ("%8.3f s: %s, flags down 0x%" PRIx64 "\n", t * TICK / FS,
              now ? "locked" : "not locked", down);
      /* Up once, then down only after the signal has gone. */
      ok  = now ? !ok
                : ok && t >= STOP && (t - STOP) * TICK / FS < 10 * r.loss_time;
      was = now;
    }

  dp_awgn_destroy (noise);
  dp_lockdet_destroy (timing);
  dp_lockdet_destroy (code);
  printf (ok && !was ? "OK\n" : "FAILED\n");
  return ok && !was ? 0 : 1;
}
