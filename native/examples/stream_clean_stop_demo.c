/*
 * stream_clean_stop_demo.c -- stop a sender and its receivers cleanly.
 *
 * One program sends frames from its main thread while two threads block in
 * dp_sub_recv() with no timeout. Ctrl+C has to end all three, and the three
 * end for different reasons:
 *
 *   the sender        sees the stop flag, sends end-of-stream, and drains, so
 *                     its last frames reach the broker
 *   the listener      hears that end-of-stream: DP_ERR_EOF, after the last
 *                     frame
 *   the quiet one     listens where nobody sends, so no ending ever comes;
 *                     main destroys its socket: DP_ERR_CLOSED
 *
 * Two details are easy to get wrong:
 *
 *   - The stop flag is the whole process's. While it is set every receive
 *     here returns DP_ERR_INTERRUPTED at once, so a listener that quit on
 *     that would miss the frames still coming and the ending. The sender
 *     clears the flag before it sends the ending, and a listener that was
 *     interrupted goes back to listening. (A program that only receives
 *     quits on it instead: see receiver.c.)
 *   - Destroying a socket another thread uses is safe during a call, and
 *     between two calls only if that thread holds the socket. So each thread
 *     has a dp_ctx_retain(), taken before the thread starts.
 *
 * Build and run (needs a NATS broker on 127.0.0.1:4222, `make nats-up`):
 *   make build
 *   ./build/native/examples/stream_clean_stop_demo      # stops by itself
 *   ./build/native/examples/stream_clean_stop_demo 0    # runs until Ctrl+C
 *
 * It exits 0 only if all three ended as above and no frame was lost from
 * the end. Its Python twin is src/doppler/examples/stream_clean_stop_demo.py.
 */

#include <doppler/stream/stream.h>

#include "doppler/dp_complex.h"
#include "doppler/dp_interrupt.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"

#include <inttypes.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#define FRAME_SAMPLES 1024
#define DEFAULT_FRAMES 500
#define ENDING_WAIT_MS 5000

typedef struct
{
  dp_sub_t  *sub;
  uint64_t   frames; /* received */
  uint64_t   first;  /* sequence number of the first one */
  uint64_t   last;   /* and of the last one */
  int        ending; /* why the loop ended: a DP_ERR_* code */
  atomic_int done;
} listener_t;

static void
on_ctrl_c (int sig)
{
  (void)sig;
  dp_interrupt (); /* safe in a signal handler; wakes every wait */
}

DP_THREAD_FN (listen_thread, arg)
{
  listener_t *l = arg;
  int         rc;

  do
    {
      dp_msg_t   *msg = NULL;
      dp_header_t hdr;

      rc = dp_sub_recv (l->sub, &msg, &hdr); /* blocks: no timeout is set */
      if (rc == DP_OK)
        {
          if (l->frames++ == 0)
            l->first = hdr.sequence;
          l->last = hdr.sequence;
          dp_msg_free (msg);
        }
      else if (rc == DP_ERR_INTERRUPTED)
        dp_thread_sleep_us (10000); /* the sender clears the flag soon */
    }
  while (rc == DP_OK || rc == DP_ERR_INTERRUPTED);

  l->ending = rc;
  dp_ctx_release (l->sub); /* this thread's hold, from start_listener() */
  atomic_store (&l->done, 1);
  DP_THREAD_RETURN;
}

/* Connect, take the thread's hold, start the thread. */
static int
start_listener (listener_t *l, dp_thread_t *th, const char *endpoint)
{
  l->sub = dp_sub_create (endpoint);
  if (!l->sub)
    return -1;
  if (dp_ctx_retain (l->sub) != DP_OK)
    {
      dp_sub_destroy (l->sub);
      return -1;
    }
  if (dp_thread_create (th, listen_thread, l) != 0)
    {
      dp_ctx_release (l->sub);
      dp_sub_destroy (l->sub);
      return -1;
    }
  return 0;
}

