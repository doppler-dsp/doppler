/* test_conv_enc_core.c — the encoder object, at its own component.
 *
 * `conv_enc` is an OBJECT over `conv`, not a second encoder, so this file
 * does not re-derive what `test_conv_core.c` already pins: the impulse
 * response, the inversion mask, the output order. Those are the CODE's
 * claims, they are checked there against the polynomials themselves, and
 * checking them again here would be two files agreeing about one kernel.
 *
 * What only this object can be wrong about is the BINDING of a code to a
 * register: that create() copies the code, that the register survives
 * between calls and nothing else does, that a reset returns to the state a
 * fresh encoder is in, and that a serialized register is refused by an
 * encoder built for a different code. Each of those is a way to produce a
 * stream that is self-consistent and matches no decoder.
 *
 * jm's scaffold opened by passing `NULL` for the required `poly` array,
 * which this component correctly REFUSES, so it failed on its own first
 * assertion. That refusal is pinned in section 1 rather than worked around.
 */
#include "doppler/conv/conv_core.h"
#include "doppler/conv_enc/conv_enc_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <stdlib.h>

#include <string.h>

/* CCSDS 131.0-B-3 section 3.3, as the object takes it. */
static const uint32_t POLY[2] = { 0171u, 0133u };

int
main (void)
{
  /* ── 1. the declared constructor, and what it refuses ──────────────────*/
  {
    DP_CHECK_MSG (dp_conv_enc_create (NULL, 0, 7u, 0u, 0u, 0u) == NULL,
                  "a NULL polynomial array is not a code");
    DP_CHECK_MSG (dp_conv_enc_create (POLY, 0, 7u, 0u, 0u, 0u) == NULL,
                  "zero polynomials is not a code");
    DP_CHECK_MSG (dp_conv_enc_create (POLY, DP_CONV_N_MAX + 1u, 7u, 0u, 0u, 0u)
                      == NULL,
                  "more polynomials than the code family admits");
    DP_CHECK_MSG (dp_conv_enc_create (POLY, 2, 1u, 0u, 0u, 0u) == NULL,
                  "k below the smallest register");
    DP_CHECK_MSG (dp_conv_enc_create (POLY, 2, DP_CONV_K_MAX + 1u, 0u, 0u, 0u)
                      == NULL,
                  "k past the largest the family admits");
    {
      const uint32_t zero[2] = { 0171u, 0u };
      DP_CHECK_MSG (dp_conv_enc_create (zero, 2, 7u, 0u, 0u, 0u) == NULL,
                    "a zero polynomial is an output carrying nothing");
      const uint32_t wide[2] = { 0171u, 0400u };
      DP_CHECK_MSG (dp_conv_enc_create (wide, 2, 7u, 0u, 0u, 0u) == NULL,
                    "a polynomial wider than the register");
    }

    dp_conv_enc_state_t *e = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    DP_REQUIRE_MSG (e != NULL, "the CCSDS inner code is constructible");
    DP_CHECK_MSG (dp_conv_enc_code (e)->k == 7u, "k survives the constructor");
    DP_CHECK_MSG (dp_conv_enc_code (e)->n == 2u,
                  "n comes from the array length");
    DP_CHECK (dp_conv_enc_code (e)->poly[0] == POLY[0]);
    DP_CHECK (dp_conv_enc_code (e)->poly[1] == POLY[1]);
    DP_CHECK_MSG (dp_conv_enc_code (e)->invert == 0x2u,
                  "the inversion mask is the caller's, not a default");
    dp_conv_enc_destroy (e);
    dp_conv_enc_destroy (NULL); /* a no-op, not a crash */
  }

  /* ── 2. the object encodes what the kernel encodes ─────────────────────
   *
   * Against `dp_conv_encode` driven by hand, not against a stored vector: the
   * claim is that this object is a BINDING of a code to a register, so the
   * thing to prove is that it adds nothing. A golden array here would pin
   * the kernel a second time and say nothing about the binding.
   */
  {
    enum
    {
      N = 300
    };
    uint8_t  in[N], want[N * 2], got[N * 2];
    uint32_t st = 20260820u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

    const dp_conv_code_t c
        = { .k = 7u, .n = 2u, .poly = { 0171u, 0133u }, .invert = 0x2u };
    dp_conv_enc_t raw;
    dp_conv_enc_init (&raw);
    DP_REQUIRE (dp_conv_encode (&raw, &c, in, N, want, sizeof want)
                == (size_t)N * 2u);

    dp_conv_enc_state_t *e = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    DP_REQUIRE (e != NULL);
    const size_t n = dp_conv_enc_encode (e, in, N, got, sizeof got);
    DP_CHECK_MSG (n == dp_conv_enc_encode_max_out (e, N),
                  "encode must write exactly what max_out predicted");
    DP_CHECK_MSG (n == (size_t)N * 2u, "and that is n_in * n, with no fill");
    DP_CHECK_MSG (memcmp (want, got, n) == 0,
                  "the object adds nothing to the kernel it calls");
    dp_conv_enc_destroy (e);
  }

  /* ── 3. the register carries, which is the whole reason for the object ─
   *
   * A stream split anywhere must equal one call. An encoder that restarted
   * its register per block would differ in exactly `k-1` bits at every
   * boundary — decodable by a receiver of one's own construction, and not
   * what any standard specifies.
   */
  {
    enum
    {
      N   = 400,
      CUT = 137
    };
    uint8_t  whole[N * 2], split[N * 2], in[N];
    uint32_t st = 31337u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

    dp_conv_enc_state_t *a = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    dp_conv_enc_state_t *b = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    DP_REQUIRE (a != NULL && b != NULL);

    dp_conv_enc_encode (a, in, N, whole, sizeof whole);
    dp_conv_enc_encode (b, in, CUT, split, 2u * CUT);
    dp_conv_enc_encode (b, in + CUT, N - CUT, split + 2u * CUT,
                        sizeof split - 2u * CUT);
    DP_CHECK_MSG (memcmp (whole, split, 2u * N) == 0,
                  "a chunked encode must equal one call");

    /* ...and the check is not vacuous: a RESET encoder at the same cut point
       must differ, or the register was never carrying anything. */
    dp_conv_enc_state_t *d = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    DP_REQUIRE (d != NULL);
    uint8_t restarted[N * 2];
    dp_conv_enc_encode (d, in, CUT, restarted, 2u * CUT);
    dp_conv_enc_reset (d);
    dp_conv_enc_encode (d, in + CUT, N - CUT, restarted + 2u * CUT,
                        sizeof restarted - 2u * CUT);
    DP_CHECK_MSG (memcmp (whole, restarted, 2u * N) != 0,
                  "restarting the register MUST change the stream, or this "
                  "test proves nothing");
    dp_conv_enc_destroy (a);
    dp_conv_enc_destroy (b);
    dp_conv_enc_destroy (d);
  }

  /* ── 4. reset returns to the state a fresh encoder is in ───────────────*/
  {
    enum
    {
      N = 64
    };
    uint8_t  in[N], first[N * 2], again[N * 2];
    uint32_t st = 5150u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

    dp_conv_enc_state_t *e = dp_conv_enc_create (POLY, 2, 7u, 0u, 0u, 0u);
    DP_REQUIRE (e != NULL);
    dp_conv_enc_encode (e, in, N, first, sizeof first);
    dp_conv_enc_encode (e, in, N, again,
                        sizeof again); /* dirty the register */
    DP_CHECK_MSG (memcmp (first, again, sizeof first) != 0,
                  "the second block must differ, or the register is dead");
    dp_conv_enc_reset (e);
    dp_conv_enc_encode (e, in, N, again, sizeof again);
    DP_CHECK_MSG (memcmp (first, again, sizeof first) == 0,
                  "after a reset the same input must give the same stream");
    dp_conv_enc_destroy (e);
  }

  /* ── 5. the refusals, verified by a poisoned buffer ────────────────────*/
  {
    uint8_t              in[8] = { 0 }, out[16];
    dp_conv_enc_state_t *e     = dp_conv_enc_create (POLY, 2, 7u, 0u, 0u, 0u);
    DP_REQUIRE (e != NULL);
    memset (out, 0xAA, sizeof out);
    DP_CHECK_MSG (dp_conv_enc_encode (e, in, 8, out, 15) == 0,
                  "one symbol short of the output must refuse");
    for (size_t i = 0; i < sizeof out; i++)
      DP_CHECK_MSG (out[i] == 0xAAu, "...leaving the buffer untouched");
    dp_conv_enc_destroy (e);
  }

  /* ── 6. the state bytes interface: resume, and refuse a foreign blob ───
   *
   * The register is the running state and the code is config, so a blob
   * carries the code to be CHECKED rather than restored. A blob from a
   * different code describes a register that means something else, and every
   * size check in the envelope passes — which is why the comparison is field
   * by field.
   */
  {
    enum
    {
      N   = 200,
      CUT = 71
    };
    uint8_t  in[N], whole[N * 2], resumed[N * 2];
    uint32_t st = 90210u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

    dp_conv_enc_state_t *a = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    DP_REQUIRE (a != NULL);
    dp_conv_enc_encode (a, in, N, whole, sizeof whole);

    dp_conv_enc_state_t *b = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    DP_REQUIRE (b != NULL);
    dp_conv_enc_encode (b, in, CUT, resumed, 2u * CUT);

    void *blob = malloc (dp_conv_enc_state_bytes (b));
    DP_REQUIRE (blob != NULL);
    dp_conv_enc_get_state (b, blob);

    dp_conv_enc_state_t *r = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    DP_REQUIRE (r != NULL);
    DP_CHECK (dp_conv_enc_set_state (r, blob) == DP_OK);
    dp_conv_enc_encode (r, in + CUT, N - CUT, resumed + 2u * CUT,
                        sizeof resumed - 2u * CUT);
    DP_CHECK_MSG (memcmp (whole, resumed, 2u * N) == 0,
                  "a resumed encoder must continue bit-for-bit");

    /* The envelope: a clobbered magic is refused rather than reinterpreted. */
    {
      uint8_t *poison = malloc (dp_conv_enc_state_bytes (b));
      DP_REQUIRE (poison != NULL);
      memcpy (poison, blob, dp_conv_enc_state_bytes (b));
      poison[0] ^= 0xFFu;
      DP_CHECK_MSG (dp_conv_enc_set_state (r, poison) == DP_ERR_INVALID,
                    "a clobbered envelope must be refused");
      free (poison);
    }

    /* A different code, same k and n, so the blob is the same LENGTH. Only a
       field-by-field comparison can see this one. */
    {
      const uint32_t       other[2] = { 0133u, 0171u }; /* swapped */
      dp_conv_enc_state_t *o = dp_conv_enc_create (other, 2, 7u, 0x2u, 0u, 0u);
      DP_REQUIRE (o != NULL);
      DP_CHECK_MSG (dp_conv_enc_state_bytes (o) == dp_conv_enc_state_bytes (r),
                    "the two blobs are the same size, so length cannot tell "
                    "them apart");
      DP_CHECK_MSG (dp_conv_enc_set_state (o, blob) == DP_ERR_INVALID,
                    "a blob from another code must be refused");
      dp_conv_enc_destroy (o);
    }

    /* ...and the guard is not simply refusing everything. */
    DP_CHECK (dp_conv_enc_set_state (r, blob) == DP_OK);

    free (blob);
    dp_conv_enc_destroy (a);
    dp_conv_enc_destroy (b);
    dp_conv_enc_destroy (r);
  }

  /* ── 8. puncturing at the object: the phase is running state ───────────
   *
   * The pattern is a constructor argument and a reject key; the position in
   * it is state. Each way to get either wrong produces a stream that is
   * self-consistent and matches no decoder, so each is pinned by a blob that
   * is the wrong one rather than by a round trip alone.
   */
  {
    enum
    {
      N = 30
    };
    uint8_t  in[N];
    uint32_t st = 424242u;
    for (int i = 0; i < N; i++)
      in[i] = (uint8_t)(dp_xs32 (&st) & 1u);

    dp_conv_enc_state_t *e = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 3u, 0x27u);
    DP_REQUIRE (e != NULL);
    DP_CHECK_MSG (dp_conv_enc_create (POLY, 2, 7u, 0x2u, 3u, 0u) == NULL,
                  "a period with no mask is refused at create");
    DP_CHECK_MSG (dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0x27u) == NULL,
                  "a mask with no period is refused at create");

    /* encode_max_out is the exact length, and it moves with the phase */
    DP_CHECK (dp_conv_enc_encode_max_out (e, 6) == 8u);
    uint8_t      whole[2 * N], a[2 * N], b[2 * N];
    const size_t nw = dp_conv_enc_encode (e, in, N, whole, sizeof whole);
    DP_CHECK_MSG (nw == 40u, "30 inputs at 3/4 is 40 symbols");

    dp_conv_enc_reset (e);
    const size_t n1 = dp_conv_enc_encode (e, in, 7, a, sizeof a);
    DP_CHECK_MSG (dp_conv_enc_encode_max_out (e, 5)
                      == dp_conv_coded_len (dp_conv_enc_code (e), 7u % 3u, 5),
                  "max_out reads the phase the encoder is at");
    DP_CHECK_MSG (n1 == 10u, "7 inputs: two periods (8) + one input (2)");

    /* a blob taken mid-pattern restores the phase, not just the register */
    const size_t bytes = dp_conv_enc_state_bytes (e);
    void        *blob  = malloc (bytes);
    DP_REQUIRE (blob != NULL);
    dp_conv_enc_get_state (e, blob);

    dp_conv_enc_state_t *r = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 3u, 0x27u);
    DP_REQUIRE (r != NULL);
    DP_CHECK (dp_conv_enc_set_state (r, blob) == DP_OK);
    const size_t n2
        = dp_conv_enc_encode (e, in + 7, N - 7, a + n1, sizeof a - n1);
    const size_t n3 = dp_conv_enc_encode (r, in + 7, N - 7, b, sizeof b);
    DP_CHECK_MSG (n2 == n3 && n1 + n2 == nw && memcmp (a + n1, b, n3) == 0
                      && memcmp (a, whole, nw) == 0,
                  "a restored encoder resumes bit-for-bit mid-pattern");

    /* the pattern is a reject key: same k, n, polynomials, invert */
    dp_conv_enc_state_t *other
        = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 2u, 0x7u);
    DP_REQUIRE (other != NULL);
    DP_CHECK_MSG (dp_conv_enc_state_bytes (other) == bytes,
                  "same size: only the pattern differs");
    DP_CHECK_MSG (dp_conv_enc_set_state (other, blob) == DP_ERR_INVALID,
                  "a blob from another pattern must be refused");
    dp_conv_enc_state_t *same_len
        = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 3u, 0x2Fu); /* bit 3 kept */
    DP_REQUIRE (same_len != NULL);
    DP_CHECK_MSG (dp_conv_enc_set_state (same_len, blob) == DP_ERR_INVALID,
                  "a mask differing in one bit must be refused");
    dp_conv_enc_state_t *none = dp_conv_enc_create (POLY, 2, 7u, 0x2u, 0u, 0u);
    DP_REQUIRE (none != NULL);
    DP_CHECK_MSG (dp_conv_enc_set_state (none, blob) == DP_ERR_INVALID,
                  "an unpunctured encoder refuses a punctured blob");

    /* the phase indexes the mask, so one past the period is refused */
    const size_t off    = sizeof (dp_state_hdr_t) + sizeof (uint32_t);
    uint32_t     bad    = 3u;
    void        *poison = malloc (bytes);
    DP_REQUIRE (poison != NULL);
    memcpy (poison, blob, bytes);
    uint32_t good;
    memcpy (&good, (uint8_t *)blob + off, sizeof good);
    DP_REQUIRE_MSG (good == 7u % 3u,
                    "the blob's phase field is where this test pokes");
    memcpy ((uint8_t *)poison + off, &bad, sizeof bad);
    DP_CHECK_MSG (dp_conv_enc_set_state (r, poison) == DP_ERR_INVALID,
                  "a phase at the period is not a position in it");
    free (poison);
    DP_CHECK (dp_conv_enc_set_state (r, blob) == DP_OK);

    free (blob);
    dp_conv_enc_destroy (none);
    dp_conv_enc_destroy (same_len);
    dp_conv_enc_destroy (other);
    dp_conv_enc_destroy (r);
    dp_conv_enc_destroy (e);
  }

  DP_TEST_END ("test_conv_enc_core");
}
