/**
 * dp_tlm_place_test.h -- does an object place its telemetry on its input?
 *
 * One check for every object that numbers its events with a dp_tlm_event_t.
 * The truth is not one of the object's numbers: the input goes in one sample
 * at a time, and the push after which a record is there is the sample its
 * event was observed on. The same input in blocks has to give those samples,
 * and the same values.
 *
 *     DP_TLM_PLACE_OPS (dp_costas, dp_costas_state_t)
 *     ...
 *     DP_TLM_PLACE_CHECK (dp_costas, c, x, n);
 *
 * The check underneath, dp_tlm_place_broken(), returns the first claim that
 * does not hold, so that test_dp_tlm_place.c can hand it objects that are
 * wrong and read which claim caught them.
 */
#ifndef DP_TLM_PLACE_TEST_H
#define DP_TLM_PLACE_TEST_H

#include "doppler/dp_tlm/dp_tlm_core.h"
#include "dp_test.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/** Every state and flag reported at every event, as the other probes are: what
 *  a test of places or of counts needs. After the attach, and it lasts. */
static inline void
dp_tlm_every_event (dp_tlm_t *t)
{
  for (uint32_t i = 0; i < t->n_probes; i++)
    if (t->probes[i].kind == DP_TLM_KIND_STATE)
      DP_CHECK (dp_tlm_set_decim (t, t->probes[i].name, 1) == DP_OK);
}

/** An object's calls. `attach` registers on enable `enable`. */
typedef struct
{
  int (*attach) (void *o, dp_tlm_t *t, const char *prefix, int enable);
  void (*steps) (void *o, const float _Complex *x, size_t n);
  void (*reset) (void *o);
  size_t (*state_bytes) (const void *o);
  void (*get_state) (const void *o, void *blob);
  int (*set_state) (void *o, const void *blob);
  float tol; /**< 0: a value is the same to the bit, however the input is
                   cut; else how near, relative to 1 + |value| */
  int rows;  /**< its kernel keeps rows, ::DP_TLM_ROWS at a time: the
                   input has to make twice that many events          */
} dp_tlm_place_ops_t;

/** The calls of an object whose block call is `pfx_steps (o, x, n, out,
 *  max_out)`, as `pfx_place`. ATTACH is `pfx_set_telemetry_on`, or a
 *  function of its signature that attaches more than one set. */
#define DP_TLM_PLACE_OPS_WITH(pfx, STATE_T, ATTACH)                           \
  static int pfx##_place_attach (void *o, dp_tlm_t *t, const char *p, int en) \
  {                                                                           \
    return ATTACH ((STATE_T *)o, t, p, 1, en);                                \
  }                                                                           \
  static void pfx##_place_steps (void *o, const float _Complex *x, size_t n)  \
  {                                                                           \
    float _Complex *out = malloc ((n + 1) * sizeof *out);                     \
    if (out)                                                                  \
      (void)pfx##_steps ((STATE_T *)o, x, n, out, n);                         \
    free (out);                                                               \
  }                                                                           \
  DP_TLM_PLACE_OPS_FULL_ (pfx, STATE_T, 1)

/** For any other object: `pfx_place_attach` and `pfx_place_steps`, of the
 *  signatures of dp_tlm_place_ops_t, are written out before it. */
#define DP_TLM_PLACE_OPS_OF(pfx, STATE_T)                                     \
  DP_TLM_PLACE_OPS_FULL_ (pfx, STATE_T, 0)

#define DP_TLM_PLACE_OPS_FULL_(pfx, STATE_T, rows)                            \
  static void   pfx##_place_reset (void *o) { pfx##_reset ((STATE_T *)o); }   \
  static size_t pfx##_place_bytes (const void *o)                             \
  {                                                                           \
    return pfx##_state_bytes ((const STATE_T *)o);                            \
  }                                                                           \
  static void pfx##_place_get (const void *o, void *b)                        \
  {                                                                           \
    pfx##_get_state ((const STATE_T *)o, b);                                  \
  }                                                                           \
  static int pfx##_place_set (void *o, const void *b)                         \
  {                                                                           \
    return pfx##_set_state ((STATE_T *)o, b);                                 \
  }                                                                           \
  static dp_tlm_place_ops_t pfx##_place = { pfx##_place_attach,               \
                                            pfx##_place_steps,                \
                                            pfx##_place_reset,                \
                                            pfx##_place_bytes,                \
                                            pfx##_place_get,                  \
                                            pfx##_place_set,                  \
                                            0.0f,                             \
                                            rows };

