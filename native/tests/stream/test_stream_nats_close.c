/*
 * test_stream_nats_close.c -- a context destroyed on one thread while
 * another is inside a call on it (#2063), against a real nats-server.
 *
 * Two halves. The receives need nothing special: a thread parked in a
 * receive is in it for as long as the test likes, so they run wherever
 * there is a broker. A send is over in microseconds, so those cases hold
 * the call inside nats.c with the linker's --wrap, which only GNU ld and
 * lld have; elsewhere they print a SKIP line and the rest still runs.
 *
 * What makes each case fail on a context that is freed under its caller is
 * mostly the memory itself: run it under `make test-asan` (a read of freed
 * memory, or a context freed twice or never) and `make test-tsan`.
 */
#define DP_TEST_VERBOSE 1
#include "doppler/stream/stream.h"
#include "dp_test.h"

/* For the signatures the wrappers stand in for. */
#include <nats.h>
#include <natsp.h>

#include "doppler/dp_complex.h"
#include "doppler/dp_interrupt.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"
#include "dp_nats_test.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static atomic_int destroyed; /* the destroy has returned                  */
static atomic_int entering;  /* the other thread is about to make its call */
static atomic_int finished;  /* ... and its call has returned             */
static atomic_int parked;    /* ... it is inside nats.c, in its first wait */
/* Set in the thread that receives: nats.c has threads that wait too. */
static _Thread_local int receiving;

/* Wait up to 20 s for a flag another thread sets; 0 if it never came. */
static int
flag_wait (atomic_int *flag)
{
  for (int i = 0; i < 20000; i++)
    {
      if (atomic_load (flag))
        return 1;
      dp_thread_sleep_us (1000);
    }
  return 0;
}

static void
flags_reset (void)
{
  atomic_store (&destroyed, 0);
  atomic_store (&entering, 0);
  atomic_store (&finished, 0);
  atomic_store (&parked, 0);
}

/* A case returns 0, or 1 (from DP_REQUIRE) when it could not go on: main
   stops there, for a thread of it may still be running. */

/* ------------------------------------------------------------------
 * A receive that nothing will ever answer, ended by a destroy.
 * ------------------------------------------------------------------ */
typedef int (*recv_fn) (dp_sub_t *, dp_msg_t **, dp_header_t *);

/* The control messages' receive, in the same shape. */
static int
req_recv_raw (dp_req_t *ctx, dp_msg_t **msg, dp_header_t *hdr)
{
  (void)hdr;
  size_t n;
  return dp_req_recv (ctx, msg, &n);
}

typedef struct
{
  dp_sub_t *ctx;
  recv_fn   recv;
  int       rc;
  dp_msg_t *msg;
} receiver_t;

DP_THREAD_FN (receiver, arg)
{
  receiver_t *r = (receiver_t *)arg;
  dp_header_t hdr;
  receiving = 1;
  atomic_store (&entering, 1);
  r->rc = r->recv (r->ctx, &r->msg, &hdr);
  atomic_store (&finished, 1);
  DP_THREAD_RETURN;
}

/* Longer than the destroy takes, by far: the receive looks for the close
   only once a slice, so with this one it is still inside when the destroy
   returns, and the free is the receive's. */
#define SLOW_SLICE_MS 2000u

static int
destroy_during_recv (const char *what, dp_sub_t *ctx, recv_fn recv,
                     int (*destroy) (dp_sub_t *))
{
  printf ("\n-- %s: destroyed while a receive is blocked --\n", what);
  DP_CHECK (ctx != NULL);
  if (!ctx)
    return 0;
  flags_reset ();
  receiver_t  r = { ctx, recv, DP_OK, NULL };
  dp_thread_t t;
  DP_REQUIRE (dp_thread_create (&t, receiver, &r) == 0);
  DP_CHECK (flag_wait (&entering));
#ifdef DP_TEST_HOLD_NATS_CALLS
  DP_CHECK_MSG (flag_wait (&parked), "the receive is in its first slice");
#else
  dp_nats_settle (); /* by now in its first slice */
#endif

  destroy (ctx);
  DP_CHECK_MSG (!atomic_load (&finished),
                "the destroy did not wait for the receive");
  DP_REQUIRE (flag_wait (&finished)); /* else the join would hang */
  dp_thread_join (t);
  DP_CHECK_MSG (r.rc == DP_ERR_CLOSED, "the receive says the context closed");
  DP_CHECK (r.msg == NULL);
  return 0;
}

