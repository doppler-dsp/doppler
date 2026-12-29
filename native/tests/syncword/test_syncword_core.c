/*
 * test_syncword_core.c — the general marker search, and its threshold.
 *
 * `test_ccsds_tm_asm.c` already holds the search to the CCSDS marker: found
 * where it was put, at the last legal offset, in either polarity, first
 * below threshold rather than best, and never invented in random data. Since
 * `dp_ccsds_tm_asm_find` is now `dp_syncword_search` with `0x1ACFFC1D` in it,
 * repeating those here would be two files agreeing about one kernel.
 *
 * What only THIS component can be wrong about is the two things the CCSDS
 * test cannot see:
 *
 * 1. **Generality.** Every case over there is 32 bits long, so a search that
 *    hardcoded 32 -- in the loop bound, or in the `n - d` that turns a
 *    distance into its complement's -- would pass all of it. The marker
 *    lengths below are deliberately odd, short and long.
 * 2. **The arithmetic beside the search.** `pfa` and `max_errors_for` are
 *    the answer to doppler#897, and nothing measured them. They are checked
 *    against an EXHAUSTIVE enumeration rather than against a second copy of
 *    the closed form, and then against the search itself: a formula that
 *    disagrees with the detector it is meant to size is worse than no
 *    formula, because a caller would trust it.
 */
#include "dp_rng_test.h"
#include "dp_test.h"

#include "doppler/syncword/syncword_core.h"

#include <stdlib.h>
#include <string.h>

/* Hamming distance between two bytes read as 8 independent bits. Written as
 * a loop over bits rather than a popcount intrinsic so it shares nothing
 * with the kernel it is the oracle for. */
static unsigned
hamming8 (unsigned a, unsigned b)
{
  unsigned d = 0u, x = (a ^ b) & 0xFFu;
  for (unsigned i = 0; i < 8u; i++)
    d += (x >> i) & 1u;
  return d;
}

/* Expand a byte to 8 unpacked bits, MSB first. */
static void
byte_bits (unsigned v, uint8_t *out)
{
  for (unsigned i = 0; i < 8u; i++)
    out[i] = (uint8_t)((v >> (7u - i)) & 1u);
}

