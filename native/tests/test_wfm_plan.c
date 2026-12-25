/*
 * test_wfm_plan.c — component-cache stimulus engine (wfm_plan).
 *
 * The contract is bit-exactness against a full compose. Every scene is built
 * as segments, serialized with dp_wfm_spec_to_json(), and fed to BOTH
 * dp_wfm_compose_from_json() (the reference) and dp_wfm_plan_prepare() (the
 * cache), so they share one parse+resolve path. Gate-0 is render("{}") ≡
 * compose; the per-axis tests re-materialize a variation and memcmp it against
 * a full compose of the equivalently-modified spec.
 */
#include "../src/wfm/wfm_plan_private.h"
#include "doppler/clib_common.h"
#include "doppler/wfm/wfm_compose.h"
#include "doppler/wfm/wfm_plan.h"
#include "dp_test.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L 1024u /* samples per scene (qpsk sps=8 → 128 symbols) */

/* Serialize a 2-source scene (qpsk anchor @ snr + a clean tone) to spec JSON.
 * qpsk carries the SNR (the noise anchor, seed 7); the tone is clean (seed 3).
 * Caller free()s the returned string. */
static char *
scene_json (double qpsk_snr, double qpsk_level, double tone_level)
{
  dp_wfm_source_t  qpsk   = { .type      = 4, /* DP_WFM_SYNTH_QPSK */
                              .freq      = 0.0,
                              .snr       = qpsk_snr,
                              .snr_mode  = 0,
                              .seed      = 7,
                              .sps       = 8,
                              .pn_length = 7,
                              .level     = qpsk_level };
  dp_wfm_source_t  tone   = { .type      = 0, /* DP_WFM_SYNTH_TONE */
                              .freq      = 1e5,
                              .snr       = 100.0, /* clean */
                              .snr_mode  = 0,
                              .seed      = 3,
                              .sps       = 8,
                              .pn_length = 7,
                              .level     = tone_level };
  dp_wfm_source_t  two[2] = { qpsk, tone };
  dp_wfm_segment_t seg    = { .sources     = two,
                              .n_sources   = 2,
                              .fs          = 1e6,
                              .num_samples = L,
                              .off_samples = 0 };
  return dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
}

/* Full-compose a spec into out[L]; returns the sample count collected. */
static size_t
compose_collect (const char *json, float _Complex *out)
{
  dp_wfm_compose_state_t *c = dp_wfm_compose_from_json (json);
  if (!c)
    return 0;
  size_t total = 0, n;
  float _Complex buf[257];
  while ((n = dp_wfm_compose_execute (c, buf, 257)) > 0 && total + n <= L)
    {
      memcpy (out + total, buf, n * sizeof *buf);
      total += n;
    }
  dp_wfm_compose_destroy (c);
  return total;
}

static int
any_diff (const float _Complex *a, const float _Complex *b)
{
  for (size_t i = 0; i < L; i++)
    if (a[i] != b[i])
      return 1;
  return 0;
}

/* Force the parallel per-source build and prove it is bit-identical to a full
 * serial compose. With L=1024 (< WFM_PLAN_BUILD_SPLIT_MIN_SAMPLES) the rest of
 * this file exercises only the serial fan-out fallback; this is the one case
 * that actually spins up dp_parallel_for's workers — many sources, a long
 * enough ON-time to cross the threshold. Distinct freq/seed/level per source
 * so a mis-slotted concurrent write would not accidentally still sum right. */
#define NPAR_SRC 12u
#define NPAR_LEN WFM_PLAN_BUILD_SPLIT_MIN_SAMPLES

static int
test_parallel_build_bit_exact (void)
{
  dp_wfm_source_t src[NPAR_SRC];
  memset (src, 0, sizeof src);
  for (unsigned k = 0; k < NPAR_SRC; k++)
    {
      /* tone / qpsk / bpsk in rotation; all clean so every source is its own
       * non-noise work item (no appended noise), maximising the fan-out. */
      src[k].type      = (k % 3 == 0) ? 0 : (k % 3 == 1) ? 4 : 3;
      src[k].freq      = -3e5 + (double)k * 5e4;
      src[k].snr       = 100.0; /* clean */
      src[k].snr_mode  = 0;
      src[k].seed      = 100u + k;
      src[k].sps       = 8;
      src[k].pn_length = 7;
      src[k].level     = -3.0 * (double)(k % 4);
    }
  dp_wfm_segment_t seg  = { .sources     = src,
                            .n_sources   = NPAR_SRC,
                            .fs          = 1e6,
                            .num_samples = NPAR_LEN,
                            .off_samples = 0 };
  char            *json = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (json, "par: spec_to_json");

  size_t          nbytes = NPAR_LEN * sizeof (float _Complex);
  float _Complex *ref    = malloc (nbytes);
  float _Complex *got    = malloc (nbytes);
  DP_REQUIRE_MSG (ref && got, "par: alloc");

  /* Full serial compose — the ground truth. */
  dp_wfm_compose_state_t *c = dp_wfm_compose_from_json (json);
  DP_REQUIRE_MSG (c, "par: compose_from_json");
  size_t total = 0, n;
  float _Complex buf[257];
  while ((n = dp_wfm_compose_execute (c, buf, 257)) > 0
         && total + n <= NPAR_LEN)
    {
      memcpy (ref + total, buf, n * sizeof *buf);
      total += n;
    }
  dp_wfm_compose_destroy (c);
  DP_REQUIRE_MSG (total == NPAR_LEN, "par: compose length");

  /* Parallel prepare (fans the 12 source builds across cores) + baseline. */
  dp_wfm_plan_t *p = dp_wfm_plan_prepare (json);
  DP_REQUIRE_MSG (p, "par: prepare (parallel build)");
  DP_REQUIRE_MSG (dp_wfm_plan_n_sources (p) == NPAR_SRC, "par: n_sources");
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{}", got) == NPAR_LEN,
                  "par: render baseline");
  DP_REQUIRE_MSG (memcmp (ref, got, nbytes) == 0,
                  "PAR: parallel render({}) == serial compose, bit-for-bit");

  dp_wfm_plan_destroy (p);
  free (ref);
  free (got);
  free (json);
  return 0;
}

/* The SNR-carrying source does not have to be sources[0]. The resolver seeds
 * the appended noise source from the ANCHOR (wfm_resolve.c), while the ranged
 * off/delay draws key off sources[0] (wfm_compose.c's start_segment) — two
 * different seeds that are equal only in the scenes every other test here
 * builds, where the anchor happens to come first. Seeding the reconstructed
 * noise from sources[0] produced an entirely different realization (not a
 * rounding difference: full-scale, every sample), so this walks the anchor
 * through each position of a 3-source scene. */
#define ANCHOR_POS 3u

static int
test_noise_anchor_position (void)
{
  size_t          bytes = L * sizeof (float _Complex);
  float _Complex *ref   = malloc (bytes);
  float _Complex *got   = malloc (bytes);
  DP_REQUIRE_MSG (ref && got, "anchor: alloc");

  for (unsigned a = 0; a < ANCHOR_POS; a++)
    {
      dp_wfm_source_t src[ANCHOR_POS];
      for (unsigned k = 0; k < ANCHOR_POS; k++)
        {
          memset (&src[k], 0, sizeof src[k]);
          src[k].type = 4; /* qpsk */
          src[k].freq = 1e5 * (double)k;
          src[k].snr  = (k == a) ? 6.0 : 100.0; /* one anchor, rest clean */
          src[k].seed = 40u + k;
          src[k].sps  = 8;
          src[k].pn_length = 7;
          src[k].level     = (k == a) ? 0.0 : -6.0;
        }
      dp_wfm_segment_t seg  = { .sources     = src,
                                .n_sources   = ANCHOR_POS,
                                .fs          = 1e6,
                                .num_samples = L,
                                .off_samples = 0 };
      char            *json = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
      DP_REQUIRE_MSG (json, "anchor: spec_to_json");
      DP_REQUIRE_MSG (compose_collect (json, ref) == L,
                      "anchor: compose length");

      dp_wfm_plan_t *p = dp_wfm_plan_prepare (json);
      DP_REQUIRE_MSG (p, "anchor: prepare");
      DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{}", got) == L,
                      "anchor: render baseline");
      DP_REQUIRE_MSG (
          memcmp (ref, got, bytes) == 0,
          "ANCHOR: render({}) == compose with the SNR source at any index");

      /* A seed override still moves the noise (Monte-Carlo), from any pos. */
      DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"seed\":4242}", got) == L,
                      "anchor: render with a seed override");
      DP_REQUIRE_MSG (memcmp (ref, got, bytes) != 0,
                      "ANCHOR: a seed override still redraws the noise");

      dp_wfm_plan_destroy (p);
      free (json);
    }

  free (got);
  free (ref);
  return 0;
}

/* ── background=1: a contiguous prefix folds into ONE composite slot ──
 *
 * The fold is invisible to render(): the composite is just another cache
 * entry that happens to be pre-summed (base_gain 1.0, each member's own
 * 10^(level/20) baked in), so a baseline render must still equal a full
 * compose bit-for-bit while the cache holds 1 buffer instead of BG_N.
 * BG_LEN crosses both thresholds that matter — WFM_PLAN_FOLD_SPLIT_MIN_SAMPLES
 * (so the group build fans out) and 2x WFM_PLAN_FOLD_CHUNK (32768, so the
 * ordered combine really is split across several work items), and is no
 * multiple of the chunk. */
#define BG_N 6u
#define FG_N 2u
#define BG_LEN (WFM_PLAN_FOLD_SPLIT_MIN_SAMPLES + 4464u)

static void
fill_src (dp_wfm_source_t *s, unsigned k, int background)
{
  memset (s, 0, sizeof *s);
  s->type       = (k % 3 == 0) ? 0 : (k % 3 == 1) ? 4 : 3; /* tone/qpsk/bpsk */
  s->freq       = -3e5 + (double)k * 4e4;
  s->snr        = 100.0; /* clean: no appended noise source */
  s->snr_mode   = 0;
  s->seed       = 200u + k;
  s->sps        = 8;
  s->pn_length  = 7;
  s->level      = -2.0 * (double)(k % 5);
  s->background = background;
}

/* Full-compose `json` into out[n], pulling `pull` samples a call (at most
 * 257); returns the sample count collected. */
static size_t
compose_pull (const char *json, float _Complex *out, size_t n, size_t pull)
{
  dp_wfm_compose_state_t *c = dp_wfm_compose_from_json (json);
  if (!c)
    return 0;
  size_t total = 0, got;
  float _Complex buf[257];
  while ((got = dp_wfm_compose_execute (c, buf, pull)) > 0 && total + got <= n)
    {
      memcpy (out + total, buf, got * sizeof *buf);
      total += got;
    }
  dp_wfm_compose_destroy (c);
  return total;
}

static size_t
compose_n (const char *json, float _Complex *out, size_t n)
{
  return compose_pull (json, out, n, 257);
}

/* 240 payload bits: the segment's data source, which fills the frame's
 * `payload` field, data:240 -- one frame of it. */