#define DP_TLM_PLACE_OPS(pfx, STATE_T)                                        \
  DP_TLM_PLACE_OPS_WITH (pfx, STATE_T, pfx##_set_telemetry_on)

/** Records the check keeps from one run of the input. */
#define DP_TLM_PLACE_MAX 16384u

/* Probe by probe `got` is `one`, each place taken through a * n + b. An
   object with two events hands each one's over in blocks of its own, so how
   the two lie in the ring depends on the blocks. */
static inline int
dp_tlm_place_same_ (const dp_tlm_rec_t *got, size_t n, const dp_tlm_rec_t *one,
                    const uint64_t *when, size_t n_one, uint64_t a, uint64_t b,
                    float tol)
{
  int same = n == n_one;
  for (uint32_t p = 0; same && p < DP_TLM_MAX_PROBES; p++)
    for (size_t i = 0, j = 0; same; i++, j++)
      {
        while (i < n && got[i].probe != p)
          i++;
        while (j < n_one && one[j].probe != p)
          j++;
        if (i == n || j == n_one)
          {
            same = i == n && j == n_one;
            break;
          }
        same = got[i].n == a * when[j] + b
               && (tol > 0.0f ? fabsf (got[i].value - one[j].value)
                                    <= tol * (1.0f + fabsf (one[j].value))
                              : memcmp (&got[i].value, &one[j].value,
                                        sizeof one[j].value)
                                    == 0);
      }
  return same;
}

/** What of probe @p q's records in @p got is not what its sampler makes of
 *  @p raw, the records of probe @p p at every event, each @p off later: a
 *  value's are the first at or after each multiple of @p slow, and there; of
 *  one on change (@p change) they are its changes, and, after a flush, what it
 * ended as. Returns the records that differ, are missing or are extra, and in
 * @p m how many there are to be. */
static inline size_t
dp_tlm_place_unlike_ (const dp_tlm_rec_t *raw, size_t n_raw, int p,
                      uint64_t off, const dp_tlm_rec_t *got, size_t n, int q,
                      int change, uint64_t slow, float tol, size_t *m)
{
  size_t              j = 0, wrong = 0;
  uint64_t            due = 0, end = 0;
  const dp_tlm_rec_t *was = NULL;
  *m                      = 0;
  for (size_t i = 0; i < n_raw; i++)
    {
      const dp_tlm_rec_t *r = &raw[i];
      if ((int)r->probe != p)
        continue;
      end = r->n + off;
      if (was
          && (change ? !memcmp (&was->value, &r->value, sizeof r->value)
                     : end - due < slow))
        continue;
      was = r;
      due = change ? end : end - end % slow;
      while (j < n && (int)got[j].probe != q)
        j++;
      ++*m;
      if (j == n)
        {
          wrong++;
          continue;
        }
      wrong += got[j].n != due
               || (tol > 0.0f
                       ? fabsf (got[j].value - r->value)
                             > tol * (1.0f + fabsf (r->value))
                       : memcmp (&got[j].value, &r->value, sizeof r->value)
                             != 0);
      j++;
    }
  int closed = !change;
  for (; j < n; j++)
    if ((int)got[j].probe == q)
      {
        wrong
            += closed || !was || got[j].n < end || got[j].value != was->value;
        closed = 1;
      }
  return wrong;
}

/* How many of the context's enables have fired, summed over their events. */
static inline uint64_t
dp_tlm_place_events_ (const dp_tlm_t *t)
{
  uint64_t n = 0;
  for (uint32_t e = 1; e < t->n_enables; e++)
    n += t->enables[e].events;
  return n;
}

/**
 * The first claim about where the object's records are that does not hold.
 *
 * @param ops  Its calls.
 * @param o    The object, as created, with nothing attached. Destroy it next.
 * @param x    An input on which every set it attaches reports.
 * @param len  Samples of it, at least 2.
 * @return The claim, or NULL when all of them hold.
 */
static inline const char *
dp_tlm_place_broken (const dp_tlm_place_ops_t *ops, void *o,
                     const float _Complex *x, size_t len)
{
#define DP_TLM_PLACE_(cond, claim)                                            \
  do                                                                          \
    {                                                                         \
      if (!why && !(cond))                                                    \
        why = claim;                                                          \
    }                                                                         \
  while (0)
  const char   *why  = NULL;
  dp_tlm_t     *t    = dp_tlm_create (DP_TLM_PLACE_MAX);
  dp_tlm_rec_t *one  = malloc (DP_TLM_PLACE_MAX * sizeof *one);
  dp_tlm_rec_t *got  = malloc (DP_TLM_PLACE_MAX * sizeof *got);
  uint64_t     *when = malloc (DP_TLM_PLACE_MAX * sizeof *when);
  void         *b0   = malloc (ops->state_bytes (o));
  if (!t || !one || !got || !when || !b0)
    why = "memory";
  else
    {
      ops->get_state (o, b0);
      DP_TLM_PLACE_ (ops->attach (o, t, "p", DP_TLM_OWN) == DP_OK, "attach");
      dp_tlm_every_event (t);
      size_t n1 = 0, n;
      for (size_t i = 0; !why && i < len; i++)
        {
          ops->steps (o, x + i, 1);
          n = dp_tlm_read (t, 0, one + n1, DP_TLM_PLACE_MAX - n1);
          for (size_t j = n1; j < n1 + n; j++)
            {
              when[j] = one[j].n;
              DP_TLM_PLACE_ (when[j] == i, "a record is on the sample whose "
                                           "push brought it");
            }
          n1 += n;
        }
      DP_TLM_PLACE_ (n1 > 1 && n1 < DP_TLM_PLACE_MAX
                         && dp_tlm_dropped (t) == 0,
                     "the input makes records, and room for them");
      const uint64_t events = dp_tlm_place_events_ (t);

      /* Started over by a reset and by a restored state, on the caller's
         index, in one block and in uneven ones. */
      for (int how = 0; !why && how < 2; how++)
        {
          if (how)
            ops->reset (o);
          else
            DP_TLM_PLACE_ (ops->set_state (o, b0) == DP_OK, "restore");
          const uint64_t now = how ? 0 : 5000;
          if (now)
            dp_tlm_set_now (t, now);
          if (how)
            for (size_t at = 0, k = 1; at < len;
                 at += k, k       = (7 * k + 3) % 251)
              {
                k = k ? k : 1;
                k = k < len - at ? k : len - at;
                dp_tlm_set_now (t, at);
                ops->steps (o, x + at, k);
              }
          else
            ops->steps (o, x, len);
          n = dp_tlm_read (t, 0, got, DP_TLM_PLACE_MAX);
          if (how)
            DP_TLM_PLACE_ (
                dp_tlm_place_same_ (got, n, one, when, n1, 1, now, ops->tol),
                "uneven blocks after a reset give the records of "
                "single samples");
          else
            DP_TLM_PLACE_ (
                dp_tlm_place_same_ (got, n, one, when, n1, 1, now, ops->tol),
                "one block after a restore gives the records of "
                "single samples");
          DP_TLM_PLACE_ (dp_tlm_place_events_ (t) == events,
                         "a reset and a restore start the events over");
        }

      /* Rows full to the last one, one over, and full twice, the last event
         on the block's last input: each lies inside the kernel's array, which
         the address sanitizer sees, and none is lost. */
      static const size_t FULL[]
          = { DP_TLM_ROWS, DP_TLM_ROWS + 1, 2 * DP_TLM_ROWS };
      int twice = !ops->rows;
      for (uint32_t p = 0; !why && ops->rows && p < t->n_probes; p++)
        for (int f = 0; !why && f < 3; f++)
          {
            size_t cut = 0;
            for (size_t j = 0, k = 0; j < n1 && !cut; j++)
              if (one[j].probe == p && ++k == FULL[f])
                cut = (size_t)when[j] + 1;
            if (!cut)
              break;
            twice |= f == 2;
            ops->reset (o);
            dp_tlm_set_now (t, 0);
            ops->steps (o, x, cut);
            if (cut < len)
              ops->steps (o, x + cut, len - cut);
            n = dp_tlm_read (t, 0, got, DP_TLM_PLACE_MAX);
            DP_TLM_PLACE_ (
                dp_tlm_place_same_ (got, n, one, when, n1, 1, 0, ops->tol),
                "full rows give the records of single samples");
          }
      DP_TLM_PLACE_ (twice, "the input makes events for two full stretches");

      /* Watched slowly: what the rule picks of every event, in blocks of
         several lengths, so a wanted event lies anywhere in one. And then with
         every second value on change, which the others on next must not lose
         it: first the even probes, then the odd ones. */
      for (int f = 0; !why && f < 8; f++)
        {
#define DP_TLM_PLACE_ON_CHANGE_(p)                                            \
  (t->probes[p].kind == DP_TLM_KIND_STATE || (f >= 6 && (int)(p) % 2 == f - 6))
          const size_t   cut[3] = { len, 97, 1 + len / 5 };
          const uint64_t slow   = 1 + len / (f < 3 || f >= 6 ? 7 : 31);
          for (uint32_t p = 0; p < t->n_probes; p++)
            DP_TLM_PLACE_ (dp_tlm_set_cadence (
                               t, t->probes[p].name, slow,
                               DP_TLM_PLACE_ON_CHANGE_ (p) ? "change" : "next")
                               == DP_OK,
                           "a slow cadence is taken");
          ops->reset (o);
          dp_tlm_restate (t);
          for (size_t at = 0, k = cut[f % 3]; at < len; at += k)
            {
              k = k < len - at ? k : len - at;
              dp_tlm_set_now (t, at);
              ops->steps (o, x + at, k);
            }
          n            = dp_tlm_read (t, 0, got, DP_TLM_PLACE_MAX);
          size_t wrong = 0, m;
          for (uint32_t p = 0; p < t->n_probes; p++)
            wrong += dp_tlm_place_unlike_ (one, n1, (int)p, 0, got, n, (int)p,
                                           DP_TLM_PLACE_ON_CHANGE_ (p), slow,
                                           ops->tol, &m);
          DP_TLM_PLACE_ (!wrong || f >= 6,
                         "a slow watch is every event, sampled");
          DP_TLM_PLACE_ (!wrong, "a value on change keeps its changes beside "
                                 "others on next");
#undef DP_TLM_PLACE_ON_CHANGE_
        }
      for (uint32_t p = 0; p < t->n_probes; p++)
        if (t->probes[p].kind != DP_TLM_KIND_STATE)
          (void)dp_tlm_set_cadence (t, t->probes[p].name, 0, NULL);
      dp_tlm_every_event (t);

      /* A blob that is refused starts nothing over. */
      ((unsigned char *)b0)[0] ^= 0xffu;
      DP_TLM_PLACE_ (ops->set_state (o, b0) != DP_OK, "a bad blob is refused");
      DP_TLM_PLACE_ (dp_tlm_place_events_ (t) == events,
                     "a refused blob starts nothing over");
      ((unsigned char *)b0)[0] ^= 0xffu;

      /* An enable never issued is refused, and the attachment stays. */
      DP_TLM_PLACE_ (ops->attach (o, t, "p", 60) == DP_ERR_INVALID
                         && ops->attach (o, t, "p", -2) == DP_ERR_INVALID,
                     "an enable never issued is refused");

      /* On the block's enable: the block's index. */
      DP_TLM_PLACE_ (ops->attach (o, t, "p", 0) == DP_OK, "attach on 0");
      dp_tlm_every_event (t);
      ops->reset (o);
      dp_tlm_set_now (t, 900);
      ops->steps (o, x, len);
      n = dp_tlm_read (t, 0, got, DP_TLM_PLACE_MAX);
      DP_TLM_PLACE_ (
          dp_tlm_place_same_ (got, n, one, when, n1, 0, 900, ops->tol),
          "on the block's enable the index is the block's");
    }
  free (b0);
  free (when);
  free (got);
  free (one);
  if (!why)
    (void)ops->attach (o, NULL, "p", 0);
  dp_tlm_destroy (t);
  return why;
#undef DP_TLM_PLACE_
}

/** dp_tlm_place_broken() as an assertion, naming the claim. */
#define DP_TLM_PLACE_CHECK(pfx, o, x, len)                                    \
  do                                                                          \
    {                                                                         \
      const char *_why = dp_tlm_place_broken (&pfx##_place, (o), (x), (len)); \
      DP_CHECK_MSG (_why == NULL, _why ? _why : "");                          \
    }                                                                         \
  while (0)

#endif /* DP_TLM_PLACE_TEST_H */