static int
test_destroy_during_recv (void)
{
  const unsigned was = dp_interrupt_latency_ms ();
  dp_set_interrupt_latency_ms (SLOW_SLICE_MS);

  if (destroy_during_recv ("SUB",
                           dp_sub_create (dp_nats_endpoint ("closesub")),
                           dp_sub_recv, dp_sub_destroy)
      != 0)
    return 1;
  if (destroy_during_recv ("REQ",
                           dp_req_create (dp_nats_endpoint ("closereq")),
                           dp_req_recv_signal, dp_req_destroy)
      != 0)
    return 1;
  if (destroy_during_recv ("REQ raw",
                           dp_req_create (dp_nats_endpoint ("closeraw")),
                           req_recv_raw, dp_req_destroy)
      != 0)
    return 1;
  if (destroy_during_recv ("REP",
                           dp_rep_create (dp_nats_endpoint ("closerep")),
                           dp_rep_recv_signal, dp_rep_destroy)
      != 0)
    return 1;

  /* A Pull provisions its queue; the Push is here to delete it after. */
  const char *ep   = dp_nats_endpoint ("closepull");
  dp_push_t  *push = dp_push_create (ep, DP_CF32);
  DP_CHECK (push != NULL);
  if (destroy_during_recv ("PULL", dp_pull_create (ep), dp_pull_recv,
                           dp_pull_destroy)
      != 0)
    return 1;
  if (push)
    DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
  dp_push_destroy (push);

  dp_set_interrupt_latency_ms (was);
  return 0;
}

/* ------------------------------------------------------------------
 * A thread between two calls: its hold keeps the context readable, and
 * every call after the destroy is refused.
 * ------------------------------------------------------------------ */
static int
test_retain (void)
{
  printf ("\n-- a hold outlives the destroy, and every call is refused --\n");
  DP_CHECK (dp_ctx_retain (NULL) == DP_ERR_INVALID);
  dp_ctx_release (NULL); /* a no-op */

  dp_sub_t *sub = dp_sub_create (dp_nats_endpoint ("hold"));
  dp_pub_t *pub = dp_pub_create (dp_nats_endpoint ("hold"), DP_CF32);
  DP_REQUIRE (sub != NULL && pub != NULL);
  DP_CHECK (dp_ctx_retain (sub) == DP_OK);
  DP_CHECK (dp_ctx_retain (pub) == DP_OK);

  /* The control: with only a hold added, the context works as before. */
  float _Complex x[4] = { 1, 2, 3, 4 };
  dp_msg_t   *msg     = NULL;
  dp_header_t hdr;
  size_t      n;
  DP_CHECK (dp_pub_send_cf32 (pub, x, 4, 1.0, 0.0) == DP_OK);
  dp_sub_set_timeout (sub, 1);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_ERR_TIMEOUT);

  dp_sub_destroy (sub);
  dp_pub_destroy (pub);
  /* Again: the creator's hold is gone, and this must not drop the ones taken
     above. If it did, every call below would read freed memory. */
  dp_sub_destroy (sub);
  dp_pub_destroy (pub);
  DP_CHECK (dp_sub_recv (sub, &msg, &hdr) == DP_ERR_CLOSED);
  DP_CHECK (dp_req_recv (sub, &msg, &n) == DP_ERR_CLOSED);
  DP_CHECK (dp_pub_send_cf32 (pub, x, 4, 1.0, 0.0) == DP_ERR_CLOSED);
  DP_CHECK (dp_req_send (pub, x, sizeof x) == DP_ERR_CLOSED);
  DP_CHECK (dp_pub_send_eos (pub) == DP_ERR_CLOSED);
  DP_CHECK (dp_pub_flush (pub, 100) == DP_ERR_CLOSED);
  DP_CHECK (dp_stream_drain (pub, 100) == DP_ERR_CLOSED);
  DP_CHECK (dp_ctx_delete_stream (pub) == DP_ERR_CLOSED);
  DP_CHECK_MSG (dp_ctx_retain (sub) == DP_ERR_CLOSED,
                "a hold cannot be taken on a closed context");
  DP_CHECK (strcmp (dp_ctx_last_error (pub), "") == 0); /* still readable */
  dp_ctx_release (sub);
  dp_ctx_release (pub);
  return 0;
}

