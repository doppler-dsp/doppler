/*
 * test_stream_nats_stalled.c -- a context destroyed while the server has
 * stopped reading and the socket to it is full (#4122).
 *
 * The broker is a real nats-server. The client reaches it through a relay in
 * this file, which passes bytes both ways until it is told to stall: from
 * then on it reads nothing more from the client, so the client's writes fill
 * the socket and wait, as they do against a server that hangs.
 *
 * Every destroy runs on a thread of its own, against a limit, so one that
 * never returns fails a check. The relay then reads again, and the test waits
 * for the connection to go: so a close that was given up on is seen to finish
 * later, after its context was freed. The last cases send frames while the
 * server freezes, reads again and hangs up, and compare what arrives. Run it
 * under `make test-asan` and `make
 * test-tsan`, which report anything of the context's it still touches.
 */
#define DP_TEST_VERBOSE 1
#include "doppler/stream/stream.h"
#include "dp_test.h"

#include "doppler/dp_complex.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"
#include "dp_nats_test.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

/* macOS has no such flag; main() ignores SIGPIPE there. */
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/* A destroy is promised back in about a second; five is a loaded machine's
   share. The one this test is about never came back at all. */
#define DESTROY_LIMIT_MS 5000

/* No ack or send finished for this long: the caller is blocked. */
#define BLOCKED_MS 1000

/* Under DP_WORK_QUEUE_MAX_ACK_PENDING, or the broker stops delivering. */
#define FRAMES 900

/* 16 KiB a send: under nats.c's 32 KiB write buffer, so a send returns once
   its bytes are in it and nats.c's own thread writes them. That thread is
   then the one the full socket holds, with no call of doppler's in flight. */
#define SAMPLES 2048

/* ------------------------------------------------------------------
 * The relay: one client, one broker connection.
 * ------------------------------------------------------------------ */
typedef struct
{
  int         listener;
  int         port;
  atomic_int  stalled; /* read nothing more from the client */
  atomic_int  parked;  /* ... and it has begun not to */
  atomic_int  gone;    /* the client's connection has ended */
  atomic_int  drop;    /* close both connections, once */
  atomic_int  hold;    /* keep back what the server says */
  atomic_int  slow;    /* microseconds a KiB from the client takes */
  atomic_int  stop;
  dp_thread_t thread;
} relay_t;

static int
relay_pass (int from, int to, int us_per_kib)
{
  char    buf[16384];
  ssize_t n = recv (from, buf, sizeof buf, 0);
  if (n <= 0)
    return 0;
  for (ssize_t at = 0; at < n;)
    {
      ssize_t w = send (to, buf + at, (size_t)(n - at), MSG_NOSIGNAL);
      if (w <= 0)
        return 0;
      at += w;
    }
  if (us_per_kib)
    dp_thread_sleep_us ((unsigned)(n * us_per_kib / 1024));
  return 1;
}

DP_THREAD_FN (relay_main, arg)
{
  relay_t *r      = (relay_t *)arg;
  int      client = -1, broker = -1, open = 0;
  while (!atomic_load (&r->stop))
    {
      if (!open)
        {
          struct pollfd p = { r->listener, POLLIN, 0 };
          if (poll (&p, 1, 20) <= 0)
            continue;
          struct sockaddr_in at = { 0 };
          at.sin_family         = AF_INET;
          at.sin_port           = htons (4222);
          at.sin_addr.s_addr    = htonl (INADDR_LOOPBACK);
          client                = accept (r->listener, NULL, NULL);
          broker                = socket (AF_INET, SOCK_STREAM, 0);
          open = client >= 0
                 && connect (broker, (struct sockaddr *)&at, sizeof at) == 0;
        }
      else
        {
          const int     stalled = atomic_load (&r->stalled);
          const int     held    = atomic_load (&r->hold);
          struct pollfd p[2]    = { { held ? -1 : broker, POLLIN, 0 },
                                    { stalled ? -1 : client, POLLIN, 0 } };
          atomic_store (&r->parked, stalled);
          const int n = poll (p, 2, 20);
          if (n > 0 && p[0].revents)
            open = relay_pass (broker, client, 0);
          if (n > 0 && open && p[1].revents)
            open = relay_pass (client, broker, atomic_load (&r->slow));
        }
      if (open && atomic_exchange (&r->drop, 0))
        open = 0;
      if (!open)
        {
          if (client >= 0)
            close (client);
          if (broker >= 0)
            close (broker);
          client = broker = -1;
          atomic_store (&r->gone, 1);
        }
    }
  if (client >= 0)
    close (client);
  if (broker >= 0)
    close (broker);
  DP_THREAD_RETURN;
}