#define PAY_BITS_LIT                                                          \
  "1010101010101010101010101010101010101010101010101010101010101010101010101" \
  "0101010101010101010101010101010101010101010101010101010101010101010101010" \
  "1010101010101010101010101010101010101010101010101010101010101010101010101" \
  "010101010101010101010"

/* A FRAMED scene must render through a Plan exactly as it composes
 * (doppler#1158).
 *
 * The Plan's noise-source copy used to retain `dp_wfm_source_t.frame`, which
 * is borrowed from segments plan_build() destroys on its way out. The freed
 * description then failed layout, build_gap_synth() returned NULL, and
 * materialize() skipped EVERY noise draw — so a framed scene came back clean
 * at any SNR, full length, exit 0. Nothing in the suite covered a framed
 * source through a Plan, which is why it was invisible.
 *
 * Both halves matter. Byte-identity is the contract wfm_plan.h states for
 * at(snr, anchor_seed) on a single-segment scene; the gap-power check is what
 * fails LOUDLY in the specific way the bug failed, so a regression that drops
 * the noise again cannot pass by matching a clean reference to a clean
 * render. */
static int
test_framed_scene_matches_compose (void)
{
  /* [hdr | payload | crc], the CRC derived by a stage covering payload+crc —
   * `derived_by` is the stage index PLUS ONE, so 1 names stage 0. */
  static const char json[]
      = "{\"version\":1,\"segments\":[{"
        "\"type\":\"bits\",\"fs\":1000000,\"snr\":12,\"snr_mode\":\"fs\","
        "\"seed\":7,\"sps\":4,\"modulation\":\"bpsk\","
        "\"off_samples\":512,\"data\":\"" PAY_BITS_LIT "\","
        "\"frame\":{\"fields\":["
        "{\"name\":\"hdr\",\"spec\":\"0101010101010101\"},"
        "{\"name\":\"payload\",\"spec\":\"data:240\"},"
        "{\"name\":\"crc\",\"bits\":16,\"derived_by\":1}],"
        "\"stages\":[{\"kind\":\"crc16\",\"first_field\":1,\"n_fields\":2}]"
        "}}]}";

  const size_t    n   = 1088u + 512u;
  float _Complex *ref = malloc (n * sizeof *ref);
  float _Complex *got = malloc (n * sizeof *got);
  int             rc  = 1;
  dp_wfm_plan_t  *p   = NULL;
  DP_REQUIRE_MSG (ref && got, "alloc framed buffers");

  p = dp_wfm_plan_prepare (json);
  DP_REQUIRE_MSG (p, "FRAMED: a framed scene is in scope for a Plan");
  DP_REQUIRE_MSG (dp_wfm_plan_len (p) == n, "FRAMED: plan length");
  DP_REQUIRE_MSG (dp_wfm_plan_anchor_seed (p) == 7,
                  "FRAMED: the anchor seed is the source's own");

  DP_REQUIRE_MSG (compose_n (json, ref, n) == n, "FRAMED: compose baseline");
  DP_REQUIRE_MSG (dp_wfm_plan_at (p, 12.0, dp_wfm_plan_anchor_seed (p), got)
                      == n,
                  "FRAMED: at(12, anchor) renders the full length");
  DP_REQUIRE_MSG (memcmp (ref, got, n * sizeof *ref) == 0,
                  "FRAMED: at(12,anchor) is byte-identical to compose");

  /* The gap carries the segment's noise floor — the signal stops, the AWGN
   * does not. A dropped noise draw shows up here as an exactly silent gap. */
  double gap = 0.0;
  for (size_t i = 1088u; i < n; i++)
    gap += (double)crealf (got[i]) * crealf (got[i])
           + (double)cimagf (got[i]) * cimagf (got[i]);
  gap /= (double)(n - 1088u);
  DP_REQUIRE_MSG (gap > 0.0,
                  "FRAMED: the gap carries noise, it is not silent");

  rc = 0;
  dp_wfm_plan_destroy (p);
  free (ref);
  free (got);
  return rc;
}

static int
test_background_fold (void)
{
  dp_wfm_source_t src[BG_N + FG_N];
  for (unsigned k = 0; k < BG_N + FG_N; k++)
    fill_src (&src[k], k, k < BG_N);

  dp_wfm_segment_t seg  = { .sources     = src,
                            .n_sources   = BG_N + FG_N,
                            .fs          = 1e6,
                            .num_samples = BG_LEN,
                            .off_samples = 0 };
  char            *json = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (json, "bg: spec_to_json");

  /* The same scene with the flag cleared: same samples, BG_N + FG_N slots. */
  dp_wfm_source_t flat[BG_N + FG_N];
  for (unsigned k = 0; k < BG_N + FG_N; k++)
    fill_src (&flat[k], k, 0);
  dp_wfm_segment_t fseg = seg;
  fseg.sources          = flat;
  char *fjson           = dp_wfm_spec_to_json (&fseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (fjson, "bg: flat spec_to_json");

  /* Foreground only — the reference for disabling the whole background. */
  dp_wfm_segment_t gseg = seg;
  gseg.sources          = flat + BG_N;
  gseg.n_sources        = FG_N;
  char *gjson           = dp_wfm_spec_to_json (&gseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (gjson, "bg: fg-only spec_to_json");

  size_t          nbytes = BG_LEN * sizeof (float _Complex);
  float _Complex *ref    = malloc (nbytes);
  float _Complex *got    = malloc (nbytes);
  float _Complex *fgref  = malloc (nbytes);
  float _Complex *base   = malloc (nbytes);
  DP_REQUIRE_MSG (ref && got && fgref && base, "bg: alloc");

  DP_REQUIRE_MSG (compose_n (json, ref, BG_LEN) == BG_LEN,
                  "bg: compose length");

  dp_wfm_plan_t *p = dp_wfm_plan_prepare (json);
  DP_REQUIRE_MSG (p, "bg: prepare");

  /* The whole point: BG_N sources collapse to one overridable slot. */
  DP_REQUIRE_MSG (dp_wfm_plan_n_sources (p) == 1u + FG_N,
                  "BG: n_sources == 1 + FG_N");
  dp_wfm_plan_t *pf = dp_wfm_plan_prepare (fjson);
  DP_REQUIRE_MSG (pf && dp_wfm_plan_n_sources (pf) == BG_N + FG_N,
                  "bg: unfolded scene keeps a slot per source");

  /* Gate-0 for the fold: summing the prefix from zero, in spec order, is
   * exactly the partial sum compose() holds at that point. */
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{}", base) == BG_LEN,
                  "bg: render baseline");
  DP_REQUIRE_MSG (memcmp (ref, base, nbytes) == 0,
                  "BG: folded render({}) == compose, bit-for-bit");
  DP_REQUIRE_MSG (dp_wfm_plan_render (pf, "{}", got) == BG_LEN,
                  "bg: unfolded baseline");
  DP_REQUIRE_MSG (memcmp (base, got, nbytes) == 0,
                  "BG: folding does not change the baseline at all");
  dp_wfm_plan_destroy (pf);

  /* enable[0] = false drops the entire background field — what is left must
   * be exactly a compose of the foreground sources alone. */
  DP_REQUIRE_MSG (compose_n (gjson, fgref, BG_LEN) == BG_LEN,
                  "bg: fg compose length");
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"enable\":[false,true,true]}", got)
                      == BG_LEN,
                  "bg: render with background disabled");
  DP_REQUIRE_MSG (memcmp (fgref, got, nbytes) == 0,
                  "BG: enable[0]=false leaves exactly the foreground");

  /* gains[0] trims the composite as a UNIT: its members keep their relative
   * levels, so the background's contribution scales by 10^(g/20) while the
   * foreground is untouched. Checked physically (the float sum order differs
   * from any reference spec we could compose), 1e-5 relative. */
  const double gdb = -6.0;
  float        gl  = (float)pow (10.0, gdb / 20.0);
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"gains\":[-6.0,-2.0,-4.0]}", got)
                      == BG_LEN,
                  "bg: render with the background trimmed");
  double err = 0.0, mag = 0.0;
  for (size_t i = 0; i < BG_LEN; i++)
    {
      /* The override JSON pins each foreground slot to its own level (0.0 and
       * -2.0, per fill_src), so the foreground contribution is identical in
       * both renders and subtracts out — what is left is the background. */
      float _Complex bg_base = base[i] - fgref[i];
      float _Complex bg_trim = got[i] - fgref[i];
      err += cabs (bg_trim - gl * bg_base);
      mag += cabs (bg_base);
    }
  DP_REQUIRE_MSG (mag > 0.0 && err / mag < 1e-5,
                  "BG: gains[0] scales the whole background field as a unit");

  dp_wfm_plan_destroy (p);
  free (base);
  free (fgref);
  free (got);
  free (ref);
  free (gjson);
  free (fjson);
  free (json);
  return 0;
}

/* A background source behind a foreground one is NOT a prefix: the composite
 * sums from zero, so it would only reproduce compose()'s running accumulator
 * approximately, silently costing the bit-exactness contract. prepare()
 * refuses the scene instead of degrading it. */
static int
test_background_must_be_prefix (void)
{
  dp_wfm_source_t src[3];
  fill_src (&src[0], 0, 1);
  fill_src (&src[1], 1, 0);
  fill_src (&src[2], 2, 1); /* behind a foreground source */

  dp_wfm_segment_t seg  = { .sources     = src,
                            .n_sources   = 3,
                            .fs          = 1e6,
                            .num_samples = L,
                            .off_samples = 0 };
  char            *json = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (json, "prefix: spec_to_json");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (json) == NULL,
                  "BG: an interleaved background is rejected by prepare()");
  free (json);
  return 0;
}

/* A BUNDLED segment (a lone source carrying its own real snr) folds nothing:
 * its AWGN amplitude rides on base_gain, which the fold would overwrite with
 * 1.0 — the signal would survive, the noise would not. Flagging it must be a
 * no-op, not a silent amplitude bug. */
static int
test_background_bundled_is_not_folded (void)
{
  dp_wfm_source_t solo;
  fill_src (&solo, 1, 1); /* qpsk, background=1 */
  solo.snr   = 9.0;       /* real snr -> bundled */
  solo.level = -3.0;

  dp_wfm_segment_t seg  = { .sources     = &solo,
                            .n_sources   = 1,
                            .fs          = 1e6,
                            .num_samples = L,
                            .off_samples = 0 };
  char            *json = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (json, "bundled-bg: spec_to_json");

  size_t          bytes = L * sizeof (float _Complex);
  float _Complex *ref   = malloc (bytes);
  float _Complex *got   = malloc (bytes);
  DP_REQUIRE_MSG (ref && got, "bundled-bg: alloc");
  DP_REQUIRE_MSG (compose_n (json, ref, L) == L, "bundled-bg: compose length");

  dp_wfm_plan_t *p = dp_wfm_plan_prepare (json);
  DP_REQUIRE_MSG (p, "bundled-bg: prepare");
  DP_REQUIRE_MSG (dp_wfm_plan_n_sources (p) == 1,
                  "bundled-bg: still one slot");
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{}", got) == L,
                  "bundled-bg: render baseline");
  DP_REQUIRE_MSG (
      memcmp (ref, got, bytes) == 0,
      "BG: background on a bundled source is a no-op (noise gain intact)");

  dp_wfm_plan_destroy (p);
  free (got);
  free (ref);
  free (json);
  return 0;
}

