/*
 * test_wfm_writer.c — raw/csv/BLUE writers + SigMF meta (Phase C).
 *
 * Uses tmpfile() (seekable) so the BLUE data_size patch-on-close is exercised.
 * Host is little-endian (x86), matching the writer's assumption.
 */
#include <errno.h>
#ifndef _WIN32
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#endif
#include "doppler/wfm_writer/wfm_writer_core.h"
#include "dp_test.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* read the whole tmpfile into buf, return byte length */
static size_t
slurp (FILE *fp, uint8_t *buf, size_t cap)
{
  fflush (fp);
  fseek (fp, 0, SEEK_SET);
  return fread (buf, 1, cap, fp);
}

/* close() must report a failed final flush, not discard it. fclose() is where
   buffered data actually reaches the disk, so its result IS the answer to "did
   the capture land"; ignoring it reported success for a file that never made
   it. Uses a read-only FILE so every write fails: the HCB write at open fails,
   the data writes fail, and the flush at close fails. */
static int
test_close_reports_a_failed_flush (void)
{
  const char *path = "dp_wr_ro.blue";
  FILE       *mk   = fopen (path, "wb"); /* create it, then reopen read-only */
  DP_REQUIRE_MSG (mk != NULL, "create");
  fclose (mk);

  FILE *ro = fopen (path, "rb"); /* writes on this stream cannot succeed */
  DP_REQUIRE_MSG (ro != NULL, "reopen read-only");
  dp_wfm_writer_state_t *w
      = dp_wfm_writer_open (ro, DP_WFM_FT_RAW, 0, 0, 1e6, 0.0, 0, 0.0);
  if (w)
    {
      float _Complex x[16];
      for (size_t i = 0; i < 16; i++)
        x[i] = 0.5f + 0.25f * (float _Complex)I;
      DP_CHECK (dp_wfm_writer_error (w) == NULL);
      dp_wfm_writer_write (w, x, 16);
      DP_CHECK_MSG (dp_wfm_writer_flush (w) != 0 && errno != 0,
                    "flush says why");
      errno = 0;
      DP_CHECK_MSG (dp_wfm_writer_write (w, x, 16) == 0 && errno != 0,
                    "nothing is taken after a failure, and it says why");
      DP_CHECK (dp_wfm_writer_error (w) != NULL);
      /* The caller owns `ro`, so close() fflush()es rather than fclose()ing --
         either way a stream that cannot be written must not report success. */
      DP_REQUIRE_MSG (dp_wfm_writer_close (w) != 0,
                      "close reports the failed flush");
    }
  fclose (ro);
  remove (path);
  return 0;
}

/* Read a whole file into @p out (NUL-terminated). Returns 0 if it opened. */
static int
slurp_path (const char *path, char *out, size_t cap)
{
  FILE *f = fopen (path, "rb");
  if (!f)
    return -1;
  size_t n = fread (out, 1, cap - 1, f);
  out[n]   = 0;
  fclose (f);
  return 0;
}

static int
file_exists (const char *path)
{
  FILE *f = fopen (path, "rb");
  if (f)
    fclose (f);
  return f != NULL;
}

/* Clear every path a block will assert about, BEFORE it writes any of them.
   Half these checks are "this file must NOT exist", and a CHECK that fails
   leaves its block's remove() calls unreached -- so without this, one genuine
   failure poisons every later run in the same directory into failing for a
   reason that has nothing to do with the code. (Found by mutation-testing:
   a deliberately broken name derivation failed, and the NEXT mutation then
   reported that same stale failure instead of its own.) */
static void
clear (const char *const *paths, size_t n)
{
  for (size_t i = 0; i < n; i++)
    remove (paths[i]);
}

/* Raw and CSV take fs/fc/t0 and have nowhere to put them, so they used to
   discard the caller's own metadata and hand back a file nobody could
   interpret. A path-opened writer now keeps them in a sidecar. */
static int
test_raw_csv_sidecar (void)
{
  float _Complex xs[2] = { 0.25f + 0.5f * I, -0.25f - 0.5f * I };

  /* raw: everything stated, everything recorded. */
  {
    static const char *const mine[]
        = { "dp_wr_side.raw", "dp_wr_side.raw.sigmf-meta",
            "dp_wr_side.sigmf-meta" };
    clear (mine, 3);
    const char            *path = "dp_wr_side.raw";
    dp_wfm_writer_state_t *w    = dp_wfm_writer_create (
        path, 2.4e6, DP_WFM_FT_RAW, 0, 0, 1.2e9, 2, 0.0, 1785903330.0, true);
    DP_REQUIRE_MSG (w, "raw create");
    DP_REQUIRE_MSG (dp_wfm_writer_write (w, xs, 2) == 2, "raw write");
    DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "raw close");

    /* APPENDED, not swapped -- see dp_wfm_meta_path. */
    char json[4096];
    DP_REQUIRE_MSG (slurp_path ("dp_wr_side.raw.sigmf-meta", json, sizeof json)
                        == 0,
                    "the sidecar is <path>.sigmf-meta, beside the capture");
    DP_REQUIRE_MSG (!file_exists ("dp_wr_side.sigmf-meta"),
                    "and NOT <base>.sigmf-meta, which a real pair would own");
    DP_REQUIRE_MSG (strstr (json, "\"core:sample_rate\":2400000"),
                    "fs recorded");
    DP_REQUIRE_MSG (strstr (json, "\"core:frequency\":1200000000"),
                    "fc recorded");
    DP_REQUIRE_MSG (
        strstr (json, "\"core:datetime\":\"2026-08-05T04:15:30.000000Z\""),
        "t0 recorded");
    DP_REQUIRE_MSG (strstr (json, "\"core:datatype\":\"cf32_le\""),
                    "datatype recorded");
    remove (path);
    remove ("dp_wr_side.raw.sigmf-meta");
  }

  /* csv: same sidecar. The datatype names the value domain the samples were
     quantised to, not a byte layout -- which is one reason this is
     SigMF-shaped rather than a SigMF capture. */
  {
    static const char *const mine[]
        = { "dp_wr_side.csv", "dp_wr_side.csv.sigmf-meta" };
    clear (mine, 2);
    const char            *path = "dp_wr_side.csv";
    dp_wfm_writer_state_t *w    = dp_wfm_writer_create (
        path, 1e6, DP_WFM_FT_CSV, 3, 0, 0.0, 2, 0.0, 0.0, true);
    DP_REQUIRE_MSG (w, "csv create");
    DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "csv close");
    char json[4096];
    DP_REQUIRE_MSG (slurp_path ("dp_wr_side.csv.sigmf-meta", json, sizeof json)
                        == 0,
                    "csv gets a sidecar too");
    DP_REQUIRE_MSG (strstr (json, "\"core:sample_rate\":1000000"),
                    "csv fs recorded");
    /* Nothing was said about the centre frequency or the capture time, so
       nothing is claimed about them -- the omit rule reaches the sidecar. */
    DP_REQUIRE_MSG (strstr (json, "\"core:frequency\"") == NULL,
                    "an unstated fc is omitted, not written as DC");
    DP_REQUIRE_MSG (strstr (json, "\"core:datetime\"") == NULL,
                    "an unstated t0 is omitted, not written as 1970");
    remove (path);
    remove ("dp_wr_side.csv.sigmf-meta");
  }

  /* opt-out, and the two file types that never take part. */
  {
    static const char *const mine[]
        = { "dp_wr_off.raw", "dp_wr_off.raw.sigmf-meta", "dp_wr_side.blue",
            "dp_wr_side.blue.sigmf-meta" };
    clear (mine, 4);
    dp_wfm_writer_state_t *w = dp_wfm_writer_create (
        "dp_wr_off.raw", 1e6, DP_WFM_FT_RAW, 0, 0, 1e9, 2, 0.0, 0.0, false);
    DP_REQUIRE_MSG (w && dp_wfm_writer_close (w) == 0, "raw, sidecar off");
    DP_REQUIRE_MSG (!file_exists ("dp_wr_off.raw.sigmf-meta"),
                    "sidecar=false writes no sidecar");
    remove ("dp_wr_off.raw");

    w = dp_wfm_writer_create ("dp_wr_side.blue", 1e6, DP_WFM_FT_BLUE, 0, 0,
                              1e9, 2, 0.0, 0.0, true);
    DP_REQUIRE_MSG (w && dp_wfm_writer_close (w) == 0, "blue create/close");
    DP_REQUIRE_MSG (
        !file_exists ("dp_wr_side.blue.sigmf-meta"),
        "BLUE never gets one -- its header already carries fs/fc/t0");
    remove ("dp_wr_side.blue");
  }

  /* The reason the name is appended. A raw capture and a real SigMF capture
     sharing a base name must not share a sidecar: swapping the extension
     would have `cap.raw` overwrite `cap.sigmf-data`'s metadata, silently
     retyping someone else's capture. */
  {
    static const char *const mine[]
        = { "dp_wr_clash.sigmf-data", "dp_wr_clash.sigmf-meta",
            "dp_wr_clash.raw", "dp_wr_clash.raw.sigmf-meta" };
    clear (mine, 4);
    dp_wfm_writer_state_t *s
        = dp_wfm_writer_create ("dp_wr_clash.sigmf-data", 5e6, DP_WFM_FT_SIGMF,
                                3, 0, 0.0, 2, 0.0, 0.0, true);
    DP_REQUIRE_MSG (s && dp_wfm_writer_close (s) == 0,
                    "sigmf half of the clash");
    dp_wfm_writer_state_t *r = dp_wfm_writer_create (
        "dp_wr_clash.raw", 7e6, DP_WFM_FT_RAW, 0, 0, 0.0, 2, 0.0, 0.0, true);
    DP_REQUIRE_MSG (r && dp_wfm_writer_close (r) == 0,
                    "raw half of the clash");

    char sj[4096], rj[4096];
    DP_REQUIRE_MSG (slurp_path ("dp_wr_clash.sigmf-meta", sj, sizeof sj) == 0,
                    "the SigMF pair keeps its own <base>.sigmf-meta");
    DP_REQUIRE_MSG (slurp_path ("dp_wr_clash.raw.sigmf-meta", rj, sizeof rj)
                        == 0,
                    "the raw capture gets a separate one");
    DP_REQUIRE_MSG (strstr (sj, "\"core:sample_rate\":5000000")
                        && strstr (sj, "\"core:datatype\":\"ci16_le\""),
                    "the SigMF capture's metadata survived intact");
    DP_REQUIRE_MSG (strstr (rj, "\"core:sample_rate\":7000000"),
                    "and the raw capture's is its own");
    remove ("dp_wr_clash.sigmf-data");
    remove ("dp_wr_clash.sigmf-meta");
    remove ("dp_wr_clash.raw");
    remove ("dp_wr_clash.raw.sigmf-meta");
  }
  return 0;
}