static int
relay_start (relay_t *r)
{
  atomic_init (&r->stalled, 0);
  atomic_init (&r->parked, 0);
  atomic_init (&r->gone, 0);
  atomic_init (&r->drop, 0);
  atomic_init (&r->hold, 0);
  atomic_init (&r->slow, 0);
  atomic_init (&r->stop, 0);
  r->listener           = socket (AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in at = { 0 };
  at.sin_family         = AF_INET;
  at.sin_addr.s_addr    = htonl (INADDR_LOOPBACK);
  socklen_t len         = sizeof at;
  /* Small segments and a small window: the kernel sizes the client's send
     buffer from the first, and over loopback it would hold megabytes. macOS
     refuses a segment above 512. */
  const int window = 4096, segment = 512;
  if (r->listener < 0
      || setsockopt (r->listener, SOL_SOCKET, SO_RCVBUF, &window,
                     sizeof window)
      || setsockopt (r->listener, IPPROTO_TCP, TCP_MAXSEG, &segment,
                     sizeof segment)
      || bind (r->listener, (struct sockaddr *)&at, sizeof at)
      || listen (r->listener, 1)
      || getsockname (r->listener, (struct sockaddr *)&at, &len))
    return -1;
  r->port = ntohs (at.sin_port);
  return dp_thread_create (&r->thread, relay_main, r);
}

static void
relay_stop (relay_t *r)
{
  atomic_store (&r->stop, 1);
  dp_thread_join (r->thread);
  close (r->listener);
}

/* Stall, and wait until it has: a read already under way would take 16 KiB
   more, which is as much as a send. */
static void
relay_stall (relay_t *r)
{
  atomic_store (&r->stalled, 1);
  while (!atomic_load (&r->parked))
    dp_thread_sleep_us (1000);
}

/* Whether the client's connection ends within DESTROY_LIMIT_MS. */
static int
relay_client_leaves (relay_t *r)
{
  for (int ms = 0; ms < DESTROY_LIMIT_MS && !atomic_load (&r->gone); ms++)
    dp_thread_sleep_us (1000);
  return atomic_load (&r->gone);
}

/* The endpoint `direct` names, by way of the relay. */
static const char *
relay_endpoint (const relay_t *r, const char *direct)
{
  static char buf[200];
  snprintf (buf, sizeof buf, "nats://127.0.0.1:%d%s", r->port,
            direct + sizeof DP_NATS_URL - 1);
  return buf;
}

/* ------------------------------------------------------------------
 * The work that fills the socket, and the destroy, each on a thread.
 * ------------------------------------------------------------------ */
typedef struct
{
  dp_msg_t  *msg[FRAMES]; /* a Pull's, to ack ...           */
  dp_pub_t  *pub;         /* ... or a Pub, to send on       */
  int        n;           /* how many times                 */
  int        rc;          /* the last answer                */
  atomic_int done;        /* calls that have returned       */
  atomic_int ended;
} work_t;

DP_THREAD_FN (work_main, arg)
{
  work_t *w = (work_t *)arg;
  static float _Complex x[SAMPLES];
  for (int i = 0; i < w->n; i++)
    {
      w->rc = w->pub ? dp_pub_send_cf32 (w->pub, x, SAMPLES, 1.0, 0.0)
                     : dp_msg_ack (w->msg[i]);
      if (w->rc != DP_OK)
        break;
      atomic_fetch_add (&w->done, 1);
      /* Let nats.c's own flusher run, so that it is what fills the socket. */
      dp_thread_sleep_us (2000);
    }
  if (w->pub)
    (void)dp_ctx_release (w->pub);
  atomic_store (&w->ended, 1);
  DP_THREAD_RETURN;
}

/* Until the work has ended (0), or has begun and then stood still for
   BLOCKED_MS (1). `done` counts its calls that have returned. */
static int
work_blocked (const atomic_int *done, const atomic_int *ended)
{
  int      last  = 0;
  uint64_t since = dp_mono_ns ();
  while (!atomic_load (ended))
    {
      const int now = atomic_load (done);
      if (now != last || now == 0)
        {
          last  = now;
          since = dp_mono_ns ();
        }
      else if (dp_mono_ns () - since > BLOCKED_MS * 1000000ull)
        return 1;
      dp_thread_sleep_us (1000);
    }
  return 0;
}

typedef struct
{
  dp_pub_t  *ctx;
  int        rc;
  atomic_int ended;
  int        drains; /* a drain it is, not the destroy */
} destroy_t;

DP_THREAD_FN (destroy_main, arg)
{
  destroy_t *d = (destroy_t *)arg;
  d->rc
      = d->drains ? dp_stream_drain (d->ctx, 10000) : dp_pub_destroy (d->ctx);
  atomic_store (&d->ended, 1);
  DP_THREAD_RETURN;
}

/* Fill the socket with `w`'s work, destroy `ctx`, and time it. With a call
   blocked in it the context is that call's to close, and the destroy answers
   DP_OK at once; with none, it is the destroy that gives up. Returns how many
   calls finished before the socket was full. */
static int
destroy_when_full (relay_t *r, work_t *w, dp_pub_t *ctx, int want_blocked)
{
  dp_thread_t worker, closer;
  destroy_t   d = { ctx, DP_ERR_INVALID, 0, 0 };
  atomic_init (&w->done, 0);
  atomic_init (&w->ended, 0);
  relay_stall (r);
  /* The sender calls again after the send it was blocked in, so it needs a
     hold of its own; an ack asks its message, which is the caller's. */
  if (w->pub && dp_ctx_retain (w->pub) != DP_OK)
    return -1;
  if (dp_thread_create (&worker, work_main, w) != 0)
    return -1;
  const int blocked = work_blocked (&w->done, &w->ended);
  const int done    = atomic_load (&w->done);
  printf ("   %d of %d calls returned, %s\n", done, w->n,
          blocked ? "the next is blocked" : "none is in flight");
  DP_CHECK_MSG (blocked == want_blocked, "the socket filled as planned");
  dp_thread_sleep_us (50000); /* the flusher, if it was that that filled it */

  const uint64_t t0 = dp_mono_ns ();
  int            ms = 0;
  if (dp_thread_create (&closer, destroy_main, &d) != 0)
    return -1;
  while (!atomic_load (&d.ended) && ms < DESTROY_LIMIT_MS)
    {
      dp_thread_sleep_us (1000);
      ms = (int)((dp_mono_ns () - t0) / 1000000ull);
    }
  const int in_time = atomic_load (&d.ended);
  printf ("   the destroy %s %d ms\n",
          in_time ? "returned after" : "had not returned after", ms);
  DP_CHECK_MSG (in_time, "the destroy returned with the socket still full");

  atomic_store (&r->stalled, 0);
  dp_thread_join (closer);
  dp_thread_join (worker);
  DP_CHECK (d.rc == (want_blocked ? DP_OK : DP_ERR_TIMEOUT));
  DP_CHECK_MSG (relay_client_leaves (r),
                "the connection closed once the server read again");
  printf ("   the last call answered %d\n", w->rc);
  return done;
}

/* A Pull whose acks fill the socket. Not on macOS: it takes 490 KB there, and
   the acks a server waits for, 1000 at most, are about 100 KB. */
static int
pull_case (void)
{
#ifdef __APPLE__
  printf ("   NOT RUN on macOS: 900 acks do not fill a socket there\n");
  return 0;
#endif
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  const char *ep   = dp_nats_endpoint ("stalledpull");
  dp_push_t  *push = dp_push_create (ep, DP_CF32);
  dp_pull_t  *pull = dp_pull_create (relay_endpoint (&r, ep));
  work_t     *w    = calloc (1, sizeof *w);
  DP_REQUIRE (push != NULL && pull != NULL && w != NULL);

  float _Complex x[1] = { 1 };
  dp_header_t hdr;
  int         got = 0;
  dp_pull_set_timeout (pull, 5000);
  while (got < FRAMES && dp_push_send_cf32 (push, x, 1, 1.0, 0.0) == DP_OK
         && dp_pull_recv (pull, &w->msg[got], &hdr) == DP_OK)
    got++;
  DP_CHECK (got == FRAMES);
  w->n = got;
  (void)destroy_when_full (&r, w, pull, 1);
  for (int i = 0; i < got; i++)
    dp_msg_free (w->msg[i]);
  free (w);
  relay_stop (&r);
  DP_CHECK (dp_ctx_delete_stream (push) == DP_OK);
  dp_push_destroy (push);
  return 0;
}

/* A Pub whose sends do: `n` of them, or for 0 until one is blocked. */
static int
pub_case (int n)
{
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  work_t *w = calloc (1, sizeof *w);
  DP_REQUIRE (w != NULL);
  w->pub = dp_pub_create (relay_endpoint (&r, dp_nats_endpoint ("stalledpub")),
                          DP_CF32);
  DP_REQUIRE (w->pub != NULL);
  w->n           = n ? n : 100000;
  const int done = destroy_when_full (&r, w, w->pub, n == 0);
  free (w);
  relay_stop (&r);
  return done;
}

/* A program that ends while a close it gave up on is still blocked. This
   binary runs itself, so that the end is a real one: main returns, and
   nats.c's own cleanup runs at exit. */
static int
exit_child (int n)
{
  static float _Complex x[SAMPLES];
  static relay_t r;
  if (relay_start (&r) != 0)
    return 2;
  dp_pub_t *pub = dp_pub_create (
      relay_endpoint (&r, dp_nats_endpoint ("stalledexit")), DP_CF32);
  if (!pub)
    return 3;
  relay_stall (&r);
  for (int i = 0; i < n; i++)
    {
      if (dp_pub_send_cf32 (pub, x, SAMPLES, 1.0, 0.0) != DP_OK)
        return 4;
      dp_thread_sleep_us (2000);
    }
  dp_thread_sleep_us (50000);
  return dp_pub_destroy (pub) == DP_ERR_TIMEOUT ? 0 : 5;
}

static int
exit_case (const char *self, int n)
{
  char arg[16];
  snprintf (arg, sizeof arg, "%d", n);
  const pid_t pid = fork ();
  DP_REQUIRE (pid >= 0);
  if (pid == 0)
    {
      execl (self, self, "--exit-while-blocked", arg, (char *)NULL);
      _exit (127);
    }
  int status = 0, ms = 0;
  while (waitpid (pid, &status, WNOHANG) == 0)
    {
      if (ms++ >= 2 * DESTROY_LIMIT_MS)
        {
          kill (pid, SIGKILL);
          waitpid (pid, &status, 0);
          break;
        }
      dp_thread_sleep_us (1000);
    }
  printf ("   the child's wait status is 0x%x\n", (unsigned)status);
  DP_CHECK_MSG (WIFEXITED (status) && WEXITSTATUS (status) == 0,
                "the program ended by itself, and cleanly");
  return 0;
}

/* ------------------------------------------------------------------
 * A Pub's frames while the server freezes, reads again and hangs up.
 *
 * A send writes nats.c's own buffer out itself when it is full
 * (stream_nats.c, nats_put()), beside nats.c's flusher, its reconnect
 * and, here, a second thread that flushes. Every sample of a frame says which
 * frame it is, so one that is torn, there twice or out of place is seen.
 * ------------------------------------------------------------------ */
#define FRAME_MAX 10000

/* Under nats.c's 32 KiB buffer, about it, and over it. */
static size_t
frame_size (int id)
{
  static const size_t sizes[] = { 64, 1024, 2048, 4095, FRAME_MAX };
  return sizes[id % 5];
}

typedef struct
{
  dp_pub_t  *pub;
  int        n;           /* frames to send                     */
  int        stopped;     /* the one a stop left out, or -1     */
  int        refused;     /* sends that answered anything else  */
  char      *was_refused; /* and which they were */
  uint32_t   gap_us;      /* between two sends                  */
  atomic_int done;        /* sends that have returned           */
  atomic_int ended;
} sender_t;

DP_THREAD_FN (sender_main, arg)
{
  sender_t *f = (sender_t *)arg;
  static float _Complex x[FRAME_MAX];
  for (int id = 0; id < f->n; id++)
    {
      const size_t len = frame_size (id);
      for (size_t i = 0; i < len; i++)
        x[i] = (float)id;
      const int rc = dp_pub_send_cf32 (f->pub, x, len, 1.0, 0.0);
      if (rc == DP_ERR_INTERRUPTED && f->stopped < 0)
        {
          f->stopped = id;
          dp_resume ();
        }
      else if (rc != DP_OK)
        {
          f->refused++;
          f->was_refused[id] = 1;
        }
      atomic_store (&f->done, id + 1);
      if (f->gap_us)
        dp_thread_sleep_us (f->gap_us);
    }
  atomic_store (&f->ended, 1);
  DP_THREAD_RETURN;
}

DP_THREAD_FN (flush_main, arg)
{
  sender_t *f = (sender_t *)arg;
  while (!atomic_load (&f->ended))
    {
      const int rc = dp_pub_flush (f->pub, 5);
      if (rc != DP_OK)
        dp_thread_sleep_us (1000);
      dp_thread_sleep_us (3000);
    }
  DP_THREAD_RETURN;
}

typedef enum
{
  FREEZE, /* and read again, over and over            */
  STOP,   /* freeze, end the blocked send, read again */
  HANG_UP /* close the connection, over and over      */
} trouble_t;

/* Send a frame of `id` until one arrives, for as long as a slow machine may
   take to connect again. */
static int
arrives (dp_pub_t *pub, dp_sub_t *sub, int id)
{
  const float _Complex x[1] = { (float)id };
  const uint64_t until      = dp_mono_ns () + 60000000000ull;
  while (dp_mono_ns () < until)
    {
      dp_msg_t   *m = NULL;
      dp_header_t h;
      const int   rc = dp_pub_send_cf32 (pub, x, 1, 1.0, 0.0);
      while (dp_sub_recv (sub, &m, &h) == DP_OK)
        {
          const float _Complex *y = dp_msg_data (m);
          const int it = dp_msg_num_samples (m) == 1 && y[0] == x[0];
          dp_msg_free (m);
          if (it)
            return 1;
        }
      if (rc != DP_OK)
        dp_thread_sleep_us (1000);
    }
  return 0;
}

/* Send `n` frames through the relay while it makes `trouble`, and compare
   what arrives. */
static int
frames_case (trouble_t trouble, int n)
{
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  const char *ep  = dp_nats_endpoint ("frames");
  dp_sub_t   *sub = dp_sub_create (ep);
  sender_t    f   = { 0 };
  f.n             = n;
  f.stopped       = -1;
  /* While it reconnects nats.c holds 8 MiB and refuses the rest: a frame a
     millisecond is 28 MB/s, and it is back in 0.1 to 0.2 s. */
  f.gap_us      = trouble == HANG_UP ? 1000 : 0;
  f.pub         = dp_pub_create (relay_endpoint (&r, ep), DP_CF32);
  char *seen    = calloc ((size_t)n, 1);
  f.was_refused = calloc ((size_t)n, 1);
  DP_REQUIRE (sub && f.pub && seen && f.was_refused);
  dp_nats_settle ();
  dp_sub_set_timeout (sub, 20);

  dp_thread_t sender, flusher;
  if (trouble == STOP)
    relay_stall (&r);
  DP_REQUIRE (dp_thread_create (&sender, sender_main, &f) == 0);
  DP_REQUIRE (dp_thread_create (&flusher, flush_main, &f) == 0);
  if (trouble == STOP)
    {
      /* Pressed before a send is blocked, the stop would be nobody's, and end
         every receive of this program. */
      DP_CHECK_MSG (work_blocked (&f.done, &f.ended), "a send is blocked");
      const int sent = atomic_load (&f.done);
      dp_interrupt ();
      while (atomic_load (&f.done) == sent)
        dp_thread_sleep_us (1000);
      dp_thread_sleep_us (BLOCKED_MS * 1000);
      atomic_store (&r.stalled, 0);
    }

  int      last = -1, torn = 0, misplaced = 0, troubles = 0;
  uint64_t since = dp_mono_ns (), next = since;
  /* Until all are sent and nothing has come for BLOCKED_MS. */
  while (!atomic_load (&f.ended)
         || dp_mono_ns () - since < BLOCKED_MS * 1000000ull)
    {
      if (atomic_load (&f.ended))
        atomic_store (&r.stalled, 0);
      else if (trouble != STOP && dp_mono_ns () > next)
        {
          troubles++;
          if (trouble == FREEZE)
            atomic_store (&r.stalled, !atomic_load (&r.stalled));
          else
            atomic_store (&r.drop, 1);
          next = dp_mono_ns () + (trouble == FREEZE ? 20 : 500) * 1000000ull;
        }
      dp_msg_t   *m = NULL;
      dp_header_t h;
      if (dp_sub_recv (sub, &m, &h) != DP_OK)
        continue;
      since                       = dp_mono_ns ();
      const float _Complex *x     = dp_msg_data (m);
      const size_t          k     = dp_msg_num_samples (m);
      const int             id    = k ? (int)crealf (x[0]) : -1;
      int                   whole = id >= 0 && id < n && k == frame_size (id);
      for (size_t i = 0; whole && i < k; i++)
        whole = x[i] == x[0];
      if (whole)
        {
          misplaced += id <= last;
          last     = id;
          seen[id] = 1;
        }
      torn += !whole;
      dp_msg_free (m);
    }
  dp_thread_join (sender);
  dp_thread_join (flusher);
  int missing = 0, came = 0;
  for (int i = 0; i < n; i++)
    {
      missing += !seen[i] && i != f.stopped;
      came += seen[i] && f.was_refused[i];
    }
  printf ("   %d frames, trouble %d times: %d torn, %d out of place, %d "
          "missing, %d refused (%d of them arrived), stopped: %d\n",
          n, troubles, torn, misplaced, missing, f.refused, came, f.stopped);
  DP_CHECK_MSG (torn == 0, "every frame is whole");
  DP_CHECK_MSG (misplaced == 0, "in order, and none twice");
  /* A send that meets the closed socket first is refused, and so is one that
     a slow reconnect leaves no room for: how many is up to the machine. */
  if (trouble != HANG_UP)
    DP_CHECK (f.refused == 0);
  if (trouble != STOP)
    DP_CHECK (troubles > 3 && f.stopped < 0);
  else
    DP_CHECK_MSG (f.stopped > 0 && !seen[f.stopped],
                  "the send that was stopped left its whole frame out");
  if (trouble != HANG_UP)
    DP_CHECK_MSG (missing == 0, "and all of them");
  else /* what the socket held when it closed is gone: no copy is kept */
    DP_CHECK_MSG (arrives (f.pub, sub, n), "sending works again after it");
  dp_pub_destroy (f.pub);
  dp_sub_destroy (sub);
  relay_stop (&r);
  free (seen);
  free (f.was_refused);
  return 0;
}

/* With a stop pending, a program delivers its last frames to a server that
   does not read. The first call to wait gives up after a close's second, and
   what follows adds no second of its own.

   Sabotage: nats_grace() without `gave_up`, or with no end. */
static int
stop_pending_case (void)
{
  static float _Complex x[SAMPLES];
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  dp_pub_t *pub = dp_pub_create (
      relay_endpoint (&r, dp_nats_endpoint ("stoppending")), DP_CF32);
  DP_REQUIRE (pub != NULL);
  relay_stall (&r);
  dp_interrupt ();
  const uint64_t t0 = dp_mono_ns ();
  int            rc = DP_OK;
  while (rc == DP_OK && dp_mono_ns () - t0 < 5000000000ull)
    rc = dp_pub_send_cf32 (pub, x, SAMPLES, 1.0, 0.0);
  const uint64_t t1 = dp_mono_ns ();
  DP_CHECK (rc == DP_ERR_INTERRUPTED);
  DP_CHECK (dp_pub_send_eos (pub) == DP_ERR_INTERRUPTED);
  DP_CHECK (dp_pub_flush (pub, 5000) == DP_ERR_INTERRUPTED);
  DP_CHECK (dp_stream_drain (pub, 5000) == DP_ERR_INTERRUPTED);
  (void)dp_pub_destroy (pub);
  const int first = (int)((t1 - t0) / 1000000u);
  const int rest  = (int)((dp_mono_ns () - t1) / 1000000u);
  printf ("   the first call gave up after %d ms, the other four took %d ms\n",
          first, rest);
  DP_CHECK_MSG (first >= 1000, "the last frames get a second");
  DP_CHECK_MSG (first + rest < 2500, "and the program ends");
  dp_resume ();
  relay_stop (&r);
  return 0;
}

typedef enum
{
  ARRIVES,  /* the link is slow: the close waits for all of it */
  STOPPED,  /* ... and a stop ends that wait                   */
  PENDING,  /* ... and a stop was there before it              */
  BROKEN,   /* ... and breaks while it waits                   */
  BEFORE,   /* ... or has broken and come back before it       */
  FLUSHED,  /* ... and a flush after that is the first to ask  */
  IDLE,     /* it broke with nothing on its way, then a send   */
  DRAINED,  /* ... and breaks while a drain waits              */
  SILENT,   /* the server stops reading                        */
  CONFIRMED /* ... after a flush: nothing is left to ask for   */
} closing_t;

/* A Pub that sends and closes, with no flush or drain in between: what it sent
   arrives, for as long as that takes, or the close says that it may not have.

   Sabotage: nats_close() that does not ask, that counts from its beginning,
   that takes a growing backlog for a moving one, that does not look at the
   stop, asks with nothing sent, or overlooks a break; a drain that only waits
   for the connection to close; a flush that takes the answer after a break for
   one to what was sent before it, or that counts a break with nothing sent. */
static int
closing_case (closing_t how)
{
  static float _Complex x[SAMPLES];
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  const char *ep  = dp_nats_endpoint ("closing");
  dp_sub_t   *sub = dp_sub_create (ep);
  dp_pub_t   *pub = dp_pub_create (relay_endpoint (&r, ep), DP_CF32);
  DP_REQUIRE (sub != NULL && pub != NULL);
  dp_nats_settle ();
  const int n    = 6; /* 96 KiB: 2.9 s at 30 ms a KiB */
  const int fast = how == SILENT || how == CONFIRMED || how == IDLE;
  atomic_store (&r.slow, fast ? 0 : 30000);
  if (how == SILENT)
    relay_stall (&r);
  if (how == IDLE)
    {
      DP_CHECK (dp_pub_send_cf32 (pub, x, SAMPLES, 1.0, 0.0) == DP_OK);
      DP_CHECK (dp_pub_flush (pub, 5000) == DP_OK);
      atomic_store (&r.drop, 1);
      dp_thread_sleep_us (1000000);
    }
  int sent = 0;
  /* Two fit the socket, so that nats.c itself has nothing left to write. */
  for (int i = 0; i < (how == SILENT || how == DRAINED ? 2 : n); i++)
    sent += dp_pub_send_cf32 (pub, x, SAMPLES, 1.0, 0.0) == DP_OK;
  if (how == CONFIRMED)
    {
      DP_CHECK (dp_pub_flush (pub, 5000) == DP_OK);
      relay_stall (&r);
    }
  if (how == BEFORE || how == FLUSHED)
    {
      atomic_store (&r.drop, 1);
      dp_thread_sleep_us (1000000); /* it is back in 0.1 to 0.2 s */
    }
  if (how == FLUSHED)
    DP_CHECK (dp_pub_flush (pub, 5000) == DP_ERR_SEND);
  if (how == IDLE)
    DP_CHECK (dp_pub_flush (pub, 5000) == DP_OK);
  if (how == PENDING)
    dp_interrupt ();
  destroy_t      d  = { pub, DP_ERR_INVALID, 0, how == DRAINED };
  const uint64_t t0 = dp_mono_ns ();
  dp_thread_t    closer;
  DP_REQUIRE (dp_thread_create (&closer, destroy_main, &d) == 0);
  dp_thread_sleep_us (300000);
  if (how == STOPPED)
    dp_interrupt ();
  if (how == BROKEN || how == DRAINED)
    atomic_store (&r.drop, 1);
  dp_thread_join (closer);
  const int ms = (int)((dp_mono_ns () - t0) / 1000000u);
  dp_resume ();
  atomic_store (&r.stalled, 0);

  int         came = 0;
  dp_msg_t   *m    = NULL;
  dp_header_t h;
  dp_sub_set_timeout (sub, 500);
  while (dp_sub_recv (sub, &m, &h) == DP_OK)
    {
      came++;
      dp_msg_free (m);
    }
  printf ("   %d sent, closed after %d ms: %s; %d arrived\n", sent, ms,
          dp_strerror (d.rc), came);
  switch (how)
    {
    case ARRIVES:
      DP_CHECK_MSG (ms > 1000, "the link was slower than the limit");
      DP_CHECK (d.rc == DP_OK && came == n);
      break;
    case STOPPED:
      DP_CHECK (d.rc == DP_ERR_INTERRUPTED && ms < 1000);
      break;
    case PENDING: /* one second for the whole connection */
      DP_CHECK (d.rc == DP_ERR_TIMEOUT && ms < 1500);
      break;
    case BROKEN:
    case BEFORE:
    case SILENT:
      DP_CHECK (d.rc == DP_ERR_TIMEOUT && ms < DESTROY_LIMIT_MS);
      break;
    case DRAINED:
      DP_CHECK (d.rc != DP_OK);
      (void)dp_pub_destroy (pub);
      break;
    case FLUSHED: /* it has been said, and nothing was sent since */
      DP_CHECK (d.rc == DP_OK && came < n);
      break;
    case IDLE:
      DP_CHECK (d.rc == DP_OK && came == n + 1);
      break;
    case CONFIRMED:
      DP_CHECK (d.rc == DP_OK && came == n);
      break;
    }
  dp_sub_destroy (sub);
  relay_stop (&r);
  return 0;
}

/* A flush that gets no answer changes nothing: what was sent before it is
   still unconfirmed, and so lost by a break that follows, and where nothing
   was sent nothing is. Sabotage: a flush that fails marks something as sent,
   or one that forgets what it asked about. */
static int
unanswered_case (int sent)
{
  static float _Complex x[SAMPLES];
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  dp_pub_t *pub = dp_pub_create (
      relay_endpoint (&r, dp_nats_endpoint ("unanswered")), DP_CF32);
  DP_REQUIRE (pub != NULL);
  relay_stall (&r);
  if (sent)
    DP_CHECK (dp_pub_send_cf32 (pub, x, SAMPLES, 1.0, 0.0) == DP_OK);
  DP_CHECK (dp_pub_flush (pub, 300) == DP_ERR_TIMEOUT);
  atomic_store (&r.stalled, 0);
  atomic_store (&r.drop, 1);
  dp_thread_sleep_us (1000000);
  const int rc = dp_pub_flush (pub, 5000);
  printf ("   after the break: %s\n", dp_strerror (rc));
  DP_CHECK (rc == (sent ? DP_ERR_SEND : DP_OK));
  DP_CHECK (dp_pub_destroy (pub) == DP_OK);
  relay_stop (&r);
  return 0;
}

/* Closed while another thread sends over a slow link, as fast as it can. The
   close returns at once, that thread's send ends, and it, the last to let go,
   waits for what had been sent: no more is added, and all of it arrives. */
static int
busy_case (void)
{
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  const char *ep  = dp_nats_endpoint ("busy");
  dp_sub_t   *sub = dp_sub_create (ep);
  dp_pub_t   *pub = dp_pub_create (relay_endpoint (&r, ep), DP_CF32);
  DP_REQUIRE (sub != NULL && pub != NULL);
  dp_nats_settle ();
  atomic_store (&r.slow, 1000); /* 16 ms a frame, which it sends in 2 */
  work_t w = { .pub = pub, .n = 1000000 };
  DP_REQUIRE (dp_ctx_retain (pub) == DP_OK);
  dp_thread_t worker;
  DP_REQUIRE (dp_thread_create (&worker, work_main, &w) == 0);
  dp_thread_sleep_us (300000);
  const int      sent = atomic_load (&w.done);
  const uint64_t t0   = dp_mono_ns ();
  const int      rc   = dp_pub_destroy (pub);
  const int      ms   = (int)((dp_mono_ns () - t0) / 1000000u);
  dp_thread_join (worker);
  const int   all  = (int)((dp_mono_ns () - t0) / 1000000u);
  int         came = 0;
  dp_msg_t   *m    = NULL;
  dp_header_t h;
  dp_sub_set_timeout (sub, 500);
  while (dp_sub_recv (sub, &m, &h) == DP_OK)
    {
      came++;
      dp_msg_free (m);
    }
  const int done = atomic_load (&w.done);
  printf ("   %d sent, closed in %d ms: %s; %d sent in all, the sender ended "
          "after %d ms: %s; %d arrived\n",
          sent, ms, dp_strerror (rc), done, all, dp_strerror (w.rc), came);
  DP_CHECK (rc == DP_OK && ms < 1000);
  DP_CHECK (w.rc == DP_ERR_CLOSED && done <= sent + 2);
  DP_CHECK_MSG (came >= done, "what was sent arrived");
  dp_sub_destroy (sub);
  relay_stop (&r);
  return 0;
}

/* The server is gone, and the sends go on until the buffer is full: the
   answer says so in words a user can act on. */
static int
gone_case (void)
{
  static float _Complex x[SAMPLES];
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  dp_pub_t *pub = dp_pub_create (
      relay_endpoint (&r, dp_nats_endpoint ("gone")), DP_CF32);
  DP_REQUIRE (pub != NULL);
  relay_stop (&r);
  int rc = DP_OK;
  for (int i = 0; i < 100000 && rc == DP_OK; i++)
    rc = dp_pub_send_cf32 (pub, x, SAMPLES, 1.0, 0.0);
  printf ("   %s: %s\n", dp_strerror (rc), dp_ctx_last_error (pub));
  DP_CHECK (rc == DP_ERR_SEND);
  DP_CHECK (strstr (dp_ctx_last_error (pub), "is gone") != NULL);
  DP_CHECK (strstr (dp_ctx_last_error (pub), "start it again") != NULL);
  (void)dp_pub_destroy (pub);
  return 0;
}

typedef enum
{
  PUB,
  PUSH,
  REQ,
  REP
} sends_t;

DP_THREAD_FN (kill_main, arg)
{
  dp_thread_sleep_us (20000);
  relay_stop ((relay_t *)arg);
  DP_THREAD_RETURN;
}

/* The server dies under each kind of sender, and the send that fails says so,
   also when what ran out is the wait for the server's answer. Frozen, but with
   the connection up, it is still a timeout.

   Sabotage: nats_is_gone() without NATS_TIMEOUT -> PUSH red; answering 1 to it
   without asking the connection -> the frozen one red. */
static int
dies_case (sends_t who, int frozen)
{
  static const char *const names[] = { "PUB", "PUSH", "REQ", "REP" };
  static float _Complex x[SAMPLES];
  char        b[64] = { 0 };
  relay_t     r;
  dp_thread_t killer;
  dp_msg_t   *m = NULL;
  size_t      n = 0;
  DP_REQUIRE (relay_start (&r) == 0);
  /* The other end, and what deletes the PUSH's stream: past the relay. */
  const char *ep   = dp_nats_endpoint ("dies");
  dp_pub_t   *peer = who == PUB    ? dp_pub_create (ep, DP_CF32)
                     : who == PUSH ? dp_push_create (ep, DP_CF32)
                     : who == REQ  ? dp_rep_create (ep)
                                   : dp_req_create (ep);
  const char *via  = relay_endpoint (&r, ep);
  dp_pub_t   *ctx  = who == PUB    ? dp_pub_create (via, DP_CF32)
                     : who == PUSH ? dp_push_create (via, DP_CF32)
                     : who == REQ  ? dp_req_create (via)
                                   : dp_rep_create (via);
  DP_REQUIRE (peer != NULL && ctx != NULL);
  if (who == REQ)
    {
      dp_rep_set_timeout (peer, 200);
      dp_req_set_timeout (ctx, 200);
    }
  if (who == REP) /* it can only answer, so it has the request already */
    {
      dp_rep_set_timeout (ctx, 5000);
      DP_REQUIRE (dp_req_send (peer, b, sizeof b) == DP_OK);
      DP_REQUIRE (dp_rep_recv (ctx, &m, &n) == DP_OK);
      dp_msg_free (m);
    }
  if (frozen)
    relay_stall (&r);
  else
    DP_REQUIRE (dp_thread_create (&killer, kill_main, &r) == 0);
  if (who == REP)
    dp_thread_join (killer);

  int            rc = DP_OK;
  const uint64_t t0 = dp_mono_ns ();
  while (rc == DP_OK && dp_mono_ns () - t0 < 30000000000ull)
    {
      if (who == PUB)
        rc = dp_pub_send_cf32 (ctx, x, SAMPLES, 1.0, 0.0);
      else if (who == PUSH)
        rc = dp_push_send_cf32 (ctx, x, 64, 1.0, 0.0);
      else if (who == REP)
        rc = dp_rep_send (ctx, b, sizeof b);
      else if ((rc = dp_req_send (ctx, b, sizeof b)) == DP_OK
               && dp_rep_recv (peer, &m, &n) == DP_OK)
        {
          dp_msg_free (m);
          if (dp_rep_send (peer, b, sizeof b) == DP_OK
              && dp_req_recv (ctx, &m, &n) == DP_OK)
            dp_msg_free (m);
        }
    }
  const char *text = dp_ctx_last_error (ctx);
  printf ("   %s, %d ms: %s: %s\n", names[who],
          (int)((dp_mono_ns () - t0) / 1000000u), dp_strerror (rc), text);
  DP_CHECK (rc != DP_OK);
  DP_CHECK ((strstr (text, "is gone") != NULL) == !frozen);
  DP_CHECK ((strstr (text, "does not answer") != NULL) == frozen);
  if (frozen)
    {
      atomic_store (&r.stalled, 0);
      relay_stop (&r);
    }
  else if (who != REP)
    dp_thread_join (killer);
  (void)dp_pub_destroy (ctx);
  if (who == PUSH)
    DP_CHECK (dp_ctx_delete_stream (peer) == DP_OK);
  (void)dp_pub_destroy (peer);
  return 0;
}

DP_THREAD_FN (press_main, arg)
{
  (void)arg;
  dp_thread_sleep_us (1000000);
  dp_stream_interrupt ();
  DP_THREAD_RETURN;
}

/* The server dies under a receive that waits for a Replier to start, or hangs:
   an error, and not a reason to go on waiting. With a limit, the limit ends
   it, and an interrupt ends it at any time.

   Sabotage: a request that counts as read by the server without
   nats_ask_sure() -> both waits go on, and the one without a limit never
   returns. */
static int
dies_while_nobody_replies_case (int limit_ms, int interrupt, int hangs)
{
  relay_t     r;
  dp_thread_t killer, press;
  dp_msg_t   *m = NULL;
  size_t      n = 0;
  DP_REQUIRE (relay_start (&r) == 0);
  dp_req_t *req = dp_req_create (relay_endpoint (&r, dp_nats_endpoint ("no")));
  DP_REQUIRE (req != NULL);
  dp_req_set_timeout (req, limit_ms);
  DP_REQUIRE (dp_req_send (req, "ping", 5) == DP_OK);
  if (hangs)
    relay_stall (&r);
  else
    DP_REQUIRE (dp_thread_create (&killer, kill_main, &r) == 0);
  if (interrupt)
    DP_REQUIRE (dp_thread_create (&press, press_main, NULL) == 0);
  const uint64_t t0 = dp_mono_ns ();
  const int      rc = dp_req_recv (req, &m, &n);
  const double   ms = (double)(dp_mono_ns () - t0) / 1e6;
  if (!hangs)
    dp_thread_join (killer);
  printf ("   limit %d ms: %.0f ms: %s: %s\n", limit_ms, ms, dp_strerror (rc),
          dp_ctx_last_error (req));
  if (interrupt)
    {
      dp_thread_join (press);
      dp_stream_resume ();
      DP_CHECK (rc == DP_ERR_INTERRUPTED);
      DP_CHECK (ms > 900.0 && ms < 3000.0);
      (void)dp_req_destroy (req);
      return 0;
    }
  DP_CHECK (rc == (limit_ms < 0 ? DP_ERR_RECV : DP_ERR_TIMEOUT));
  DP_CHECK (
      strstr (dp_ctx_last_error (req), hangs ? "does not answer" : "is gone")
      != NULL);
  DP_CHECK (ms < (limit_ms < 0 ? 15000.0 : limit_ms + 1000.0));
  if (hangs)
    {
      atomic_store (&r.stalled, 0);
      relay_stop (&r);
    }
  (void)dp_req_destroy (req);
  return 0;
}

/* One call on a REQ, on a thread of its own. */
typedef struct
{
  dp_req_t   *req;
  const char *say; /* send this, or NULL: receive */
  int         rc;
  double      ms;
  atomic_int  over;
  dp_thread_t thread;
} call_t;

DP_THREAD_FN (call_main, arg)
{
  call_t        *c  = (call_t *)arg;
  dp_msg_t      *m  = NULL;
  size_t         n  = 0;
  const uint64_t t0 = dp_mono_ns ();
  c->rc = c->say ? dp_req_send (c->req, c->say, strlen (c->say) + 1)
                 : dp_req_recv (c->req, &m, &n);
  c->ms = (double)(dp_mono_ns () - t0) / 1e6;
  if (m)
    dp_msg_free (m);
  atomic_store (&c->over, 1);
  DP_THREAD_RETURN;
}

static int
call_start (call_t *c, dp_req_t *req, const char *say)
{
  c->req = req;
  c->say = say;
  atomic_init (&c->over, 0);
  return dp_thread_create (&c->thread, call_main, c);
}

/* How often `rep` is asked for `what` until nothing has come for 400 ms, or
   -1 if it is asked for anything else. */
static int
times_asked (dp_rep_t *rep, const char *what)
{
  dp_msg_t *m = NULL;
  size_t    n = 0;
  int       k = 0;
  dp_rep_set_timeout (rep, 400);
  while (k >= 0 && dp_rep_recv (rep, &m, &n) == DP_OK)
    {
      k = strcmp ((const char *)dp_msg_data (m), what) ? -1 : k + 1;
      dp_msg_free (m);
    }
  return k;
}

/* A request is refused, and the refusal of its repeat is still on its way when
   the receive ends, by its limit or by an interrupt. A Replier starts and
   takes the next request. Then the refusal arrives: it is not that one's,
   which goes out once.

   Sabotage: nats_ask_heard() without the comparison of `to` -> red. */
static int
late_refusal_case (int interrupt)
{
  relay_t r;
  char    ep[160], via[200];
  DP_REQUIRE (relay_start (&r) == 0);
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("late"));
  (void)snprintf (via, sizeof via, "%s", relay_endpoint (&r, ep));
  dp_req_t *req = dp_req_create (via);
  DP_REQUIRE (req != NULL);
  DP_REQUIRE (dp_req_send (req, "first", 6) == DP_OK);
  dp_req_set_timeout (req, interrupt ? -1 : 300);
  atomic_store (&r.hold, 1);
  call_t c;
  DP_REQUIRE (call_start (&c, req, NULL) == 0);
  dp_thread_sleep_us (300000);
  if (interrupt)
    dp_stream_interrupt ();
  dp_thread_join (c.thread);
  dp_stream_resume ();
  DP_CHECK (c.rc == (interrupt ? DP_ERR_INTERRUPTED : DP_ERR_TIMEOUT));

  dp_rep_t *rep = dp_rep_create (ep);
  DP_REQUIRE (rep != NULL);
  DP_REQUIRE (call_start (&c, req, "second") == 0);
  dp_msg_t *m = NULL;
  size_t    n = 0;
  dp_rep_set_timeout (rep, 5000);
  DP_REQUIRE (dp_rep_recv (rep, &m, &n) == DP_OK);
  DP_CHECK (strcmp ((const char *)dp_msg_data (m), "second") == 0);
  dp_msg_free (m);
  atomic_store (&r.hold, 0);
  dp_thread_join (c.thread);
  DP_CHECK (c.rc == DP_OK);

  dp_req_set_timeout (req, 300);
  DP_CHECK (dp_req_recv (req, &m, &n) == DP_ERR_TIMEOUT);
  const int more = times_asked (rep, "second");
  printf ("   taken once, then %d times more\n", more);
  DP_CHECK_MSG (more == 0, "an older refusal does not send it again");
  /* And its answer is still taken for what it is. */
  DP_CHECK (dp_rep_send (rep, "yes", 4) == DP_OK);
  dp_req_set_timeout (req, 5000);
  DP_CHECK (dp_req_recv (req, &m, &n) == DP_OK);
  dp_msg_free (m);
  (void)dp_rep_destroy (rep);
  (void)dp_req_destroy (req);
  relay_stop (&r);
  return 0;
}

