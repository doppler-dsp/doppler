/*
 * test_stream_nats_core.c — C-level round-trip tests against a real
 * nats-server, exercising stream.h's dp_pub/sub/req/rep_* directly.
 *
 * Skips (exit 77, CTest SKIP_RETURN_CODE) rather than fails when no
 * nats-server is reachable on 127.0.0.1:4222 -- this is an integration
 * test against a live broker, not a unit test of pure logic.
 */
#define DP_TEST_VERBOSE 1
#include "doppler/stream/stream.h"
#include "dp_test.h"

/* Forging a frame the parser must REJECT is the whole point of the
   poison test below, and no doppler API can produce one -- every
   writer emits a well-formed header. So this one test reaches the
   transport directly. stream_nats.c remains the only place the
   LIBRARY includes it. */
#include <nats.h>

#include "doppler/dp_complex.h"
#include "doppler/dp_thread.h"
#include "dp_nats_test.h"
#include <limits.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------
 * test_pub_sub_roundtrip
 * ------------------------------------------------------------------ */
static void
test_pub_sub_roundtrip (void)
{
  printf ("\n-- PUB/SUB round-trip --\n");
  const char *ep = dp_nats_endpoint ("pubsub");

  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  dp_nats_settle ();

  dp_pub_t *pub = dp_pub_create (ep, DP_CF64);
  DP_CHECK (pub != NULL);
  dp_nats_settle ();

  double _Complex tx[3] = { 1 + 2 * I, 3 + 4 * I, 5 + 6 * I };
  DP_CHECK (dp_pub_send_cf64 (pub, tx, 3, 48000.0, 915e6) == DP_OK);

  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  dp_sub_set_timeout (sub, 3000);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
  DP_CHECK (msg != NULL);
  if (msg)
    {
      DP_CHECK (dp_msg_num_samples (msg) == 3);
      double _Complex *rx = (double _Complex *)dp_msg_data (msg);
      DP_CHECK (memcmp (rx, tx, sizeof tx) == 0);
      DP_CHECK (hdr.sample_rate == 48000.0);
      DP_CHECK (hdr.center_freq == 915e6);
      dp_msg_free (msg);
    }

  dp_pub_destroy (pub);
  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_eos_ends_the_stream
 *
 * The point of the whole contract: a subscriber learns the sender has
 * finished instead of inferring it from silence. Before this, "no frame
 * arrived" meant either "the sender is idle" or "the sender is gone", and
 * nothing could tell them apart.
 * ------------------------------------------------------------------ */
static void
test_eos_ends_the_stream (void)
{
  printf ("\n-- end of stream --\n");
  const char *ep = dp_nats_endpoint ("eos");

  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  dp_nats_settle ();

  dp_pub_t *pub = dp_pub_create (ep, DP_CF64);
  DP_CHECK (pub != NULL);
  dp_nats_settle ();

  /* Data first, so the marker is proven to arrive AFTER a real frame
     rather than instead of one. */
  double _Complex tx[2] = { 1 + 1 * I, 2 + 2 * I };
  DP_CHECK (dp_pub_send_cf64 (pub, tx, 2, 48000.0, 915e6) == DP_OK);
  DP_CHECK (dp_pub_send_eos (pub) == DP_OK);

  dp_sub_set_timeout (sub, 3000);

  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
  DP_CHECK (msg != NULL);
  if (msg)
    {
      DP_CHECK (dp_msg_num_samples (msg) == 2);
      dp_msg_free (msg);
    }

  /* The marker: reported as a STATE, not handed back as an empty frame the
     caller would have to recognise. */
  msg = NULL;
  DP_CHECK_MSG (dp_sub_recv (sub, &msg, &hdr) == DP_ERR_EOF,
                "a subscriber must learn the sender finished, rather than "
                "waiting out a timeout that means only 'not yet'");
  DP_CHECK_MSG (msg == NULL,
                "no message is produced for an end-of-stream frame, so "
                "there is nothing for the caller to free");

  /* DP_ERR_EOF is distinct from DP_ERR_TIMEOUT, which is the whole point:
     with nothing further sent, the next receive times out rather than
     repeating the end-of-stream. */
  msg = NULL;
  dp_sub_set_timeout (sub, 300);
  DP_CHECK_MSG (dp_sub_recv (sub, &msg, &hdr) == DP_ERR_TIMEOUT,
                "'finished' and 'nothing yet' must not be the same answer");

  dp_pub_destroy (pub);
  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_eos_is_acked_on_the_work_queue
 *
 * PULL is an explicit-ack consumer on a WorkQueue stream, and an EOS
 * frame is the one message the CALLER can never ack: it is reported as a
 * state and no dp_msg_t is handed back. So if the receive path does not
 * ack it, nothing does -- it redelivers every AckWait forever, is never
 * removed from the stream, and the next run against the subject opens
 * onto an ending that belongs to the previous one.
 *
 * The wait below is the consumer's own AckWait (5 s, set in
 * nats_pull_subscribe) plus a margin. Nothing cheaper observes this:
 * a redelivery is only scheduled when that timer expires, so a shorter
 * wait cannot tell an acked message from an unacked one and would pass
 * either way.
 * ------------------------------------------------------------------ */
#define PULL_ACKWAIT_MS 5000

static void
test_eos_is_acked_on_the_work_queue (void)
{
  printf ("\n-- end of stream is acked on the work queue --\n");
  const char *ep = dp_nats_endpoint ("eosack");

  dp_pub_t *push = dp_push_create (ep, DP_CF32);
  DP_CHECK (push != NULL);
  dp_sub_t *pull = dp_pull_create (ep);
  DP_CHECK (pull != NULL);
  dp_nats_settle ();

  /* Data first, so the marker is proven to arrive after a real frame. */
  float _Complex tx[4] = { 1 + 1 * I, 2 + 2 * I, 3 + 3 * I, 4 + 4 * I };
  DP_CHECK (dp_pub_send_cf32 (push, tx, 4, 48000.0, 915e6) == DP_OK);
  DP_CHECK (dp_pub_send_eos (push) == DP_OK);

  dp_sub_set_timeout (pull, 3000);

  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  DP_CHECK (dp_sub_recv (pull, &msg, &hdr) == DP_OK);
  DP_CHECK (msg != NULL);
  if (msg)
    {
      DP_CHECK (dp_msg_ack (msg) == DP_OK);
      dp_msg_free (msg);
    }

  msg = NULL;
  DP_CHECK_MSG (dp_sub_recv (pull, &msg, &hdr) == DP_ERR_EOF,
                "the work-queue tier must report the ending too");
  DP_CHECK (msg == NULL);

  /* The pin: it must not come back. */
  msg = NULL;
  dp_sub_set_timeout (pull, PULL_ACKWAIT_MS + 1500);
  int rc = dp_sub_recv (pull, &msg, &hdr);
  DP_CHECK_MSG (rc != DP_ERR_EOF,
                "the end-of-stream frame was redelivered: nothing acked it, "
                "so it stays in the work queue forever and the next run "
                "against this subject reads a previous run's ending");
  DP_CHECK_MSG (rc == DP_ERR_TIMEOUT,
                "with the ending consumed and nothing further sent, the "
                "next receive means 'nothing yet'");
  if (msg)
    dp_msg_free (msg);

  /* The subject was made up here, so ending its work queue is ours: a
     work queue outlives its producer by design, and every run left this
     one on the broker (#3908). */
  if (push)
    DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
  dp_pub_destroy (push);
  dp_sub_destroy (pull);
}

/* ------------------------------------------------------------------
 * A receive of a request waits for a Replier (doppler#4320).
 * ------------------------------------------------------------------ */
typedef struct
{
  dp_req_t  *req;
  int        frame; /* as a signal frame, and not as raw bytes */
  int        rc;
  atomic_int over;
} asking_t;

static int
ask (dp_req_t *req, int frame, const char *text)
{
  float _Complex x = (float)text[0];
  return frame ? dp_req_send_cf32 (req, &x, 1, 1.0, 0.0)
               : dp_req_send (req, text, strlen (text) + 1);
}

/* What arrived, or "" when nothing did within `ms`. */
static const char *
asked_for (dp_rep_t *rep, int frame, int ms)
{
  static char got[8];
  dp_msg_t   *msg  = NULL;
  size_t      size = 0;
  dp_header_t hdr;
  got[0] = '\0';
  dp_rep_set_timeout (rep, ms);
  const int rc = frame ? dp_rep_recv_signal (rep, &msg, &hdr)
                       : dp_rep_recv (rep, &msg, &size);
  if (rc != DP_OK)
    return got;
  if (frame)
    (void)snprintf (got, sizeof got, "%c",
                    (int)crealf (*(float _Complex *)dp_msg_data (msg)));
  else
    (void)snprintf (got, sizeof got, "%s", (const char *)dp_msg_data (msg));
  dp_msg_free (msg);
  return got;
}

static int
answer (dp_rep_t *rep, int frame)
{
  float _Complex x = 'y';
  return frame ? dp_rep_send_cf32 (rep, &x, 1, 1.0, 0.0)
               : dp_rep_send (rep, "yes", 4);
}

static int
hear (dp_req_t *req, int frame)
{
  dp_msg_t   *msg  = NULL;
  size_t      size = 0;
  dp_header_t hdr;
  const int   rc = frame ? dp_req_recv_signal (req, &msg, &hdr)
                         : dp_req_recv (req, &msg, &size);
  if (rc == DP_OK)
    dp_msg_free (msg);
  return rc;
}

/* What the answer says, its first letter; the negative error if none came. */
static int
told (dp_req_t *req, int frame, int ms)
{
  dp_msg_t   *msg  = NULL;
  size_t      size = 0;
  dp_header_t hdr;
  dp_req_set_timeout (req, ms);
  const int rc = frame ? dp_req_recv_signal (req, &msg, &hdr)
                       : dp_req_recv (req, &msg, &size);
  if (rc != DP_OK)
    return rc;
  const int letter = frame ? (int)crealf (*(float _Complex *)dp_msg_data (msg))
                           : *(const char *)dp_msg_data (msg);
  dp_msg_free (msg);
  return letter;
}

/* Take a request, and answer it with its own letter after `ms`. */
static int
echo (dp_rep_t *rep, int frame, int ms)
{
  const char letter = asked_for (rep, frame, 5000)[0];
  float _Complex x  = (float)letter;
  dp_thread_sleep_us ((unsigned)ms * 1000u);
  return frame ? dp_rep_send_cf32 (rep, &x, 1, 1.0, 0.0)
               : dp_rep_send (rep, &letter, 1);
}

typedef struct
{
  dp_rep_t *rep;
  int       frame, n, ms; /* so many answers, each after so long */
  int       rc; /* the last error, to be checked once it is joined: the count
                   of checks is the main thread's alone */
} echoing_t;

DP_THREAD_FN (echoing, arg)
{
  echoing_t *e = (echoing_t *)arg;
  for (int k = 0; k < e->n; k++)
    {
      const int rc = echo (e->rep, e->frame, e->ms);
      if (rc != DP_OK)
        e->rc = rc;
    }
  DP_THREAD_RETURN;
}

DP_THREAD_FN (hearing, arg)
{
  asking_t *a = (asking_t *)arg;
  a->rc       = hear (a->req, a->frame);
  atomic_store (&a->over, 1);
  DP_THREAD_RETURN;
}

/* Play `steps` on a Requester and a Replier of its own. A letter is asked; `*`
   answers the oldest request that has none; `<A` receives the answer to A,
   with no limit; `!` receives for 50 ms and gets none, `0` polls and gets
   none, `^` receives with no limit until an interrupt. `r` is a request
   that is not sent. The Replier runs from the start, or from `+` on, and then
   it answers one while the next receive waits. */
static void
play (int frame, const char *steps)
{
  printf ("   %s\n", steps);
  char ep[160];
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("late"));
  char says[192];
  (void)snprintf (says, sizeof says, "nobody replies on %s", ep);
  dp_rep_t *rep = strchr (steps, '+') ? NULL : dp_rep_create (ep);
  dp_req_t *req = dp_req_create (ep);
  DP_CHECK (req != NULL);
  echoing_t   one_answer = { NULL, frame, 1, 0, DP_OK };
  dp_thread_t aside;
  int         begun = 0;
  for (const char *s = steps; req && *s; s++)
    if (*s == '+')
      {
        DP_CHECK ((rep = dp_rep_create (ep)) != NULL);
        one_answer.rep = rep;
        DP_CHECK (dp_thread_create (&aside, echoing, &one_answer) == 0);
        begun = 1;
      }
    else if (*s == 'r')
      {
        DP_CHECK_MSG (ask (req, frame, "r") == DP_ERR_NO_REPLIER, steps);
        DP_CHECK (strcmp (dp_ctx_last_error (req), says) == 0);
      }
    else if (*s == '*')
      DP_CHECK (echo (rep, frame, 0) == DP_OK);
    else if (*s == '<')
      {
        s++;
        DP_CHECK_MSG (told (req, frame, -1) == *s, steps);
        if (begun)
          {
            dp_thread_join (aside);
            DP_CHECK_MSG (one_answer.rc == DP_OK, steps);
          }
        begun = 0;
      }
    else if (*s == '!' || *s == '0')
      DP_CHECK_MSG (told (req, frame, *s == '0' ? 0 : 50) == DP_ERR_TIMEOUT,
                    steps);
    else if (*s == '^')
      {
        asking_t    a = { .req = req, .frame = frame, .rc = 1 };
        dp_thread_t th;
        dp_req_set_timeout (req, -1);
        DP_CHECK (dp_thread_create (&th, hearing, &a) == 0);
        dp_thread_sleep_us (150000);
        DP_CHECK_MSG (!atomic_load (&a.over), steps);
        dp_stream_interrupt ();
        dp_thread_join (th);
        DP_CHECK_MSG (a.rc == DP_ERR_INTERRUPTED, steps);
        dp_stream_resume ();
      }
    else
      {
        const char one[2] = { *s, '\0' };
        DP_CHECK (ask (req, frame, one) == DP_OK);
      }
  dp_req_destroy (req);
  dp_rep_destroy (rep);
}

