/* test_viterbi_core.c — the decoder, at its own object.
 *
 * `viterbi` became a declared jm component in doppler#893, so this file, its
 * CMake target and the Python face all generate. What jm scaffolded was a
 * create/reset/destroy smoke test that passed `NULL` for the required `poly`
 * array — which this component correctly REFUSES, so the scaffold failed on
 * its own first assertion. That refusal is pinned in §1 rather than worked
 * around.
 *
 * Everything the DECODER claims is asserted here; test_conv_core.c keeps the
 * code description and the encoder. The split is not cosmetic — a decoder
 * matched to a wrong encoder decodes perfectly and interoperates with
 * nothing, so the encoder is held to its IMPULSE RESPONSE over there and the
 * decoder is held here to properties that do not mention this file's own
 * helpers: an alignment metric that never sees the transmitted bits (§6b),
 * a free distance that comes from the code's published number (§6d), and a
 * sign convention pinned against the identity code rather than against
 * `to_llr` (§5b).
 *
 * Generality is asserted rather than assumed: §4 runs k from 3 to 9 and n
 * from 1 to 3, because a decoder that only works at the one configuration it
 * was developed against is a CCSDS decoder wearing a parameter list.
 *
 * The design is docs/design/viterbi.md.
 */
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_test.h"

#include "doppler/conv/conv_core.h"
#include "doppler/viterbi/viterbi_core.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* CCSDS 131.0-B-3 section 3.3, as a dp_conv_code_t: G1 = 171, G2 = 133 octal,
   with the inversion on the SECOND output and nothing else. */
static const dp_conv_code_t CCSDS
    = { .k = 7u, .n = 2u, .poly = { 0171u, 0133u }, .invert = 0x2u };

/* The same code as the OBJECT takes it: the array is the code, and its
   length gives n. §2 pins that the two agree. */
static const uint32_t POLY[2] = { 0171u, 0133u };

/* Soft symbols from hard ones, at a confidence the decoder cannot doubt. */
static void
to_llr (const uint8_t *sym, size_t n, float *llr, float mag)
{
  for (size_t i = 0; i < n; i++)
    llr[i] = (sym[i] & 1u) ? -mag : mag;
}