/* A send that is interrupted after its request went out has failed: the next
   one is no request behind it, though nobody replies.

   Sabotage: a send that failed gives nothing up -> red. */
static int
failed_send_case (void)
{
  relay_t r;
  char    ep[160], via[200];
  DP_REQUIRE (relay_start (&r) == 0);
  (void)snprintf (ep, sizeof ep, "%s", dp_nats_endpoint ("failed"));
  (void)snprintf (via, sizeof via, "%s", relay_endpoint (&r, ep));
  dp_req_t *req = dp_req_create (via);
  DP_REQUIRE (req != NULL);
  atomic_store (&r.hold, 1);
  call_t c;
  DP_REQUIRE (call_start (&c, req, "first") == 0);
  dp_thread_sleep_us (300000);
  dp_stream_interrupt ();
  dp_thread_join (c.thread);
  dp_stream_resume ();
  DP_CHECK (c.rc == DP_ERR_INTERRUPTED);
  atomic_store (&r.hold, 0);

  DP_CHECK (dp_req_send (req, "second", 7) == DP_OK);
  DP_CHECK (dp_req_send (req, "third", 6) == DP_ERR_NO_REPLIER);
  dp_rep_t *rep = dp_rep_create (ep);
  DP_REQUIRE (rep != NULL);
  dp_req_set_timeout (req, 5000);
  DP_REQUIRE (call_start (&c, req, NULL) == 0);
  DP_CHECK (times_asked (rep, "second") == 1);
  DP_CHECK (dp_rep_send (rep, "yes", 4) == DP_OK);
  dp_thread_join (c.thread);
  DP_CHECK (c.rc == DP_OK);
  (void)dp_rep_destroy (rep);
  (void)dp_req_destroy (req);
  relay_stop (&r);
  return 0;
}

