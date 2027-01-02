/**
 * @file stream_nats.c
 * @brief NATS transport for the streaming API (the nats_* hooks).
 *
 * Every endpoint uses the "nats://" scheme; stream_core.c's ctx_create()
 * calls straight into dp__nats_ctx_create() below. This translation unit is
 * the only place nats.h is included — stream_core.c never sees a nats type.
 *
 * Wire format: a 64-byte dp_header_t binary prefix followed by the
 * interleaved I/Q payload, all in one NATS message. Receive stays
 * zero-copy — dp_msg_data() points into the natsMsg past the header, and
 * dp_msg_free() does exactly one natsMsg_Destroy().
 *
 * Subjects: an endpoint "nats://host:port/{base}" yields a subject base
 * (default "default").  PUB publishes "iq.{base}.{sample_type}"; SUB
 * subscribes "iq.{base}.>" (so the broker can filter by type for free).
 * REQ/REP map onto NATS request/reply: a REQ owns a reply inbox and
 * PublishRequest()s to {base}; a REP SubscribeSync()s {base}, remembers
 * each request's reply subject, and Publish()es the answer there.
 *
 * PUSH/PULL over nats:// is the durable JetStream work-queue tier: PUSH does
 * synchronous server-acked js_Publish onto a WorkQueue/File stream; PULL is a
 * shared durable consumer with explicit ack (at-least-once), so workers
 * load-balance and a crashed consumer's un-acked frames redeliver.
 */

#ifdef _WIN32
#define _CRT_RAND_S /* rand_s(), from the first <stdlib.h> on */
#endif
#include "doppler/dp_interrupt_private.h"
#include "doppler/dp_thread.h"
#include "doppler/stream/stream.h"
#include "doppler/timing/timing_core.h"
#include "stream_internal.h"
#include <conn.h> /* natsConn_newInbox() */
#include <errno.h>
#include <limits.h>
#include <nats.h>
#include <natsp.h> /* a connection's lock, buffer and socket */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <mstcpip.h> /* SIO_TCP_INFO */
#else
#include <poll.h>
#include <sys/ioctl.h> /* TIOCOUTQ */
#include <sys/socket.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/random.h> /* getentropy(), which others have in unistd.h */
#endif
#endif

/* =========================================================================
 * Endpoint parsing
 * ========================================================================= */

/* Split "nats://authority[/base]" into a bare connection URL ("nats://auth")
 * and a strdup'd subject base (default "default").  Returns 0 on success,
 * -1 if the endpoint doesn't use the "nats://" scheme (the only backend). */
static int
nats_parse_endpoint (const char *endpoint, char *url, size_t url_sz,
                     char **base_out)
{
  if (strncmp (endpoint, "nats://", 7) != 0)
    return -1;

  const char *authority = endpoint + 7; /* past "nats://" */
  const char *slash     = strchr (authority, '/');
  size_t auth_len = slash ? (size_t)(slash - authority) : strlen (authority);

  int n = snprintf (url, url_sz, "nats://%.*s", (int)auth_len, authority);
  if (n < 0 || (size_t)n >= url_sz)
    return -1;

  const char *base = (slash && slash[1]) ? slash + 1 : "default";
  *base_out        = strdup (base);
  return *base_out ? 0 : -1;
}

/* =========================================================================
 * Lifecycle
 * ========================================================================= */

/* How long a create may take to connect, and again for the server to answer
   that it knows the subscription. */
#define NATS_CREATE_MS 2000

/* Fill `b` from the system's random source; 0, or -1 when it gives none. */
static int
system_random (unsigned char *b, size_t n)
{
#ifdef _WIN32
  for (size_t i = 0; i < n; i++)
    {
      unsigned v;
      if (rand_s (&v) != 0)
        return -1;
      b[i] = (unsigned char)v;
    }
  return 0;
#else
  return getentropy (b, n);
#endif
}

/* Open a NATS connection with auto-reconnect to a single bare URL.

   Every reply comes to an address the connection makes up, and nats.c's own
   repeat (#4277): it seeds them from the clock, which on Windows counts
   milliseconds, so processes started together got each other's replies. The
   prefix of a connection is random instead, and still under the `_INBOX.` a
   server's permissions name. 110 bits, in the 22 characters that leave it
   within the 32 for which nats.c needs no allocation per request. */
static natsConnection *
nats_connect (const char *url)
{
  unsigned char r[22];
  char          prefix[7 + sizeof r + 1] = "_INBOX.";
  if (system_random (r, sizeof r) != 0)
    return NULL;
  for (size_t i = 0; i < sizeof r; i++)
    prefix[7 + i] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"[r[i] & 31];

  natsOptions *opts = NULL;
  if (natsOptions_Create (&opts) != NATS_OK)
    return NULL;
  (void)natsOptions_SetURL (opts, url);
  if (natsOptions_SetCustomInboxPrefix (opts, prefix) != NATS_OK)
    {
      natsOptions_Destroy (opts);
      return NULL;
    }
  (void)natsOptions_SetTimeout (opts, NATS_CREATE_MS);
  (void)natsOptions_SetAllowReconnect (opts, true);
  (void)natsOptions_SetMaxReconnect (opts, -1);   /* infinite */
  (void)natsOptions_SetReconnectWait (opts, 100); /* ms        */
  (void)natsOptions_SetReconnectBufSize (opts, 8 * 1024 * 1024); /* 8 MiB */

#ifndef __linux__
  /* The only way to a socket that never blocks a send: Windows has no flag for
     a single one, and macOS has MSG_DONTWAIT and waits all the same. nats.c
     gives up a write after this long, which none lasts: 12 days. Half of what
     an int holds, for nats.c counts down on the wall clock: set back during a
     write, it would leave more than an int, and the connection be closed. */
  (void)natsOptions_SetWriteDeadline (opts, INT_MAX / 2);
#endif

  natsConnection *conn = NULL;
  natsStatus      s    = natsConnection_Connect (&conn, opts);
  natsOptions_Destroy (opts);
  return (s == NATS_OK) ? conn : NULL;
}

/* Synchronous subscribe with unbounded pending (best-effort). */
static natsStatus
nats_subscribe (natsConnection *conn, const char *subj, natsSubscription **sub)
{
  natsStatus s = natsConnection_SubscribeSync (sub, conn, subj);
  if (s == NATS_OK)
    (void)natsSubscription_SetPendingLimits (*sub, -1, -1);
  return s;
}

/* nats_subscribe() for what another connection sends: the server knows the
   subscription when this returns (#4273). nats.c only queues it, so a sender
   on a connection of its own could be first, and the server drops what
   nobody listens to. A subscription for answers to this connection's own
   sends needs no more than the queue: the server reads them in order. */
static natsStatus
nats_subscribe_known (natsConnection *conn, const char *subj,
                      natsSubscription **sub)
{
  natsStatus s = nats_subscribe (conn, subj, sub);
  if (s == NATS_OK)
    s = natsConnection_FlushTimeout (conn, NATS_CREATE_MS);
  if (s != NATS_OK)
    {
      natsSubscription_Destroy (*sub);
      *sub = NULL;
    }
  return s;
}

/* Room for a reply subject: an inbox, a dot and a 64-bit count. */
#define NATS_REPLY_MAX 128

/* JetStream stream/consumer names cannot contain . * > or space — derive a
 * safe one from the subject base. */
static void
nats_js_name (char *out, size_t n, const char *prefix, const char *base)
{
  (void)snprintf (out, n, "%s%s", prefix, base);
  for (char *p = out; *p; p++)
    if (*p == '.' || *p == '*' || *p == '>' || *p == ' ')
      *p = '_';
}

static void
nats_set_error (struct dp_ctx *ctx, const char *text)
{
  dp_mutex_lock (&ctx->life_mu);
  (void)snprintf (ctx->last_error, sizeof (ctx->last_error), "%s", text);
  atomic_store (&ctx->failed, text[0] != '\0');
  dp_mutex_unlock (&ctx->life_mu);
}

/* Whether `s` says that the connection to the server broke. The write that
   meets a dead socket first gets one of these; those after it are kept for the
   server's return until the buffer is full, or until the wait for the server's
   answer has run out. A server that is only slow or frozen lets both happen
   too, so there the connection is asked. NATS_CONNECTION_CLOSED is not one:
   the caller has closed it. */
static int
nats_is_gone (struct dp_ctx *ctx, natsStatus s)
{
  switch (s)
    {
    case NATS_IO_ERROR:
    case NATS_CONNECTION_DISCONNECTED:
    case NATS_STALE_CONNECTION:
    case NATS_NO_SERVER:
      return 1;
    case NATS_INSUFFICIENT_BUFFER:
    case NATS_TIMEOUT:
      return natsConnection_IsReconnecting ((natsConnection *)ctx->nats.conn);
    default:
      return 0;
    }
}

/* Record the backend's own account of a failure, so DP_ERR_SEND stops
 * being the whole story. natsStatus_GetText() names the class ("Timeout");
 * nats_GetLastError() adds the detail the client last recorded. */
static void
nats_note_error (struct dp_ctx *ctx, natsStatus s)
{
  natsStatus  last   = NATS_OK;
  const char *detail = nats_GetLastError (&last);
  char        text[sizeof ctx->last_error];
  if (nats_is_gone (ctx, s))
    {
      (void)snprintf (text, sizeof text,
                      "the server at %s is gone%s: start it again, then send "
                      "again",
                      ctx->nats.url,
                      s == NATS_INSUFFICIENT_BUFFER
                          ? ", and nothing more fits the buffer"
                          : "");
      nats_set_error (ctx, text);
      return;
    }
  if (s == NATS_TIMEOUT)
    {
      (void)snprintf (text, sizeof text,
                      "%s: the server at %s does not answer",
                      natsStatus_GetText (s), ctx->nats.url);
      nats_set_error (ctx, text);
      return;
    }
  (void)snprintf (text, sizeof text, "%s%s%s", natsStatus_GetText (s),
                  (detail && *detail) ? " -- " : "",
                  (detail && *detail) ? detail : "");
  nats_set_error (ctx, text);
}

/* Take the connection's lock, or give up at `by`, in nats_Now() milliseconds.
   nats.c's own thread holds it while it writes, and a server that has stopped
   reading leaves it in there for good. */
static int
nats_lock_by (natsConnection *conn, int64_t by)
{
  for (unsigned tries = 0; !natsMutex_TryLock (conn->mu);)
    {
      if (nats_Now () >= by)
        return 0;
      if (++tries < 1000) /* a write that the socket takes is short */
        dp_thread_yield ();
      else
        dp_thread_sleep_us (1000);
    }
  return 1;
}

static int nats_wait_writable (natsSock fd, int ms);
static int nats_write_out (natsConnection *conn);
static int nats_takes (natsSock fd, int n);

/* What a socket takes at once when poll() says that it takes more. macOS says
   so from 2048 free bytes on; Linux waits until a third of the buffer is. */
#define NATS_SURE_ROOM 2048

/* natsConnection_FlushTimeout() with a limit that holds, and NATS_OK only if
   the server answered.

   nats.c writes its buffer and the PING out first, for as long as the socket
   takes. So the room for both is waited for here. Where the socket takes both
   at once they leave in one write, which wakes the server once: a round trip
   is a fifth longer with two. Only what it may not take is written out first.

   nats.c says NATS_OK as well when its PING could not be written, for a socket
   that has just broken. It does not count such a PING: so the answers have to
   pass the PINGs of before. */
static natsStatus
nats_ping (natsConnection *conn, int64_t ms)
{
  const int64_t by   = nats_Now () + ms;
  int64_t       sent = 0;
  for (int clear = 0; !clear;)
    {
      if (!nats_lock_by (conn, by))
        return NATS_TIMEOUT;
      const natsSock fd = conn->sockCtx.fd;
      const int      n  = conn->bw ? natsBuf_Len (conn->bw) : 0;
      sent              = conn->pongs.outgoingPings;
      clear = conn->usePending || !conn->sockCtx.fdActive
              || nats_takes (fd, n + (int)sizeof "PING\r\n")
              || (nats_write_out (conn) && nats_wait_writable (fd, 0));
      natsMutex_Unlock (conn->mu);
      const int64_t left = by - nats_Now ();
      if (!clear && (left <= 0 || !nats_wait_writable (fd, (int)left)))
        return NATS_TIMEOUT;
    }
  const int64_t    left = by - nats_Now ();
  const natsStatus s = natsConnection_FlushTimeout (conn, left > 0 ? left : 1);
  if (s != NATS_OK)
    return s;
  natsMutex_Lock (conn->mu);
  const int answered = conn->pongs.incoming > sent;
  natsMutex_Unlock (conn->mu);
  return answered ? NATS_OK : NATS_CONNECTION_DISCONNECTED;
}