/* ------------------------------------------------------------------
 * A close whose server is reading takes as long as the close does, not the
 * second a destroy waits for one that is not. The connection is closed on a
 * thread of its own, which wakes the destroy: without that signal every
 * destroy takes the whole second, and still returns DP_OK.
 * ------------------------------------------------------------------ */
#define CLOSE_GIVES_UP_MS 1000.0

static int
test_healthy_close (void)
{
  printf ("\n-- a destroy returns when the connection has closed --\n");
  double best = INFINITY; /* of five: a loaded machine can hold up one */
  for (int i = 0; i < 5; i++)
    {
      dp_pub_t *pub = dp_pub_create (dp_nats_endpoint ("quick"), DP_CF32);
      DP_REQUIRE (pub != NULL);
      const uint64_t t0 = dp_mono_ns ();
      DP_CHECK (dp_pub_destroy (pub) == DP_OK);
      best = fmin (best, (double)(dp_mono_ns () - t0) / 1e6);
    }
  printf ("   the quickest of five took %.2f ms\n", best);
  DP_CHECK (best < CLOSE_GIVES_UP_MS / 2.0);
  return 0;
}

/* ------------------------------------------------------------------
 * A call held inside nats.c until the destroy has returned.
 * ------------------------------------------------------------------ */
#ifdef DP_TEST_HOLD_NATS_CALLS
static atomic_int hold_armed;    /* hold the next wrapped call            */
static atomic_int held;          /* one is held                           */
static atomic_int destroy_waits; /* ... and no destroy returned meanwhile */

static void
hold_here (void)
{
  if (!atomic_exchange (&hold_armed, 0))
    return;
  atomic_store (&held, 1);
  if (!flag_wait (&destroyed))
    atomic_store (&destroy_waits, 1);
}

natsStatus __real_natsConnection_Publish (natsConnection *nc, const char *subj,
                                          const void *data, int len);
natsStatus __wrap_natsConnection_Publish (natsConnection *nc, const char *subj,
                                          const void *data, int len);
natsStatus
__wrap_natsConnection_Publish (natsConnection *nc, const char *subj,
                               const void *data, int len)
{
  hold_here ();
  return __real_natsConnection_Publish (nc, subj, data, len);
}

natsStatus __real_natsConnection_PublishRequest (natsConnection *nc,
                                                 const char     *subj,
                                                 const char     *reply,
                                                 const void *data, int len);
natsStatus __wrap_natsConnection_PublishRequest (natsConnection *nc,
                                                 const char     *subj,
                                                 const char     *reply,
                                                 const void *data, int len);
natsStatus
__wrap_natsConnection_PublishRequest (natsConnection *nc, const char *subj,
                                      const char *reply, const void *data,
                                      int len)
{
  hold_here ();
  return __real_natsConnection_PublishRequest (nc, subj, reply, data, len);
}

natsStatus __real_js_Publish (jsPubAck **pa, jsCtx *js, const char *subj,
                              const void *data, int len, jsPubOptions *opts,
                              jsErrCode *err);
natsStatus __wrap_js_Publish (jsPubAck **pa, jsCtx *js, const char *subj,
                              const void *data, int len, jsPubOptions *opts,
                              jsErrCode *err);
natsStatus
__wrap_js_Publish (jsPubAck **pa, jsCtx *js, const char *subj,
                   const void *data, int len, jsPubOptions *opts,
                   jsErrCode *err)
{
  hold_here ();
  return __real_js_Publish (pa, js, subj, data, len, opts, err);
}

natsStatus __real_natsConnection_FlushTimeout (natsConnection *nc,
                                               int64_t         timeout);
natsStatus __wrap_natsConnection_FlushTimeout (natsConnection *nc,
                                               int64_t         timeout);
natsStatus
__wrap_natsConnection_FlushTimeout (natsConnection *nc, int64_t timeout)
{
  hold_here ();
  return __real_natsConnection_FlushTimeout (nc, timeout);
}

natsStatus __real_natsConnection_DrainTimeout (natsConnection *nc,
                                               int64_t         timeout);
natsStatus __wrap_natsConnection_DrainTimeout (natsConnection *nc,
                                               int64_t         timeout);
natsStatus
__wrap_natsConnection_DrainTimeout (natsConnection *nc, int64_t timeout)
{
  hold_here ();
  return __real_natsConnection_DrainTimeout (nc, timeout);
}

