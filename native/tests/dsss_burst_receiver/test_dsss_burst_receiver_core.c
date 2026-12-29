/**
 * @file test_dsss_burst_receiver_core.c
 * @brief DsssBurstReceiver — lifecycle and argument-validation tests.
 *
 * Phase 4 of the lifecycle spine covers `push()`; this file covers what
 * phase 2/3 built, and deliberately does NOT pretend to cover more. The
 * three stages are unimplemented (see `dp_dsss_burst_receiver_push`), so the
 * only honest claims here are about construction, refusal, derived
 * geometry and reset.
 *
 * Converted off jm's scaffold harness: doppler does not adopt `jm_test.h`
 * (a second assertion harness beside `dp_test.h` is the duplication this
 * repo forbids -- see just-makeit.toml's status_allow note and gh-730), so
 * a scaffolded test is converted to DP_CHECK/DP_REQUIRE on arrival.
 */
#include "doppler/ccsds_tc/ccsds_tc.h"
#include "doppler/dp_crc16.h"
#include "doppler/dsss_burst_receiver/dsss_burst_receiver_core.h"
#include "doppler/wfm/wfm_frame.h"

#include "doppler/pn/pn_core.h"

#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ACQ_SF 31u
#define DATA_SF 8u
#define REPS 4u
#define SPC 4u
#define PAYLOAD 32u
#define SYNC_LEN 13u

/* Scratch capacity for a frame's symbols. A generous constant, not a derived
 * length: the frame's own length is what its description's layout says
 * (frame_syms() below). */
#define MAX_FRAME 128u

/* ── Burst synthesis, the same shape test_burst_demod_core.c uses ─────────
 * Kept local rather than shared: these tests want a burst placed at an
 * arbitrary stream offset inside a noise floor, which is the receiver's
 * problem and not the demodulator's. */

static float
csign (uint8_t c)
{
  return (c & 1u) ? -1.0f : 1.0f;
}

/* A REAL spreading code: the maximal-length sequence of a 5-stage LFSR,
 * built with the library's own generator rather than an arithmetic pattern.
 *
 * This is not fussiness. The pattern previously used here --
 * `(i * 2654435761) >> 13 & 1` -- reads like a reasonable deterministic code
 * and has a peak-to-worst-sidelobe ratio of **1.07**: it barely spreads at
 * all. The characterization measured what that costs (53% of burst offsets
 * detected, against 100% for a real code), because the CFAR reference is
 * then set by the code's own autocorrelation rather than by noise. An MLS of
 * the same length has a ratio of 31 -- the ideal -1 sidelobe. Testing the
 * receiver on a code no caller would use measures the wrong thing. */
static const uint8_t *
acq_code (void)
{
  static uint8_t c[ACQ_SF];
  static int     built = 0;
  if (!built)
    {
      dp_pn_state_t *pn = dp_pn_create (dp_pn_mls_poly (5), 1u, 5u, 0);
      for (size_t i = 0; i < ACQ_SF; i++)
        c[i] = dp_pn_step (pn);
      dp_pn_destroy (pn);
      built = 1;
    }
  return c;
}

static const uint8_t *
data_code (void)
{
  static uint8_t c[DATA_SF];
  for (size_t i = 0; i < DATA_SF; i++)
    c[i] = (uint8_t)((i * 40503u >> 7) & 1u);
  return c;
}

static const uint8_t *
sync_word (void)
{
  static uint8_t s[SYNC_LEN] = { 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0 };
  return s;
}

static const uint8_t *
payload_bits (void)
{
  static uint8_t p[PAYLOAD];
  for (size_t i = 0; i < PAYLOAD; i++)
    p[i] = (uint8_t)((i * 7u + 3u) & 1u);
  return p;
}

/* DP_REQUIRE returns from the CALLER, which is wrong inside a helper that
 * does not return int; one that cannot continue records and leaves. */
#define MUST(cond)                                                            \
  do                                                                          \
    {                                                                         \
      const int must_ok_ = (cond) ? 1 : 0;                                    \
      DP_CHECK (must_ok_);                                                    \
      if (!must_ok_)                                                          \
        exit (1);                                                             \
    }                                                                         \
  while (0)

/* ── One description, both ends ───────────────────────────────────────────
 *
 * The frame is `sync | the first `payload` payload bits | an optional
 * CRC-16`, described ONCE as a dp_wfm_frame_desc_t. The receiver is built from
 * that description (create_desc derives the sync word from field 0 and the
 * length from the layout) and the burst it is fed is spread from a
 * description too (dp_wfm_dsss_desc_chips). Nothing here counts frame
 * symbols by hand. */

static void
frame_desc_n (dp_wfm_frame_desc_t *d, size_t payload, int crc)
{
  const dp_wfm_seq_t sync
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_word (), .len = SYNC_LEN };
  const dp_wfm_seq_t pay = { .kind = DP_WFM_SEQ_LITERAL,
                             .bits = payload_bits (),
                             .len  = payload };
  MUST (dp_wfm_frame_fixed (d, NULL, 0, &sync, &pay, crc) == 0);
}

/* The standard frame: sync | payload | CRC-16. */
static void
frame_desc (dp_wfm_frame_desc_t *d)
{
  frame_desc_n (d, PAYLOAD, 1);
}

static size_t
desc_syms (const dp_wfm_frame_desc_t *d)
{
  dp_wfm_frame_desc_layout_t l;
  MUST (dp_wfm_frame_desc_layout (d, &l) == 0);
  return l.frame_bits;
}

/* The standard frame's length in symbols, sync included. */
static size_t
frame_syms (void)
{
  dp_wfm_frame_desc_t d;
  frame_desc (&d);
  return desc_syms (&d);
}

/* Samples in the standard burst: the unspread preamble and the spread frame,
 * counted by the transmitter's own chip count. */
static size_t
burst_samples (void)
{
  dp_wfm_frame_desc_t d;
  frame_desc (&d);
  return dp_wfm_dsss_desc_nchips (&d, ACQ_SF, REPS, DATA_SF) * SPC;
}

/* The caller's half of the split: a frame's bits in, a verdict out.
 *
 * This object stops at decisions, so the CRC is computed HERE now — the
 * same arithmetic that used to be `frame_valid`, at the layer that owns it
 * (doppler#1022). `wfm.Frame.deframe()` is the shipped form of this; a few
 * lines here keep this test linked against burst objects only. Where the
 * payload and the trailer sit comes from the description's layout.
 */
static int
frame_ok (const uint8_t *frame)
{
  dp_wfm_frame_desc_t        d;
  dp_wfm_frame_desc_layout_t l;
  frame_desc (&d);
  MUST (dp_wfm_frame_desc_layout (&d, &l) == 0);
  uint16_t rx = 0;
  for (size_t j = 0; j < l.field_bits[2]; j++)
    rx = (uint16_t)((rx << 1) | (frame[l.field_off[2] + j] & 1u));
  return rx == dp_crc16_ccitt (frame + l.field_off[1], l.field_bits[1]);
}

/** @brief One burst of the frame @p d describes -- the unspread preamble,
 *         then the spread frame -- on carrier @p f0. */
static size_t
burst_from_desc (float _Complex *y, const dp_wfm_frame_desc_t *d, double f0)
{
  static uint8_t chips[1 << 14];
  const size_t   nc
      = dp_wfm_dsss_desc_chips (d, NULL, acq_code (), ACQ_SF, REPS,
                                data_code (), DATA_SF, chips, sizeof chips);
  MUST (nc > 0);
  size_t n = 0;
  for (size_t c = 0; c < nc; c++)
    for (size_t k = 0; k < SPC; k++)
      y[n++] = csign (chips[c]);
  for (size_t i = 0; i < n; i++)
    {
      double ph = 2.0 * M_PI * f0 * (double)i;
      y[i] *= (float)cos (ph) + (float)sin (ph) * I;
    }
  return n;
}

/** @brief One burst: preamble, sync, payload, CRC-16, on carrier @p f0. */
static size_t
build_burst (float _Complex *y, double f0)
{
  dp_wfm_frame_desc_t d;
  frame_desc (&d);
  return burst_from_desc (y, &d, f0);
}

/**
 * @brief A capture with SEVERAL bursts, at @p n_at given offsets.
 *
 * The gate this suite never had. Every other helper here places exactly ONE
 * burst, which is why three separate input-discarding defects survived
 * certification: with a single burst, everything push() threw away was
 * noise, so nothing observable was lost (doppler#1008).
 */
static void
build_capture_multi (float _Complex *cap, size_t n_cap, const size_t *at,
                     size_t n_at, double sigma, uint32_t seed)
{
  uint32_t st = seed;
  for (size_t i = 0; i < n_cap; i++)
    {
      float re = (float)(sigma * dp_gauss (&st));
      float im = (float)(sigma * dp_gauss (&st));
      cap[i]   = re + im * I;
    }
  static float _Complex burst[1 << 16];
  size_t nb = build_burst (burst, 0.0);
  for (size_t k = 0; k < n_at; k++)
    for (size_t i = 0; i < nb && at[k] + i < n_cap; i++)
      cap[at[k] + i] += burst[i];
}

/** @brief A capture: noise everywhere, one burst starting at @p at. */
static void
build_capture (float _Complex *cap, size_t n_cap, size_t at, double f0,
               double sigma, uint32_t seed)
{
  uint32_t st = seed;
  for (size_t i = 0; i < n_cap; i++)
    {
      /* Named locals: two dp_gauss() calls in one expression would be
         ordered by the compiler, and gcc and clang differ. */
      float re = (float)(sigma * dp_gauss (&st));
      float im = (float)(sigma * dp_gauss (&st));
      cap[i]   = re + im * I;
    }
  static float _Complex burst[1 << 16];
  size_t nb = build_burst (burst, f0);
  for (size_t i = 0; i < nb && at + i < n_cap; i++)
    cap[at + i] += burst[i];
}

/* A receiver built from the description the transmitter spread: the frame
 * description carries the sync word (field 0) and the length. The caller may
 * free its description at once, so it is scribbled on after the call to prove
 * the receiver kept nothing of it that it still reads. */
static dp_dsss_burst_receiver_state_t *
rx_from_desc (dp_wfm_frame_desc_t *d, double pfa, double max_rate)
{
  const char                     *why = NULL;
  dp_dsss_burst_receiver_state_t *s   = dp_dsss_burst_receiver_create_desc (
      acq_code (), ACQ_SF, data_code (), DATA_SF, d, REPS, SPC, 1.0e6, 55.0,
      0.0, pfa, 0.9, 0.0, max_rate, 10, &why);
  if (!s)
    printf ("create_desc refused: %s\n", why ? why : "(no reason)");
  memset (d, 0xA5, sizeof *d);
  return s;
}

/* The standard receiver, at a stated false-alarm rate and Doppler rate. */
static dp_dsss_burst_receiver_state_t *
make_rx_p (double pfa, double max_rate)
{
  dp_wfm_frame_desc_t d;
  frame_desc (&d);
  return rx_from_desc (&d, pfa, max_rate);
}

static dp_dsss_burst_receiver_state_t *
make_rx (void)
{
  return make_rx_p (1e-3, 0.0);
}

static dp_dsss_burst_receiver_state_t *
make (void)
{
  uint8_t acq[ACQ_SF], data[DATA_SF], sync[SYNC_LEN];
  for (size_t i = 0; i < ACQ_SF; i++)
    acq[i] = (uint8_t)(i & 1u);
  for (size_t i = 0; i < DATA_SF; i++)
    data[i] = (uint8_t)((i >> 1) & 1u);
  for (size_t i = 0; i < SYNC_LEN; i++)
    sync[i] = (uint8_t)((i * 3u) & 1u);
  const dp_wfm_seq_t sq
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync, .len = SYNC_LEN };
  const dp_wfm_seq_t  pay = { .kind = DP_WFM_SEQ_LITERAL,
                              .bits = payload_bits (),
                              .len  = PAYLOAD };
  dp_wfm_frame_desc_t d;
  MUST (dp_wfm_frame_fixed (&d, NULL, 0, &sq, &pay, 1) == 0);
  return dp_dsss_burst_receiver_create_desc (acq, ACQ_SF, data, DATA_SF, &d,
                                             REPS, SPC, 1.0e6, 50.0, 0.0, 1e-3,
                                             0.9, 0.0, 0.0, 10, NULL);
}