/* The limit is the limit, also when the server is late to answer, and the
   reason is still that nobody replies. The best of a few tries, for a busy
   machine adds to any of them.

   Sabotage: nats_confirm() that waits `ms` after its first slice -> 100 ms
   over; nats_timed_out() by `ask_refused` -> the reason red. */
static int
limit_holds_case (void)
{
  relay_t r;
  char    via[200], says[240];
  double  over = 1e9;
  DP_REQUIRE (relay_start (&r) == 0);
  (void)snprintf (via, sizeof via, "%s",
                  relay_endpoint (&r, dp_nats_endpoint ("limit")));
  (void)snprintf (says, sizeof says, "nobody replies on %s", via);
  for (int i = 0; i < 5; i++)
    {
      dp_req_t *req = dp_req_create (via);
      DP_REQUIRE (req != NULL);
      DP_REQUIRE (dp_req_send (req, "ping", 5) == DP_OK);
      dp_req_set_timeout (req, 400);
      atomic_store (&r.hold, 1);
      call_t c;
      DP_REQUIRE (call_start (&c, req, NULL) == 0);
      dp_thread_join (c.thread);
      DP_CHECK (c.rc == DP_ERR_TIMEOUT);
      DP_CHECK_MSG (strcmp (dp_ctx_last_error (req), says) == 0,
                    dp_ctx_last_error (req));
      over = c.ms - 400.0 < over ? c.ms - 400.0 : over;
      atomic_store (&r.hold, 0);
      (void)dp_req_destroy (req);
      dp_thread_sleep_us (50000); /* the relay serves one client at a time */
    }
  printf ("   at best %.0f ms over\n", over);
  DP_CHECK (over < 50.0);
  relay_stop (&r);
  return 0;
}

