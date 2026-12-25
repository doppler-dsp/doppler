/* test_wfm_plan_split.c -- when the planner hands work to other threads.
 *
 * Splitting never changes a sample, so no output can show which way a site
 * went. This test compiles wfm_plan.c into itself with a macro over
 * dp_parallel_for and reads what each site asked for, one sample below its
 * constant and at it, and for a Doppler render at a length no constant
 * would pass. Each scene is then rendered with every split refused, and the
 * bytes must match. */
#include "doppler/clib_common.h"
#include "doppler/dp_parallel.h"
#include "dp_test.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

enum
{
  BUILD,      /* one clean source each        */
  FOLD_BUILD, /* one background source each   */
  FOLD_SUM,   /* one block of the sum each    */
  SOURCE,     /* one Doppler source each      */
  REPEAT,     /* one repeat of a segment each */
  SITES
};
static const char *const site_body[SITES]
    = { "cache_build_one", "fold_build_one", "fold_combine_chunk", "y_one",
        "inst_one" };

static atomic_int asked[SITES]; /* calls that offered more than one item */
static atomic_int split[SITES]; /* of those, the ones allowed to split   */
static atomic_int unknown;      /* calls from a site not listed above    */
static int        refuse;       /* 1: every call runs on the caller      */

static void
watched_for (size_t n, void (*body) (size_t, void *), void *ctx,
             int max_threads, const char *name)
{
  int s = 0;
  while (s < SITES && strcmp (name, site_body[s]) != 0)
    s++;
  if (s == SITES)
    atomic_fetch_add (&unknown, 1);
  else if (n > 1)
    {
      atomic_fetch_add (&asked[s], 1);
      atomic_fetch_add (&split[s], max_threads != 1);
    }
  dp_parallel_for (n, body, ctx, refuse ? 1 : max_threads);
}
#define dp_parallel_for(n, body, ctx, max_threads)                            \
  watched_for (n, body, ctx, max_threads, #body)

#include "../src/wfm/wfm_plan.c"

typedef struct
{
  const char *what;
  size_t      samples;
  double      doppler;
  int         background;
  size_t      sources, repeats;
  int         site, splits;
} case_t;

/* Prepares and renders the case; the samples, or NULL. Caller frees. */
static float _Complex *
render_case (const case_t *c, size_t *len)
{
  dp_wfm_source_t s[2];
  memset (s, 0, sizeof s);
  for (size_t k = 0; k < 2; k++)
    s[k] = (dp_wfm_source_t){ .type       = 4, /* DP_WFM_SYNTH_QPSK */
                              .freq       = 1e4 * (double)(k + 1),
                              .snr        = 100.0, /* clean */
                              .seed       = (uint32_t)(3 + k),
                              .sps        = 8,
                              .pn_length  = 7,
                              .level      = -3.0 * (double)k,
                              .doppler    = c->doppler,
                              .background = c->background };
  const dp_wfm_segment_t g    = { .sources     = s,
                                  .n_sources   = c->sources,
                                  .fs          = 1e6,
                                  .num_samples = c->samples,
                                  .repeats     = c->repeats };
  char                  *json = dp_wfm_spec_to_json (&g, 1, 0, 0, 0, 0.0);
  dp_wfm_plan_t         *p    = json ? dp_wfm_plan_prepare (json) : NULL;
  float _Complex        *out  = NULL;
  *len                        = p ? dp_wfm_plan_len (p) : 0;
  if (*len)
    out = malloc (*len * sizeof *out);
  if (out && dp_wfm_plan_render (p, "{}", out) != *len)
    {
      free (out);
      out = NULL;
    }
  dp_wfm_plan_destroy (p);
  free (json);
  return out;
}

int
main (void)
{
  const size_t b       = WFM_PLAN_BUILD_SPLIT_MIN_SAMPLES;
  const size_t f       = WFM_PLAN_FOLD_SPLIT_MIN_SAMPLES;
  const case_t cases[] = {
    { "two builds, one sample short", b - 1, 0.0, 0, 2, 1, BUILD, 0 },
    { "two builds at the constant", b, 0.0, 0, 2, 1, BUILD, 1 },
    { "a fold's builds, one short", f - 1, 0.0, 1, 2, 1, FOLD_BUILD, 0 },
    { "a fold's builds at the constant", f, 0.0, 1, 2, 1, FOLD_BUILD, 1 },
    { "a fold's sum, one short", f - 1, 0.0, 1, 2, 1, FOLD_SUM, 0 },
    { "a fold's sum at the constant", f, 0.0, 1, 2, 1, FOLD_SUM, 1 },
    { "two short Doppler sources", 256, 5.0, 0, 2, 1, SOURCE, 1 },
    { "two short Doppler repeats", 256, 5.0, 0, 1, 2, REPEAT, 1 },
  };
  for (size_t k = 0; k < sizeof cases / sizeof *cases; k++)
    {
      const case_t *c = &cases[k];
      for (int s = 0; s < SITES; s++)
        {
          atomic_store (&asked[s], 0);
          atomic_store (&split[s], 0);
        }
      size_t          n = 0, n1 = 0;
      float _Complex *got = render_case (c, &n);
      DP_REQUIRE_MSG (got != NULL, c->what);
      const int a = atomic_load (&asked[c->site]);
      const int y = atomic_load (&split[c->site]);
      printf ("  %-32s %zu samples: %d of %d split\n", c->what, c->samples, y,
              a);
      DP_CHECK_MSG (a > 0, "the scene reaches the site it is about");
      DP_CHECK_MSG (y == (c->splits ? a : 0), c->what);

      refuse               = 1;
      float _Complex *want = render_case (c, &n1);
      refuse               = 0;
      DP_REQUIRE_MSG (want != NULL && n1 == n, c->what);
      DP_CHECK_MSG (memcmp (got, want, n * sizeof *got) == 0,
                    "split or not, the same bytes");
      free (got);
      free (want);
    }

  /* Two sources in each of two repeats: the repeats are split, and the
     sources inside one are not, so a render never nests. */
  const case_t both
      = { "Doppler sources inside repeats", 256, 5.0, 0, 2, 2, REPEAT, 1 };
  for (int s = 0; s < SITES; s++)
    {
      atomic_store (&asked[s], 0);
      atomic_store (&split[s], 0);
    }
  size_t          n   = 0;
  float _Complex *got = render_case (&both, &n);
  DP_REQUIRE_MSG (got != NULL, both.what);
  DP_CHECK (atomic_load (&split[REPEAT]) == 1);
  DP_CHECK_MSG (atomic_load (&asked[SOURCE]) == 2
                    && atomic_load (&split[SOURCE]) == 0,
                "sources inside a split repeat stay on its thread");
  free (got);

  DP_CHECK_MSG (atomic_load (&unknown) == 0, "every site is listed here");
  DP_TEST_END ("test_wfm_plan_split");
}