/* A valid parameter set builds, and the codes are COPIED -- the caller's
 * arrays here are stack locals inside make(), already out of scope by the
 * time this reads back, so a borrowing constructor would show up as garbage
 * geometry rather than as a clean pointer. */
static int
test_create_copies_and_derives (void)
{
  dp_dsss_burst_receiver_state_t *s = make ();
  DP_REQUIRE (s != NULL);

  DP_CHECK (s->acq_code_len == ACQ_SF);
  DP_CHECK (s->data_code_len == DATA_SF);
  DP_CHECK (s->demod->sync_len == SYNC_LEN);
  DP_CHECK (s->acq_code[1] == 1u); /* the copy survived its source */

  /* One preamble repetition, in samples -- the modulus every epoch
   * ambiguity in this object is stated against. */
  DP_CHECK (s->cap->code_period == ACQ_SF * SPC);

  /* preamble + spread (sync | payload | CRC-16) frame: the transmitter's
     own chip count for that description, in samples. */
  DP_CHECK (s->frame_syms == frame_syms ());
  DP_CHECK (s->burst_len == burst_samples ());

  /* The look-back ring holds detection lag + refine span + the burst
   * itself, rounded to a power of two (§7.1). Checked as ">= the span"
   * rather than "== a literal": pinning the rounded number would pin the
   * rounding, and the CONTRACT is that the span fits. */
  /* The ring is the CAPTURE's now, and so are its sizing claims -- pinned in
     test_burst_capture_core.c and certified at 20 limits. What this test
     asserts is that the composition built one and handed it the geometry. */
  DP_REQUIRE (s->cap != NULL);
  DP_REQUIRE (s->cap->hist != NULL);
  DP_CHECK (s->cap->hist->capacity
            >= 2u * REPS * s->cap->code_period + s->burst_len);
  DP_CHECK ((s->cap->hist->capacity & (s->cap->hist->capacity - 1u)) == 0u);

  DP_CHECK (s->cap->acq != NULL);
  DP_CHECK (s->demod != NULL);

  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* Every rejected parameter set is an ARGUMENT error the manifest turns into
 * a ValueError naming the constraint. Each case varies ONE field from the
 * valid set above, so a NULL cannot be attributed to the wrong guard.
 *
 * What used to be a wrong `sync`, `sync_len` or `frame_syms` argument is a
 * DESCRIPTION refusal now (the next test): the receiver is told none of the
 * three, it reads them off the description. So this one varies the
 * parameters, against a good description, and checks the reason it gives. */
static int
test_refuses_bad_arguments (void)
{
  uint8_t code[ACQ_SF];
  for (size_t i = 0; i < ACQ_SF; i++)
    code[i] = (uint8_t)(i & 1u);
  dp_wfm_frame_desc_t d;
  frame_desc (&d);

#define MK(ac, acl, dc, dcl, rp, sp, cr, cn, du, fa, pdv)                     \
  do                                                                          \
    {                                                                         \
      const char                     *why_ = NULL;                            \
      dp_dsss_burst_receiver_state_t *r_                                      \
          = dp_dsss_burst_receiver_create_desc (                              \
              (ac), (acl), (dc), (dcl), &d, (rp), (sp), (cr), (cn), (du),     \
              (fa), (pdv), 0.0, 0.0, 10, &why_);                              \
      DP_CHECK (r_ == NULL && why_ && strstr (why_, "invalid parameter"));    \
      dp_dsss_burst_receiver_destroy (r_);                                    \
    }                                                                         \
  while (0)

  MK (NULL, 0, code, DATA_SF, REPS, SPC, 1e6, 50.0, 0.0, 1e-3,
      0.9); /* no preamble code */
  MK (code, ACQ_SF, NULL, 0, REPS, SPC, 1e6, 50.0, 0.0, 1e-3,
      0.9); /* no data code */
  MK (code, ACQ_SF, code, DATA_SF, 0, SPC, 1e6, 50.0, 0.0, 1e-3,
      0.9); /* reps < 1 */
  MK (code, ACQ_SF, code, DATA_SF, REPS, 0, 1e6, 50.0, 0.0, 1e-3,
      0.9); /* spc < 1 */
  MK (code, ACQ_SF, code, DATA_SF, REPS, SPC, 0.0, 50.0, 0.0, 1e-3,
      0.9); /* chip_rate <= 0 */
  MK (code, ACQ_SF, code, DATA_SF, REPS, SPC, 1e6, 50.0, 0.0, 1.0,
      0.9); /* pfa out of (0,1) */
  MK (code, ACQ_SF, code, DATA_SF, REPS, SPC, 1e6, 50.0, 0.0, 1e-3,
      0.0); /* pd out of (0,1) */

  /* The control: the same call with every field valid DOES build, so the
   * NULLs above are attributable to the field each varied and not to a
   * constructor that refuses everything. */
  dp_dsss_burst_receiver_state_t *ok = dp_dsss_burst_receiver_create_desc (
      code, ACQ_SF, code, DATA_SF, &d, REPS, SPC, 1e6, 50.0, 0.0, 1e-3, 0.9,
      0.0, 0.0, 10, NULL);
  DP_CHECK (ok != NULL);
  dp_dsss_burst_receiver_destroy (ok);
#undef MK
  return 0;
}

/* THE claim the object exists to make: samples in, a decoded burst out,
 * with the preamble start recovered from the stream alone. Pushed in small
 * blocks, so the burst spans many calls and the look-back is doing real
 * work rather than the whole capture happening to be resident. */
static int
test_decodes_a_burst_from_a_stream (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);

  const size_t AT    = 5000;
  const size_t N_CAP = 40000;
  static float _Complex cap[40000];
  build_capture (cap, N_CAP, AT, 0.0, 0.02, 12345u);

  uint8_t out[MAX_FRAME];
  size_t  got = 0;
  for (size_t off = 0; off < N_CAP && got == 0; off += 777)
    {
      size_t n = (off + 777 <= N_CAP) ? 777 : (N_CAP - off);
      got = dp_dsss_burst_receiver_push (s, cap + off, n, out, frame_syms ());
    }

  DP_CHECK (got == frame_syms ());
  DP_CHECK (frame_ok (out));
  DP_CHECK (dp_dsss_burst_receiver_get_n_bursts (s) == 1);

  /* The field a caller cannot compute: recovered to the SAMPLE, from an
     acquisition that reports only an end anchor and a residue. */
  DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (s) == AT);
  DP_CHECK_MSG (frame_ok (out),
                "the frame it handed back checks out against its own "
                "trailer — computed here, because this object stops at "
                "decisions (doppler#1022)");

  /* The payload sits inside the frame push() returned: sync word, then
     payload, then the trailer. Slicing it is the caller's arithmetic --
     this object hands back decisions, not fields (doppler#1022). */
  const uint8_t *want = payload_bits ();
  size_t         errs = 0;
  for (size_t i = 0; i < PAYLOAD; i++)
    errs += (out[SYNC_LEN + i] != want[i]);
  DP_CHECK (errs == 0);

  DP_CHECK (dp_dsss_burst_receiver_get_dropped (s) == 0);
  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* The same burst under a residual Doppler the acquisition grid does not
 * resolve away. This is the case the obvious refine cannot survive: a
 * coherent whole-preamble correlation walks off by whole code periods once a
 * fraction of a bin is present, while the per-period non-coherent combine is
 * exact. Without this the implementation would be "verified" on the one
 * input that cannot fail.
 *
 * Exactly half a bin is deliberately NOT among the offsets. That is the
 * slow-time FFT's scalloping null -- acquisition returns NO hit there at any
 * SNR, because test_stat saturates against the code's own sidelobe floor so
 * raising the signal cannot buy the ~3.9 dB back. It is an acquisition
 * property, not a refine one (gh-1002), and asserting it here would be this
 * object failing a test for its dependency's grid. */
static int
test_decodes_under_residual_doppler (void)
{
  dp_dsss_burst_receiver_state_t *probe = make_rx ();
  DP_REQUIRE (probe != NULL);
  double res_hz = probe->cap->acq->search->doppler_res_hz;
  double fs     = 1.0e6 * (double)SPC;
  dp_dsss_burst_receiver_destroy (probe);

  const size_t AT      = 5000;
  const size_t N_CAP   = 40000;
  const double frac[3] = { 0.25, 0.75, 1.0 };

  for (int q = 0; q < 3; q++)
    {
      double f_hz = frac[q] * res_hz;
      static float _Complex cap[40000];
      build_capture (cap, N_CAP, AT, f_hz / fs, 0.02, 999u);

      dp_dsss_burst_receiver_state_t *s = make_rx ();
      DP_REQUIRE (s != NULL);
      uint8_t out[MAX_FRAME];
      size_t  got = 0;
      for (size_t off = 0; off < N_CAP && got == 0; off += 777)
        {
          size_t n = (off + 777 <= N_CAP) ? 777 : (N_CAP - off);
          got      = dp_dsss_burst_receiver_push (s, cap + off, n, out,
                                                  frame_syms ());
        }
      DP_CHECK (got == frame_syms ());
      DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (s) == AT);
      DP_CHECK (frame_ok (out));
      dp_dsss_burst_receiver_destroy (s);
    }
  return 0;
}

/* One TRUE burst is reported once, and a false alarm is marked by its CRC.
 *
 * Acquisition fires on every frame lying inside the preamble, so without
 * suppression a single burst is claimed `reps` times over. It also
 * false-alarms in noise at a finite rate, and a false alarm legitimately
 * RETURNS bits -- the caller's verdict is the frame's own CRC, not the fact
 * that something came back. An earlier version asserted "exactly one
 * return" and failed the moment the acquisition code was good enough to
 * reach its designed false-alarm rate.
 *
 * The noise is deterministic (dp_gauss from a fixed seed), so the false
 * alarm below is reproducible rather than hoped for; the count is asserted
 * so this cannot quietly become vacuous if the realization changes. It did
 * change once: seed 12345 carried a false alarm under the old two-look grid
 * and none under the one-look grid a burst engine now always sizes
 * (doppler#1181). Seed 11 came from sweeping 1..59 -- 9 and 11 carry one. */
static int
test_true_burst_once_and_false_alarms_marked (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);
  /* The grid this scene is timed for: one frame = the whole preamble. The
     sizer picks from the burst's alignment (doppler#1498) and may choose
     shallower; this test is about the claim rule and the false alarm seed 11
     carries on it, not the sizer. */
  DP_REQUIRE (dp_burst_capture_configure_search_raw (s->cap, REPS, 1) == 0);

  const size_t AT = 5000;
  static float _Complex cap[40000];
  build_capture (cap, 40000, AT, 0.0, 0.02, 11u);

  uint8_t out[MAX_FRAME];
  size_t  n_valid = 0, n_false = 0;

  for (size_t off = 0; off < 40000; off += 777)
    {
      size_t n = (off + 777 <= 40000) ? 777 : (40000 - off);
      if (!dp_dsss_burst_receiver_push (s, cap + off, n, out, frame_syms ()))
        continue;
      if (frame_ok (out))
        {
          n_valid++;
          DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (s) == AT);
        }
      else
        {
          n_false++;
        }
    }

  /* The real burst, claimed exactly once despite firing on every frame of
     its own preamble. */
  DP_CHECK (n_valid == 1);
  DP_CHECK (dp_dsss_burst_receiver_get_n_bursts (s) >= 1);

  /* Non-vacuous: this capture really does contain a false alarm, so the
     CRC is separating two populations rather than one. */
  DP_CHECK_MSG (n_false >= 1,
                "no false alarm in this capture -- the CRC claim above "
                "would be vacuous");

  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* Silence decodes nothing, and says so cheaply. The control for the two
 * above: a receiver that reported a burst for anything would pass them. */