/* A connection that drops and comes back while the repeat is out does not end
   the wait. */
static int
drop_case (void)
{
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  dp_req_t *req
      = dp_req_create (relay_endpoint (&r, dp_nats_endpoint ("drop")));
  DP_REQUIRE (req != NULL);
  DP_REQUIRE (dp_req_send (req, "ping", 5) == DP_OK);
  atomic_store (&r.hold, 1);
  call_t c;
  DP_REQUIRE (call_start (&c, req, NULL) == 0);
  dp_thread_sleep_us (300000);
  atomic_store (&r.drop, 1);
  while (!atomic_load (&r.gone))
    dp_thread_sleep_us (1000);
  atomic_store (&r.hold, 0);
  dp_thread_sleep_us (1000000);
  if (atomic_load (&c.over))
    printf ("   ended after %.0f ms: %s: %s\n", c.ms, dp_strerror (c.rc),
            dp_ctx_last_error (req));
  DP_CHECK_MSG (!atomic_load (&c.over), "it goes on waiting");
  dp_stream_interrupt ();
  dp_thread_join (c.thread);
  dp_stream_resume ();
  DP_CHECK (c.rc == DP_ERR_INTERRUPTED);
  (void)dp_req_destroy (req);
  relay_stop (&r);
  return 0;
}