/* A finite DATA SOURCE (#1619) through a Plan, on both noise branches.
 *
 * `data`, `fill` and `data_from_file` are BORROWED: they point into the
 * composer plan_build() destroys once the Plan is built. The noise copy is
 * a struct copy of a source, so it inherits them unless drop_borrowed()
 * clears them, and build_gap_synth() hands that copy to the bridge on every
 * render -- which attaches the data source, reading the freed bits. Only
 * ASan sees it (a freed block usually still holds the bytes), so this test
 * is the sabotage target under `make test-asan`.
 *
 * BUNDLED is the branch that can carry it: the lone source with a real snr
 * IS the noise copy. SHARED copies the trailing noise source, and a noise
 * source cannot carry data (data_error refuses it), so there the data
 * source rides beside the copy; it is rendered too, so both branches stay
 * pinned against compose. */
static int
data_scene_matches_compose (int shared)
{
  static const uint8_t bits[16]
      = { 1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1 };
  static const uint8_t fill[2] = { 0, 1 };
  dp_wfm_source_t      src[2]  = { { 0 }, { 0 } };
  src[0].type                  = DP_WFM_SYNTH_BPSK;
  src[0].sps                   = 4;
  src[0].snr                   = shared ? 100.0 : 12.0;
  src[0].seed                  = 7;
  src[0].pn_length             = 7;
  src[0].data                  = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                                 .bits = bits,
                                                 .len  = sizeof bits };
  src[0].data_len = 6; /* 3 frames, the last one padded from the fill */
  src[0].fill     = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                    .bits = fill,
                                    .len  = sizeof fill };
  /* Each frame ends in a CRC-16 over its chunk: a frame DESCRIPTION,
     [data:6 | crc16], since a source carries no CRC of its own. Borrowed, so
     it lives until the scene has been serialized. */
  dp_wfm_frame_desc_t frame;
  DP_REQUIRE (dp_wfm_source_common_frame (&src[0], NULL, 1, &frame) == 0);
  src[0].frame = &frame;
  src[1].type  = DP_WFM_SYNTH_NOISE;
  src[1].snr   = 100.0;
  src[1].seed  = 7;
  src[1].level = -20.0;
  dp_wfm_segment_t seg
      = { .sources = src, .n_sources = shared ? 2u : 1u, .fs = 1e6 };
  char *json = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (json, "DATA: the scene serializes");

  int             rc  = 1;
  dp_wfm_plan_t  *p   = dp_wfm_plan_prepare (json);
  float _Complex *ref = NULL, *got = NULL;
  DP_REQUIRE_MSG (p, "DATA: a finite data source is in scope for a Plan");
  const size_t n = dp_wfm_plan_len (p);
  DP_REQUIRE_MSG (n == 3u * (6u + 16u) * 4u,
                  "DATA: the run is the frames, derived");
  ref = malloc (n * sizeof *ref);
  got = malloc (n * sizeof *got);
  DP_REQUIRE_MSG (ref && got, "DATA: alloc");
  DP_REQUIRE_MSG (compose_n (json, ref, n) == n, "DATA: compose baseline");
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{}", got) == n,
                  "DATA: the Plan renders the full run");
  DP_REQUIRE_MSG (memcmp (ref, got, n * sizeof *ref) == 0,
                  "DATA: the render is byte-identical to compose");
  rc = 0;
  free (ref);
  free (got);
  dp_wfm_plan_destroy (p);
  free (json);
  return rc;
}

static int
test_data_source_scene (void)
{
  return data_scene_matches_compose (0) || data_scene_matches_compose (1);
}

/* ── Plan == compose on every kind of source that carries its own noise ──
 *
 * A lone source with a real snr is BUNDLED: the synth adds the noise itself
 * when it composes, and a Plan rebuilds the stream from a cached noiseless
 * signal plus the noise stream. They are the same bits only if both add the
 * noise through the one accumulate (wfm_private.h): written inline as
 * `sig*carrier + noise` the synth fuses it on an FMA compiler and a Plan
 * cannot (doppler#2789, which the qpsk case alone caught at one of the
 * synth's six mix sites). So every synth path that mixes and adds noise has a
 * source here -- constant symbol (tone, chirp, noise), sps-hold PSK, the
 * polyphase shaper, the direct FIR on PSK, bits and symbols, user bits and
 * symbols, and a Doppler channel's feed -- and each is compared bit for bit.
 */
static const uint8_t PAR_BITS[128]
    = { 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0,
        1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1,
        0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1,
        0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0,
        1, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0,
        1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0, 1 };
static const float _Complex PAR_SYMS[4]
    = { 0.6f + 0.8f * I, -0.28f + 0.96f * I, -0.8f - 0.6f * I,
        0.352f - 0.936f * I }; /* off the dyadic grid: inexact products */

static void
par_source (unsigned k, dp_wfm_source_t *s, const char **name)
{
  memset (s, 0, sizeof *s);
  s->snr       = 9.0; /* real snr -> bundled */
  s->level     = -3.0;
  s->seed      = 11u + k;
  s->sps       = 8;
  s->pn_length = 7;
  s->freq      = 1.2e5;
  switch (k)
    {
    case 0:
      *name   = "tone (constant symbol)";
      s->type = 0;
      break;
    case 1:
      *name   = "noise";
      s->type = 1;
      break;
    case 2:
      *name    = "chirp";
      s->type  = 5;
      s->f_end = 3e5;
      s->span  = 512;
      break;
    case 3:
      *name   = "qpsk, sps-hold";
      s->type = 4;
      break;
    case 4:
      *name       = "qpsk, polyphase shaper";
      s->type     = 4;
      s->pulse    = 1;
      s->rrc_beta = 0.35;
      s->rrc_span = 4;
      break;
    case 5:
      *name       = "qpsk, direct FIR";
      s->type     = 4;
      s->sps      = 6;
      s->pulse    = 1;
      s->rrc_beta = 0.35;
      s->rrc_span = 4;
      break;
    case 6:
      *name         = "user bits, sps-hold";
      s->type       = 6;
      s->modulation = 2; /* qpsk: the irrational +-1/sqrt2 leg */
      s->sps        = 8;
      s->data       = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                      .bits = PAR_BITS,
                                      .len  = sizeof PAR_BITS };
      break;
    case 7:
      *name         = "user bits, FIR";
      s->type       = 6;
      s->modulation = 1;
      s->sps        = 6;
      s->pulse      = 1;
      s->rrc_beta   = 0.35;
      s->rrc_span   = 4;
      s->data       = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                      .bits = PAR_BITS,
                                      .len  = sizeof PAR_BITS };
      break;
    case 8:
      *name        = "user symbols, sps-hold";
      s->type      = 7;
      s->sps       = 4;
      s->symbols   = (float _Complex *)PAR_SYMS;
      s->n_symbols = 4;
      break;
    case 9:
      *name        = "user symbols, FIR";
      s->type      = 7;
      s->sps       = 6;
      s->pulse     = 1;
      s->rrc_beta  = 0.35;
      s->rrc_span  = 4;
      s->symbols   = (float _Complex *)PAR_SYMS;
      s->n_symbols = 4;
      break;
    case 10:
      *name   = "qpsk, one sample a symbol";
      s->type = 4;
      s->sps  = 1;
      break;
    case 11:
      *name   = "user bits qpsk, FIR";
      s->type = 6;
      s->modulation
          = 2; /* complex symbols, so a fused product is not exactly 0 */
      s->sps      = 6;
      s->pulse    = 1;
      s->rrc_beta = 0.35;
      s->rrc_span = 4;
      s->data     = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                    .bits = PAR_BITS,
                                    .len  = sizeof PAR_BITS };
      break;
    default:
      *name         = "qpsk through a Doppler channel";
      s->type       = 4;
      s->doppler    = 5.0;
      s->carrier_hz = 2.2e9;
      break;
    }
}

#define PAR_KINDS 13u
#define PAR_CAP 16384u

static int
test_every_source_kind_renders_as_it_composes (void)
{
  float _Complex *ref = malloc (PAR_CAP * sizeof *ref);
  float _Complex *got = malloc (PAR_CAP * sizeof *got);
  DP_REQUIRE_MSG (ref && got, "kinds: alloc");
  int bad = 0; /* every kind is compared; one failing must not hide another */
  for (unsigned k = 0; k < PAR_KINDS; k++)
    {
      dp_wfm_source_t s;
      const char     *name = "";
      par_source (k, &s, &name);
      /* a noise source alone is no scene: it rides on a clean tone, as the
         noise floor of the segment */
      dp_wfm_source_t two[2];
      two[0]               = (dp_wfm_source_t){ .type      = 0,
                                                .freq      = 1e5,
                                                .snr       = 100.0,
                                                .seed      = 3,
                                                .sps       = 8,
                                                .pn_length = 7,
                                                .level     = -6.0 };
      two[1]               = s;
      dp_wfm_segment_t seg = (s.type == 1)
                                 ? (dp_wfm_segment_t){ .sources     = two,
                                                       .n_sources   = 2,
                                                       .fs          = 1e6,
                                                       .num_samples = L }
                                 : (dp_wfm_segment_t){ .sources     = &s,
                                                       .n_sources   = 1,
                                                       .fs          = 1e6,
                                                       .num_samples = L };
      /* a finite bit pattern sets its own length: a count beside it is
         refused */
      if (s.type == 6)
        seg.num_samples = 0;
      char *json = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
      char  msg[160];
      snprintf (msg, sizeof msg, "kinds[%s]: spec_to_json", name);
      DP_REQUIRE_MSG (json, msg);
      const size_t nc = compose_n (json, ref, PAR_CAP);
      snprintf (msg, sizeof msg, "kinds[%s]: compose produced samples", name);
      DP_REQUIRE_MSG (nc > 0, msg);
      /* the pull size is not a parameter of the scene: a second, odd one
         must give the same bits as the first */
      memset (got, 0, PAR_CAP * sizeof *got);
      snprintf (msg, sizeof msg, "kinds[%s]: compose(257) == compose(61)",
                name);
      if (compose_pull (json, got, PAR_CAP, 61) != nc
          || memcmp (ref, got, nc * sizeof *ref) != 0)
        {
          DP_TEST_ERR ("FAIL: %s\n", msg);
          bad = 1;
        }
      dp_wfm_plan_t *p = dp_wfm_plan_prepare (json);
      snprintf (msg, sizeof msg, "kinds[%s]: prepare", name);
      DP_REQUIRE_MSG (p, msg);
      memset (got, 0, PAR_CAP * sizeof *got);
      const size_t np = dp_wfm_plan_render (p, "{}", got);
      snprintf (msg, sizeof msg, "kinds[%s]: same length", name);
      DP_REQUIRE_MSG (np == nc, msg);
      snprintf (msg, sizeof msg,
                "kinds[%s]: render({}) == compose, bit-for-bit", name);
      if (memcmp (ref, got, nc * sizeof *ref) != 0)
        {
          DP_TEST_ERR ("FAIL: %s\n", msg);
          bad = 1;
        }
      dp_wfm_plan_destroy (p);
      free (json);
    }
  free (ref);
  free (got);
  return bad;
}