/* ── the four entry points nothing mentioned, and two claims stated in prose
 *
 * Inventory against wfm_writer_core.h: dp_wfm_writer_destroy, and the three
 * get_* accessors the Python `Writer` exposes as properties, had ZERO
 * mentions in any C test in the tree. The accessors are where a derivation
 * bug hides -- peak_dbfs is a log, clipped is a rule about which wire types
 * can saturate -- and the object binding's whole error path runs through
 * destroy().
 *
 * Two claims the header makes in prose and nothing checked are pinned here
 * too: that the remedy for a clipped capture "is exactly ceil(20*log10(peak))
 * dB of headroom", and that gain 1.0 is "a bit-exact no-op ... so output
 * stays byte-identical".
 */
static int
test_untested_accessors_and_headroom (void)
{
  const char *path = "dp_wr_cert.raw";
  float _Complex x[64];
  for (size_t i = 0; i < 64; i++)
    x[i] = 0.25f + 0.10f * (float _Complex)I;

  /* ── peak_dbfs is exactly 20*log10(peak), and -inf before anything is
     written -- not 0 dB, which is what a naive log of an empty peak gives
     and which a caller would read as "already at full scale". */
  {
    remove (path);
    FILE *fp = fopen (path, "wb+");
    DP_REQUIRE_MSG (fp, "accessors: open");
    dp_wfm_writer_state_t *w = dp_wfm_writer_open (
        fp, DP_WFM_FT_RAW, 3, 0, 1e6, 0.0, 0, 0.0); /* ci16 */
    DP_REQUIRE_MSG (w, "accessors: writer");
    DP_REQUIRE_MSG (dp_wfm_writer_get_peak_dbfs (w) == -INFINITY,
                    "peak_dbfs is -inf before a sample is written");
    DP_REQUIRE_MSG (!dp_wfm_writer_get_clipped (w),
                    "nothing written, no clip");
    DP_REQUIRE_MSG (dp_wfm_writer_write (w, x, 64) == 64, "accessors: write");
    /* peak is max(|I|,|Q|) = 0.25; 20*log10(0.25) = -12.0411998 dB */
    DP_REQUIRE_MSG (dp_near (dp_wfm_writer_peak (w), 0.25, 1e-6),
                    "peak is the larger axis");
    DP_REQUIRE_MSG (
        dp_near (dp_wfm_writer_get_peak_dbfs (w), -12.0411998265592, 1e-9),
        "peak_dbfs is 20*log10(peak), to the digit");
    DP_REQUIRE_MSG (!dp_wfm_writer_get_clipped (w), "0.25 does not clip");
    /* the two clip_fraction spellings are one number, not two */
    DP_REQUIRE_MSG (dp_wfm_writer_get_clip_fraction (w)
                        == dp_wfm_writer_clip_fraction (w),
                    "get_clip_fraction is clip_fraction");
    DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "accessors: close");
    fclose (fp);
    remove (path);
  }

  /* ── #2651: clip_fraction divides by the components actually quantised
     while tracking. A real (one-component) type all past full scale is 1,
     not the 1/2 a fixed two-per-sample denominator gave; and tracking
     enabled mid-stream measures only what follows (it read 1/2 here). */
  {
    float _Complex hot[16], cool[16];
    for (size_t i = 0; i < 16; i++)
      {
        hot[i]  = 1.5f - 2.0f * (float _Complex)I;
        cool[i] = 0.25f + 0.25f * (float _Complex)I;
      }
    remove (path);
    FILE *fp = fopen (path, "wb+");
    DP_REQUIRE_MSG (fp, "clipfrac: open");
    dp_wfm_writer_state_t *w = dp_wfm_writer_open (
        fp, DP_WFM_FT_RAW, 8, 0, 1e6, 0.0, 0, 0.0); /* si16 */
    DP_REQUIRE_MSG (w, "clipfrac: real writer");
    dp_wfm_writer_track_clipping (w, 1);
    DP_REQUIRE_MSG (dp_wfm_writer_write (w, hot, 16) == 16, "clipfrac: write");
    DP_REQUIRE_MSG (dp_near (dp_wfm_writer_clip_fraction (w), 1.0, 1e-12),
                    "clip_fraction counts the components quantised");
    DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "clipfrac: close");
    fclose (fp);

    remove (path);
    fp = fopen (path, "wb+");
    DP_REQUIRE_MSG (fp, "clipfrac: reopen");
    w = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 3, 0, 1e6, 0.0, 0,
                            0.0); /* ci16 */
    DP_REQUIRE_MSG (w, "clipfrac: complex writer");
    DP_REQUIRE_MSG (dp_wfm_writer_write (w, cool, 16) == 16, "untracked");
    dp_wfm_writer_track_clipping (w, 1);
    DP_REQUIRE_MSG (dp_wfm_writer_write (w, hot, 16) == 16, "tracked");
    DP_REQUIRE_MSG (dp_near (dp_wfm_writer_clip_fraction (w), 1.0, 1e-12),
                    "tracking enabled mid-stream measures what follows");
    DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "clipfrac: close 2");
    fclose (fp);
    remove (path);
  }

  /* ── clipped is a rule about the WIRE TYPE, not just the level: only the
     integer types saturate, so a float capture above full scale is loud, not
     clipped. Same samples, same peak, opposite answers. */
  {
    const struct
    {
      int         stype;
      int         want_clipped;
      const char *what;
    } cases[] = {
      { 0, 0, "cf32 above full scale is loud, not clipped" },
      { 1, 0, "cf64 the same" },
      { 2, 1, "ci32 saturates" },
      { 3, 1, "ci16 saturates" },
      { 4, 1, "ci8 saturates" },
    };
    float _Complex hot[16];
    for (size_t i = 0; i < 16; i++)
      hot[i] = 1.5f + 0.5f * (float _Complex)I;
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++)
      {
        remove (path);
        FILE *fp = fopen (path, "wb+");
        DP_REQUIRE_MSG (fp, "clipped: open");
        dp_wfm_writer_state_t *w = dp_wfm_writer_open (
            fp, DP_WFM_FT_RAW, cases[k].stype, 0, 1e6, 0.0, 0, 0.0);
        DP_REQUIRE_MSG (w, "clipped: writer");
        DP_REQUIRE_MSG (dp_wfm_writer_write (w, hot, 16) == 16,
                        "clipped: write");
        /* the peak is the same 1.5 on every type -- floats DO report one,
           which is where this object and wfm_sink deliberately differ */
        DP_REQUIRE_MSG (dp_near (dp_wfm_writer_peak (w), 1.5, 1e-6),
                        "every wire type reports the peak, floats included");
        DP_REQUIRE_MSG (dp_wfm_writer_get_clipped (w)
                            == (bool)cases[k].want_clipped,
                        cases[k].what);
        DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "clipped: close");
        fclose (fp);
        remove (path);
      }
  }

  /* ── "the remedy is exactly ceil(20*log10(peak)) dB of headroom".
     A claim with a number in it, and nothing ran it. Take a capture that
     clips, compute the header's own remedy, apply it as the gain, and the
     rewritten capture must sit at or under full scale -- and the next dB
     down must NOT be enough, or "exactly" would be an overstatement. */
  {
    const double peaks[] = { 1.05, 1.5, 2.0, 3.7 };
    for (size_t k = 0; k < sizeof peaks / sizeof peaks[0]; k++)
      {
        float _Complex hot[32];
        for (size_t i = 0; i < 32; i++)
          hot[i] = (float)peaks[k] + 0.0f * (float _Complex)I;
        double remedy_db = ceil (20.0 * log10 (peaks[k]));
        /* the remedy, applied */
        remove (path);
        FILE *fp = fopen (path, "wb+");
        DP_REQUIRE_MSG (fp, "headroom: open");
        dp_wfm_writer_state_t *w
            = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 3, 0, 1e6, 0.0, 0, 0.0);
        DP_REQUIRE_MSG (w, "headroom: writer");
        dp_wfm_writer_set_gain (w, pow (10.0, -remedy_db / 20.0));
        DP_REQUIRE_MSG (dp_wfm_writer_write (w, hot, 32) == 32,
                        "headroom: wr");
        DP_REQUIRE_MSG (dp_wfm_writer_peak (w) <= 1.0,
                        "ceil(20log10(peak)) dB of headroom clears the clip");
        DP_REQUIRE_MSG (!dp_wfm_writer_get_clipped (w),
                        "and clipped goes false");
        DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "headroom: close");
        fclose (fp);

        /* one dB less is NOT enough -- the bound is exact, not conservative.
           (Skipped when the remedy is already 1 dB: 0 dB of headroom is the
           unattenuated case and 1.05 is the only peak here that reaches it.)
         */
        if (remedy_db >= 2.0)
          {
            remove (path);
            fp = fopen (path, "wb+");
            DP_REQUIRE_MSG (fp, "headroom: open short");
            w = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 3, 0, 1e6, 0.0, 0, 0.0);
            DP_REQUIRE_MSG (w, "headroom: writer short");
            dp_wfm_writer_set_gain (w, pow (10.0, -(remedy_db - 1.0) / 20.0));
            DP_REQUIRE_MSG (dp_wfm_writer_write (w, hot, 32) == 32, "hr: wr2");
            DP_REQUIRE_MSG (dp_wfm_writer_peak (w) > 1.0,
                            "one dB less still clips -- the bound bites");
            DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "headroom: close2");
            fclose (fp);
          }
        remove (path);
      }
  }

  /* ── "Default gain 1.0 (H = 0) is a bit-exact no-op (x1.0), so output stays
     byte-identical." Two captures, one with the gain never touched and one
     set explicitly to 1.0, compared BYTE for byte. A multiply that was not
     bit-exact -- or a gain path that rounded differently from the direct one
     -- would show up here and nowhere else. */
  {
    const char *a_path = "dp_wr_g_default.raw";
    const char *b_path = "dp_wr_g_unity.raw";
    float _Complex sig[128];
    for (size_t i = 0; i < 128; i++)
      sig[i] = (float)(0.9 * sin (i * 0.37))
               + (float)(0.8 * cos (i * 0.11)) * (float _Complex)I;
    uint8_t a[8192], b[8192];
    size_t  na, nb;
    for (int stype = 0; stype <= 4; stype++)
      {
        remove (a_path);
        remove (b_path);
        FILE *fa = fopen (a_path, "wb+");
        FILE *fb = fopen (b_path, "wb+");
        DP_REQUIRE_MSG (fa && fb, "unity: open");
        dp_wfm_writer_state_t *wa = dp_wfm_writer_open (
            fa, DP_WFM_FT_RAW, stype, 0, 1e6, 0.0, 0, 0.0);
        dp_wfm_writer_state_t *wb = dp_wfm_writer_open (
            fb, DP_WFM_FT_RAW, stype, 0, 1e6, 0.0, 0, 0.0);
        DP_REQUIRE_MSG (wa && wb, "unity: writers");
        dp_wfm_writer_set_gain (wb, 1.0); /* explicitly, vs never set at all */
        DP_REQUIRE_MSG (dp_wfm_writer_write (wa, sig, 128) == 128,
                        "unity: wa");
        DP_REQUIRE_MSG (dp_wfm_writer_write (wb, sig, 128) == 128,
                        "unity: wb");
        na = slurp (fa, a, sizeof a);
        nb = slurp (fb, b, sizeof b);
        DP_REQUIRE_MSG (na == nb && na > 0, "unity: same length");
        DP_REQUIRE_MSG (memcmp (a, b, na) == 0,
                        "gain 1.0 is byte-identical to the default");
        DP_REQUIRE_MSG (dp_wfm_writer_close (wa) == 0, "unity: close a");
        DP_REQUIRE_MSG (dp_wfm_writer_close (wb) == 0, "unity: close b");
        fclose (fa);
        fclose (fb);
      }
    remove (a_path);
    remove (b_path);
  }

  /* ── destroy() is close() under the object binding's name, and it must
     carry the SAME failure. Zero mentions anywhere: the generated Writer's
     close() raises on a non-zero return, so if destroy ever stopped agreeing
     with close, a failed finalisation would stop reaching Python. */
  {
    const char *ro_path = "dp_wr_destroy_ro.raw";
    remove (ro_path);
    FILE *mk = fopen (ro_path, "wb");
    DP_REQUIRE_MSG (mk, "destroy: create");
    fclose (mk);
    FILE *ro = fopen (ro_path, "rb"); /* every write on this fails */
    DP_REQUIRE_MSG (ro, "destroy: reopen read-only");
    dp_wfm_writer_state_t *w
        = dp_wfm_writer_open (ro, DP_WFM_FT_RAW, 0, 0, 1e6, 0.0, 0, 0.0);
    if (w)
      {
        float _Complex s[8];
        for (size_t i = 0; i < 8; i++)
          s[i] = 0.5f + 0.0f * (float _Complex)I;
        dp_wfm_writer_write (w, s, 8);
        DP_REQUIRE_MSG (dp_wfm_writer_destroy (w) != 0,
                        "destroy reports the failed flush, as close does");
      }
    fclose (ro);
    remove (ro_path);

    /* and on a healthy capture it succeeds and frees -- run under the same
       harness so a leak here is ASan's to report, not a silent pass. */
    remove (path);
    FILE *ok = fopen (path, "wb+");
    DP_REQUIRE_MSG (ok, "destroy: open ok");
    dp_wfm_writer_state_t *g
        = dp_wfm_writer_open (ok, DP_WFM_FT_RAW, 3, 0, 1e6, 0.0, 0, 0.0);
    DP_REQUIRE_MSG (g, "destroy: writer ok");
    DP_REQUIRE_MSG (dp_wfm_writer_write (g, x, 64) == 64, "destroy: write ok");
    DP_REQUIRE_MSG (dp_wfm_writer_destroy (g) == 0, "destroy: 0 on success");
    fclose (ok);
    remove (path);
  }

  return 0;
}