/* An answer later than its receive waited is not taken for the next request's
   (#4342), and what is sent ahead is answered in order. Each script hangs or
   is red where a wrong answer counts. Sabotage: every answer handed out; only
   the last request's counted; a request let out behind a refused one; the
   giving up not ended by an answer; a poll that gives up; an interrupt that
   does not; the wait begun anew behind a late answer. */
static void
test_a_late_answer_is_no_later_requests (int frame)
{
  enum
  {
    LATE   = 40,
    ROUNDS = 12,
    BEHIND = 3
  };
  printf ("\n-- a late answer is no later request's, %s --\n",
          frame ? "signal frames" : "raw bytes");
  static const char *const scripts[] = {
    "AB**<A<B",                         /* sent ahead               */
    "ABCDEFGH********<A<B<C<D<E<F<G<H", /* the same                 */
    "A!*B*<BC*<CD*<D",                  /* one late answer          */
    "A!B!*C**<CD*<D",                   /* two in a row             */
    "AB!C***<C!",                       /* only the third's answer  */
    "A!*<AB*<B",                        /* late, and nothing sent   */
    "AB!*<AC**<B<C",                    /* the first after all      */
    "A!0B**<B",                         /* a poll undoes nothing    */
    "A0B**<A<B",                        /* and gives nothing up     */
    "A^B**<BC*<C",                      /* an interrupt gives up    */
    "A^*<A",                            /* and the request is kept  */
    "Arr+<AB*<BCD**<C<D",               /* nobody there: one waits  */
    "A0r0r+<AB*<B",                     /* the same, with polls     */
    "Ar^B+<BC*<C",                      /* and given up             */
    "A!Br+<BC*<C",
  };
  for (size_t k = 0; k < sizeof scripts / sizeof *scripts; k++)
    play (frame, scripts[k]);

  char ep[160];
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("late"));
  dp_rep_t *rep = dp_rep_create (ep);
  dp_req_t *req = dp_req_create (ep);
  DP_CHECK (rep && req);
  if (!rep || !req)
    return;

  /* A steady pace with polls, and answers some rounds late: all are there. */
  int heard = 0;
  for (int k = 0; k < ROUNDS + BEHIND; k++)
    {
      const char one[2] = { (char)('A' + k), '\0' };
      if (k < ROUNDS)
        DP_CHECK (ask (req, frame, one) == DP_OK);
      if (k >= BEHIND)
        DP_CHECK (echo (rep, frame, 0) == DP_OK);
      const int got = told (req, frame, 0);
      DP_CHECK (got == DP_ERR_TIMEOUT || got == 'A' + heard);
      heard += got > 0;
    }
  while (heard < ROUNDS && told (req, frame, 1000) == 'A' + heard)
    heard++;
  DP_CHECK (heard == ROUNDS);

  /* Late ones while the receive waits: with no limit it waits on. */
  DP_CHECK (ask (req, frame, "H") == DP_OK);
  DP_CHECK (told (req, frame, 50) == DP_ERR_TIMEOUT);
  DP_CHECK (ask (req, frame, "I") == DP_OK);
  echoing_t   e = { rep, frame, 2, 200, DP_OK };
  dp_thread_t th;
  DP_CHECK (dp_thread_create (&th, echoing, &e) == 0);
  DP_CHECK (told (req, frame, -1) == 'I');
  dp_thread_join (th);
  DP_CHECK (e.rc == DP_OK);

  /* Late ones keep coming, one each 50 ms until long after the limit, and
     each ends a wait. The limit stays. */
  for (int k = 0; k < LATE; k++)
    DP_CHECK (ask (req, frame, "J") == DP_OK);
  DP_CHECK (told (req, frame, 1) == DP_ERR_TIMEOUT);
  DP_CHECK (ask (req, frame, "K") == DP_OK);
  e = (echoing_t){ rep, frame, LATE + 1, 50, DP_OK };
  DP_CHECK (dp_thread_create (&th, echoing, &e) == 0);
  const uint64_t t0 = dp_mono_ns ();
  DP_CHECK (told (req, frame, 500) == DP_ERR_TIMEOUT);
  const double ms = (double)(dp_mono_ns () - t0) / 1e6;
  printf ("   a limit of 500 ms, late answers for %d: %.0f ms\n", 50 * LATE,
          ms);
  DP_CHECK (ms > 490.0 && ms < 1500.0);
  DP_CHECK (told (req, frame, 10000) == 'K'); /* and the receive goes on */
  dp_thread_join (th);
  DP_CHECK (e.rc == DP_OK);

  dp_req_destroy (req);
  dp_rep_destroy (rep);
}

/* Sabotage: a refusal returned as an error -> every wait red; the answer to
   the older request taken for the newer one's -> "B" arrives twice; asking
   again after a silence -> the request a Replier took arrives twice. */
