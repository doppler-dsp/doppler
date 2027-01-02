/**
 * @file test_dp_live_async_dsss.c
 * @brief What AsyncDsssReceiver and its pool show, against the scene's truth.
 *
 * The signals are CCSDS 415.1-B-1 links with frames of sixteen octets, at the
 * rate where a code period is no whole number of samples.
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "doppler/dp_live/dp_live_async_dsss.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/timing/timing_core.h"
#include "dp_live_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS DP_CCSDS_415_FS
#define FC DP_CCSDS_415_FC_LO
#define OCTETS 16u
#define N_FRAME 28u
#define N_EM 3

static uint8_t code[DP_CCSDS_415_SF];
static char    text[DP_LIVE_MAX_BYTES];

/* The message of `v`, made now. */
static const char *
shown (dp_live_t *v)
{
  DP_CHECK (dp__live_send_now (v) == DP_OK);
  (void)dp_live_read_json (v, text, sizeof text);
  return text;
}

static int
in_sent (const dp_live_sent_t *s, const char *t, const char *item)
{
  for (size_t k = 0; k < s->n; k++)
    if (dp_live_is (t, item, "data", dp_live_sent_data (s, k)))
      return 1;
  return 0;
}

/* The list has every frame that was counted, and its newest good one is the
   last frame: its data is in that one's bits. */
static void
list_right (const char *t, const char *item)
{
  const double good  = dp_live_num (t, item, "passed");
  const double total = dp_live_num (t, item, "total");
  DP_CHECK (total == good + dp_live_num (t, item, "failed"));
  const char *rows = dp_live_at (t, item, "rows");
  const char *data = dp_live_at (t, item, "data");
  DP_CHECK_MSG (rows && data, "a receiver with a frame lists its frames");
  if (!rows || !data)
    return;
  size_t       n   = 0;
  const char  *ok  = NULL;
  const size_t end = strcspn (rows, "]");
  for (const char *r = rows;
       (r = strstr (r, "\"number\":")) != NULL && (size_t)(r - rows) < end;
       r++, n++)
    {
      DP_CHECK_MSG (atof (r + 9) == total - (double)n,
                    "numbered from the newest down, with none left out");
      const char *check = strstr (r, "\"check\":");
      if (!ok && !strncmp (check + 8, "\"ok\"", 4))
        ok = strstr (r, "\"bits\":\"") + 8;
    }
  DP_CHECK (n == (total < DP_LIVE_FRAMES ? (size_t)total : DP_LIVE_FRAMES));
  if (!ok || *data != '"')
    return;
  char want[2 * OCTETS + 1];
  memcpy (want, data + 1, 2 * OCTETS);
  want[2 * OCTETS]  = 0;
  const char *found = strstr (ok, want);
  DP_CHECK_MSG (found && found < ok + strcspn (ok, "\""),
                "the last good frame is the list's");
  DP_CHECK (!strncmp (ok, "eb90", 4));
}

/* One receiver, in two pushes of very different length, each from a receiver
   of its own over one stream. The signal leaves, and the receiver lets go. */