typedef int (*nats_job_fn) (struct dp_ctx *ctx, int arg);
static int nats_aside (struct dp_ctx *ctx, nats_job_fn fn, int arg);

/* Idempotently create the durable work-queue stream for `base`.  Tolerates a
 * pre-provisioned stream (e.g. a Helm-created R=3 one): if AddStream fails but
 * the stream already exists, succeed and use it as-is. */
static int
nats_ensure_stream (jsCtx *js, const char *base)
{
  char name[256], subj[256];
  nats_js_name (name, sizeof (name), "DP_WORK_", base);
  (void)snprintf (subj, sizeof (subj), "work.%s.>", base);

  jsStreamConfig cfg;
  jsStreamConfig_Init (&cfg);
  const char *subjects[1] = { subj };
  cfg.Name                = name;
  cfg.Subjects            = subjects;
  cfg.SubjectsLen         = 1;
  cfg.Retention           = js_WorkQueuePolicy;
  cfg.Storage             = js_FileStorage; /* survives a broker restart */
  cfg.Replicas            = 1; /* dev default; prod pre-provisions R=3 */
  /* A work queue drops a frame when a consumer ACKS it -- so a frame
     nobody consumes is kept forever, and this stream is FILE-backed and
     was created with jsStreamConfig_Init's defaults, i.e. no MaxMsgs, no
     MaxBytes and no MaxAge. A producer with no consumer was therefore an
     unbounded disk sink: doppler#1136, 40 GB of residue observed from
     repeated test runs. An age bound is the one limit that cannot silently
     drop a frame a live consumer was about to take.

     An operator who wants different retention PRE-PROVISIONS the stream;
     the AddStream-then-GetStreamInfo path below adopts it as-is, which is
     the override mechanism this already had. */
  cfg.MaxAge = DP_WORK_QUEUE_MAX_AGE_NS;

  natsStatus s = js_AddStream (NULL, js, &cfg, NULL, NULL);
  if (s == NATS_OK)
    return DP_OK;

  jsStreamInfo *si = NULL; /* already exists? use it as-is. */
  s                = js_GetStreamInfo (&si, js, name, NULL, NULL);
  if (si)
    jsStreamInfo_Destroy (si);
  return (s == NATS_OK) ? DP_OK : DP_ERR_INIT;
}

/* Delete the work-queue stream backing this context's subject.
 * Deliberately NOT called from the close path: a work queue is shared
 * infrastructure and outliving one producer is the feature, so ending it
 * has to be something a caller asks for. */
static int
nats_delete_job (struct dp_ctx *ctx, int unused)
{
  (void)unused;
  char name[256];
  nats_js_name (name, sizeof (name), "DP_WORK_", ctx->nats.base);
  natsStatus s = js_DeleteStream ((jsCtx *)ctx->nats.js, name, NULL, NULL);
  if (s != NATS_OK)
    {
      nats_note_error (ctx, s);
      return DP_ERR_INVALID;
    }
  return DP_OK;
}

int
dp__nats_delete_stream (struct dp_ctx *ctx)
{
  if (!ctx || !ctx->nats.js)
    return DP_ERR_INVALID;
  return nats_aside (ctx, nats_delete_job, 0);
}

/* Create/attach the shared durable pull consumer for `base` (explicit ack,
 * at-least-once; workers sharing the durable load-balance + redeliver). */
static int
nats_pull_subscribe (struct dp_ctx *ctx, jsCtx *js, natsSubscription **out)
{
  char durable[256], filter[256];
  nats_js_name (durable, sizeof (durable), "DP_PULL_", ctx->nats.base);
  (void)snprintf (filter, sizeof (filter), "work.%s.>", ctx->nats.base);

  jsSubOptions so;
  jsSubOptions_Init (&so);
  so.ManualAck            = true; /* caller acks via dp_msg_ack */
  so.Config.Durable       = durable;
  so.Config.AckPolicy     = js_AckExplicit;
  so.Config.MaxAckPending = DP_WORK_QUEUE_MAX_ACK_PENDING; /* backpressure */
  so.Config.AckWait = 5LL * 1000 * 1000 * 1000; /* 5s ns -> fast redeliver */

  return (js_PullSubscribe (out, js, filter, durable, NULL, &so, NULL)
          == NATS_OK)
             ? 0
             : -1;
}

/* Role-specific subscription wiring after connect.  Returns 0 on success.
 * PUB needs no subscription; SUB/REP/REQ each get one (REQ also an inbox);
 * PUSH/PULL set up the JetStream work-queue tier. */
static int
nats_wire_role (struct dp_ctx *ctx, natsConnection *conn)
{
  natsSubscription *sub = NULL;

  switch (ctx->nats.role)
    {
    case DP_ROLE_SUB:
      {
        char subj[600];
        (void)snprintf (subj, sizeof (subj), "iq.%s.>", ctx->nats.base);
        if (nats_subscribe_known (conn, subj, &sub) != NATS_OK)
          return -1;
        break;
      }
    case DP_ROLE_REP:
      if (nats_subscribe_known (conn, ctx->nats.base, &sub) != NATS_OK)
        return -1;
      break;
    case DP_ROLE_REQ:
      {
        natsInbox *inbox = NULL;
        if (natsConn_newInbox (conn, &inbox) != NATS_OK)
          return -1;
        ctx->nats.inbox = inbox;
        /* Each request names a reply address of its own: nats_ask(). */
        char replies[NATS_REPLY_MAX];
        (void)snprintf (replies, sizeof (replies), "%s.*", inbox);
        if (nats_subscribe (conn, replies, &sub) != NATS_OK)
          return -1;
        break;
      }
    case DP_ROLE_PUSH:
      {
        jsCtx *js = NULL;
        if (natsConnection_JetStream (&js, conn, NULL) != NATS_OK)
          return -1;
        ctx->nats.js = js;
        if (nats_ensure_stream (js, ctx->nats.base) != DP_OK)
          return -1;
        /* Where the server's acknowledgments come to: nats_push(). */
        natsInbox *inbox = NULL;
        if (natsConn_newInbox (conn, &inbox) != NATS_OK)
          return -1;
        ctx->nats.inbox = inbox;
        char acks[NATS_REPLY_MAX];
        (void)snprintf (acks, sizeof (acks), "%s.*", inbox);
        if (nats_subscribe (conn, acks, &sub) != NATS_OK)
          return -1;
        break;
      }
    case DP_ROLE_PULL:
      {
        jsCtx *js = NULL;
        if (natsConnection_JetStream (&js, conn, NULL) != NATS_OK)
          return -1;
        ctx->nats.js = js;
        /* A worker may start before any producer, so it provisions the
           work queue too: through the same idempotent helper Push uses, so
           there is one stream configuration and a pre-provisioned stream is
           adopted as-is by either side. Binding alone failed on a broker
           that had never carried the stream (#956). Either failure is the
           same failure -- no consumer -- so they share one return. */
        if (nats_ensure_stream (js, ctx->nats.base) != DP_OK
            || nats_pull_subscribe (ctx, js, &sub) != 0)
          return -1;
        break;
      }
    default: /* DP_ROLE_PUB */
      break;
    }

  ctx->nats.sub = sub;
  return 0;
}

/* =========================================================================
 * The context <-> message link (#2016)
 * ========================================================================= */

/* How a Pull message's ack reaches the context it needs. While `closed` is
   0 the creator still has its hold, so `ctx` is valid, and the ack takes a
   hold of its own under the mutex; it publishes after letting the mutex go
   (#4122). dp__nats_ctx_destroy() sets `closed` under the mutex BEFORE it
   drops the creator's hold, so an ack that comes later is refused
   (DP_ERR_CLOSED) rather than reading a freed context.

   `role` is the context's: only a PULL message is a JetStream message, so
   only it is acked. nats.c's ack is wrong for any
   other, close or no close: a SUB message has no reply subject, so it is
   refused (NATS_ILLEGAL_STATE); a REP request has one, so nats.c reads its
   subscription's JetStream context, which is NULL -- undefined, and in a
   Release build "+ACK" published to the requester's inbox. */
struct dp_msg_link
{
  dp_mutex_t mu;
  size_t     refs;
  int        closed;
  dp_role_t  role;

  struct dp_ctx *ctx; /* valid while !closed */
};

static dp_msg_link_t *
link_create (struct dp_ctx *ctx, dp_role_t role)
{
  /* Fixed size, so only OOM can fail it: the abort-on-OOM helper. */
  dp_msg_link_t *l = (dp_msg_link_t *)dp_xcalloc (1, sizeof *l);
  dp_mutex_init (&l->mu);
  l->refs = 1;
  l->role = role;
  l->ctx  = ctx;
  return l;
}

static dp_msg_link_t *
link_retain (dp_msg_link_t *l)
{
  dp_mutex_lock (&l->mu);
  l->refs++;
  dp_mutex_unlock (&l->mu);
  return l;
}

/* The count drops under the mutex, but the mutex is destroyed only after
   it is unlocked, and only by the holder of the last reference: nobody
   else can be waiting on it then. */
static void
link_release (dp_msg_link_t *l)
{
  if (!l)
    return;
  dp_mutex_lock (&l->mu);
  int last = --l->refs == 0;
  dp_mutex_unlock (&l->mu);
  if (last)
    {
      dp_mutex_destroy (&l->mu);
      free (l);
    }
}

/* A context's NATS objects, on their way out. Closing a connection needs its
   lock, and nats.c holds that lock while it waits, with no limit, for a full
   socket to take more: forever, if the server has stopped reading (#4122).
   So they are closed on a thread of their own, which the caller stops
   waiting for after NATS_CLOSE_MS. Whichever of the two is last to go frees
   this. The thread has these objects and nothing else: the context may be
   gone long before it is done. */
typedef struct
{
  natsSubscription *sub;
  jsCtx            *js;
  natsConnection   *conn;
  int               ask;    /* the server has to confirm what was sent      */
  uint64_t          breaks; /* nats_owes()'s, of the first of it         */
  dp_mutex_t        mu;
  dp_cond_t         turn;  /* one of the next two is set                 */
  int               asked; /* under mu: it has, or it never will         */
  int               done;  /* under mu: everything is closed             */
  int               sure;  /* under mu: it has                           */
  int               left;  /* under mu: the caller has stopped waiting   */
} nats_closing_t;

/* nats.c gives the flush in a close 500 ms (_close(), conn.c); as much again
   is for it to shut the socket and join its threads. */
#define NATS_CLOSE_FLUSH_MS 500
#define NATS_CLOSE_MS (NATS_CLOSE_FLUSH_MS + 500)

/* How often the connection has broken and come back. */
static uint64_t
nats_breaks (natsConnection *conn)
{
  natsMutex_Lock (conn->mu);
  const uint64_t n = conn->stats.reconnects;
  natsMutex_Unlock (conn->mu);
  return n;
}

/* What `unsure` is: a flush asks about all that was sent before it, and what
   is sent after its question is not in the answer. */
enum
{
  NATS_SURE = 0, /* the server has everything         */
  NATS_ASKED,    /* a flush has asked about all of it */
  NATS_SENT      /* something was sent since          */
};

/* With the connection locked: how often it has broken, for what is sent now.
   While it is broken nats.c keeps that and delivers it when it is back, so
   that time is no break to it. */
static uint64_t
nats_breaks_now (const natsConnection *conn)
{
  return conn->stats.reconnects + (conn->usePending ? 1 : 0);
}

/* With the connection locked: something is sent that the server has to
   confirm. The first of it notes the breaks: one before it lost none of it. */
static void
nats_owes (struct dp_ctx *ctx)
{
  /* Looked at first, for a store is a full barrier. */
  const int was = atomic_load (&ctx->nats.unsure);
  if (was == NATS_SENT)
    return;
  if (was == NATS_SURE)
    atomic_store (&ctx->nats.breaks,
                  nats_breaks_now ((natsConnection *)ctx->nats.conn));
  atomic_store (&ctx->nats.unsure, NATS_SENT);
}

/* Whether only a flush, a drain or a close can see to what was sent: a PUB's
   frames and a PULL's acks go out without waiting for the server. The others
   have had its answer, or have said that there was none. */