static int
test_silence_yields_no_burst (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);

  static float _Complex cap[20000];
  uint32_t st = 7u;
  for (size_t i = 0; i < 20000; i++)
    {
      float re = (float)(0.02 * dp_gauss (&st));
      float im = (float)(0.02 * dp_gauss (&st));
      cap[i]   = re + im * I;
    }

  uint8_t out[MAX_FRAME];
  size_t  total = 0;
  for (size_t off = 0; off < 20000; off += 1024)
    {
      size_t n = (off + 1024 <= 20000) ? 1024 : (20000 - off);
      total
          += dp_dsss_burst_receiver_push (s, cap + off, n, out, frame_syms ());
    }
  DP_CHECK (total == 0);
  DP_CHECK (dp_dsss_burst_receiver_get_n_bursts (s) == 0);
  /* no burst, so nothing to check */

  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* Any block size, including one larger than the ring itself -- the reason
 * push() slices rather than refusing. A single push of the whole capture
 * must find the same burst at the same sample as the 777-sample blocks. */
static int
test_one_giant_push_finds_the_same_burst (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);
  DP_REQUIRE (40000
              > s->cap->hist->capacity); /* genuinely larger than the ring */

  const size_t AT = 5000;
  static float _Complex cap[40000];
  build_capture (cap, 40000, AT, 0.0, 0.02, 12345u);

  /* push() returns EVERY burst the call completed, so the buffer is sized
     from the input and the burst is located through its EVENT rather than
     through the scalar read-backs -- those describe the LAST burst returned,
     which need not be the real one when a capture also carries a false
     alarm. */
  size_t   cap_bits = dp_dsss_burst_receiver_push_max_out (s, 40000);
  uint8_t *out      = malloc (cap_bits);
  DP_REQUIRE (out != NULL);
  size_t got = dp_dsss_burst_receiver_push (s, cap, 40000, out, cap_bits);
  DP_CHECK (got >= frame_syms ());
  DP_CHECK (got % frame_syms () == 0);

  size_t              n_ev = dp_dsss_burst_receiver_events_max_out (s);
  dp_dsss_br_event_t *evs  = malloc (n_ev * sizeof *evs);
  DP_REQUIRE (evs != NULL);
  DP_CHECK (dp_dsss_burst_receiver_events (s, n_ev, evs, n_ev) == n_ev);
  DP_CHECK (n_ev == got / frame_syms ());

  int found = 0;
  for (size_t i = 0; i < n_ev; i++)
    if (evs[i].preamble_start == AT && frame_ok (out + i * frame_syms ()))
      {
        found               = 1;
        const uint8_t *want = payload_bits ();
        const uint8_t *rxf  = out + i * frame_syms ();
        size_t         errs = 0;
        for (size_t k = 0; k < PAYLOAD; k++)
          errs += (rxf[SYNC_LEN + k] != want[k]);
        DP_CHECK (errs == 0);
      }
  DP_CHECK (found);

  /* The whole point: consuming the entire input costs nothing. */
  DP_CHECK (dp_dsss_burst_receiver_get_dropped (s) == 0);

  free (evs);
  free (out);
  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* Two receivers fed the same input hand back byte-identical events() --
 * padding included. A row ends in a uint8_t, so it carries trailing struct
 * padding that no field writes; events() copies whole rows, so unzeroed
 * padding reached Python as whatever the heap held, and the BER demo's
 * `events().tobytes()` comparison failed on Python 3.9/3.10 while every
 * field agreed (doppler#1699).
 *
 * Heap history is what decided it, so the test supplies one: each
 * receiver's event buffer is pre-allocated and filled with a DIFFERENT
 * pattern, which is what two allocations with different pasts look like.
 * Only a row the receiver zeroes before filling can come back equal. */
static dp_dsss_br_event_t *
dirty_events (dp_dsss_burst_receiver_state_t *s, unsigned char pattern)
{
  const size_t cap = 8u;
  s->ev            = malloc (cap * sizeof *s->ev);
  if (s->ev)
    {
      memset (s->ev, pattern, cap * sizeof *s->ev);
      s->ev_cap = cap;
    }
  return s->ev;
}

static int
test_events_are_byte_identical_across_receivers (void)
{
  dp_dsss_burst_receiver_state_t *a = make_rx (), *b = make_rx ();
  DP_REQUIRE (a != NULL && b != NULL);
  DP_REQUIRE (a->ev == NULL && b->ev == NULL); /* allocated lazily */
  DP_REQUIRE (dirty_events (a, 0xA5) != NULL);
  DP_REQUIRE (dirty_events (b, 0x5A) != NULL);

  static float _Complex cap[40000];
  build_capture (cap, 40000, 5000, 0.0, 0.02, 12345u);
  size_t   nbits = dp_dsss_burst_receiver_push_max_out (a, 40000);
  uint8_t *out   = malloc (nbits);
  DP_REQUIRE (out != NULL);
  dp_dsss_burst_receiver_push (a, cap, 40000, out, nbits);
  dp_dsss_burst_receiver_push (b, cap, 40000, out, nbits);

  size_t n = dp_dsss_burst_receiver_events_max_out (a);
  DP_REQUIRE (n >= 1u);
  DP_REQUIRE (dp_dsss_burst_receiver_events_max_out (b) == n);
  dp_dsss_br_event_t *ea = malloc (n * sizeof *ea),
                     *eb = malloc (n * sizeof *eb);
  DP_REQUIRE (ea != NULL && eb != NULL);
  DP_REQUIRE (dp_dsss_burst_receiver_events (a, n, ea, n) == n);
  DP_REQUIRE (dp_dsss_burst_receiver_events (b, n, eb, n) == n);
  DP_CHECK_MSG (memcmp (ea, eb, n * sizeof *ea) == 0,
                "two receivers, one input: byte-identical events()");

  free (ea);
  free (eb);
  free (out);
  dp_dsss_burst_receiver_destroy (a);
  dp_dsss_burst_receiver_destroy (b);
  return 0;
}

/* A burst near the START of the stream, where refine cannot back off its
 * full search span.
 *
 * The candidates are `anchor + k*P`, and backing off must therefore move in
 * WHOLE code periods -- clamping to sample 0 instead puts the entire grid on
 * multiples of P and throws away the very phase the anchor carries. Measured
 * before the fix, with a 127-chip code (where the sizer picks a coherent
 * depth of 1, so `k_lo*P` is large): refine returned exactly 11*P while the
 * burst sat 588 samples off it.
 *
 * This is placed early enough that `k_lo * code_period` exceeds the anchor,
 * which is the only condition that reaches the clamp. */
static int
test_a_burst_near_the_stream_start (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);

  /* Inside the clamp's reach: the refine span cannot be taken in full. */
  const size_t AT = 600;
  DP_REQUIRE (AT < s->cap->k_lo * s->cap->code_period);
  /* ...and NOT on a code-period boundary, so a grid that lost the phase
     could not land on the right answer by accident. */
  DP_REQUIRE (AT % s->cap->code_period != 0);

  static float _Complex cap[40000];
  build_capture (cap, 40000, AT, 0.0, 0.02, 4242u);

  uint8_t out[MAX_FRAME];
  size_t  got = 0;
  for (size_t off = 0; off < 40000 && got == 0; off += 777)
    {
      size_t n = (off + 777 <= 40000) ? 777 : (40000 - off);
      got = dp_dsss_burst_receiver_push (s, cap + off, n, out, frame_syms ());
    }
  DP_CHECK (got == frame_syms ());
  DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (s) == AT);
  DP_CHECK (frame_ok (out));

  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* One burst, many detections: the suppression path.
 *
 * With the search grid pinned to a single coherent bin the acquisition frame
 * is ONE code period, so `reps` frames fall inside the preamble and every one
 * of them fires. Without suppression the same burst is queued that many times
 * and the receiver reports bursts that do not exist. The auto-sized grid used
 * by the other tests here spends its depth on Doppler instead, making the
 * frame the whole preamble and firing only once -- so this path needs its own
 * stimulus rather than sharing theirs. */
static int
test_one_burst_many_detections_is_claimed_once (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);
  DP_REQUIRE (dp_dsss_burst_receiver_configure_search_raw (s, 1, 1) == 0);
  /* The frame really is one code period now -- otherwise the preamble would
     not span several frames and this test would prove nothing. */
  DP_REQUIRE (s->cap->acq->search->n == s->cap->code_period);

  const size_t AT = 5000;
  static float _Complex cap[40000];
  build_capture (cap, 40000, AT, 0.0, 0.02, 777u);

  uint8_t out[MAX_FRAME];
  size_t  n_valid = 0;
  for (size_t off = 0; off < 40000; off += 777)
    {
      size_t n = (off + 777 <= 40000) ? 777 : (40000 - off);
      if (!dp_dsss_burst_receiver_push (s, cap + off, n, out, frame_syms ()))
        continue;
      if (frame_ok (out))
        {
          n_valid++;
          DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (s) == AT);
        }
    }
  DP_CHECK_MSG (n_valid == 1, "the same burst was decoded more than once");

  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* push_max_out() is the payload length whatever the input block size, since
 * at most one burst is returned per call. */
/* A WEAKER spurious detection arriving BEFORE a real burst must not cost the
 * burst (doppler#1004).
 *
 * The old rule armed `suppress_until = epoch + burst_len` on every detection,
 * unconditionally and at detection time, and took the FIRST hit in that
 * window. So any spurious crossing -- noise, or a neighbouring burst's
 * payload firing against the acquisition code -- blinded the search for a
 * whole burst and the next real preamble was discarded before it was ever
 * queued. Measured on the 5-burst example capture: 3 of 5 bursts lost, with
 * the two losses attributable 1:1 to two such crossings, each ~10 dB weaker
 * than the burst it killed.
 *
 * WHY NOTHING HERE CAUGHT IT. This file's geometry has a payload so short
 * that burst_len (2448) is under refine_span (2480) -- the suppression window
 * is narrower than refine's own reach, so it can never extend past the burst
 * it belongs to and can never swallow a distinct one. The defect needs
 * burst_len > refine_span, which is every realistic link (the example's ratio
 * is 5.5x). The decoy below reaches into the window from inside instead, so
 * the same rule is exercised without changing the file's geometry.
 *
 * The decoy is a bare preamble at 0.35 amplitude: strong enough to cross the
 * CFAR gate, too weak to win a greatest-of comparison, and carrying no
 * payload so it cannot pass a CRC. Under the fixed rule it is coalesced into
 * the real burst -- same preamble by refine's reach -- and the stronger hit
 * takes the slot, so the burst decodes at its exact start. Under the old rule
 * the decoy owns the slot and the burst is gone.
 */
static int
test_a_weak_decoy_does_not_cost_the_burst (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);

  const size_t AT    = 5000;
  const size_t GAP   = 1500; /* < burst_len, so the old rule suppresses */
  const size_t N_CAP = 40000;
  DP_REQUIRE (GAP < s->burst_len);

  static float _Complex cap[40000];
  build_capture (cap, N_CAP, AT, 0.0, 0.02, 12345u);

  /* The decoy: one preamble only, no payload, at a third the amplitude. */
  const uint8_t *acode = acq_code ();
  size_t         d     = AT - GAP;
  for (size_t r = 0; r < REPS; r++)
    for (size_t c = 0; c < ACQ_SF; c++)
      for (size_t k = 0; k < SPC; k++, d++)
        cap[d] += 0.35f * csign (acode[c]);

  uint8_t out[MAX_FRAME];
  size_t  got = 0;
  for (size_t off = 0; off < N_CAP && got == 0; off += 777)
    {
      size_t n = (off + 777 <= N_CAP) ? 777 : (N_CAP - off);
      got = dp_dsss_burst_receiver_push (s, cap + off, n, out, frame_syms ());
    }

  /* The burst survives the decoy, exactly: same start, same bits, valid. */
  DP_CHECK (got == frame_syms ());
  DP_CHECK (frame_ok (out));
  DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (s) == AT);

  /* The payload sits inside the frame push() returned: sync word, then
     payload, then the trailer. Slicing it is the caller's arithmetic --
     this object hands back decisions, not fields (doppler#1022). */
  const uint8_t *want = payload_bits ();
  size_t         errs = 0;
  for (size_t i = 0; i < PAYLOAD; i++)
    errs += (out[SYNC_LEN + i] != want[i]);
  DP_CHECK (errs == 0);

  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* THE REGRESSION TEST FOR doppler#1008: the same capture, decoded
 * identically at every block size.
 *
 * push() used to abandon the rest of its input once a burst was ready, so a
 * block carrying several bursts lost all but the first -- measured on the
 * example capture at 6/6 decoded with 333-sample blocks against 1/6 with one
 * large one. The block size is the caller's choice and must not change what
 * is decoded, so this asserts the SET of recovered bursts is identical
 * across block sizes, including a single push of the whole capture.
 *
 * Gaps are generous on purpose: this test is about block size, and pinning
 * it to a marginal burst separation would make it fail for a second reason.
 */