/* A forged table in a saved blob is never trusted, and never crashes the
 * restore (#2962). The blob keeps its DSP fingerprint, so the fast path is
 * what a forged count or length reaches. Before the fix, a signal count
 * whose table could not be allocated left the arrays NULL with the layout
 * still marked intact, and the build dereferenced NULL; a length near 2^61
 * wrapped the bound check. Each forged count and length now rebuilds from
 * the embedded spec, bit-exact, as a table that runs out mid-way always
 * did; a forged spec length is a malformed blob and refused. */
static int
test_restore_forged_table (const dp_wfm_plan_t *p, const float _Complex *base)
{
  const size_t    bytes = L * sizeof (float _Complex);
  float _Complex *got   = malloc (bytes);
  const size_t    blen  = dp_wfm_plan_save_bytes (p);
  uint8_t        *blob  = malloc (blen);
  DP_REQUIRE_MSG (got && blob, "alloc forged-table buffers");
  DP_REQUIRE_MSG (dp_wfm_plan_save (p, blob) == blen, "save forged blob");

  uint64_t splen;
  memcpy (&splen, blob + 16, 8);
  const size_t at_n = 24 + (size_t)splen; /* the signal count */
  const size_t at_l = at_n + 8;           /* the first entry's length */
  DP_REQUIRE_MSG (at_l + 8 <= blen, "the blob holds a first entry");
  uint64_t n_sig, len0;
  memcpy (&n_sig, blob + at_n, 8);
  memcpy (&len0, blob + at_l, 8);
  DP_REQUIRE_MSG (n_sig == 2, "two cached signals");

  /* The old guard's boundary and one above it -- the strict `<` refused
   * both, so both left NULL tables and crashed -- the largest count, and the
   * first count the blob cannot hold entries for. */
  const uint64_t counts[] = { (uint64_t)(SIZE_MAX / sizeof (size_t)),
                              (uint64_t)(SIZE_MAX / sizeof (size_t)) + 1u,
                              UINT64_MAX, (uint64_t)((blen - at_l) / 8) + 1u };
  /* A length whose byte count is just under 2^64 (wraps the old bound
   * check), and the largest. */
  const uint64_t lens[]
      = { (uint64_t)(SIZE_MAX / sizeof (float _Complex)), UINT64_MAX };

  for (size_t i = 0; i < sizeof counts / sizeof counts[0]; i++)
    {
      memcpy (blob + at_n, &counts[i], 8);
      dp_wfm_plan_t *r = dp_wfm_plan_restore (blob, blen);
      DP_REQUIRE_MSG (r, "a forged signal count rebuilds from the spec");
      DP_REQUIRE (dp_wfm_plan_render (r, "{}", got) == L
                  && memcmp (base, got, bytes) == 0);
      dp_wfm_plan_destroy (r);
    }
  memcpy (blob + at_n, &n_sig, 8);

  for (size_t i = 0; i < sizeof lens / sizeof lens[0]; i++)
    {
      memcpy (blob + at_l, &lens[i], 8);
      dp_wfm_plan_t *r = dp_wfm_plan_restore (blob, blen);
      DP_REQUIRE_MSG (r, "a forged signal length rebuilds from the spec");
      DP_REQUIRE (dp_wfm_plan_render (r, "{}", got) == L
                  && memcmp (base, got, bytes) == 0);
      dp_wfm_plan_destroy (r);
    }
  memcpy (blob + at_l, &len0, 8);

  /* A spec length that would wrap `24 + splen + 8` is a malformed blob. */
  const uint64_t big = UINT64_MAX;
  memcpy (blob + 16, &big, 8);
  DP_REQUIRE_MSG (dp_wfm_plan_restore (blob, blen) == NULL,
                  "a forged spec length is refused");
  memcpy (blob + 16, &splen, 8);

  /* And the untouched blob still restores, bit-exact. (Which path it took
   * is not observable from here; what is checked is the result.) */
  dp_wfm_plan_t *ok = dp_wfm_plan_restore (blob, blen);
  DP_REQUIRE_MSG (ok, "the untouched blob restores");
  DP_REQUIRE (dp_wfm_plan_render (ok, "{}", got) == L
              && memcmp (base, got, bytes) == 0);
  dp_wfm_plan_destroy (ok);

  /* A forged SPEC inside the blob: "num_samples":1024 rewritten in place,
   * same length, to 9e18 -- a whole count a size_t holds, whose buffer of
   * 9e18 complex samples does not fit a size_t of bytes. The cache buffer
   * used to be sized by an unchecked num_samples * 8, which wrapped, and the
   * render wrote past it. It is now dp_mallocn, which refuses the product,
   * and the restore fails cleanly rather than crashing. Restore has no
   * `why`, so this checks the NULL and the absence of a crash; it cannot
   * name which check refused. */
  char *at_ns = NULL;
  for (size_t i = 24; !at_ns && i + 14 <= 24 + (size_t)splen; i++)
    if (memcmp (blob + i, "\"num_samples\":", 14) == 0)
      {
        /* the value follows the colon, after any whitespace the writer
           put there */
        size_t v = i + 14;
        while (v < 24 + (size_t)splen && (blob[v] == ' ' || blob[v] == '\t'))
          v++;
        if (v + 4 <= 24 + (size_t)splen && memcmp (blob + v, "1024", 4) == 0)
          at_ns = (char *)blob + v;
      }
  DP_REQUIRE_MSG (at_ns, "the embedded spec names num_samples 1024");
  memcpy (at_ns, "9e18", 4);
  DP_REQUIRE_MSG (dp_wfm_plan_restore (blob, blen) == NULL,
                  "a forged spec count too large to buffer is refused");
  memcpy (at_ns, "1024", 4);

  free (blob);
  free (got);
  return dp_test_fails_ != 0;
}

/* The same count through prepare(): 2^61 samples is a count a size_t holds
 * (a stream may be that long), so the parser reads it; the cache cannot
 * buffer 2^64 bytes of it, so prepare refuses. prepare() has no `why`
 * either: the NULL is what is checked, not which check produced it. */
static int
test_prepare_refuses_an_unbufferable_count (void)
{
  DP_REQUIRE_MSG (
      dp_wfm_plan_prepare ("{\"segments\":[{\"type\":\"tone\","
                           "\"num_samples\":2305843009213693952}]}")
          == NULL,
      "prepare refuses a count whose buffer overflows a size_t");
  return 0;
}

/* An ofdm source's Plan renders as the composer does, noise included: the
   Plan keeps a noise-only copy of a noisy source, and an ofdm source's
   renderer, header and data are not that copy's to keep. A copy that lost
   the noise, or read the composer's freed header, would not equal compose
   (and under ASan reads freed memory). With and without mac data. */
static int
ofdm_plan_case (const char *json, const char *what)
{
  dp_wfm_plan_t *p = dp_wfm_plan_prepare (json);
  DP_REQUIRE_MSG (p, what);
  const size_t    n   = dp_wfm_plan_len (p);
  float _Complex *ref = malloc (n * sizeof *ref);
  float _Complex *got = malloc (n * sizeof *got);
  DP_REQUIRE_MSG (ref && got && n > 0, what);
  DP_REQUIRE_MSG (compose_pull (json, ref, n, 257) == n, what);
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{}", got) == n, what);
  DP_REQUIRE_MSG (memcmp (ref, got, n * sizeof *ref) == 0, what);
  /* control: the noise is in it: a clean scene of the same source differs */
  free (ref);
  free (got);
  dp_wfm_plan_destroy (p);
  return 0;
}

static int
test_ofdm_scene_matches_compose (void)
{
  static const char head[]
      = "{\"version\":1,\"segments\":[{\"type\":\"ofdm\",\"fs\":20000000,"
        "\"wlan\":36,\"scrambler_init\":93,\"data\":\"pn:800:15\","
        "\"data_len\":800,\"snr\":20,\"snr_mode\":\"fs\",\"seed\":3";
  char none[512], data[768], clean[512];
  (void)snprintf (none, sizeof none, "%s}]}", head);
  (void)snprintf (data, sizeof data,
                  "%s,\"mac\":\"data\",\"mac_header\":\"0x08020000ffffffffffff"
                  "0200000000010200000000020000\"}]}",
                  head);
  (void)snprintf (clean, sizeof clean, "%s}]}", head);
  /* the clean variant: snr 100 */
  char *at = strstr (clean, "\"snr\":20");
  DP_REQUIRE_MSG (at, "clean scene");
  memcpy (at, "\"snr\":99", 8);
  if (ofdm_plan_case (none, "ofdm plan, mac none")
      || ofdm_plan_case (data, "ofdm plan, mac data"))
    return 1;
  /* the noise is really in the noisy scene: it is not the clean one */
  dp_wfm_plan_t *pn = dp_wfm_plan_prepare (none);
  dp_wfm_plan_t *pc = dp_wfm_plan_prepare (clean);
  DP_REQUIRE_MSG (pn && pc && dp_wfm_plan_len (pn) == dp_wfm_plan_len (pc),
                  "ofdm plan control");
  const size_t    n = dp_wfm_plan_len (pn);
  float _Complex *a = malloc (n * sizeof *a), *b = malloc (n * sizeof *b);
  DP_REQUIRE_MSG (a && b, "alloc");
  DP_REQUIRE_MSG (dp_wfm_plan_render (pn, "{}", a) == n
                      && dp_wfm_plan_render (pc, "{}", b) == n,
                  "ofdm plan control render");
  DP_REQUIRE_MSG (memcmp (a, b, n * sizeof *a) != 0,
                  "a noisy ofdm plan is not the clean one");
  free (a);
  free (b);
  dp_wfm_plan_destroy (pn);
  dp_wfm_plan_destroy (pc);
  return 0;
}

