/* bench_wfm_compose_core.c -- what a segment BOUNDARY costs.
 *
 * The composer's own contribution has never been measured directly. Its
 * waiver in `scripts/check_bench_coverage.py` said the segment assembly is
 * "benchmarked indirectly through wfm_synth only" -- which measures the
 * engine underneath and says nothing about the layer on top, because the
 * header is explicit that a one-segment spec is byte-identical to calling
 * `synth` directly. Everything the composer adds happens at a boundary:
 * it owns ONE synth at a time, so crossing from one segment to the next
 * means standing up a new engine mid-stream.
 *
 * So the measurement is a subtraction, and the way to make it is to hold
 * the sample count fixed and vary only how many boundaries produce it.
 * Four segment lengths, one total, one pull size:
 *
 *   1 segment  x 262144 samples    ~one boundary per round
 *   16 x 16384, 64 x 4096, 256 x 1024
 *
 * Same samples, same waveform, same engine, same number of `execute`
 * calls. The difference between the rows is boundaries and nothing else,
 * and dividing it by the boundary count gives what one costs -- reported
 * below both in nanoseconds and in samples-equivalent, which is the unit a
 * caller sizing a burst schedule actually thinks in.
 *
 * The stream is `continuous`, so the composer loops forever and no round
 * pays a create or an exhaustion. `off_samples` is zero throughout: a gap
 * emits noise floor rather than signal and is cheaper per sample, which
 * would confound the very difference being measured. A single tone source
 * is used for the same reason -- the cheapest per-sample work available,
 * so the boundary is as visible as it can be. Against a dearer waveform
 * the absolute boundary cost is the same and its share is smaller.
 */
#include "doppler/cellular/cellular_core.h" /* the lte/nr rows' data_bits */
#include "doppler/dp_complex.h"
#include "doppler/wfm/wfm_compose.h"
#include "doppler/wfm/wfm_defaults.h" /* DP_WFM_SOURCE_DEFAULTS */
#include "doppler/wlan/wlan_core.h"   /* DP_WLAN_*_AUTO: the ofdm rows' pair */
#include "dp_bench.h"
#include <stdio.h>
#include <stdlib.h>

#define ITERATIONS 60
#define TOTAL 262144
#define PULL 4096
#define FS 1.0e6
#define N_CFG 4

/* Segment lengths, each dividing TOTAL so every configuration produces the
   same samples from a whole number of segments. */
static const size_t seg_len[N_CFG] = { 262144, 16384, 4096, 1024 };
#define REF_IDX 0

/* What an ofdm source costs per output sample: its PPDUs built through wlan
   from a data source's frames (100-octet PSDUs), pulled through the
   composer in PULL-sample blocks. The data is a generated Field long enough
   that no round runs it dry, so the rate is the PPDU's build, not silence.
   Rows: the slowest and the fastest 20 MHz rate, and the fastest at twice
   the bandwidth (a transform twice as long, so the oversampling's cost). */