/* A Subscriber and a Replier wait here: say that one has begun to. */
natsStatus __real_natsSubscription_NextMsg (natsMsg         **msg,
                                            natsSubscription *sub,
                                            int64_t           timeout);
natsStatus __wrap_natsSubscription_NextMsg (natsMsg         **msg,
                                            natsSubscription *sub,
                                            int64_t           timeout);
natsStatus
__wrap_natsSubscription_NextMsg (natsMsg **msg, natsSubscription *sub,
                                 int64_t timeout)
{
  atomic_store (&parked, 1);
  return __real_natsSubscription_NextMsg (msg, sub, timeout);
}

/* A Requester waits for the next message itself, here. */
natsStatus __real_natsCondition_AbsoluteTimedWait (natsCondition *cond,
                                                   natsMutex     *mutex,
                                                   int64_t        by);
natsStatus __wrap_natsCondition_AbsoluteTimedWait (natsCondition *cond,
                                                   natsMutex     *mutex,
                                                   int64_t        by);
natsStatus
__wrap_natsCondition_AbsoluteTimedWait (natsCondition *cond, natsMutex *mutex,
                                        int64_t by)
{
  if (receiving)
    atomic_store (&parked, 1);
  return __real_natsCondition_AbsoluteTimedWait (cond, mutex, by);
}

/* A Pull waits here; and this one is held AFTER the call, with a message
   already in hand. */
natsStatus __real_natsSubscription_Fetch (natsMsgList      *list,
                                          natsSubscription *sub, int batch,
                                          int64_t timeout, jsErrCode *err);
natsStatus __wrap_natsSubscription_Fetch (natsMsgList      *list,
                                          natsSubscription *sub, int batch,
                                          int64_t timeout, jsErrCode *err);
natsStatus
__wrap_natsSubscription_Fetch (natsMsgList *list, natsSubscription *sub,
                               int batch, int64_t timeout, jsErrCode *err)
{
  atomic_store (&parked, 1);
  natsStatus s
      = __real_natsSubscription_Fetch (list, sub, batch, timeout, err);
  if (s == NATS_OK)
    hold_here ();
  return s;
}

typedef int (*call_fn) (dp_pub_t *);

static int
call_send (dp_pub_t *ctx)
{
  float _Complex x[4] = { 1, 2, 3, 4 };
  return dp_pub_send_cf32 (ctx, x, 4, 1.0, 0.0);
}

static int
call_flush (dp_pub_t *ctx)
{
  return dp_pub_flush (ctx, 2000);
}

static int
call_drain (dp_pub_t *ctx)
{
  return dp_stream_drain (ctx, 5000);
}

typedef struct
{
  dp_pub_t *ctx;
  call_fn   call;
  int       rc;
} caller_t;

DP_THREAD_FN (caller, arg)
{
  caller_t *c = (caller_t *)arg;
  atomic_store (&hold_armed, 1);
  c->rc = c->call (c->ctx);
  DP_THREAD_RETURN;
}

static void
hold_reset (void)
{
  flags_reset ();
  atomic_store (&hold_armed, 0);
  atomic_store (&held, 0);
  atomic_store (&destroy_waits, 0);
}

static int
destroy_during_call (const char *what, dp_pub_t *ctx, call_fn call)
{
  printf ("\n-- %s: destroyed while the call is inside nats.c --\n", what);
  DP_CHECK (ctx != NULL);
  if (!ctx)
    return 0;
  hold_reset ();
  caller_t    c = { ctx, call, DP_ERR_INVALID };
  dp_thread_t t;
  DP_REQUIRE (dp_thread_create (&t, caller, &c) == 0);
  DP_CHECK_MSG (flag_wait (&held), "the call is held");
  dp_pub_destroy (ctx);
  atomic_store (&destroyed, 1);
  dp_thread_join (t);
  DP_CHECK_MSG (!atomic_load (&destroy_waits),
                "the destroy did not wait for the call");
  DP_CHECK_MSG (c.rc == DP_OK, "the call ran to its own end");
  return 0;
}