static int
one_receiver (void)
{
  enum
  {
    LONG = 65536
  };
  const double   f0 = 1234.5, off_s = 2.2, end_s = 2.9;
  dp_live_sent_t s;
  dp_air_t       air;
  if (dp_live_sent_make (&s, N_FRAME, OCTETS, 11u))
    return 1;
  dp_air_emitter_t em = dp_live_emitter (&s, code, FC, f0, 0.05, 7u);
  em.off_s            = off_s;
  DP_REQUIRE (dp_air_init (&air, &em, 1, FS, em.cn0_dbhz, 415u, LONG));
  float _Complex *x   = (float _Complex *)malloc (LONG * sizeof *x);
  float _Complex *out = (float _Complex *)malloc (LONG * sizeof *out);
  DP_REQUIRE (x && out);

  dp_async_dsss_receiver_state_t *rx[2];
  dp_live_t                      *v[2];
  char                            path[2][512];
  for (int k = 0; k < 2; k++)
    {
      rx[k] = dp_s415_rx_shipped (code, FC, FS, true);
      snprintf (path[k], sizeof path[k], "%s/dp_live_rx_%llu_%d",
                dp_test_tmpdir (), (unsigned long long)dp_real_ns (), k);
      v[k] = dp__live_create_why (path[k], NULL);
      DP_REQUIRE (rx[k] && v[k]);
    }
  /* The probe beside the getter: one number. */
  dp_tlm_t *tlm = dp_tlm_create (1u << 16);
  DP_REQUIRE (tlm
              && !dp_async_dsss_receiver_set_telemetry (rx[1], tlm, "rx", 1));
  const int id = dp_tlm_probe_id (tlm, "rx.cn0");
  DP_REQUIRE (id >= 0);

  /* Before the first sample every name is there. */
  for (int k = 0; k < 2; k++)
    dp_async_dsss_receiver_live (rx[k], v[k]);
  const char *t = shown (v[0]);
  DP_CHECK (dp_live_is (t, NULL, "lock", "searching"));
  DP_CHECK (dp_live_num (t, NULL, "since") == 0.0);
  DP_CHECK (dp_live_num (t, NULL, "carrier") == FC / 1e9);
  DP_CHECK (dp_live_num (t, NULL, "passed") == 0
            && dp_live_num (t, NULL, "failed") == 0);
  static const char *const NONE[]
      = { "cn0", "esn0", "doppler", "code_phase", "scid", "data", "octets" };
  for (size_t i = 0; i < sizeof NONE / sizeof *NONE; i++)
    DP_CHECK_MSG (isnan (dp_live_num (t, NULL, NONE[i])), NONE[i]);

  size_t   yes = 0, refining = 0, held = 0, released = 0, probe = 0;
  size_t   n_cn0 = 0, with_data = 0;
  double   sum_cn0 = 0.0, worst = 0.0, between = 0.0, jump = 0.0, last = NAN;
  double   worst_hz = 0.0;
  uint64_t at       = 0;
  while ((double)at < end_s * FS)
    {
      DP_REQUIRE (dp_air_next (&air, x, LONG));
      (void)dp_async_dsss_receiver_steps (rx[0], x, LONG, out, LONG);
      dp_live_make_due (v[0]);
      dp_async_dsss_receiver_live (rx[0], v[0]);
      size_t reads = 0;
      double sum   = 0.0;
      for (size_t k = 0; k < LONG; k += 1009)
        {
          const size_t n = LONG - k < 1009 ? LONG - k : 1009;
          (void)dp_async_dsss_receiver_steps (rx[1], x + k, n, out, LONG);
          /* Only the last of these is due. What the others saw counts. */
          if (k + n == LONG)
            dp_live_make_due (v[1]);
          dp_async_dsss_receiver_live (rx[1], v[1]);
          const double read = dp_async_dsss_receiver_get_cn0_dbhz_now (rx[1]);
          if (read > 0.0)
            {
              /* Lost, and not yet seeded again: what the loop measured last
                 is still there, and is no C/N0 now. */
              rx[1]->state = DP_ASYNC_DSSS_RX_LOST;
              DP_CHECK (dp_async_dsss_receiver_get_cn0_dbhz_now (rx[1])
                        == 0.0);
              rx[1]->state = DP_ASYNC_DSSS_RX_TRACKING;
            }
          reads = read > 0.0 ? reads + 1u : 0u;
          sum   = read > 0.0 ? sum + read : 0.0;
          dp_tlm_rec_t rec[256];
          for (size_t got; (got = dp_tlm_read (tlm, 256, rec, 256)) > 0;)
            for (size_t i = 0; i < got; i++)
              if (rec[i].probe == id
                  && dp_async_dsss_receiver_get_tracking (rx[1]))
                {
                  probe++;
                  last = rec[i].value;
                }
          if (probe && dp_async_dsss_receiver_get_tracking (rx[1]))
            DP_CHECK (
                fabs (last - dp_async_dsss_receiver_get_cn0_dbhz_now (rx[1]))
                < 1e-4);
          else if (!dp_async_dsss_receiver_get_tracking (rx[1]))
            DP_CHECK (dp_async_dsss_receiver_get_cn0_dbhz_now (rx[1]) == 0.0);
        }
      at += LONG;
      DP_CHECK (rx[0]->samples_in == at && rx[1]->samples_in == at);

      static char a[sizeof text];
      DP_REQUIRE (strlen (shown (v[0])) < sizeof a);
      strcpy (a, text);
      const char *b  = shown (v[1]);
      const int   on = (double)at < off_s * FS;
      /* The mean of all 65 readings, and not the last one. */
      DP_CHECK (isnan (dp_live_num (b, NULL, "cn0")) == !reads);
      if (reads)
        DP_CHECK_NEAR (dp_live_num (b, NULL, "cn0"), sum / (double)reads,
                       1e-9);
      for (int k = 0; k < 2; k++)
        {
          const char                           *m = k ? b : a;
          const dp_async_dsss_receiver_status_t st
              = dp_async_dsss_receiver_status (rx[k]);
          const int have = st.state == DP_ASYNC_DSSS_RX_TRACKING
                           || st.state == DP_ASYNC_DSSS_RX_REFINING;
          DP_CHECK (dp_live_is (m, NULL, "lock", "yes") == (st.locked != 0));
          DP_CHECK (fabs (dp_live_num (m, NULL, "since")
                          - (double)st.state_samples / FS)
                    < 1e-9);
          DP_CHECK (isnan (dp_live_num (m, NULL, "code_phase")) == !have);
          DP_CHECK (isnan (dp_live_num (m, NULL, "doppler")) == !have);
          list_right (m, NULL);
          DP_CHECK (dp_live_num (m, NULL, "passed")
                    == (double)dp_async_dsss_receiver_get_good_frames (rx[k]));
          DP_CHECK (dp_live_num (m, NULL, "failed")
                    == (double)dp_async_dsss_receiver_get_bad_frames (rx[k]));
          if (st.state == DP_ASYNC_DSSS_RX_REFINING)
            {
              refining++;
              DP_CHECK (dp_live_is (m, NULL, "lock", "refining"));
            }
          if (st.state == DP_ASYNC_DSSS_RX_SEARCHING && !on)
            {
              released++;
              DP_CHECK (dp_live_is (m, NULL, "lock", "searching"));
              DP_CHECK (isnan (dp_live_num (m, NULL, "data")));
              DP_CHECK (isnan (dp_live_num (m, NULL, "cn0")));
            }
          if (!have || !on)
            continue;
          held++;
          const double p = dp_live_num (m, NULL, "code_phase");
          DP_CHECK (p >= 0.0 && p < DP_CCSDS_415_SF);
          worst = fmax (
              worst, dp_live_apart (p, dp_live_true_phase (&air, FC, 0, at)));
          if (!st.locked)
            continue;
          yes++;
          worst_hz
              = fmax (worst_hz, fabs (dp_live_num (m, NULL, "doppler") - f0));
          const double c = dp_live_num (m, NULL, "cn0");
          if (isfinite (c))
            {
              sum_cn0 += c;
              n_cn0++;
              DP_CHECK (fabs (c - dp_live_num (m, NULL, "esn0")
                              - 10.0 * log10 (DP_CCSDS_415_SYM_TEST))
                        < 1e-6);
            }
          if (dp_async_dsss_receiver_get_good_frames (rx[k]))
            {
              with_data++;
              DP_CHECK_MSG (in_sent (&s, m, NULL),
                            "the data is a sent frame's");
              DP_CHECK (dp_live_num (m, NULL, "scid") == 42);
              DP_CHECK (dp_live_num (m, NULL, "octets") == OCTETS + 7);
            }
        }
      const double pa = dp_live_num (a, NULL, "code_phase"),
                   pb = dp_live_num (b, NULL, "code_phase");
      if (on && isfinite (pa) && isfinite (pb))
        between = fmax (between, dp_live_apart (pa, pb));
      static double before = NAN;
      if (on && isfinite (pa) && isfinite (before))
        jump = fmax (jump, dp_live_apart (pa, before));
      before = pa;
    }
  /* A chip is 2.7 samples here. A quarter of one is the loops' pull-in; taken
     as it stands, without the nominal code's, the phase would be anywhere. */
  DP_CHECK (held > 0 && yes > 0);
  DP_CHECK_NEAR (worst, 0.0, 0.25);
  DP_CHECK_NEAR (between, 0.0, 0.1);
  /* 1.8 chips a second at this Doppler, for the 6 ms of a push. */
  DP_CHECK_NEAR (jump, 0.0, 0.25);
  DP_CHECK_NEAR (worst_hz, 0.0, 10.0);
  DP_CHECK (n_cn0 > 10);
  DP_CHECK_NEAR (sum_cn0 / (double)n_cn0, em.cn0_dbhz, 1.0);
  DP_CHECK (probe > 10 && with_data > 0);
  DP_CHECK_MSG (refining > 0, "the refine was seen");
  DP_CHECK_MSG (released > 0, "the release was seen");
  /* The control: the phase as the status has it is not this value. */
  const uint64_t one_s = (uint64_t)FS;
  DP_CHECK (dp_live_apart (dp_air_truth (&air, 0, one_s).code_chips,
                           dp_live_true_phase (&air, FC, 0, one_s))
            > 1.0);
  printf ("one receiver: code phase within %.3f chip of the truth, %.4f "
          "between the two pushes, C/N0 %.2f dB-Hz for %.2f\n",
          worst, between, sum_cn0 / (double)n_cn0, em.cn0_dbhz);

  for (int k = 0; k < 2; k++)
    {
      dp_async_dsss_receiver_destroy (rx[k]);
      dp_live_destroy (v[k]);
      remove (path[k]);
    }
  dp_tlm_destroy (tlm);
  dp_air_free (&air);
  dp_live_sent_free (&s);
  free (x);
  free (out);
  return 0;
}