static void
test_a_request_waits_for_a_replier (int frame)
{
  printf ("\n-- a request waits for a Replier, %s --\n",
          frame ? "signal frames" : "raw bytes");
  char ep[160], says[192];
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("waits"));
  (void)snprintf (says, sizeof says, "nobody replies on %s", ep);
  dp_req_t *req = dp_req_create (ep);
  DP_CHECK (req != NULL);
  if (!req)
    return;

  /* Nothing asked: silence, and no word of a Replier. */
  dp_req_set_timeout (req, 50);
  DP_CHECK (hear (req, frame) == DP_ERR_TIMEOUT);
  DP_CHECK (strcmp (dp_ctx_last_error (req), "") == 0);

  /* A limit is waited out, a poll is short, and both say why. */
  DP_CHECK (ask (req, frame, "A") == DP_OK);
  dp_req_set_timeout (req, 350);
  uint64_t t0 = dp_mono_ns ();
  DP_CHECK (hear (req, frame) == DP_ERR_TIMEOUT);
  const double ms = (double)(dp_mono_ns () - t0) / 1e6;
  printf ("   gave up after %.0f ms\n", ms);
  DP_CHECK (ms > 340.0 && ms < 3000.0);
  DP_CHECK (strcmp (dp_ctx_last_error (req), says) == 0);
  dp_req_set_timeout (req, 0);
  DP_CHECK (hear (req, frame) == DP_ERR_TIMEOUT);
  DP_CHECK (strcmp (dp_ctx_last_error (req), says) == 0);

  /* That gave it up, and only the next one is asked for. Then the Replier
     starts while the receive waits. */
  dp_req_set_timeout (req, 50);
  DP_CHECK (hear (req, frame) == DP_ERR_TIMEOUT);
  DP_CHECK (ask (req, frame, "B") == DP_OK);
  dp_rep_t *rep = NULL;
  for (int round = 0; round < 2; round++)
    {
      dp_req_set_timeout (req, -1);
      asking_t    a = { .req = req, .frame = frame, .rc = 1 };
      dp_thread_t th;
      DP_CHECK (dp_thread_create (&th, hearing, &a) == 0);
      dp_thread_sleep_us (350000);
      DP_CHECK_MSG (!atomic_load (&a.over), "it waits");
      rep = dp_rep_create (ep);
      DP_CHECK (rep != NULL);
      t0 = dp_mono_ns ();
      DP_CHECK (strcmp (asked_for (rep, frame, 5000), round ? "C" : "B") == 0);
      printf ("   a Replier that started had it after %.0f ms\n",
              (double)(dp_mono_ns () - t0) / 1e6);
      DP_CHECK_MSG (strcmp (asked_for (rep, frame, 400), "") == 0,
                    "the request arrives once");
      DP_CHECK_MSG (!atomic_load (&a.over), "and a silence is waited out");
      DP_CHECK (answer (rep, frame) == DP_OK);
      dp_thread_join (th);
      DP_CHECK (a.rc == DP_OK);
      dp_rep_destroy (rep);
      /* It has ended, and comes back in the second round. */
      if (!round)
        DP_CHECK (ask (req, frame, "C") == DP_OK);
    }

  /* "A" was refused and given up, and a Replier took "B". The refusal is still
     unread, and it is no reason to ask for "B" again. */
  DP_CHECK (ask (req, frame, "A") == DP_OK);
  dp_req_set_timeout (req, 50);
  dp_stream_interrupt ();
  DP_CHECK (hear (req, frame) == DP_ERR_INTERRUPTED);
  dp_stream_resume ();
  rep = dp_rep_create (ep);
  DP_CHECK (ask (req, frame, "B") == DP_OK);
  dp_req_set_timeout (req, 300);
  DP_CHECK (hear (req, frame) == DP_ERR_TIMEOUT);
  DP_CHECK (strcmp (dp_ctx_last_error (req), "") == 0);
  DP_CHECK (strcmp (asked_for (rep, frame, 5000), "B") == 0);
  DP_CHECK_MSG (strcmp (asked_for (rep, frame, 300), "") == 0,
                "an older refusal does not send the newer request twice");

  /* A Replier that took the request and is silent: a plain timeout. */
  DP_CHECK (ask (req, frame, "D") == DP_OK);
  DP_CHECK (strcmp (asked_for (rep, frame, 5000), "D") == 0);
  dp_req_set_timeout (req, 300);
  DP_CHECK (hear (req, frame) == DP_ERR_TIMEOUT);
  DP_CHECK (strcmp (dp_ctx_last_error (req), "") == 0);
  /* It ends. Whether it did what was asked, nobody knows: not asked again. */
  dp_rep_destroy (rep);
  rep = dp_rep_create (ep);
  DP_CHECK (hear (req, frame) == DP_ERR_TIMEOUT);
  DP_CHECK (strcmp (asked_for (rep, frame, 300), "") == 0);
  dp_rep_destroy (rep);

  /* An interrupt ends the wait, and the request is still there after it. */
  dp_req_set_timeout (req, -1);
  DP_CHECK (ask (req, frame, "E") == DP_OK);
  asking_t    a = { .req = req, .frame = frame, .rc = 1 };
  dp_thread_t th;
  DP_CHECK (dp_thread_create (&th, hearing, &a) == 0);
  dp_thread_sleep_us (350000);
  DP_CHECK (!atomic_load (&a.over));
  dp_stream_interrupt ();
  dp_thread_join (th);
  DP_CHECK (a.rc == DP_ERR_INTERRUPTED);
  dp_stream_resume ();
  rep = dp_rep_create (ep);
  DP_CHECK (dp_thread_create (&th, hearing, &a) == 0);
  DP_CHECK (strcmp (asked_for (rep, frame, 5000), "E") == 0);
  DP_CHECK (answer (rep, frame) == DP_OK);
  dp_thread_join (th);
  DP_CHECK (a.rc == DP_OK);
  dp_rep_destroy (rep);

  /* So does a close on another thread. */
  DP_CHECK (ask (req, frame, "F") == DP_OK);
  atomic_store (&a.over, 0);
  DP_CHECK (dp_thread_create (&th, hearing, &a) == 0);
  dp_thread_sleep_us (350000);
  DP_CHECK (!atomic_load (&a.over));
  dp_req_destroy (req);
  dp_thread_join (th);
  DP_CHECK (a.rc == DP_ERR_CLOSED);
}

/* ------------------------------------------------------------------
 * test_req_rep_roundtrip
 * ------------------------------------------------------------------ */
static void
test_req_rep_roundtrip (void)
{
  printf ("\n-- REQ/REP round-trip --\n");
  const char *ep = dp_nats_endpoint ("ctrl");

  dp_rep_t *rep = dp_rep_create (ep);
  DP_CHECK (rep != NULL);
  dp_nats_settle ();

  dp_req_t *req = dp_req_create (ep);
  DP_CHECK (req != NULL);

  const char *ping = "ping";
  DP_CHECK (dp_req_send (req, ping, strlen (ping) + 1) == DP_OK);

  dp_msg_t *rq_msg  = NULL;
  size_t    rq_size = 0;
  dp_rep_set_timeout (rep, 3000);
  DP_CHECK (dp_rep_recv (rep, &rq_msg, &rq_size) == DP_OK);
  if (rq_msg)
    {
      DP_CHECK (rq_size == strlen (ping) + 1);
      DP_CHECK (strcmp ((const char *)dp_msg_data (rq_msg), ping) == 0);
      dp_msg_free (rq_msg);
    }

  const char *pong = "pong";
  DP_CHECK (dp_rep_send (rep, pong, strlen (pong) + 1) == DP_OK);

  dp_msg_t *rp_msg  = NULL;
  size_t    rp_size = 0;
  dp_req_set_timeout (req, 3000);
  DP_CHECK (dp_req_recv (req, &rp_msg, &rp_size) == DP_OK);
  if (rp_msg)
    {
      DP_CHECK (rp_size == strlen (pong) + 1);
      DP_CHECK (strcmp ((const char *)dp_msg_data (rp_msg), pong) == 0);
      dp_msg_free (rp_msg);
    }

  dp_req_destroy (req);
  dp_rep_destroy (rep);
}

/* ------------------------------------------------------------------
 * test_a_receiver_is_ready_when_create_returns (doppler#4273): the sender is
 * there first and sends at once, with no pause, so a subscription the server
 * does not know yet misses it. Sabotage: drop nats_subscribe_known()'s flush.
 * ------------------------------------------------------------------ */
static void
test_a_receiver_is_ready_when_create_returns (void)
{
  printf ("\n-- a receiver is ready when create returns --\n");
  enum
  {
    ROUNDS = 100
  };
  int answered = 0, heard = 0;
  for (int i = 0; i < ROUNDS; i++)
    {
      const char *ep         = dp_nats_endpoint ("ready");
      const float _Complex x = 1.0f;
      dp_req_t   *req        = dp_req_create (ep);
      dp_pub_t   *pub        = dp_pub_create (ep, DP_CF32);
      dp_rep_t   *rep        = dp_rep_create (ep);
      dp_msg_t   *m          = NULL;
      size_t      n          = 0;
      dp_header_t hdr;
      if (req && rep && dp_req_send (req, "ping", 5) == DP_OK)
        {
          dp_rep_set_timeout (rep, 1000);
          answered += dp_rep_recv (rep, &m, &n) == DP_OK;
          dp_msg_free (m);
        }
      dp_sub_t *sub = dp_sub_create (ep);
      if (pub && sub && dp_pub_send_cf32 (pub, &x, 1, 1.0, 0.0) == DP_OK)
        {
          m = NULL;
          dp_sub_set_timeout (sub, 1000);
          heard += dp_sub_recv (sub, &m, &hdr) == DP_OK;
          dp_msg_free (m);
        }
      dp_req_destroy (req);
      dp_pub_destroy (pub);
      dp_rep_destroy (rep);
      dp_sub_destroy (sub);
    }
  DP_CHECK_MSG (answered == ROUNDS, "every first request arrived");
  DP_CHECK_MSG (heard == ROUNDS, "every first frame arrived");
  printf ("   %d and %d of %d\n", answered, heard, ROUNDS);
}