int
main (int argc, char **argv)
{
  /* 0 means "until Ctrl+C". */
  uint64_t limit
      = argc > 1 ? strtoull (argv[1], NULL, 10) : (uint64_t)DEFAULT_FRAMES;

  /* First, before anything connects: a signal that arrives with no handler
     installed kills the process. */
  signal (SIGINT, on_ctrl_c);

  /* Subjects of this run's own, so two runs cannot hear each other. */
  char     data_ep[96], quiet_ep[96];
  uint64_t run = dp_get_timestamp_ns ();
  snprintf (data_ep, sizeof data_ep,
            "nats://127.0.0.1:4222/clean-stop-%" PRIu64, run);
  snprintf (quiet_ep, sizeof quiet_ep,
            "nats://127.0.0.1:4222/clean-stop-quiet-%" PRIu64, run);

  dp_pub_t *pub = dp_pub_create (data_ep, DP_CF32);
  if (!pub)
    {
      fputs ("no NATS broker on 127.0.0.1:4222 (make nats-up)\n", stderr);
      return 1;
    }

  static listener_t data, quiet; /* zeroed */
  dp_thread_t       data_th, quiet_th;
  if (start_listener (&data, &data_th, data_ep) != 0)
    {
      fputs ("cannot start the listener\n", stderr);
      dp_pub_destroy (pub);
      return 1;
    }
  if (start_listener (&quiet, &quiet_th, quiet_ep) != 0)
    {
      fputs ("cannot start the quiet listener\n", stderr);
      dp_sub_destroy (data.sub);
      dp_thread_join (data_th);
      dp_pub_destroy (pub);
      return 1;
    }
  dp_thread_sleep_us (200000); /* let the subscriptions reach the broker */

  printf ("sending; %s\n", limit ? "stops by itself" : "press Ctrl+C to stop");
  fflush (stdout);

  /* 1. Send until somebody asks for a stop. */
  static float _Complex frame[FRAME_SAMPLES];
  uint64_t sent = 0;
  int      rc   = DP_OK;
  while (rc == DP_OK && !dp_interrupted ())
    {
      rc = dp_pub_send_cf32 (pub, frame, FRAME_SAMPLES, 1e6, 0.0);
      if (rc == DP_OK && ++sent == limit)
        dp_interrupt (); /* exactly what the Ctrl+C handler does */
      dp_thread_sleep_us (1000);
    }

  /* 2. The request has been taken. Clear it, or no receive in this process
        can hear what comes next. */
  dp_resume ();

  /* 3. Say that the stream is over, then wait until the broker has it all.
        In this order: a drained socket sends nothing more. */
  int eos     = dp_pub_send_eos (pub);
  int drained = dp_stream_drain (pub, ENDING_WAIT_MS);
  dp_pub_destroy (pub);

  /* 4. Give the listener time to hear it. PUB/SUB may lose any frame, the
        ending too, so this wait has a limit. */
  for (int ms = 0; ms < ENDING_WAIT_MS && !atomic_load (&data.done); ms += 10)
    dp_thread_sleep_us (10000);

  /* 5. Close both sockets. The quiet listener ends here, and so would the
        other one had it missed its ending. */
  dp_sub_destroy (data.sub);
  dp_sub_destroy (quiet.sub);
  dp_thread_join (data_th);
  dp_thread_join (quiet_th);

  printf ("sender:   %" PRIu64 " frames, then end-of-stream\n", sent);
  printf ("listener: %" PRIu64 " frames, ended by: %s\n", data.frames,
          dp_strerror (data.ending));
  printf ("quiet:    %" PRIu64 " frames, ended by: %s\n", quiet.frames,
          dp_strerror (quiet.ending));

  if (rc != DP_OK || eos != DP_OK || drained != DP_OK)
    {
      fprintf (stderr, "FAIL: send %d, end-of-stream %d, drain %d\n", rc, eos,
               drained);
      return 1;
    }
  if (data.ending != DP_ERR_EOF || quiet.ending != DP_ERR_CLOSED)
    {
      fputs ("FAIL: a listener ended for the wrong reason\n", stderr);
      return 1;
    }
  if (data.frames == 0 || data.last + 1 != sent
      || data.last - data.first + 1 != data.frames)
    {
      fputs ("FAIL: frames were lost\n", stderr);
      return 1;
    }
  puts ("OK");
  return 0;
}