/* What the next message has of the frames is what the pool has: the counts,
   and for a receiver whose last call ended one, that frame. Returns how many
   of those there were. */
static size_t
frames_right (const dp_async_dsss_pool_state_t *p, const char *t,
              const dp_live_sent_t *s, int n_s)
{
  size_t ended = 0;
  for (size_t r = 0; r < p->n_receivers; r++)
    {
      const char *item = r ? "rx.1" : "rx.0";
      DP_CHECK (dp_live_num (t, item, "passed")
                == (double)dp_async_dsss_pool_good_frames (p, r));
      DP_CHECK (dp_live_num (t, item, "failed")
                == (double)dp_async_dsss_pool_bad_frames (p, r));
      list_right (t, item);
      if (!dp_async_dsss_receiver_frames_max_out (p->rx[r]))
        continue;
      /* Which of the sent ones it is, by its bits, and then by its text. */
      static uint8_t bits[65536];
      const size_t   last = dp_async_dsss_receiver_frames_max_out (p->rx[r]);
      const size_t   n    = dp_async_dsss_receiver_frame_bits (
          p->rx[r], last - 1u, bits, sizeof bits, NULL);
      int sent = 0;
      for (int e = 0; e < n_s; e++)
        for (size_t k = 0; n == s[e].frame && k < s[e].n; k++)
          if (!memcmp (bits, s[e].bits + k * n, n))
            sent |= dp_live_is (t, item, "data", dp_live_sent_data (&s[e], k));
      DP_CHECK_MSG (sent, "the frame that ended last is shown");
      ended++;
    }
  return ended;
}