static int
nats_unconfirmed (const struct dp_ctx *ctx)
{
  return atomic_load (&ctx->nats.unsure) != NATS_SURE
         && (ctx->nats.role == DP_ROLE_PUB || ctx->nats.role == DP_ROLE_PULL);
}

/* Wait until the server has read everything that was sent. nats.c has the
   kernel throw away what it still holds when the socket closes (SO_LINGER,
   comsock.c), and that is up to some megabytes: on a link that works, the end
   of every stream (#4324). Each question goes out behind what was sent, so one
   answer is enough, and it is asked anew until the caller gives up. A
   connection that broke comes back with what it had not yet written; what the
   kernel had is lost, and nobody knows how much that was. So the answer
   counts only if it has not broken since `breaks`. */
static void
nats_closing_ask (nats_closing_t *c)
{
  for (int left = 0; !left;)
    {
      const natsStatus s = nats_ping (c->conn, NATS_CLOSE_MS);
      const int whole    = s == NATS_OK && nats_breaks (c->conn) == c->breaks;
      dp_mutex_lock (&c->mu);
      left = c->left
             || (s != NATS_TIMEOUT && s != NATS_CONNECTION_DISCONNECTED);
      if (left)
        {
          c->sure  = whole;
          c->asked = 1;
          dp_cond_signal (&c->turn);
        }
      dp_mutex_unlock (&c->mu);
      if (s == NATS_CONNECTION_DISCONNECTED)
        nats_Sleep (10); /* until nats.c has seen it, this fails at once */
    }
}

static void
nats_closing_run (nats_closing_t *c)
{
  if (c->ask)
    nats_closing_ask (c);
  natsSubscription_Destroy (c->sub);
  jsCtx_Destroy (c->js);
  natsConnection_Destroy (c->conn);
}

static void
nats_closing_free (nats_closing_t *c)
{
  dp_cond_destroy (&c->turn);
  dp_mutex_destroy (&c->mu);
  free (c);
}

DP_THREAD_FN (nats_closing_main, arg)
{
  nats_closing_t *c = (nats_closing_t *)arg;
  nats_closing_run (c);
  nats_ReleaseThreadMemory (); /* nats.c asks this of a caller's thread */
  dp_mutex_lock (&c->mu);
  c->done        = 1;
  const int left = c->left;
  dp_cond_signal (&c->turn); /* under mu: the caller frees `c` next */
  dp_mutex_unlock (&c->mu);
  if (left)
    nats_closing_free (c);
  DP_THREAD_RETURN;
}

/* What the kernel still has for the server: not sent, or sent and not
   confirmed. 0 if it does not say, and then only the connection's own buffer
   shows that data is moving. */
static int64_t
nats_in_kernel (natsSock fd)
{
#if defined(_WIN32)
  /* Windows says what was confirmed: less of that is left each time. */
  DWORD       version = 0, n = 0;
  TCP_INFO_v0 t;
  if (WSAIoctl (fd, SIO_TCP_INFO, &version, sizeof version, &t, sizeof t, &n,
                NULL, NULL)
      == 0)
    return (int64_t)t.BytesInFlight - (int64_t)t.BytesOut;
  return 0;
#else
  int n = 0;
#ifdef __APPLE__
  socklen_t len = sizeof n;
  return getsockopt (fd, SOL_SOCKET, SO_NWRITE, &n, &len) == 0 ? n : 0;
#else
  return ioctl (fd, TIOCOUTQ, &n) == 0 ? n : 0;
#endif
#endif
}

/* What was sent and is not with the server yet. */
typedef struct
{
  natsSock fd;
  int64_t  held; /* in the connection's buffers      */
  int64_t  left; /* there and in the kernel together */
} nats_backlog_t;

/* Look at it again: whether it has become less. More does not count, for each
   new question adds itself. nats.c holds the connection while it waits for a
   full socket, so the lock is only ever tried: its buffer is then as it was,
   and what the kernel has shrinks. On a slow link that wait can outlast the
   whole limit, for Linux ends it once a third of its buffer is free: so the
   first look needs to know the socket already. */
static int
nats_backlog_shrinks (nats_backlog_t *b, natsConnection *conn)
{
  if (natsMutex_TryLock (conn->mu))
    {
      b->fd   = conn->sockCtx.fdActive ? conn->sockCtx.fd : NATS_SOCK_INVALID;
      b->held = (conn->bw ? natsBuf_Len (conn->bw) : 0)
                + (conn->pending ? natsBuf_Len (conn->pending) : 0);
      natsMutex_Unlock (conn->mu);
    }
  const int64_t was = b->left;
  b->left
      = b->held + (b->fd == NATS_SOCK_INVALID ? 0 : nats_in_kernel (b->fd));
  return b->left < was;
}

static uint64_t nats_grace (struct dp_ctx *ctx, int ask);

/* Close what `ctx` has of nats.c's, and with `ask` see to it first that the
   server has everything that was sent. That takes as long as data is moving,
   and ends once none has for NATS_CLOSE_MS, or at a stop. The close itself has
   NATS_CLOSE_MS. With a stop pending from the start, both have what
   nats_grace() leaves. */
static int
nats_close (struct dp_ctx *ctx, int ask)
{
  natsConnection *conn = (natsConnection *)ctx->nats.conn;
  if (!conn)
    return DP_OK; /* a create that failed: the others come after it */
  nats_closing_t *c = (nats_closing_t *)dp_xcalloc (1, sizeof *c);
  c->sub            = (natsSubscription *)ctx->nats.sub;
  c->js             = (jsCtx *)ctx->nats.js;
  c->conn           = conn;
  c->ask            = ask;
  c->breaks         = atomic_load (&ctx->nats.breaks);
  dp_mutex_init (&c->mu);
  dp_cond_init (&c->turn);

  dp_thread_t t;
  if (dp_thread_create (&t, nats_closing_main, c) != 0)
    {
      c->left = 1; /* no thread to be had: close here. One question only */
      nats_closing_run (c);
      const int sure = c->sure || !ask;
      nats_closing_free (c);
      return sure ? DP_OK : DP_ERR_TIMEOUT;
    }

  const uint64_t limit = NATS_CLOSE_MS * 1000000ull;
  const uint64_t slice = dp_interrupt_latency_ms () * 1000000ull;
  const uint64_t t0    = dp_mono_ns ();
  const uint64_t grace = nats_grace (ctx, ask);
  /* A send, a flush or a drain may have waited the grace out already. */
  const uint64_t end   = !grace                             ? UINT64_MAX
                         : atomic_load (&ctx->nats.gave_up) ? t0 + slice
                                                            : t0 + limit;
  nats_backlog_t sent  = { (natsSock)ctx->nats.sock, 0, INT64_MAX };
  uint64_t       moved = t0;
  int            rc = DP_OK, asking = ask;
  dp_mutex_lock (&c->mu);
  while (!c->done && rc == DP_OK)
    {
      if (asking && c->asked)
        {
          asking = 0;
          moved  = dp_mono_ns (); /* the close itself begins */
        }
      const uint64_t now  = dp_mono_ns ();
      const uint64_t last = moved + limit < end ? moved + limit : end;
      if (now >= last)
        {
          rc = DP_ERR_TIMEOUT;
          break;
        }
      const uint64_t left = asking && slice < last - now ? slice : last - now;
      if (dp_cond_wait_for (&c->turn, &c->mu, (unsigned)((left + 999) / 1000))
              == 0
          || !asking || c->asked)
        continue;
      /* Locked: the thread says that it has its answer before it closes. */
      if (nats_backlog_shrinks (&sent, conn))
        moved = dp_mono_ns ();
      /* Unlocked, for what this asks may wait: for Python's lock, say. */
      dp_mutex_unlock (&c->mu);
      const int stop = !grace && dp_interrupt_poll (0);
      dp_mutex_lock (&c->mu);
      if (stop && !c->sure)
        rc = DP_ERR_INTERRUPTED;
    }
  const int done = c->done;
  if (c->asked && ask && !c->sure && rc == DP_OK)
    rc = DP_ERR_TIMEOUT; /* the connection broke: who knows what arrived */
  c->left = !done;       /* the thread frees `c`, if so */
  dp_mutex_unlock (&c->mu);
  if (!done)
    {
      (void)dp_thread_detach (t);
      return rc;
    }
  (void)dp_thread_join (t);
  nats_closing_free (c);
  return rc;
}

/* What blocks inside nats.c, done on a thread of the context's own, so that
   its caller can stop waiting for it (#4269): connecting, the server's
   answers to a flush, a drain and a delete. nats.c cannot be asked to give
   up such a call, so a caller that leaves lets it run to its own end, with a
   hold on the context; the next call that needs the thread waits for that
   first. One job at a time, one thread a context, asleep between jobs. */
typedef struct
{
  dp_mutex_t  mu;
  dp_cond_t   wake; /* the thread's: a job, or `quit`                    */
  dp_cond_t   turn; /* the callers': a job is done, or the thread is free */
  nats_job_fn fn;   /* under mu, as all below: the job, NULL for none     */
  int         arg;
  int         rc;
  int         busy; /* a caller has the thread, or left its job there     */
  int         done; /* the job's answer is in `rc`                        */
  int         left; /* its caller has stopped waiting                     */
  int         quit;
  dp_thread_t thread;
} nats_aside_t;

static int nats_ctx_free_from (struct dp_ctx *ctx, int by_aside);

DP_THREAD_FN (nats_aside_main, arg)
{
  struct dp_ctx *ctx = (struct dp_ctx *)arg;
  nats_aside_t  *w   = (nats_aside_t *)ctx->nats.aside;
  dp_mutex_lock (&w->mu);
  for (;;)
    {
      while (!w->fn && !w->quit)
        dp_cond_wait (&w->wake, &w->mu);
      if (!w->fn)
        break;
      const nats_job_fn fn  = w->fn;
      const int         job = w->arg;
      dp_mutex_unlock (&w->mu);
      const int rc = fn (ctx, job);
      dp_mutex_lock (&w->mu);
      w->fn          = NULL;
      w->rc          = rc;
      w->done        = 1;
      const int left = w->left;
      if (left)
        w->busy = 0;
      dp_cond_broadcast (&w->turn);
      if (!left)
        continue;
      /* The caller left its hold with the job. If it is the last one, this
         thread frees the context, and with it what this loop reads. */
      dp_mutex_unlock (&w->mu);
      dp_mutex_lock (&ctx->life_mu);
      const int last = --ctx->holds == 0;
      dp_mutex_unlock (&ctx->life_mu);
      if (last)
        {
          (void)nats_ctx_free_from (ctx, 1);
          nats_ReleaseThreadMemory ();
          DP_THREAD_RETURN;
        }
      dp_mutex_lock (&w->mu);
    }
  dp_mutex_unlock (&w->mu);
  nats_ReleaseThreadMemory (); /* nats.c asks this of a caller's thread */
  DP_THREAD_RETURN;
}

/* Leaves none when the process can start no thread: nats_aside() then does
   the job where it is called, and it runs to its end there. */
static void
nats_aside_create (struct dp_ctx *ctx)
{
  nats_aside_t *w = (nats_aside_t *)dp_xcalloc (1, sizeof *w);
  dp_mutex_init (&w->mu);
  dp_cond_init (&w->wake);
  dp_cond_init (&w->turn);
  ctx->nats.aside = w; /* the thread reads it */
  if (dp_thread_create (&w->thread, nats_aside_main, ctx) == 0)
    return;
  ctx->nats.aside = NULL;
  dp_cond_destroy (&w->turn);
  dp_cond_destroy (&w->wake);
  dp_mutex_destroy (&w->mu);
  free (w);
}

static void
nats_aside_destroy (nats_aside_t *w, int by_aside)
{
  if (!w)
    return;
  if (by_aside)
    (void)dp_thread_detach (w->thread);
  else
    {
      dp_mutex_lock (&w->mu);
      w->quit = 1;
      dp_cond_signal (&w->wake);
      dp_mutex_unlock (&w->mu);
      (void)dp_thread_join (w->thread);
    }
  dp_cond_destroy (&w->turn);
  dp_cond_destroy (&w->wake);
  dp_mutex_destroy (&w->mu);
  free (w);
}