static void
bench_ofdm (jm_bench_t *bench, const char *name, int wlan, double fs,
            float _Complex *out)
{
  static double   t[ITERATIONS];
  dp_wfm_source_t src = {
    .type = DP_WFM_SYNTH_FRAMES,
    .snr  = 100.0,
    .sps  = 1,
    .wlan = wlan,
    /* the pair at auto: wlan is its one spelling (a zero-filled pair would
       be bpsk 1/2, given). mac stays 0, none, as these rows always were. */
    .constellation  = DP_WLAN_CONSTELLATION_AUTO,
    .code_rate      = DP_WLAN_CODE_AUTO,
    .scrambler_init = 93,
    .data           = { .kind     = DP_WFM_SEQ_PN,
                        .len      = 800u * 80000u,
                        .reg_bits = 15,
                        .seed     = 1 },
    .data_len       = 800
  };
  dp_wfm_segment_t        seg = { .sources = &src, .n_sources = 1, .fs = fs };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 1);
  if (!c)
    {
      fprintf (stderr, "ofdm compose create failed (%s): %s\n", name,
               dp_wfm_scene_error (&seg, 1, 0, 1));
      exit (1);
    }
  for (size_t done = 0; done < TOTAL; done += PULL) /* warm up */
    (void)dp_wfm_compose_execute (c, out, PULL);
  for (int r = 0; r < ITERATIONS; r++)
    {
      const uint64_t t0 = jm_bench_now_ns ();
      for (size_t done = 0; done < TOTAL; done += PULL)
        (void)dp_wfm_compose_execute (c, out, PULL);
      t[r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  dp_bench_record (bench, name, t, ITERATIONS, TOTAL, "sample");
  dp_wfm_compose_destroy (c);
}

/* What an lte or nr ofdm source costs per output sample: Downlink radio
   frames at 64-QAM, the standard's default fs for the bandwidth, pulled
   through the composer in PULL-sample blocks. A round is ONE radio frame,
   not TOTAL: the synth renders a frame whole when it needs the next, and a
   frame (307,200 samples at 20 MHz) is longer than TOTAL, so a TOTAL round
   crossing no frame boundary renders nothing and the minimum over rounds
   times a copy (it read 0.4 ns a sample). From the warm-up on, each round
   starts on a frame boundary and renders exactly one frame. The data is a
   PN15 Field of whole radio frames, sized from the Downlink's own
   data_bits, so no round runs it dry. A window adds the frame's tail and
   the synth's add of it onto the next (the seam). */
static void
bench_cell (jm_bench_t *bench, const char *name, int standard, double bw,
            size_t window, float _Complex *out)
{
  static double        t[ITERATIONS];
  dp_cellular_state_t *d = dp_cellular_create (
      standard, dp_cellular_n_rb_for_bandwidth (standard, bw), 0u,
      DP_CELLULAR_QAM64, 0u, 0u, (uint32_t)window, NULL);
  if (!d)
    {
      fprintf (stderr, "cellular create failed (%s)\n", name);
      exit (1);
    }
  const size_t    frames = (size_t)ITERATIONS + 2u; /* the warm-up, a spare */
  const size_t    len    = d->frame_len;
  dp_wfm_source_t src    = DP_WFM_SOURCE_DEFAULTS;
  src.type               = DP_WFM_SYNTH_FRAMES;
  src.snr                = 100.0;
  src.standard           = standard + 1; /* ofdm_standard: auto first */
  src.bandwidth          = bw;
  src.window             = window;
  src.data               = (dp_wfm_seq_t){ .kind     = DP_WFM_SEQ_PN,
                                           .len      = frames * d->data_bits,
                                           .reg_bits = 15,
                                           .seed     = 1 };
  const double fs        = d->fs;
  dp_cellular_destroy (d);
  dp_wfm_segment_t        seg = { .sources = &src, .n_sources = 1, .fs = fs };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 1);
  if (!c)
    {
      fprintf (stderr, "cellular compose create failed (%s): %s\n", name,
               dp_wfm_scene_error (&seg, 1, 0, 1));
      exit (1);
    }
  /* a frame need not be whole PULL blocks (150 n_fft samples), so the last
     pull of each frame is its remainder */
  for (size_t done = 0; done < len; done += PULL) /* warm up: one frame */
    (void)dp_wfm_compose_execute (c, out,
                                  len - done < PULL ? len - done : PULL);
  for (int r = 0; r < ITERATIONS; r++)
    {
      const uint64_t t0 = jm_bench_now_ns ();
      for (size_t done = 0; done < len; done += PULL)
        (void)dp_wfm_compose_execute (c, out,
                                      len - done < PULL ? len - done : PULL);
      t[r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
  dp_bench_record (bench, name, t, ITERATIONS, len, "sample");
  dp_wfm_compose_destroy (c);
}

int
main (void)
{
  jm_bench_t              _bench = { 0 };
  uint64_t                t0, t1;
  static double           t[N_CFG][ITERATIONS];
  dp_wfm_compose_state_t *comp[N_CFG] = { 0 };
  dp_wfm_source_t         src[N_CFG];
  dp_wfm_segment_t        seg[N_CFG];
  float _Complex         *out = NULL;
  char                    name[72];

  out = malloc (PULL * sizeof *out);
  if (!out)
    return 1;

  for (int c = 0; c < N_CFG; c++)
    {
      /* A plain tone at a high SNR: the cheapest per-sample work the engine
         offers, so the boundary is as large a share as it can be. */
      src[c] = (dp_wfm_source_t){ .type      = 0,
                                  .freq      = 1e5,
                                  .snr       = 100.0,
                                  .snr_mode  = 0,
                                  .seed      = 1,
                                  .sps       = 8,
                                  .pn_length = 7,
                                  .pn_poly   = 0 };
      seg[c] = (dp_wfm_segment_t){ .sources     = &src[c],
                                   .n_sources   = 1,
                                   .fs          = FS,
                                   .num_samples = seg_len[c],
                                   .off_samples = 0 };
      /* continuous = 1: the sequence never ends, so no round pays a create
         or runs the composer dry. */
      comp[c] = dp_wfm_compose_create (&seg[c], 1, 0, 1);
      if (!comp[c])
        {
          fprintf (stderr, "compose create failed (seg_len %zu)\n",
                   seg_len[c]);
          return 1;
        }
    }

  printf ("=== wfm_compose (multi-segment composer over one synth) ===\n");
  printf ("%d samples per round in %d-sample pulls, %d rounds, min over "
          "rounds\n\n",
          TOTAL, PULL, ITERATIONS);

  DP_BENCH_SETTLE ((void)dp_wfm_compose_execute (comp[REF_IDX], out, PULL));

  /* Rounds outside, segment lengths inside: the entire result is the
     difference between these rows, so a thermal step must not land on one
     segment length alone. */
  for (int r = 0; r < ITERATIONS; r++)
    for (int c = 0; c < N_CFG; c++)
      {
        t0 = jm_bench_now_ns ();
        for (size_t done = 0; done < TOTAL; done += PULL)
          (void)dp_wfm_compose_execute (comp[c], out, PULL);
        t1      = jm_bench_now_ns ();
        t[c][r] = jm_bench_elapsed_sec (t0, t1);
      }

  for (int c = 0; c < N_CFG; c++)
    {
      (void)snprintf (name, sizeof name, "execute[seg=%zu,boundaries=%zu]",
                      seg_len[c], (size_t)TOTAL / seg_len[c]);
      dp_bench_record (&_bench, name, t[c], ITERATIONS, TOTAL, "sample");
    }

  printf ("\n  the boundary, by subtraction from the %zu-sample segment:\n",
          seg_len[REF_IDX]);
  {
    const double base   = dp_bench_min (t[REF_IDX], ITERATIONS);
    const double per_s  = base / (double)TOTAL;
    const size_t base_b = (size_t)TOTAL / seg_len[REF_IDX];

    for (int c = 0; c < N_CFG; c++)
      {
        const size_t nb = (size_t)TOTAL / seg_len[c];
        const double d  = dp_bench_min (t[c], ITERATIONS) - base;
        if (nb <= base_b)
          {
            printf ("    seg=%-7zu %4zu boundaries   (baseline)\n", seg_len[c],
                    nb);
            continue;
          }
        printf ("    seg=%-7zu %4zu boundaries   %7.2f us each  "
                "= %8.0f samples\n",
                seg_len[c], nb, d / (double)(nb - base_b) * 1e6,
                d / (double)(nb - base_b) / per_s);
      }
  }
  printf ("  The samples-equivalent column is the one to design against: a\n"
          "  burst schedule whose segments are shorter than that number is\n"
          "  spending more on starting waveforms than on emitting them.\n");

  printf ("\n=== an ofdm source, per output sample ===\n");
  bench_ofdm (&_bench, "ofdm[6 Mb/s,M=1]", 6, 20e6, out);
  bench_ofdm (&_bench, "ofdm[54 Mb/s,M=1]", 54, 20e6, out);
  bench_ofdm (&_bench, "ofdm[54 Mb/s,M=2]", 54, 40e6, out);
  bench_cell (&_bench, "ofdm[lte,20 MHz]", DP_CELLULAR_LTE, 20e6, 0u, out);
  bench_cell (&_bench, "ofdm[nr,20 MHz]", DP_CELLULAR_NR, 20e6, 0u, out);
  bench_cell (&_bench, "ofdm[nr,20 MHz,window=8]", DP_CELLULAR_NR, 20e6, 8u,
              out);

  for (int c = 0; c < N_CFG; c++)
    dp_wfm_compose_destroy (comp[c]);
  free (out);
  jm_bench_write_json (&_bench, "wfm_compose");
  return 0;
}