int
main (void)
{
  /* ── 1. the refusals ──────────────────────────────────────────────────────
   *
   * An empty marker matches every offset with zero errors, so a searcher
   * built from one would report frame sync immediately and forever. That is
   * not a degenerate search but a wrong one, and it is refused where a
   * caller can see it rather than at every find.
   */
  {
    DP_CHECK_MSG (dp_syncword_create (NULL, 0) == NULL,
                  "a NULL marker must be refused");
    uint8_t m = 1u;
    DP_CHECK_MSG (dp_syncword_create (&m, 0) == NULL,
                  "an empty marker must be refused -- it matches everywhere");
  }

  /* ── 2. the marker is COPIED ──────────────────────────────────────────────
   *
   * The header promises a searcher outlives the array it was built from,
   * which is what lets `SyncFinder(dp_asm_bits())` work at all: numpy
   * frees that temporary the moment the constructor returns. A searcher
   * holding the caller's pointer would search whatever landed there next,
   * and would do it silently.
   */
  {
    uint8_t m[13] = { 1, 0, 1, 1, 0, 1, 0, 0, 0, 1, 1, 1, 0 };
    uint8_t keep[13];
    memcpy (keep, m, sizeof m);

    dp_syncword_state_t *f = dp_syncword_create (m, sizeof m);
    DP_REQUIRE (f != NULL);
    memset (m, 0, sizeof m); /* the caller reuses their buffer */

    uint8_t bits[60] = { 0 };
    memcpy (bits + 21, keep, sizeof keep);
    dp_syncword_result_t h = dp_syncword_find (f, bits, sizeof bits, 0u);
    DP_CHECK_MSG (h.found && h.offset == 21u,
                  "the searcher must still hold the ORIGINAL marker");
    DP_CHECK (dp_syncword_pfa (f, 0u) > 0.0); /* nbits survived too */
    dp_syncword_destroy (f);
  }

  /* ── 3. a miss is an answer, not an absence ───────────────────────────────
   *
   * The record carries `found` rather than spelling a miss as a sentinel
   * offset, because offset 0 is a perfectly good place for a marker to be.
   * A caller reading `offset` without `found` must get something that is
   * obviously not a location.
   */
  {
    uint8_t              m[9] = { 1, 1, 0, 1, 0, 0, 1, 0, 1 };
    dp_syncword_state_t *f    = dp_syncword_create (m, sizeof m);
    DP_REQUIRE (f != NULL);

    uint8_t              bits[40] = { 0 };
    dp_syncword_result_t h = dp_syncword_find (f, bits, sizeof bits, 0u);
    DP_CHECK_MSG (!h.found, "a marker that is not there must not be found");
    DP_CHECK_MSG (h.offset == 0u && h.inverted == 0 && h.errors == 0u,
                  "a miss must return the record zeroed, not partly filled");

    /* Shorter than the marker: nothing to correlate against. */
    h = dp_syncword_find (f, bits, 8u, 32u);
    DP_CHECK_MSG (!h.found, "a run shorter than the marker cannot hold one");
    dp_syncword_destroy (f);
  }

  /* ── 4. polarity, at a length that is not 32 ──────────────────────────────
   *
   * The kernel derives an inverted match's distance as `n_marker - d`. Every
   * CCSDS case is 32 bits, so a hardcoded 32 there is invisible: it would
   * report an inverted 9-bit marker as having `32 - d` errors, which for a
   * clean inverted match is 23 -- outside every tolerance a caller would set,
   * so the frame is simply lost and nothing says why.
   */
  {
    uint8_t              m[9] = { 1, 1, 0, 1, 0, 0, 1, 0, 1 };
    dp_syncword_state_t *f    = dp_syncword_create (m, sizeof m);
    DP_REQUIRE (f != NULL);

    uint8_t bits[50];
    for (size_t i = 0; i < sizeof bits; i++)
      bits[i] = 1u; /* complement of the zero background */
    for (size_t i = 0; i < sizeof m; i++)
      bits[17 + i] = (uint8_t)(m[i] ^ 1u);

    dp_syncword_result_t h = dp_syncword_find (f, bits, sizeof bits, 0u);
    DP_REQUIRE (h.found);
    DP_CHECK_MSG (h.offset == 17u, "an inverted marker is still at 17");
    DP_CHECK_MSG (h.inverted, "...and must be REPORTED as inverted");
    DP_CHECK_MSG (h.errors == 0u,
                  "an exactly inverted marker is zero errors from the "
                  "complement, whatever the marker's length");
    dp_syncword_destroy (f);
  }

  /* ── 5. FIRST below threshold, at a long marker ───────────────────────────
   *
   * The promise is not a style choice: a best-match search must see the
   * whole stream before it can answer, which a synchroniser on a live
   * capture cannot do. Two markers, the earlier one worse -- and a length
   * (57) that is neither 32 nor a multiple of 8.
   */
  {
    enum
    {
      NM    = 57,
      FIRST = 30,
      BEST  = 200,
      N     = 400
    };
    uint8_t  m[NM];
    uint32_t st = 7u;
    for (size_t i = 0; i < NM; i++)
      m[i] = (uint8_t)(dp_xs32 (&st) & 1u);

    dp_syncword_state_t *f = dp_syncword_create (m, NM);
    DP_REQUIRE (f != NULL);

    uint8_t bits[N] = { 0 };
    memcpy (bits + FIRST, m, NM);
    bits[FIRST + 3] ^= 1u;
    bits[FIRST + 19] ^= 1u;
    memcpy (bits + BEST, m, NM);

    dp_syncword_result_t h = dp_syncword_find (f, bits, N, 2u);
    DP_REQUIRE (h.found);
    DP_CHECK_MSG (h.offset == FIRST && h.errors == 2u,
                  "the FIRST marker within tolerance wins, and reports its "
                  "own distance rather than the better one's");

    h = dp_syncword_find (f, bits, N, 1u);
    DP_REQUIRE (h.found);
    DP_CHECK_MSG (h.offset == BEST && h.errors == 0u,
                  "tighten the tolerance and the later clean marker becomes "
                  "the first that qualifies -- a threshold, not a ranking");
    dp_syncword_destroy (f);
  }

  /* ── 6. pfa against an EXHAUSTIVE count ───────────────────────────────────
   *
   * `2 * sum_{i<=t} C(n,i) / 2^n` summed in log space is not obviously the
   * same thing as "how many of the 2^n windows are acceptable", and the
   * difference is exactly the kind that reads plausible. So count them: for
   * an 8-bit marker every possible window fits in a loop, and the oracle
   * shares no arithmetic with the kernel -- no lgamma, no binomial, just a
   * distance and a comparison.
   *
   * The t >= 4 rows are the clamp: at 2t >= n every window is within t of
   * one polarity or the other, and the closed form's factor of two
   * double-counts. Both must land on exactly 1.
   */
  {
    const unsigned M = 0xB4u;
    uint8_t        mb[8];
    byte_bits (M, mb);
    dp_syncword_state_t *f = dp_syncword_create (mb, 8u);
    DP_REQUIRE (f != NULL);

    for (unsigned t = 0; t <= 8u; t++)
      {
        unsigned hits = 0u;
        for (unsigned w = 0; w < 256u; w++)
          {
            const unsigned d = hamming8 (w, M);
            if (d <= t || 8u - d <= t)
              hits++;
          }
        const double want = (double)hits / 256.0;
        DP_CHECK_NEAR (dp_syncword_pfa (f, t), want, 1e-12);
      }
    DP_CHECK_MSG (dp_syncword_pfa (f, 4u) == 1.0,
                  "at 2t >= n every window matches one polarity: exactly 1");
    dp_syncword_destroy (f);
  }

  /* ── 7. the formula and the SEARCH agree ──────────────────────────────────
   *
   * A false-alarm probability that disagrees with the detector it is meant
   * to size is worse than none at all, because a caller would trust it to
   * pick `max_errors`. Nothing above connects the two: section 6 checks the
   * arithmetic against a count, and every other section checks the search
   * against a marker that is really there.
   *
   * So: draw independent random windows, run the real search over each, and
   * compare the rate it accepts them at against what `pfa` predicted. An
   * 8-bit marker is chosen because the answer is then large enough to
   * measure -- at 32 bits and a usable threshold the rate is 1e-8 and 20000
   * trials would measure zero either way.
   */
  {
    enum
    {
      TRIALS = 20000
    };
    const unsigned M = 0x6Eu;
    uint8_t        mb[8];
    byte_bits (M, mb);
    dp_syncword_state_t *f = dp_syncword_create (mb, 8u);
    DP_REQUIRE (f != NULL);

    for (unsigned t = 1u; t <= 2u; t++)
      {
        uint32_t st   = 20260820u + t;
        unsigned hits = 0u;
        for (unsigned k = 0; k < TRIALS; k++)
          {
            uint8_t w[8];
            for (unsigned i = 0; i < 8u; i++)
              w[i] = (uint8_t)(dp_xs32 (&st) & 1u);
            /* n_bits == 8 leaves exactly one offset, so this is a single
               accept/reject of the detector rather than a search. */
            if (dp_syncword_find (f, w, 8u, t).found)
              hits++;
          }
        const double got  = (double)hits / (double)TRIALS;
        const double want = dp_syncword_pfa (f, t);
        DP_CHECK_NEAR (got, want, 0.15 * want);
      }
    dp_syncword_destroy (f);
  }

  /* ── 8. max_errors_for is the threshold, and it is TIGHT ──────────────────
   *
   * The answer to doppler#897. Two ways to be wrong and both are checked,
   * because either alone is satisfied by a constant: a value that meets the
   * bound proves nothing if a larger one would have met it too (the function
   * would be needlessly strict, and a caller would lose frames), and a value
   * one step past the bound is the false-frame rate the caller asked not to
   * have.
   */
  {
    uint8_t  m[32];
    uint32_t st = 99u;
    for (size_t i = 0; i < sizeof m; i++)
      m[i] = (uint8_t)(dp_xs32 (&st) & 1u);
    dp_syncword_state_t *f = dp_syncword_create (m, sizeof m);
    DP_REQUIRE (f != NULL);

    const size_t W[]    = { 32u, 96u, 4096u, 100000u };
    const double target = 1e-3;
    int          prev   = 33;
    for (size_t i = 0; i < sizeof W / sizeof W[0]; i++)
      {
        const int t = dp_syncword_max_errors_for (f, W[i], target);
        DP_REQUIRE (t >= 0);

        const double at
            = 1.0 - pow (1.0 - dp_syncword_pfa (f, (uint32_t)t), (double)W[i]);
        const double next
            = 1.0
              - pow (1.0 - dp_syncword_pfa (f, (uint32_t)t + 1), (double)W[i]);
        DP_CHECK_MSG (at <= target,
                      "the returned tolerance must MEET the false-frame rate");
        DP_CHECK_MSG (next > target,
                      "...and one more must exceed it -- otherwise the "
                      "caller is being made stricter than they asked");

        DP_CHECK_MSG (t <= prev,
                      "search a longer window and the affordable tolerance "
                      "falls; it can never rise");
        prev = t;
      }

    /* Far enough past the marker's own resolution and nothing is affordable:
       even an exact match false-hits within this window more often than the
       caller allows. -1 says so rather than returning 0, which a caller
       would read as "exact matches only" and act on. */
    DP_CHECK_MSG (dp_syncword_max_errors_for (f, (size_t)1e12, 1e-9) == -1,
                  "an unachievable rate must be reported, not rounded to 0");
    dp_syncword_destroy (f);
  }

  /* ── 8a. a limit that is the rate itself, and every other one ───────────
   *
   * Asked for a tolerance's own rate, the answer is that tolerance, for
   * every length: dp_syncword_max_errors() comes to the number by way of a
   * logarithm, so without DP_SYNCWORD_TIE the last digit decides. And no
   * other answer moves: over a grid of limits it is the one the plain
   * comparison gives. Sabotage: DP_SYNCWORD_TIE 0 -> ties refused; 0.01 ->
   * the grid differs.
   */
  {
    static const size_t len[]
        = { 8, 11, 12, 16, 24, 32, 48, 64, 128, 255, 1024 };
    static const size_t window[] = { 1, 16, 1000, 1000000 };
    size_t              ties = 0, grid = 0;
    for (size_t i = 0; i < sizeof len / sizeof *len; i++)
      {
        const size_t n = len[i];
        for (unsigned t = 0; t < 30u && 2u * t + 1u < n; t++, ties++)
          DP_CHECK (
              dp_syncword_max_errors (n, 1u, dp_syncword_search_pfa (n, t))
              == (int)t);
        for (size_t w = 0; w < sizeof window / sizeof *window; w++)
          for (int e = 0; e < 60; e++, grid++)
            {
              /* 1e-12 up to 0.5, then from 0.5 to 1 - 1e-12 */
              const double lo    = pow (10.0, -12.0 + 0.4 * (e % 30));
              const double pfa   = e < 30 ? 0.5 * lo : 1.0 - 0.5 * lo;
              int          plain = -1;
              for (size_t t = 0; t <= n; t++, plain++)
                if (-expm1 ((double)window[w]
                            * log1p (-dp_syncword_search_pfa (n, (unsigned)t)))
                    > pfa)
                  break;
              DP_CHECK (dp_syncword_max_errors (n, window[w], pfa) == plain);
            }
      }
    /* The two sides above are often the same bits. A limit just under the
       rate asks for the margin on every platform, of both functions. */
    uint8_t      eb90[16];
    const double under = dp_syncword_search_pfa (16u, 1u) * (1.0 - 1e-12);
    for (unsigned b = 0; b < 16u; b++)
      eb90[b] = (uint8_t)((0xEB90u >> (15u - b)) & 1u);
    DP_CHECK (dp_syncword_max_errors (16u, 1u, under) == 1);
    DP_CHECK (dp_syncword_stream_errors (eb90, 16u, under) == 1);
    printf ("  tolerances: %zu limits that are a rate, %zu others\n", ties,
            grid);
  }

  /* ── 8b. the tolerance for a marker looked for at every offset ───────────
   *
   * The reference is CCSDS 231.0-B-4's one error in 0xEB90. The answers are
   * held to a COUNT of every pattern the unknown bits can take, not to the
   * formula again; and the runs, which pass on length alone, are refused.
   */
  {
    const double pfa = dp_syncword_search_pfa (16u, 1u);
    DP_CHECK_MSG (fabs (pfa - 34.0 / 65536.0) < 1e-12,
                  "one error in 16 bits, either polarity: 1 in 1,928");

    static const struct
    {
      uint64_t value;
      size_t   n;
      int      want;
    } row[] = {
      { 0xEB90u, 16, 1 },      { 0xFACu, 12, 0 },
      { 0xFAF320u, 24, 3 },    { 0x1ACFFC1Du, 32, 5 },
      { 0x7ACu, 11, -1 }, /* too short even for an exact match */
      { 0xAAAAAAAAu, 32, -1 }, { 0xFFFFu, 16, -1 },
      { 0xF0F0u, 16, -1 },     { 0x034776C7272895B0u, 64, 17 },
    };
    uint8_t m[64];
    for (size_t i = 0; i < sizeof row / sizeof *row; i++)
      {
        for (size_t b = 0; b < row[i].n; b++)
          m[b] = (uint8_t)((row[i].value >> (row[i].n - 1u - b)) & 1u);
        const int got = dp_syncword_stream_errors (m, row[i].n, pfa);
        DP_CHECK_MSG (got == row[i].want, "the tolerance of a known marker");
        if (got != row[i].want)
          printf ("  marker %u: %d, not %d\n", (unsigned)i, got, row[i].want);

        /* what its length alone would have allowed the refused runs */
        if (row[i].want < 0 && row[i].n >= 16u)
          DP_CHECK (dp_syncword_max_errors (row[i].n, 1u, pfa) >= 1);

        if (row[i].n != 16u)
          continue;
        /* Every offset that overlaps the marker early, every pattern of the
           bits it does not cover. Late is the same count mirrored. */
        int counted = -1;
        for (unsigned t = 0; t <= 1u; t++)
          {
            double own = 0.0;
            for (size_t k = 1; k < 16u; k++)
              {
                size_t hits = 0;
                for (uint32_t fill = 0; fill < (1u << k); fill++)
                  {
                    uint8_t           w[16];
                    dp_syncword_hit_t h;
                    for (size_t b = 0; b < 16u; b++)
                      w[b] = b < k ? (uint8_t)((fill >> b) & 1u) : m[b - k];
                    hits += (size_t)dp_syncword_search (w, 16u, m, 16u, t, &h);
                  }
                own += (double)hits / (double)(1u << k);
              }
            if (own / 15.0 <= pfa)
              counted = (int)t;
          }
        DP_CHECK_MSG (counted == row[i].want,
                      "and the count of every pattern gives the same");
      }

    /* The word sent twice is as long as the CCSDS marker, and half a marker
       away it meets itself: it gets less than its length allows. */
    for (size_t b = 0; b < 32u; b++)
      m[b] = (uint8_t)((0xEB90EB90u >> (31u - b)) & 1u);
    const int twice = dp_syncword_stream_errors (m, 32u, pfa);
    DP_CHECK_MSG (twice >= 0 && twice < dp_syncword_max_errors (32u, 1u, pfa),
                  "a word sent twice gets less than its length allows");
    DP_CHECK (dp_syncword_stream_errors (m, 0u, pfa) == -1);
  }

  /* ── 8c. the tolerance when nobody has chosen one ────────────────────────
   *
   * The fewest errors that miss a marker no more often than 0xEB90 with one,
   * and never more than 8b allows. How often is worked out here bit by bit,
   * so that the closed form is not held to itself.
   */
  {
    static const struct
    {
      uint64_t value;
      size_t   n;
      int      want[3]; /* with 1 bit in 80, 20 and 10 wrong */
    } row[] = {
      { 0xEB90u, 16, { 1, 1, 1 } },
      { 0x1D721u, 17, { 1, 1, 1 } }, /* two would start too often */
      { 0xFAF320u, 24, { 2, 2, 2 } },
      { 0x1ACFFC1Du, 32, { 2, 3, 3 } },
      { 0x034776C7272895B0u, 64, { 3, 5, 6 } },
      { 0xFACu, 12, { 0, 0, 0 } },
      { 0x7ACu, 11, { -1, -1, -1 } },
      { 0xAAAAAAAAu, 32, { -1, -1, -1 } },
    };
    static const double ber[3] = { 1.0 / 80.0, 1.0 / 20.0, 1.0 / 10.0 };
    const double        pfa    = dp_syncword_search_pfa (16u, 1u);
    DP_CHECK (DP_SYNCWORD_REF_BER == ber[2]);
    for (int e = 0; e < 3; e++)
      {
        double limit = 0.0;
        for (size_t i = 0; i < sizeof row / sizeof *row; i++)
          {
            const size_t n = row[i].n;
            uint8_t      m[64];
            for (size_t b = 0; b < n; b++)
              m[b] = (uint8_t)((row[i].value >> (n - 1u - b)) & 1u);
            const int got = dp_syncword_marker_errors (m, n, ber[e]);
            DP_CHECK_MSG (got == row[i].want[e], "a known marker's tolerance");
            if (got != row[i].want[e])
              printf ("  marker %u at %.4f: %d, not %d\n", (unsigned)i, ber[e],
                      got, row[i].want[e]);
            if (got < 0)
              continue;

            /* p[k]: k of the bits so far are wrong */
            double p[65] = { 1.0 };
            for (size_t b = 0; b < n; b++)
              for (size_t k = b + 2u; k-- > 0u;)
                p[k] = p[k] * (1.0 - ber[e]) + (k ? p[k - 1u] * ber[e] : 0.0);
            double missed[2] = { 1.0, 1.0 }; /* at `got`, and one fewer */
            for (int k = 0; k <= got; k++)
              {
                missed[0] -= p[k];
                missed[1] -= k < got ? p[k] : 0.0;
              }
            DP_CHECK (
                fabs (dp_syncword_tail_at (n, got, ber[e]) - (1.0 - missed[0]))
                < 1e-12);
            if (i == 0)
              limit = missed[0];
            const int most = dp_syncword_stream_errors (m, n, pfa);
            DP_CHECK (got <= most);
            DP_CHECK_MSG (got == most || missed[0] <= limit + 1e-12,
                          "missed no more often than 0xEB90 with one");
            DP_CHECK_MSG (got == 0 || missed[1] > limit,
                          "the failing case: one error fewer misses more");
          }
      }
    uint8_t one[16] = { 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0 };
    DP_CHECK (dp_syncword_marker_errors (one, 16u, 0.0) == 0);
    DP_CHECK (dp_syncword_tail_at (16u, 3, 1.0) == 0.0
              && dp_syncword_tail_at (16u, 16, 1.0) == 1.0);
  }

  /* ── 9. a marker that repeats ─────────────────────────────────────────────
   *
   * An alternating run then a word: 2 bits early it disagrees only where the
   * word is, so the first acceptable offset is not the marker's. `span`
   * compares the ones after it. Each check has the case it rejects beside
   * it: the same call without the span, or with one too short to reach.
   */
  {
    enum
    {
      RUN = 32,
      NM  = RUN + 8,
      AT  = 50,
      N   = 160,
      T   = 8
    };
    uint8_t m[NM];
    for (size_t i = 0; i < RUN; i++)
      m[i] = (uint8_t)(1u ^ (i & 1u));
    byte_bits (0xEBu, m + RUN);
    dp_syncword_state_t *f = dp_syncword_create (m, NM);
    DP_REQUIRE (f != NULL);

    for (unsigned inv = 0u; inv <= 1u; inv++)
      {
        uint8_t bits[N];
        memset (bits, (int)inv, sizeof bits);
        for (size_t i = 0; i < NM; i++)
          bits[AT + i] = (uint8_t)(m[i] ^ inv);
        bits[AT + 5] ^= 1u; /* one channel error: the best is not zero */

        const dp_syncword_result_t first = dp_syncword_find (f, bits, N, T);
        DP_REQUIRE (first.found);
        DP_CHECK_MSG (first.offset < AT,
                      "without a span the repeat wins: the case this is for");
        const size_t gap = AT - first.offset;

        const dp_syncword_result_t best
            = dp_syncword_find_span (f, bits, N, T, RUN);
        DP_REQUIRE (best.found);
        DP_CHECK_MSG (best.offset == AT && best.errors == 1u
                          && best.inverted == (int)inv,
                      "with one, the offset with the fewest errors wins, "
                      "and its polarity and errors come with it");
        DP_CHECK_MSG (dp_syncword_find_span (f, bits, N, T, gap).offset == AT,
                      "the span counts offsets after the first: the last "
                      "of them competes");
        DP_CHECK_MSG (dp_syncword_find_span (f, bits, N, T, gap - 1u).offset
                          < AT,
                      "...and one short of it does not");
        DP_CHECK_MSG (
            dp_syncword_find_span (f, bits, AT + NM, T, SIZE_MAX).offset == AT,
            "a span past the end of the bits stops at the end");

        /* Two equally good markers: the earlier is the answer. */
        uint8_t two[2 * N];
        memcpy (two, bits, N);
        memcpy (two + N, bits, N);
        DP_CHECK_MSG (dp_syncword_find_span (f, two, 2 * N, T, 2 * N).offset
                          == AT,
                      "a tie goes to the earliest");
      }

    /* Found or not is settled at the first acceptable offset, whatever the
       span: on random bits the two searches agree every time, and both
       answers occur. */
    uint32_t st     = 3978u;
    unsigned hits   = 0u;
    unsigned differ = 0u;
    for (unsigned k = 0; k < 2000u; k++)
      {
        uint8_t w[N];
        for (size_t i = 0; i < N; i++)
          w[i] = (uint8_t)(dp_xs32 (&st) & 1u);
        const int a = dp_syncword_find (f, w, N, 10u).found;
        const int b = dp_syncword_find_span (f, w, N, 10u, RUN).found;
        hits += (unsigned)a;
        differ += (unsigned)(a != b);
      }
    DP_CHECK_MSG (hits > 100u && hits < 1900u, "both answers must occur");
    DP_CHECK_MSG (differ == 0u, "a span must not change whether it is found");
    dp_syncword_destroy (f);
  }

  DP_TEST_END ("syncword_core");
}