/* A program delivers its last frames AFTER the stop, so a wait that begins
   with one pending goes on, for as long as a close may take: until the time
   this returns. 0 is a wait that any stop ends. A context gets that time once
   for each stop: an ending, a drain and a close one after the other are to
   take one limit, not three.

   After a Ctrl+C in Python code no flag is set, and Python has to be asked
   whether this is its cleaning up. That takes its lock, so only with `ask`:
   once a wait is a slice old, and not for every send. Such a wait may be
   another thread's, so only a new one begins the count again. */
static uint64_t
nats_grace (struct dp_ctx *ctx, int ask)
{
  const int spent = atomic_load (&ctx->nats.gave_up);
  if (dp_interrupted () || ((ask || spent) && dp_interrupt_unwinding ()))
    return dp_mono_ns () + (spent ? 0 : NATS_CLOSE_MS * 1000000ull);
  if (spent && !ask)
    atomic_store (&ctx->nats.gave_up, 0);
  return 0;
}

/* Whether another thread has destroyed the context under this call. */
static int
nats_is_closed (struct dp_ctx *ctx)
{
  dp_mutex_lock (&ctx->life_mu);
  const int closed = ctx->closed;
  dp_mutex_unlock (&ctx->life_mu);
  return closed;
}

/* What such a wait asks between two slices: DP_OK to go on, or why to give
   up. `grace` is nats_grace()'s, from before the wait. */
static int
nats_wait_ends (struct dp_ctx *ctx, uint64_t *grace)
{
  if (nats_is_closed (ctx))
    return DP_ERR_CLOSED;
  const int over = *grace && dp_mono_ns () >= *grace;
  if (!dp_interrupt_poll (*grace && !over) && !over)
    {
      if (!*grace)
        *grace = nats_grace (ctx, 1);
      return DP_OK;
    }
  if (*grace)
    atomic_store (&ctx->nats.gave_up, 1);
  return DP_ERR_INTERRUPTED;
}

/* Do `fn (ctx, ms)` aside, and return what it returns, or why the wait for it
   ended first. `ms` is the job's own limit, or 0 for one that has none; the
   wait for the thread counts against it. The caller has a hold on `ctx`. */
static int
nats_aside (struct dp_ctx *ctx, nats_job_fn fn, int ms)
{
  nats_aside_t *w = (nats_aside_t *)ctx->nats.aside;
  if (!w)
    return fn (ctx, ms);
  uint64_t      grace = nats_grace (ctx, 0);
  const int64_t by    = nats_Now () + ms;
  int           mine  = 0; /* the job is on the thread, and it is ours */

  dp_mutex_lock (&w->mu);
  for (;;)
    {
      if (!mine && !w->busy)
        {
          w->busy = mine = 1;
          w->done = w->left  = 0;
          const int64_t left = by - nats_Now ();
          w->arg = ms && left < ms ? (left < 1 ? 1 : (int)left) : ms;
          w->fn  = fn;
          dp_cond_signal (&w->wake);
        }
      if (mine && w->done)
        {
          const int rc = w->rc;
          w->busy      = 0;
          dp_cond_broadcast (&w->turn);
          dp_mutex_unlock (&w->mu);
          return rc;
        }
      int64_t slice = dp_interrupt_latency_ms ();
      if (!mine && ms)
        {
          const int64_t left = by - nats_Now ();
          if (left <= 0)
            {
              dp_mutex_unlock (&w->mu);
              return DP_ERR_TIMEOUT;
            }
          slice = left < slice ? left : slice;
        }
      if (!dp_cond_wait_for (&w->turn, &w->mu, (unsigned)slice * 1000u))
        continue;
      /* Unlocked, for what this asks may wait: for Python's lock, say. */
      dp_mutex_unlock (&w->mu);
      int stop = nats_wait_ends (ctx, &grace);
      /* A job keeps its limit itself, unless another thread's frames get in
         front of it: nats.c then writes those out first. */
      if (stop == DP_OK && ms && nats_Now () >= by + slice)
        stop = DP_ERR_TIMEOUT;
      dp_mutex_lock (&w->mu);
      if (stop == DP_OK)
        continue;
      if (mine)
        {
          if (w->done)
            continue; /* answered meanwhile: that is what to return */
          w->left = 1;
          dp_mutex_lock (&ctx->life_mu);
          ctx->holds++; /* the job's, which the thread drops */
          dp_mutex_unlock (&ctx->life_mu);
        }
      dp_mutex_unlock (&w->mu);
      return stop;
    }
}

/* Everything the context owns, and then the context: run once, by the last
   hold to go (or by a create that failed half way, so every part is
   NULL-safe). Nothing else can reach it by then, so no lock is held.

   `by_aside`: the thread aside is the last to let go, and whoever closed the
   context has gone. */
static int
nats_ctx_free_from (struct dp_ctx *ctx, int by_aside)
{
  nats_aside_destroy ((nats_aside_t *)ctx->nats.aside, by_aside);
  const int ask = !by_aside && nats_unconfirmed (ctx);
  const int rc  = nats_close (ctx, ask);
  if (ctx->nats.inbox)
    natsInbox_Destroy ((natsInbox *)ctx->nats.inbox);
  free (ctx->nats.url);
  free (ctx->nats.base);
  free (ctx->nats.last_reply);
  free (ctx->nats.ask);
  dp_reasm_reset (&ctx->nats.reasm);
  link_release (ctx->nats.link);
  dp_mutex_destroy (&ctx->life_mu);
  free (ctx);
  return rc;
}

static int
nats_ctx_free (struct dp_ctx *ctx)
{
  return nats_ctx_free_from (ctx, 0);
}

int
dp__nats_ctx_retain (struct dp_ctx *ctx)
{
  dp_mutex_lock (&ctx->life_mu);
  int rc = ctx->closed ? DP_ERR_CLOSED : DP_OK;
  if (rc == DP_OK)
    ctx->holds++;
  dp_mutex_unlock (&ctx->life_mu);
  return rc;
}

int
dp__nats_ctx_release (struct dp_ctx *ctx)
{
  dp_mutex_lock (&ctx->life_mu);
  int last = --ctx->holds == 0;
  dp_mutex_unlock (&ctx->life_mu);
  return last ? nats_ctx_free (ctx) : DP_OK;
}

/* nats_aside()'s job for a create: connect, and set up the role. */
static int
nats_open (struct dp_ctx *ctx, int unused)
{
  (void)unused;
  ctx->nats.conn = nats_connect (ctx->nats.url);
  if (!ctx->nats.conn || nats_wire_role (ctx, ctx->nats.conn) != 0)
    return DP_ERR_INIT;
  /* Cache the server's max message size; frames above it are chunked. */
  natsConnection *conn  = (natsConnection *)ctx->nats.conn;
  ctx->nats.max_payload = natsConnection_GetMaxPayload (conn);
  natsMutex_Lock (conn->mu);
  ctx->nats.sock = (intptr_t)conn->sockCtx.fd; /* a PULL's acks: no send */
  natsMutex_Unlock (conn->mu);
  return DP_OK;
}

struct dp_ctx *
dp__nats_ctx_create (dp_role_t role, const char *endpoint,
                     dp_frame_kind_t kind, dp_sample_type_t format)
{
  struct dp_ctx *ctx = (struct dp_ctx *)calloc (1, sizeof (struct dp_ctx));
  if (!ctx)
    return NULL;
  dp_mutex_init (&ctx->life_mu);
  ctx->holds                = 1; /* the creator's, which destroy drops */
  ctx->kind                 = kind;
  ctx->format               = format;
  ctx->nats.role            = role;
  ctx->nats.recv_timeout_ms = -1; /* block by default */

  char url[512];
  if (nats_parse_endpoint (endpoint, url, sizeof (url), &ctx->nats.base) != 0)
    {
      (void)nats_ctx_free (ctx);
      return NULL;
    }
  ctx->nats.url  = strdup (url);
  ctx->nats.link = link_create (ctx, role);
  nats_aside_create (ctx);

  /* A server that does not answer holds a connect for its whole timeout. */
  const int rc = nats_aside (ctx, nats_open, 0);
  if (rc == DP_OK)
    return ctx;
  if (rc == DP_ERR_INTERRUPTED)
    (void)dp__nats_ctx_destroy (ctx); /* freed once the connect gives up */
  else
    (void)nats_ctx_free (ctx);
  return NULL;
}

int
dp__nats_ctx_destroy (struct dp_ctx *ctx)
{
  dp_mutex_lock (&ctx->life_mu);
  const int again = ctx->closed;
  ctx->closed     = 1;
  dp_mutex_unlock (&ctx->life_mu);
  /* The creator has one hold, and the destroy that closed the context dropped
     it: dropping another here would take the caller's own. */
  if (again)
    return DP_OK;
  /* Then the acks: one in flight has a hold of its own, and every later one
     is refused (#2016). Before the creator's hold goes: until then, an ack
     that finds the link open may still take one. */
  dp_mutex_lock (&ctx->nats.link->mu);
  ctx->nats.link->closed = 1;
  dp_mutex_unlock (&ctx->nats.link->mu);
  /* A flush or a drain that was given up is still at it, and closes when it is
     done. What came of it nobody will hear. */
  nats_aside_t *w    = (nats_aside_t *)ctx->nats.aside;
  int           left = 0;
  if (w && (ctx->nats.role == DP_ROLE_PUB || ctx->nats.role == DP_ROLE_PULL))
    {
      dp_mutex_lock (&w->mu);
      left = w->busy && w->left;
      dp_mutex_unlock (&w->mu);
    }
  const int rc = dp__nats_ctx_release (ctx);
  return rc == DP_OK && left ? DP_ERR_TIMEOUT : rc;
}

/* =========================================================================
 * Send
 * ========================================================================= */

/* How long one wait slice may be: whatever interrupt latency the caller
 * asked for. Read per slice rather than cached, so a change takes effect
 * on a receive that is already blocked. */
static int64_t
dp_wait_slice_ms (void)
{
  return (int64_t)dp_stream_interrupt_latency_ms ();
}

/* How long a request's or a reply's flush, and a work queue's
   acknowledgment, may take: nats.c's own limits for the two calls that did
   these before, natsConnection_Flush() and js_Publish(). */
#define NATS_FLUSH_MS 10000
#define NATS_ACK_MS 5000

/* Whether the server's answer to a publish is an acknowledgment. It is one
   JSON object: `{"stream":"...","seq":N}`, or `{"error":{...}}` with a
   `description`, which goes to dp_ctx_last_error(). A key is told from a
   stream of that name by the colon after it, and the server writes no space
   between them. */
static int
nats_is_ack (struct dp_ctx *ctx, const natsMsg *m)
{
  const size_t len  = (size_t)natsMsg_GetDataLength (m);
  char        *text = (char *)dp_xcalloc (len + 1, 1);
  memcpy (text, natsMsg_GetData (m), len);
  const int   ok  = !strstr (text, "\"error\":") && strstr (text, "\"seq\":");
  const char *why = strstr (text, "\"description\":\"");
  if (!ok)
    {
      char detail[sizeof ctx->last_error];
      why = why ? why + strlen ("\"description\":\"") : "";
      (void)snprintf (detail, sizeof detail, "%.*s", (int)strcspn (why, "\""),
                      why);
      nats_set_error (ctx, detail);
    }
  free (text);
  return ok;
}

/* The send below works on nats.c's own lock, buffer and socket, which are
   private to it. What to read again in a new version is under nats.c in
   vendor/components.toml. */
#if NATS_VERSION_NUMBER != 0x030903
#error "nats.c is not 3.9.3: see its notes in vendor/components.toml"
#endif

/* What nats.c adds to a message at most: its verb, spaces, a length and two
   line ends. */
#define NATS_FRAME_MAX 64

/* Return once the socket takes more, or after `ms`: whether it does. */
static int
nats_wait_writable (natsSock fd, int ms)
{
#ifdef _WIN32
  WSAPOLLFD p = { fd, POLLWRNORM, 0 };
  return WSAPoll (&p, 1, ms) > 0;
#else
  struct pollfd p = { fd, POLLOUT, 0 };
  return poll (&p, 1, ms) > 0;
#endif
}

/* Whether the socket is sure to take `n` bytes at once. More than
   NATS_SURE_ROOM only if the kernel has nothing else for the server and room
   for twice as much: Linux counts its own bookkeeping as part of the buffer.
   Windows does not say what it has, so there a large one is not sure. */
static int
nats_takes (natsSock fd, int n)
{
  if (n <= NATS_SURE_ROOM)
    return nats_wait_writable (fd, 0);
#ifdef _WIN32
  return 0;
#else
  int       size = 0;
  socklen_t len  = sizeof size;
  return getsockopt (fd, SOL_SOCKET, SO_SNDBUF, &size, &len) == 0
         && n <= size / 2 && nats_in_kernel (fd) == 0;
#endif
}

