/*
 * pipeline_demo.c — NATS PUSH/PULL pipeline demo.
 *
 * Requires a running nats-server (e.g. `nats-server -js`, or
 * `docker run -p 4222:4222 nats:2.10 -js`) — the PUSH/PULL pipeline uses the
 * NATS JetStream work-queue tier, which needs a broker.
 *
 * Two threads in-process:
 *   Producer  PUSH  binds   nats://127.0.0.1:4222/dp-pipeline-demo-<pid>
 *   Consumer  PULL  connects the same endpoint
 *
 * The producer sends 100 batches of 1024 CF64 samples using a
 * frequency-modulated complex tone.  The consumer receives every batch,
 * computes signal power, and prints a summary.
 *
 * Build:
 *   make build
 *   ./build/native/examples/pipeline_demo
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include <doppler/doppler.h>
#include <doppler/stream/stream.h>

#include "doppler/dp_complex.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char ENDPOINT[96];

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define NUM_BATCHES 100
#define SAMPLES_PER_BATCH 1024

DP_THREAD_FN (producer_thread, arg)
{
  (void)arg;
  printf ("Producer: starting...\n");

  dp_push_t *ctx = dp_push_create (ENDPOINT, DP_CF64);
  if (!ctx)
    {
      fputs ("Producer: dp_push_create failed\n", stderr);
      DP_THREAD_RETURN;
    }

  dp_thread_sleep_us (100000); /* allow consumer to connect */

  double _Complex *samples
      = malloc (SAMPLES_PER_BATCH * sizeof (double _Complex));
  if (!samples)
    {
      dp_push_destroy (ctx);
      DP_THREAD_RETURN;
    }

  for (int batch = 0; batch < NUM_BATCHES; batch++)
    {
      for (int i = 0; i < SAMPLES_PER_BATCH; i++)
        {
          double t = 2.0 * M_PI * (double)i / SAMPLES_PER_BATCH;
          double fm
              = 1.0 + 0.5 * sin (2.0 * M_PI * (double)batch / NUM_BATCHES);
          samples[i]
              = (0.8 * cos (fm * t)) + (0.8 * sin (fm * t)) * _Complex_I;
        }

      int rc = dp_push_send_cf64 (ctx, samples, SAMPLES_PER_BATCH, 1e6, 2.4e9);
      if (rc != DP_OK)
        {
          fprintf (stderr, "Producer: send error: %s\n", dp_strerror (rc));
          break;
        }

      if ((batch + 1) % 10 == 0)
        printf ("Producer: sent batch %d/%d\n", batch + 1, NUM_BATCHES);

      dp_thread_sleep_us (1000);
    }

  printf ("Producer: done.\n");
  free (samples);
  /* No drain needed: a Push send returns only once the server has stored
     the frame (a JetStream publish), so there is no tail to lose. */
  dp_push_destroy (ctx);
  DP_THREAD_RETURN;
}

DP_THREAD_FN (consumer_thread, arg)
{
  (void)arg;
  printf ("Consumer: connecting to %s\n", ENDPOINT);

  /* The NATS JetStream pull consumer attaches to the work-queue stream that
   * the producer's push_create provisions, so the stream may not exist yet
   * if this thread wins the race to start first. Retry until it lands. */
  dp_pull_t *ctx = NULL;
  for (int attempt = 0; attempt < 100 && !ctx; attempt++)
    {
      ctx = dp_pull_create (ENDPOINT);
      if (!ctx)
        dp_thread_sleep_us (20000); /* 20 ms */
    }
  if (!ctx)
    {
      fputs ("Consumer: dp_pull_create failed\n", stderr);
      DP_THREAD_RETURN;
    }

  int      batches     = 0;
  uint64_t total_samps = 0;
  double   power_sum   = 0.0;

  for (int i = 0; i < NUM_BATCHES; i++)
    {
      dp_msg_t   *msg = NULL;
      dp_header_t hdr;

      if (dp_pull_recv (ctx, &msg, &hdr) != DP_OK)
        {
          fprintf (stderr, "Consumer: recv error\n");
          break;
        }

      size_t           n    = dp_msg_num_samples (msg);
      dp_sample_type_t type = dp_msg_sample_type (msg);
      batches++;
      total_samps += n;

      double pwr = dp_msg_mean_power (msg);
      power_sum += pwr;

      if (i == 0)
        printf ("Consumer: first batch — type=%s  n=%zu  rate=%.2f MHz"
                "  seq=%llu\n",
                dp_sample_type_str (type), n, hdr.sample_rate / 1e6,
                (unsigned long long)hdr.sequence);
      if ((i + 1) % 10 == 0)
        printf ("Consumer: batch %3d/%d  power=%.4f (%.2f dB)\n", batches,
                NUM_BATCHES, pwr, 10.0 * log10 (pwr + 1e-12));

      /* No-op on transports without acks; required on the JetStream pull
       * tier so the durable consumer keeps delivering. */
      dp_msg_ack (msg);
      dp_msg_free (msg);
    }

  double mean_pwr = batches > 0 ? power_sum / batches : 0.0;
  double kb       = (double)(total_samps * sizeof (double _Complex)) / 1024.0;
  printf ("Consumer: done — %d/%d batches  %llu samples  %.2f KB"
          "  mean power=%.4f (%.2f dB)\n",
          batches, NUM_BATCHES, (unsigned long long)total_samps, kb, mean_pwr,
          10.0 * log10 (mean_pwr + 1e-12));

  dp_pull_destroy (ctx);
  DP_THREAD_RETURN;
}

int
main (int argc, char *argv[])
{
  snprintf (ENDPOINT, sizeof ENDPOINT,
            "nats://127.0.0.1:4222/dp-pipeline-demo-%llu",
            (unsigned long long)dp_mono_ns ());

  if (argc > 1
      && (strcmp (argv[1], "--help") == 0 || strcmp (argv[1], "-h") == 0))
    {
      printf ("Usage: %s\n\n", argv[0]);
      printf ("PUSH/PULL pipeline demo — two in-process threads,\n");
      printf ("%d batches of %d CF64 samples via %s\n", NUM_BATCHES,
              SAMPLES_PER_BATCH, ENDPOINT);
      printf ("Requires a running nats-server (e.g. `nats-server -js`).\n\n");
      return 0;
    }

  printf ("=== doppler Pipeline Demo ===\n");
  printf ("  Transport: %s\n", ENDPOINT);
  printf ("  Batches:   %d x %d CF64 samples\n", NUM_BATCHES,
          SAMPLES_PER_BATCH);
  printf ("  Data:      %.2f KB total\n\n",
          (double)(NUM_BATCHES * SAMPLES_PER_BATCH * sizeof (double _Complex))
              / 1024.0);

  dp_thread_t prod, cons;
  dp_thread_create (&prod, producer_thread, NULL);
  dp_thread_create (&cons, consumer_thread, NULL);
  dp_thread_join (prod);
  dp_thread_join (cons);

  printf ("\nDemo complete.\n");
  return 0;
}