/* Give up what `req` has sent, and if the server is `gone`, wait until the
   client knows. A send on a connection that breaks under it is an error, and
   does not wait: under load the client is often that late. */
static void
give_up (dp_req_t *req, int gone)
{
  dp_msg_t *m     = NULL;
  size_t    n     = 0;
  int       knows = 0;
  dp_req_set_timeout (req, 50);
  for (int i = 0; i < 200 && !knows; i++)
    {
      DP_CHECK (dp_req_recv (req, &m, &n) == DP_ERR_TIMEOUT);
      knows = !gone || strstr (dp_ctx_last_error (req), "is gone") != NULL;
    }
  DP_CHECK_MSG (knows, "the client knows that the server is gone");
}

/* A destroy on another thread ends a receive that waits for a Replier, and a
   send, while the server hangs or is gone.

   Sabotage: nats_wait_ends() without nats_is_closed() -> 10 s, red. */
static int
closed_under_case (int gone, int sends)
{
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  dp_req_t *req
      = dp_req_create (relay_endpoint (&r, dp_nats_endpoint ("under")));
  DP_REQUIRE (req != NULL);
  DP_REQUIRE (dp_req_send (req, "ping", 5) == DP_OK);
  if (gone)
    relay_stop (&r);
  if (sends) /* a second one goes out only if the first is given up */
    give_up (req, gone);
  if (!gone)
    relay_stall (&r);
  call_t c;
  DP_REQUIRE (call_start (&c, req, sends ? "pong" : NULL) == 0);
  dp_thread_sleep_us (400000);
  DP_CHECK_MSG (!atomic_load (&c.over), "it waits");
  const uint64_t t0 = dp_mono_ns ();
  (void)dp_req_destroy (req);
  dp_thread_join (c.thread);
  const double ms = (double)(dp_mono_ns () - t0) / 1e6;
  printf ("   %s, server %s: closed after %.0f ms: %s\n",
          sends ? "send" : "receive", gone ? "gone" : "hangs", ms,
          dp_strerror (c.rc));
  DP_CHECK (c.rc == DP_ERR_CLOSED);
  DP_CHECK (ms < DESTROY_LIMIT_MS);
  if (!gone)
    {
      atomic_store (&r.stalled, 0);
      relay_stop (&r);
    }
  return 0;
}