/* ------------------------------------------------------------------
 * test_reply_addresses_are_a_connections_own (doppler#4277): what comes
 * before nats.c's counter in the addresses replies are sent to. Two
 * connections of one process share nats.c's generator, as two processes with
 * the same seed do. Sabotage: drop the prefix in nats_connect(), or make
 * either address with natsInbox_Create().
 * ------------------------------------------------------------------ */
enum
{
  BY_REQ,  /* a request's */
  BY_PUSH, /* a work-queue message's acknowledgement */
  BY_API,  /* a request to the server's JetStream */
  BY_ALL,
  OWN = 12 /* characters: what one generator gives all its addresses */
};

static int
reply_address (natsSubscription *sub, char *own)
{
  natsMsg *m = NULL;
  if (natsSubscription_NextMsg (&m, sub, 2000) != NATS_OK)
    return -1;
  const char *r  = natsMsg_GetReply (m);
  const int   ok = r && strncmp (r, "_INBOX.", 7) == 0 && strlen (r) > 7 + OWN;
  if (ok)
    memcpy (own, r + 7, OWN);
  natsMsg_Destroy (m);
  return ok ? 0 : -1;
}

/* The addresses of one new connection of each kind. */
static int
reply_addresses (natsConnection *nc, char own[BY_ALL][OWN])
{
  const float _Complex x = 1.0f;
  char              ep[160], subj[200];
  natsSubscription *s[BY_ALL] = { 0 };
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("own"));
  const char *base = strrchr (ep, '/') + 1;
  DP_REQUIRE (natsConnection_SubscribeSync (&s[BY_REQ], nc, base) == NATS_OK);
  (void)snprintf (subj, sizeof subj, "work.%s.>", base);
  DP_REQUIRE (natsConnection_SubscribeSync (&s[BY_PUSH], nc, subj) == NATS_OK);
  (void)snprintf (subj, sizeof subj, "$JS.API.STREAM.*.DP_WORK_%s", base);
  DP_REQUIRE (natsConnection_SubscribeSync (&s[BY_API], nc, subj) == NATS_OK);
  DP_REQUIRE (natsConnection_Flush (nc) == NATS_OK);

  dp_req_t  *req  = dp_req_create (ep);
  dp_push_t *push = dp_push_create (ep, DP_CF32);
  DP_REQUIRE (req && push);
  DP_CHECK (dp_req_send (req, "ping", 5) == DP_OK);
  DP_CHECK (dp_push_send_cf32 (push, &x, 1, 1.0, 0.0) == DP_OK);
  for (int k = 0; k < BY_ALL; k++)
    {
      DP_CHECK (reply_address (s[k], own[k]) == 0);
      natsSubscription_Destroy (s[k]);
    }
  DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
  dp_push_destroy (push);
  dp_req_destroy (req);
  return 0;
}

static int
test_reply_addresses_are_a_connections_own (void)
{
  printf ("\n-- reply addresses are a connection's own --\n");
  natsConnection *nc             = NULL;
  char            a[BY_ALL][OWN] = { { 0 } }, b[BY_ALL][OWN] = { { 0 } };
  DP_REQUIRE (natsConnection_ConnectTo (&nc, DP_NATS_URL) == NATS_OK);
  DP_REQUIRE (reply_addresses (nc, a) == 0 && reply_addresses (nc, b) == 0);
  DP_CHECK_MSG (memcmp (a[BY_REQ], b[BY_REQ], OWN) != 0, "a requester's");
  DP_CHECK_MSG (memcmp (a[BY_PUSH], b[BY_PUSH], OWN) != 0, "a push's");
  DP_CHECK_MSG (memcmp (a[BY_API], b[BY_API], OWN) != 0, "JetStream's");
  natsConnection_Destroy (nc);
  return 0;
}

/* ------------------------------------------------------------------
 * test_chunked_pub_sub: a >1 MiB frame is split and reassembled
 * byte-identical (PUB/SUB chunking; matches
 * test_stream.py::test_nats_chunked_pub_sub at the C-API level).
 * ------------------------------------------------------------------ */