static int
test_every_burst_survives_any_block_size (void)
{
  const size_t N_CAP = 40000;
  const size_t GAP   = 3000;
  static float _Complex cap[40000];

  size_t at[3];
  {
    dp_dsss_burst_receiver_state_t *g = make_rx ();
    DP_REQUIRE (g != NULL);
    at[0] = 5000;
    at[1] = at[0] + g->burst_len + GAP;
    at[2] = at[1] + g->burst_len + GAP;
    DP_REQUIRE (at[2] + g->burst_len < N_CAP);
    dp_dsss_burst_receiver_destroy (g);
  }
  build_capture_multi (cap, N_CAP, at, 3, 0.02, 4242u);

  const size_t blocks[] = { 333, 777, 4096, N_CAP };
  for (size_t b = 0; b < sizeof blocks / sizeof blocks[0]; b++)
    {
      dp_dsss_burst_receiver_state_t *s = make_rx ();
      DP_REQUIRE (s != NULL);
      size_t   cap_bits = dp_dsss_burst_receiver_push_max_out (s, N_CAP);
      uint8_t *out      = malloc (cap_bits);
      DP_REQUIRE (out != NULL);

      int found[3] = { 0, 0, 0 };
      for (size_t off = 0; off < N_CAP; off += blocks[b])
        {
          size_t n = (off + blocks[b] <= N_CAP) ? blocks[b] : (N_CAP - off);
          size_t got
              = dp_dsss_burst_receiver_push (s, cap + off, n, out, cap_bits);
          size_t n_ev = dp_dsss_burst_receiver_events_max_out (s);
          DP_CHECK (n_ev == got / frame_syms ());
          if (!n_ev)
            continue;

          dp_dsss_br_event_t *evs = malloc (n_ev * sizeof *evs);
          DP_REQUIRE (evs != NULL);
          DP_CHECK (dp_dsss_burst_receiver_events (s, n_ev, evs, n_ev)
                    == n_ev);
          const uint8_t *want = payload_bits ();
          for (size_t i = 0; i < n_ev; i++)
            for (size_t k = 0; k < 3; k++)
              if (evs[i].preamble_start == at[k]
                  && frame_ok (out + i * frame_syms ()))
                {
                  size_t errs = 0;
                  for (size_t j = 0; j < PAYLOAD; j++)
                    errs += (out[i * frame_syms () + SYNC_LEN + j] != want[j]);
                  DP_CHECK (errs == 0);
                  found[k] = 1;
                }
          free (evs);
        }

      /* Every burst, at every block size. Losing one here is doppler#1008. */
      DP_CHECK (found[0] && found[1] && found[2]);
      /* And consuming the whole input costs nothing. */
      DP_CHECK (dp_dsss_burst_receiver_get_dropped (s) == 0);

      free (out);
      dp_dsss_burst_receiver_destroy (s);
    }
  return 0;
}

/* dp_correlator_push() takes no more than its result array has room for, and
 * the caller offers it the rest again. push() slices at chunk_max, so a chunk
 * can easily carry more than DP_BURST_CAPTURE_HITS dumps -- so it keeps
 * looping until acq has absorbed the whole chunk. A single
 * dp_correlator_push() per chunk would leave acq un-fed over samples this
 * object is holding, losing detections rather than samples.
 *
 * Pinning the grid to one coherent bin makes the acquisition frame ONE code
 * period, so a chunk spans ~92 frames and saturation is certain.
 */