/* With the connection locked: write out what the socket takes at once of the
   connection's buffer. What it does not take stays, in order, so the stream
   to the server is whole wherever a wait ends. 0 when the socket has to be
   waited for: it does not block, by MSG_DONTWAIT on Linux and for good
   elsewhere (nats_connect()). */
static int
nats_write_out (natsConnection *conn)
{
  natsBuffer *bw = conn->bw;
  if (!bw || conn->usePending || !conn->sockCtx.fdActive)
    return 1; /* reconnecting: nats.c keeps the message in memory */
  if (conn->sockCtx.ssl)
    return 1; /* TLS, which is not built in: only nats.c may write there */
  while (natsBuf_Len (bw) > 0)
    {
#ifdef _WIN32
      const int n
          = send (conn->sockCtx.fd, natsBuf_Data (bw), natsBuf_Len (bw), 0);
      const int full = n < 0 && WSAGetLastError () == WSAEWOULDBLOCK;
#else
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 /* macOS: nats.c sets SO_NOSIGPIPE */
#endif
      const int n
          = (int)send (conn->sockCtx.fd, natsBuf_Data (bw),
                       (size_t)natsBuf_Len (bw), MSG_DONTWAIT | MSG_NOSIGNAL);
      if (n < 0 && errno == EINTR)
        continue;
      const int full = n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK);
#endif
      if (full)
        return 0;
      if (n <= 0)
        return 1; /* broken: the publish finds out and says so */
      natsBuf_Consume (bw, n);
    }
  return 1;
}

/* Publish, with a wait for the socket that a stop can end. A message gathers
   in the connection's buffer. nats.c writes that out when it is full, and
   waits for as long as the server does not read. This makes the room first,
   in slices, and publishes once nothing is left to wait for: a stop leaves
   the whole message out. nats.c's own thread holds the lock while it writes,
   so the lock is only ever tried, and one thread may take it twice.

   `at_once` is for a caller that waits for the answer: nats.c would hold the
   message up to a millisecond for others to join it. What the socket does
   not take then is left to nats.c's thread.

   Gives up with NATS_TIMEOUT at `by`, in nats_Now() milliseconds and -1 for
   never, or with `*stopped` set to why: the message is then left out. */
static natsStatus
nats_put (struct dp_ctx *ctx, const char *subj, const char *reply,
          const void *buf, int n, int at_once, int64_t by, int *stopped)
{
  natsConnection *conn = (natsConnection *)ctx->nats.conn;
  const int need  = n + (int)strlen (subj) + (reply ? (int)strlen (reply) : 0)
                    + NATS_FRAME_MAX;
  uint64_t  grace = nats_grace (ctx, 0);
  unsigned  tries = 0;
  uint64_t  asked = 0;
  for (;;)
    {
      if (natsMutex_TryLock (conn->mu))
        {
          natsBuffer    *bw = conn->bw;
          const natsSock fd = conn->sockCtx.fd;
          ctx->nats.sock    = (intptr_t)fd;
          const int room
              = !bw || natsBuf_Available (bw) >= need || nats_write_out (conn);
          natsStatus s = NATS_OK;
          if (room)
            {
              /* A message larger than the whole buffer: let it hold one. */
              if (bw && natsBuf_Capacity (bw) < need)
                (void)natsBuf_Expand (bw, need);
              s = reply ? natsConnection_PublishRequest (conn, subj, reply,
                                                         buf, n)
                        : natsConnection_Publish (conn, subj, buf, n);
              if (s == NATS_OK && at_once)
                (void)nats_write_out (conn);
              if (s == NATS_OK)
                nats_owes (ctx);
            }
          natsMutex_Unlock (conn->mu);
          if (room)
            return s;
          int64_t slice = dp_wait_slice_ms ();
          if (by >= 0)
            {
              const int64_t left = by - nats_Now ();
              if (left <= 0)
                return NATS_TIMEOUT;
              slice = left < slice ? left : slice;
            }
          (void)nats_wait_writable (fd, (int)slice);
        }
      else
        {
          /* A write that the socket takes is over in a few turns, and a send
             that meets one is not to ask Python: its first slice begins here.
             But a turn lasts as long as the other work on this CPU, so no
             number of them goes by before the stop is asked about. */
          if (!asked && !grace)
            asked = dp_mono_ns ();
          if (++tries < 1000)
            dp_thread_yield ();
          else
            dp_thread_sleep_us (1000);
        }
      const uint64_t now = dp_mono_ns ();
      if (now - asked < (uint64_t)dp_wait_slice_ms () * 1000000u)
        continue;
      asked = now;
      if ((*stopped = nats_wait_ends (ctx, &grace)) != DP_OK)
        return NATS_OK;
    }
}

/* An address of its own for the answer to the next message. */
static void
nats_reply_address (struct dp_ctx *ctx, char reply[NATS_REPLY_MAX])
{
  (void)snprintf (reply, NATS_REPLY_MAX, "%s.%llu", ctx->nats.inbox,
                  (unsigned long long)++ctx->nats.asked);
}

/* Publish to the work queue and wait for the server to say it is stored,
   which is js_Publish() with a wait that a stop can end (#4269). Each
   message names a reply subject of its own, so an answer to one that was
   given up is never taken for this one's. */
static natsStatus
nats_push (struct dp_ctx *ctx, const char *subj, const void *buf, int n,
           int *stopped)
{
  uint64_t grace = nats_grace (ctx, 0);
  char     reply[NATS_REPLY_MAX];
  nats_reply_address (ctx, reply);
  natsStatus s = nats_put (ctx, subj, reply, buf, n, 1, -1, stopped);
  if (*stopped)
    return s;
  const int64_t deadline = nats_Now () + NATS_ACK_MS;
  while (s == NATS_OK)
    {
      const int64_t left  = deadline - nats_Now ();
      const int64_t slice = dp_wait_slice_ms ();
      if (left <= 0)
        return NATS_TIMEOUT;
      natsMsg *m = NULL;
      s = natsSubscription_NextMsg (&m, (natsSubscription *)ctx->nats.sub,
                                    left < slice ? left : slice);
      if (s == NATS_OK)
        {
          const int ours = strcmp (natsMsg_GetSubject (m), reply) == 0;
          const int ok   = ours && nats_is_ack (ctx, m);
          natsMsg_Destroy (m);
          if (ours)
            return ok ? NATS_OK : NATS_ERR;
        }
      else if (s == NATS_TIMEOUT)
        {
          s = NATS_OK;
          if ((*stopped = nats_wait_ends (ctx, &grace)) != DP_OK)
            return s;
        }
    }
  return s;
}

static int
nats_flushed (struct dp_ctx *ctx, natsStatus s)
{
  if (s == NATS_OK)
    return DP_OK;
  nats_note_error (ctx, s);
  if (s == NATS_DRAINING || s == NATS_CONNECTION_CLOSED)
    return DP_ERR_CLOSED;
  return s == NATS_TIMEOUT ? DP_ERR_TIMEOUT : DP_ERR_SEND;
}

/* The server's answer says that it has what reached it. What the connection
   had taken when it broke did not, and nothing else says so: after a break the
   answer is to an empty connection. With no answer all stays as it was: what
   was unconfirmed still is, and nothing else. */
static int
nats_flush_job (struct dp_ctx *ctx, int timeout_ms)
{
  natsConnection *conn = (natsConnection *)ctx->nats.conn;
  const int64_t   by   = nats_Now () + timeout_ms;
  if (!nats_lock_by (conn, by))
    return nats_flushed (ctx, NATS_TIMEOUT);
  const int      owed   = nats_unconfirmed (ctx);
  const uint64_t breaks = atomic_load (&ctx->nats.breaks);
  const uint64_t asked  = nats_breaks_now (conn);
  if (atomic_load (&ctx->nats.unsure) != NATS_SURE)
    atomic_store (&ctx->nats.unsure, NATS_ASKED);
  natsMutex_Unlock (conn->mu);
  const int64_t left = by - nats_Now ();
  const int     rc = nats_flushed (ctx, nats_ping (conn, left > 0 ? left : 1));
  if (rc != DP_OK)
    return rc;
  /* What was sent since the question is later than every break up to it. */
  int is = NATS_ASKED;
  if (!atomic_compare_exchange_strong (&ctx->nats.unsure, &is, NATS_SURE)
      && is == NATS_SENT && owed)
    atomic_store (&ctx->nats.breaks, asked);
  if (!owed || nats_breaks (conn) == breaks)
    return rc;
  nats_set_error (ctx, "the connection broke, and what was sent before that "
                       "may be lost");
  return DP_ERR_SEND;
}

/* Wait until the server has the request or the reply just published.

   It answers in microseconds, less than handing the wait to the thread aside
   and back costs. So the first slice is waited here, and only an answer that
   is late is waited for aside. `ms` is the most it takes. */
static int
nats_confirm (struct dp_ctx *ctx, int ms)
{
  natsConnection  *conn  = (natsConnection *)ctx->nats.conn;
  uint64_t         grace = nats_grace (ctx, 0);
  const int64_t    by    = nats_Now () + ms;
  const int        slice = (int)dp_wait_slice_ms ();
  const natsStatus s     = nats_ping (conn, slice < ms ? slice : ms);
  const int64_t    left  = by - nats_Now ();
  if (s != NATS_TIMEOUT || left <= 0)
    return nats_flushed (ctx, s);
  const int stop = nats_wait_ends (ctx, &grace);
  return stop ? stop : nats_aside (ctx, nats_flush_job, (int)left);
}

/* The same for a send, where a server that does not answer is an error. */
static int
nats_confirm_send (struct dp_ctx *ctx)
{
  const int rc = nats_confirm (ctx, NATS_FLUSH_MS);
  return rc == DP_ERR_TIMEOUT ? DP_ERR_SEND : rc;
}

/* The number of the request that `m` answers, from its address; 0: none. */
static uint64_t
nats_answers (const natsMsg *m)
{
  const char *dot = strrchr (m->subject, '.');
  return dot ? strtoull (dot + 1, NULL, 10) : 0;
}

/* How long a receive waits before it asks again where nobody replies: a
   Replier that starts has the request within a tenth of a second, which a
   person takes for at once. */
#define NATS_ASK_AGAIN_MS 100

/* Publish the request that is kept, by nats_put()'s `by`. The answer comes to
   an address of this attempt's own, so a refusal that is late, of an earlier
   attempt or request, is never taken for this one's. */
static natsStatus
nats_ask (struct dp_ctx *ctx, int64_t by, int *stopped)
{
  char reply[NATS_REPLY_MAX];
  nats_reply_address (ctx, reply);
  const natsStatus s = nats_put (ctx, ctx->nats.base, reply, ctx->nats.ask,
                                 (int)ctx->nats.ask_len, 0, by, stopped);
  if (s == NATS_OK && *stopped == DP_OK)
    {
      ctx->nats.ask_open    = 1;
      ctx->nats.ask_sure    = 0;
      ctx->nats.ask_refused = 0;
      ctx->nats.ask_by      = 0;
    }
  return s;
}

/* Keep the request a send was given, in place of the one before. After a
   receive that gave up, no answer to an earlier one counts any more. */
static int
nats_keep (struct dp_ctx *ctx, const void *buf, size_t n)
{
  if (n > ctx->nats.ask_cap)
    {
      char *more = (char *)dp_reallocn (ctx->nats.ask, n, 1);
      if (!more)
        return DP_ERR_MEMORY;
      ctx->nats.ask     = more;
      ctx->nats.ask_cap = n;
    }
  if (n)
    memcpy (ctx->nats.ask, buf, n);
  ctx->nats.ask_len  = n;
  ctx->nats.ask_open = ctx->nats.ask_refused = ctx->nats.ask_nobody = 0;
  if (ctx->nats.ask_given_up)
    ctx->nats.ask_from = ctx->nats.asked + 1;
  ctx->nats.ask_given_up = 0;
  return DP_OK;
}

/* Whether the server has said that nobody took the last request: the receive
   has read that, or it is still in the inbox. Nothing is taken from there. */