/* A frame in hand when the destroy comes is delivered; its ack is not. */
static int
test_destroy_with_a_frame_in_hand (void)
{
  printf ("\n-- PULL: destroyed with a frame already fetched --\n");
  const char *ep   = dp_nats_endpoint ("closehand");
  dp_push_t  *push = dp_push_create (ep, DP_CF32);
  dp_pull_t  *pull = dp_pull_create (ep);
  DP_REQUIRE (push != NULL && pull != NULL);
  DP_CHECK (call_send (push) == DP_OK);

  hold_reset ();
  receiver_t  r = { pull, dp_pull_recv, DP_ERR_INVALID, NULL };
  dp_thread_t t;
  atomic_store (&hold_armed, 1);
  DP_REQUIRE (dp_thread_create (&t, receiver, &r) == 0);
  DP_CHECK_MSG (flag_wait (&held), "a fetched frame is held");
  dp_pull_destroy (pull);
  atomic_store (&destroyed, 1);
  dp_thread_join (t);
  DP_CHECK (!atomic_load (&destroy_waits));
  DP_CHECK_MSG (r.rc == DP_OK && r.msg != NULL, "the frame is delivered");
  if (r.msg)
    {
      const float _Complex *x = (const float _Complex *)dp_msg_data (r.msg);
      DP_CHECK (dp_msg_num_samples (r.msg) == 4 && crealf (x[3]) == 4.0f);
      DP_CHECK (dp_msg_ack (r.msg) == DP_ERR_CLOSED);
      dp_msg_free (r.msg);
    }
  DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
  dp_push_destroy (push);
  return 0;
}

static int
test_destroy_during_send (void)
{
  if (destroy_during_call (
          "PUB send", dp_pub_create (dp_nats_endpoint ("closepub"), DP_CF32),
          call_send)
      != 0)
    return 1;
  if (destroy_during_call (
          "PUB flush",
          dp_pub_create (dp_nats_endpoint ("closeflush"), DP_CF32), call_flush)
      != 0)
    return 1;
  if (destroy_during_call (
          "PUB drain",
          dp_pub_create (dp_nats_endpoint ("closedrain"), DP_CF32), call_drain)
      != 0)
    return 1;
  if (destroy_during_call ("REQ send",
                           dp_req_create (dp_nats_endpoint ("closereqs")),
                           call_send)
      != 0)
    return 1;

  /* A REP can only send once it has a request to answer. */
  const char *ep  = dp_nats_endpoint ("closereps");
  dp_rep_t   *rep = dp_rep_create (ep);
  dp_req_t   *req = dp_req_create (ep);
  DP_REQUIRE (rep != NULL && req != NULL);
  dp_nats_settle ();
  DP_CHECK (call_send (req) == DP_OK);
  dp_msg_t   *msg = NULL;
  dp_header_t hdr;
  dp_rep_set_timeout (rep, 5000);
  DP_CHECK (dp_rep_recv_signal (rep, &msg, &hdr) == DP_OK);
  dp_msg_free (msg);
  if (destroy_during_call ("REP send", rep, call_send) != 0)
    return 1;
  dp_req_destroy (req);

  /* The queue outlives its Push, so a second one deletes it. */
  ep              = dp_nats_endpoint ("closepush");
  dp_push_t *keep = dp_push_create (ep, DP_CF32);
  if (destroy_during_call ("PUSH send", dp_push_create (ep, DP_CF32),
                           call_send)
      != 0)
    return 1;
  DP_CHECK (keep != NULL && dp_ctx_delete_stream (keep) == DP_OK);
  dp_push_destroy (keep);
  return 0;
}
#endif

int
main (void)
{
  if (!dp_nats_broker_reachable ())
    {
      printf ("SKIP: no nats-server on 127.0.0.1:4222 (run `nats-server "
              "-js`)\n");
      return DP_NATS_SKIP;
    }
  if (test_destroy_during_recv () != 0)
    return 1;
  if (test_retain () != 0)
    return 1;
  if (test_healthy_close () != 0)
    return 1;
#ifdef DP_TEST_HOLD_NATS_CALLS
  if (test_destroy_during_send () != 0)
    return 1;
  if (test_destroy_with_a_frame_in_hand () != 0)
    return 1;
#else
  printf ("\nSKIP (these cases only): a destroy during a send, a flush, a "
          "drain, or with a frame in hand needs -Wl,--wrap (GNU ld or lld, "
          "Linux) to hold the call\n");
#endif
  printf ("\n");
  DP_TEST_END ("test_stream_nats_close");
}