static int
test_acq_saturation_does_not_lose_bursts (void)
{
  const size_t N_CAP = 40000;
  const size_t GAP   = 3000;
  static float _Complex cap[40000];

  /* A DELIBERATELY loose false-alarm rate, so noise crosses the gate often
     enough that one batch of DP_BURST_CAPTURE_HITS cannot hold a chunk's
     detections. Saturation is the condition under test; leaving it to chance
     would make this test pass for the wrong reason. */
  dp_dsss_burst_receiver_state_t *s = make_rx_p (0.2, 0.0);
  DP_REQUIRE (s != NULL);
  DP_REQUIRE (dp_dsss_burst_receiver_configure_search_raw (s, 1, 1) == DP_OK);

  size_t at[3] = { 5000, 0, 0 };
  at[1]        = at[0] + s->burst_len + GAP;
  at[2]        = at[1] + s->burst_len + GAP;
  DP_REQUIRE (at[2] + s->burst_len < N_CAP);
  /* The premise: a chunk spans far more frames than one batch of hits. */
  DP_REQUIRE (s->cap->chunk_max / s->cap->code_period > DP_BURST_CAPTURE_HITS);
  build_capture_multi (cap, N_CAP, at, 3, 0.02, 909u);

  size_t   cap_bits = dp_dsss_burst_receiver_push_max_out (s, N_CAP);
  uint8_t *out      = malloc (cap_bits);
  DP_REQUIRE (out != NULL);
  size_t got = dp_dsss_burst_receiver_push (s, cap, N_CAP, out, cap_bits);

  size_t              n_ev = dp_dsss_burst_receiver_events_max_out (s);
  dp_dsss_br_event_t *evs  = malloc ((n_ev ? n_ev : 1) * sizeof *evs);
  DP_REQUIRE (evs != NULL);
  DP_CHECK (dp_dsss_burst_receiver_events (s, n_ev, evs, n_ev) == n_ev);
  DP_CHECK (n_ev == got / frame_syms ());

  int found = 0;
  for (size_t i = 0; i < n_ev; i++)
    for (size_t k = 0; k < 3; k++)
      if (evs[i].preamble_start == at[k] && frame_ok (out + i * frame_syms ()))
        found++;
  DP_CHECK (found == 3);
  DP_CHECK (dp_dsss_burst_receiver_get_dropped (s) == 0);
  /* `dropped` counts look-back abandoned with a dead detection -- one whose
     history went before it could be emitted -- and nothing in this geometry
     should make one. Before push() stopped refusing input (doppler#2015) it
     counted refused chunks, which only ever happened on Windows
     (doppler#1360), never on Linux across 400 noise seeds, so a failure
     reports the numbers that decide it rather than a bare count. */
  if (dp_dsss_burst_receiver_get_dropped (s) != 0)
    {
      const dp_burst_capture_state_t *c = s->cap;
      DP_TEST_ERR ("  dropped=%llu cap=%zu retain=%zu chunk_max=%zu period=%zu"
                   " burst_len=%zu detections=%zu events=%zu pending=%zu"
                   " theta=%g\n",
                   (unsigned long long)dp_dsss_burst_receiver_get_dropped (s),
                   (size_t)c->hist->capacity, (size_t)c->retain_span,
                   (size_t)c->chunk_max, (size_t)c->code_period,
                   (size_t)s->burst_len, (size_t)c->det_len, n_ev,
                   (size_t)c->pending, (double)c->acq->threshold);
    }

  free (evs);
  free (out);
  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* A burst SPLIT across two push() calls comes out of the second one, whole,
 * and `pending` says so in between.
 *
 * This is the streaming contract, and nothing exercised it: every other test
 * here hands push() a burst that is already complete. A refactor that merged
 * the `pending` read-back with the queue length passed all 152 tests in this
 * tree while silently discarding any burst that straddled a call boundary --
 * because push() zeroed the old per-call counter on entry, which after the
 * merge zeroed the queue itself. The suite could not see it.
 *
 * Two things are asserted, and both matter. The bits must survive the split
 * (the behaviour), and `pending` must be non-zero between the calls (the
 * read-back a caller needs at end-of-stream: closing a file while it is set
 * discards a burst that would have decoded, and no other field distinguishes
 * that from an empty capture). */
static int
test_a_burst_split_across_two_pushes_survives (void)
{
  static float _Complex cap[40000];
  const size_t at = 3000;
  build_capture (cap, sizeof cap / sizeof *cap, at, 0.0, 0.05, 4242u);

  const size_t burst_len = burst_samples ();

  /* Cuts INSIDE the burst and PAST the preamble, so a detection exists to
     be held. A cut at a quarter of the burst is deliberately not here: at
     that point acquisition has not finished the dwell carrying the preamble,
     so `pending` is legitimately 0 and the burst is found from scratch on
     the second call. Holding is what this test is about.

     The last cut is the sharp one -- everything has arrived except the final
     sample, and the honest answer is still to hold rather than guess. */
  const size_t cuts[] = { at + burst_len / 2u, at + (3u * burst_len) / 4u,
                          at + burst_len - 1u };

  for (size_t c = 0; c < sizeof cuts / sizeof *cuts; c++)
    {
      dp_dsss_burst_receiver_state_t *s = make_rx ();
      DP_REQUIRE (s != NULL);
      uint8_t bits[4u * PAYLOAD];

      size_t n1
          = dp_dsss_burst_receiver_push (s, cap, cuts[c], bits, sizeof bits);
      DP_CHECK (n1 == 0); /* incomplete: emit nothing rather than guess */
      /* Through the ACCESSOR, not `s->cap->pending`. The field and the getter
         are different surfaces: Python reads the getter, and a getter
         hardwired to 0 passes every test in this file that reads the field
         directly. Verified by sabotage -- it did. */
      DP_CHECK (dp_dsss_burst_receiver_get_pending (s) == 1u);

      size_t n2 = dp_dsss_burst_receiver_push (
          s, cap + cuts[c], (sizeof cap / sizeof *cap) - cuts[c], bits,
          sizeof bits);
      /* the whole FRAME, from the second call */
      DP_CHECK (n2 == frame_syms ());
      DP_CHECK_MSG (frame_ok (bits),
                    "a burst split across two pushes still checks out");
      DP_CHECK (dp_dsss_burst_receiver_get_pending (s) == 0u);
      DP_CHECK (frame_ok (bits));
      for (size_t i = 0; i < PAYLOAD; i++)
        DP_CHECK (bits[SYNC_LEN + i] == payload_bits ()[i]);

      dp_dsss_burst_receiver_destroy (s);
    }
  return 0;
}

static int
test_push_max_out_scales_with_input (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);
  /* The bound scales with the input, because push() returns every burst the
     call completed. A constant payload_len would under-size the buffer the
     moment one call carried two bursts -- which is doppler#1008. */
  DP_CHECK (dp_dsss_burst_receiver_push_max_out (s, 1) >= PAYLOAD);
  DP_CHECK (dp_dsss_burst_receiver_push_max_out (s, 1u << 20)
            > dp_dsss_burst_receiver_push_max_out (s, 1));
  {
    size_t n = (1u << 20) / s->burst_len + 1u + s->cap->q_cap;
    DP_CHECK (dp_dsss_burst_receiver_push_max_out (s, 1u << 20)
              == n * frame_syms ());
  }
  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* reset() clears every read-back, and the PRECONDITION is asserted first --
 * otherwise the check passes against state that was already zero, which is
 * the vacuous-reset shape this campaign keeps finding (burst_demod's
 * finding `reset_called_no_either_language`).
 * The lifetime counters deliberately survive. */
static int
test_reset_clears_the_event_but_not_the_counters (void)
{
  dp_dsss_burst_receiver_state_t *s = make ();
  DP_REQUIRE (s != NULL);

  /* Stand in for a completed burst. Written directly because push() cannot
   * produce one yet; phase 3 replaces this with a real burst. */
  s->preamble_start   = 4096;
  s->doppler_hz_est   = 1234.5;
  s->demod_cn0_dbhz   = 12.0;
  s->cap->pending     = 2;
  s->n_bursts         = 7;
  s->cap->dropped     = 3;
  s->cap->samples_fed = 99999;

  DP_REQUIRE (s->preamble_start == 4096 && s->doppler_hz_est != 0.0);

  dp_dsss_burst_receiver_reset (s);

  DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (s) == 0);
  /* no burst, so nothing to check */
  DP_CHECK (dp_dsss_burst_receiver_get_doppler_hz_est (s) == 0.0);
  DP_CHECK (dp_dsss_burst_receiver_get_demod_cn0_dbhz (s) == 0.0);
  DP_CHECK (dp_dsss_burst_receiver_get_pending (s) == 0);
  DP_CHECK (s->cap->samples_fed == 0);

  /* Lifetime, on purpose: a reset that zeroed these could hide that the
   * receiver had already lost samples. */
  DP_CHECK (dp_dsss_burst_receiver_get_n_bursts (s) == 7);
  DP_CHECK (dp_dsss_burst_receiver_get_dropped (s) == 3);

  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* The state triplet, mid-stream. Split inside the preamble -- before the
 * frame has arrived -- so the restored receiver has to carry the retained
 * LOOK-BACK with it. A blob that omitted the history would still round-trip
 * on a fresh receiver and still fail here, which is why the split is placed
 * where the burst straddles it.
 *
 * state_bytes() is asserted equal across two differently-loaded receivers
 * first: it is a pure function of configuration by contract (jm's binding
 * compares an incoming blob's length against it), and a size that drifted
 * with the stream would make every other check here pass by coincidence. */
static int
test_state_resumes_mid_burst (void)
{
  const size_t AT = 5000, N_CAP = 40000, CUT = 5800;
  static float _Complex cap[40000];
  build_capture (cap, N_CAP, AT, 0.0, 0.02, 12345u);

  dp_dsss_burst_receiver_state_t *a = make_rx ();
  dp_dsss_burst_receiver_state_t *b = make_rx ();
  DP_REQUIRE (a != NULL && b != NULL);

  uint8_t out[MAX_FRAME];
  for (size_t off = 0; off < CUT; off += 777)
    {
      size_t n = (off + 777 <= CUT) ? 777 : (CUT - off);
      DP_CHECK (
          dp_dsss_burst_receiver_push (a, cap + off, n, out, frame_syms ())
          == 0);
    }

  /* Differently loaded, identical size -- the contract. */
  DP_CHECK (dp_dsss_burst_receiver_state_bytes (a)
            == dp_dsss_burst_receiver_state_bytes (b));

  size_t   nb   = dp_dsss_burst_receiver_state_bytes (a);
  uint8_t *blob = malloc (nb);
  DP_REQUIRE (blob != NULL);
  dp_dsss_burst_receiver_get_state (a, blob);
  DP_CHECK (dp_dsss_burst_receiver_set_state (b, blob) == DP_OK);

  size_t got = 0;
  for (size_t off = CUT; off < N_CAP && got == 0; off += 777)
    {
      size_t n = (off + 777 <= N_CAP) ? 777 : (N_CAP - off);
      got = dp_dsss_burst_receiver_push (b, cap + off, n, out, frame_syms ());
    }
  DP_CHECK (got == frame_syms ());
  DP_CHECK (frame_ok (out));
  DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (b) == AT);

  /* frame_valid is this instance's last verdict and is not in the blob, so
     a restore clears it rather than leave it beside read-backs from another
     stream (doppler#2642). a has decoded nothing, so its blob carries none. */
  DP_CHECK (dp_dsss_burst_receiver_get_frame_valid (b));
  DP_CHECK (dp_dsss_burst_receiver_set_state (b, blob) == DP_OK);
  DP_CHECK (!dp_dsss_burst_receiver_get_frame_valid (b));

  /* Envelope reject: clobber the magic and the restore must refuse, not
     reinterpret. Same length, so only the header can catch it. */
  blob[0] = (uint8_t)(blob[0] ^ 0xFFu);
  DP_CHECK (dp_dsss_burst_receiver_set_state (b, blob) == DP_ERR_INVALID);

  free (blob);
  dp_dsss_burst_receiver_destroy (a);
  dp_dsss_burst_receiver_destroy (b);
  return 0;
}

/* destroy(NULL) is a no-op: the create() failure path calls it on a
 * partially built object, so this is the guard that makes `goto fail` safe
 * rather than a double-free waiting for an allocation to fail. */
/**
 * The spans a caller places bursts by are forwarded from the capture.
 *
 * `min_gap` in particular: the receiver holds no copy of it, because the
 * capture derives it and a mirror is a second value to keep in step. What
 * this asserts is that the forwarding is real -- reading it here gives the
 * child's number, and the derivation behind that number is pinned in
 * test_burst_capture_core.c.
 */
static int
test_the_spans_forward_from_the_capture (void)
{
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);
  DP_CHECK (dp_dsss_burst_receiver_get_min_gap (s)
            == dp_burst_capture_get_min_gap (s->cap));
  DP_CHECK (dp_dsss_burst_receiver_get_refine_span (s) == s->cap->refine_span);
  DP_CHECK (dp_dsss_burst_receiver_get_retain_span (s) == s->cap->retain_span);
  /* And the gap is the one a caller must leave: derived, non-zero here, and
     bigger than the reach-minus-burst formula it replaced (doppler#1172). */
  DP_CHECK (dp_dsss_burst_receiver_get_min_gap (s) > 0);
  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

static int
test_destroy_null_is_safe (void)
{
  dp_dsss_burst_receiver_destroy (NULL);
  DP_CHECK (1);
  return 0;
}

/**
 * A window that FAILED its frame check gives its span back, and the burst it
 * hid comes out (doppler#1181).
 *
 * A decoy -- a bare preamble at 0.35 amplitude, no frame -- 2100 samples
 * ahead of a real burst. Its window completes at AT + 348; the real
 * preamble's first detecting frame ends at 9424. Pushing across a boundary
 * between the two (9400) emits the decoy BEFORE the real burst's hit
 * arrives, so the hit lands in a span the capture already owns. This
 * receiver's rule is that only a DECODED burst owns a span (§10.3,
 * doppler#1004); the capture underneath owns it on emission, and the CRC is
 * the verdict only this object can give. One push over the whole scene never
 * shows this: the two hits meet in the claim rule and the stronger wins.
 */
static int
test_a_failed_frame_gives_its_span_back (void)
{
  const size_t AT = 9000u, LEAD = 2100u, CUT = 9400u;
  static float _Complex cap[40000];
  build_capture (cap, 40000, AT, 0.0, 0.02, 7u);
  {
    static float _Complex burst[1 << 15];
    build_burst (burst, 0.0);
    for (size_t i = 0; i < REPS * ACQ_SF * SPC; i++)
      cap[AT - LEAD + i] += 0.35f * burst[i];
  }

  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);
  /* The grid this scene is timed for: one frame = the whole preamble. The
     sizer picks from the burst's alignment (doppler#1498) and may choose
     shallower; this test is about the span a failed frame gives back, not the
     sizer. */
  DP_REQUIRE (dp_burst_capture_configure_search_raw (s->cap, REPS, 1) == 0);
  uint8_t out[4 * MAX_FRAME];

  /* The decoy's window: demodulated, and its frame fails. */
  size_t n = dp_dsss_burst_receiver_push (s, cap, CUT, out, 4 * frame_syms ());
  DP_CHECK (n == frame_syms ());
  DP_CHECK (!dp_dsss_burst_receiver_get_frame_valid (s));
  DP_CHECK (!frame_ok (out));
  {
    dp_dsss_br_event_t ev[4];
    DP_REQUIRE (dp_dsss_burst_receiver_events (s, 0, ev, 4u) == 1u);
    DP_CHECK (ev[0].frame_valid == 0);
    DP_CHECK (ev[0].preamble_start == AT - LEAD);
  }

  /* ...and because it failed, the real burst behind it is still found. */
  n = dp_dsss_burst_receiver_push (s, cap + CUT, 40000 - CUT, out,
                                   4 * frame_syms ());
  DP_CHECK (n == frame_syms ());
  DP_CHECK (dp_dsss_burst_receiver_get_frame_valid (s));
  DP_CHECK (frame_ok (out));
  DP_CHECK (dp_dsss_burst_receiver_get_preamble_start (s) == AT);
  {
    dp_dsss_br_event_t ev[4];
    DP_REQUIRE (dp_dsss_burst_receiver_events (s, 0, ev, 4u) == 1u);
    DP_CHECK (ev[0].frame_valid == 1);
  }
  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* A window the demodulator refuses is an event with nothing behind it: not
 * valid, no soft bits, and not counted as demodulated (doppler#4225). The one
 * before it decoded, so what it left behind would show here.
 *
 * No capture this receiver cuts is refused by its own demodulator, so the
 * refusal is made: the demodulator is told to want one symbol more than the
 * window holds. */
static int
test_a_refused_window_is_not_a_burst (void)
{
  const size_t AT = 5000, N_CAP = 40000;
  static float _Complex cap[40000];
  build_capture (cap, N_CAP, AT, 0.0, 0.02, 12345u);
  dp_dsss_burst_receiver_state_t *s = make_rx ();
  DP_REQUIRE (s != NULL);
  static uint8_t out[4 * MAX_FRAME];
  static float   llr[4 * MAX_FRAME];
  const size_t   room = 4 * frame_syms ();
  /* in blocks, and no further than the burst: noise behind it can cut
     windows of its own */
  size_t got = 0;
  for (size_t off = 0; off + 777 <= N_CAP && got == 0; off += 777)
    got = dp_dsss_burst_receiver_push (s, cap + off, 777, out, room);
  DP_CHECK (got == frame_syms ());
  DP_CHECK (dp_dsss_burst_receiver_get_frame_valid (s));
  DP_CHECK (dp_dsss_burst_receiver_llrs (s, 0, llr, room) == frame_syms ());
  DP_CHECK (dp_dsss_burst_receiver_get_n_bursts (s) == 1);

  s->demod->frame_syms += 1;
  DP_CHECK (dp_dsss_burst_receiver_push (s, cap, N_CAP, out, room) == 0);
  dp_dsss_br_event_t ev[4];
  const size_t       ne = dp_dsss_burst_receiver_events (s, 0, ev, 4u);
  DP_CHECK_MSG (ne >= 1u, "the window was cut, so there is an event");
  for (size_t i = 0; i < ne; i++)
    DP_CHECK_MSG (!ev[i].frame_valid, "not valid on the last burst's bits");
  DP_CHECK_MSG (dp_dsss_burst_receiver_llrs (s, 0, llr, room) == 0,
                "no soft bits for a window that gave none");
  DP_CHECK_MSG (dp_dsss_burst_receiver_get_n_bursts (s) == 1,
                "n_bursts counts bursts demodulated, not windows cut");
  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/* Two bursts min_gap apart, one shifted @p hz, starting at @p lead. Returns
 * how many of the two decode at their own start. */
static int
two_bursts_decode (const dp_wfm_frame_desc_t *d, double hz, double carrier,
                   size_t lead)
{
  const double                    fs  = 1.0e6 * SPC;
  const char                     *why = NULL;
  dp_dsss_burst_receiver_state_t *s   = dp_dsss_burst_receiver_create_desc (
      acq_code (), ACQ_SF, data_code (), DATA_SF, d, REPS, SPC, 1.0e6, 55.0,
      0.0, 1e-3, 0.9, carrier, 0.0, 10, &why);
  MUST (s != NULL);

  static uint8_t chips[1 << 14];
  const size_t   nc
      = dp_wfm_dsss_desc_chips (d, NULL, acq_code (), ACQ_SF, REPS,
                                data_code (), DATA_SF, chips, sizeof chips);
  MUST (nc > 0 && nc <= sizeof chips);
  const double rate = (1.0 + hz / carrier) / SPC; /* chips a sample */
  const size_t len  = (size_t)ceil ((double)nc / rate);
  DP_CHECK_MSG (s->burst_len == nc * SPC, "the nominal burst");
  DP_CHECK_MSG (len <= s->window_len && len >= s->shortest_len,
                "the burst is inside the lengths the receiver allows for");
  if (hz < 0.0)
    DP_CHECK_MSG (len > s->burst_len + SPC,
                  "and longer than nominal by more than a chip");

  const size_t gap   = dp_dsss_burst_receiver_get_min_gap (s);
  const size_t at[2] = { lead, lead + len + gap };
  const size_t n
      = at[1] + len + dp_dsss_burst_receiver_get_retain_span (s) + 4096;
  float _Complex *cap = malloc (n * sizeof *cap);
  MUST (cap != NULL);
  uint32_t st = 77u;
  for (size_t i = 0; i < n; i++)
    {
      float re = (float)(0.02 * dp_gauss (&st));
      float im = (float)(0.02 * dp_gauss (&st));
      cap[i]   = re + im * I;
    }
  for (size_t b = 0; b < 2; b++)
    for (size_t i = 0; i < len; i++)
      {
        const size_t c  = (size_t)(((double)i + 0.5) * rate);
        const double ph = 2.0 * M_PI * hz / fs * (double)i;
        if (c < nc)
          cap[at[b] + i]
              += csign (chips[c]) * ((float)cos (ph) + (float)sin (ph) * I);
      }

  const size_t room = dp_dsss_burst_receiver_push_max_out (s, n);
  uint8_t     *out  = malloc (room);
  MUST (out != NULL);
  const size_t       got = dp_dsss_burst_receiver_push (s, cap, n, out, room);
  dp_dsss_br_event_t ev[16];
  const size_t       ne = dp_dsss_burst_receiver_events (s, 0, ev, 16u);
  DP_CHECK_MSG (got == ne * desc_syms (d), "a row for every event");
  int found = 0;
  for (size_t e = 0; e < ne; e++)
    if (ev[e].frame_valid
        && (ev[e].preamble_start == at[0] || ev[e].preamble_start == at[1]))
      found++;
  free (out);
  free (cap);
  dp_dsss_burst_receiver_destroy (s);
  return found;
}

/* Bursts from both ends of the Doppler range decode, spaced by min_gap
 * (doppler#4225).
 *
 * The chip clock runs with the carrier, so a receding burst is longer than
 * its nominal length: the window has to hold all of it. The carrier here is
 * low, so that the range is several samples of a burst and not a small part
 * of one.
 *
 * The short frame fails with a window of burst_len. The long one also fails
 * with the capture's own min_gap, which is 0 for it: the second burst then
 * starts inside the first one's window. It is taken to +0.6 of the range and
 * not +0.9, because at the very edge the gap left over is again next to 0,
 * and the capture's min_gap of 0 loses bursts at some start offsets with no
 * Doppler and no carrier too (doppler#1530). */
static int
test_both_ends_of_the_doppler_range (void)
{
  const double   carrier = 5.0e6;
  const double   range   = 1.0e6 / (2.0 * ACQ_SF); /* the native half-range */
  static uint8_t lng[1000];
  for (size_t i = 0; i < sizeof lng; i++)
    lng[i] = (uint8_t)((i * 2654435761u >> 13) & 1u);
  const dp_wfm_seq_t sync
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_word (), .len = SYNC_LEN };
  const dp_wfm_seq_t pay
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = lng, .len = sizeof lng };
  dp_wfm_frame_desc_t d[2];
  frame_desc (&d[0]);
  MUST (dp_wfm_frame_fixed (&d[1], NULL, 0, &sync, &pay, 1) == 0);

  /* A tenth inside the range: its edge is the acquisition's own matter. */
  static const double part[2][2] = { { -0.9, 0.9 }, { -0.9, 0.6 } };
  for (int k = 0; k < 2; k++)
    for (int q = 0; q < 2; q++)
      for (size_t lead = 5000; lead < 5000 + ACQ_SF * SPC; lead += 31)
        {
          const double hz    = part[k][q] * range;
          const int    found = two_bursts_decode (&d[k], hz, carrier, lead);
          if (found != 2)
            printf ("  frame %d, %+.0f Hz, from %zu: %d of 2 bursts\n", k, hz,
                    lead, found);
          DP_CHECK_MSG (found == 2, "both bursts decode, min_gap apart");
        }

  /* A carrier inside its own Doppler range is no carrier, and a negative one
     is a mistake, not "none given". */
  static const double bad[] = { 1.0, -1.0, -5000.0 };
  for (int k = 0; k < 3; k++)
    {
      const char *why = NULL;
      DP_CHECK (dp_dsss_burst_receiver_create_desc (
                    acq_code (), ACQ_SF, data_code (), DATA_SF, &d[0], REPS,
                    SPC, 1.0e6, 55.0, 0.0, 1e-3, 0.9, bad[k] * range, 0.0, 10,
                    &why)
                == NULL);
      DP_CHECK_MSG (why && strstr (why, "carrier_hz"),
                    "and the reason names it");
    }
  return 0;
}

/* max_rate is the one statement of the Doppler rate this receiver expects
 * (doppler#1490): the demod searches +/- max_rate cycles/sample^2, and the
 * acquisition bounds its coherent depth by the same rate in Hz/s,
 * max_rate * fs^2. 0 leaves both unbounded, as before. */
static int
test_max_rate_bounds_the_acquisition (void)
{
  const double fs = 1.0e6 * (double)SPC;
  const double r  = 1.0e-7; /* cycles/sample^2: 1.6 MHz/s at 4 MS/s */
  dp_dsss_burst_receiver_state_t *rx = make_rx_p (1e-3, r);
  dp_dsss_burst_receiver_state_t *r0 = make_rx ();
  DP_REQUIRE (rx != NULL && r0 != NULL);
  DP_CHECK (fabs (dp_burst_capture_get_doppler_rate (rx->cap) - r * fs * fs)
            <= 1e-9 * r * fs * fs);
  DP_CHECK (dp_burst_capture_get_doppler_rate (r0->cap) == 0.0);
  dp_dsss_burst_receiver_destroy (rx);
  dp_dsss_burst_receiver_destroy (r0);
  return 0;
}

static int
crc_none_case (size_t payload, int crc)
{
  const size_t AT = 9000u, LEAD = 2100u, CUT = 9400u, N = 40000u;
  /* The frame is one description: the transmitter spreads it and the
     receiver is built from it, so its length is the layout's. */
  dp_wfm_frame_desc_t d;
  frame_desc_n (&d, payload, crc);
  const size_t fsyms = desc_syms (&d);
  static float _Complex cap[40000];
  static float _Complex burst[1 << 15];
  uint32_t st = 7u;
  for (size_t i = 0; i < N; i++)
    {
      float re = (float)(0.02 * dp_gauss (&st));
      float im = (float)(0.02 * dp_gauss (&st));
      cap[i]   = re + im * I;
    }
  size_t nb = burst_from_desc (burst, &d, 0.0);
  for (size_t i = 0; i < nb; i++)
    cap[AT + i] += burst[i];
  for (size_t i = 0; i < REPS * ACQ_SF * SPC; i++)
    cap[AT - LEAD + i] += 0.35f * burst[i];

  dp_dsss_burst_receiver_state_t *s = rx_from_desc (&d, 1e-3, 0.0);
  DP_REQUIRE (s != NULL);
  DP_CHECK_MSG (s->frame_syms == fsyms,
                "the receiver's frame is the description's layout");
  DP_REQUIRE (dp_burst_capture_configure_search_raw (s->cap, REPS, 1) == 0);
  uint8_t            out[4 * MAX_FRAME];
  dp_dsss_br_event_t ev[4];

  /* The decoy: demodulated, not valid, given back. */
  DP_CHECK (dp_dsss_burst_receiver_push (s, cap, CUT, out, sizeof out)
            == fsyms);
  DP_REQUIRE (dp_dsss_burst_receiver_events (s, 0, ev, 4u) == 1u);
  DP_CHECK (ev[0].preamble_start == AT - LEAD);
  DP_CHECK (ev[0].frame_valid == 0);

  /* The burst behind it is found, and its bits are the transmitter's. */
  DP_CHECK (
      dp_dsss_burst_receiver_push (s, cap + CUT, N - CUT, out, sizeof out)
      == fsyms);
  DP_REQUIRE (dp_dsss_burst_receiver_events (s, 0, ev, 4u) == 1u);
  DP_CHECK (ev[0].preamble_start == AT);
  DP_CHECK (memcmp (out, sync_word (), SYNC_LEN) == 0);
  DP_CHECK (memcmp (out + SYNC_LEN, payload_bits (), payload) == 0);

  /* The verdict, and the span it decides. suppress_until is the stream
     position below which the capture takes a detection for this burst's
     own payload; a released window leaves it short of the burst. */
  DP_CHECK (ev[0].frame_valid == (crc ? 1 : 0));
  DP_CHECK (dp_dsss_burst_receiver_get_frame_valid (s) == (crc != 0));
  if (crc)
    DP_CHECK (s->cap->suppress_until >= AT + s->burst_len);
  else
    DP_CHECK (s->cap->suppress_until < AT);

  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

/**
 * A frame with NO CRC is never valid, so it never owns its span -- and its
 * bits are still delivered (doppler#1769).
 *
 * This receiver knows a frame by its description alone. That the frame ends
 * in a CRC-16 is the one framing fact it assumes, because `frame_valid`
 * decides span ownership (#1181). Told a `sync | payload` frame, it cannot
 * know the trailer is absent: `frame_valid` reads the payload's last 16 bits
 * as a CRC or, below `sync_len + 16` symbols, has none to read. Decision D3
 * of docs/design/rx-frame-description.md keeps that: no CRC is NOT valid,
 * and the window is released. "Valid on demodulation", the rule before
 * #1181, is the one it rejected.
 *
 * Measured on the #1181 scene (the 0.35-amplitude decoy 2100 samples ahead,
 * pushed across the cut between them) at two lengths: a 32-bit payload (16
 * of whose bits are misread as a CRC) and an 8-bit one (too short for a
 * trailer). Each window is demodulated, its payload is bit-exact,
 * `frame_valid` is 0 and it is given back. The decoy does not cost the
 * burst, and the burst does not own its span either. The CRC-16 twin of the
 * same burst is the control that makes the last claim non-vacuous: it DOES
 * own its span.
 */
static int
test_a_frame_with_no_crc_is_not_valid (void)
{
  if (crc_none_case (PAYLOAD, 1)) /* control: owns its span */
    return 1;
  if (crc_none_case (PAYLOAD, 0)) /* 16 bits misread as CRC */
    return 1;
  return crc_none_case (8u, 0); /* below sync_len + 16 */
}

/* ── the verdict is the frame's own check (#4226) ────────────────────────
 *
 * One clean burst of each kind of frame, with @p flips of its payload bytes
 * inverted on the way. Every stage is undone before the frame is judged, so a
 * CRC under a randomizer passes and a repaired codeword counts as good; a
 * frame that nothing checks is still not valid. The verdict decides who owns
 * the span, so a good burst keeps it and any other gives it back. The bits
 * push() returns are the ones received, errors included. */
enum
{
  F_CRC  = 1,
  F_RS   = 2,
  F_BCH  = 4,
  F_RAND = 8
};

static int
verdict_case (unsigned kind, unsigned flips, const dp_dsss_br_event_t *want)
{
  enum
  {
    AT    = 5000,
    N     = 160000,
    BITS  = 223 * 8,
    WIRE  = 255 * 8 + 64,
    CHIPS = WIRE * DATA_SF + REPS * ACQ_SF
  };
  static uint8_t bits[BITS], sent[WIRE], chips[CHIPS], out[WIRE];
  static float _Complex cap[N];
  size_t n_pay = PAYLOAD;
  if (kind & F_RS)
    n_pay = BITS - (kind & F_CRC ? DP_WFM_FRAME_CRC_BITS : 0u);
  if (kind & F_BCH)
    n_pay = 56u;
  dp_pn_state_t *pn = dp_pn_create (dp_pn_mls_poly (11), 1u, 11u, 0);
  dp_pn_generate (pn, n_pay, bits, BITS);
  dp_pn_destroy (pn);

  dp_wfm_frame_desc_t d = { 0 };
  const dp_wfm_seq_t  sync
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_word (), .len = SYNC_LEN };
  const dp_wfm_seq_t pay
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = n_pay };
  const char *last = "payload";
  int         k;
  MUST (dp_wfm_frame_add_field (&d, "sync", &sync, 1) == 0);
  MUST (dp_wfm_frame_add_field (&d, last, &pay, 1) == 1);
  if (kind & F_CRC)
    {
      last = "crc";
      MUST (dp_wfm_frame_add_derived (&d, last, DP_WFM_FRAME_CRC_BITS) >= 0);
      MUST (dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_CRC16, "payload", last)
            >= 0);
    }
  if (kind & F_RS)
    {
      last = "parity";
      MUST (dp_wfm_frame_add_derived (&d, last, 32u * 8u) >= 0);
      k = dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RS, "payload", last);
      MUST (k >= 0);
      d.stage[k].depth = 1u;
    }
  if (kind & F_BCH)
    {
      last = "check";
      MUST (dp_wfm_frame_add_derived (&d, last, 8u) >= 0);
      MUST (dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_BCH, "payload", last)
            >= 0);
    }
  if (kind & F_RAND)
    {
      k = dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RANDOMISE, "payload", last);
      MUST (k >= 0);
      d.stage[k].depth = 1u;
    }

  dp_wfm_frame_ops_t ops;
  dp_ccsds_tc_frame_ops (&ops, 1);
  const size_t fsyms = dp_wfm_frame_assemble (&d, &ops, sent, sizeof sent);
  const size_t nc
      = dp_wfm_dsss_desc_chips (&d, &ops, acq_code (), ACQ_SF, REPS,
                                data_code (), DATA_SF, chips, sizeof chips);
  DP_REQUIRE (fsyms > 0 && nc > 0);
  /* A flipped bit is a whole symbol inverted: every chip of it. */
  for (unsigned f = 0; f < flips; f++)
    {
      const size_t at = SYNC_LEN + 8u * f;
      sent[at] ^= 1u;
      for (size_t c = 0; c < DATA_SF; c++)
        chips[REPS * ACQ_SF + at * DATA_SF + c] ^= 1u;
    }
  uint32_t st = 4226u;
  for (size_t i = 0; i < N; i++)
    {
      float re = (float)(0.02 * dp_gauss (&st));
      float im = (float)(0.02 * dp_gauss (&st));
      cap[i]   = re + im * I;
    }
  for (size_t i = 0; i < nc * SPC; i++)
    cap[AT + i] += csign (chips[i / SPC]);

  dp_dsss_burst_receiver_state_t *s = rx_from_desc (&d, 1e-3, 0.0);
  DP_REQUIRE (s != NULL);
  /* As far as the burst's window: noise behind it can cut others. */
  const size_t end = AT + dp_dsss_burst_receiver_get_retain_span (s);
  DP_REQUIRE (end <= N);
  size_t got = 0;
  for (size_t off = 0; off < end && got == 0; off += 777)
    got = dp_dsss_burst_receiver_push (s, cap + off, 777, out, sizeof out);
  DP_CHECK (got == fsyms);
  DP_CHECK_MSG (memcmp (out, sent, fsyms) == 0,
                "push() returns the frame as received");
  dp_dsss_br_event_t ev[4];
  DP_REQUIRE (dp_dsss_burst_receiver_events (s, 0, ev, 4u) == 1u);
  DP_CHECK (ev[0].preamble_start == AT);
  DP_CHECK (ev[0].frame_valid == want->frame_valid);
  DP_CHECK (dp_dsss_burst_receiver_get_frame_valid (s)
            == (want->frame_valid != 0));
  DP_CHECK (ev[0].checked == want->checked);
  DP_CHECK (ev[0].units == want->units);
  DP_CHECK (ev[0].ok == want->ok);
  DP_CHECK (ev[0].corrected == want->corrected);
  DP_CHECK (ev[0].symbols == want->symbols);
  DP_CHECK_MSG ((s->cap->suppress_until >= AT + s->burst_len)
                    == (want->frame_valid != 0),
                "a valid burst owns its span, and no other does");
  dp_dsss_burst_receiver_destroy (s);
  return 0;
}

