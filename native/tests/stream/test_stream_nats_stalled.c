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
 * later, after its context was freed. Run it under `make test-asan` and `make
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
  atomic_int  stop;
  dp_thread_t thread;
} relay_t;

static int
relay_pass (int from, int to)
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
          struct pollfd p[2]    = { { broker, POLLIN, 0 },
                                    { stalled ? -1 : client, POLLIN, 0 } };
          atomic_store (&r->parked, stalled);
          if (poll (p, 2, 20) <= 0)
            continue;
          if (p[0].revents)
            open = relay_pass (broker, client);
          if (open && p[1].revents)
            open = relay_pass (client, broker);
        }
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
  atomic_init (&r->stop, 0);
  r->listener           = socket (AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in at = { 0 };
  at.sin_family         = AF_INET;
  at.sin_addr.s_addr    = htonl (INADDR_LOOPBACK);
  socklen_t len         = sizeof at;
  /* Small segments and a small window: the kernel sizes the client's send
     buffer from the first, and over loopback it would hold megabytes. */
  const int window = 4096, segment = 536;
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

/* Until the work has ended (0), or has stood still for BLOCKED_MS (1). */
static int
work_blocked (work_t *w)
{
  int      last  = -1;
  uint64_t since = dp_mono_ns ();
  while (!atomic_load (&w->ended))
    {
      const int now = atomic_load (&w->done);
      if (now != last)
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
} destroy_t;

DP_THREAD_FN (destroy_main, arg)
{
  destroy_t *d = (destroy_t *)arg;
  d->rc        = dp_pub_destroy (d->ctx);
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
  destroy_t   d = { ctx, DP_ERR_INVALID, 0 };
  atomic_init (&w->done, 0);
  atomic_init (&w->ended, 0);
  relay_stall (r);
  /* The sender calls again after the send it was blocked in, so it needs a
     hold of its own; an ack asks its message, which is the caller's. */
  if (w->pub && dp_ctx_retain (w->pub) != DP_OK)
    return -1;
  if (dp_thread_create (&worker, work_main, w) != 0)
    return -1;
  const int blocked = work_blocked (w);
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

/* A Pull whose acks fill the socket. */
static int
pull_case (void)
{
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

#ifdef DP_TEST_REFUSE_THREAD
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
#ifdef DP_TEST_REFUSE_THREAD
  printf ("\n-- PUB: destroyed when no thread can be started --\n");
  (void)no_thread_case ();
#endif
  printf ("\n");
  DP_TEST_END ("test_stream_nats_stalled");
#endif
}
