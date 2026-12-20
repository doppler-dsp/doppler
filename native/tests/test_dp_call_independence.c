/* dp_call_independence() in dp_chunk_inv.h: its pass and its red cases.

   The harness is only worth its name if it can fail, so each red case here is
   an object the harness must reject. The streaming case is the one that
   matters: a delay line carries its previous sample from call to call, which
   is exactly the defect the claim exists to catch, and it must go red by
   itself, with no list naming it as streaming.

   The red cases are negative controls, so their specs set .quiet: scripts/
   check_tests_ssot.py credits a wiring only from a positive spec, so these
   earn the streaming object nothing. The one positive spec is the stateless
   gain, which must be green. */
#include "doppler/dp_complex.h"
#include "dp_chunk_inv.h"
#include "dp_test.h"

#include <stdlib.h>
#include <string.h>

typedef struct
{
  float g;
} gain_t;

/* ── a stateless object: y = g x, nothing carried between calls ─────────── */

static void *
gain_create (void *arg)
{
  gain_t *o = malloc (sizeof *o);
  if (o)
    o->g = *(const float *)arg;
  return o;
}

static void
gain_destroy (void *o)
{
  free (o);
}

static size_t
gain_process (void *o, const void *in, size_t n, void *out, size_t cap)
{
  if (n > cap)
    return 0;
  const float _Complex *x = in;
  float _Complex       *y = out;
  for (size_t i = 0; i < n; i++)
    y[i] = ((gain_t *)o)->g * x[i];
  return n;
}

static size_t
gain_state_bytes (const void *o)
{
  (void)o;
  return sizeof (float);
}

static void
gain_get_state (const void *o, void *blob)
{
  memcpy (blob, &((const gain_t *)o)->g, sizeof (float));
}

static int
gain_set_state (void *o, const void *blob)
{
  memcpy (&((gain_t *)o)->g, blob, sizeof (float));
  return 0;
}

/* ── a streaming object: y[n] = x[n] + x[n-1] / 2, the previous sample carried
   from one call to the next ─────────────────────────────────────────────── */

typedef struct
{
  float _Complex prev;
} lagline_t;

static void *
lagline_create (void *arg)
{
  (void)arg;
  return calloc (1, sizeof (lagline_t));
}

static size_t
lagline_process (void *o, const void *in, size_t n, void *out, size_t cap)
{
  if (n > cap)
    return 0;
  const float _Complex *x = in;
  float _Complex       *y = out;
  lagline_t            *d = o;
  for (size_t i = 0; i < n; i++)
    {
      y[i]    = x[i] + 0.5f * d->prev;
      d->prev = x[i];
    }
  return n;
}

static size_t
lagline_state_bytes (const void *o)
{
  (void)o;
  return sizeof (lagline_t);
}

static void
lagline_get_state (const void *o, void *blob)
{
  memcpy (blob, o, sizeof (lagline_t));
}

static int
lagline_set_state (void *o, const void *blob)
{
  memcpy (o, blob, sizeof (lagline_t));
  return 0;
}

/* ── an object that emits nothing: nothing to compare is not a pass ────── */

static size_t
silent_process (void *o, const void *in, size_t n, void *out, size_t cap)
{
  (void)o;
  (void)in;
  (void)n;
  (void)out;
  (void)cap;
  return 0;
}

int
main (void)
{
  const size_t L = 16;
  float _Complex x[48];
  for (size_t i = 0; i < 48; i++)
    x[i] = (float)(i % 7) - 3.0f + I * (float)((i * 5) % 9 - 4);
  const size_t sizes[3] = { L, L, L };
  float        g        = 0.75f;

  /* A stateless object is independent of its history: green. */
  dp_ci_spec_t gain = { .name        = "gain",
                        .create      = gain_create,
                        .destroy     = gain_destroy,
                        .process     = gain_process,
                        .arg         = &g,
                        .in_size     = sizeof (float _Complex),
                        .out_size    = sizeof (float _Complex),
                        .out_cap     = L,
                        .state_bytes = gain_state_bytes,
                        .get_state   = gain_get_state,
                        .set_state   = gain_set_state };
  DP_CHECK_MSG (dp_call_independence (&gain, x, sizes, 3) == 0,
                "a stateless object must pass call independence");

  /* The streaming object must be red: call B on the object that ran call A
     carries A's last sample, which a fresh object does not have. */
  dp_ci_spec_t lagline = { .name        = "delay (negative control)",
                           .create      = lagline_create,
                           .destroy     = free,
                           .process     = lagline_process,
                           .in_size     = sizeof (float _Complex),
                           .out_size    = sizeof (float _Complex),
                           .out_cap     = L,
                           .state_bytes = lagline_state_bytes,
                           .get_state   = lagline_get_state,
                           .set_state   = lagline_set_state,
                           .quiet       = 1 };
  DP_CHECK_MSG (dp_call_independence (&lagline, x, sizes, 3) > 0,
                "a streaming object must fail call independence by itself");

  /* A silent object compares nothing, and that is a failure. */
  dp_ci_spec_t silent = gain;
  silent.name         = "silent (negative control)";
  silent.process      = silent_process;
  silent.quiet        = 1;
  DP_CHECK_MSG (dp_call_independence (&silent, x, sizes, 3) > 0,
                "an object that emits nothing must not pass");

  /* An object with no state hooks cannot be resumed, so it cannot pass. */
  dp_ci_spec_t hookless = gain;
  hookless.name         = "hookless (negative control)";
  hookless.state_bytes  = NULL;
  hookless.get_state    = NULL;
  hookless.set_state    = NULL;
  hookless.quiet        = 1;
  DP_CHECK_MSG (dp_call_independence (&hookless, x, sizes, 3) > 0,
                "an object without state hooks must not pass");

  /* No calls at all compares nothing. */
  dp_ci_spec_t none = gain;
  none.name         = "no calls (negative control)";
  none.quiet        = 1;
  DP_CHECK_MSG (dp_call_independence (&none, x, sizes, 0) > 0,
                "zero calls must not pass");

  DP_TEST_END ("test_dp_call_independence");
}