static int
test_the_verdict_is_the_frames_own_check (void)
{
  static const struct
  {
    unsigned           kind, flips;
    dp_dsss_br_event_t want;
  } T[] = {
#define WANT(v, c, u, o, r, y)                                                \
  {                                                                           \
    .frame_valid = v, .checked = c, .units = u, .ok = o, .corrected = r,      \
    .symbols = y                                                              \
  }
    { F_CRC, 0, WANT (1, 1, 1, 1, 0, 0) },
    { F_CRC, 1, WANT (0, 1, 1, 0, 0, 0) },
    { F_CRC | F_RAND, 0, WANT (1, 2, 1, 1, 0, 0) },
    { F_CRC | F_RAND, 1, WANT (0, 2, 1, 0, 0, 0) },
    { F_CRC | F_RS, 7, WANT (1, 2, 2, 2, 1, 7) },
    { F_CRC | F_RS | F_RAND, 7, WANT (1, 3, 2, 2, 1, 7) },
    { F_RS, 0, WANT (1, 1, 1, 1, 0, 0) },
    { F_RS, 16, WANT (1, 1, 1, 1, 1, 16) }, /* all it can repair */
    { F_RS, 17, WANT (0, 1, 1, 0, 0, 0) },
    { F_CRC | F_RS, 17, WANT (0, 2, 2, 0, 0, 0) },
    { F_BCH, 1, WANT (1, 1, 1, 1, 1, 1) },
    { F_RAND, 0, WANT (0, 1, 0, 0, 0, 0) }, /* undone, finds nothing */
    { 0, 0, WANT (0, 0, 0, 0, 0, 0) },
#undef WANT
  };
  for (size_t i = 0; i < sizeof T / sizeof *T; i++)
    if (verdict_case (T[i].kind, T[i].flips, &T[i].want))
      return 1;
  return 0;
}

