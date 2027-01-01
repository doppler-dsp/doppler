/**
 * @file dp_live_test.h
 * @brief What the tests of the live values and their report's harness share:
 *        emitters with known frames, a look into a message, and a writer
 *        against a reader at full speed.
 */
#ifndef DP_LIVE_TEST_H
#define DP_LIVE_TEST_H

#include "doppler/dp_parallel.h"
#include "dp_dsss_test.h"
#include "dp_live_private.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One emitter's frames: `bits` is what it sends, and dp_live_sent_data() what
   is in frame k, as a message shows it. */
typedef struct
{
  uint8_t *bits;
  char    *data;
  size_t   n, frame, n_bits, octets;
} dp_live_sent_t;

static inline const char *
dp_live_sent_data (const dp_live_sent_t *s, size_t k)
{
  return s->data + k * (2u * s->octets + 1u);
}

/* `n` frames of `octets` random octets each. */
static inline int
dp_live_sent_make (dp_live_sent_t *s, size_t n, size_t octets, uint32_t seed)
{
  dp_ccsds_415_frame_t       f;
  dp_wfm_frame_desc_layout_t l;
  DP_REQUIRE (!dp_ccsds_415_frame_desc (&f, NULL, octets, NULL));
  DP_REQUIRE (!dp_wfm_frame_desc_layout (&f.desc, &l));
  *s = (dp_live_sent_t){
    .n = n, .frame = l.frame_bits, .n_bits = n * l.frame_bits, .octets = octets
  };
  s->bits     = (uint8_t *)malloc (s->n_bits);
  s->data     = (char *)malloc (n * (2u * octets + 1u));
  uint8_t *in = (uint8_t *)malloc (8u * octets);
  DP_REQUIRE (s->bits && s->data && in);
  uint32_t st = seed;
  for (size_t k = 0; k < n; k++)
    {
      char *d = s->data + k * (2u * octets + 1u);
      for (size_t i = 0; i < octets; i++)
        {
          unsigned v = 0;
          for (size_t b = 0; b < 8; b++)
            v = v << 1 | (in[8 * i + b] = (uint8_t)(dp_bit (&st) > 0));
          snprintf (d + 2 * i, 3, "%02x", v & 0xffu);
        }
      DP_REQUIRE (dp_wfm_frame_assemble_data (&f.desc, NULL, in,
                                              s->bits + k * s->frame, s->frame)
                  == s->frame);
    }
  free (in);
  return 0;
}

static inline void
dp_live_sent_free (dp_live_sent_t *s)
{
  free (s->bits);
  free (s->data);
}

/* It sends them at 10 dB a symbol, from `lag_s` on. */
static inline dp_air_emitter_t
dp_live_emitter (const dp_live_sent_t *s, const uint8_t *code, double fc,
                 double f0, double lag_s, uint32_t seed)
{
  dp_air_emitter_t e = dp_s415_emitter (
      code, fc, f0, 0.0, dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST), lag_s,
      seed);
  e.code_only_sym = 0;
  e.frame_sym     = 0;
  e.bits          = s->bits;
  e.n_bits        = s->n_bits;
  return e;
}

/* What stands behind `key` in item `item` of `t`, or in `t` with no item.
   NULL when the name is not sent. */
static inline const char *
dp_live_at (const char *t, const char *item, const char *key)
{
  char want[64];
  if (item)
    {
      snprintf (want, sizeof want, "\"name\":\"%s\"", item);
      t = strstr (t, want);
    }
  snprintf (want, sizeof want, "\"%s\":", key);
  t = t ? strstr (t, want) : NULL;
  return t ? t + strlen (want) : NULL;
}

/* A number; NAN for null, and for a name that is not sent a failed check. */
static inline double
dp_live_num (const char *t, const char *item, const char *key)
{
  const char *v = dp_live_at (t, item, key);
  DP_CHECK_MSG (v != NULL, key);
  return !v || !strncmp (v, "null", 4) ? NAN : atof (v);
}

static inline int
dp_live_is (const char *t, const char *item, const char *key, const char *word)
{
  const char *v = dp_live_at (t, item, key);
  DP_CHECK_MSG (v != NULL, key);
  const size_t n = strlen (word);
  return v && v[0] == '"' && !strncmp (v + 1, word, n) && v[1 + n] == '"';
}

/* Two code phases apart, chips, round the code. */
static inline double
dp_live_apart (double a, double b)
{
  return fabs (remainder (a - b, (double)DP_CCSDS_415_SF));
}

/* The code phase a message means, from the scene: the emitter's less that of
   a nominal code from the first sample. */
static inline double
dp_live_true_phase (const dp_air_t *air, double fc, int e, uint64_t k)
{
  return dp_air_truth (air, e, k).code_chips
         - fmod ((double)k * dp_ccsds_415_chip_rate (fc) / DP_CCSDS_415_FS,
                 (double)DP_CCSDS_415_SF);
}

/* One thread writes `rounds` messages of changing length into `w`, and another
   reads them from `r`, the same block mapped again. `got` were read, `torn` of
   them half written, and `back` older than the one before. `last` is 1 when
   the last one could be read at the end. */
#define DP_LIVE_RACE_WORDS 512u
typedef struct
{
  uint64_t *w, *r;
  uint64_t  rounds;
  size_t    got, torn, back;
  int       last, done;
} dp_live_race_t;

static inline void
dp_live_race_one (size_t who, void *ctx)
{
  dp_live_race_t *c = (dp_live_race_t *)ctx;
  uint64_t        m[DP_LIVE_RACE_WORDS];
  if (who == 0)
    {
      for (uint64_t k = 1; k <= c->rounds; k++)
        {
          const size_t n = 2u + (size_t)(k % (DP_LIVE_RACE_WORDS - 2u));
          for (size_t i = 0; i < n; i++)
            m[i] = k;
          m[1] = n;
          dp__live_block_write (c->w, m, n * 8u);
        }
      __atomic_store_n (&c->done, 1, __ATOMIC_RELEASE);
      return;
    }
  for (uint64_t last = 0;;)
    {
      const int    end = __atomic_load_n (&c->done, __ATOMIC_ACQUIRE);
      const size_t n   = dp__live_block_read (c->r, 0, m, sizeof m);
      if (n)
        {
          int whole = m[1] * 8u == n;
          for (size_t i = 2; i < n / 8u; i++)
            whole &= m[i] == m[0];
          c->got++;
          c->torn += !whole;
          c->back += m[0] < last;
          last = m[0];
        }
      if (end)
        {
          c->last = n && last == c->rounds;
          return;
        }
    }
}

static inline void
dp_live_race (dp_live_race_t *c)
{
  dp_parallel_for (2, dp_live_race_one, c, 2);
}

#endif /* DP_LIVE_TEST_H */