static void
test_chunked_pub_sub (void)
{
  printf ("\n-- Chunked PUB/SUB (>1 MiB) --\n");
  const char  *ep = dp_nats_endpoint ("chunk");
  const size_t n  = 100000; /* 1.6 MB of CF64 > 1 MiB max_payload */

  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  dp_nats_settle ();

  dp_pub_t *pub = dp_pub_create (ep, DP_CF64);
  DP_CHECK (pub != NULL);
  dp_nats_settle ();

  double _Complex *tx = malloc (n * sizeof *tx);
  DP_CHECK (tx != NULL);
  if (tx)
    {
      for (size_t i = 0; i < n; i++)
        tx[i] = (double)i + (double)(i + 1) * I;

      DP_CHECK (dp_pub_send_cf64 (pub, tx, n, 1e6, 2.4e9) == DP_OK);

      dp_msg_t   *msg = NULL;
      dp_header_t hdr;
      dp_sub_set_timeout (sub, 5000);
      DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
      if (msg)
        {
          DP_CHECK (dp_msg_num_samples (msg) == n);
          DP_CHECK (memcmp (dp_msg_data (msg), tx, n * sizeof *tx) == 0);
          dp_msg_free (msg);
        }
      free (tx);
    }

  dp_pub_destroy (pub);
  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_interrupt_unblocks_recv: the whole point of the API.
 *
 * A subscriber with NO timeout waits inside the NATS client. A second
 * thread calls dp_stream_interrupt(), exactly as a signal handler would,
 * and the receive must come back promptly with DP_ERR_INTERRUPTED rather
 * than sitting there until a frame arrives -- which, with no sender, is
 * never.
 * ------------------------------------------------------------------ */
DP_THREAD_FN (interrupt_after_delay, arg)
{
  (void)arg;
  dp_thread_sleep_us (400000); /* let the receive get properly blocked first */
  dp_stream_interrupt ();
  DP_THREAD_RETURN;
}

static void
test_interrupt_unblocks_recv (void)
{
  printf ("\n-- interrupt unblocks a blocking recv --\n");
  const char *ep = dp_nats_endpoint ("interrupt");

  dp_stream_resume ();
  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  if (!sub)
    return;
  dp_nats_settle ();

  /* No dp_sub_set_timeout: this blocks, and nothing will ever publish. */
  dp_thread_t th;
  DP_CHECK (dp_thread_create (&th, interrupt_after_delay, NULL) == 0);

  uint64_t t0 = dp_mono_ns ();

  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  int         rc = dp_sub_recv (sub, &msg, &hdr);

  uint64_t t1 = dp_mono_ns ();
  dp_thread_join (th);

  double elapsed = (double)(t1 - t0) / 1e9;

  DP_CHECK (rc == DP_ERR_INTERRUPTED);
  DP_CHECK (msg == NULL);
  /* Generous against the 100 ms slice, and tiny against the hour a
     blocking NextMsg would otherwise wait. */
  DP_CHECK (elapsed < 3.0);
  printf ("  returned in %.3f s\n", elapsed);

  /* Sticky: a receive STARTED while the flag is set refuses at once, so a
     signal cannot be missed by racing it. */
  t0 = dp_mono_ns ();
  rc = dp_sub_recv (sub, &msg, &hdr);
  t1 = dp_mono_ns ();
  DP_CHECK (rc == DP_ERR_INTERRUPTED);
  DP_CHECK ((double)(t1 - t0) / 1e9 < 0.5);

  /* And receiving works again once it is cleared. */
  dp_stream_resume ();
  dp_sub_set_timeout (sub, 200);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_ERR_TIMEOUT);

  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_flush_after_send: "the send returned" is not "the server has it".
 * The publish is buffered and written in the background; this is the
 * round trip that makes the difference observable.
 * ------------------------------------------------------------------ */
static void
test_flush_after_send (void)
{
  printf ("\n-- flush waits for the server --\n");
  const char *ep = dp_nats_endpoint ("flush");

  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  dp_nats_settle ();
  dp_pub_t *pub = dp_pub_create (ep, DP_CF64);
  DP_CHECK (pub != NULL);
  dp_nats_settle ();
  if (!sub || !pub)
    return;

  double _Complex tx[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  DP_CHECK (dp_pub_send_cf64 (pub, tx, 8, 48000.0, 0.0) == DP_OK);
  DP_CHECK (dp_pub_flush (pub, 2000) == DP_OK);

  /* After a successful flush the frame is the server's problem, not the
     client's buffer, so a receive with a short timeout must find it. */
  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  dp_sub_set_timeout (sub, 1000);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
  DP_CHECK (msg != NULL);
  if (msg)
    dp_msg_free (msg);

  /* Flushing with nothing pending is a no-op that still round-trips. */
  DP_CHECK (dp_pub_flush (pub, 2000) == DP_OK);

  dp_pub_destroy (pub);
  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_send_refuses_a_count_that_wraps (doppler#2016)
 *
 * The send path sized the payload as num_samples * elem and only THEN
 * compared it with the 32-bit wire limit, so a count near SIZE_MAX
 * wrapped under the limit: the call returned DP_OK and put a header on
 * the wire claiming 2^60 + 2 samples over a 32-byte payload.
 * ------------------------------------------------------------------ */
static void
test_send_refuses_a_count_that_wraps (void)
{
  printf ("\n-- a count whose byte size wraps is refused, not sent --\n");
  const char *ep = dp_nats_endpoint ("wrap");

  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  dp_nats_settle ();
  dp_pub_t *pub = dp_pub_create (ep, DP_CF64);
  DP_CHECK (pub != NULL);
  dp_nats_settle ();
  if (!sub || !pub)
    {
      dp_pub_destroy (pub);
      dp_sub_destroy (sub);
      return;
    }

  double _Complex tx[2] = { 1, 2 };

  /* 16 * (SIZE_MAX / 16 + 3) = 2^64 + 32, which wraps to exactly the
     32 bytes tx holds. */
  size_t forged = SIZE_MAX / 16 + 3;
  DP_CHECK ((size_t)(forged * 16) == sizeof tx);
  DP_CHECK (dp_pub_send_cf64 (pub, tx, forged, 1.0, 0.0) == DP_ERR_TOO_LARGE);

  /* The plain over-limit count, which never wrapped, is refused too. */
  DP_CHECK (dp_pub_send_cf64 (pub, tx, (size_t)UINT32_MAX / 16 + 1, 1.0, 0.0)
            == DP_ERR_TOO_LARGE);

  /* And the honest count still goes: the refusals are the counts'. */
  DP_CHECK (dp_pub_send_cf64 (pub, tx, 2, 1.0, 0.0) == DP_OK);
  DP_CHECK (dp_pub_flush (pub, 2000) == DP_OK);

  /* The honest frame is the first thing on the wire, not a forged one. */
  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  dp_sub_set_timeout (sub, 1000);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
  DP_CHECK (msg != NULL && dp_msg_num_samples (msg) == 2);
  if (msg)
    dp_msg_free (msg);

  dp_pub_destroy (pub);
  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_refused_send_leaves_no_timestamp
 *
 * dp_ctx_set_timestamp_ns() is for the next send, sent or refused. A frame
 * refused as empty or too large used to return with the timestamp still
 * set, and the next send went out with it.
 * ------------------------------------------------------------------ */
static void
test_refused_send_leaves_no_timestamp (void)
{
  printf ("\n-- a refused send leaves no timestamp for the next --\n");
  const char *ep = dp_nats_endpoint ("stale_stamp");

  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  dp_nats_settle ();
  dp_pub_t *pub = dp_pub_create (ep, DP_CF64);
  DP_CHECK (pub != NULL);
  dp_nats_settle ();
  if (!sub || !pub)
    {
      dp_pub_destroy (pub);
      dp_sub_destroy (sub);
      return;
    }
  dp_sub_set_timeout (sub, 1000);

  double _Complex tx[2] = { 1, 2 };
  const struct
  {
    const char *what;
    size_t      count;
    int         rc;
  } refused[] = {
    { "an empty frame", 0, DP_ERR_INVALID },
    { "a frame too large", (size_t)UINT32_MAX / 16 + 1, DP_ERR_TOO_LARGE },
  };
  for (size_t i = 0; i < sizeof refused / sizeof *refused; i++)
    {
      dp_ctx_set_timestamp_ns (pub, 5);
      DP_CHECK_MSG (dp_pub_send_cf64 (pub, tx, refused[i].count, 1.0, 0.0)
                        == refused[i].rc,
                    refused[i].what);

      const uint64_t before = dp_get_timestamp_ns ();
      DP_CHECK (dp_pub_send_cf64 (pub, tx, 2, 1.0, 0.0) == DP_OK);
      DP_CHECK (dp_pub_flush (pub, 2000) == DP_OK);

      dp_msg_t   *msg = NULL;
      dp_header_t hdr = { 0 };
      DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
      DP_CHECK_MSG (hdr.timestamp_ns >= before, refused[i].what);
      if (msg)
        dp_msg_free (msg);
    }

  dp_pub_destroy (pub);
  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_raw_send_refuses_a_size_past_int_max (doppler#2069)
 *
 * dp_req_send and dp_rep_send handed their size_t to nats.c as an int,
 * and every probe below returned DP_OK: a claimed 2^32 + 5 bytes sent
 * the first 5, and a size that narrowed negative sent an empty message.
 * Each probe gives an 8-byte buffer a size past INT_MAX: refused before
 * a byte is read, so the first message either side receives is the
 * honest one.
 * ------------------------------------------------------------------ */
static void
test_raw_send_refuses_a_size_past_int_max (void)
{
  printf ("\n-- a raw size past INT_MAX is refused, not truncated --\n");
  const char *ep = dp_nats_endpoint ("rawsize");

  dp_rep_t *rep = dp_rep_create (ep);
  DP_CHECK (rep != NULL);
  dp_nats_settle ();
  dp_req_t *req = dp_req_create (ep);
  DP_CHECK (req != NULL);
  if (!req || !rep)
    {
      dp_req_destroy (req);
      dp_rep_destroy (rep);
      return;
    }

  const char   tx[8]    = "abcdefg";
  const size_t forged[] = {
    ((size_t)1 << 32) + 5, /* narrowed to 5: 5 bytes sent */
    (size_t)UINT32_MAX,    /* narrowed to -1: sent empty */
    (size_t)INT_MAX + 1,   /* narrowed to INT_MIN: sent empty */
  };
  const size_t n_forged = sizeof forged / sizeof *forged;

  for (size_t i = 0; i < n_forged; i++)
    DP_CHECK (dp_req_send (req, tx, forged[i]) == DP_ERR_TOO_LARGE);
  DP_CHECK (dp_req_send (req, tx, sizeof tx) == DP_OK);

  dp_msg_t *msg  = NULL;
  size_t    size = 0;
  dp_rep_set_timeout (rep, 3000);
  DP_CHECK (dp_rep_recv (rep, &msg, &size) == DP_OK);
  DP_CHECK (msg != NULL && size == sizeof tx);
  if (msg)
    dp_msg_free (msg);

  /* The reply side narrows through the same call. */
  for (size_t i = 0; i < n_forged; i++)
    DP_CHECK (dp_rep_send (rep, tx, forged[i]) == DP_ERR_TOO_LARGE);
  DP_CHECK (dp_rep_send (rep, tx, sizeof tx) == DP_OK);

  msg  = NULL;
  size = 0;
  dp_req_set_timeout (req, 3000);
  DP_CHECK (dp_req_recv (req, &msg, &size) == DP_OK);
  DP_CHECK (msg != NULL && size == sizeof tx);
  if (msg)
    dp_msg_free (msg);

  dp_req_destroy (req);
  dp_rep_destroy (rep);
}

/* ------------------------------------------------------------------
 * #2016 item 5: a message's ack after its context is gone.
 *
 * nats.c's ack reads the message's subscription, that subscription's
 * JetStream context and its connection, and a natsMsg keeps none of them
 * alive. dp_msg_ack() after dp_pull_destroy() read freed memory; every
 * message now shares a refcounted link with its context, which the
 * destroy marks closed before tearing anything down.
 * ------------------------------------------------------------------ */
static void
test_ack_after_close_is_refused (void)
{
  printf ("\n-- an ack after its Pull is closed is refused --\n");
  const char *ep = dp_nats_endpoint ("ackclose");

  dp_pub_t *push = dp_push_create (ep, DP_CF32);
  dp_sub_t *pull = dp_pull_create (ep);
  DP_CHECK (push != NULL && pull != NULL);
  dp_nats_settle ();
  if (!push || !pull)
    {
      if (push)
        DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
      dp_pub_destroy (push);
      dp_sub_destroy (pull);
      return;
    }

  float _Complex tx[4] = { 1, 2, 3, 4 };
  DP_CHECK (dp_pub_send_cf32 (push, tx, 4, 48000.0, 0.0) == DP_OK);
  DP_CHECK (dp_pub_send_cf32 (push, tx, 4, 48000.0, 0.0) == DP_OK);

  dp_msg_t   *m1 = NULL, *m2 = NULL;
  dp_header_t hdr;
  dp_sub_set_timeout (pull, 3000);
  DP_CHECK (dp_sub_recv (pull, &m1, &hdr) == DP_OK);
  DP_CHECK (dp_sub_recv (pull, &m2, &hdr) == DP_OK);
  /* The control: while the Pull is open, an ack goes through. */
  DP_CHECK (m1 && dp_msg_ack (m1) == DP_OK);
  dp_msg_free (m1);

  /* m2 outlives its Pull: the ack is refused, and freeing it is fine. */
  dp_sub_destroy (pull);
  DP_CHECK (m2 && dp_msg_ack (m2) == DP_ERR_CLOSED);
  dp_msg_free (m2);

  /* Refused means not acked: the broker hands it to the next consumer. */
  dp_sub_t *next = dp_pull_create (ep);
  DP_CHECK (next != NULL);
  if (next)
    {
      dp_msg_t *again = NULL;
      dp_sub_set_timeout (next, PULL_ACKWAIT_MS + 3000);
      DP_CHECK_MSG (dp_sub_recv (next, &again, &hdr) == DP_OK,
                    "the frame whose ack was refused is redelivered");
      if (again)
        {
          DP_CHECK (dp_msg_ack (again) == DP_OK);
          dp_msg_free (again);
        }
      dp_sub_destroy (next);
    }
  /* The queue was made up here, so ending it is ours (#1136). */
  DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
  dp_pub_destroy (push);
}

/* Only a PULL message is a JetStream message, and the header promises a
   no-op ack for every other. nats.c's own ack is wrong for both: a SUB
   message has no reply subject, so it is refused (NATS_ILLEGAL_STATE); a
   REP request has one, so nats.c reads its subscription's NULL JetStream
   context -- undefined, and in a Release build "+ACK" published to the
   requester's inbox, which the requester then reads as its reply. */
static void
test_ack_on_core_nats_is_a_noop (void)
{
  printf ("\n-- an ack on a SUB or REP message is a no-op, before and after "
          "close --\n");
  const char *ep = dp_nats_endpoint ("acknoop");

  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  dp_nats_settle ();
  dp_pub_t *pub = dp_pub_create (ep, DP_CF64);
  DP_CHECK (pub != NULL);
  dp_nats_settle ();
  dp_msg_t *msg = NULL;
  if (sub && pub)
    {
      double _Complex tx[2] = { 1, 2 };
      DP_CHECK (dp_pub_send_cf64 (pub, tx, 2, 1.0, 0.0) == DP_OK);
      dp_header_t hdr;
      dp_sub_set_timeout (sub, 3000);
      DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
      DP_CHECK (msg && dp_msg_ack (msg) == DP_OK);
    }
  dp_pub_destroy (pub);
  dp_sub_destroy (sub);
  /* Its context gone, a SUB message still has nothing to acknowledge:
     DP_OK, as a reassembled frame from the same context answers, never the
     Pull's DP_ERR_CLOSED. */
  if (msg)
    {
      DP_CHECK_MSG (dp_msg_ack (msg) == DP_OK,
                    "a SUB ack after its context is destroyed is a no-op");
      dp_msg_free (msg);
    }

  const char *rep_ep = dp_nats_endpoint ("acknooprep");
  dp_rep_t   *rep    = dp_rep_create (rep_ep);
  DP_CHECK (rep != NULL);
  dp_nats_settle ();
  dp_req_t *req = dp_req_create (rep_ep);
  DP_CHECK (req != NULL);
  dp_msg_t *rq = NULL;
  if (rep && req)
    {
      DP_CHECK (dp_req_send (req, "ping", 5) == DP_OK);
      size_t rq_size = 0;
      dp_rep_set_timeout (rep, 3000);
      DP_CHECK (dp_rep_recv (rep, &rq, &rq_size) == DP_OK);
      DP_CHECK (rq && dp_msg_ack (rq) == DP_OK);
      /* The no-op is what the requester sees, too. nats.c's JetStream ack
         on a request reads a NULL JetStream context (undefined: a fault,
         or in an optimised build the dead load dropped) and publishes
         "+ACK" to the request's reply subject, the requester's inbox, so
         its first reply was "+ACK", not the replier's. */
      DP_CHECK (dp_rep_send (rep, "pong", 5) == DP_OK);
      dp_msg_t *rp      = NULL;
      size_t    rp_size = 0;
      dp_req_set_timeout (req, 3000);
      DP_CHECK (dp_req_recv (req, &rp, &rp_size) == DP_OK);
      DP_CHECK_MSG (rp && rp_size == 5
                        && memcmp (dp_msg_data (rp), "pong", 5) == 0,
                    "the requester's first reply is the replier's");
      if (rp)
        dp_msg_free (rp);
    }
  dp_req_destroy (req);
  dp_rep_destroy (rep);
  if (rq)
    {
      DP_CHECK_MSG (dp_msg_ack (rq) == DP_OK,
                    "a REP ack after its context is destroyed is a no-op");
      dp_msg_free (rq);
    }
}

/* ------------------------------------------------------------------
 * test_drain_then_send: drain is irreversible, and says so.
 *
 * A send issued WHILE a drain runs races its phases and may go either
 * way -- which is why dp_stream_drain waits for CLOSED. Once it has,
 * the answer is determinate, and it is a state (DP_ERR_CLOSED) rather
 * than a transport failure, so a caller can tell "I shut this down"
 * from "the network broke".
 * ------------------------------------------------------------------ */
static void
test_drain_then_send (void)
{
  printf ("\n-- drain, then a send is refused as CLOSED --\n");
  const char *ep = dp_nats_endpoint ("drain");

  dp_pub_t *pub = dp_pub_create (ep, DP_CF64);
  DP_CHECK (pub != NULL);
  if (!pub)
    return;
  dp_nats_settle ();

  double _Complex tx[4] = { 1, 2, 3, 4 };
  DP_CHECK (dp_pub_send_cf64 (pub, tx, 4, 48000.0, 0.0) == DP_OK);

  /* Everything published before this reaches the server, and the context
     is finished when it returns. */
  DP_CHECK (dp_stream_drain (pub, 5000) == DP_OK);

  /* Determinate now, because the drain has completed rather than merely
     started -- and DP_ERR_CLOSED, not DP_ERR_SEND. */
  int rc = dp_pub_send_cf64 (pub, tx, 4, 48000.0, 0.0);
  DP_CHECK (rc == DP_ERR_CLOSED);
  DP_CHECK (strcmp (dp_strerror (rc), "Context is draining or closed") == 0);

  /* And flushing a closed connection is not a lie either. */
  DP_CHECK (dp_pub_flush (pub, 500) != DP_OK);

  dp_pub_destroy (pub); /* still safe: destroy is just the free now */
}

/* A Push drains as fast as a Pub, whether its consumer reads, pauses with a
   frame in hand, or is not there: the queue is the server's, so the drain
   waits for nobody.

   Sabotage: nats_drain_job() without the unsubscribe. The drain then waits
   for its acknowledgment inbox to be read, and gives up after 5 s. */
static void
test_push_drain (int consumer)
{
  printf ("\n-- push, EOS, drain; the consumer %s --\n",
          consumer ? "pauses" : "is not there yet");
  const char *ep   = dp_nats_endpoint (consumer ? "pdrainc" : "pdrain");
  dp_pub_t   *push = dp_push_create (ep, DP_CF32);
  dp_sub_t   *pull = consumer ? dp_pull_create (ep) : NULL;
  DP_CHECK (push && (pull || !consumer));
  if (!push || (consumer && !pull))
    return;
  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  float _Complex tx[4] = { 1, 2, 3, 4 };
  for (int i = 0; i < 3; i++)
    DP_CHECK (dp_push_send_cf32 (push, tx, 4, 48000.0, 0.0) == DP_OK);
  if (consumer)
    {
      DP_CHECK (dp_sub_recv (pull, &msg, &hdr) == DP_OK);
      dp_msg_free (msg);
    }
  DP_CHECK (dp_pub_send_eos (push) == DP_OK);

  const uint64_t t0 = dp_mono_ns ();
  const int      rc = dp_stream_drain (push, 5000);
  const double   ms = (double)(dp_mono_ns () - t0) / 1e6;
  printf ("   drained in %.0f ms\n", ms);
  DP_CHECK (rc == DP_OK);
  DP_CHECK_MSG (ms < 2000.0, "a drain with nothing to wait for is short");
  DP_CHECK (dp_push_send_cf32 (push, tx, 4, 48000.0, 0.0) == DP_ERR_CLOSED);

  /* And all of it is there, for the consumer that reads on or comes late. */
  if (!pull)
    pull = dp_pull_create (ep);
  DP_CHECK (pull != NULL);
  dp_sub_set_timeout (pull, 3000);
  for (int i = consumer; i < 3; i++)
    {
      DP_CHECK (dp_sub_recv (pull, &msg, &hdr) == DP_OK);
      dp_msg_free (msg);
    }
  DP_CHECK (dp_sub_recv (pull, &msg, &hdr) == DP_ERR_EOF);
  DP_CHECK (dp_ctx_delete_stream (pull) == DP_OK);
  dp_sub_destroy (pull);
  dp_push_destroy (push);
}

/* ------------------------------------------------------------------
 * test_unparseable_frame_does_not_wedge_the_queue
 * ------------------------------------------------------------------ */
#define POISON_N 1200 /* > the consumer's MaxAckPending of 1000 */

/* Publish `n` frames that cannot parse, straight onto the work subject. */
static int
publish_poison (const char *base, int n)
{
  natsConnection *nc = NULL;
  jsCtx          *js = NULL;
  if (natsConnection_ConnectTo (&nc, "nats://127.0.0.1:4222") != NATS_OK)
    return -1;
  if (natsConnection_JetStream (&js, nc, NULL) != NATS_OK)
    {
      natsConnection_Destroy (nc);
      return -1;
    }

  char subj[320];
  (void)snprintf (subj, sizeof subj, "work.%s.POISON", base);

  /* Longer than a header so it is refused for its CONTENT, not its size --
     a short frame would exercise the length guard instead. 0xAA never
     matches the magic. */
  unsigned char junk[200];
  memset (junk, 0xAA, sizeof junk);

  int rc = 0;
  for (int i = 0; i < n; i++)
    if (js_Publish (NULL, js, subj, junk, sizeof junk, NULL, NULL) != NATS_OK)
      {
        rc = -1;
        break;
      }

  jsCtx_Destroy (js);
  natsConnection_Destroy (nc);
  return rc;
}

static void
test_unparseable_frame_does_not_wedge_the_queue (void)
{
  printf ("\n-- an unparseable frame is terminated, not left pending --\n");

  char base[96];
  (void)snprintf (base, sizeof base, "poison-%llu",
                  (unsigned long long)dp_mono_ns ());
  char ep[160];
  (void)snprintf (ep, sizeof ep, DP_NATS_URL "/%s", base);

  dp_pub_t *push = dp_push_create (ep, DP_CF32); /* provisions the stream */
  DP_CHECK (push != NULL);

  /* MORE poison than MaxAckPending, because that is the number which
     decides whether the queue stumbles or STOPS: an un-acked frame holds a
     pending slot, and once they are all held the consumer is handed
     nothing ever again. Measured on the unfixed build: exactly 1000 bad
     frames, then DP_ERR_TIMEOUT forever. */
  DP_CHECK (publish_poison (base, POISON_N) == 0);

  /* One good frame BEHIND the poison -- reaching it is the assertion. */
  float _Complex tx[4] = { 1 + 1 * I, 2 + 2 * I, 3 + 3 * I, 4 + 4 * I };
  DP_CHECK (dp_pub_send_cf32 (push, tx, 4, 48000.0, 915e6) == DP_OK);

  dp_sub_t *pull = dp_pull_create (ep);
  DP_CHECK (pull != NULL);
  dp_sub_set_timeout (pull, 3000);

  int bad = 0, reached = 0;
  for (int i = 0; i < POISON_N + 200; i++)
    {
      dp_msg_t   *msg = NULL;
      dp_header_t hdr;
      int         rc = dp_sub_recv (pull, &msg, &hdr);
      if (rc == DP_ERR_INVALID)
        {
          bad++;
          continue;
        }
      if (rc == DP_OK)
        {
          reached = 1;
          if (msg)
            {
              (void)dp_msg_ack (msg);
              dp_msg_free (msg);
            }
          break;
        }
      break; /* a timeout here IS the wedge this test exists to catch */
    }

  DP_CHECK_MSG (bad > 1000,
                "the consumer stopped before clearing MaxAckPending worth "
                "of unparseable frames: they were left pending, which is "
                "the wedge -- every slot held by a frame nothing can ack");
  DP_CHECK_MSG (reached,
                "the good frame behind the poison was never delivered: an "
                "unparseable frame must be terminated so the queue moves "
                "past it, or one bad write ends the subject for good");

  /* The subject was made up here, so ending its work queue is ours: a
     work queue outlives its producer by design, and every run left this
     one on the broker (#3908). */
  if (push)
    DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
  dp_sub_destroy (pull);
  dp_pub_destroy (push);
}

/* doppler#1136: the work queue doppler creates itself must carry an age
 * bound, and the units must be the ones NATS means. A work queue drops a
 * frame only when a consumer ACKS it, so without a bound a producer with
 * no consumer is an unbounded FILE-backed disk sink -- 40 GB of it, from
 * repeated test runs. Asserting the VALUE and not merely "nonzero" is the
 * point: MaxAge is nanoseconds, and a seconds-vs-nanoseconds slip would
 * leave a bound a billion times too small, expiring live traffic. */
static void
test_work_queue_is_age_bounded (void)
{
  const char *ep   = dp_nats_endpoint ("agecap");
  dp_push_t  *push = dp_push_create (ep, DP_CF64);
  DP_CHECK (push != NULL);
  if (!push)
    return;

  /* Read the config back from the broker, not from our own struct. */
  natsConnection *conn = NULL;
  jsCtx          *js   = NULL;
  DP_CHECK (natsConnection_ConnectTo (&conn, "nats://127.0.0.1:4222")
            == NATS_OK);
  DP_CHECK (natsConnection_JetStream (&js, conn, NULL) == NATS_OK);

  char name[256];
  (void)snprintf (name, sizeof (name), "DP_WORK_%s", strrchr (ep, '/') + 1);
  jsStreamInfo *si = NULL;
  natsStatus    s  = js_GetStreamInfo (&si, js, name, NULL, NULL);
  DP_CHECK (s == NATS_OK);
  if (si)
    {
      DP_CHECK (si->Config->MaxAge == DP_WORK_QUEUE_MAX_AGE_NS);
      jsStreamInfo_Destroy (si);
    }

  /* A fan-out publisher has no work queue at all, so asking to delete
     one is a caller error rather than a broker round trip. */
  char pubep[160];
  (void)snprintf (pubep, sizeof (pubep), "%s", dp_nats_endpoint ("nojs"));
  dp_pub_t *fanout = dp_pub_create (pubep, DP_CF64);
  DP_CHECK (fanout != NULL);
  if (fanout)
    {
      DP_CHECK (dp_ctx_delete_stream (fanout) == DP_ERR_INVALID);
      dp_pub_destroy (fanout);
    }

  /* And the delete entry point actually removes it. */
  DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
  si = NULL;
  DP_CHECK (js_GetStreamInfo (&si, js, name, NULL, NULL) != NATS_OK);
  if (si)
    jsStreamInfo_Destroy (si);

  jsCtx_Destroy (js);
  natsConnection_Destroy (conn);
  dp_push_destroy (push);
  printf ("  work queue is age-bounded and deletable\n");
}

/* A worker started BEFORE any producer, on a subject no stream has ever
 * existed for. Pull used to only bind to the work-queue stream Push
 * creates, so dp_pull_create returned NULL here -- the first thing a reader
 * following the demos in worker-first order saw (#956). Now either side
 * provisions it. Asserted against the broker, not our struct: the stream
 * must exist after a Pull-only create, and the frame sent afterwards must
 * reach the worker that was waiting for it. */
static void
test_pull_first_provisions_the_work_queue (void)
{
  printf ("\n-- a worker started first provisions the work queue --\n");
  const char *ep = dp_nats_endpoint ("pullfirst");

  dp_sub_t *pull = dp_pull_create (ep);
  DP_CHECK_MSG (pull != NULL,
                "a Pull worker created before any Push must not fail on a "
                "subject whose work-queue stream does not exist yet");
  if (!pull)
    return;

  natsConnection *conn = NULL;
  jsCtx          *js   = NULL;
  DP_CHECK (natsConnection_ConnectTo (&conn, "nats://127.0.0.1:4222")
            == NATS_OK);
  DP_CHECK (natsConnection_JetStream (&js, conn, NULL) == NATS_OK);
  char name[256];
  (void)snprintf (name, sizeof (name), "DP_WORK_%s", strrchr (ep, '/') + 1);
  jsStreamInfo *si = NULL;
  DP_CHECK_MSG (js_GetStreamInfo (&si, js, name, NULL, NULL) == NATS_OK,
                "the Pull side created no stream");
  if (si)
    {
      /* the SAME configuration Push would have created */
      DP_CHECK (si->Config->Retention == js_WorkQueuePolicy);
      DP_CHECK (si->Config->MaxAge == DP_WORK_QUEUE_MAX_AGE_NS);
      jsStreamInfo_Destroy (si);
    }

  /* and the producer that arrives afterwards adopts it, reaching the
     worker that was already waiting */
  dp_pub_t *push = dp_push_create (ep, DP_CF32);
  DP_CHECK (push != NULL);
  if (push)
    {
      float _Complex tx[4] = { 1 + 1 * I, 2 + 2 * I, 3 + 3 * I, 4 + 4 * I };
      DP_CHECK (dp_pub_send_cf32 (push, tx, 4, 48000.0, 915e6) == DP_OK);
      dp_sub_set_timeout (pull, 3000);
      dp_msg_t   *msg = NULL;
      dp_header_t hdr;
      DP_CHECK (dp_sub_recv (pull, &msg, &hdr) == DP_OK);
      DP_CHECK (msg != NULL && hdr.num_samples == 4);
      if (msg)
        {
          DP_CHECK (dp_msg_ack (msg) == DP_OK);
          dp_msg_free (msg);
        }
      DP_CHECK (dp_ctx_delete_stream (push) == DP_OK); /* leave no residue */
      dp_pub_destroy (push);
    }

  jsCtx_Destroy (js);
  natsConnection_Destroy (conn);
  dp_sub_destroy (pull);
}

/* ------------------------------------------------------------------
 * Chunked-frame faults a broker cannot produce on cue (#2010): a frame's
 * chunks are published by hand, through the client, laid out exactly as
 * dp__nats_send_signal lays them out, so a test can stop between two.
 * ------------------------------------------------------------------ */
enum
{
  RAW_COUNT  = 2,  /* chunks per frame                  */
  RAW_STRIDE = 64, /* bytes in every chunk but the last */
  RAW_TOTAL  = 96  /* 64 + 32: CF32, 12 samples         */
};

/* The subject a PUB on endpoint `ep` sends CF32 frames to. */
static void
raw_subject (char *subj, size_t n, const char *ep)
{
  (void)snprintf (subj, n, "iq.%s.CF32", strrchr (ep, '/') + 1);
}

static unsigned char
raw_byte (uint64_t seq, size_t i)
{
  return (unsigned char)(seq * 37u + i);
}

/* Publish chunk `idx` of frame `seq`, and flush it to the server, so that
   whatever is published next -- on any connection -- arrives after it. */
static int
raw_chunk (natsConnection *nc, const char *subj, uint64_t seq, uint32_t idx)
{
  dp_header_t h;
  memset (&h, 0, sizeof h);
  h.magic = DP_STREAM_MAGIC;
  memcpy (h.data_rep, dp_host_rep (), 4);
  h.format       = (uint16_t)DP_CF32;
  h.kind         = (uint16_t)DP_KIND_IQ;
  h.version      = DP_WIRE_VERSION;
  h.flags        = DP_FLAG_CHUNKED;
  h.sequence     = seq;
  h.timestamp_ns = 1700000000000000000ull + seq;
  h.sample_rate  = 1e6;
  uint64_t off   = (uint64_t)idx * RAW_STRIDE;
  size_t len = (idx + 1 < RAW_COUNT) ? RAW_STRIDE : (size_t)(RAW_TOTAL - off);
  h.payload_bytes = (uint32_t)len;
  h.num_samples   = len / 8;
  dp_chunk_t ch   = { 0 };
  ch.index        = idx;
  ch.count        = RAW_COUNT;
  ch.total_bytes  = RAW_TOTAL;
  ch.offset       = off;

  unsigned char buf[sizeof h + sizeof ch + RAW_STRIDE];
  memcpy (buf, &h, sizeof h);
  memcpy (buf + sizeof h, &ch, sizeof ch);
  for (size_t i = 0; i < len; i++)
    buf[sizeof h + sizeof ch + i] = raw_byte (seq, (size_t)off + i);
  if (natsConnection_Publish (nc, subj, buf, (int)(sizeof h + sizeof ch + len))
      != NATS_OK)
    return -1;
  return natsConnection_Flush (nc) == NATS_OK ? 0 : -1;
}

static dp_reasm_stats_t
reasm_stats (const dp_sub_t *sub)
{
  dp_reasm_stats_t st = { 0 };
  DP_CHECK (dp_sub_reasm_stats (sub, &st) == DP_OK);
  return st;
}

/* ------------------------------------------------------------------
 * test_mid_frame_timeout_resumes_the_frame: a receive that times out
 * between two chunks keeps the frame, counts the timeout, and the next
 * receive completes it.
 * ------------------------------------------------------------------ */
static void
test_mid_frame_timeout_resumes_the_frame (void)
{
  printf ("\n-- a timeout between chunks keeps the frame for the next recv "
          "--\n");
  char ep[160], subj[224];
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("midframe"));
  raw_subject (subj, sizeof subj, ep);
  dp_sub_t       *sub = dp_sub_create (ep);
  natsConnection *nc  = NULL;
  DP_CHECK (sub != NULL);
  DP_CHECK (natsConnection_ConnectTo (&nc, DP_NATS_URL) == NATS_OK);
  if (!sub || !nc)
    goto done;
  dp_nats_settle ();
  dp_sub_set_timeout (sub, 200);

  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  DP_CHECK (raw_chunk (nc, subj, 5, 0) == 0);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_ERR_TIMEOUT);
  DP_CHECK (reasm_stats (sub).mid_frame_timeouts == 1);

  DP_CHECK (raw_chunk (nc, subj, 5, 1) == 0);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
  if (msg)
    {
      DP_CHECK (dp_msg_num_samples (msg) == RAW_TOTAL / 8);
      const unsigned char *b     = (const unsigned char *)dp_msg_data (msg);
      int                  exact = 1;
      for (size_t i = 0; i < RAW_TOTAL; i++)
        exact &= b[i] == raw_byte (5, i);
      DP_CHECK (exact);
      dp_msg_free (msg);
    }
  DP_CHECK (reasm_stats (sub).abandoned == 0);
done:
  if (nc)
    natsConnection_Destroy (nc);
  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_a_stale_frame_is_abandoned: with one publisher per subject, an
 * unchunked frame or an end-of-stream after a chunked frame proves that
 * one lost a chunk. It is given up and counted, rather than held for ever
 * with every idle timeout counted as a mid-frame one.
 * ------------------------------------------------------------------ */
static void
test_a_stale_frame_is_abandoned (void)
{
  printf ("\n-- an unchunked frame or EOS abandons a frame that lost a "
          "chunk --\n");
  char ep[160], subj[224];
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("stale"));
  raw_subject (subj, sizeof subj, ep);
  dp_sub_t       *sub = dp_sub_create (ep);
  dp_pub_t       *pub = dp_pub_create (ep, DP_CF32);
  natsConnection *nc  = NULL;
  DP_CHECK (sub != NULL && pub != NULL);
  DP_CHECK (natsConnection_ConnectTo (&nc, DP_NATS_URL) == NATS_OK);
  if (!sub || !pub || !nc)
    goto done;
  dp_nats_settle ();
  dp_sub_set_timeout (sub, 2000);

  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  float _Complex x[4] = { 1, 2, 3, 4 };
  DP_CHECK (raw_chunk (nc, subj, 50, 0) == 0); /* its chunk 1 never comes */
  DP_CHECK (dp_pub_send_cf32 (pub, x, 4, 1e6, 0.0) == DP_OK);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_OK);
  if (msg)
    {
      DP_CHECK (dp_msg_num_samples (msg) == 4);
      dp_msg_free (msg);
    }
  DP_CHECK (reasm_stats (sub).abandoned == 1);

  dp_sub_set_timeout (sub, 100); /* idle: nothing is held any more */
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_ERR_TIMEOUT);
  DP_CHECK (reasm_stats (sub).mid_frame_timeouts == 0);

  dp_sub_set_timeout (sub, 2000);
  DP_CHECK (raw_chunk (nc, subj, 51, 0) == 0);
  DP_CHECK (dp_pub_send_eos (pub) == DP_OK);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_ERR_EOF);
  DP_CHECK (reasm_stats (sub).abandoned == 2);
done:
  if (nc)
    natsConnection_Destroy (nc);
  dp_pub_destroy (pub);
  dp_sub_destroy (sub);
}

/* ------------------------------------------------------------------
 * test_recv_deadline_holds_while_chunks_keep_coming: a receive has ONE
 * deadline however many chunks it reads. Each chunk below starts a frame
 * that never completes (a lost chunk every time, or two publishers
 * interleaving), and one arrives every 10 ms -- well inside the receive's
 * 100 ms timeout. With a fresh timeout per message, the receive never
 * returned while they kept coming.
 * ------------------------------------------------------------------ */
/* `stop` is atomic, not volatile: the flood thread reads it while the main
   thread writes it, and `make test-tsan` runs this binary against a
   broker with halt_on_error -- a harness that trips the tool cannot be
   evidence about the thing it is watching (test_ccsds_tm_rs_race.c). */
typedef struct
{
  const char *subj;
  atomic_int  stop;
} raw_flood_t;

DP_THREAD_FN (raw_flood, arg)
{
  raw_flood_t    *f  = (raw_flood_t *)arg;
  natsConnection *nc = NULL;
  if (natsConnection_ConnectTo (&nc, DP_NATS_URL) == NATS_OK)
    {
      uint64_t until = dp_mono_ns () + 2000000000ull; /* 2 s at most */
      for (uint64_t seq = 1000;
           !atomic_load (&f->stop) && dp_mono_ns () < until; seq++)
        {
          (void)raw_chunk (nc, f->subj, seq, 0);
          dp_thread_sleep_us (10000);
        }
      natsConnection_Destroy (nc);
    }
  DP_THREAD_RETURN;
}

static void
test_recv_deadline_holds_while_chunks_keep_coming (void)
{
  printf ("\n-- recv(timeout) returns on time while chunks keep coming "
          "--\n");
  char ep[160], subj[224];
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("deadline"));
  raw_subject (subj, sizeof subj, ep);
  dp_sub_t *sub = dp_sub_create (ep);
  DP_CHECK (sub != NULL);
  if (!sub)
    return;
  dp_nats_settle ();
  dp_sub_set_timeout (sub, 100);

  raw_flood_t flood;
  flood.subj = subj;
  atomic_init (&flood.stop, 0);
  dp_thread_t th;
  DP_CHECK (dp_thread_create (&th, raw_flood, &flood) == 0);
  dp_thread_sleep_us (100000); /* the flood is under way */

  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  uint64_t    t0 = dp_mono_ns ();
  int         rc = dp_sub_recv (sub, &msg, &hdr);
  double      ms = (double)(dp_mono_ns () - t0) / 1e6;
  printf ("  recv returned %d after %.0f ms\n", rc, ms);
  DP_CHECK (rc == DP_ERR_TIMEOUT);
  DP_CHECK_MSG (ms < 600.0, "one 100 ms deadline, not one per chunk");
  DP_CHECK (reasm_stats (sub).mid_frame_timeouts >= 1);
  /* And the flood was arriving all the while: each chunk starts a frame
     that the next one abandons. */
  DP_CHECK (reasm_stats (sub).abandoned >= 5);

  atomic_store (&flood.stop, 1);
  dp_thread_join (th);
  dp_sub_destroy (sub);
}

int
main (void)
{
  if (!dp_nats_broker_reachable ())
    {
      printf ("SKIP: no nats-server on 127.0.0.1:4222 (run `nats-server "
              "-js`)\n");
      return DP_NATS_SKIP;
    }

  test_pub_sub_roundtrip ();
  test_eos_ends_the_stream ();
  test_eos_is_acked_on_the_work_queue ();
  test_pull_first_provisions_the_work_queue ();
  test_unparseable_frame_does_not_wedge_the_queue ();
  test_req_rep_roundtrip ();
  test_a_request_waits_for_a_replier (0);
  test_a_request_waits_for_a_replier (1);
  test_a_late_answer_is_no_later_requests (0);
  test_a_late_answer_is_no_later_requests (1);
  test_a_receiver_is_ready_when_create_returns ();
  if (test_reply_addresses_are_a_connections_own ())
    return 1;
  test_chunked_pub_sub ();
  test_interrupt_unblocks_recv ();
  test_flush_after_send ();
  test_send_refuses_a_count_that_wraps ();
  test_refused_send_leaves_no_timestamp ();
  test_raw_send_refuses_a_size_past_int_max ();
  test_ack_after_close_is_refused ();
  test_ack_on_core_nats_is_a_noop ();
  test_drain_then_send ();
  test_push_drain (0);
  test_push_drain (1);
  test_work_queue_is_age_bounded ();
  test_mid_frame_timeout_resumes_the_frame ();
  test_a_stale_frame_is_abandoned ();
  test_recv_deadline_holds_while_chunks_keep_coming ();

  printf ("\n");
  DP_TEST_END ("test_stream_nats_core");
}