#ifndef _WIN32
/* ── a full disk ──────────────────────────────────────────────────────────
   A limit on a file's size stands in for it: the write that meets it lands in
   part and then fails, as on a full disk, and lifting it is room again. */
static void
room_for (rlim_t bytes)
{
  struct rlimit r;
  (void)getrlimit (RLIMIT_FSIZE, &r);
  r.rlim_cur = bytes;
  (void)setrlimit (RLIMIT_FSIZE, &r);
}

static long
size_of (const char *path)
{
  struct stat sb;
  return stat (path, &sb) == 0 ? (long)sb.st_size : -1;
}

/* A stream that held something before the writer came: the file's length is
   not this capture's, so no number is given.

   Sabotage: samples_in_file() without `from0` -> red. */
static int
behind_old_bytes_case (void)
{
  static const char old[50000];
  static float _Complex x[1000];
  FILE *fp = fopen ("behind.bin", "wb");
  DP_REQUIRE (fp != NULL);
  DP_CHECK (fwrite (old, 1, sizeof old, fp) == sizeof old);
  fclose (fp);
  fp = fopen ("behind.bin", "ab");
  DP_REQUIRE (fp != NULL);
  dp_wfm_writer_state_t *w
      = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 0, 0, 1e6, 0, 0, 0.0);
  DP_REQUIRE (w != NULL);
  room_for (60003);
  size_t n = 1000;
  for (int i = 0; i < 100 && n == 1000; i++)
    n = dp_wfm_writer_write (w, x, 1000);
  const char *said = dp_wfm_writer_error (w);
  DP_CHECK (n < 1000 && said != NULL);
  DP_CHECK_MSG (said && !strpbrk (said, "0123456789"), said ? said : "");
  (void)dp_wfm_writer_close (w);
  (void)fclose (fp);
  room_for (RLIM_INFINITY);
  (void)remove ("behind.bin");
  return 0;
}