static int
nats_ask_is_refused (struct dp_ctx *ctx)
{
  if (ctx->nats.ask_refused)
    return 1;
  natsSubscription *sub  = (natsSubscription *)ctx->nats.sub;
  int               none = 0;
  natsMutex_Lock (sub->mu);
  for (natsMsg *m = sub->ownDispatcher.queue.head; m && !none; m = m->next)
    none = nats_answers (m) == ctx->nats.asked && natsMsg_IsNoResponders (m);
  natsMutex_Unlock (sub->mu);
  return none;
}

/* Whether the next request may go out. Not behind one that nobody has and that
   no receive gave up: a Replier that starts would have this one first, and the
   answers would come in that order. Once the server has read a request, its
   refusal is in the inbox, and a send waits for that before it returns. So
   it is waited for here only if a receive asked again and then ended. */
static int
nats_may_ask (struct dp_ctx *ctx)
{
  if (!ctx->nats.ask_open || ctx->nats.ask_given_up)
    return DP_OK;
  if (!ctx->nats.ask_refused && !ctx->nats.ask_sure)
    {
      const int rc       = nats_confirm_send (ctx);
      ctx->nats.ask_sure = rc == DP_OK;
      if (rc != DP_OK)
        return rc;
    }
  if (!nats_ask_is_refused (ctx))
    return DP_OK;
  char text[sizeof ctx->last_error];
  (void)snprintf (text, sizeof text, "nobody replies on %s/%s", ctx->nats.url,
                  ctx->nats.base);
  nats_set_error (ctx, text);
  return DP_ERR_NO_REPLIER;
}

/* What a publish that nothing confirms returns. */
static int
nats_put_failed (struct dp_ctx *ctx, natsStatus s, int stopped)
{
  if (stopped != DP_OK)
    return stopped;
  if (s == NATS_DRAINING || s == NATS_CONNECTION_CLOSED
      || s == NATS_INVALID_SUBSCRIPTION) /* a push that a drain overtook */
    return DP_ERR_CLOSED; /* a state the caller chose, not a failure */
  if (s == NATS_OK)
    return DP_OK;
  if (!atomic_load (
          &ctx->failed)) /* else the server's own words: nats_is_ack() */
    nats_note_error (ctx, s);
  return DP_ERR_SEND;
}

/* Publish one prebuilt buffer to the role's subject.  typestr is the sample
 * type name (used only by PUB to build "iq.{base}.{type}").
 *
 * nats.c takes an int length, so this is the one place a send's size_t
 * narrows. A length above INT_MAX is refused here, before the cast. Cast,
 * 2^32 + 5 became 5 and those 5 bytes were sent; 2^31 and 2^32 - 1 went
 * negative, and nats.c writes a negative payload as none at all
 * (natsConn_bufferWrite skips len <= 0), so an empty message was sent.
 * Every one returned DP_OK (doppler#2069). No broker carries a message
 * that large, hence DP_ERR_TOO_LARGE. */
static int
nats_publish (struct dp_ctx *ctx, const char *typestr, const void *buf,
              size_t len)
{
  natsStatus s;
  int        stopped = DP_OK;

  if (atomic_load (&ctx->failed))
    nats_set_error (ctx, ""); /* a stale detail must not read as this one */
  if (len > INT_MAX)
    return DP_ERR_TOO_LARGE;
  const int n = (int)len;

  switch (ctx->nats.role)
    {
    case DP_ROLE_PUB:
      {
        char subj[640];
        (void)snprintf (subj, sizeof (subj), "iq.%s.%s", ctx->nats.base,
                        typestr);
        s = nats_put (ctx, subj, NULL, buf, n, 0, -1, &stopped);
        break;
      }
    case DP_ROLE_REQ:
      if ((stopped = nats_may_ask (ctx)) != DP_OK)
        return stopped;
      if (nats_keep (ctx, buf, len) != DP_OK)
        return DP_ERR_MEMORY;
      s = nats_ask (ctx, -1, &stopped);
      if (s == NATS_OK && stopped == DP_OK) /* push the request out now */
        {
          const int rc       = nats_confirm_send (ctx);
          ctx->nats.ask_sure = rc == DP_OK;
          if (rc != DP_OK) /* the caller has an error: nothing to wait for */
            ctx->nats.ask_given_up = 1;
          return rc;
        }
      break;
    case DP_ROLE_REP:
      if (!ctx->nats.last_reply)
        return DP_ERR_SEND; /* no request to answer */
      s = nats_put (ctx, ctx->nats.last_reply, NULL, buf, n, 0, -1, &stopped);
      if (s == NATS_OK && stopped == DP_OK)
        return nats_confirm_send (ctx);
      break;
    case DP_ROLE_PUSH:
      {
        /* JetStream work-queue: synchronous, server-acked publish — the
         * message is persisted (and replicated) before we return, so a
         * producer-side crash never silently drops it. */
        char subj[640];
        (void)snprintf (subj, sizeof (subj), "work.%s.%s", ctx->nats.base,
                        typestr);
        s = nats_push (ctx, subj, buf, n, &stopped);
        break;
      }
    default:
      return DP_ERR_INVALID; /* SUB/PULL cannot send */
    }

  return nats_put_failed (ctx, s, stopped);
}

/* The subject's trailing token: the frame's own format, so a consumer can
 * filter by type at the broker (`iq.base.CF64`). A telemetry frame has no
 * BLUE format, so it says what it is instead. */
static const char *
nats_type_token (const dp_header_t *h)
{
  if ((dp_frame_kind_t)h->kind == DP_KIND_TLM)
    return "TLM16";
  if ((dp_frame_kind_t)h->kind == DP_KIND_EOS)
    return "EOS";
  return dp_sample_type_str ((dp_sample_type_t)h->format);
}

/* Stage one [header][chunk?][payload] message and publish it (zero-copy send
 * is not possible over NATS — it must be one contiguous buffer). `ch` is NULL
 * for the un-chunked case, which is every frame that fits. */
static int
nats_publish_block (struct dp_ctx *ctx, const dp_header_t *h,
                    const dp_chunk_t *ch, const void *data, size_t data_len)
{
  size_t hdr_sz = sizeof (*h);
  size_t ch_sz  = ch ? sizeof (*ch) : 0u;
  char  *buf    = (char *)malloc (hdr_sz + ch_sz + data_len);
  if (!buf)
    return DP_ERR_MEMORY;
  memcpy (buf, h, hdr_sz);
  if (ch)
    memcpy (buf + hdr_sz, ch, ch_sz);
  /* Guarded like `ch` above: a zero-length payload arrives as (NULL, 0),
     and memcpy's second argument is declared never-null, so the call is
     undefined even though it copies nothing. */
  if (data_len)
    memcpy (buf + hdr_sz + ch_sz, data, data_len);
  int rc = nats_publish (ctx, nats_type_token (h), buf,
                         hdr_sz + ch_sz + data_len);
  free (buf);
  return rc;
}

static int
nats_publish_framed (struct dp_ctx *ctx, const dp_header_t *h,
                     const void *data, size_t data_len)
{
  return nats_publish_block (ctx, h, NULL, data, data_len);
}

static int
nats_publish_chunk (struct dp_ctx *ctx, const dp_header_t *h,
                    const dp_chunk_t *ch, const void *data, size_t data_len)
{
  return nats_publish_block (ctx, h, ch, data, data_len);
}

int
dp__nats_send_signal (struct dp_ctx *ctx, const dp_header_t *header,
                      const void *samples, size_t data_size)
{
  size_t  hdr_sz = sizeof (*header);
  int64_t maxp   = ctx->nats.max_payload;
  if (maxp <= 0)
    maxp = 1024LL * 1024; /* NATS default if the server didn't report one */

  /* Chunking is a fan-out (PUB/SUB) feature only: every subscriber receives
   * the whole in-order chunk sequence and reassembles independently.  Over a
   * load-balanced work-queue (PUSH/PULL) a frame's chunks could land on
   * different workers, so PUSH sends one frame as one message (the resilient
   * tier relies on a generous server max_payload).  REQ/REP are small. */
  if (ctx->nats.role != DP_ROLE_PUB)
    {
      /* Non-fan-out roles never chunk, so a frame that won't fit in one
       * message can't be sent — report it distinctly (the bare js_Publish
       * failure is an opaque DP_ERR_SEND) so the caller knows to raise the
       * broker max_payload or use PUB/SUB rather than chase a generic error.
       */
      if (hdr_sz + data_size > (size_t)maxp)
        return DP_ERR_TOO_LARGE;
      return nats_publish_framed (ctx, header, samples, data_size);
    }

  /* PUB that already fits: one un-chunked message (the common case). */
  if (hdr_sz + data_size <= (size_t)maxp)
    return nats_publish_framed (ctx, header, samples, data_size);

  /* Large PUB frame: split into sample-aligned chunks that each fit, all
   * sharing this frame's sequence; (sequence, chunk_index) lets each
   * subscriber reassemble idempotently. */
  size_t ss = dp_element_size ((dp_frame_kind_t)header->kind,
                               (dp_sample_type_t)header->format);
  if (ss == 0)
    return DP_ERR_INVALID;
  /* The chunk block rides between header and payload, so it comes out of
     the same budget. */
  size_t fixed = hdr_sz + sizeof (dp_chunk_t);
  if (fixed >= (size_t)maxp)
    return DP_ERR_INVALID; /* header alone exceeds max_payload */
  size_t max_data = (size_t)maxp - fixed;
  max_data -= max_data % ss; /* whole elements per chunk */
  if (max_data == 0)
    return DP_ERR_INVALID;

  size_t      nchunks = (data_size + max_data - 1) / max_data;
  const char *src     = (const char *)samples;
  for (size_t i = 0; i < nchunks; i++)
    {
      size_t off  = i * max_data;
      size_t take = (data_size - off < max_data) ? data_size - off : max_data;

      dp_header_t h = *header;
      h.flags |= DP_FLAG_CHUNKED;
      h.num_samples   = take / ss;
      h.payload_bytes = (uint32_t)take;

      dp_chunk_t ch  = { 0 };
      ch.index       = (uint32_t)i;
      ch.count       = (uint32_t)nchunks;
      ch.total_bytes = data_size;
      ch.offset      = off;

      int rc = nats_publish_chunk (ctx, &h, &ch, src + off, take);
      if (rc != DP_OK)
        return rc;
    }
  return DP_OK;
}

static int
nats_drain_job (struct dp_ctx *ctx, int timeout_ms)
{
  natsConnection *conn = (natsConnection *)ctx->nats.conn;
  const int64_t   by   = nats_Now () + timeout_ms;
  /* nats.c's drain closes the connection whether the server had everything or
     not, and has no answer for its caller. So that is asked here, first. */
  int rc = DP_OK;
  if (atomic_load (&ctx->nats.unsure))
    rc = nats_flush_job (ctx, timeout_ms);
  /* On a slow link the rest may still be on its way. nats.c's drain would
     close under it, so that is left out: the close after this one waits for
     it. */
  if (rc == DP_ERR_TIMEOUT)
    return rc;
  /* Without the lock nats.c cannot be told to drain, and would wait for it. */
  if (!nats_lock_by (conn, by))
    return rc == DP_OK ? DP_ERR_TIMEOUT : rc;
  natsMutex_Unlock (conn->mu);
  /* A drain waits until each subscription has been read to its end. Push has
     one that only a send reads: every acknowledgment is in by now, or its
     send has given up. */
  if (ctx->nats.role == DP_ROLE_PUSH && ctx->nats.sub)
    (void)natsSubscription_Unsubscribe ((natsSubscription *)ctx->nats.sub);
  /* Its own limit, 30 s, would close on a slow link that still moves. */
  if (natsConnection_DrainTimeout (conn, INT_MAX) != NATS_OK)
    return DP_ERR_SEND;
  if (rc != DP_OK)
    return rc;

  /* Drain returns immediately and finishes in the background. Waiting for
     CLOSED is the whole point: returning here would hand back a context
     whose pending publishes are still unwritten, which is what the drain
     was called to avoid. Polled rather than event-driven because the
     client offers no completion callback for it. */
  const int64_t step = 20;
  while (!natsConnection_IsClosed (conn))
    {
      if (nats_Now () >= by)
        return DP_ERR_TIMEOUT;
      nats_Sleep (step);
    }
  return DP_OK;
}

int
dp__nats_drain (struct dp_ctx *ctx, int timeout_ms)
{
  if (!ctx->nats.conn)
    return DP_ERR_INVALID;
  return nats_aside (ctx, nats_drain_job, timeout_ms > 0 ? timeout_ms : 5000);
}

