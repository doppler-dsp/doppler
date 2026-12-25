#include "doppler/dp_complex.h"
#include "doppler/pn/pn_core.h"
#include "doppler/wfm_synth/wfm_synth_core.h" /* dp_wfm_synth_mls_poly() — the primitive-poly table */
#include "dp_chunk_inv.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Floating-point helpers — use inline functions, not macros, so arguments
 * are evaluated exactly once.  Safe to call with stateful step() results. */
/* Steps the LFSR until the register returns to its seed; returns the period,
 * or -1 if it exceeds 2^n (non-maximal / degenerate). */
static long
pn_period (uint64_t poly, uint32_t n, int lfsr)
{
  dp_pn_state_t *p = dp_pn_create (poly, 1, n, lfsr);
  if (!p)
    return -1;
  long per = 0;
  long cap = (n >= 31) ? (1L << 31) : (1L << n) + 2;
  do
    {
      dp_pn_step (p);
      per++;
      if (per > cap)
        {
          per = -1;
          break;
        }
    }
  while (p->reg != 1u);
  dp_pn_destroy (p);
  return per;
}

/* dp_chunk_invariance plumbing: a fresh object per partition, and one block
   call per chunk. */
static void *
ci_create (void *arg)
{
  (void)arg;
  return dp_pn_create (96, 1, 7, DP_PN_GALOIS);
}

static void
ci_destroy (void *obj)
{
  dp_pn_destroy (obj);
}

static size_t
ci_process (void *obj, const void *in, size_t n, void *out, size_t out_cap)
{
  (void)in;
  return dp_pn_generate (obj, n, out, out_cap);
}