#ifdef DP_TEST_WRAPS
/* The close's thread cannot be started: it is closed in the caller. */
static atomic_int refuse_thread;

int __real_pthread_create (pthread_t *t, const pthread_attr_t *a,
                           void *(*fn) (void *), void         *arg);
int __wrap_pthread_create (pthread_t *t, const pthread_attr_t *a,
                           void *(*fn) (void *), void         *arg);
int
__wrap_pthread_create (pthread_t *t, const pthread_attr_t *a,
                       void *(*fn) (void *), void         *arg)
{
  if (atomic_exchange (&refuse_thread, 0))
    return EAGAIN;
  return __real_pthread_create (t, a, fn, arg);
}

static int
no_thread_case (void)
{
  relay_t r;
  DP_REQUIRE (relay_start (&r) == 0);
  dp_pub_t *pub = dp_pub_create (
      relay_endpoint (&r, dp_nats_endpoint ("nothread")), DP_CF32);
  DP_REQUIRE (pub != NULL);
  atomic_store (&refuse_thread, 1);
  DP_CHECK (dp_pub_destroy (pub) == DP_OK);
  DP_CHECK_MSG (!atomic_load (&refuse_thread), "a thread was refused");
  DP_CHECK_MSG (relay_client_leaves (&r), "the connection closed");
  relay_stop (&r);
  return 0;
}