int
dp__nats_flush (struct dp_ctx *ctx, int timeout_ms)
{
  if (!ctx->nats.conn)
    return DP_ERR_INVALID;
  const int rc
      = nats_aside (ctx, nats_flush_job, timeout_ms > 0 ? timeout_ms : 2000);
  return rc == DP_ERR_CLOSED ? DP_ERR_SEND : rc;
}

int
dp__nats_send_raw (struct dp_ctx *ctx, const void *data, size_t size)
{
  return nats_publish (ctx, NULL, data, size);
}

/* =========================================================================
 * Receive
 * ========================================================================= */

/* A receive's waiting: ONE deadline, in nats_Now() milliseconds (-1 for
 * none), taken once per receive and carried across every message it
 * reads. A chunked frame takes several, and a fresh timeout per message
 * let a run of chunks that never completes a frame -- two publishers
 * interleaving, or a stream of forged chunks -- hold recv(timeout_ms) for
 * as long as messages kept coming (#2010). nats_Now() is the client's own
 * clock, the one natsSubscription_NextMsg and _Fetch time their waits
 * with, so no other clock could make the bound tighter. */
typedef struct
{
  int64_t deadline; /* nats_Now() ms, or -1: no deadline */
  int     polled;   /* this receive has waited at least once */
} nats_wait_t;

static nats_wait_t
nats_wait_begin (const struct dp_ctx *ctx)
{
  int         to = ctx->nats.recv_timeout_ms;
  nats_wait_t w  = { -1, 0 };
  if (to >= 0)
    w.deadline = nats_Now () + (int64_t)(to == 0 ? 1 : to);
  return w;
}

/* The next wait: one interrupt slice, cut to what is left of the
 * deadline; -1 once it has passed. The receive's FIRST wait always gets
 * at least 1 ms, however late it starts: a timeout of 0 is a poll, and
 * the millisecond tick turning between nats_wait_begin() and here must
 * not make it a no-op. Later waits get no such floor, which is what keeps
 * a flood of messages from holding the receive past its deadline. */
static int64_t
nats_wait_next (nats_wait_t *w)
{
  int64_t slice = dp_wait_slice_ms ();
  if (w->deadline >= 0)
    {
      int64_t left = w->deadline - nats_Now ();
      if (left <= 0)
        {
          if (w->polled)
            return -1;
          left = 1;
        }
      if (left < slice)
        slice = left;
    }
  w->polled = 1;
  return slice;
}

/* Why a receive should stop waiting, or DP_OK: asked before the first wait
 * and between slices. Closed comes first, because it is this context's own
 * answer and it is final, while an interrupt is the process's and can be
 * cleared. */
static int
nats_stop (struct dp_ctx *ctx)
{
  if (nats_is_closed (ctx))
    return DP_ERR_CLOSED;
  return dp_interrupted () ? DP_ERR_INTERRUPTED : DP_OK;
}

/* A receive's time is up: say so if it was for want of the server or of a
   Replier, and leave no older detail behind if not. */
static int
nats_timed_out (struct dp_ctx *ctx)
{
  char text[sizeof ctx->last_error] = "";
  if (ctx->nats.ask_open && nats_is_gone (ctx, NATS_TIMEOUT))
    {
      nats_note_error (ctx, NATS_TIMEOUT);
      return DP_ERR_TIMEOUT;
    }
  if (ctx->nats.ask_nobody)
    (void)snprintf (text, sizeof text, "nobody replies on %s/%s",
                    ctx->nats.url, ctx->nats.base);
  if (text[0] || atomic_load (&ctx->failed))
    nats_set_error (ctx, text);
  return DP_ERR_TIMEOUT;
}

/* Pull one message from the durable JetStream consumer (batch of 1).  The
 * message is NOT acked here — the caller acks via dp_msg_ack once it has been
 * processed, so a crash before ack triggers redelivery (at-least-once). */
static int
nats_pull_fetch (struct dp_ctx *ctx, natsMsg **out, nats_wait_t *w)
{
  natsSubscription *sub = (natsSubscription *)ctx->nats.sub;
  if (!sub)
    return DP_ERR_INVALID;

  int stop = nats_stop (ctx);
  if (stop != DP_OK)
    return stop;

  natsMsgList list = { NULL, 0 };
  natsStatus  s;

  /* Sliced for the same reason the SUB path is: a worker parked on an
     empty work queue has to be able to hear dp_stream_interrupt(). */
  for (;;)
    {
      int64_t slice = nats_wait_next (w);
      if (slice < 0)
        return nats_timed_out (ctx);

      s = natsSubscription_Fetch (&list, sub, 1, slice, NULL);
      if (s != NATS_TIMEOUT)
        break;
      if ((stop = nats_stop (ctx)) != DP_OK)
        return stop;
      if (dp_interrupt_poll (0))
        return DP_ERR_INTERRUPTED;
    }

  if (s == NATS_TIMEOUT)
    return DP_ERR_TIMEOUT;
  if (s != NATS_OK || list.Count < 1)
    {
      natsMsgList_Destroy (&list);
      return DP_ERR_RECV;
    }
  *out         = list.Msgs[0];
  list.Msgs[0] = NULL;         /* keep this message alive */
  natsMsgList_Destroy (&list); /* frees the array; NULL slot is a no-op */
  return DP_OK;
}

/* How long the server is waited for: what a send gives it, or what is left of
   the receive's own time. `by` is the end of the first. */
static int
nats_left_ms (const nats_wait_t *w, int64_t by)
{
  const int64_t end  = w->deadline >= 0 && w->deadline < by ? w->deadline : by;
  const int64_t left = end - nats_Now ();
  return left < 1 ? 1 : (int)left;
}

/* Send the request again that the server said nobody has. Only its "no
   responders" leads here, never a silence: a Replier that took the request may
   have carried it out. */
static int
nats_ask_again (struct dp_ctx *ctx, const nats_wait_t *w)
{
  const int64_t by      = nats_Now () + NATS_FLUSH_MS;
  int           stopped = DP_OK;
  natsStatus s = nats_ask (ctx, nats_Now () + nats_left_ms (w, by), &stopped);
  if (s == NATS_TIMEOUT && nats_Now () < by)
    return DP_OK; /* the receive's time is up, and it says so itself */
  const int rc = nats_put_failed (ctx, s, stopped);
  return rc == DP_ERR_SEND ? DP_ERR_RECV : rc;
}

/* See to it that the server has read the request. With that, its answer is in
   the inbox if nobody has the request. A connection that drops is no reason to
   stop: it comes back, or the server is gone once its time is up. */
static int
nats_ask_sure (struct dp_ctx *ctx, nats_wait_t *w)
{
  if (!ctx->nats.ask_by)
    ctx->nats.ask_by = nats_Now () + NATS_FLUSH_MS;
  const int rc = nats_confirm (ctx, nats_left_ms (w, ctx->nats.ask_by));
  w->polled    = 0; /* read the inbox, however late it is */
  if (rc == DP_ERR_CLOSED || rc == DP_ERR_INTERRUPTED)
    return rc;
  ctx->nats.ask_sure = rc == DP_OK;
  if (rc == DP_OK || nats_Now () < ctx->nats.ask_by)
    return DP_OK;
  ctx->nats.ask_by = 0; /* the next receive waits afresh */
  return DP_ERR_RECV;
}

/* natsSubscription_NextMsg() for replies, which also tells which message it is
   the answer to, 0 for none: nats.c takes a refusal apart and gives no address
   with it. So this waits, and reads the address while it is queued; nothing
   else takes messages from there. One that is queued just after the time is up
   stays for the next look: taken here, it would have no address, and a refusal
   would be lost, and the request with it. */
static natsStatus
nats_next_reply (natsSubscription *sub, natsMsg **out, int64_t ms,
                 uint64_t *to)
{
  const int64_t by = nats_setTargetTime (ms);
  natsStatus    s  = NATS_OK;
  *to              = 0;
  natsMutex_Lock (sub->mu);
  while (!sub->ownDispatcher.queue.head && !sub->closed && !sub->draining
         && s != NATS_TIMEOUT)
    s = natsCondition_AbsoluteTimedWait (sub->ownDispatcher.cond, sub->mu, by);
  if (sub->ownDispatcher.queue.head)
    *to = nats_answers (sub->ownDispatcher.queue.head);
  const int none = s == NATS_TIMEOUT && !sub->ownDispatcher.queue.head;
  natsMutex_Unlock (sub->mu);
  return none ? NATS_TIMEOUT : natsSubscription_NextMsg (out, sub, 0);
}

/* What the answer `s` to message `to` means for the request that is kept. */
static void
nats_ask_heard (struct dp_ctx *ctx, natsStatus s, uint64_t to)
{
  if (!ctx->nats.ask_open)
    return;
  if (s == NATS_TIMEOUT && ctx->nats.ask_sure && !ctx->nats.ask_refused)
    ctx->nats.ask_nobody = 0; /* not refused: a Replier has it */
  if (to != ctx->nats.asked)
    return;
  if (s == NATS_OK)
    ctx->nats.ask_open = ctx->nats.ask_refused = ctx->nats.ask_nobody = 0;
  else if (s == NATS_NO_RESPONDERS)
    {
      ctx->nats.ask_refused = ctx->nats.ask_nobody = 1;
      ctx->nats.ask_at = nats_Now () + NATS_ASK_AGAIN_MS;
    }
}

/* The next answer that counts. Once a receive has waited and got none, and
   the caller has asked again, an answer to what was asked before is thrown
   away: handed out, it would be taken for the new request's, and every later
   one would be one request back (#4342). The server brings an answer to the
   address the request named, so a replier cannot leave it out. What lies
   behind one that is thrown away is looked at without a wait, and the
   caller's time limit stays what it was. */
static natsStatus
nats_next_answer (struct dp_ctx *ctx, natsSubscription *sub, natsMsg **out,
                  int64_t ms)
{
  for (;; ms = 0)
    {
      uint64_t         to;
      const natsStatus s = nats_next_reply (sub, out, ms, &to);
      nats_ask_heard (ctx, s, to);
      if (s != NATS_OK || to >= ctx->nats.ask_from)
        return s;
      natsMsg_Destroy (*out);
      *out = NULL;
    }
}

/* Block for the next message until the receive's deadline (`w`, from
 * nats_wait_begin()); no deadline blocks indefinitely, emulated by
 * re-polling on NATS_TIMEOUT. */
static int
nats_wait_msg (struct dp_ctx *ctx, natsMsg **out, nats_wait_t *w)
{
  if (ctx->nats.role == DP_ROLE_PULL)
    return nats_pull_fetch (ctx, out, w);

  natsSubscription *sub = (natsSubscription *)ctx->nats.sub;
  if (!sub)
    return DP_ERR_INVALID;

  /* Checked BEFORE waiting as well as between slices: a receive started
     after the signal must not park for a slice first, which is what makes
     "interrupt then recv" behave the same as "recv then interrupt". */
  int stop = nats_stop (ctx);
  if (stop != DP_OK)
    return stop;

  /* Both paths are the same loop; the only difference is whether there is
     a deadline to run out of. Slicing the caller's own timeout matters as
     much as slicing an infinite wait: a five-second recv that ignores
     Ctrl+C for five seconds is the same defect, smaller. The deadline is
     checked BEFORE each wait, so a message already queued is not taken
     once it has passed: it waits for the next receive. */
  for (;;)
    {
      int64_t slice = nats_wait_next (w);
      if (slice < 0)
        return nats_timed_out (ctx);

      if (ctx->nats.ask_refused)
        {
          const int64_t pause = ctx->nats.ask_at - nats_Now ();
          if (pause <= 0)
            {
              const int rc = nats_ask_again (ctx, w);
              if (rc != DP_OK)
                return rc;
              continue;
            }
          slice = pause < slice ? pause : slice;
        }
      else if (ctx->nats.ask_open && !ctx->nats.ask_sure)
        {
          const int rc = nats_ask_sure (ctx, w);
          if (rc != DP_OK)
            return rc;
          slice = nats_wait_next (w);
        }

      natsStatus s;
      if (ctx->nats.role == DP_ROLE_REQ)
        {
          s = nats_next_answer (ctx, sub, out, slice);
          if (s == NATS_NO_RESPONDERS)
            continue;
          if (s == NATS_OK && atomic_load (&ctx->failed))
            nats_set_error (ctx, "");
        }
      else
        s = natsSubscription_NextMsg (out, sub, slice);
      if (s != NATS_TIMEOUT)
        return (s == NATS_OK) ? DP_OK : DP_ERR_RECV;

      if ((stop = nats_stop (ctx)) != DP_OK)
        return stop;
      if (dp_interrupt_poll (0))
        return DP_ERR_INTERRUPTED;
    }
}