/* Nothing of a capture that ran into a full disk says more than the file
   holds: not the header, not the reader. It stays readable, close() fails for
   the first reason, and no later write is taken, with room or without.

   Sabotage: no fault() -> the counts red; write() going on after it -> the
   calls after the first short one red; no drop_half_a_line() -> the CSV's last
   line red. */
static int
full_disk_case (dp_wfm_filetype_t ft, size_t block, int room_again)
{
  static const char *const name[]
      = { "full.bin", "full.csv", "full.blue", "full.sigmf-data" };
  static const char *const meta[]
      = { "full.bin.sigmf-meta", "full.csv.sigmf-meta", "full.blue.sigmf-meta",
          "full.sigmf-meta" };
  enum
  {
    LIMIT = 100003, /* ends inside a sample */
    HEAD  = 512
  };
  static float _Complex x[1000];
  printf ("-- %s, blocks of %zu%s\n", name[ft], block,
          room_again ? ", room again" : "");
  for (size_t i = 0; i < 1000; i++)
    x[i] = 0.5f;
  (void)remove (meta[ft]);
  dp_wfm_writer_state_t *w
      = dp_wfm_writer_create (name[ft], 1e6, ft, 0, 0, 0.0, 0, 0.0, 0.0, true);
  DP_REQUIRE (w != NULL);
  room_for (LIMIT);
  size_t took = 0, n = block;
  for (int i = 0; i < 2000 && n == block; i++)
    took += n = dp_wfm_writer_write (w, x, block);
  DP_CHECK_MSG (n < block && errno == EFBIG, "the write that fails says why");
  char said[96] = "";
  DP_CHECK (dp_wfm_writer_error (w) != NULL);
  (void)snprintf (said, sizeof said, "%s",
                  dp_wfm_writer_error (w) ? dp_wfm_writer_error (w) : "");
  if (room_again)
    room_for (RLIM_INFINITY);
  errno = 0;
  DP_CHECK_MSG (dp_wfm_writer_write (w, x, block) == 0 && errno == EFBIG,
                "nothing is taken after it");
  errno = 0;
  DP_CHECK (dp_wfm_writer_flush (w) != 0 && errno == EFBIG);
  errno = 0;
  DP_CHECK (dp_wfm_writer_close (w) != 0 && errno == EFBIG);
  room_for (RLIM_INFINITY);

  const long   size = size_of (name[ft]);
  const size_t head = ft == DP_WFM_FT_BLUE ? HEAD : 0;
  DP_CHECK_MSG (size > LIMIT - 8192 && (room_again || size <= LIMIT),
                "the file is as full as it gets");
  DP_CHECK_MSG ((size_of (meta[ft]) > 0) == (ft != DP_WFM_FT_BLUE),
                "the sidecar is there");
  const size_t held = ((size_t)size - head) / sizeof *x;
  size_t       told = 0;
  const char  *num  = strpbrk (said, "0123456789");
  printf ("   %s\n", said);
  if (ft == DP_WFM_FT_CSV)
    {
      /* Every line is this one, so a cut one shows in the length. */
      const long line = (long)strlen ("0.500000000,0.500000000\n");
      DP_CHECK_MSG (num == NULL, "lines are not counted");
      DP_CHECK_MSG (LIMIT % line != 0, "the limit cuts a line");
      DP_CHECK_MSG (size % line == 0, "the file ends with a whole line");
    }
  else
    DP_CHECK_MSG (num && sscanf (num, "%zu", &told) == 1 && told == held
                      && took >= held,
                  "the sentence has the number in the file");
  if (ft == DP_WFM_FT_BLUE)
    {
      double data_size = -1.0;
      FILE  *f         = fopen (name[ft], "rb");
      DP_REQUIRE (f != NULL);
      DP_CHECK (fseek (f, 40, SEEK_SET) == 0
                && fread (&data_size, 8, 1, f) == 1);
      fclose (f);
      printf ("   took %zu, in the file %zu, in the header %.1f\n", took, held,
              data_size / 8.0);
      DP_CHECK (data_size == (double)(held * sizeof *x));
    }
  (void)remove (name[ft]);
  (void)remove (meta[ft]);
  return 0;
}
#endif