/* Two frames and more in one push: the last one is shown. */
static int
many_frames (void)
{
  enum
  {
    SHORT = 65536
  };
  dp_live_sent_t s;
  dp_air_t       air;
  if (dp_live_sent_make (&s, N_FRAME, OCTETS, 12u))
    return 1;
  const size_t frame  = (size_t)((double)s.frame / DP_CCSDS_415_SYM_TEST * FS);
  const size_t large  = 5u * frame / 2u;
  dp_air_emitter_t em = dp_live_emitter (&s, code, FC, 300.0, 0.01, 8u);
  DP_REQUIRE (dp_air_init (&air, &em, 1, FS, em.cn0_dbhz, 416u, large));
  float _Complex *x   = (float _Complex *)malloc (large * sizeof *x);
  float _Complex *out = (float _Complex *)malloc (large * sizeof *out);
  dp_async_dsss_receiver_state_t *rx = dp_s415_rx_shipped (code, FC, FS, true);
  dp_live_t *v = dp__live_create_why ("/no/such/place", NULL);
  DP_REQUIRE (x && out && rx && v);
  for (uint64_t at = 0; !dp_async_dsss_receiver_get_good_frames (rx);
       at += SHORT)
    {
      DP_REQUIRE ((double)at < 2.0 * FS && dp_air_next (&air, x, SHORT));
      (void)dp_async_dsss_receiver_steps (rx, x, SHORT, out, large);
    }
  DP_REQUIRE (dp_air_next (&air, x, large));
  (void)dp_async_dsss_receiver_steps (rx, x, large, out, large);
  const size_t n = dp_async_dsss_receiver_frames_max_out (rx);
  DP_REQUIRE (n >= 2);
  dp_async_dsss_receiver_live (rx, v);
  const char *t       = shown (v);
  size_t      sent[2] = { s.n, s.n };
  for (size_t i = 0; i < 2; i++)
    {
      static uint8_t bits[65536];
      const size_t   got = dp_async_dsss_receiver_frame_bits (
          rx, i ? n - 1u : 0u, bits, sizeof bits, NULL);
      for (size_t k = 0; got == s.frame && k < s.n; k++)
        if (!memcmp (bits, s.bits + k * got, got))
          sent[i] = k;
      DP_REQUIRE (sent[i] < s.n);
    }
  DP_CHECK (dp_live_is (t, NULL, "data", dp_live_sent_data (&s, sent[1])));
  DP_CHECK (!dp_live_is (t, NULL, "data", dp_live_sent_data (&s, sent[0])));
  dp_async_dsss_receiver_destroy (rx);
  dp_live_destroy (v);
  dp_air_free (&air);
  dp_live_sent_free (&s);
  free (x);
  free (out);
  return 0;
}