/* The same, and what it says about the requests that are out: a receive that
   waited and got no answer has given them up, whatever ended it, until an
   answer comes after all. A limit of 0 asks whether one is there. */
static int
nats_next (struct dp_ctx *ctx, natsMsg **out, nats_wait_t *w)
{
  const int rc = nats_wait_msg (ctx, out, w);
  if (rc == DP_OK)
    ctx->nats.ask_given_up = 0;
  else if (ctx->nats.recv_timeout_ms != 0)
    ctx->nats.ask_given_up = 1;
  return rc;
}

/* A REP must answer the request it just received; remember its reply subject.
 */
static void
nats_stash_reply (struct dp_ctx *ctx, natsMsg *m)
{
  free (ctx->nats.last_reply);
  ctx->nats.last_reply = NULL;
  const char *reply    = natsMsg_GetReply (m);
  if (reply)
    ctx->nats.last_reply = strdup (reply);
}

/* Pull the buffer out of a natsMsg and hand it to dp_frame_parse(), which
 * is where the checking lives -- deliberately, so the rules can be tested
 * against a hand-built buffer with no broker in the way (see
 * native/tests/test_stream_wire.c). */
static int
nats_parse_frame (const natsMsg *m, dp_header_t *hdr, dp_chunk_t *chunk,
                  int *chunked, const char **body, size_t *body_len)
{
  const char *d   = natsMsg_GetData ((natsMsg *)m);
  int         len = natsMsg_GetDataLength ((natsMsg *)m);
  if (!d || len < 0)
    return DP_ERR_INVALID;

  const void *b = NULL;
  int rc = dp_frame_parse (d, (size_t)len, hdr, chunk, chunked, &b, body_len);
  if (rc == DP_OK)
    *body = (const char *)b;
  return rc;
}

/* Wrap a reassembled payload as a doppler-owned message. */
static int
nats_owned_msg (char *buf, const dp_header_t *fh, dp_msg_t **out_msg,
                dp_header_t *out_hdr)
{
  dp_msg_t *msg = (dp_msg_t *)malloc (sizeof (dp_msg_t));
  if (!msg)
    {
      free (buf);
      return DP_ERR_MEMORY;
    }
  msg->owner       = DP_MSG_OWNED;
  msg->link        = NULL; /* owns its buffer: no context to outlive */
  msg->u.owned.ptr = buf;
  msg->u.owned.len = fh->payload_bytes;
  msg->data_offset = 0;
  msg->kind        = (dp_frame_kind_t)fh->kind;
  msg->format      = (dp_sample_type_t)fh->format;
  msg->num_samples = fh->num_samples;
  *out_msg         = msg;
  if (out_hdr)
    *out_hdr = *fh;
  return DP_OK;
}

static void
nats_owes_locked (struct dp_ctx *ctx)
{
  natsConnection *conn = (natsConnection *)ctx->nats.conn;
  natsMutex_Lock (conn->mu);
  nats_owes (ctx);
  natsMutex_Unlock (conn->mu);
}

/* Acknowledge a work queue's message, which nothing confirms. Noted before,
   for the connection may break right behind it, and again after it, for a
   flush on another thread may have come between. Not in one go: nats.c takes
   locks of its own in there. */
static natsStatus
nats_ack (struct dp_ctx *ctx, natsMsg *m)
{
  nats_owes_locked (ctx);
  const natsStatus s = natsMsg_Ack (m, NULL);
  nats_owes_locked (ctx);
  return s;
}

int
dp__nats_recv_signal (struct dp_ctx *ctx, dp_msg_t **out_msg,
                      dp_header_t *out_hdr)
{
  /* One message at a time until a whole frame is in hand. Each chunk of a
     large PUB frame is fed to the reassembler (stream_core.c), whose state
     outlives this call: a timeout between chunks keeps the frame in
     progress for the next receive, and a chunk of a different frame starts
     that frame rather than being thrown away (#2010). */
  nats_wait_t wait = nats_wait_begin (ctx);
  for (;;)
    {
      natsMsg *m  = NULL;
      int      rc = nats_next (ctx, &m, &wait);
      if (rc != DP_OK)
        {
          if (rc == DP_ERR_TIMEOUT && ctx->nats.reasm.buf)
            ctx->nats.reasm.stats.mid_frame_timeouts++;
          return rc;
        }

      dp_header_t hdr;
      dp_chunk_t  chunk    = { 0 };
      int         chunked  = 0;
      const char *body     = NULL;
      size_t      body_len = 0;

      rc = nats_parse_frame (m, &hdr, &chunk, &chunked, &body, &body_len);
      if (rc != DP_OK)
        {
          /* A frame nothing can parse is not work, and on an explicit-ack work
             queue leaving it unacked blocks the queue for everyone, forever:
             it redelivers every AckWait, is never removed, and occupies one of
             MaxAckPending's slots until they are all gone. This is the hazard
             the EOS branch below documents, in its other form -- there because
             the caller is handed no message to ack with, here because no
             consumer can ever succeed at this one.

             Term, not Ack: Ack means "processed", and this was not. Term tells
             the server not to redeliver regardless of MaxDeliver, which is the
             only thing that lets the queue move past it.

             The error is still returned rather than skipping to the next
             frame, so a corrupt frame is REPORTED instead of silently
             swallowed -- the queue drains and the caller learns. That is the
             trade this makes: an unparseable frame is dropped, which is a real
             loss if the parser is ever the thing at fault, and the alternative
             is a queue that no consumer can use again.

             Measured 2026-08-28: two long-lived `dp-chain-*` work queues had
             accumulated frames an older build wrote, and every recv against
             them failed instantly and permanently -- a fresh subject on the
             same broker and build round-tripped fine. */
          if (ctx->nats.role == DP_ROLE_PULL)
            (void)natsMsg_Term (m, NULL);
          natsMsg_Destroy (m);
          return rc;
        }

      if (ctx->nats.role == DP_ROLE_REP)
        nats_stash_reply (ctx, m);

      /* End of stream is a STATEMENT, so it is reported rather than handed
         back as an empty frame a caller would have to recognise for itself.
         Checked here -- after the envelope is validated, before anything
         sizes a payload -- because an EOS frame has no format and no
         samples, so the element-size arithmetic below has nothing to work
         with. */
      if ((dp_frame_kind_t)hdr.kind == DP_KIND_EOS)
        {
          /* The publisher has finished, so a frame still in progress lost
             a chunk and never will complete: give it up, counted. */
          dp_reasm_unchunked (&ctx->nats.reasm, &hdr);
          if (out_hdr)
            memcpy (out_hdr, &hdr, sizeof (dp_header_t));
          /* Ack it HERE, which is the one place that can. PULL is an
             explicit-ack consumer on a work-queue stream, and the caller is
             handed no message -- so if this frame is not acked now, nothing
             can ever ack it: it redelivers every AckWait forever and is never
             removed from the stream, and the NEXT run against the subject
             opens onto an ending that belongs to the previous one. The other
             roles have no ack to give. */
          if (ctx->nats.role == DP_ROLE_PULL)
            (void)nats_ack (ctx, m);
          natsMsg_Destroy (m);
          *out_msg = NULL;
          return DP_ERR_EOF;
        }

      /* Large fan-out frames arrive as several chunks: feed this one to the
       * reassembler, and keep reading until a frame completes. (PULL never
       * chunks: the work-queue carries whole frames.) */
      if (chunked && ctx->nats.role != DP_ROLE_PULL)
        {
          int         complete = 0;
          char       *frame    = NULL;
          dp_header_t fh;
          rc = dp_reasm_feed (&ctx->nats.reasm, &hdr, &chunk, body, body_len,
                              &complete, &frame, &fh);
          natsMsg_Destroy (m); /* the reassembler copied what it needed */
          if (rc == DP_ERR_MEMORY)
            return rc;
          if (complete)
            return nats_owned_msg (frame, &fh, out_msg, out_hdr);
          continue; /* placed, or a chunk no frame could hold (counted) */
        }

      /* Single message: zero-copy, data lives in the natsMsg past the
         header. With one publisher per subject, an unchunked frame of the
         SAME stream after a chunked one proves that one lost a chunk: give
         it up, counted, rather than hold its buffer and call every idle
         timeout a mid-frame one. Another type's frame on the base leaves
         it alone. */
      dp_reasm_unchunked (&ctx->nats.reasm, &hdr);
      dp_msg_t *msg = (dp_msg_t *)malloc (sizeof (dp_msg_t));
      if (!msg)
        {
          natsMsg_Destroy (m);
          return DP_ERR_MEMORY;
        }
      msg->owner       = DP_MSG_NATS;
      msg->u.nats      = m;
      msg->link        = link_retain (ctx->nats.link);
      msg->data_offset = (size_t)(body - natsMsg_GetData (m));
      msg->kind        = (dp_frame_kind_t)hdr.kind;
      msg->format      = (dp_sample_type_t)hdr.format;
      msg->num_samples = hdr.num_samples;

      *out_msg = msg;
      if (out_hdr)
        memcpy (out_hdr, &hdr, sizeof (dp_header_t));
      return DP_OK;
    }
}

int
dp__nats_recv_raw (struct dp_ctx *ctx, dp_msg_t **out_msg, size_t *out_size)
{
  natsMsg    *m    = NULL;
  nats_wait_t wait = nats_wait_begin (ctx);
  int         rc   = nats_next (ctx, &m, &wait);
  if (rc != DP_OK)
    return rc;

  if (ctx->nats.role == DP_ROLE_REP)
    nats_stash_reply (ctx, m);

  dp_msg_t *msg = (dp_msg_t *)malloc (sizeof (dp_msg_t));
  if (!msg)
    {
      natsMsg_Destroy (m);
      return DP_ERR_MEMORY;
    }
  msg->owner       = DP_MSG_NATS;
  msg->u.nats      = m;
  msg->link        = link_retain (ctx->nats.link);
  msg->data_offset = 0;
  msg->kind        = DP_KIND_IQ; /* not meaningful for raw recv */
  msg->format      = DP_CF64;
  msg->num_samples = 0;

  *out_msg  = msg;
  *out_size = (size_t)natsMsg_GetDataLength (m);
  return DP_OK;
}

void
dp__nats_set_recv_timeout (struct dp_ctx *ctx, int timeout_ms)
{
  ctx->nats.recv_timeout_ms = timeout_ms;
}

/* =========================================================================
 * dp_msg accessors for DP_MSG_NATS
 * ========================================================================= */

void *
dp__nats_msg_data (dp_msg_t *msg)
{
  natsMsg *m = (natsMsg *)msg->u.nats;
  return (void *)((char *)natsMsg_GetData (m) + msg->data_offset);
}

size_t
dp__nats_msg_size (dp_msg_t *msg)
{
  natsMsg *m = (natsMsg *)msg->u.nats;
  return (size_t)natsMsg_GetDataLength (m) - msg->data_offset;
}

void
dp__nats_msg_free (dp_msg_t *msg)
{
  /* natsMsg_Destroy never touches the subscription, so this is safe after
     the context is gone; the link outlives both until the last of them. */
  natsMsg_Destroy ((natsMsg *)msg->u.nats);
  link_release (msg->link);
}

int
dp__nats_msg_ack (dp_msg_t *msg)
{
  dp_msg_link_t *l = msg->link;
  /* Role first, and without the lock: it is fixed when the link is created,
     before any message can hold it. A core-NATS message has nothing to
     acknowledge, so its ack is DP_OK whether or not its context is still
     open -- the same answer a reassembled frame from that context gets. */
  if (l->role != DP_ROLE_PULL)
    return DP_OK;
  /* The hold is what keeps the subscription nats.c reads: the publish can
     block on a full socket, so no lock is held across it (#4122). */
  dp_mutex_lock (&l->mu);
  struct dp_ctx *ctx = l->ctx;
  int            rc  = l->closed ? DP_ERR_CLOSED : dp__nats_ctx_retain (ctx);
  dp_mutex_unlock (&l->mu);
  if (rc != DP_OK)
    return rc; /* the broker redelivers it: ack before close */
  rc = nats_ack (ctx, (natsMsg *)msg->u.nats) == NATS_OK ? DP_OK : DP_ERR_SEND;
  (void)dp__nats_ctx_release (ctx);
  return rc;
}