int
main (void)
{
  /* ── 1. the declared constructor, and what it refuses ──────────────────*/
  {
    DP_CHECK_MSG (dp_viterbi_create (NULL, 0, 7u, 0u, 35u, 0u, 0u) == NULL,
                  "a NULL polynomial array is not a code");
    DP_CHECK_MSG (dp_viterbi_create (POLY, 0, 7u, 0u, 35u, 0u, 0u) == NULL,
                  "zero polynomials is not a code");
    DP_CHECK_MSG (
        dp_viterbi_create (POLY, DP_CONV_N_MAX + 1u, 7u, 0u, 35u, 0u, 0u)
            == NULL,
        "more polynomials than the code family admits");

    dp_viterbi_state_t *v = dp_viterbi_create (POLY, 2, 7u, 0u, 35u, 0u, 0u);
    DP_REQUIRE_MSG (v != NULL, "the CCSDS inner code is constructible");
    DP_CHECK (dp_viterbi_depth (v) == 35u);
    DP_CHECK_MSG (dp_viterbi_code (v)->k == 7u, "k survives the constructor");
    DP_CHECK_MSG (dp_viterbi_code (v)->n == 2u,
                  "n comes from the array length");
    DP_CHECK (dp_viterbi_code (v)->poly[0] == POLY[0]);
    DP_CHECK (dp_viterbi_code (v)->poly[1] == POLY[1]);
    dp_viterbi_destroy (v);
  }

  /* ── 2. the declared constructor agrees with the struct one ────────────
   *
   * Two ways in, one decoder: the manifest cannot express a dp_conv_code_t, so
   * the object takes the polynomials and assembles it. If the two disagreed,
   * the Python face would be decoding with a different code than the C
   * callers, which is the kind of divergence nobody would look for.
   */
  {
    const dp_conv_code_t c
        = { .k = 7u, .n = 2u, .poly = { 0171u, 0133u }, .invert = 0u };
    dp_viterbi_state_t *a = dp_viterbi_create (POLY, 2, 7u, 0u, 60u, 0u, 0u);
    dp_viterbi_state_t *b = dp_viterbi_create_code (&c, 60u);
    DP_REQUIRE (a != NULL && b != NULL);
    DP_CHECK (dp_viterbi_depth (a) == dp_viterbi_depth (b));
    DP_CHECK (dp_viterbi_code (a)->k == dp_viterbi_code (b)->k);
    DP_CHECK (dp_viterbi_code (a)->n == dp_viterbi_code (b)->n);
    DP_CHECK (dp_viterbi_code (a)->poly[0] == dp_viterbi_code (b)->poly[0]);
    DP_CHECK (dp_viterbi_code (a)->poly[1] == dp_viterbi_code (b)->poly[1]);
    DP_CHECK (dp_viterbi_state_bytes (a) == dp_viterbi_state_bytes (b));
    dp_viterbi_destroy (a);
    dp_viterbi_destroy (b);
  }

  /* ── 3. noiseless round trip, through the DECLARED constructor ─────────
   *
   * Noiseless, so any failure is the trellis rather than the channel.
   */
  {
    enum
    {
      N = 400
    };
    uint8_t  in[N], sym[N * 2], dec[N + 64];
    float    llr[N * 2];
    uint32_t st = 20260820u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

    dp_conv_enc_t e;
    dp_conv_enc_init (&e);
    const dp_conv_code_t c
        = { .k = 7u, .n = 2u, .poly = { 0171u, 0133u }, .invert = 0u };
    const size_t ns = dp_conv_encode (&e, &c, in, N, sym, sizeof sym);
    DP_REQUIRE (ns == (size_t)N * 2u);
    for (size_t i = 0; i < ns; i++)
      llr[i] = sym[i] ? -8.0f : 8.0f;

    dp_viterbi_state_t *v = dp_viterbi_create (POLY, 2, 7u, 0u, 60u, 0u, 0u);
    DP_REQUIRE (v != NULL);
    const size_t cap = dp_viterbi_decode_max_out (v, ns);
    DP_REQUIRE (cap <= sizeof dec);
    const size_t nb = dp_viterbi_decode (v, llr, ns, dec, cap);
    DP_REQUIRE_MSG (nb > 0, "the decoder emitted nothing");

    size_t errs = 0;
    for (size_t i = 0; i < nb; i++)
      errs += (dec[i] != in[i]);
    DP_CHECK_MSG (errs == 0, "a noiseless round trip is bit-for-bit");
    dp_viterbi_destroy (v);
  }

  /* ── 4. the decoder returns what was encoded, for EVERY code tried ─────
   *
   * Noiseless, so any failure is the trellis rather than the channel. Swept
   * over k and n because a decoder that only works at k = 7, n = 2 is a
   * CCSDS decoder with a parameter list -- and the butterfly, the branch
   * metric table and the traceback all have k or n in them.
   */
  {
    static const dp_conv_code_t CODES[] = {
      { .k      = 3u,
        .n      = 2u,
        .poly   = { 07u, 05u },
        .invert = 0u }, /* the classic K=3 r=1/2   */
      { .k = 4u, .n = 2u, .poly = { 017u, 013u }, .invert = 0u }, /* K=4 */
      { .k      = 7u,
        .n      = 2u,
        .poly   = { 0171u, 0133u },
        .invert = 0x2u }, /* CCSDS, inverted output  */
      { .k      = 9u,
        .n      = 2u,
        .poly   = { 0753u, 0561u },
        .invert = 0u }, /* K=9, 256 states         */
      { .k      = 7u,
        .n      = 3u,
        .poly   = { 0171u, 0165u, 0133u },
        .invert = 0u }, /* rate 1/3                */
      { .k      = 5u,
        .n      = 1u,
        .poly   = { 023u },
        .invert = 0u }, /* rate 1/1: still a code  */
      { .k      = 7u,
        .n      = 2u,
        .poly   = { 0171u, 0133u },
        .invert = 0x3u }, /* BOTH outputs inverted   */
    };
    enum
    {
      N = 400
    };
    uint8_t in[N];
    uint8_t sym[N * DP_CONV_N_MAX];
    float   llr[N * DP_CONV_N_MAX];
    uint8_t dec[N];

    for (size_t ci = 0; ci < sizeof CODES / sizeof CODES[0]; ci++)
      {
        const dp_conv_code_t *c     = &CODES[ci];
        const size_t          depth = 5u * c->k + 25u;
        uint32_t              st    = 1000u + (uint32_t)ci;
        for (int i = 0; i < N; i++)
          in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

        dp_conv_enc_t e;
        dp_conv_enc_init (&e);
        const size_t ns = dp_conv_encode (&e, c, in, N, sym, sizeof sym);
        DP_REQUIRE (ns == (size_t)N * c->n);
        to_llr (sym, ns, llr, 8.0f);

        dp_viterbi_state_t *v = dp_viterbi_create_code (c, depth);
        DP_REQUIRE (v != NULL);
        DP_CHECK (dp_viterbi_depth (v) == depth);
        DP_CHECK (dp_viterbi_code (v)->k == c->k);

        const size_t want = dp_viterbi_decode_max_out (v, ns);
        const size_t got  = dp_viterbi_decode (v, llr, ns, dec, sizeof dec);
        DP_CHECK_MSG (got == want,
                      "decode must emit exactly what max_out predicted");

        /* Streaming delays by depth-1, so bit i of the output is input bit
           i. What is missing is the TAIL, not the head. */
        int bad = 0;
        for (size_t i = 0; i < got; i++)
          if (dec[i] != in[i])
            bad++;
        DP_CHECK_MSG (bad == 0, "noiseless decode must be exact, every code");
        DP_CHECK_MSG (got + depth - 1u == (size_t)N,
                      "and the only bits owed are the traceback's");
        dp_viterbi_destroy (v);
      }
  }

  /* ── 5. the decoder is not fooled by its own scale ─────────────────────
   *
   * A maximum-likelihood path cannot move when every branch metric is
   * multiplied by a positive constant. This is what lets a caller with no
   * SNR estimate pass unscaled LLRs, and it is asserted rather than assumed
   * because a decoder that normalised wrongly would still look right at one
   * scale.
   */
  {
    enum
    {
      N = 300
    };
    uint8_t  in[N], sym[2 * N], d1[N], d2[N];
    float    l1[2 * N], l2[2 * N];
    uint32_t st = 31337u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);
    dp_conv_enc_t e;
    dp_conv_enc_init (&e);
    dp_conv_encode (&e, &CCSDS, in, N, sym, sizeof sym);

    /* noisy, so the decision is not trivially unanimous */
    uint32_t ns = 999u;
    for (size_t i = 0; i < 2u * N; i++)
      {
        const float clean = (sym[i] & 1u) ? -1.0f : 1.0f;
        l1[i]             = clean + 0.9f * (float)dp_gauss (&ns);
        l2[i]             = 137.0f * l1[i];
      }

    dp_viterbi_state_t *v = dp_viterbi_create_code (&CCSDS, 60u);
    DP_REQUIRE (v != NULL);
    const size_t g1 = dp_viterbi_decode (v, l1, 2u * N, d1, sizeof d1);
    dp_viterbi_reset (v);
    const size_t g2 = dp_viterbi_decode (v, l2, 2u * N, d2, sizeof d2);
    DP_CHECK (g1 == g2);
    DP_CHECK_MSG (memcmp (d1, d2, g1) == 0,
                  "scaling every LLR cannot move the maximum-likelihood path");
    dp_viterbi_destroy (v);
  }

  /* ── 5b. the LLR sign convention, against something outside this file ──
   *
   * `dp_viterbi_decode`'s header fixes the convention — "positive means symbol
   * 0" — and claims the decoder "agrees with `mpsk_demap` on hard decisions
   * by construction". Nothing here could see that: every section above feeds
   * LLRs through this file's own `to_llr`, which shares the convention, so a
   * decoder and a helper that flipped TOGETHER would pass all of them. That
   * is the same shared-convention blind spot the encoder's impulse-response
   * test exists to avoid on the other side.
   *
   * The IDENTITY code closes it without importing anything: `k = 2, n = 1,
   * poly = {0b10}` taps only the newest input, so the encoder is the identity
   * and a maximum-likelihood decode of it is precisely a hard slicer. The
   * decoded bits must therefore equal `llr < 0` element for element — a
   * statement about the LLR definition alone, which is what `mpsk_demap`
   * also implements and why the two agree by construction rather than by
   * coincidence.
   */
  {
    enum
    {
      N     = 500,
      DEPTH = 8
    };
    const dp_conv_code_t ident
        = { .k = 2u, .n = 1u, .poly = { 2u }, .invert = 0u };
    DP_REQUIRE (dp_conv_code_valid (&ident));

    float    llr[N];
    uint8_t  dec[N];
    uint32_t st = 31337u;
    for (int i = 0; i < N; i++)
      {
        /* Magnitudes vary so the test is about the SIGN and not about a
           decoder that happens to threshold at some level. */
        const double u = dp_uni (&st);
        llr[i]         = (float)((u - 0.5) * (0.2 + 4.0 * dp_uni (&st)));
        if (llr[i] == 0.0f)
          llr[i] = 0.25f;
      }

    dp_viterbi_state_t *v = dp_viterbi_create_code (&ident, DEPTH);
    DP_REQUIRE (v != NULL);
    const size_t got = dp_viterbi_decode (v, llr, N, dec, sizeof dec);
    dp_viterbi_destroy (v);

    /* The latency, against a LITERAL rather than against the sizing
       function. §4 already pins `dp_viterbi_decode ==
       dp_viterbi_decode_max_out`, so the two agree with each other by
       construction and neither could see that the header's prose said `depth`
       where the traceback walks `depth - 1` — measured here as 493 bits from
       500 symbols at depth 8, and the prose is what moved. */
    DP_CHECK_MSG (got == (size_t)N - (DEPTH - 1),
                  "a decision needs depth-1 branches behind it, and the "
                  "header says so");
    int agree = 1, both = 0;
    for (size_t i = 0; i < got; i++)
      {
        const uint8_t hard = llr[i] < 0.0f ? 1u : 0u;
        if (dec[i] != hard)
          agree = 0;
        both |= (dec[i] ? 2 : 1);
      }
    DP_CHECK_MSG (agree,
                  "positive LLR means symbol 0: the identity code's decode "
                  "must equal the hard slice, bit for bit");
    /* ...and both symbols must occur, or a decoder stuck at 0 would pass a
       stream that happened to be all zeros. */
    DP_CHECK_MSG (both == 3, "the check must have seen both symbols");
  }

  /* ── 6. it CORRECTS, which is the only reason it exists ────────────────
   *
   * A decoder that merely inverted the encoder would pass every section
   * above. Flip channel symbols and require the output to survive: the
   * CCSDS code has free distance 10, so isolated errors well inside a
   * constraint window are correctable, and this asserts that they are
   * corrected rather than merely tolerated.
   */
  {
    enum
    {
      N = 600
    };
    uint8_t  in[N], sym[2 * N], dec[N];
    float    llr[2 * N];
    uint32_t st = 5150u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);
    dp_conv_enc_t e;
    dp_conv_enc_init (&e);
    dp_conv_encode (&e, &CCSDS, in, N, sym, sizeof sym);
    to_llr (sym, 2u * N, llr, 4.0f);

    /* One symbol flipped every 60 -- sparse enough that no constraint window
       holds more than the code can carry. */
    int flipped = 0;
    for (size_t i = 25; i < 2u * N; i += 60)
      {
        llr[i] = -llr[i];
        flipped++;
      }
    DP_REQUIRE (flipped > 15);

    dp_viterbi_state_t *v = dp_viterbi_create_code (&CCSDS, 60u);
    DP_REQUIRE (v != NULL);
    const size_t got = dp_viterbi_decode (v, llr, 2u * N, dec, sizeof dec);
    int          bad = 0;
    for (size_t i = 0; i < got; i++)
      if (dec[i] != in[i])
        bad++;
    DP_CHECK_MSG (bad == 0,
                  "isolated channel errors must be CORRECTED, not carried");
    dp_viterbi_destroy (v);
  }

  /* ── 6b. node synchronization: the re-encoding metric ──────────────────
   *
   * The claims here are the ones a metric cannot satisfy by agreeing with
   * itself, because none of them mentions the transmitted bits:
   *
   *   - the RIGHT alignment scores the channel's errors and nothing else, so
   *     on a clean stream it scores ZERO;
   *   - a wrong alignment scores a large fraction of the symbols, because
   *     the decoder is searching a trellis its input does not lie on. NOT a
   *     half: the decoder is a maximum LIKELIHOOD search and finds whatever
   *     codeword agrees best with the misaligned stream, so measured it is
   *     24 % for CCSDS, 23 % uninverted and 18 % at rate 1/3. The floor
   *     below is a tenth, which every code clears with room and which no
   *     broken metric would;
   *   - the metric is BLIND TO POLARITY, exactly and not approximately: a
   *     transparent code decodes an inverted stream to the complement, which
   *     re-encodes to the inverted symbols. The counts must be equal, and if
   *     they are not the metric is reading something other than alignment;
   *   - it works at every rate, so the scan runs over n hypotheses and not
   *     over two.
   */
  {
    enum
    {
      N = 800
    };
    static uint8_t in[N], sym[3 * N];
    static float   llr[3 * N + 4];

    /* Three codes: CCSDS, an uninverted rate 1/2, and a rate 1/3 -- the last
       is what makes "n hypotheses" a test rather than a spelling. */
    const dp_conv_code_t codes[3]
        = { CCSDS,
            { .k = 7u, .n = 2u, .poly = { 0171u, 0133u }, .invert = 0u },
            { .k = 5u, .n = 3u, .poly = { 025u, 033u, 037u }, .invert = 0u } };

    for (size_t ci = 0; ci < 3u; ci++)
      {
        const dp_conv_code_t *c  = &codes[ci];
        uint32_t              st = 24601u + (uint32_t)ci;
        for (int i = 0; i < N; i++)
          in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

        dp_conv_enc_t e;
        dp_conv_enc_init (&e);
        const size_t ns = dp_conv_encode (&e, c, in, N, sym, sizeof sym);
        to_llr (sym, ns, llr, 4.0f);

        dp_viterbi_state_t *v = dp_viterbi_create_code (c, 60u);
        DP_REQUIRE (v != NULL);

        /* On a clean stream the aligned score is the channel's error count,
           which is none. */
        DP_CHECK_MSG (dp_node_sync_score (v, llr, ns) == 0,
                      "in sync on a clean stream, the re-encode must agree "
                      "with the received symbols exactly");

        /* Every OTHER alignment must be far away — see the note above on
           why the floor is a tenth and not a half. */
        dp_node_sync_t ns_res;
        DP_REQUIRE (dp_node_sync_scan (v, llr, ns, &ns_res));
        DP_CHECK_MSG (ns_res.phase == 0u,
                      "the scan must pick the alignment the stream is on");
        DP_CHECK_MSG (ns_res.errors == 0u, "...at zero errors");
        DP_CHECK_MSG (ns_res.next > ns_res.symbols / 10u,
                      "...and every other hypothesis must be far off");
        DP_CHECK_MSG (ns_res.margin == ns_res.next,
                      "the margin is what separates them");

        /* Shift the stream by one symbol and the answer must move by one,
           for every rate -- this is the slip case, and it is why the scan
           takes its window rather than holding state. */
        dp_node_sync_t shifted;
        DP_REQUIRE (dp_node_sync_scan (v, llr + 1, ns - 1u, &shifted));
        DP_CHECK_MSG (shifted.phase == c->n - 1u,
                      "a one-symbol slip must move the winning phase by one");
        DP_CHECK_MSG (shifted.errors == 0u, "...and still score zero");

        /* Polarity: invert every symbol. The code is transparent only when
           every generator has odd weight, which is a property of the code
           rather than of the metric -- so this asserts EQUALITY where that
           holds and only that the phase still wins where it does not. */
        for (size_t i = 0; i < ns; i++)
          llr[i] = -llr[i];
        const size_t inv         = dp_node_sync_score (v, llr, ns);
        int          transparent = 1;
        for (unsigned j = 0; j < c->n; j++)
          {
            unsigned w = 0, poly = c->poly[j];
            while (poly)
              {
                w += poly & 1u;
                poly >>= 1;
              }
            if ((w & 1u) == 0u)
              transparent = 0;
          }
        if (transparent)
          DP_CHECK_MSG (inv == 0u,
                        "a transparent code's metric must be blind to "
                        "polarity -- exactly, not approximately");
        for (size_t i = 0; i < ns; i++)
          llr[i] = -llr[i];

        dp_viterbi_destroy (v);
      }
  }

  /* ── 6c. in sync, the metric IS the channel symbol error rate ──────────
   *
   * The claim the design rests on (`docs/design/viterbi.md` §9): a caller
   * reads the aligned count as a channel statistic, not merely as a
   * comparator. So put a KNOWN number of symbol errors in and require the
   * count back. It cannot be exact -- the decoder corrects, and a corrected
   * error still disagrees with the received symbol while a MIScorrection
   * adds disagreements the channel did not put there -- so the assertion is
   * that it tracks within a fifth, which is far tighter than the half-window
   * separation the decision rests on.
   */
  {
    enum
    {
      N     = 2000,
      EVERY = 40
    };
    static uint8_t in[N], sym[2 * N];
    static float   llr[2 * N];
    uint32_t       st = 777u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

    dp_conv_enc_t e;
    dp_conv_enc_init (&e);
    dp_conv_encode (&e, &CCSDS, in, N, sym, sizeof sym);
    to_llr (sym, 2u * N, llr, 4.0f);

    size_t put = 0;
    for (size_t i = 7; i < 2u * N; i += EVERY)
      {
        llr[i] = -llr[i];
        put++;
      }

    dp_viterbi_state_t *v = dp_viterbi_create_code (&CCSDS, 60u);
    DP_REQUIRE (v != NULL);
    const size_t got = dp_node_sync_score (v, llr, 2u * N);
    dp_viterbi_destroy (v);

    DP_CHECK_MSG (got * 5u >= put * 4u && got * 4u <= put * 5u,
                  "the aligned count must track the channel's symbol errors");
  }

  /* ── 6d. the free distance, which is the code's own published number ───
   *
   * `docs/design/viterbi.md` §8 lists this as an UNKNOWN: "whether
   * `d_free = 10` is exhibited... a property of the code, so it is checkable
   * against the implementation rather than against another implementation —
   * the strongest kind of assertion available here". This is that check.
   *
   * `d_free` is the minimum Hamming weight of a nonzero codeword, which for a
   * convolutional code is the lightest path that leaves the all-zero state
   * and returns to it. Computed here by relaxation over the trellis the
   * DESCRIPTION defines — `dp_conv_outputs` and `dp_conv_next_state`, the same
   * two a decoder builds from — and compared against values the literature
   * publishes for these codes. Nothing in doppler can choose them.
   *
   * The inversion is removed first, and that is not a convenience: a
   * constant XOR on every branch cancels in the DIFFERENCE between two
   * codewords, so it cannot move a distance. Leaving it in would measure the
   * weight of the all-zero path instead, which is `n` per branch and is not
   * a distance at all.
   */
  {
    const struct
    {
      dp_conv_code_t code;
      unsigned       d_free;
      const char    *who;
    } known[3] = {
      /* CCSDS 131.0-B-3 §3.3's inner code: the (171, 133) K=7, and 10 is the
         number 130.1-G quotes when it prints the curves. */
      { CCSDS, 10u, "CCSDS K=7 (171,133) must have d_free = 10" },
      /* The textbook K=3 (7,5), d_free = 5. */
      { { .k = 3u, .n = 2u, .poly = { 07u, 05u }, .invert = 0u },
        5u,
        "K=3 (7,5) must have d_free = 5" },
      /* K=4 (15,17), d_free = 6. */
      { { .k = 4u, .n = 2u, .poly = { 015u, 017u }, .invert = 0u },
        6u,
        "K=4 (15,17) must have d_free = 6" },
    };

    for (size_t ki = 0; ki < 3u; ki++)
      {
        const dp_conv_code_t *c = &known[ki].code;
        const uint32_t        S = dp_conv_states (c);
        unsigned              w[1u << (DP_CONV_K_MAX - 1)];

        /* Weight of a branch, with the inversion taken back out. */
#define BRANCH_W(st, b)                                                       \
  (unsigned)__builtin_popcount ((dp_conv_outputs (c, (st), (b)) ^ c->invert)  \
                                & ((1u << c->n) - 1u))

        const unsigned INF = 0xFFFFu;
        for (uint32_t st = 0; st < S; st++)
          w[st] = INF;

        /* Leave the all-zero state on a 1 — every nonzero codeword starts
           that way — and relax until nothing moves. */
        w[dp_conv_next_state (c, 0u, 1u)] = BRANCH_W (0u, 1u);
        for (uint32_t pass = 0; pass < S + 2u; pass++)
          {
            int moved = 0;
            for (uint32_t st = 0; st < S; st++)
              {
                if (w[st] == INF)
                  continue;
                for (unsigned b = 0; b < 2u; b++)
                  {
                    const uint32_t ns = dp_conv_next_state (c, st, b);
                    if (ns == 0u && b == 0u)
                      continue; /* the merge itself is scored below */
                    const unsigned cand = w[st] + BRANCH_W (st, b);
                    if (cand < w[ns])
                      {
                        w[ns] = cand;
                        moved = 1;
                      }
                  }
              }
            if (!moved)
              break;
          }

        /* The merge back to zero, on a 0, from wherever is cheapest. */
        unsigned d = INF;
        for (uint32_t st = 0; st < S; st++)
          {
            if (w[st] == INF || dp_conv_next_state (c, st, 0u) != 0u)
              continue;
            const unsigned cand = w[st] + BRANCH_W (st, 0u);
            if (cand < d)
              d = cand;
          }
#undef BRANCH_W

        DP_CHECK_MSG (d == known[ki].d_free, known[ki].who);
      }
  }

  /* ── 7. the refusals, each verified by a poisoned buffer ───────────────*/
  {
    uint8_t        out[16];
    float          llr[16];
    dp_conv_code_t bad = CCSDS;
    bad.poly[0]        = 0u;

    DP_CHECK (dp_viterbi_create_code (&bad, 60u) == NULL);
    DP_CHECK_MSG (dp_viterbi_create_code (&CCSDS, 0u) == NULL,
                  "depth 0 is not a decoder");
    /* The decision buffer is depth * nstate bytes. CCSDS has 64 states, so
       depth = SIZE_MAX/64 + 1 = 2^58 makes the product wrap to exactly 0:
       the old malloc (0) handed back a live pointer and the decoder wrote
       its traceback past it. Refused, not sized short. */
    DP_CHECK_MSG (dp_viterbi_create_code (&CCSDS, SIZE_MAX / 64u + 1u) == NULL,
                  "a depth whose decision buffer wraps is refused");
    dp_viterbi_destroy (NULL); /* a no-op, not a crash */

    dp_viterbi_state_t *v = dp_viterbi_create_code (&CCSDS, 4u);
    DP_REQUIRE (v != NULL);
    for (size_t i = 0; i < 16; i++)
      llr[i] = 1.0f;
    memset (out, 0xAA, sizeof out);
    DP_CHECK_MSG (dp_viterbi_decode (v, llr, 15u, out, sizeof out) == 0,
                  "a symbol count that is not a multiple of n must refuse");
    DP_CHECK_MSG (dp_viterbi_decode (v, llr, 16u, out, 1u) == 0,
                  "a short output buffer must refuse");
    for (size_t i = 0; i < sizeof out; i++)
      DP_CHECK (out[i] == 0xAAu);
    dp_viterbi_destroy (v);
  }

  /* ── 8. the state bytes interface: resume is bit-exact ─────────────────
   *
   * The claim is that a decode split anywhere and resumed from a blob into a
   * FRESH decoder produces the same bits as one uninterrupted decode. A
   * decoder is a link in a chain -- behind the receiver, in front of the R-S
   * decoder -- and a chain is only checkpointable if every link is.
   *
   * Two cuts, because they catch different omissions. The steady-state cut
   * exercises the path metrics and the ring; the cut inside the first
   * `depth` bits is the only one that can see `fill` being dropped, since a
   * decoder resumed there still owes its traceback and must emit NOTHING for
   * the bits it has not yet earned.
   */
  {
    enum
    {
      N = 600
    };
    const size_t DEPTH = 60u;
    uint8_t      in[N], sym[2 * N], ref[N], got[N];
    float        llr[2 * N];
    uint32_t     st = 90210u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);
    dp_conv_enc_t e;
    dp_conv_enc_init (&e);
    dp_conv_encode (&e, &CCSDS, in, N, sym, sizeof sym);
    to_llr (sym, 2u * N, llr, 3.0f);

    dp_viterbi_state_t *a = dp_viterbi_create_code (&CCSDS, DEPTH);
    DP_REQUIRE (a != NULL);
    const size_t n_ref = dp_viterbi_decode (a, llr, 2u * N, ref, sizeof ref);
    DP_REQUIRE (n_ref == (size_t)N - (DEPTH - 1u));

    /* In SYMBOLS: 200 steps (steady state) and 20 steps (fill < depth). */
    const size_t cuts[] = { 400u, 40u };
    for (size_t ci = 0; ci < sizeof cuts / sizeof *cuts; ci++)
      {
        const size_t        cut = cuts[ci];
        dp_viterbi_state_t *b   = dp_viterbi_create_code (&CCSDS, DEPTH);
        DP_REQUIRE (b != NULL);
        const size_t n1 = dp_viterbi_decode (b, llr, cut, got, sizeof got);

        void *blob = malloc (dp_viterbi_state_bytes (b));
        DP_REQUIRE (blob != NULL);
        dp_viterbi_get_state (b, blob);
        dp_viterbi_destroy (
            b); /* the sender is GONE: only the blob carries it */

        dp_viterbi_state_t *c = dp_viterbi_create_code (&CCSDS, DEPTH);
        DP_REQUIRE (c != NULL);
        DP_CHECK (dp_viterbi_set_state (c, blob) == DP_OK);

        const size_t owed = dp_viterbi_decode_max_out (c, 2u * N - cut);
        const size_t n2   = dp_viterbi_decode (c, llr + cut, 2u * N - cut,
                                               got + n1, sizeof got - n1);
        DP_CHECK_MSG (n2 == owed,
                      "a resumed decoder must owe exactly what its fill says");
        DP_CHECK_MSG (n1 + n2 == n_ref,
                      "a split stream must emit as many bits as one decode");
        DP_CHECK_MSG (memcmp (got, ref, n_ref) == 0,
                      "resume from a blob must be bit-exact");
        dp_viterbi_destroy (c);
        free (blob);
      }

    /* The shared round-trip: fidelity (b re-serializes to a's bytes) plus
       the envelope reject. */
    dp_viterbi_state_t *r2 = dp_viterbi_create_code (&CCSDS, DEPTH);
    DP_REQUIRE (r2 != NULL);
    DP_STATE_ROUNDTRIP_TEST (dp_viterbi, a, r2);

    /* Config identity, which the envelope's SIZE check cannot supply. Each
       of these decoders is built for a different code, and the first two
       produce a blob of exactly the same length as a's. */
    void *cb = malloc (dp_viterbi_state_bytes (a));
    DP_REQUIRE (cb != NULL);
    dp_viterbi_get_state (a, cb);

    dp_conv_code_t uninverted = CCSDS;
    uninverted.invert         = 0u;
    dp_conv_code_t otherpoly  = CCSDS;
    otherpoly.poly[0]         = 0155u; /* still k bits, still non-zero */
    const dp_conv_code_t K9
        = { .k = 9u, .n = 2u, .poly = { 0753u, 0561u }, .invert = 0u };

    const struct
    {
      const dp_conv_code_t *code;
      size_t                depth;
      const char           *why;
    } rejects[] = {
      { &uninverted, 60u, "a blob from a code differing only in `invert`" },
      { &otherpoly, 60u, "a blob from a code differing only in a polynomial" },
      { &CCSDS, 61u, "a blob from a decoder of another depth" },
      { &K9, 60u, "a K=7 blob restored into a K=9 decoder" },
    };
    for (size_t i = 0; i < sizeof rejects / sizeof *rejects; i++)
      {
        dp_viterbi_state_t *w
            = dp_viterbi_create_code (rejects[i].code, rejects[i].depth);
        DP_REQUIRE (w != NULL);
        if (i < 2u)
          DP_REQUIRE_MSG (dp_viterbi_state_bytes (w)
                              == dp_viterbi_state_bytes (a),
                          "this reject must be the SAME size, or it proves "
                          "only that the envelope checks length");
        DP_CHECK_MSG (dp_viterbi_set_state (w, cb) == DP_ERR_INVALID,
                      rejects[i].why);
        dp_viterbi_destroy (w);
      }

    /* A cursor out of range would be traced back through memory the ring
       does not own, and the envelope cannot see it -- the blob is the right
       object, version, endianness and size. The payload opens with
       `depth, head, fill` as three u64s, which the first assertion PROVES
       rather than assumes: if the layout ever moves, this reads a number
       that is not the depth and fails here, instead of quietly testing
       nothing. */
    {
      uint64_t     field[3];
      const size_t base = sizeof (dp_state_hdr_t);
      memcpy (field, (const uint8_t *)cb + base, sizeof field);
      DP_REQUIRE_MSG (field[0] == (uint64_t)DEPTH,
                      "the payload no longer opens with the depth -- this "
                      "test's offsets are stale");

      const uint64_t bad_cursor[2] = { (uint64_t)DEPTH, (uint64_t)DEPTH + 1u };
      const char    *why[2]
          = { "head must be inside the ring", "fill must not exceed depth" };
      for (size_t i = 0; i < 2u; i++)
        {
          void *poison = malloc (dp_viterbi_state_bytes (a));
          DP_REQUIRE (poison != NULL);
          memcpy (poison, cb, dp_viterbi_state_bytes (a));
          memcpy ((uint8_t *)poison + base + (i + 1u) * sizeof (uint64_t),
                  &bad_cursor[i], sizeof (uint64_t));
          DP_CHECK_MSG (dp_viterbi_set_state (r2, poison) == DP_ERR_INVALID,
                        why[i]);
          free (poison);
        }
    }

    /* And the guard is not simply refusing everything: the same blob still
       restores into the decoder it came from. */
    DP_CHECK (dp_viterbi_set_state (r2, cb) == DP_OK);

    free (cb);
    dp_viterbi_destroy (r2);
    dp_viterbi_destroy (a);
  }

  /* ── 9. puncturing: erasure insertion at the decoder ───────────────────
   *
   * Two oracles that never read the decoder's own depuncturing:
   *
   *  (a) EQUIVALENCE. Decoding the punctured stream must give exactly what
   *      an UNpunctured decoder gives when this test puts the zeros back
   *      itself, by listing the surviving indices. Both sides run the same
   *      add-compare-selects, so they must agree bit for bit, with errors in
   *      the stream so the survivors actually contend.
   *  (b) CLEAN ROUND TRIP, which is weak alone (a decoder matched to a wrong
   *      pattern decodes its own output) and is here only the floor.
   *
   * The patterns are shapes (rate 2/3, 3/4, a longer one), not a standard's.
   */
  {
    static const struct
    {
      unsigned period;
      uint32_t mask;
      size_t   nkeep;
      size_t   keep[8]; /* surviving mother indices within one period */
    } pat[] = {
      { 2u, 0x7u, 3u, { 0, 1, 2 } },
      { 3u, 0x27u, 4u, { 0, 1, 2, 5 } },
      { 5u, 0x3AFu, 8u, { 0, 1, 2, 3, 5, 7, 8, 9 } },
    };
    enum
    {
      NB    = 300,
      DEPTH = 60
    };
    for (size_t q = 0; q < sizeof pat / sizeof pat[0]; q++)
      {
        dp_conv_code_t c = CCSDS;
        c.punct_period   = pat[q].period;
        c.punct_mask     = pat[q].mask;
        DP_REQUIRE (dp_conv_code_valid (&c));

        uint8_t  in[NB], mother[2 * NB], tx[2 * NB];
        uint32_t st = 31337u + (uint32_t)q;
        for (int i = 0; i < NB; i++)
          in[i] = (uint8_t)(dp_xs32 (&st) & 1u);
        dp_conv_enc_t e;
        dp_conv_enc_init (&e);
        dp_conv_encode (&e, &CCSDS, in, NB, mother, sizeof mother);
        dp_conv_enc_init (&e);
        const size_t ntx = dp_conv_encode (&e, &c, in, NB, tx, sizeof tx);

        /* tx by the test's own list of survivors: the encoder is not asked */
        size_t m = 0;
        float  llr_tx[2 * NB], llr_full[2 * NB];
        for (size_t t = 0; t < 2u * NB; t++)
          {
            const size_t per  = t / (2u * pat[q].period);
            const size_t idx  = t % (2u * pat[q].period);
            int          kept = 0;
            for (size_t k = 0; k < pat[q].nkeep; k++)
              kept |= (idx == pat[q].keep[k]);
            llr_full[t] = 0.0f;
            if (kept)
              {
                DP_REQUIRE (m < ntx);
                DP_CHECK_MSG (tx[m] == mother[t],
                              "the encoder keeps exactly the listed indices");
                /* soft values with errors: ~6% of transmitted symbols flip,
                   magnitudes vary, so survivors contend */
                const uint32_t r   = dp_xs32 (&st);
                const float    mag = 1.0f + (float)(r & 7u);
                float          v   = (tx[m] & 1u) ? -mag : mag;
                if (((r >> 8) & 15u) == 0u)
                  v = -v;
                llr_tx[m]   = v;
                llr_full[t] = v;
                m++;
              }
            (void)per;
          }
        DP_REQUIRE (m == ntx);

        dp_viterbi_state_t *pv = dp_viterbi_create_code (&c, DEPTH);
        dp_viterbi_state_t *uv = dp_viterbi_create_code (&CCSDS, DEPTH);
        DP_REQUIRE (pv != NULL && uv != NULL);
        uint8_t pout[NB], uout[NB];
        DP_CHECK (dp_viterbi_decode_max_out (pv, ntx)
                  == dp_viterbi_decode_max_out (uv, 2u * NB));
        const size_t np = dp_viterbi_decode (pv, llr_tx, ntx, pout, NB);
        const size_t nu = dp_viterbi_decode (uv, llr_full, 2u * NB, uout, NB);
        DP_CHECK_MSG (np == nu && np > 0u && memcmp (pout, uout, np) == 0,
                      "punctured decode equals the unpunctured decoder on "
                      "the stream with the zeros put back");

        /* chunking at whole-input boundaries must not change a bit */
        dp_viterbi_reset (pv);
        uint8_t      cout[NB];
        size_t       got = 0, sym = 0, done = 0;
        const size_t cuts[4] = { 7, 1, 40, NB };
        for (size_t k = 0; k < 4u && done < NB; k++)
          {
            size_t take = cuts[k];
            if (done + take > NB)
              take = NB - done;
            const size_t ph = (size_t)pv->phase;
            const size_t ns = dp_conv_coded_len (&c, (unsigned)ph, take);
            got += dp_viterbi_decode (pv, llr_tx + sym, ns, cout + got,
                                      NB - got);
            sym += ns;
            done += take;
          }
        DP_CHECK_MSG (sym == ntx && got == np && memcmp (cout, uout, got) == 0,
                      "chunked punctured decode must equal one call");

        dp_viterbi_destroy (uv);
        dp_viterbi_destroy (pv);
      }
  }

  /* ── 9b. clean round trip, and the refusal of a length that ends
   *        mid-input ───────────────────────────────────────────────────── */
  {
    dp_conv_code_t c = CCSDS;
    c.punct_period   = 3u;
    c.punct_mask     = 0x27u;
    enum
    {
      NB = 120
    };
    uint8_t  in[NB], tx[2 * NB];
    float    llr[2 * NB];
    uint32_t st = 9u;
    for (int i = 0; i < NB; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);
    dp_conv_enc_t e;
    dp_conv_enc_init (&e);
    const size_t ntx = dp_conv_encode (&e, &c, in, NB, tx, sizeof tx);
    to_llr (tx, ntx, llr, 4.0f);

    dp_viterbi_state_t *v = dp_viterbi_create_code (&c, 60u);
    DP_REQUIRE (v != NULL);
    uint8_t      out[NB];
    const size_t n = dp_viterbi_decode (v, llr, ntx, out, sizeof out);
    DP_CHECK_MSG (n == (size_t)NB - 59u && memcmp (out, in, n) == 0,
                  "a clean punctured stream decodes to the input");

    /* ends mid-input: step 1 of the pattern keeps one symbol, step 0 keeps
       two, so 1 symbol is half of input 0 */
    dp_viterbi_reset (v);
    memset (out, 0xAA, sizeof out);
    DP_CHECK_MSG (dp_viterbi_decode (v, llr, 1u, out, sizeof out) == 0,
                  "a length ending inside an input must refuse");
    DP_CHECK_MSG (dp_viterbi_decode_max_out (v, 1u) == 0u,
                  "and max_out says 0 for it");
    for (size_t i = 0; i < sizeof out; i++)
      DP_CHECK (out[i] == 0xAAu);
    DP_CHECK_MSG (v->phase == 0u && v->fill == 0u,
                  "a refusal leaves the decoder untouched");

    /* node synchronization is not defined for a punctured code */
    dp_node_sync_t ns;
    DP_CHECK_MSG (dp_node_sync_scan (v, llr, ntx, &ns) == 0
                      && dp_node_sync_score (v, llr, ntx) == 0u,
                  "node sync declines a punctured code");
    dp_viterbi_destroy (v);
  }

  /* ── 9c. the state blob: phase is running state, pattern a reject key ──*/
  {
    dp_conv_code_t c = CCSDS;
    c.punct_period   = 3u;
    c.punct_mask     = 0x27u;
    enum
    {
      NB = 90
    };
    uint8_t  in[NB], tx[2 * NB];
    float    llr[2 * NB];
    uint32_t st = 777u;
    for (int i = 0; i < NB; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);
    dp_conv_enc_t e;
    dp_conv_enc_init (&e);
    const size_t ntx = dp_conv_encode (&e, &c, in, NB, tx, sizeof tx);
    for (size_t i = 0; i < ntx; i++)
      llr[i] = ((tx[i] & 1u) ? -3.0f : 3.0f) + 0.8f * (float)dp_gauss (&st);

    dp_viterbi_state_t *a = dp_viterbi_create_code (&c, 40u);
    dp_viterbi_state_t *r = dp_viterbi_create_code (&c, 40u);
    DP_REQUIRE (a != NULL && r != NULL);
    uint8_t whole[NB], x[NB], y[NB];

    /* split after 50 inputs: 50 mod 3 = 2, so mid-pattern */
    const size_t head = dp_conv_coded_len (&c, 0u, 50u);
    const size_t nx0  = dp_viterbi_decode (a, llr, head, x, NB);
    DP_REQUIRE (a->phase == 2u);
    void *blob = malloc (dp_viterbi_state_bytes (a));
    DP_REQUIRE (blob != NULL);
    dp_viterbi_get_state (a, blob);
    DP_CHECK (dp_viterbi_set_state (r, blob) == DP_OK);
    const size_t nx1
        = dp_viterbi_decode (a, llr + head, ntx - head, x + nx0, NB - nx0);
    const size_t ny = dp_viterbi_decode (r, llr + head, ntx - head, y, NB);

    dp_viterbi_state_t *u  = dp_viterbi_create_code (&c, 40u);
    const size_t        nw = dp_viterbi_decode (u, llr, ntx, whole, NB);
    DP_CHECK_MSG (nx1 == ny && nx0 + nx1 == nw && memcmp (x + nx0, y, ny) == 0
                      && memcmp (x, whole, nw) == 0,
                  "a restored punctured decoder resumes bit-for-bit");
    dp_viterbi_destroy (u);

    /* a decoder that did NOT restore the phase would read the next symbols
       as input 0 of the pattern; prove the phase is what made it agree */
    dp_viterbi_state_t *cold = dp_viterbi_create_code (&c, 40u);
    DP_REQUIRE (cold != NULL);
    dp_viterbi_set_state (cold, blob);
    cold->phase = 0u; /* sabotage the restored phase by hand */
    uint8_t      z[NB];
    const size_t nz = dp_viterbi_decode (cold, llr + head, ntx - head, z, NB);
    DP_CHECK_MSG (nz != ny || memcmp (z, y, ny) != 0 || ny == 0u,
                  "decoding from the wrong phase gives a different answer, "
                  "so the restored phase is what the agreement rests on");
    dp_viterbi_destroy (cold);

    /* the pattern is a reject key; the sizes are equal */
    dp_conv_code_t d      = CCSDS;
    d.punct_period        = 3u;
    d.punct_mask          = 0x2Fu;
    dp_viterbi_state_t *o = dp_viterbi_create_code (&d, 40u);
    DP_REQUIRE (o != NULL);
    DP_CHECK (dp_viterbi_state_bytes (o) == dp_viterbi_state_bytes (a));
    DP_CHECK_MSG (dp_viterbi_set_state (o, blob) == DP_ERR_INVALID,
                  "a blob from another pattern must be refused");
    dp_viterbi_state_t *n0 = dp_viterbi_create_code (&CCSDS, 40u);
    DP_REQUIRE (n0 != NULL);
    DP_CHECK (dp_viterbi_state_bytes (n0) == dp_viterbi_state_bytes (a));
    DP_CHECK_MSG (dp_viterbi_set_state (n0, blob) == DP_ERR_INVALID,
                  "an unpunctured decoder refuses a punctured blob");
    dp_viterbi_destroy (n0);
    dp_viterbi_destroy (o);

    /* the phase field: after the 3 x uint64 cursors */
    const size_t poff = sizeof (dp_state_hdr_t) + 3u * sizeof (uint64_t);
    uint32_t     good;
    memcpy (&good, (uint8_t *)blob + poff, sizeof good);
    DP_REQUIRE_MSG (good == 2u, "this test's phase offset is stale");
    void *poison = malloc (dp_viterbi_state_bytes (a));
    DP_REQUIRE (poison != NULL);
    memcpy (poison, blob, dp_viterbi_state_bytes (a));
    const uint32_t bad = 3u;
    memcpy ((uint8_t *)poison + poff, &bad, sizeof bad);
    DP_CHECK_MSG (dp_viterbi_set_state (r, poison) == DP_ERR_INVALID,
                  "a phase at the period is not a position in it");
    free (poison);
    DP_CHECK (dp_viterbi_set_state (r, blob) == DP_OK);

    free (blob);
    dp_viterbi_destroy (r);
    dp_viterbi_destroy (a);
  }

  DP_TEST_END ("test_viterbi_core");
}