/* ── one frame, two spellings of its description (#1620) ─────────────────
 *
 * What the receiver is told is a frame, not the way the description was
 * written down. The standard frame is spelled once with its payload as one
 * field (dp_wfm_frame_fixed) and once with the payload split in two fields
 * under the same CRC-16 stage; they lay out identically, so the same
 * stimulus through a receiver built from either must be identical in
 * everything a caller can read -- the bits push() returns, the events
 * (frame_valid among them), the soft bits, the read-backs and the state
 * blob -- over a clean burst, a burst under residual Doppler, and a capture
 * of several. (An all-literal spelling is NOT equivalent, by design: with no
 * CRC stage there is no verdict to give, so frame_valid is 0.) */
static int
same_receivers (const float _Complex *cap, size_t n_cap)
{
  dp_wfm_frame_desc_t da, db = { 0 };
  frame_desc (&da);
  const size_t       half = PAYLOAD / 2u;
  const dp_wfm_seq_t sync
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_word (), .len = SYNC_LEN };
  const dp_wfm_seq_t p0
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = payload_bits (), .len = half };
  const dp_wfm_seq_t p1 = { .kind = DP_WFM_SEQ_LITERAL,
                            .bits = payload_bits () + half,
                            .len  = PAYLOAD - half };
  MUST (dp_wfm_frame_add_field (&db, "sync", &sync, 1) == 0);
  MUST (dp_wfm_frame_add_field (&db, "head", &p0, 1) == 1);
  MUST (dp_wfm_frame_add_field (&db, "tail", &p1, 1) == 2);
  MUST (dp_wfm_frame_add_derived (&db, "crc", DP_WFM_FRAME_CRC_BITS) == 3);
  MUST (dp_wfm_frame_add_stage (&db, DP_WFM_STAGE_CRC16, "head", "crc") >= 0);
  MUST (desc_syms (&da) == desc_syms (&db));
  dp_dsss_burst_receiver_state_t *a = rx_from_desc (&da, 1e-3, 0.0);
  dp_dsss_burst_receiver_state_t *b = rx_from_desc (&db, 1e-3, 0.0);
  DP_REQUIRE (a != NULL && b != NULL);

  const size_t BLK = 5000u;
  for (size_t at = 0; at < n_cap; at += BLK)
    {
      const size_t len = n_cap - at < BLK ? n_cap - at : BLK;
      const size_t m   = dp_dsss_burst_receiver_push_max_out (a, len);
      DP_REQUIRE (dp_dsss_burst_receiver_push_max_out (b, len) == m);
      uint8_t *oa = calloc (m ? m : 1, 1), *ob = calloc (m ? m : 1, 1);
      DP_REQUIRE (oa && ob);
      const size_t ga = dp_dsss_burst_receiver_push (a, cap + at, len, oa, m);
      const size_t gb = dp_dsss_burst_receiver_push (b, cap + at, len, ob, m);
      DP_CHECK_MSG (ga == gb && memcmp (oa, ob, ga) == 0,
                    "the bits push() returns are identical");

      const size_t ne = dp_dsss_burst_receiver_events_max_out (a);
      DP_REQUIRE (dp_dsss_burst_receiver_events_max_out (b) == ne);
      if (ne)
        {
          dp_dsss_br_event_t *ea = calloc (ne, sizeof *ea);
          dp_dsss_br_event_t *eb = calloc (ne, sizeof *eb);
          DP_REQUIRE (ea && eb);
          DP_REQUIRE (dp_dsss_burst_receiver_events (a, ne, ea, ne) == ne);
          DP_REQUIRE (dp_dsss_burst_receiver_events (b, ne, eb, ne) == ne);
          DP_CHECK_MSG (memcmp (ea, eb, ne * sizeof *ea) == 0,
                        "the events, frame_valid included, are identical");
          free (ea);
          free (eb);
        }
      const size_t nl = dp_dsss_burst_receiver_llrs_max_out (a, 0);
      DP_REQUIRE (dp_dsss_burst_receiver_llrs_max_out (b, 0) == nl);
      if (nl)
        {
          float *la = calloc (nl, sizeof *la), *lb = calloc (nl, sizeof *lb);
          DP_REQUIRE (la && lb);
          const size_t xa = dp_dsss_burst_receiver_llrs (a, 0, la, nl);
          const size_t xb = dp_dsss_burst_receiver_llrs (b, 0, lb, nl);
          DP_CHECK_MSG (xa == xb && memcmp (la, lb, xa * sizeof *la) == 0,
                        "the soft bits are identical");
          free (la);
          free (lb);
        }
      free (oa);
      free (ob);
    }
  DP_CHECK (dp_dsss_burst_receiver_get_n_bursts (a)
            == dp_dsss_burst_receiver_get_n_bursts (b));
  /* Not vacuous: identical NOTHING would pass every comparison above. */
  DP_CHECK_MSG (dp_dsss_burst_receiver_get_n_bursts (a) >= 1u,
                "the stimulus really is decoded, so identity means something");
  DP_CHECK (dp_dsss_burst_receiver_get_est_freq_hz (a)
            == dp_dsss_burst_receiver_get_est_freq_hz (b));
  DP_CHECK (dp_dsss_burst_receiver_get_dropped (a)
            == dp_dsss_burst_receiver_get_dropped (b));
  DP_CHECK (a->burst_len == b->burst_len && a->frame_syms == b->frame_syms);
  DP_CHECK (a->demod->sync_len == b->demod->sync_len); /* from field 0 */

  const size_t nb = dp_dsss_burst_receiver_state_bytes (a);
  DP_REQUIRE (dp_dsss_burst_receiver_state_bytes (b) == nb);
  void *ba = malloc (nb), *bb = malloc (nb);
  DP_REQUIRE (ba && bb);
  dp_dsss_burst_receiver_get_state (a, ba);
  dp_dsss_burst_receiver_get_state (b, bb);
  DP_CHECK_MSG (memcmp (ba, bb, nb) == 0, "the state blobs are identical");
  free (ba);
  free (bb);
  dp_dsss_burst_receiver_destroy (a);
  dp_dsss_burst_receiver_destroy (b);
  return 0;
}

static int
test_one_frame_two_spellings_of_its_description (void)
{
  static float _Complex cap[50000];

  build_capture (cap, 40000, 5000, 0.0, 0.02, 12345u);
  if (same_receivers (cap, 40000))
    return 1;

  build_capture (cap, 40000, 5000, 0.0004, 0.02,
                 12345u); /* residual Doppler */
  if (same_receivers (cap, 40000))
    return 1;

  const size_t at[3] = { 3000u, 14000u, 26000u };
  build_capture_multi (cap, 50000, at, 3u, 0.02, 777u);
  return same_receivers (cap, 50000);
}

/* Build with every argument valid except an extreme spc (and, for the
 * power-of-two cases, a 1024-chip acquisition code); return 1 iff the
 * receiver is refused with a `why` containing `want`. */
static int
refused_for_spc (const uint8_t *acq, size_t acq_len, size_t reps, size_t spc,
                 const char *want)
{
  dp_wfm_frame_desc_t d;
  frame_desc (&d);
  const char                     *why = NULL;
  dp_dsss_burst_receiver_state_t *r   = dp_dsss_burst_receiver_create_desc (
      acq, acq_len, data_code (), DATA_SF, &d, reps, spc, 1.0e6, 55.0, 0.0,
      1e-3, 0.9, 0.0, 0.0, 10, &why);
  const int ok = r == NULL && why && strstr (why, want);
  if (!ok)
    DP_TEST_ERR ("spc %zu: why = %s\n", spc, why ? why : "(null)");
  dp_dsss_burst_receiver_destroy (r);
  return ok;
}