/* A pool of two with three signals: one of the first two leaves, and its
   receiver takes the third. */
static int
pool_of_two (int threads)
{
  const double     off_s = 2.0, end_s = 4.0;
  const double     f0[N_EM] = { 400.0, -700.0, 900.0 };
  dp_live_sent_t   s[N_EM];
  dp_air_t         air;
  dp_air_emitter_t em[N_EM];
  for (int e = 0; e < N_EM; e++)
    {
      if (dp_live_sent_make (&s[e], N_FRAME, OCTETS, 100u + (uint32_t)e))
        return 1;
      em[e] = dp_live_emitter (&s[e], code, FC, f0[e],
                               (double[]){ 0.0102, 0.0107, 2.15 }[e],
                               41u + (uint32_t)e);
    }
  em[1].off_s                   = off_s;
  dp_async_dsss_pool_state_t *p = dp_s415_pool (code, FC, 2, 0.1, threads);
  DP_REQUIRE (p);
  /* Not a whole number of the pool's groups, so that some always waits. */
  const size_t    push = p->group + 777u;
  float _Complex *x    = (float _Complex *)malloc (push * sizeof *x);
  DP_REQUIRE (x);
  DP_REQUIRE (dp_air_init (&air, em, N_EM, FS, em[0].cn0_dbhz, 9u, push));
  char path[512];
  snprintf (path, sizeof path, "%s/dp_live_pool_%llu", dp_test_tmpdir (),
            (unsigned long long)dp_real_ns ());
  dp_live_t *v = dp__live_create_why (path, NULL);
  DP_REQUIRE (v);
  dp_async_dsss_pool_live (p, v);
  /* A second view has a message due after every fourth push only, and must
     have what the three before it brought. */
  dp_live_t *w = dp__live_create_why ("/no/such/place", NULL);
  DP_REQUIRE (w);
  dp_async_dsss_pool_live (p, w);
  (void)shown (w);
  size_t      pushes = 0, same = 0;
  const char *t = shown (v);
  DP_CHECK (dp_live_num (t, NULL, "carrier") == FC / 1e9);
  DP_CHECK (dp_live_is (t, "rx.0", "lock", "idle")
            && dp_live_is (t, "rx.1", "lock", "idle"));
  DP_CHECK (isnan (dp_live_num (t, "rx.1", "code_phase")));
  DP_CHECK (strstr (t, "rx.2") == NULL);

  size_t met[N_EM] = { 0 }, data[N_EM] = { 0 }, freed = 0, waits = 0;
  size_t ended = 0, both = 0;
  double worst = 0.0;
  /* The end of the first signal's frame that is over by end_s, and half a
     symbol for the receiver to have the whole of its last one. */
  const double   sym = 1.0 / DP_CCSDS_415_SYM_TEST, one = s[0].frame * sym;
  const double   whole = floor ((end_s - 0.0102) / one) * one;
  const uint64_t stop  = (uint64_t)((0.0102 + whole + 0.5 * sym) * FS);
  for (uint64_t at = 0; at < stop;)
    {
      const size_t n = stop - at < push ? (size_t)(stop - at) : push;
      DP_REQUIRE (dp_air_next (&air, x, n));
      (void)dp_async_dsss_pool_push (p, x, n);
      at += n;
      waits += p->carry_len > 0;
      dp_live_make_due (v);
      dp_async_dsss_pool_live (p, v);
      if (++pushes % 4 == 0)
        dp_live_make_due (w);
      dp_async_dsss_pool_live (p, w);
      both += dp_async_dsss_receiver_frames_max_out (p->rx[0])
              && dp_async_dsss_receiver_frames_max_out (p->rx[1]);
      if (pushes % 4 == 0)
        {
          static char now[sizeof text];
          strcpy (now, shown (v));
          t = shown (w);
          for (size_t r = 0; r < 2; r++)
            {
              const char *item = r ? "rx.1" : "rx.0";
              const char *a    = dp_live_at (now, item, "data");
              const char *b    = dp_live_at (t, item, "data");
              DP_REQUIRE (a && b);
              DP_CHECK_MSG (!strncmp (a, b, strcspn (a, ",}") + 1u),
                            "the last frame, whichever push it ended in");
              same += *a == '"';
            }
        }
      else if (pushes % 4 == 2)
        /* Nothing was due since the message before, and nobody made it so. */
        ended += frames_right (p, shown (w), s, N_EM);
      t = shown (v);
      for (size_t r = 0; r < 2; r++)
        {
          const char *item = r ? "rx.1" : "rx.0";
          if (dp_live_is (t, item, "lock", "idle"))
            {
              freed += (double)at > off_s * FS;
              DP_CHECK (isnan (dp_live_num (t, item, "data")));
              DP_CHECK (isnan (dp_live_num (t, item, "cn0")));
              DP_CHECK (isnan (dp_live_num (t, item, "doppler")));
            }
          if (!dp_live_is (t, item, "lock", "yes"))
            continue;
          const double hz = dp_live_num (t, item, "doppler");
          int          e  = 0;
          for (int k = 1; k < N_EM; k++)
            if (fabs (hz - f0[k]) < fabs (hz - f0[e]))
              e = k;
          if (e == 1 && (double)at > off_s * FS)
            continue; /* its signal is over, and it has yet to let go */
          met[e]++;
          DP_CHECK (fabs (hz - f0[e]) < 15.0);
          worst = fmax (
              worst, dp_live_apart (
                         dp_live_num (t, item, "code_phase"),
                         dp_live_true_phase (&air, FC, e, at - p->carry_len)));
          if (dp_live_at (t, item, "data")[0] == '"')
            {
              data[e]++;
              DP_CHECK_MSG (in_sent (&s[e], t, item),
                            "a receiver shows its own signal's data");
            }
        }
    }
  for (int e = 0; e < N_EM; e++)
    DP_CHECK_MSG (met[e] > 0 && data[e] > 0, "every signal was shown");
  DP_CHECK (ended > 0);
  /* The recording stops with a frame of the first signal, which end() brings
     out as it lets go. The last message has it, without dp_live_make_due().
     The lock is the one before, and may be. */
  const double had = dp_live_num (shown (w), "rx.0", "passed")
                     + dp_live_num (text, "rx.1", "passed");
  /* One sample more gives nobody a symbol: end() alone brings the frame. */
  DP_REQUIRE (dp_air_next (&air, x, 1));
  (void)dp_async_dsss_pool_push (p, x, 1);
  DP_REQUIRE (!p->n_sym[0] && !p->n_sym[1] && p->carry_len);
  dp_async_dsss_pool_live (p, w);
  dp_async_dsss_pool_end (p);
  dp_async_dsss_pool_live (p, w);
  t = shown (w);
  DP_CHECK (frames_right (p, t, s, N_EM) > 0);
  DP_CHECK (dp_live_num (t, "rx.0", "passed")
                + dp_live_num (t, "rx.1", "passed")
            > had);
  /* Once more with a message due: the signal is gone, and its frame stays. */
  dp_live_make_due (w);
  dp_async_dsss_pool_live (p, w);
  t = shown (w);
  DP_CHECK (frames_right (p, t, s, N_EM) > 0);
  DP_CHECK (dp_live_is (t, "rx.0", "lock", "idle")
            && dp_live_is (t, "rx.1", "lock", "idle"));
  /* A frame can end with no symbol beside it, as when its signal is lost, and
     with no message due. The next push would take it, so it is listed now. */
  const double             listed = dp_live_num (t, "rx.0", "total");
  dp_frame_reader_state_t *reader
      = (dp_frame_reader_state_t *)dp__async_dsss_receiver_reader (p->rx[0]);
  (void)dp_frame_reader_push (reader, s[0].bits, s[0].frame);
  DP_REQUIRE (dp_frame_reader_frames_max_out (reader) == 1);
  p->n_sym[0]  = 0;
  p->carry_len = 1;
  dp_async_dsss_pool_live (p, w);
  DP_CHECK (dp_live_num (shown (w), "rx.0", "total") == listed + 1.0);
  p->carry_len = 0;
  DP_CHECK (freed > 0 && waits > 0 && same > 0);
  DP_CHECK_MSG (both > 0, "two receivers got a frame in one push");
  DP_CHECK_NEAR (worst, 0.0, 0.25);
  printf ("a pool of two, %d thread(s): code phases within %.3f chip\n",
          threads, worst);
  dp_async_dsss_pool_destroy (p);
  dp_live_destroy (v);
  dp_live_destroy (w);
  remove (path);
  dp_air_free (&air);
  for (int e = 0; e < N_EM; e++)
    dp_live_sent_free (&s[e]);
  free (x);
  return 0;
}

/* A receiver with no frame and no carrier: it says so, and its frame is
   null. */
static int
without_a_frame (void)
{
  dp_async_dsss_receiver_state_t *rx = dp_s415_build (
      code, FC, 0.0, true, FS, DP_CCSDS_415_SYM_TEST, true, NULL, NULL);
  DP_REQUIRE (rx);
  DP_CHECK (dp_async_dsss_receiver_frame_desc (rx) == NULL);
  dp_live_t *v = dp__live_create_why ("/no/such/place", NULL);
  DP_REQUIRE (v);
  dp_async_dsss_receiver_live (rx, v);
  const char *t = shown (v);
  DP_CHECK (isnan (dp_live_num (t, NULL, "passed"))
            && isnan (dp_live_num (t, NULL, "failed")));
  DP_CHECK_MSG (strstr (t, "\"frame\":null"), t);
  DP_CHECK_MSG (strstr (t, "\"frames\":null"), t);
  dp_live_destroy (v);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

int
main (void)
{
  dp_dsss_gold_1023 (code);
  if (one_receiver () || many_frames () || pool_of_two (1) || pool_of_two (3)
      || without_a_frame ())
    return 1;
  DP_TEST_END ("test_dp_live_async_dsss");
}