int
main (void)
{
  if (test_noise_anchor_position () || test_background_fold ()
      || test_background_must_be_prefix ()
      || test_background_bundled_is_not_folded ()
      || test_every_source_kind_renders_as_it_composes ()
      || test_framed_scene_matches_compose () || test_data_source_scene ()
      || test_ofdm_scene_matches_compose ())
    return 1;
  if (test_parallel_build_bit_exact ())
    return 1;
  if (test_prepare_refuses_an_unbufferable_count ())
    return 1;

  size_t          bytes = L * sizeof (float _Complex);
  float _Complex *ref   = malloc (bytes);
  float _Complex *got   = malloc (bytes);
  float _Complex *base  = malloc (bytes);
  DP_REQUIRE_MSG (ref && got && base, "alloc");

  char *json = scene_json (12.0, 0.0, 0.0);
  DP_REQUIRE_MSG (json, "scene_json");
  dp_wfm_plan_t *p = dp_wfm_plan_prepare (json);
  DP_REQUIRE_MSG (p, "prepare");
  DP_REQUIRE_MSG (dp_wfm_plan_len (p) == L, "len");
  DP_REQUIRE_MSG (dp_wfm_plan_n_sources (p) == 2, "n_sources (signals only)");
  DP_REQUIRE_MSG (dp_wfm_plan_anchor_seed (p) == 7, "anchor seed = qpsk seed");

  /* ── Gate-0: render("{}") ≡ full compose, bit-for-bit ── */
  DP_REQUIRE_MSG (compose_collect (json, ref) == L, "compose baseline");
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{}", base) == L, "render baseline");
  DP_REQUIRE_MSG (memcmp (ref, base, bytes) == 0,
                  "GATE-0: render({}) == compose");
  /* NULL overrides is the same as an empty object. */
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, NULL, got) == L, "render NULL");
  DP_REQUIRE_MSG (memcmp (base, got, bytes) == 0,
                  "render(NULL) == render({})");

  /* ── SNR axis: at(6, anchor_seed) ≡ compose(scene @ snr=6) ── */
  char *json6 = scene_json (6.0, 0.0, 0.0);
  DP_REQUIRE_MSG (compose_collect (json6, ref) == L, "compose snr=6");
  DP_REQUIRE_MSG (
      dp_wfm_plan_at (p, 6.0, dp_wfm_plan_anchor_seed (p), got) == L, "at(6)");
  DP_REQUIRE_MSG (memcmp (ref, got, bytes) == 0,
                  "SNR: at(6,anchor) == compose@6");
  /* render('{"snr":6}') takes the same path. */
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"snr\":6.0}", got) == L,
                  "render snr=6");
  DP_REQUIRE_MSG (memcmp (ref, got, bytes) == 0,
                  "SNR: render(snr=6) == compose@6");
  free (json6);

  /* ── gain axis (non-anchor): moving the clean tone leaves the floor put ──
   */
  char *jsong = scene_json (12.0, 0.0, -6.0);
  DP_REQUIRE_MSG (compose_collect (jsong, ref) == L, "compose tone=-6");
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"gains\":[0.0,-6.0]}", got) == L,
                  "render gain");
  DP_REQUIRE_MSG (memcmp (ref, got, bytes) == 0,
                  "GAIN: render(tone=-6) == compose");
  free (jsong);

  /* ── phase: φ=0 is the identity; a nonzero φ is a defined transform ── */
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"phases\":[0.0,0.0]}", got) == L,
                  "phase 0");
  DP_REQUIRE_MSG (memcmp (base, got, bytes) == 0, "PHASE: φ=0 == baseline");
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"phases\":[1.5,0.0]}", got) == L,
                  "phase π/2");
  DP_REQUIRE_MSG (any_diff (base, got), "PHASE: φ≠0 changes the output");

  /* ── enable: all-on is baseline; all-off leaves only the noise floor ── */
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"enable\":[true,true]}", got) == L,
                  "enable on");
  DP_REQUIRE_MSG (memcmp (base, got, bytes) == 0,
                  "ENABLE: all-on == baseline");
  DP_REQUIRE_MSG (dp_wfm_plan_render (p, "{\"enable\":[false,false]}", got)
                      == L,
                  "en off");
  DP_REQUIRE_MSG (any_diff (base, got), "ENABLE: all-off drops the signal");

  /* ── determinism + Monte-Carlo seed independence ── */
  DP_REQUIRE_MSG (dp_wfm_plan_at (p, 6.0, 42, ref) == L, "at seed 42");
  DP_REQUIRE_MSG (dp_wfm_plan_at (p, 6.0, 42, got) == L, "at seed 42 again");
  DP_REQUIRE_MSG (memcmp (ref, got, bytes) == 0,
                  "DETERMINISM: at is repeatable");
  DP_REQUIRE_MSG (dp_wfm_plan_at (p, 6.0, 99, got) == L, "at seed 99");
  DP_REQUIRE_MSG (any_diff (ref, got), "SEED: a new seed draws new noise");

  /* ── #2645: a seed above 2^32-1 is refused, not cut to its low bits ──
   * (42 + 2^32 used to draw exactly seed 42's realization). */
  DP_REQUIRE_MSG (dp_wfm_plan_at (p, 6.0, 42ull + (1ull << 32), got) == 0,
                  "at refuses a 33-bit seed");
  DP_REQUIRE_MSG (dp_wfm_plan_at (p, 6.0, UINT32_MAX, got) == L,
                  "at takes the largest 32-bit seed");

  /* ── #2645: an override render() cannot honour is refused with a reason,
   * never rendered as the baseline. Each row names the reason it gets. ── */
  {
    static const struct
    {
      const char *json, *why;
    } bad[] = {
      { "} not json {", DP_WFM_PLAN_WHY_NOT_OBJECT },
      { "[1, 2]", DP_WFM_PLAN_WHY_NOT_OBJECT },
      { "{\"gain\":[0.0,-6.0]}", DP_WFM_PLAN_WHY_UNKNOWN_KEY },
      { "{\"gains\":[0.0]}", DP_WFM_PLAN_WHY_ARRAY_LEN },
      { "{\"gains\":-6.0}", DP_WFM_PLAN_WHY_ARRAY_LEN },
      { "{\"phases\":[0.0,0.0,0.0]}", DP_WFM_PLAN_WHY_ARRAY_LEN },
      { "{\"enable\":[true]}", DP_WFM_PLAN_WHY_ARRAY_LEN },
      { "{\"gains\":[0.0,\"x\"]}", DP_WFM_PLAN_WHY_NUMBER },
      { "{\"phases\":[null,0.0]}", DP_WFM_PLAN_WHY_NUMBER },
      { "{\"enable\":[true,\"on\"]}", DP_WFM_PLAN_WHY_ENABLE },
      { "{\"snr\":\"6\"}", DP_WFM_PLAN_WHY_SNR },
      { "{\"seed\":\"7\"}", DP_WFM_PLAN_WHY_SEED },
      { "{\"seed\":-1}", DP_WFM_PLAN_WHY_SEED },
      { "{\"seed\":2.5}", DP_WFM_PLAN_WHY_SEED },
      { "{\"seed\":4294967296}", DP_WFM_PLAN_WHY_SEED },
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
      {
        const char *why = NULL;
        DP_REQUIRE_MSG (dp_wfm_plan_check_overrides_why (p, bad[i].json, &why)
                            == DP_ERR_INVALID,
                        bad[i].json);
        DP_REQUIRE_MSG (why && strcmp (why, bad[i].why) == 0, bad[i].json);
        DP_REQUIRE_MSG (dp_wfm_plan_check_overrides (p, bad[i].json)
                            == DP_ERR_INVALID,
                        bad[i].json);
        DP_REQUIRE_MSG (dp_wfm_plan_render (p, bad[i].json, got) == 0,
                        bad[i].json);
      }
    /* What render() accepts, the check accepts, why left NULL. */
    static const char *good[]
        = { "", "{}",
            "{\"gains\":[0.0,-6.0],\"phases\":[0,0],\"enable\":[1,false]}",
            "{\"snr\":6.0,\"seed\":4294967295}" };
    for (size_t i = 0; i < sizeof good / sizeof good[0]; i++)
      {
        const char *why = "unset";
        DP_REQUIRE_MSG (dp_wfm_plan_check_overrides_why (p, good[i], &why)
                            == DP_OK,
                        good[i]);
        DP_REQUIRE_MSG (why == NULL, good[i]);
        DP_REQUIRE_MSG (dp_wfm_plan_render (p, good[i], got) == L, good[i]);
      }
    DP_REQUIRE_MSG (dp_wfm_plan_check_overrides_why (NULL, "{}", NULL)
                        == DP_ERR_INVALID,
                    "a NULL Plan is refused");
  }

  /* ── rejects: out-of-scope specs prepare to NULL ── */
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (NULL) == NULL, "reject NULL");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare ("} not json {") == NULL,
                  "reject bad json");

  /* a ranged per-source field is still rejected (its cached render would be
   * ambiguous) */
  dp_wfm_source_t  ranged_src = { .type      = 4,
                                  .snr       = 12.0,
                                  .seed      = 7,
                                  .sps       = 8,
                                  .pn_length = 7,
                                  .ranged    = DP_WFM_RANGE_SNR,
                                  .snr_hi    = 20.0 };
  dp_wfm_segment_t rseg       = {
    .sources = &ranged_src, .n_sources = 1, .fs = 1e6, .num_samples = L
  };
  char *jranged = dp_wfm_spec_to_json (&rseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jranged, "ranged-source json");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (jranged) == NULL,
                  "reject ranged per-source field");
  free (jranged);

  /* a ranged on-time (num_samples) is still rejected: it would invalidate
   * the fixed-length signal cache. */
  dp_wfm_source_t plain_solo
      = { .type = 4, .snr = 12.0, .seed = 7, .sps = 8, .pn_length = 7 };
  dp_wfm_segment_t nseg = { .sources        = &plain_solo,
                            .n_sources      = 1,
                            .fs             = 1e6,
                            .num_samples    = L,
                            .ranged         = DP_WFM_RANGE_NUM_SAMPLES,
                            .num_samples_hi = 2 * L };
  char            *jnum = dp_wfm_spec_to_json (&nseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jnum, "ranged-num-samples json");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (jnum) == NULL,
                  "reject ranged num_samples");
  free (jnum);

  /* A zero on-time DERIVES it (doppler#1729): a plain segment's is
   * DP_WFM_NUM_SAMPLES_PLAIN, so the plan prepares at that length rather than
   * refusing an empty segment. */
  dp_wfm_segment_t zseg = {
    .sources = &plain_solo, .n_sources = 1, .fs = 1e6, .num_samples = 0
  };
  char *jzero = dp_wfm_spec_to_json (&zseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jzero, "zero-num-samples json");
  dp_wfm_plan_t *pzero = dp_wfm_plan_prepare (jzero);
  DP_REQUIRE_MSG (pzero && dp_wfm_plan_len (pzero) == DP_WFM_NUM_SAMPLES_PLAIN,
                  "num_samples == 0 derives the plain on-time");
  dp_wfm_plan_destroy (pzero);
  free (jzero);

  /* two noise sources in one segment, or a non-trailing noise source, are
   * both still rejected. */
  dp_wfm_source_t  noise_a = { .type = 1 /* DP_WFM_SYNTH_NOISE */, .seed = 5 };
  dp_wfm_source_t  noise_b = { .type = 1, .seed = 6 };
  dp_wfm_source_t  two_noise[2] = { noise_a, noise_b };
  dp_wfm_segment_t nnseg
      = { .sources = two_noise, .n_sources = 2, .fs = 1e6, .num_samples = L };
  char *jnn = dp_wfm_spec_to_json (&nnseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jnn, "two-noise json");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (jnn) == NULL,
                  "reject two noise sources");
  free (jnn);

  dp_wfm_source_t  leading_noise[2] = { noise_a, plain_solo };
  dp_wfm_segment_t lnseg            = {
    .sources = leading_noise, .n_sources = 2, .fs = 1e6, .num_samples = L
  };
  char *jln = dp_wfm_spec_to_json (&lnseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jln, "leading-noise json");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (jln) == NULL,
                  "reject non-trailing noise source");
  free (jln);

  /* differing per-segment sample rates are rejected: Plan assumes one
   * global fs. */
  dp_wfm_segment_t fsdiff[2] = {
    { .sources = &plain_solo, .n_sources = 1, .fs = 1e6, .num_samples = L },
    { .sources = &plain_solo, .n_sources = 1, .fs = 2e6, .num_samples = L },
  };
  char *jfsdiff = dp_wfm_spec_to_json (fsdiff, 2, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jfsdiff, "differing-fs json");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (jfsdiff) == NULL,
                  "reject differing per-segment fs");
  free (jfsdiff);

  /* an unbounded repeat/continuous scene has no fixed capacity. */
  char *jrepeat = dp_wfm_spec_to_json (&nseg, 1, /*repeat=*/1, 0, 0, 0.0);
  DP_REQUIRE_MSG (jrepeat, "repeat json");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (jrepeat) == NULL,
                  "reject repeat=true scene");
  free (jrepeat);
  char *jcont = dp_wfm_spec_to_json (&nseg, 1, 0, /*continuous=*/1, 0, 0.0);
  DP_REQUIRE_MSG (jcont, "continuous json");
  DP_REQUIRE_MSG (dp_wfm_plan_prepare (jcont) == NULL,
                  "reject continuous=true scene");
  free (jcont);

  /* anchor_seed: NULL plan, and a fully clean (no-noise) scene, both == 0. */
  DP_REQUIRE_MSG (dp_wfm_plan_anchor_seed (NULL) == 0,
                  "anchor_seed(NULL) == 0");
  dp_wfm_source_t  clean_solo = { .type = 4,
                                  .snr  = 100.0, /* clean: no noise at all */
                                  .seed = 41,
                                  .sps  = 8,
                                  .pn_length = 7 };
  dp_wfm_segment_t cseg       = {
    .sources = &clean_solo, .n_sources = 1, .fs = 1e6, .num_samples = L
  };
  char *jclean = dp_wfm_spec_to_json (&cseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jclean, "clean json");
  dp_wfm_plan_t *pclean = dp_wfm_plan_prepare (jclean);
  DP_REQUIRE_MSG (pclean, "accept clean (no-noise) scene");
  DP_REQUIRE_MSG (dp_wfm_plan_anchor_seed (pclean) == 0,
                  "anchor_seed == 0 for a no-noise scene");

  /* #1695: a clean scene has no noise floor for an snr to move. at() and a
   * render "snr" key used to return the clean signal at EVERY snr, so a BER
   * sweep over it read a perfect receiver; now both are refused, 0 samples
   * and `out` untouched, and dp_wfm_plan_check_snr says so. What still has a
   * meaning on a clean scene -- the baseline, and a seed (which redraws a
   * ranged gap) -- still renders. The sentinel makes "untouched" evidence. */
  DP_REQUIRE_MSG (dp_wfm_plan_check_snr (pclean) == DP_ERR_INVALID,
                  "CLEAN: check_snr refuses a scene with no noise");
  DP_REQUIRE_MSG (dp_wfm_plan_check_snr (NULL) == DP_ERR_INVALID,
                  "CLEAN: check_snr(NULL) refuses");
  for (size_t i = 0; i < L; i++)
    got[i] = 1.0f + 2.0f * I;
  DP_REQUIRE_MSG (dp_wfm_plan_at (pclean, 6.0, 1, got) == 0,
                  "CLEAN: at(snr) is refused: 0 samples");
  DP_REQUIRE_MSG (dp_wfm_plan_render (pclean, "{\"snr\":6.0}", got) == 0,
                  "CLEAN: render({snr}) is refused: 0 samples");
  for (size_t i = 0; i < L; i++)
    DP_REQUIRE_MSG (got[i] == 1.0f + 2.0f * I,
                    "CLEAN: a refused draw leaves out untouched");
  DP_REQUIRE_MSG (dp_wfm_plan_render (pclean, "{}", got) == L,
                  "CLEAN: the baseline still renders");
  DP_REQUIRE_MSG (dp_wfm_plan_render (pclean, "{\"seed\":5}", got) == L,
                  "CLEAN: a seed alone still renders");
  dp_wfm_plan_destroy (pclean);
  free (jclean);

  /* ── bundled: a lone source carrying its own real SNR is now accepted;
   * its AWGN is baked into a per-instance noise-reconstruction synth, not a
   * separable external multiply (see wfm_plan.c's BUNDLED mode). ── */
  dp_wfm_source_t solo
      = { .type = 4, .snr = 12.0, .seed = 7, .sps = 8, .pn_length = 7 };
  dp_wfm_segment_t sseg
      = { .sources = &solo, .n_sources = 1, .fs = 1e6, .num_samples = L };
  char *jsolo = dp_wfm_spec_to_json (&sseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jsolo, "solo json");
  DP_REQUIRE_MSG (compose_collect (jsolo, ref) == L, "compose solo baseline");
  dp_wfm_plan_t *psolo = dp_wfm_plan_prepare (jsolo);
  DP_REQUIRE_MSG (psolo, "accept bundled noisy source");
  DP_REQUIRE_MSG (dp_wfm_plan_check_snr (psolo) == DP_OK,
                  "NOISY: check_snr accepts a scene with a noisy source");
  DP_REQUIRE_MSG (dp_wfm_plan_n_sources (psolo) == 1,
                  "bundled n_sources == 1");
  DP_REQUIRE_MSG (dp_wfm_plan_render (psolo, "{}", got) == L,
                  "bundled render baseline");
  DP_REQUIRE_MSG (memcmp (ref, got, bytes) == 0,
                  "BUNDLED: render({}) == compose(solo)");

  dp_wfm_source_t solo9 = solo;
  solo9.snr             = 9.0;
  dp_wfm_segment_t sseg9
      = { .sources = &solo9, .n_sources = 1, .fs = 1e6, .num_samples = L };
  char *jsolo9 = dp_wfm_spec_to_json (&sseg9, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jsolo9, "solo9 json");
  DP_REQUIRE_MSG (compose_collect (jsolo9, ref) == L, "compose solo@snr=9");
  DP_REQUIRE_MSG (dp_wfm_plan_render (psolo, "{\"snr\":9.0}", got) == L,
                  "bundled render snr=9");
  DP_REQUIRE_MSG (memcmp (ref, got, bytes) == 0,
                  "BUNDLED SNR: render(snr=9) == compose(solo@9)");
  free (jsolo9);

  /* an enable override on a bundled segment drops both its signal AND its
   * (baked-in) noise -- the whole synth's contribution, exactly like the
   * composer's own external gain[0] would. */
  DP_REQUIRE_MSG (dp_wfm_plan_render (psolo, "{\"enable\":[false]}", got) == L,
                  "bundled render disabled");
  for (size_t i = 0; i < L; i++)
    DP_REQUIRE_MSG (got[i] == 0.0f,
                    "BUNDLED ENABLE: disabling zeroes the output");

  dp_wfm_plan_destroy (psolo);
  free (jsolo);

  /* A bundled source with a NON-ZERO level. Every bundled check above leaves
   * level at 0, i.e. gain exactly 1.0, where scaling the cached signal and
   * the reconstructed noise separately is trivially exact — so none of them
   * can see g*sig + g*noise drifting an ULP from the composer's single
   * g*(sig+noise). This is that case: at -3 dB it used to mismatch on ~2/3 of
   * the samples (max |diff| 1.7e-7). */
  dp_wfm_source_t solo_lvl = solo;
  solo_lvl.level           = -3.0;
  dp_wfm_segment_t sseg_lvl
      = { .sources = &solo_lvl, .n_sources = 1, .fs = 1e6, .num_samples = L };
  char *jlvl = dp_wfm_spec_to_json (&sseg_lvl, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jlvl, "solo level json");
  DP_REQUIRE_MSG (compose_collect (jlvl, ref) == L, "compose solo@level=-3");
  dp_wfm_plan_t *plvl = dp_wfm_plan_prepare (jlvl);
  DP_REQUIRE_MSG (plvl, "prepare bundled @ level=-3");
  DP_REQUIRE_MSG (dp_wfm_plan_render (plvl, "{}", got) == L,
                  "bundled level render");
  DP_REQUIRE_MSG (
      memcmp (ref, got, bytes) == 0,
      "BUNDLED LEVEL: render({}) == compose(solo @ -3 dB), bit-for-bit");

  /* The same, with an SNR override: the noise is rebuilt at the new SNR and
   * still has to ride through the one shared multiply. */
  dp_wfm_source_t solo_lvl9 = solo_lvl;
  solo_lvl9.snr             = 9.0;
  dp_wfm_segment_t sseg_lvl9
      = { .sources = &solo_lvl9, .n_sources = 1, .fs = 1e6, .num_samples = L };
  char *jlvl9 = dp_wfm_spec_to_json (&sseg_lvl9, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jlvl9, "solo level snr json");
  DP_REQUIRE_MSG (compose_collect (jlvl9, ref) == L, "compose solo@-3,snr=9");
  DP_REQUIRE_MSG (dp_wfm_plan_render (plvl, "{\"snr\":9.0}", got) == L,
                  "bundled level render snr=9");
  DP_REQUIRE_MSG (
      memcmp (ref, got, bytes) == 0,
      "BUNDLED LEVEL SNR: render(snr=9) == compose(solo @ -3 dB, snr 9)");
  free (jlvl9);

  /* Disabling still zeroes the whole contribution (ext_gain 0 -> the scale
   * pass wipes signal and noise together). */
  DP_REQUIRE_MSG (dp_wfm_plan_render (plvl, "{\"enable\":[false]}", got) == L,
                  "bundled level render disabled");
  for (size_t i = 0; i < L; i++)
    DP_REQUIRE_MSG (got[i] == 0.0f,
                    "BUNDLED LEVEL ENABLE: disabling zeroes output");

  dp_wfm_plan_destroy (plvl);
  free (jlvl);

  /* ── multi-segment: two segments now accepted, byte-exact vs. a full
   * compose of the same 2-segment spec. ── */
  dp_wfm_source_t  tone2       = { .type      = 0,
                                   .freq      = 2e5,
                                   .snr       = 100.0,
                                   .seed      = 11,
                                   .sps       = 8,
                                   .pn_length = 7,
                                   .level     = -3.0 };
  dp_wfm_segment_t multiseg[2] = {
    { .sources     = &solo,
      .n_sources   = 1,
      .fs          = 1e6,
      .num_samples = L,
      .off_samples = 200 },
    { .sources = &tone2, .n_sources = 1, .fs = 1e6, .num_samples = L / 2 },
  };
  char *jmulti = dp_wfm_spec_to_json (multiseg, 2, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jmulti, "multi-seg json");
  size_t          multi_len = L + 200 + L / 2;
  float _Complex *mref      = malloc (multi_len * sizeof *mref);
  float _Complex *mgot      = malloc (multi_len * sizeof *mgot);
  DP_REQUIRE_MSG (mref && mgot, "multi alloc");
  dp_wfm_compose_state_t *mc = dp_wfm_compose_from_json (jmulti);
  DP_REQUIRE_MSG (mc, "multi compose parse");
  DP_REQUIRE_MSG (dp_wfm_compose_execute (mc, mref, multi_len) == multi_len,
                  "multi compose collect");
  dp_wfm_compose_destroy (mc);
  dp_wfm_plan_t *pmulti = dp_wfm_plan_prepare (jmulti);
  DP_REQUIRE_MSG (pmulti, "accept multi-segment");
  DP_REQUIRE_MSG (dp_wfm_plan_len (pmulti) == multi_len, "multi-segment len");
  DP_REQUIRE_MSG (dp_wfm_plan_n_sources (pmulti) == 2,
                  "multi-segment n_sources");
  DP_REQUIRE_MSG (dp_wfm_plan_render (pmulti, "{}", mgot) == multi_len,
                  "multi-segment render");
  DP_REQUIRE_MSG (memcmp (mref, mgot, multi_len * sizeof *mref) == 0,
                  "MULTI-SEGMENT: render({}) == compose(2 segs)");
  dp_wfm_plan_destroy (pmulti);
  free (jmulti);
  free (mref);
  free (mgot);

  /* ── repeats=N: a fixed-gap burst train, byte-exact vs. a full compose of
   * the same repeats=N spec (per-instance AWGN differs; signal is fixed). ──
   */
  dp_wfm_source_t rep_src
      = { .type = 4, .snr = 10.0, .seed = 21, .sps = 8, .pn_length = 7 };
  size_t           rep_gap = 64;
  size_t           n_rep   = 4;
  dp_wfm_segment_t repseg  = { .sources     = &rep_src,
                               .n_sources   = 1,
                               .fs          = 1e6,
                               .num_samples = L / 4,
                               .off_samples = rep_gap,
                               .repeats     = n_rep };
  char            *jrep    = dp_wfm_spec_to_json (&repseg, 1, 0, 0, 0, 0.0);
  size_t           rep_len = n_rep * (L / 4 + rep_gap);
  DP_REQUIRE_MSG (jrep, "repeats json");
  float _Complex *rref = malloc (rep_len * sizeof *rref);
  float _Complex *rgot = malloc (rep_len * sizeof *rgot);
  DP_REQUIRE_MSG (rref && rgot, "repeats alloc");
  dp_wfm_compose_state_t *rc = dp_wfm_compose_from_json (jrep);
  DP_REQUIRE_MSG (rc, "repeats compose parse");
  DP_REQUIRE_MSG (dp_wfm_compose_execute (rc, rref, rep_len) == rep_len,
                  "repeats compose collect");
  dp_wfm_compose_destroy (rc);
  dp_wfm_plan_t *prep = dp_wfm_plan_prepare (jrep);
  DP_REQUIRE_MSG (prep, "accept repeats");
  DP_REQUIRE_MSG (dp_wfm_plan_len (prep) == rep_len, "repeats len");
  DP_REQUIRE_MSG (dp_wfm_plan_render (prep, "{}", rgot) == rep_len,
                  "repeats render");
  DP_REQUIRE_MSG (memcmp (rref, rgot, rep_len * sizeof *rref) == 0,
                  "REPEATS: render({}) == compose(repeats=N)");
  /* Each instance's noise differs -- the 4 (equal-length) bursts are not
   * identical to each other. */
  DP_REQUIRE_MSG (
      memcmp (rgot, rgot + (L / 4 + rep_gap), (L / 4) * sizeof *rgot) != 0,
      "REPEATS: instance 0 and instance 1 AWGN differ");
  dp_wfm_plan_destroy (prep);
  free (jrep);
  free (rref);
  free (rgot);

  /* ── ranged gap + repeats: baseline (no seed override) reproduces a full
   * compose bit-for-bit (epoch 0, each segment's own dseed); a seed
   * override redraws the gap length, changing the materialized length. ── */
  dp_wfm_source_t rgsrc
      = { .type = 4, .snr = 10.0, .seed = 33, .sps = 8, .pn_length = 7 };
  dp_wfm_segment_t rgseg
      = { .sources          = &rgsrc,
          .n_sources        = 1,
          .fs               = 1e6,
          .num_samples      = L / 4,
          .off_samples      = 32,
          .off_samples_hi   = 256,
          .delay_samples    = 16,
          .delay_samples_hi = 128,
          .ranged  = DP_WFM_RANGE_OFF_SAMPLES | DP_WFM_RANGE_DELAY_SAMPLES,
          .repeats = 3 };
  char *jrg = dp_wfm_spec_to_json (&rgseg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (jrg, "ranged-gap json");
  dp_wfm_compose_state_t *rgc = dp_wfm_compose_from_json (jrg);
  DP_REQUIRE_MSG (rgc, "ranged-gap compose parse");
  float _Complex rgref[8192];
  size_t rg_len = dp_wfm_compose_execute (rgc, rgref, 8192);
  DP_REQUIRE_MSG (rg_len > 0 && rg_len < 8192, "ranged-gap compose collect");
  dp_wfm_compose_destroy (rgc);
  dp_wfm_plan_t *prg = dp_wfm_plan_prepare (jrg);
  DP_REQUIRE_MSG (prg, "accept ranged gap");
  DP_REQUIRE_MSG (dp_wfm_plan_len (prg) >= rg_len,
                  "ranged-gap len is a worst-case capacity");
  float _Complex rgbuf[8192];
  size_t rg_got = dp_wfm_plan_render (prg, "{}", rgbuf);
  DP_REQUIRE_MSG (rg_got == rg_len, "RANGED GAP: baseline length == compose");
  DP_REQUIRE_MSG (memcmp (rgref, rgbuf, rg_len * sizeof *rgref) == 0,
                  "RANGED GAP: render({}) == compose (epoch-0 draw matches)");
  size_t rg_len1 = dp_wfm_plan_render (prg, "{\"seed\":101}", rgbuf);
  size_t rg_len2 = dp_wfm_plan_render (prg, "{\"seed\":202}", rgbuf);
  DP_REQUIRE_MSG (rg_len1 > 0 && rg_len2 > 0, "seeded renders produce output");
  DP_REQUIRE_MSG (rg_len1 != rg_len2 || rg_len1 != rg_got,
                  "RANGED GAP: a seed override redraws the gap length");
  dp_wfm_plan_destroy (prg);
  free (jrg);

  /* ── save / restore ────────────────────────────────────────────────────
   * A restored Plan renders bit-identically to the original; a fingerprint
   * mismatch rebuilds from the embedded spec (never NULL, never wrong); a
   * corrupt/truncated blob is rejected. */
  {
    size_t blen = dp_wfm_plan_save_bytes (p);
    DP_REQUIRE_MSG (blen > 0, "save_bytes > 0");
    uint8_t *blob = malloc (blen);
    DP_REQUIRE_MSG (blob, "alloc blob");
    DP_REQUIRE_MSG (dp_wfm_plan_save (p, blob) == blen,
                    "save returns bytes written");

    dp_wfm_plan_t *pr = dp_wfm_plan_restore (blob, blen);
    DP_REQUIRE_MSG (pr, "restore");
    DP_REQUIRE_MSG (dp_wfm_plan_len (pr) == L
                        && dp_wfm_plan_n_sources (pr) == 2,
                    "restore: structure matches the spec");
    DP_REQUIRE_MSG (dp_wfm_plan_render (pr, "{}", got) == L,
                    "restore render baseline");
    DP_REQUIRE_MSG (memcmp (base, got, bytes) == 0,
                    "SAVE/RESTORE: baseline is bit-exact");
    char *j6 = scene_json (6.0, 0.0, 0.0);
    DP_REQUIRE_MSG (compose_collect (j6, ref) == L, "compose snr=6 (restore)");
    DP_REQUIRE_MSG (dp_wfm_plan_at (pr, 6.0, dp_wfm_plan_anchor_seed (pr), got)
                        == L,
                    "restore at(6)");
    DP_REQUIRE_MSG (
        memcmp (ref, got, bytes) == 0,
        "SAVE/RESTORE: an override on the restored Plan is bit-exact");
    free (j6);
    dp_wfm_plan_destroy (pr);

    /* Fingerprint mismatch (corrupt the dsp_hash at offset 8): the fast path
     * is refused and the Plan is rebuilt from the embedded spec — still exact.
     */
    blob[8] ^= 0xFFu;
    dp_wfm_plan_t *pm = dp_wfm_plan_restore (blob, blen);
    DP_REQUIRE_MSG (pm, "restore rebuilds on fingerprint mismatch (not NULL)");
    DP_REQUIRE_MSG (dp_wfm_plan_render (pm, "{}", got) == L,
                    "rebuilt render baseline");
    DP_REQUIRE_MSG (memcmp (base, got, bytes) == 0,
                    "SAVE/RESTORE: fingerprint-mismatch rebuild is bit-exact");
    dp_wfm_plan_destroy (pm);
    blob[8] ^= 0xFFu; /* undo */

    /* Malformed / truncated blobs are rejected outright. */
    uint8_t m0 = blob[0];
    blob[0]    = 'X';
    DP_REQUIRE_MSG (dp_wfm_plan_restore (blob, blen) == NULL,
                    "reject bad magic");
    blob[0] = m0;
    DP_REQUIRE_MSG (dp_wfm_plan_restore (blob, 10) == NULL,
                    "reject truncated blob");
    DP_REQUIRE_MSG (!test_restore_forged_table (p, base),
                    "a forged table never crashes the restore (#2962)");

    free (blob);

    /* dump/load: the file round-trip renders bit-identically. */
    const char *path = "test_wfm_plan_dump.bin";
    DP_REQUIRE_MSG (dp_wfm_plan_dump (p, path) == 0, "dump to file");
    dp_wfm_plan_t *pl = dp_wfm_plan_load (path);
    DP_REQUIRE_MSG (pl, "load from file");
    DP_REQUIRE_MSG (dp_wfm_plan_render (pl, "{}", got) == L,
                    "loaded render baseline");
    DP_REQUIRE_MSG (memcmp (base, got, bytes) == 0,
                    "DUMP/LOAD: baseline bit-exact");
    dp_wfm_plan_destroy (pl);
    remove (path);
    DP_REQUIRE_MSG (dp_wfm_plan_load ("no_such_wfm_plan_file.bin") == NULL,
                    "load of a missing file is NULL");
  }

  /* ── a Doppler source is SERVED, and to the bit (gh-1109) ───────────────
   * The cache holds the signal BEFORE the channel; the channel runs at render
   * time over it, through the composer's own renderer. So a source carrying
   * clock Doppler is accepted and the render is compose(), sample for sample,
   * across what the old refusal cited: the gap carries the burst's ring-out
   * and a leading delay advances the geometry, both of which only exist with a
   * gap and a delay in the scene -- hence both below, and repeats, which is
   * where PERSIST differs from PER_INSTANCE.
   *
   * Each case moves ONE field off an accepted baseline, and asserts the
   * serialized spec actually CARRIES it, because an equality test over a key
   * the writer silently drops passes for the wrong reason. */
  {
    enum
    {
      DGAP = 200,
      DDLY = 100,
      /* Repeats of a Doppler segment are always split, so these cases run
       * the instances CONCURRENTLY and still have to equal the serial
       * compose() to the bit. */
      DREP = 5,
      DCAP = (L + DGAP + DDLY) * DREP
    };
    dp_wfm_source_t  dsrc = { .type      = 0, /* clean tone */
                              .freq      = 1e5,
                              .snr       = 100.0,
                              .seed      = 5,
                              .sps       = 8,
                              .pn_length = 7 };
    dp_wfm_segment_t dseg = { .sources       = &dsrc,
                              .n_sources     = 1,
                              .fs            = 1e6,
                              .num_samples   = L,
                              .off_samples   = DGAP,
                              .delay_samples = DDLY,
                              .repeats       = DREP };

    /* The baseline this whole block is differential against. */
    char *jb = dp_wfm_spec_to_json (&dseg, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (jb, "doppler baseline json");
    dp_wfm_plan_t *pb = dp_wfm_plan_prepare (jb);
    DP_REQUIRE_MSG (pb, "DOPPLER: the same scene with NO doppler is ACCEPTED");
    dp_wfm_plan_destroy (pb);
    free (jb);

    float _Complex *dref = malloc (DCAP * sizeof *dref);
    float _Complex *dgot = malloc (DCAP * sizeof *dgot);
    DP_REQUIRE_MSG (dref && dgot, "doppler buffers");

    /* [offset, rate, lifetime] per case. */
    static const struct
    {
      double      ppm, rate;
      int         persist;
      const char *key, *name;
    } cases[] = {
      { 5.0, 0.0, 0, "\"doppler\"", "a constant offset" },
      { 0.0, 500.0, 0, "\"doppler_rate\"", "a rate alone" },
      { 5.0, 300.0, 1, "\"doppler_lifetime\"", "persist, offset and rate" },
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++)
      {
        dsrc.doppler          = cases[i].ppm;
        dsrc.doppler_rate     = cases[i].rate;
        dsrc.carrier_hz       = 2.2e9;
        dsrc.doppler_lifetime = cases[i].persist ? DP_WFM_DOPPLER_PERSIST : 0;
        char *jd              = dp_wfm_spec_to_json (&dseg, 1, 0, 0, 0, 0.0);
        DP_REQUIRE_MSG (jd && strstr (jd, cases[i].key),
                        "doppler json carries the field (else vacuous)");
        dp_wfm_plan_t *pd = dp_wfm_plan_prepare (jd);
        DP_REQUIRE_MSG (pd, "DOPPLER: a Doppler source is ACCEPTED");
        size_t nref = compose_n (jd, dref, DCAP);
        size_t ngot = dp_wfm_plan_render (pd, "{}", dgot);
        printf ("  doppler %-26s plan %zu / compose %zu samples\n",
                cases[i].name, ngot, nref);
        DP_REQUIRE_MSG (nref == (size_t)DCAP && ngot == nref,
                        "DOPPLER: same length as compose()");
        {
          /* Where it first diverges, not just THAT it does: a bit-exactness
           * failure with no index is a debugging session. */
          size_t first = nref;
          for (size_t j = 0; j < nref; j++)
            if (memcmp (&dref[j], &dgot[j], sizeof *dref) != 0)
              {
                first = j;
                break;
              }
          if (first < nref)
            printf (
                "  first divergence at %zu: compose (%g,%g) plan (%g,%g)\n",
                first, crealf (dref[first]), cimagf (dref[first]),
                crealf (dgot[first]), cimagf (dgot[first]));
          DP_REQUIRE_MSG (first == nref,
                          "DOPPLER: the render is compose(), bit for bit");
        }
        dp_wfm_plan_destroy (pd);
        free (jd);
      }
    free (dref);
    free (dgot);
    dsrc.doppler          = 0.0;
    dsrc.doppler_rate     = 0.0;
    dsrc.doppler_lifetime = 0;

    /* THE EDGE: a lifetime on a source with zero doppler and zero
     * doppler_rate builds no channel; it must be accepted as it always was.
     * PERSIST is the only lifetime the writer serializes. */
    dsrc.doppler_lifetime = DP_WFM_DOPPLER_PERSIST;
    char *jl              = dp_wfm_spec_to_json (&dseg, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (jl && strstr (jl, "\"doppler_lifetime\""),
                    "lifetime json carries the field (else vacuous)");
    dp_wfm_plan_t *pl2 = dp_wfm_plan_prepare (jl);
    DP_REQUIRE_MSG (pl2, "DOPPLER: a lifetime with zero doppler builds no "
                         "channel and is ACCEPTED");
    dp_wfm_plan_destroy (pl2);
    free (jl);
    dsrc.doppler_lifetime = 0;
  }

  /* The ONE refusal that remains: a BACKGROUND source with Doppler. The fold
   * sums background sources into a single composite before the render, and a
   * channel is per source -- it cannot be applied to a sum. */
  {
    dp_wfm_source_t s[2];
    memset (s, 0, sizeof s);
    s[0] = (dp_wfm_source_t){ .type       = 0,
                              .freq       = 1e5,
                              .snr        = 100.0,
                              .seed       = 5,
                              .sps        = 8,
                              .pn_length  = 7,
                              .level      = -24.0,
                              .background = 1,
                              .doppler    = 5.0,
                              .carrier_hz = 2.2e9 };
    s[1] = (dp_wfm_source_t){
      .type = 4, .snr = 12.0, .seed = 9, .sps = 8, .pn_length = 7
    };
    dp_wfm_segment_t g
        = { .sources = s, .n_sources = 2, .fs = 1e6, .num_samples = L };
    char *jbg = dp_wfm_spec_to_json (&g, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (jbg && strstr (jbg, "\"background\""),
                    "background json carries the field (else vacuous)");
    DP_REQUIRE_MSG (dp_wfm_plan_prepare (jbg) == NULL,
                    "DOPPLER: a BACKGROUND source with doppler is refused");
    s[0].doppler = 0.0; /* the same scene without the channel is accepted */
    free (jbg);
    jbg                = dp_wfm_spec_to_json (&g, 1, 0, 0, 0, 0.0);
    dp_wfm_plan_t *pbg = dp_wfm_plan_prepare (jbg);
    DP_REQUIRE_MSG (pbg, "DOPPLER: the same background scene, no doppler, "
                         "is ACCEPTED");
    dp_wfm_plan_destroy (pbg);
    free (jbg);
  }

  /* ── len() is a CAPACITY and the tail is zero padding ───────────────────
   * The header's allocation contract: render()/at() write up to
   * dp_wfm_plan_len() samples, return the ACTUAL length of that draw, and
   * everything past the return value is ZERO — not stale. A caller sizes one
   * buffer at len() and reuses it across draws, so a tail still holding the
   * previous (longer) draw would read as signal. Pre-filling with a sentinel
   * is what makes this non-vacuous: an untouched buffer is not evidence. */
  {
    dp_wfm_source_t psrc
        = { .type = 4, .snr = 10.0, .seed = 33, .sps = 8, .pn_length = 7 };
    dp_wfm_segment_t pseg
        = { .sources          = &psrc,
            .n_sources        = 1,
            .fs               = 1e6,
            .num_samples      = L / 4,
            .off_samples      = 32,
            .off_samples_hi   = 512,
            .delay_samples    = 16,
            .delay_samples_hi = 256,
            .ranged  = DP_WFM_RANGE_OFF_SAMPLES | DP_WFM_RANGE_DELAY_SAMPLES,
            .repeats = 3 };
    char *jp = dp_wfm_spec_to_json (&pseg, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (jp, "pad json");
    dp_wfm_plan_t *pp = dp_wfm_plan_prepare (jp);
    DP_REQUIRE_MSG (pp, "pad prepare");
    size_t cap = dp_wfm_plan_len (pp);
    DP_REQUIRE_MSG (cap > 0 && cap <= 8192, "pad capacity fits the buffer");

    float _Complex *pbuf = malloc (cap * sizeof *pbuf);
    DP_REQUIRE_MSG (pbuf, "alloc pad buffer");

    /* Find a draw genuinely SHORTER than the capacity — the precondition the
       claim is about. Every gap at its `hi` bound would pad nothing. */
    size_t drawn = 0;
    for (size_t s = 1; s <= 64 && drawn == 0; s++)
      {
        char ov[64];
        snprintf (ov, sizeof ov, "{\"seed\":%zu}", s);
        for (size_t i = 0; i < cap; i++)
          pbuf[i] = 1.0f + 2.0f * I; /* sentinel: never a valid pad */
        size_t got_s = dp_wfm_plan_render (pp, ov, pbuf);
        if (got_s > 0 && got_s < cap)
          drawn = got_s;
      }
    DP_REQUIRE_MSG (drawn > 0,
                    "PAD: a short draw exists (else the claim is vacuous)");

    size_t nonzero = 0;
    for (size_t i = drawn; i < cap; i++)
      if (crealf (pbuf[i]) != 0.0f || cimagf (pbuf[i]) != 0.0f)
        nonzero++;
    DP_REQUIRE_MSG (nonzero == 0,
                    "PAD: every sample past the returned length is zero");

    /* And the same for at(), the scalar fast path. */
    for (size_t i = 0; i < cap; i++)
      pbuf[i] = 1.0f + 2.0f * I;
    size_t at_got = dp_wfm_plan_at (pp, 6.0, 12345u, pbuf);
    DP_REQUIRE_MSG (at_got > 0 && at_got <= cap, "PAD: at() draw within cap");
    size_t at_nonzero = 0;
    for (size_t i = at_got; i < cap; i++)
      if (crealf (pbuf[i]) != 0.0f || cimagf (pbuf[i]) != 0.0f)
        at_nonzero++;
    DP_REQUIRE_MSG (at_nonzero == 0, "PAD: at() zero-pads its tail too");

    free (pbuf);
    dp_wfm_plan_destroy (pp);
    free (jp);
  }

  /* ── the lifecycle edges nothing else reaches ──────────────────────────
   * destroy(NULL) is a documented no-op; dump() reports an open/write error
   * rather than claiming success; a foreign-endian blob is rejected outright
   * (the buffers are native-endian POD, so reinterpreting them would be
   * silently wrong — the one thing save/restore promises never to be). */
  {
    dp_wfm_plan_destroy (
        NULL); /* documented no-op; a crash here is the test */

    DP_REQUIRE_MSG (dp_wfm_plan_dump (p, "no_such_dir_wfm_plan/x.bin") != 0,
                    "DUMP: an unopenable path reports failure, not success");

    size_t   eblen = dp_wfm_plan_save_bytes (p);
    uint8_t *eblob = malloc (eblen);
    DP_REQUIRE_MSG (eblob, "alloc endian blob");
    DP_REQUIRE_MSG (dp_wfm_plan_save (p, eblob) == eblen, "save endian blob");
    dp_wfm_plan_t *eok = dp_wfm_plan_restore (eblob, eblen);
    DP_REQUIRE_MSG (eok, "endian baseline: the untouched blob restores");
    dp_wfm_plan_destroy (eok);
    eblob[6] ^= 1u; /* the host-endian byte */
    DP_REQUIRE_MSG (
        dp_wfm_plan_restore (eblob, eblen) == NULL,
        "ENDIAN: a foreign-endian blob is refused, not reinterpreted");
    free (eblob);
  }

  dp_wfm_plan_destroy (p);
  free (json);
  free (ref);
  free (got);
  free (base);
  printf ("test_wfm_plan: all checks passed\n");
  return 0;
}