/* The positive control for refused_for_spc: the same acquisition code and
 * reps at a sane spc build a receiver, so a refusal at an extreme spc is the
 * size check's and not some other argument's. Returns 1 iff it builds. */
static int
builds_at_spc (const uint8_t *acq, size_t acq_len, size_t reps, size_t spc)
{
  dp_wfm_frame_desc_t d;
  frame_desc (&d);
  const char                     *why = NULL;
  dp_dsss_burst_receiver_state_t *r   = dp_dsss_burst_receiver_create_desc (
      acq, acq_len, data_code (), DATA_SF, &d, reps, spc, 1.0e6, 55.0, 0.0,
      1e-3, 0.9, 0.0, 0.0, 10, &why);
  if (!r)
    DP_TEST_ERR ("spc %zu: refused: %s\n", spc, why ? why : "(null)");
  const int ok = r != NULL;
  dp_dsss_burst_receiver_destroy (r);
  return ok;
}

/* An spc whose sample counts cannot be held is refused, never built short.
 * The counts are products of the caller's arguments, so each one that can
 * wrap is checked before it sizes anything:
 *
 *  - one code period, acq_code_len * spc: past SIZE_MAX it used to wrap to
 *    a small count -- to exactly 0 when acq_code_len is a power of two --
 *    and the preamble and code_period were built that short;
 *  - one burst, (reps * acq_code_len + frame_syms * data_code_len) * spc,
 *    which wraps for an spc whose code period still fits;
 *  - the preamble's BYTE size, which overflows while its sample count fits:
 *    a 1024-chip code held once, so the burst fits too. */
static int
test_refuses_an_spc_too_large_to_hold (void)
{
  static uint8_t long_code[1024];
  for (size_t i = 0; i < sizeof long_code; i++)
    long_code[i] = acq_code ()[i % ACQ_SF];
  const size_t lc = sizeof long_code;

  /* The premise: each argument set below builds at the suite's spc, so the
     only thing wrong with it there is the spc. */
  DP_REQUIRE (builds_at_spc (acq_code (), ACQ_SF, REPS, SPC));
  DP_REQUIRE (builds_at_spc (long_code, lc, REPS, SPC));
  DP_REQUIRE (builds_at_spc (long_code, lc, 1u, SPC));

  DP_CHECK (refused_for_spc (acq_code (), ACQ_SF, REPS, SIZE_MAX / ACQ_SF + 1u,
                             "one code period"));
  DP_CHECK (refused_for_spc (long_code, lc, REPS, SIZE_MAX / lc + 1u,
                             "one code period"));
  DP_CHECK (refused_for_spc (acq_code (), ACQ_SF, REPS, SIZE_MAX / ACQ_SF,
                             "one burst"));
  DP_CHECK (refused_for_spc (long_code, lc, 1u,
                             SIZE_MAX / sizeof (float _Complex) / lc + 1u,
                             "does not fit in memory"));
  return 0;
}

/* A refused description is a NULL receiver whose `why` names the fix, and
 * the bad-parameter refusal speaks through the same channel.
 *
 * Each refusal is a way the description fails to say where the sync word is
 * (the cases test_wfm_frame.c's test_desc_rx builds): empty, a data field or
 * a derived field first, field 0 named "preamble", a stage covering field 0,
 * and an emitting (conv) stage. They replace the old "wrong sync / wrong
 * frame_syms argument" refusals: there is no such number to get wrong. */
static int
test_a_refused_description_names_its_fix (void)
{
  const dp_wfm_seq_t sync
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_word (), .len = SYNC_LEN };
  const dp_wfm_seq_t data = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
  const dp_wfm_seq_t pre
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_word (), .len = SYNC_LEN };

  struct
  {
    const char         *what;
    const char         *needle;
    dp_wfm_frame_desc_t d;
  } bad[6];
  size_t nb = 0;

  memset (&bad[nb], 0, sizeof bad[nb]);
  bad[nb].what     = "an empty description";
  bad[nb++].needle = "does not lay out";

  bad[nb].what   = "a data field as field 0: nothing to correlate against";
  bad[nb].needle = "sync word";
  DP_REQUIRE (dp_wfm_frame_fixed (&bad[nb++].d, NULL, 0, NULL, &data, 1) == 0);

  memset (&bad[nb], 0, sizeof bad[nb]);
  bad[nb].what   = "a derived field as field 0";
  bad[nb].needle = "field 0 is the";
  DP_REQUIRE (dp_wfm_frame_add_derived (&bad[nb].d, "crc", 16) == 0);
  DP_REQUIRE (dp_wfm_frame_add_field (&bad[nb].d, "payload", &sync, 1) == 1);
  DP_REQUIRE (
      dp_wfm_frame_add_stage (&bad[nb].d, DP_WFM_STAGE_CRC16, "crc", "crc")
      >= 0);
  nb++;

  bad[nb].what   = "a field 0 named preamble";
  bad[nb].needle = "preamble";
  DP_REQUIRE (dp_wfm_frame_fixed (&bad[nb++].d, &pre, 2, &sync, &data, 1)
              == 0);

  memset (&bad[nb], 0, sizeof bad[nb]);
  bad[nb].what   = "a stage covering the sync word";
  bad[nb].needle = "covers";
  DP_REQUIRE (dp_wfm_frame_add_field (&bad[nb].d, "sync", &sync, 1) == 0);
  DP_REQUIRE (dp_wfm_frame_add_field (&bad[nb].d, "payload", &sync, 1) == 1);
  DP_REQUIRE (dp_wfm_frame_add_derived (&bad[nb].d, "crc", 16) == 2);
  DP_REQUIRE (
      dp_wfm_frame_add_stage (&bad[nb].d, DP_WFM_STAGE_CRC16, "sync", "crc")
      >= 0);
  nb++;

  bad[nb].what   = "an emitting stage";
  bad[nb].needle = "emits";
  DP_REQUIRE (dp_wfm_frame_fixed (&bad[nb].d, NULL, 0, &sync, &data, 1) == 0);
  const int cst
      = dp_wfm_frame_add_stage (&bad[nb].d, DP_WFM_STAGE_CONV, "sync", "crc");
  DP_REQUIRE (cst >= 0);
  bad[nb].d.stage[cst].emit_num = 2u;
  bad[nb].d.stage[cst].emit_den = 1u;
  nb++;

  for (size_t i = 0; i < nb; i++)
    {
      const char *why = NULL;
      DP_CHECK_MSG (dp_dsss_burst_receiver_create_desc (
                        acq_code (), ACQ_SF, data_code (), DATA_SF, &bad[i].d,
                        REPS, SPC, 1.0e6, 55.0, 0.0, 1e-3, 0.9, 0.0, 0.0, 10,
                        &why)
                            == NULL
                        && why && strstr (why, bad[i].needle),
                    bad[i].what);
      if (why && !strstr (why, bad[i].needle))
        printf ("    (%s: why = \"%s\")\n", bad[i].what, why);
      /* ...and with `why` left NULL it is still a NULL, not a crash */
      DP_CHECK (dp_dsss_burst_receiver_create_desc (
                    acq_code (), ACQ_SF, data_code (), DATA_SF, &bad[i].d,
                    REPS, SPC, 1.0e6, 55.0, 0.0, 1e-3, 0.9, 0.0, 0.0, 10, NULL)
                == NULL);
    }

  /* a good description with a bad parameter: the receiver's own refusal */
  dp_wfm_frame_desc_t d;
  frame_desc (&d);
  const char *why = NULL;
  DP_CHECK (dp_dsss_burst_receiver_create_desc (
                acq_code (), ACQ_SF, data_code (), DATA_SF, &d, 0 /* reps */,
                SPC, 1.0e6, 55.0, 0.0, 1e-3, 0.9, 0.0, 0.0, 10, &why)
                == NULL
            && why && strstr (why, "invalid parameter"));
  DP_CHECK (dp_dsss_burst_receiver_create_desc (
                acq_code (), ACQ_SF, data_code (), DATA_SF, &d, 0, SPC, 1.0e6,
                55.0, 0.0, 1e-3, 0.9, 0.0, 0.0, 10, NULL)
            == NULL);
  return 0;
}

int
main (void)
{
  if (test_create_copies_and_derives ())
    return 1;
  if (test_refuses_bad_arguments ())
    return 1;
  if (test_max_rate_bounds_the_acquisition ())
    return 1;
  if (test_decodes_a_burst_from_a_stream ())
    return 1;
  if (test_decodes_under_residual_doppler ())
    return 1;
  if (test_true_burst_once_and_false_alarms_marked ())
    return 1;
  if (test_a_failed_frame_gives_its_span_back ())
    return 1;
  if (test_a_refused_window_is_not_a_burst ())
    return 1;
  if (test_both_ends_of_the_doppler_range ())
    return 1;
  if (test_the_verdict_is_the_frames_own_check ())
    return 1;
  if (test_a_frame_with_no_crc_is_not_valid ())
    return 1;
  if (test_one_frame_two_spellings_of_its_description ())
    return 1;
  if (test_a_refused_description_names_its_fix ())
    return 1;
  if (test_refuses_an_spc_too_large_to_hold ())
    return 1;
  if (test_silence_yields_no_burst ())
    return 1;
  if (test_one_giant_push_finds_the_same_burst ())
    return 1;
  if (test_a_burst_near_the_stream_start ())
    return 1;
  if (test_one_burst_many_detections_is_claimed_once ())
    return 1;
  if (test_a_weak_decoy_does_not_cost_the_burst ())
    return 1;
  if (test_every_burst_survives_any_block_size ())
    return 1;
  if (test_acq_saturation_does_not_lose_bursts ())
    return 1;
  if (test_a_burst_split_across_two_pushes_survives ())
    return 1;
  if (test_push_max_out_scales_with_input ())
    return 1;
  if (test_reset_clears_the_event_but_not_the_counters ())
    return 1;
  if (test_events_are_byte_identical_across_receivers ())
    return 1;
  if (test_state_resumes_mid_burst ())
    return 1;
  if (test_the_spans_forward_from_the_capture ())
    return 1;
  if (test_destroy_null_is_safe ())
    return 1;

  /* ── a blob from the PREVIOUS state version is refused ────────────────────
   *
   * The version exists to make an incompatible layout a refusal instead of a
   * reinterpretation, and nothing pinned that: the round-trip macro clobbers
   * the MAGIC, which a blob carrying a real magic and a stale version gets
   * past. doppler#1312 removed a field from this state -- the size check
   * alone would not have caught it if another field had absorbed the eight
   * bytes, which is exactly the case the version is for. Rewriting only the
   * version word leaves every other byte valid, so this fails if and only if
   * the version is actually consulted. */
  {
    dp_dsss_burst_receiver_state_t *s = make_rx ();
    DP_REQUIRE (s != NULL);
    size_t cb = dp_dsss_burst_receiver_state_bytes (s);
    DP_REQUIRE (cb > sizeof (dp_state_hdr_t));
    unsigned char *blob = malloc (cb);
    DP_REQUIRE (blob != NULL);
    dp_dsss_burst_receiver_get_state (s, blob);
    DP_CHECK (dp_dsss_burst_receiver_set_state (s, blob) == DP_OK);
    dp_state_hdr_t hdr;
    memcpy (&hdr, blob, sizeof hdr);
    DP_CHECK (hdr.version == DP_DSSS_BURST_RECEIVER_STATE_VERSION);
    hdr.version = (uint16_t)(DP_DSSS_BURST_RECEIVER_STATE_VERSION - 1u);
    memcpy (blob, &hdr, sizeof hdr);
    DP_CHECK (dp_dsss_burst_receiver_set_state (s, blob) == DP_ERR_INVALID);
    hdr.version = (uint16_t)(DP_DSSS_BURST_RECEIVER_STATE_VERSION + 1u);
    memcpy (blob, &hdr, sizeof hdr);
    DP_CHECK (dp_dsss_burst_receiver_set_state (s, blob) == DP_ERR_INVALID);
    free (blob);
    dp_dsss_burst_receiver_destroy (s);
  }

  DP_TEST_END ("test_dsss_burst_receiver_core");
}