int
main (void)
{
  dp_pn_state_t *obj = dp_pn_create (96, 1, 7, DP_PN_GALOIS);
  DP_CHECK (obj != NULL);
  if (!obj)
    return 1;

  /* ── 64-bit register: length up to 64, mask + no truncation ── */
  DP_CHECK (dp_pn_create (0, 1, 65, DP_PN_GALOIS)
            == NULL); /* length > 64 rejected */
  dp_pn_state_t *p64
      = dp_pn_create (dp_wfm_synth_mls_poly (64), 1, 64, DP_PN_GALOIS);
  DP_CHECK (p64 != NULL);
  if (p64)
    {
      DP_CHECK (p64->mask == ~(uint64_t)0); /* full 64-bit mask */
      DP_CHECK (p64->poly > 0xFFFFFFFFu);   /* 64-bit poly survived */
      int hi = 0;
      for (long i = 0; i < 300000; i++)
        {
          dp_pn_step (p64);
          if (p64->reg > 0xFFFFFFFFu)
            hi = 1;                 /* uses the high half */
          DP_CHECK (p64->reg != 0); /* never collapses to 0 */
        }
      DP_CHECK (hi);
      dp_pn_destroy (p64);
    }

  /* ── MLS table: maximal period (Galois), incl. the n > 32 path ── */
  DP_CHECK (pn_period (dp_wfm_synth_mls_poly (7), 7, DP_PN_GALOIS)
            == (1L << 7) - 1);
  DP_CHECK (pn_period (dp_wfm_synth_mls_poly (17), 17, DP_PN_GALOIS)
            == (1L << 17) - 1);
  DP_CHECK (pn_period (dp_wfm_synth_mls_poly (20), 20, DP_PN_GALOIS)
            == (1L << 20) - 1);

  /* ── Fibonacci: same primitive poly → same maximal period ── */
  DP_CHECK (pn_period (dp_wfm_synth_mls_poly (7), 7, DP_PN_FIBONACCI)
            == (1L << 7) - 1);
  DP_CHECK (pn_period (dp_wfm_synth_mls_poly (17), 17, DP_PN_FIBONACCI)
            == (1L << 17) - 1);
  DP_CHECK (pn_period (dp_wfm_synth_mls_poly (20), 20, DP_PN_FIBONACCI)
            == (1L << 20) - 1);

  /* ── Galois and Fibonacci are distinct realizations (different chips) ── */
  {
    dp_pn_state_t *g
        = dp_pn_create (dp_wfm_synth_mls_poly (9), 1, 9, DP_PN_GALOIS);
    dp_pn_state_t *f
        = dp_pn_create (dp_wfm_synth_mls_poly (9), 1, 9, DP_PN_FIBONACCI);
    int diff = 0;
    for (int i = 0; i < 511; i++)
      if (dp_pn_step (g) != dp_pn_step (f))
        diff = 1;
    DP_CHECK (diff); /* same period, different sequence/phase */
    dp_pn_destroy (g);
    dp_pn_destroy (f);
  }

  /* ── table coverage: nonzero for 2..64, zero outside ── */
  DP_CHECK (dp_wfm_synth_mls_poly (1) == 0);
  DP_CHECK (dp_wfm_synth_mls_poly (65) == 0);
  for (uint32_t n = 2; n <= 64; n++)
    DP_CHECK (dp_wfm_synth_mls_poly (n) != 0);

  /* reset */
  dp_pn_reset (obj);

  dp_pn_destroy (obj);

  /* serializable state — advance the LFSR, serialize, restore into a fresh
   * generator, and the chip stream continues identically; clobber rejects. */
  {
    dp_pn_state_t *a = dp_pn_create (96, 1, 7, DP_PN_GALOIS);
    uint8_t        ref[64], got[64];
    dp_pn_generate (a, 9, ref, 9); /* advance */
    size_t sb   = dp_pn_state_bytes (a);
    void  *blob = malloc (sb);
    dp_pn_get_state (a, blob);
    dp_pn_generate (a, 64, ref, 64); /* reference continuation */

    dp_pn_state_t *b = dp_pn_create (96, 1, 7, DP_PN_GALOIS);
    DP_CHECK (dp_pn_set_state (b, blob) == DP_OK);
    ((char *)blob)[0] ^= (char)0xFF;
    DP_CHECK (dp_pn_set_state (b, blob) == DP_ERR_INVALID);
    dp_pn_generate (b, 64, got, 64);
    for (int i = 0; i < 64; i++)
      DP_CHECK (got[i] == ref[i]);
    dp_pn_destroy (a);
    dp_pn_destroy (b);
    free (blob);
  }

  /* ── pass_capacity: emission stops at max_out (jm gh-138) ────────── */
  {
    dp_pn_state_t *g = dp_pn_create (0, 1, 7, 0);
    uint8_t        out[16];
    memset (out, 0xAA, sizeof out);
    /* Ask for 16, allow 5: exactly 5 written, the rest untouched. */
    DP_CHECK (dp_pn_generate (g, 16, out, 5) == 5);
    for (int i = 5; i < 16; i++)
      DP_CHECK (out[i] == 0xAA);
    /* Zero capacity emits nothing and does not advance the register. */
    uint64_t reg_before = g->reg;
    DP_CHECK (dp_pn_generate (g, 16, out, 0) == 0);
    DP_CHECK (g->reg == reg_before);
    dp_pn_destroy (g);
  }

  /* ── the MLS table, verified rather than assumed ───────────────────────
   * The header calls these "verified primitive polynomials (period 2^n-1)".
   * Across BOTH suites that was pinned at six entries -- n=7/17/20 here and
   * n=5/9/40 in test_pn.py -- and the other 57 were asserted only to be
   * NONZERO. A wrong entry is not a crash: it is a spreading code with a
   * short period, which quietly costs the processing gain every DSSS caller
   * is relying on.
   *
   * Stepping is the definitive check and it is affordable up to n=24
   * (~33M steps total, tens of ms). The remaining lengths cannot be walked
   * -- n=64 is 1.8e19 states -- and are certified algebraically in the
   * validator (see §2.2 there), which is cross-checked against THIS loop on
   * the overlap so the algebra is not trusted on its own word. */
  for (uint32_t n = 2; n <= 24; n++)
    {
      const uint64_t poly   = dp_pn_mls_poly (n);
      const long     period = (1L << n) - 1;

      for (int kind = DP_PN_GALOIS; kind <= DP_PN_FIBONACCI; kind++)
        {
          dp_pn_state_t *p = dp_pn_create (poly, 1, n, kind);
          DP_CHECK (p != NULL);
          if (!p)
            continue;

          /* Walk exactly one claimed period, counting output ones. The
             register must return to the seed at 2^n-1 and NOT before. */
          long ones = 0, back_at = 0;
          for (long i = 0; i < period; i++)
            {
              ones += dp_pn_step (p);
              if (p->reg == 1u && back_at == 0)
                back_at = i + 1;
            }
          DP_CHECK (back_at == period); /* maximal: no earlier return */
          /* Balance: an m-sequence has exactly 2^(n-1) ones per period,
             because the register visits every nonzero state once and half
             of those have LSB set. A non-primitive poly fails this too. */
          DP_CHECK (ones == (1L << (n - 1)));
          dp_pn_destroy (p);
        }
    }

  /* ── "they differ only in chip ordering/phase" is a stronger claim than
   * "they differ" ──────────────────────────────────────────────────────
   * Both suites asserted only that Galois != Fibonacci, which is the
   * COMPLEMENT of what the header says. The claim is that the two are one
   * sequence, and measuring it says exactly how: the Fibonacci output is
   * the Galois output read BACKWARDS about index 0,
   *
   *     fib[i] == gal[(P - i) % P],   P = 2^n - 1
   *
   * which is the "ordering" in the header's "chip ordering/phase" doing
   * real work. A plain rotation does NOT exist -- searched all P of them at
   * n=5..11 and found none -- because a Galois LFSR realizes the RECIPROCAL
   * of the polynomial its Fibonacci twin does. Pinning the closed form
   * rather than "some shift aligns them" is what makes this catch a wrong
   * fib_taps derivation: an unrelated m-sequence of the same period and
   * balance passes "they differ", and fails this. */
  for (uint32_t n = 5; n <= 11; n += 2)
    {
      const size_t   period = (size_t)((1L << n) - 1);
      const uint64_t poly   = dp_pn_mls_poly (n);
      uint8_t       *g = malloc (period), *f = malloc (period);
      DP_CHECK (g && f);
      if (!g || !f)
        {
          free (g);
          free (f);
          continue;
        }
      dp_pn_state_t *pg = dp_pn_create (poly, 1, n, DP_PN_GALOIS);
      dp_pn_state_t *pf = dp_pn_create (poly, 1, n, DP_PN_FIBONACCI);
      DP_CHECK (pg && pf);
      dp_pn_generate (pg, period, g, period);
      dp_pn_generate (pf, period, f, period);

      int reversed_ok = 1, identical = 1;
      for (size_t i = 0; i < period; i++)
        {
          if (f[i] != g[(period - i) % period])
            reversed_ok = 0;
          if (f[i] != g[i])
            identical = 0;
        }
      DP_CHECK (reversed_ok); /* one sequence, read the other way */
      DP_CHECK (!identical);  /* and genuinely not the same order */

      dp_pn_destroy (pg);
      dp_pn_destroy (pf);
      free (g);
      free (f);
    }

  /* ── reset actually restarts the sequence ──────────────────────────────
   * `dp_pn_reset (obj)` was CALLED above with nothing asserted after it -- a
   * reset that reloaded nothing at all passed. Python covers this; C did
   * not, and C is the only face the sanitisers run. Advance first, so the
   * register is provably not already at the seed when reset is called. */
  {
    dp_pn_state_t *r = dp_pn_create (dp_pn_mls_poly (7), 1, 7, DP_PN_GALOIS);
    uint8_t        first[32], again[32];
    DP_CHECK (dp_pn_generate (r, 32, first, 32) == 32);
    DP_CHECK (r->reg != r->seed); /* precondition: state really moved */
    dp_pn_reset (r);
    DP_CHECK (r->reg == r->seed);
    DP_CHECK (dp_pn_generate (r, 32, again, 32) == 32);
    for (int i = 0; i < 32; i++)
      DP_CHECK (again[i] == first[i]);
    dp_pn_destroy (r);
  }

  /* ── the constructor's documented rejects, and the NULL no-op ──────────
   * "seed must be non-zero (the all-zero state is a fixed point)" and
   * "length 1..64" are contract, and neither was exercised here. */
  DP_CHECK (dp_pn_create (dp_pn_mls_poly (7), 0, 7, DP_PN_GALOIS) == NULL);
  DP_CHECK (dp_pn_create (dp_pn_mls_poly (7), 1, 0, DP_PN_GALOIS) == NULL);

  /* The fixed point is the MASKED seed's, not the argument's (doppler#1640).
   * 128 is non-zero and its low seven bits are all zero, so it passed the
   * `seed == 0` check and then emptied a 7-bit register: a constant stream
   * at exit 0, reachable because a source's seed also seeds its noise.
   * Refused now -- and a wide seed whose masked value is NOT zero stays the
   * documented, working case. */
  DP_CHECK_MSG (dp_pn_create (dp_pn_mls_poly (7), 128, 7, DP_PN_GALOIS)
                    == NULL,
                "a seed that masks to the all-zero register is refused");
  DP_CHECK_MSG (
      dp_pn_create (dp_pn_mls_poly (7), (uint64_t)1 << 40, 7, DP_PN_FIBONACCI)
          == NULL,
      "...in either realisation, for any multiple of 2^n");
  {
    dp_pn_state_t *w = dp_pn_create (dp_pn_mls_poly (7), 129, 7, DP_PN_GALOIS);
    DP_CHECK_MSG (w && w->seed == 1u, "129 on 7 bits masks to 1 and builds");
    dp_pn_destroy (w);
  }
  dp_pn_destroy (NULL); /* documented no-op; a crash here is the test */

  /* ── "A zero poly is not a polynomial" ─────────────────────────────────
   * The header's own warning: dp_pn_create takes the mask verbatim, so poly=0
   * is a register with no feedback -- it shifts the seed out and then emits
   * zeros forever, giving "a constant field that still looks like a field".
   * Pinned because it is what every caller's `poly ? poly : dp_pn_mls_poly(n)`
   * resolution exists to avoid; if this ever started auto-selecting, that
   * resolution would be silently dead code. */
  {
    const uint32_t n = 7;
    dp_pn_state_t *z = dp_pn_create (0, 0x7F, n, DP_PN_GALOIS);
    DP_CHECK (z != NULL);
    if (z)
      {
        uint8_t chips[128];
        DP_CHECK (dp_pn_generate (z, 128, chips, 128) == 128);
        /* The seed shifts out over the first `n` chips ... */
        int any_one = 0;
        for (uint32_t i = 0; i < n; i++)
          any_one |= chips[i];
        DP_CHECK (any_one); /* precondition: the seed really was emitted */
        /* ... and everything after it is zero, forever. */
        for (size_t i = n; i < 128; i++)
          DP_CHECK (chips[i] == 0);
        DP_CHECK (z->reg == 0);
        dp_pn_destroy (z);
      }
  }

  /* ── dp_pn_create_mls: the resolution, as a constructor ────────────────
   * dp_pn_create stays verbatim (pinned just above); dp_pn_create_mls is
   * `poly ? poly : dp_pn_mls_poly (length)` in front of it, and is what the PN
   * binding calls. */
  {
    /* poly 0 is the m-sequence polynomial, bit-for-bit what the caller
       would have got by resolving it themselves, in both realisations and
       across widths that straddle 32 (poly > 2^32) and the 64-bit top. */
    const uint32_t widths[] = { 2, 5, 7, 9, 16, 20, 32, 33, 64 };
    for (size_t w = 0; w < sizeof (widths) / sizeof (widths[0]); w++)
      for (int kind = DP_PN_GALOIS; kind <= DP_PN_FIBONACCI; kind++)
        {
          const uint32_t n = widths[w];
          dp_pn_state_t *a = dp_pn_create_mls (0, 1, n, kind);
          dp_pn_state_t *b = dp_pn_create (dp_pn_mls_poly (n), 1, n, kind);
          DP_CHECK (a != NULL && b != NULL);
          if (a && b)
            {
              uint8_t ca[256], cb[256];
              DP_CHECK (a->poly == b->poly && a->poly != 0);
              DP_CHECK (dp_pn_generate (a, 256, ca, 256) == 256);
              DP_CHECK (dp_pn_generate (b, 256, cb, 256) == 256);
              DP_CHECK (memcmp (ca, cb, sizeof ca) == 0);
            }
          dp_pn_destroy (a);
          dp_pn_destroy (b);
        }

    /* A non-zero poly is taken as given, not replaced by the table's. */
    {
      dp_pn_state_t *p = dp_pn_create_mls (0x30, 1, 7, DP_PN_GALOIS);
      DP_CHECK (p != NULL && p->poly == 0x30u);
      dp_pn_destroy (p);
    }

    /* A width with no m-sequence keeps poly 0 and builds as dp_pn_create
       builds it -- the width-1 PN() the Python tests pin. 65 has no register
       to build, and a seed that masks to zero is refused, as before. */
    {
      dp_pn_state_t *one = dp_pn_create_mls (0, 1, 1, DP_PN_GALOIS);
      DP_CHECK (one != NULL && one->poly == 0u);
      dp_pn_destroy (one);
    }
    DP_CHECK (dp_pn_create_mls (0, 1, 65, DP_PN_GALOIS) == NULL);
    DP_CHECK (dp_pn_create_mls (0, 0, 7, DP_PN_GALOIS) == NULL);
    DP_CHECK (dp_pn_create_mls (0, 1, 0, DP_PN_GALOIS) == NULL);
  }

  /* set_state refuses a register create() could never fill (doppler#2641):
     zero emits zeros forever, and a bit above the length shifts into the
     Fibonacci sequence. Both realizations, each forged blob passing the
     envelope, the target's own blob byte-identical afterwards. */
  {
    const int kinds[] = { DP_PN_GALOIS, DP_PN_FIBONACCI };
    for (int ki = 0; ki < 2; ki++)
      {
        dp_pn_state_t *p = dp_pn_create (96, 1, 7, kinds[ki]);
        uint8_t        chips[9];
        dp_pn_generate (p, 9, chips, 9);
        size_t sb = dp_pn_state_bytes (p);
        /* Room for the register past the envelope, required up front so
           the compiler cannot see a path where the forged offset passes the
           end (gcc's -Wstringop-overflow otherwise flags these memcpys). */
        DP_REQUIRE (sb >= sizeof (dp_state_hdr_t) + sizeof (uint64_t));
        unsigned char *blob   = malloc (sb);
        unsigned char *before = malloc (sb);
        unsigned char *after  = malloc (sb);
        dp_pn_get_state (p, before);
        const uint64_t bad[] = { 0, 128, 129 };
        for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++)
          {
            memcpy (blob, before, sb);
            memcpy (blob + sizeof (dp_state_hdr_t), &bad[k], sizeof bad[k]);
            DP_CHECK (dp_state_validate (blob, sb, DP_PN_STATE_MAGIC,
                                         DP_PN_STATE_VERSION)
                      == DP_OK);
            DP_CHECK (dp_pn_set_state (p, blob) == DP_ERR_INVALID);
            dp_pn_get_state (p, after);
            DP_CHECK (memcmp (before, after, sb) == 0);
          }
        memcpy (blob, before, sb);
        uint64_t top = 64; /* the top bit of a 7-bit register is legal */
        memcpy (blob + sizeof (dp_state_hdr_t), &top, sizeof top);
        DP_CHECK (dp_pn_set_state (p, blob) == DP_OK);
        free (blob);
        free (before);
        free (after);
        dp_pn_destroy (p);
      }
  }

  /* Every configuration create() accepts restores its own blob, at every
     step (doppler#2641 follow-up). A Galois poly without the x^length term
     can run its register down to zero -- PN(poly=3, seed=7, length=4) does
     in its first step -- and set_state refused that blob as "a register
     create() could never fill". Sweep every poly and every seed on 1..6
     bits, both realizations, through more steps than the period. */
  {
    size_t refused = 0, zeros = 0;
    for (uint32_t L = 1; L <= 6; L++)
      for (int ki = 0; ki < 2; ki++)
        for (uint64_t poly = 0; poly < ((uint64_t)1 << L); poly++)
          for (uint64_t seed = 1; seed < ((uint64_t)1 << L); seed++)
            {
              dp_pn_state_t *p = dp_pn_create (
                  poly, seed, L, ki ? DP_PN_FIBONACCI : DP_PN_GALOIS);
              if (!p)
                {
                  refused++;
                  continue;
                }
              unsigned char blob[sizeof (dp_state_hdr_t) + sizeof (uint64_t)];
              for (uint32_t step = 0; step < ((uint32_t)1 << L) + 2; step++)
                {
                  uint8_t chip;
                  dp_pn_get_state (p, blob);
                  zeros += p->reg == 0;
                  if (dp_pn_set_state (p, blob) != DP_OK)
                    refused++;
                  dp_pn_generate (p, 1, &chip, 1);
                }
              dp_pn_destroy (p);
            }
    DP_CHECK (refused == 0);
    DP_CHECK (zeros > 0); /* non-vacuous: some config did reach zero */
  }

  /* The chips do not depend on how many are asked for at a time. */
  {
    enum
    {
      N = 5000 /* past the harness's longest chunk */
    };
    dp_ci_spec_t spec = {
      .name     = "pn",
      .create   = ci_create,
      .destroy  = ci_destroy,
      .process  = ci_process,
      .out_size = sizeof (uint8_t),
      .out_cap  = N,
    };
    DP_CHECK (dp_chunk_invariance (&spec, NULL, N) == 0);
  }

  DP_TEST_END ("test_pn_core");
}
