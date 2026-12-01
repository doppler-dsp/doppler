/* ratesync_front_test.h -- rs_run()'s averaged rectangle (source 2), as its
 * `make`. Apart from ratesync_settle_test.h so that only a program that
 * calls it links doppler_channel and boxcar.
 */
#ifndef RATESYNC_FRONT_TEST_H
#define RATESYNC_FRONT_TEST_H

#include "dp_front_test.h"
#include "ratesync/ratesync_settle_test.h"

/* Source 2's clean stream, as rs_stimulus()'s is returned, from `syms`
   (+-1). `*eye` and `*per` are dp_front_center()'s, in this stream's
   samples, the zeros included. NULL when the stream is short. */
static inline float _Complex *
rs_front_stimulus (const rs_run_t *r, size_t nsym, const int8_t *syms,
                   size_t *n, double *eye, double *per)
{
  enum
  {
    B = 1 << 14
  };
  const size_t    total = nsym * r->front_u;
  const size_t    cap   = r->pad + total / r->front_d + 64u;
  float _Complex *sym   = (float _Complex *)malloc (nsym * sizeof *sym);
  float _Complex *hi    = (float _Complex *)malloc (B * sizeof *hi);
  float _Complex *work  = (float _Complex *)malloc ((B + 64) * sizeof *work);
  float _Complex *x     = (float _Complex *)calloc (cap, sizeof *x);
  dp_wfm_synth_state_t *g
      = dp_wfm_synth_create (WFM_SYNTH_SYMBOLS, 1.0, 0.0, WFM_SYNTH_SNR_CLEAN,
                             1, 1u, (int)r->front_u, 7, 0, 0, 0.0);
  dp_doppler_channel_state_t *ch
      = dp_doppler_channel_create ((double)r->front_u, 0.0, r->clock_ppm, 0.0);
  int ok = sym && hi && work && x && g && ch;
  for (size_t k = 0; ok && k < nsym; k++)
    sym[k] = (float)syms[k];
  ok = ok && dp_wfm_synth_set_symbols (g, sym, nsym) == 0;
  if (ok)
    {
      dp_front_t f;
      dp_front_init (&f, ch, r->front_d, r->front_o, 1);
      *n = r->pad;
      for (size_t done = 0; done < total;)
        {
          const size_t b = total - done < B ? total - done : B;
          dp_wfm_synth_steps (g, hi, b);
          *n += dp_front_feed (&f, hi, b, work, B + 64, x + *n, cap - *n);
          done += b;
        }
      ok   = !f.bad;
      *eye = (double)r->pad
             + dp_front_center (0, r->front_u, r->front_d, r->front_o, 1, ch,
                                r->clock_ppm);
      *per = r->sps / (1.0 + r->clock_ppm * 1e-6);
    }
  dp_doppler_channel_destroy (ch);
  dp_wfm_synth_destroy (g);
  free (work);
  free (hi);
  free (sym);
  if (!ok)
    {
      free (x);
      return NULL;
    }
  return x;
}

#endif /* RATESYNC_FRONT_TEST_H */