int
main (void)
{
  uint8_t bytes[1024];

  /* A create that refuses says why, and not with an older call's reason. */
  errno = ENOENT;
  DP_CHECK (dp_wfm_writer_create ("dp_wr_bad.raw", 1e6, DP_WFM_FT_SIGMF, 0, 0,
                                  0.0, 0, 0.0, 0.0, true)
                == NULL
            && errno == EINVAL);
  errno = ENOENT;
  DP_CHECK (dp_wfm_writer_create ("dp_wr_bad.raw", 1e6, DP_WFM_FT_RAW, 99, 0,
                                  0.0, 0, 0.0, 0.0, true)
                == NULL
            && errno == EINVAL);
  errno = 0;
  DP_CHECK (dp_wfm_writer_create ("dp_wr_none/x.raw", 1e6, DP_WFM_FT_RAW, 0, 0,
                                  0.0, 0, 0.0, 0.0, true)
                == NULL
            && errno == ENOENT);
  remove ("dp_wr_bad.raw");

#ifndef _WIN32
  (void)signal (SIGXFSZ, SIG_IGN);
  for (int ft = DP_WFM_FT_RAW; ft <= DP_WFM_FT_SIGMF; ft++)
    for (int again = 0; again < 2; again++)
      {
        (void)full_disk_case ((dp_wfm_filetype_t)ft, 100, again);
        (void)full_disk_case ((dp_wfm_filetype_t)ft, 1000, again);
      }
  (void)behind_old_bytes_case ();
#endif

  /* ── raw cf32 LE: interleaved float I/Q, host order ── */
  {
    float _Complex s[2]       = { 1.0f + 2.0f * I, -1.0f - 2.0f * I };
    FILE                  *fp = tmpfile ();
    dp_wfm_writer_state_t *w
        = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 0, 0, 1e6, 0, 2, 0.0);
    DP_REQUIRE_MSG (w, "raw open");
    DP_REQUIRE_MSG (dp_wfm_writer_write (w, s, 2) == 2, "raw write");
    DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "raw close");
    size_t nb = slurp (fp, bytes, sizeof bytes);
    DP_REQUIRE_MSG (nb == 16, "raw cf32 byte count");
    float f[4];
    memcpy (f, bytes, 16);
    DP_REQUIRE_MSG (f[0] == 1.0f && f[1] == 2.0f && f[2] == -1.0f
                        && f[3] == -2.0f,
                    "raw cf32 interleaved values");
    fclose (fp);
  }

  /* ── endian: ci16 BE is the byte-reverse of ci16 LE ── */
  {
    float _Complex s[1] = { 0.5f - 0.5f * I };
    uint8_t                le[4], be[4];
    FILE                  *fl = tmpfile (), *fb = tmpfile ();
    dp_wfm_writer_state_t *wl
        = dp_wfm_writer_open (fl, DP_WFM_FT_RAW, 3, 0, 1e6, 0, 1, 0.0);
    dp_wfm_writer_state_t *wb
        = dp_wfm_writer_open (fb, DP_WFM_FT_RAW, 3, 1, 1e6, 0, 1, 0.0);
    dp_wfm_writer_write (wl, s, 1);
    dp_wfm_writer_write (wb, s, 1);
    dp_wfm_writer_close (wl);
    dp_wfm_writer_close (wb);
    DP_REQUIRE_MSG (slurp (fl, le, 4) == 4 && slurp (fb, be, 4) == 4,
                    "ci16 sizes");
    /* two 2-byte elements, each reversed */
    DP_REQUIRE_MSG (be[0] == le[1] && be[1] == le[0], "ci16 BE I swapped");
    DP_REQUIRE_MSG (be[2] == le[3] && be[3] == le[2], "ci16 BE Q swapped");
    fclose (fl);
    fclose (fb);
  }

  /* ── csv cf32: one "%0.9f,%0.9f" line per sample ── */
  {
    float _Complex s[1]       = { 0.25f + (-0.5f) * I };
    FILE                  *fp = tmpfile ();
    dp_wfm_writer_state_t *w
        = dp_wfm_writer_open (fp, DP_WFM_FT_CSV, 0, 0, 1e6, 0, 1, 0.0);
    DP_REQUIRE_MSG (dp_wfm_writer_write (w, s, 1) == 1, "csv write");
    dp_wfm_writer_close (w);
    size_t nb = slurp (fp, bytes, sizeof bytes - 1);
    bytes[nb] = 0;
    DP_REQUIRE_MSG (strcmp ((char *)bytes, "0.250000000,-0.500000000\n") == 0,
                    "csv cf32 line");
    fclose (fp);
  }

  /* ── BLUE type-1000 header + data_size patch on close ── */
  {
    float _Complex s[2] = { 1.0f + 0.0f * I, 0.0f + 1.0f * I };
    FILE *fp            = tmpfile ();
    /* total unknown at open (0) → close must patch it */
    dp_wfm_writer_state_t *w
        = dp_wfm_writer_open (fp, DP_WFM_FT_BLUE, 0, 0, 1e6, 0, 0, 0.0);
    DP_REQUIRE_MSG (w, "blue open");
    dp_wfm_writer_write (w, s, 2);
    DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "blue close");
    size_t nb = slurp (fp, bytes, sizeof bytes);
    DP_REQUIRE_MSG (nb == 512 + 16, "blue header+data size");
    DP_REQUIRE_MSG (memcmp (bytes, "BLUE", 4) == 0, "blue magic");
    DP_REQUIRE_MSG (memcmp (bytes + 8, "EEEI", 4) == 0, "blue data_rep LE");
    int32_t type;
    memcpy (&type, bytes + 48, 4);
    DP_REQUIRE_MSG (type == 1000, "blue type 1000");
    DP_REQUIRE_MSG (bytes[52] == 'C' && bytes[53] == 'F', "blue format CF");
    double xdelta;
    memcpy (&xdelta, bytes + 264, 8);
    DP_REQUIRE_MSG (xdelta == 1e-6, "blue xdelta = 1/fs");
    double data_size;
    memcpy (&data_size, bytes + 40, 8);
    DP_REQUIRE_MSG (data_size == 16.0, "blue data_size patched (2*cf32=16)");
    int32_t det;
    memcpy (&det, bytes + 12, 4);
    DP_REQUIRE_MSG (det == 0, "blue attached: detached = 0");
    double dstart;
    memcpy (&dstart, bytes + 32, 8);
    DP_REQUIRE_MSG (dstart == 512.0, "blue attached: data_start = 512");
    fclose (fp);
  }

  /* ── BLUE detached HCB: 512-byte header only, detached=1, data_start=0 ── */
  {
    FILE *fp = tmpfile ();
    /* ci16, 100 samples, detached */
    DP_REQUIRE_MSG (dp_wfm_blue_write_hcb (fp, 3, 0, 1e6, 0, 0.0, 100, 1, 0.0)
                        == 0,
                    "detached hcb write");
    size_t nb = slurp (fp, bytes, sizeof bytes);
    DP_REQUIRE_MSG (nb == 512, "detached hcb is header-only (no data)");
    DP_REQUIRE_MSG (memcmp (bytes, "BLUE", 4) == 0, "detached magic");
    int32_t det;
    memcpy (&det, bytes + 12, 4);
    DP_REQUIRE_MSG (det == 1, "detached flag set");
    double dstart, dsize;
    memcpy (&dstart, bytes + 32, 8);
    memcpy (&dsize, bytes + 40, 8);
    DP_REQUIRE_MSG (dstart == 0.0, "detached data_start = 0");
    DP_REQUIRE_MSG (dsize == 400.0, "detached data_size (100 * ci16 = 400)");
    DP_REQUIRE_MSG (bytes[52] == 'C' && bytes[53] == 'I',
                    "detached format CI");
    fclose (fp);
  }

  /* ── SigMF meta: datatype + one annotation per segment ── */
  {
    dp_wfm_source_t  s0      = { .type      = 0,
                                 .freq      = 1e5,
                                 .snr       = 100.0,
                                 .snr_mode  = 1,
                                 .seed      = 1,
                                 .sps       = 8,
                                 .pn_length = 7 };
    dp_wfm_source_t  s1      = { .type      = 4,
                                 .freq      = 0,
                                 .snr       = 9.0,
                                 .snr_mode  = 3,
                                 .seed      = 1,
                                 .sps       = 8,
                                 .pn_length = 7 };
    dp_wfm_segment_t segs[2] = {
      { .sources     = &s0,
        .n_sources   = 1,
        .fs          = 1e6,
        .num_samples = 1000,
        .off_samples = 500 },
      { .sources     = &s1,
        .n_sources   = 1,
        .fs          = 1e6,
        .num_samples = 4096,
        .off_samples = 0 },
    };
    char *j = dp_wfm_sigmf_meta_json (3, 0, 1e6, 2.4e9, 0.0, segs, 2);
    DP_REQUIRE_MSG (j, "sigmf meta");
    DP_REQUIRE_MSG (strstr (j, "\"core:datatype\":\"ci16_le\""),
                    "sigmf datatype");
    DP_REQUIRE_MSG (strstr (j, "\"core:sample_rate\":1000000"), "sigmf rate");
    DP_REQUIRE_MSG (strstr (j, "\"core:label\":\"tone\"")
                        && strstr (j, "\"core:label\":\"qpsk\""),
                    "sigmf per-segment labels");
    DP_REQUIRE_MSG (strstr (j, "\"core:sample_start\":1500"),
                    "sigmf 2nd seg start");
    DP_REQUIRE_MSG (strstr (j, "\"wfmgen:snr\":9"), "sigmf custom snr");
    free (j);
  }

  /* ── SigMF meta: an ofdm source's annotation names its configuration, and
     its band is the channel, not fs / sps. ── */
  {
    static const uint8_t hb[16] = { 0, 0, 0, 0, 1, 0, 0, 0,   /* 0x08 */
                                    0, 0, 0, 0, 0, 0, 1, 0 }; /* 0x02 */
    dp_wfm_source_t      o      = { .type           = DP_WFM_SYNTH_FRAMES,
                                    .sps            = 1,
                                    .wlan           = 36,
                                    .mac            = 2,
                                    .mac_header     = { .bits = hb, .len = 16 },
                                    .scrambler_init = 93,
                                    .window         = 4,
                                    .gap            = 40,
                                    .bandwidth      = 10e6 };
    dp_wfm_segment_t     so
        = { .sources = &o, .n_sources = 1, .fs = 20e6, .num_samples = 4096 };
    char *jo = dp_wfm_sigmf_meta_json (0, 0, 20e6, 0, 0.0, &so, 1);
    DP_REQUIRE_MSG (jo && strstr (jo, "\"core:label\":\"ofdm\"")
                        && strstr (jo, "\"wfmgen:wlan\":36")
                        && strstr (jo, "\"wfmgen:mac\":\"data\"")
                        && strstr (jo, "\"wfmgen:mac_header\":\"0802\"")
                        && strstr (jo, "\"wfmgen:scrambler_init\":93")
                        && strstr (jo, "\"wfmgen:window\":4")
                        && strstr (jo, "\"wfmgen:gap\":40")
                        && strstr (jo, "\"wfmgen:bandwidth\":10000000"),
                    "sigmf ofdm records its configuration");
    /* beside wlan the pair is not written: a 36 Mb/s source is not bpsk 1/2 */
    DP_REQUIRE_MSG (jo && !strstr (jo, "wfmgen:constellation")
                        && !strstr (jo, "wfmgen:code_rate"),
                    "sigmf ofdm wlan source omits the unused pair");
    /* the occupied band is the 10 MHz channel (centre 0): -5e6 .. 5e6, not
       fs / sps = 20e6 wide */
    DP_REQUIRE_MSG (jo && strstr (jo, "\"core:freq_lower_edge\":-5000000")
                        && strstr (jo, "\"core:freq_upper_edge\":5000000"),
                    "sigmf ofdm band is its channel");
    free (jo);
    /* a source spelled with the pair writes the pair, and no header with mac
       none */
    dp_wfm_source_t q = {
      .type = DP_WFM_SYNTH_FRAMES, .sps = 1, .constellation = 2, .code_rate = 2
    };
    dp_wfm_segment_t sq
        = { .sources = &q, .n_sources = 1, .fs = 20e6, .num_samples = 4096 };
    char *jq = dp_wfm_sigmf_meta_json (0, 0, 20e6, 0, 0.0, &sq, 1);
    DP_REQUIRE_MSG (jq && strstr (jq, "\"wfmgen:constellation\":\"qam16\"")
                        && strstr (jq, "\"wfmgen:code_rate\":\"3/4\"")
                        && !strstr (jq, "wfmgen:wlan")
                        && !strstr (jq, "wfmgen:mac_header"),
                    "sigmf ofdm pair source writes the pair");
    free (jq);
    /* an lte or nr carrier writes its standard, cell and control region
       beside its constellation and bandwidth, and none of 802.11's: no code
       rate, MAC, scrambler or gap. The writer is given the resolved source
       (the composer's, dp_wfm_source_ofdm_defaults), so the region is the
       standard's own, LTE's 2 and NR's 1. */
    static const struct
    {
      int         std;
      double      bw, fs;
      const char *name, *ctrl;
    } cell[] = {
      { 1, 1.4e6, 1.92e6, "\"wfmgen:standard\":\"lte\"",
        "\"wfmgen:control_symbols\":2" },
      { 2, 5e6, 7.68e6, "\"wfmgen:standard\":\"nr\"",
        "\"wfmgen:control_symbols\":1" },
    };
    for (size_t k = 0; k < 2; k++)
      {
        dp_wfm_source_t  c  = { .type            = DP_WFM_SYNTH_FRAMES,
                                .sps             = 1,
                                .standard        = cell[k].std,
                                .cell_id         = 7,
                                .control_symbols = 2 - (int)k,
                                .constellation   = 3,
                                .code_rate       = 4,
                                .mac             = 3,
                                .window          = 0,
                                .bandwidth       = cell[k].bw };
        dp_wfm_segment_t sc = {
          .sources = &c, .n_sources = 1, .fs = cell[k].fs, .num_samples = 4096
        };
        char *jc = dp_wfm_sigmf_meta_json (0, 0, cell[k].fs, 0, 0.0, &sc, 1);
        if (!jc || !strstr (jc, cell[k].ctrl))
          DP_TEST_ERR ("sigmf %s: %s", cell[k].name, jc ? jc : "(null)");
        DP_REQUIRE_MSG (
            jc && strstr (jc, cell[k].name)
                && strstr (jc, "\"wfmgen:cell_id\":7")
                && strstr (jc, cell[k].ctrl)
                && strstr (jc, "\"wfmgen:constellation\":\"qam64\""),
            "sigmf lte/nr records its carrier");
        DP_REQUIRE_MSG (jc && !strstr (jc, "wfmgen:code_rate")
                            && !strstr (jc, "wfmgen:mac")
                            && !strstr (jc, "wfmgen:scrambler_init")
                            && !strstr (jc, "wfmgen:gap"),
                        "sigmf lte/nr omits 802.11's fields");
        free (jc);
      }
    /* a source that is not ofdm writes none of these */
    dp_wfm_source_t  t = { .type = DP_WFM_SYNTH_TONE, .sps = 1 };
    dp_wfm_segment_t st
        = { .sources = &t, .n_sources = 1, .fs = 1e6, .num_samples = 64 };
    char *jt = dp_wfm_sigmf_meta_json (0, 0, 1e6, 0, 0.0, &st, 1);
    DP_REQUIRE_MSG (jt && !strstr (jt, "wfmgen:constellation")
                        && !strstr (jt, "wfmgen:bandwidth"),
                    "sigmf non-ofdm omits the ofdm keys");
    free (jt);
  }

  /* ── SigMF meta: continuous DSSS carries wfmgen:symbol_rate (the "dsss"
     core:label alone can't distinguish burst from continuous). Code-only adds
     wfmgen:data=none; a burst dsss omits both. ── */
  {
    uint8_t         code[7] = { 1, 1, 1, 0, 0, 1, 0 };
    dp_wfm_source_t prbs    = { .type        = DP_WFM_SYNTH_DSSS,
                                .sps         = 2,
                                .data_code   = { .bits = code, .len = 7 },
                                .symbol_rate = 2700.0 };
    dp_wfm_source_t none    = { .type           = DP_WFM_SYNTH_DSSS,
                                .sps            = 2,
                                .data_code      = { .bits = code, .len = 7 },
                                .symbol_rate    = 2700.0,
                                .dsss_code_only = 1 };
    dp_wfm_source_t burst
        = { .type = DP_WFM_SYNTH_DSSS,
            .sps  = 2,
            .data_code
            = { .bits = code, .len = 7 } }; /* symbol_rate 0 → burst */

    dp_wfm_segment_t sp = {
      .sources = &prbs, .n_sources = 1, .fs = 6.138e6, .num_samples = 4096
    };
    char *jp = dp_wfm_sigmf_meta_json (0, 0, 6.138e6, 0, 0.0, &sp, 1);
    DP_REQUIRE_MSG (jp && strstr (jp, "\"wfmgen:symbol_rate\":2700"),
                    "sigmf continuous prbs symbol_rate");
    DP_REQUIRE_MSG (jp && !strstr (jp, "\"wfmgen:data\""),
                    "sigmf continuous prbs omits data key");
    DP_REQUIRE_MSG (jp && !strstr (jp, "wfmgen:frame_symbols"),
                    "sigmf continuous prbs without a window omits it");
    free (jp);

    dp_wfm_source_t framed   = prbs; /* the per-frame code-only window */
    framed.code_only_symbols = 450;
    framed.frame_symbols     = 4950;
    dp_wfm_segment_t sw      = {
      .sources = &framed, .n_sources = 1, .fs = 6.138e6, .num_samples = 4096
    };
    char *jw = dp_wfm_sigmf_meta_json (0, 0, 6.138e6, 0, 0.0, &sw, 1);
    DP_REQUIRE_MSG (jw && strstr (jw, "\"wfmgen:code_only_symbols\":450")
                        && strstr (jw, "\"wfmgen:frame_symbols\":4950"),
                    "sigmf continuous dsss records its code-only window");
    free (jw);

    dp_wfm_segment_t sn = {
      .sources = &none, .n_sources = 1, .fs = 6.138e6, .num_samples = 4096
    };
    char *jn = dp_wfm_sigmf_meta_json (0, 0, 6.138e6, 0, 0.0, &sn, 1);
    DP_REQUIRE_MSG (jn && strstr (jn, "\"wfmgen:symbol_rate\":2700")
                        && strstr (jn, "\"wfmgen:data\":\"none\""),
                    "sigmf code-only symbol_rate + data=none");
    free (jn);

    dp_wfm_segment_t sb = {
      .sources = &burst, .n_sources = 1, .fs = 6.138e6, .num_samples = 4096
    };
    char *jb = dp_wfm_sigmf_meta_json (0, 0, 6.138e6, 0, 0.0, &sb, 1);
    DP_REQUIRE_MSG (jb && !strstr (jb, "\"wfmgen:symbol_rate\""),
                    "sigmf burst dsss omits symbol_rate");
    free (jb);
  }

  /* ── the truth for scoring: what a data source sent (section 4.8) ── */
  {
    dp_wfm_source_t  framed = { .type = DP_WFM_SYNTH_BITS, .sps = 1 };
    dp_wfm_segment_t sf
        = { .sources = &framed, .n_sources = 1, .fs = 1e6, .num_samples = 72 };
    char *j0 = dp_wfm_sigmf_meta_json (0, 0, 1e6, 0, 0.0, &sf, 1);
    DP_REQUIRE_MSG (j0 && !strstr (j0, "wfmgen:frames")
                        && !strstr (j0, "wfmgen:idle_frames"),
                    "a source that sent nothing writes no truth");
    free (j0);
    framed.data_sent
        = (dp_wfm_data_stats_t){ .frames      = 3,
                                 .idle_frames = 176,
                                 .pad_bits    = 4,
                                 .bits        = 44,
                                 .hash        = UINT64_C (0x85944171f73967e8),
                                 .hashed      = 1 };
    char *j1 = dp_wfm_sigmf_meta_json (0, 0, 1e6, 0, 0.0, &sf, 1);
    DP_REQUIRE_MSG (
        j1 && strstr (j1, "\"wfmgen:frames\":3")
            && strstr (j1, "\"wfmgen:idle_frames\":176")
            && strstr (j1, "\"wfmgen:pad_bits\":4")
            && strstr (j1, "\"wfmgen:data_bits\":44")
            && strstr (j1, "\"wfmgen:data_hash\":\"0x85944171f73967e8\""),
        "a source that sent frames annotates the frames, idle "
        "frames, fill and the bits read, with their hash");
    free (j1);
    framed.data_sent.hashed = 0; /* a Field: no octets were read */
    char *j2 = dp_wfm_sigmf_meta_json (0, 0, 1e6, 0, 0.0, &sf, 1);
    DP_REQUIRE_MSG (j2 && strstr (j2, "\"wfmgen:frames\":3")
                        && !strstr (j2, "wfmgen:data_hash"),
                    "a Field's truth carries no hash");
    free (j2);
  }

  /* ── clip detection: peak (always) + opt-in fraction ── */
  {
    /* s0: |re|=1.5 clips, |im|=0.5 ok; s1: |re|=0.5 ok, |im|=2.0 clips.
       peak = 2.0; 2 of 4 components saturate → fraction 0.5 (ci16). */
    float _Complex s[2]       = { 1.5f + 0.5f * I, -0.5f - 2.0f * I };
    FILE                  *fp = tmpfile ();
    dp_wfm_writer_state_t *w
        = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 3, 0, 1e6, 0, 2, 0.0);
    DP_REQUIRE_MSG (w, "clip open");
    dp_wfm_writer_track_clipping (w, 1);
    DP_REQUIRE_MSG (dp_wfm_writer_write (w, s, 2) == 2, "clip write");
    DP_REQUIRE_MSG (dp_wfm_writer_peak (w) == 2.0, "clip peak == 2.0");
    double f = dp_wfm_writer_clip_fraction (w);
    DP_REQUIRE_MSG (f > 0.49 && f < 0.51, "clip fraction == 0.5");
    DP_REQUIRE_MSG (dp_wfm_writer_close (w) == 0, "clip close");
    fclose (fp);
  }

  /* ── float never clips: peak tracked, fraction stays 0 ── */
  {
    float _Complex s[1]       = { 3.0f + 0.0f * I };
    FILE                  *fp = tmpfile ();
    dp_wfm_writer_state_t *w
        = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 0, 0, 1e6, 0, 1, 0.0);
    dp_wfm_writer_track_clipping (w, 1);
    dp_wfm_writer_write (w, s, 1);
    DP_REQUIRE_MSG (dp_wfm_writer_peak (w) == 3.0, "float peak tracked");
    DP_REQUIRE_MSG (dp_wfm_writer_clip_fraction (w) == 0.0,
                    "float never clips");
    dp_wfm_writer_close (w);
    fclose (fp);
  }

  /* ── clean at full-scale: peak == 1.0, no clip; fraction 0 without opt-in ──
   */
  {
    float _Complex s[2]       = { 1.0f + 1.0f * I, -1.0f - 1.0f * I };
    FILE                  *fp = tmpfile ();
    dp_wfm_writer_state_t *w
        = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 3, 0, 1e6, 0, 2, 0.0);
    dp_wfm_writer_write (w, s, 2); /* no track_clipping → fraction stays 0 */
    DP_REQUIRE_MSG (dp_wfm_writer_peak (w) == 1.0,
                    "clean peak == 1.0 (no clip)");
    DP_REQUIRE_MSG (dp_wfm_writer_clip_fraction (w) == 0.0,
                    "no opt-in → fraction 0");
    dp_wfm_writer_close (w);
    fclose (fp);
  }

  /* ── headroom: gain 1.0 is a bit-exact no-op (byte-identical) ── */
  {
    float _Complex s[1] = { 0.8f - 0.3f * I };
    uint8_t                a[4], b[4];
    FILE                  *fa = tmpfile (), *fb = tmpfile ();
    dp_wfm_writer_state_t *wa
        = dp_wfm_writer_open (fa, DP_WFM_FT_RAW, 3, 0, 1e6, 0, 1, 0.0);
    dp_wfm_writer_state_t *wb
        = dp_wfm_writer_open (fb, DP_WFM_FT_RAW, 3, 0, 1e6, 0, 1, 0.0);
    dp_wfm_writer_set_gain (wa, 1.0); /* explicit 1.0 == default (no gain) */
    dp_wfm_writer_write (wa, s, 1);
    dp_wfm_writer_write (wb, s, 1);
    dp_wfm_writer_close (wa);
    dp_wfm_writer_close (wb);
    DP_REQUIRE_MSG (slurp (fa, a, 4) == 4 && slurp (fb, b, 4) == 4,
                    "headroom sizes");
    DP_REQUIRE_MSG (memcmp (a, b, 4) == 0, "gain 1.0 byte-identical");
    fclose (fa);
    fclose (fb);
  }

  /* ── headroom backs the signal off: gain 0.5 clears a clip ── */
  {
    float _Complex s[1]       = { 1.5f + 0.0f * I }; /* clips at unity gain */
    FILE                  *fp = tmpfile ();
    dp_wfm_writer_state_t *w
        = dp_wfm_writer_open (fp, DP_WFM_FT_RAW, 3, 0, 1e6, 0, 1, 0.0);
    dp_wfm_writer_set_gain (w, 0.5); /* 1.5 * 0.5 = 0.75, fits full-scale */
    dp_wfm_writer_track_clipping (w, 1);
    dp_wfm_writer_write (w, s, 1);
    DP_REQUIRE_MSG (dp_wfm_writer_peak (w) == 0.75,
                    "gain 0.5: peak 0.75 (no clip)");
    DP_REQUIRE_MSG (dp_wfm_writer_clip_fraction (w) == 0.0,
                    "headroom cleared the clip");
    dp_wfm_writer_close (w);
    fclose (fp);
  }

  /* ── SigMF: an UNSTATED rate is omitted, not fabricated. ───────────────
     core:sample_rate is optional in SigMF 1.0.0 (only core:datatype and
     core:version are required in `global`), so fs == 0.0 must produce a
     document with no rate key at all. The alternative -- writing whatever
     the ctor happened to default to -- is what put a confident 1000000 into
     captures nobody had given a rate, in a file that outlives the process.
     An absent key says "not stated"; a present one is a number a downstream
     tool will act on. ── */
  {
    char *j = dp_wfm_sigmf_meta_json (3, 0, 0.0, 2.4e9, 0.0, NULL, 0);
    DP_REQUIRE_MSG (j, "sigmf meta with no rate");
    DP_REQUIRE_MSG (strstr (j, "\"core:sample_rate\"") == NULL,
                    "an unstated rate is OMITTED, never defaulted");
    /* The required members are still there -- omitting the rate must not
       produce a document that fails validation for a different reason. */
    DP_REQUIRE_MSG (strstr (j, "\"core:datatype\":\"ci16_le\""),
                    "datatype still set");
    DP_REQUIRE_MSG (strstr (j, "\"core:version\":\"1.0.0\""),
                    "version still set");
    free (j);
    /* The control: the SAME call WITH a rate must emit it, or the check
       above would also pass on a builder that had stopped writing it. */
    j = dp_wfm_sigmf_meta_json (3, 0, 2.5e6, 2.4e9, 0.0, NULL, 0);
    DP_REQUIRE_MSG (j, "sigmf meta with a rate");
    DP_REQUIRE_MSG (strstr (j, "\"core:sample_rate\":2500000"),
                    "a stated rate IS emitted");
    free (j);
  }

  /* ── SigMF: core:datetime follows the same omit-when-unset rule, and is
     the EXTENDED ISO 8601 spelling the spec requires -- not the
     filename-safe basic form doppler names files with. ── */
  {
    char *j = dp_wfm_sigmf_meta_json (3, 0, 1e6, 0.0, 0.0, NULL, 0);
    DP_REQUIRE_MSG (j, "sigmf meta, unset t0");
    DP_REQUIRE_MSG (strstr (j, "\"core:datetime\"") == NULL,
                    "an unset t0 is OMITTED, never rendered as 1970");
    free (j);
    /* 2026-08-05T04:15:30Z */
    j = dp_wfm_sigmf_meta_json (3, 0, 1e6, 0.0, 1785903330.0, NULL, 0);
    DP_REQUIRE_MSG (j, "sigmf meta, set t0");
    DP_REQUIRE_MSG (
        strstr (j, "\"core:datetime\":\"2026-08-05T04:15:30.000000Z\""),
        "t0 rendered as extended ISO 8601, separators and all");
    free (j);
  }

  /* ── an unstated rate is DERIVED from the segments, which already carry
     one — the annotation edges in the same document are computed from it ── */
  {
    dp_wfm_source_t  q      = { .type = 4, .sps = 8, .seed = 1 };
    dp_wfm_segment_t two[2] = {
      { .sources = &q, .n_sources = 1, .fs = 6.138e6, .num_samples = 4096 },
      { .sources = &q, .n_sources = 1, .fs = 6.138e6, .num_samples = 4096 },
    };
    char *j = dp_wfm_sigmf_meta_json (0, 0, 0.0, 0.0, 0.0, two, 2);
    DP_REQUIRE_MSG (j, "meta with segments and no stated rate");
    DP_REQUIRE_MSG (strstr (j, "\"core:sample_rate\":6138000"),
                    "the segments' agreed rate is stated, not withheld");
    free (j);

    /* An explicit rate always wins — rendering at a resampled rate describes
       the FILE, and the file is what the document annotates. */
    j = dp_wfm_sigmf_meta_json (0, 0, 1e6, 0.0, 0.0, two, 2);
    DP_REQUIRE_MSG (j && strstr (j, "\"core:sample_rate\":1000000"),
                    "a stated rate overrides the segments'");
    free (j);

    /* Segments that disagree: no single core:sample_rate is true of the
       stream, so it stays unstated rather than picking one. */
    two[1].fs = 2e6;
    j         = dp_wfm_sigmf_meta_json (0, 0, 0.0, 0.0, 0.0, two, 2);
    DP_REQUIRE_MSG (j && strstr (j, "\"core:sample_rate\"") == NULL,
                    "disagreeing segments leave the rate unstated");
    free (j);

    /* No segments, nothing to derive from -- the Writer sidecar's case. */
    j = dp_wfm_sigmf_meta_json (0, 0, 0.0, 0.0, 0.0, NULL, 0);
    DP_REQUIRE_MSG (j && strstr (j, "\"core:sample_rate\"") == NULL,
                    "no segments leaves the rate unstated");
    free (j);
  }

  if (test_close_reports_a_failed_flush ())
    return 1;
  if (test_raw_csv_sidecar ())
    return 1;
  if (test_untested_accessors_and_headroom ())
    return 1;
  DP_TEST_END ("test_wfm_writer_core");
}