/* How often the calling thread has written to a socket. */
static _Thread_local int writes;

/* The calling thread's writes fail, as those to a server that has died. */
static _Thread_local int broken;

ssize_t __real_send (int fd, const void *buf, size_t n, int flags);
ssize_t __wrap_send (int fd, const void *buf, size_t n, int flags);
ssize_t
__wrap_send (int fd, const void *buf, size_t n, int flags)
{
  writes++;
  if (broken)
    {
      errno = EPIPE;
      return -1;
    }
  return __real_send (fd, buf, n, flags);
}

/* The server has just died, and a send is the first to find out: nats.c does
   not know it yet, and reports the socket's error. */
static int
first_to_know_case (void)
{
  static float _Complex x[SAMPLES];
  dp_pub_t *pub = dp_pub_create (dp_nats_endpoint ("firsttoknow"), DP_CF32);
  DP_REQUIRE (pub != NULL);
  int rc = DP_OK;
  broken = 1;
  /* The first ones fit nats.c's buffer, and write nothing. */
  for (int i = 0; i < 100000 && rc == DP_OK; i++)
    rc = dp_pub_send_cf32 (pub, x, SAMPLES, 1.0, 0.0);
  broken = 0;
  printf ("   %s: %s\n", dp_strerror (rc), dp_ctx_last_error (pub));
  DP_CHECK (rc == DP_ERR_SEND);
  DP_CHECK (strstr (dp_ctx_last_error (pub), "is gone") != NULL);
  DP_CHECK (strstr (dp_ctx_last_error (pub), "start it again") != NULL);
  (void)dp_pub_destroy (pub);
  return 0;
}

/* The PING that asks whether a request has arrived cannot be written. nats.c
   takes that for an answer: the send said that the server had the request. */
static int
unasked_case (void)
{
  dp_req_t *req = dp_req_create (dp_nats_endpoint ("unasked"));
  DP_REQUIRE (req != NULL);
  broken       = 1;
  const int rc = dp_req_send (req, "ping", 5);
  broken       = 0;
  printf ("   %s: %s\n", dp_strerror (rc), dp_ctx_last_error (req));
  DP_CHECK (rc == DP_ERR_SEND);
  (void)dp_req_destroy (req);
  return 0;
}

/* A request, and a reply, leave with the PING that asks whether they have
   arrived: a large one too, where the kernel has nothing else to send. A
   second write wakes the server a second time, which made a round trip a fifth
   longer. */
static int
one_write_case (size_t size)
{
  static char b[8192];
  const char *ep   = dp_nats_endpoint ("onewrite");
  dp_rep_t   *rep  = dp_rep_create (ep);
  dp_req_t   *req  = dp_req_create (ep);
  int         most = 0;
  DP_REQUIRE (rep != NULL && req != NULL);
  dp_rep_set_timeout (rep, 5000);
  dp_req_set_timeout (req, 5000);
  for (int i = 0; i < 100; i++)
    {
      dp_msg_t *m = NULL;
      size_t    n = 0;
      if (i == 1)
        most = 0; /* what the creates sent may not be confirmed before */
      writes = 0;
      DP_REQUIRE (dp_req_send (req, b, size) == DP_OK);
      most = writes > most ? writes : most;
      DP_REQUIRE (dp_rep_recv (rep, &m, &n) == DP_OK);
      dp_msg_free (m);
      writes = 0;
      DP_REQUIRE (dp_rep_send (rep, b, size) == DP_OK);
      most = writes > most ? writes : most;
      DP_REQUIRE (dp_req_recv (req, &m, &n) == DP_OK);
      dp_msg_free (m);
    }
  printf ("   at most %d write(s) for a message of %zu bytes\n", most, size);
  DP_CHECK (most == 1);
  dp_req_destroy (req);
  dp_rep_destroy (rep);
  return 0;
}
#endif
#endif

int
main (int argc, char **argv)
{
#ifdef _WIN32
  (void)argc;
  (void)argv;
  printf ("SKIP: the relay that stalls is written for POSIX sockets\n");
  return DP_NATS_SKIP;
#else
  (void)signal (SIGPIPE, SIG_IGN);
  if (argc == 3 && strcmp (argv[1], "--exit-while-blocked") == 0)
    return exit_child (atoi (argv[2]));
  if (!dp_nats_broker_reachable ())
    {
      printf ("SKIP: no nats-server on 127.0.0.1:4222 (run `nats-server "
              "-js`)\n");
      return DP_NATS_SKIP;
    }
  printf ("\n-- PULL: destroyed with an ack blocked on a full socket --\n");
  (void)pull_case ();
  printf ("\n-- PUB: destroyed with a send blocked on a full socket --\n");
  const int sends = pub_case (0);
  printf ("\n-- PUB: destroyed with the socket full, no send in flight --\n");
  if (sends > 0)
    {
      (void)pub_case (sends);
      printf ("\n-- PUB: the program ends with that close still blocked --\n");
      (void)exit_case (argv[0], sends);
    }
  printf ("\n-- PUB: frames while the server freezes and reads again --\n");
  (void)frames_case (FREEZE, 1500);
  printf ("\n-- PUB: a stop ends a send that is blocked --\n");
  (void)frames_case (STOP, 1500);
  printf ("\n-- PUB: frames while the server hangs up --\n");
  (void)frames_case (HANG_UP, 3000);
  printf ("-- a stop is pending, and the server does not read\n");
  (void)stop_pending_case ();
  printf ("-- the server is gone\n");
  (void)gone_case ();
  printf ("-- the server dies under a sender, and freezes under one\n");
  for (int who = PUB; who <= REP; who++)
    (void)dies_case ((sends_t)who, 0);
  (void)dies_case (PUSH, 1);
  printf ("-- the server dies under a receive that nobody replies to\n");
  (void)dies_while_nobody_replies_case (-1, 0, 0);
  (void)dies_while_nobody_replies_case (1000, 0, 0);
  (void)dies_while_nobody_replies_case (-1, 1, 0);
  (void)dies_while_nobody_replies_case (-1, 0, 1);
  printf ("-- a refusal that comes after the next request\n");
  (void)late_refusal_case (0);
  (void)late_refusal_case (1);
  printf ("-- a request after one whose send failed\n");
  (void)failed_send_case ();
  printf ("-- a limit, and the server is late to answer\n");
  (void)limit_holds_case ();
  printf ("-- the connection drops under a receive that nobody replies to\n");
  (void)drop_case ();
  printf ("-- a destroy under a receive and a send, without the server\n");
  for (int k = 0; k < 4; k++)
    (void)closed_under_case (k & 1, k >> 1);
  printf ("\n-- PUB: a close sees to what was sent --\n");
  for (int k = ARRIVES; k <= CONFIRMED; k++)
    (void)closing_case ((closing_t)k);
  (void)busy_case ();
  printf ("\n-- PUB: a flush with no answer, then a break --\n");
  (void)unanswered_case (0);
  (void)unanswered_case (1);
#ifdef DP_TEST_WRAPS
  printf ("\n-- PUB: destroyed when no thread can be started --\n");
  (void)no_thread_case ();
  printf ("\n-- PUB: a send is the first to meet the dead server --\n");
  (void)first_to_know_case ();
  printf ("\n-- REQ: the PING behind a request cannot be written --\n");
  (void)unasked_case ();
  printf ("\n-- REQ, REP: a message and its PING in one write --\n");
  (void)one_write_case (64);
  (void)one_write_case (8192);
#endif
  printf ("\n");
  DP_TEST_END ("test_stream_nats_stalled");
#endif
}
