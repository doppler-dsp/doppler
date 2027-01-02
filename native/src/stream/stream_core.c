#include "doppler/dp_isotime.h"
#include "doppler/stream/stream.h"
#include "stream_internal.h"

#include "doppler/dp_complex.h"
#include "doppler/dp_interrupt.h"
#include <signal.h>
#include <stddef.h> /* offsetof — the wire-layout assertions */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* =========================================================================
 * dp_msg_t — zero-copy message accessors (dispatch on how the buffer is owned)
 * ========================================================================= */

void *
dp_msg_data (dp_msg_t *msg)
{
  if (!msg)
    return NULL;
  switch (msg->owner)
    {
    case DP_MSG_NATS:
      return dp__nats_msg_data (msg);
    case DP_MSG_OWNED:
      return (char *)msg->u.owned.ptr + msg->data_offset;
    default:
      return NULL;
    }
}

size_t
dp_msg_size (dp_msg_t *msg)
{
  if (!msg)
    return 0;
  switch (msg->owner)
    {
    case DP_MSG_NATS:
      return dp__nats_msg_size (msg);
    case DP_MSG_OWNED:
      return msg->u.owned.len - msg->data_offset;
    default:
      return 0;
    }
}

size_t
dp_msg_num_samples (dp_msg_t *msg)
{
  return msg ? msg->num_samples : 0;
}

dp_sample_type_t
dp_msg_sample_type (dp_msg_t *msg)
{
  return msg ? msg->format : DP_CF64;
}

dp_frame_kind_t
dp_msg_kind (dp_msg_t *msg)
{
  return msg ? msg->kind : DP_KIND_IQ;
}

int
dp_msg_ack (dp_msg_t *msg)
{
  if (!msg)
    return DP_ERR_INVALID;
  if (msg->owner == DP_MSG_NATS)
    return dp__nats_msg_ack (msg);
  return DP_OK; /* core-NATS / reassembled: nothing to ack */
}

void
dp_msg_free (dp_msg_t *msg)
{
  if (!msg)
    return;
  switch (msg->owner)
    {
    case DP_MSG_NATS:
      dp__nats_msg_free (msg);
      break;
    case DP_MSG_OWNED:
      free (msg->u.owned.ptr);
      break;
    }
  free (msg);
}

/* =========================================================================
 * Utilities
 * ========================================================================= */

uint64_t
dp_get_timestamp_ns (void)
{
  /* dp_isotime_wall is the header-only portable wall clock (C11
     timespec_get on Windows): no link dependency for the many targets that
     embed stream_core_obj (#1575). */
  struct timespec ts = { 0, 0 }; /* a failed read leaves 0: "unset" */
  (void)dp_isotime_wall (&ts);
  return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

/* The wire layout is a promise, so the compiler holds it. Every one of
   these was true before and asserted nowhere: the previous header's size
   was whatever padding produced, and its documented `version` value
   disagreed with the one actually written. */
_Static_assert (sizeof (dp_header_t) == 64, "dp_header_t must be 64 bytes");
_Static_assert (sizeof (dp_chunk_t) == 24, "dp_chunk_t must be 24 bytes");
_Static_assert (offsetof (dp_header_t, magic) == 0, "magic at 0");
_Static_assert (offsetof (dp_header_t, data_rep) == 8, "data_rep at 8");
_Static_assert (offsetof (dp_header_t, format) == 12, "format at 12");
_Static_assert (offsetof (dp_header_t, kind) == 14, "kind at 14");
_Static_assert (offsetof (dp_header_t, version) == 16, "version at 16");
_Static_assert (offsetof (dp_header_t, flags) == 18, "flags at 18");
_Static_assert (offsetof (dp_header_t, payload_bytes) == 20, "payload at 20");
_Static_assert (offsetof (dp_header_t, sequence) == 24, "sequence at 24");
_Static_assert (offsetof (dp_header_t, timestamp_ns) == 32, "timestamp at 32");
_Static_assert (offsetof (dp_header_t, sample_rate) == 40, "fs at 40");
_Static_assert (offsetof (dp_header_t, center_freq) == 48, "fc at 48");
_Static_assert (offsetof (dp_header_t, num_samples) == 56, "n at 56");

size_t
dp_sample_size (dp_sample_type_t type)
{
  return dp_format_size (type); /* the one table, in dp_format.h */
}

int
dp_sample_type_is_valid (dp_sample_type_t type)
{
  return dp_format_is_valid (type);
}

size_t
dp_element_size (dp_frame_kind_t kind, dp_sample_type_t format)
{
  switch (kind)
    {
    case DP_KIND_IQ:
      return dp_format_size (format);
    case DP_KIND_TLM:
      return 16; /* one packed dp_tlm_rec_t per record */
    default:
      return 0;
    }
}

const char *
dp_sample_type_str (dp_sample_type_t type)
{
  switch (type)
    {
    case DP_CI8:
      return "CI8";
    case DP_CI16:
      return "CI16";
    case DP_CI32:
      return "CI32";
    case DP_CF32:
      return "CF32";
    case DP_CF64:
      return "CF64";
    default:
      return "UNKNOWN";
    }
}

double
dp_mean_power (dp_sample_type_t format, const void *data, size_t n)
{
  double fs = dp_format_full_scale (format);
  if (!data || n == 0 || fs == 0.0)
    return 0.0;

  /* Normalising the integer formats by full scale is what makes the answer
     comparable across the wire types: a caller that does not care which one
     it got still gets a number that means the same thing. */
  double inv = 1.0 / fs;
  double p   = 0.0;

  switch (format)
    {
    case DP_CF64:
      {
        const double _Complex *x = (const double _Complex *)data;
        for (size_t i = 0; i < n; i++)
          {
            double re = creal (x[i]), im = cimag (x[i]);
            p += re * re + im * im;
          }
        break;
      }
    case DP_CF32:
      {
        const float _Complex *x = (const float _Complex *)data;
        for (size_t i = 0; i < n; i++)
          {
            double re = (double)crealf (x[i]), im = (double)cimagf (x[i]);
            p += re * re + im * im;
          }
        break;
      }
    case DP_CI32:
      {
        const int32_t *x = (const int32_t *)data;
        for (size_t i = 0; i < n; i++)
          {
            double re = (double)x[2 * i] * inv,
                   im = (double)x[2 * i + 1] * inv;
            p += re * re + im * im;
          }
        break;
      }
    case DP_CI16:
      {
        const int16_t *x = (const int16_t *)data;
        for (size_t i = 0; i < n; i++)
          {
            double re = (double)x[2 * i] * inv,
                   im = (double)x[2 * i + 1] * inv;
            p += re * re + im * im;
          }
        break;
      }
    case DP_CI8:
      {
        const int8_t *x = (const int8_t *)data;
        for (size_t i = 0; i < n; i++)
          {
            double re = (double)x[2 * i] * inv,
                   im = (double)x[2 * i + 1] * inv;
            p += re * re + im * im;
          }
        break;
      }
    default:
      return 0.0;
    }

  return p / (double)n;
}

double
dp_msg_mean_power (dp_msg_t *msg)
{
  if (!msg || dp_msg_kind (msg) != DP_KIND_IQ)
    return 0.0; /* telemetry records are not samples */
  return dp_mean_power (dp_msg_sample_type (msg), dp_msg_data (msg),
                        dp_msg_num_samples (msg));
}

/* A chunk's frame identity: its header without the per-chunk fields. */
static dp_header_t
reasm_key (const dp_header_t *hdr)
{
  dp_header_t key   = *hdr;
  key.payload_bytes = 0;
  key.num_samples   = 0;
  return key;
}

void
dp_reasm_reset (dp_reasm_t *r)
{
  if (!r)
    return;
  free (r->buf);
  free (r->seen);
  r->buf      = NULL;
  r->seen     = NULL;
  r->received = 0;
}

void
dp_reasm_abandon (dp_reasm_t *r)
{
  if (!r || !r->buf)
    return;
  dp_reasm_reset (r);
  r->stats.abandoned++;
}

void
dp_reasm_unchunked (dp_reasm_t *r, const dp_header_t *hdr)
{
  if (!r || !r->buf || !hdr)
    return;
  /* Only a frame of the frame in progress's OWN stream says anything about
     it. Its subject is iq.<base>.<type>, and kind and format name the
     type; a SUB hears every type on its base, so a TLM16 or other-format
     publisher there is a different subject, and its frames leave this one
     alone. An end-of-stream names no stream (format 0; #2039), and the
     receiver already ends on any EOS on the base -- recv returns
     DP_ERR_EOF -- so it ends the frame in progress too. */
  if (hdr->kind == DP_KIND_EOS
      || (hdr->kind == r->key.kind && hdr->format == r->key.format))
    dp_reasm_abandon (r);
}

int
dp_reasm_feed (dp_reasm_t *r, const dp_header_t *hdr, const dp_chunk_t *chunk,
               const void *body, size_t body_len, int *complete, char **frame,
               dp_header_t *frame_hdr)
{
  if (!r || !hdr || !chunk || !complete || !frame || !frame_hdr
      || (body_len && !body))
    return DP_ERR_INVALID;
  *complete = 0;

  /* A chunk that no frame could hold is dropped by itself: it says nothing
     about the frame in progress, which stays as it was. Every bound by
     subtraction or division, never a sum that can wrap (#2016). The total
     is capped where the sender caps it: payload_bytes is 32-bit, and a
     frame above UINT32_MAX is refused with DP_ERR_TOO_LARGE before it is
     ever chunked. So a forged total can neither ask malloc for an
     arbitrary size nor outgrow the header that describes it. */
  size_t elem = dp_element_size ((dp_frame_kind_t)hdr->kind,
                                 (dp_sample_type_t)hdr->format);
  if (elem == 0 || chunk->count == 0 || chunk->index >= chunk->count
      || chunk->total_bytes > UINT32_MAX || chunk->total_bytes % elem != 0
      || chunk->offset > chunk->total_bytes
      || body_len > chunk->total_bytes - chunk->offset)
    {
      r->stats.rejected++;
      return DP_ERR_INVALID;
    }

  /* Whose chunk is it? The frame in progress, or a different one. A
     different one is only taken -- and the frame in progress abandoned for
     it -- once it has passed the grid check below as a frame of its own:
     a chunk no frame could hold must not cost a good frame (#2010). */
  dp_header_t key  = reasm_key (hdr);
  int         same = r->buf && memcmp (&key, &r->key, sizeof key) == 0
                     && chunk->count == r->shape.count
                     && chunk->total_bytes == r->shape.total_bytes;

  /* The grid. A frame's first chunk fixes the stride: every chunk but the
     last is exactly S bytes, the last is what remains, and chunk i starts
     at i*S. Checked by division, so a forged offset cannot wrap. */
  uint64_t stride = 0;
  if (same)
    stride = r->stride;
  else if (chunk->index + 1 < chunk->count)
    stride = (uint64_t)body_len; /* a full chunk */
  else if (chunk->index > 0 && chunk->offset % chunk->index == 0)
    stride = chunk->offset / chunk->index; /* the last: offset = i*S */
  else
    stride = chunk->total_bytes; /* the only chunk */
  int last = (chunk->index + 1 == chunk->count);
  int fits
      = stride > 0
        && (chunk->total_bytes + stride - 1) / stride == chunk->count
        && (chunk->index == 0 ? chunk->offset == 0
                              : (chunk->offset % stride == 0
                                 && chunk->offset / stride == chunk->index))
        && (last ? (uint64_t)body_len == chunk->total_bytes - chunk->offset
                 : (uint64_t)body_len == stride);
  if (!fits)
    {
      r->stats.rejected++;
      return DP_ERR_INVALID;
    }

  /* A different frame that could be whole: the one in progress can no
     longer complete from this stream of chunks, so it is abandoned -- and
     THIS chunk starts the next frame instead of going down with it. */
  if (!same)
    dp_reasm_abandon (r);

  if (!r->buf)
    {
      size_t total = (size_t)chunk->total_bytes;
      r->buf       = (char *)malloc (total ? total : 1);
      r->seen      = (unsigned char *)calloc ((size_t)chunk->count, 1);
      if (!r->buf || !r->seen)
        {
          dp_reasm_reset (r);
          return DP_ERR_MEMORY;
        }
      r->key          = key;
      r->shape        = *chunk;
      r->shape.index  = 0;
      r->shape.offset = 0;
      r->stride       = stride;
      r->received     = 0;
    }

  if (!r->seen[chunk->index]) /* a redelivered chunk is a no-op */
    {
      if (body_len)
        memcpy (r->buf + chunk->offset, body, body_len);
      r->seen[chunk->index] = 1;
      r->received++;
    }
  if (r->received < r->shape.count)
    return DP_OK;

  /* Complete: hand the buffer over with a clean, unchunked header. */
  *frame     = r->buf;
  *frame_hdr = r->key;
  frame_hdr->flags &= (uint16_t)~DP_FLAG_CHUNKED;
  frame_hdr->num_samples   = r->shape.total_bytes / elem;
  frame_hdr->payload_bytes = (uint32_t)r->shape.total_bytes;
  r->buf                   = NULL; /* now the caller's */
  dp_reasm_reset (r);
  *complete = 1;
  return DP_OK;
}

/* Every check a receiver makes on an arriving frame, over a plain buffer.
 *
 * In the core rather than beside the transport because none of it is about
 * NATS: it is the format's own rules, it is the part that decides whether a
 * length can be trusted, and a caller with a buffer -- a test, a different
 * transport, a tool -- must be able to run it. The v1 receiver checked the
 * magic and nothing else, which is how a header claiming more samples than
 * its message carried produced an out-of-bounds read on both faces. */
int
dp_frame_parse (const void *buf, size_t len, dp_header_t *hdr,
                dp_chunk_t *chunk, int *chunked, const void **body,
                size_t *body_len)
{
  if (!buf || !hdr || !chunk || !chunked || !body || !body_len)
    return DP_ERR_INVALID;
  if (len < sizeof (*hdr))
    return DP_ERR_INVALID;

  const char *d = (const char *)buf;
  memcpy (hdr, d, sizeof (*hdr));

  if (hdr->magic != DP_STREAM_MAGIC)
    return DP_ERR_INVALID; /* not ours, or the opposite byte order */
  if (hdr->version != DP_WIRE_VERSION)
    return DP_ERR_INVALID;
  if (hdr->flags & (uint16_t)~DP_FLAG_KNOWN)
    return DP_ERR_INVALID; /* a block we do not know moves the payload */
  if (memcmp (hdr->data_rep, dp_host_rep (), 4) != 0)
    return DP_ERR_INVALID; /* the magic implies this; say it anyway */

  size_t fixed = sizeof (*hdr);
  *chunked     = (hdr->flags & DP_FLAG_CHUNKED) ? 1 : 0;
  if (*chunked)
    {
      if (len < fixed + sizeof (*chunk))
        return DP_ERR_INVALID;
      memcpy (chunk, d + fixed, sizeof (*chunk));
      fixed += sizeof (*chunk);
    }

  size_t avail = len - fixed;
  if (hdr->payload_bytes != avail)
    return DP_ERR_INVALID; /* the header's claim vs the transport's truth */

  /* End of stream carries nothing, so the element-size question does not
     apply to it -- but "does not apply" is not "unchecked": a frame that
     says it is an ending and still claims a payload is refused. */
  if ((dp_frame_kind_t)hdr->kind == DP_KIND_EOS)
    {
      /* Every field the kind fixes is CHECKED, not merely documented:
         `format` is part of that claim, so a frame that says it is an
         ending and also names a sample type is refused like one that
         claims a payload. Otherwise the one kind that skips the
         element-size arithmetic would be the one kind whose format
         nothing ever looks at. */
      if (avail != 0 || hdr->num_samples != 0 || hdr->format != 0)
        return DP_ERR_INVALID;
    }
  else
    {
      /* By division, never `num_samples * elem`: num_samples is the
         sender's claim, and the product wraps in 64 bits. A CF32 frame
         claiming 2^61 + 512 samples over a 4096-byte payload multiplies
         back to exactly 4096, and dp_msg_num_samples() would then report
         a count no buffer holds. avail is bounded by the transport, so
         dividing it cannot overflow. */
      size_t elem = dp_element_size ((dp_frame_kind_t)hdr->kind,
                                     (dp_sample_type_t)hdr->format);
      if (elem == 0 || avail % elem != 0 || hdr->num_samples != avail / elem)
        return DP_ERR_INVALID;
    }

  *body     = d + fixed;
  *body_len = avail;
  return DP_OK;
}

/* The interrupt primitive moved to native/src/dp_interrupt.c so a core-only
   build -- a file writer, a ring buffer, no NATS -- can link it. Nothing was
   rewritten: it never had a NATS dependency. What stays here are the
   dp_stream_* spellings, which are DEPRECATED and forward to it verbatim.
   They are removed once their callers migrate; see
   docs/design/io-termination.md. */

void
dp_stream_interrupt (void)
{
  dp_interrupt ();
}

void
dp_stream_resume (void)
{
  dp_resume ();
}

int
dp_stream_interrupted (void)
{
  return dp_interrupted ();
}

void
dp_stream_set_interrupt_latency_ms (unsigned ms)
{
  dp_set_interrupt_latency_ms (ms);
}

unsigned
dp_stream_interrupt_latency_ms (void)
{
  return dp_interrupt_latency_ms ();
}

int
dp_stream_interrupt_on_signal (int sig)
{
  return dp_interrupt_on_signal (sig);
}

int
dp_stream_restore_signal (int sig)
{
  return dp_restore_signal (sig);
}

const char *
dp_host_rep (void)
{
  /* Derived, not declared: the same union trick a reader would use, so a
     build on a big-endian target tags its frames honestly instead of
     inheriting a constant nobody revisited. */
  const uint16_t one = 1u;
  return (*(const unsigned char *)&one) ? DP_REP_LE : DP_REP_BE;
}

const char *
dp_ctx_last_error (const dp_pub_t *ctx)
{
  return (ctx && atomic_load (&ctx->failed)) ? ctx->last_error : "";
}

int
dp_sub_reasm_stats (const dp_sub_t *ctx, dp_reasm_stats_t *out)
{
  if (!ctx || !out)
    return DP_ERR_INVALID;
  *out = ctx->nats.reasm.stats;
  return DP_OK;
}

int
dp_ctx_retain (dp_pub_t *ctx)
{
  return ctx ? dp__nats_ctx_retain (ctx) : DP_ERR_INVALID;
}

int
dp_ctx_release (dp_pub_t *ctx)
{
  return ctx ? dp__nats_ctx_release (ctx) : DP_OK;
}

/* Every call that uses the transport runs as
 *
 *   int rc = dp_ctx_retain (ctx);      refuses NULL and a closed context
 *   if (rc != DP_OK) return rc;
 *   rc = <the call>;
 *   dp_ctx_release (ctx);
 *
 * so a destroy on another thread cannot free the context under it (#2063):
 * the free is the last holder's, and that may be the call. */

int
dp_ctx_delete_stream (dp_pub_t *ctx)
{
  int rc = dp_ctx_retain (ctx);
  if (rc != DP_OK)
    return rc;
  rc = dp__nats_delete_stream (ctx);
  (void)dp_ctx_release (ctx);
  return rc;
}

const char *
dp_strerror (int err)
{
  switch (err)
    {
    case DP_OK:
      return "Success";
    case DP_ERR_INIT:
      return "Initialization error";
    case DP_ERR_SEND:
      return "Send error";
    case DP_ERR_RECV:
      return "Receive error";
    case DP_ERR_INVALID:
      return "Invalid argument";
    case DP_ERR_TIMEOUT:
      return "Timeout";
    case DP_ERR_MEMORY:
      return "Memory allocation error";
    case DP_ERR_TOO_LARGE:
      return "Frame exceeds transport max_payload";
    case DP_ERR_INTERRUPTED:
      return "Interrupted by dp_stream_interrupt";
    case DP_ERR_CLOSED:
      return "Context is draining or closed";
    case DP_ERR_NO_REPLIER:
      return "Not sent: the request before still waits, receive its answer "
             "first";
    case DP_ERR_EOF:
      return "End of stream: the sender has finished";
    default:
      return "Unknown error";
    }
}

/* =========================================================================
 * Shared framing funnels — backend-agnostic header construction, delegating
 * the actual transport I/O to the NATS implementation (stream_nats.c).
 * ========================================================================= */

static struct dp_ctx *
ctx_create (dp_role_t role, const char *endpoint, dp_frame_kind_t kind,
            dp_sample_type_t format)
{
  if (!endpoint)
    return NULL;
  /* A socket declares what it will send at construction, so an invalid
     format is refused here rather than at the first send -- which is also
     where a retired or unknown code is caught. */
  if (kind == DP_KIND_IQ && !dp_sample_type_is_valid (format))
    return NULL;
  return dp__nats_ctx_create (role, endpoint, kind, format);
}

static int
ctx_destroy (struct dp_ctx *ctx)
{
  return ctx ? dp__nats_ctx_destroy (ctx) : DP_OK;
}

static int
send_signal (struct dp_ctx *ctx, const void *samples, size_t num_samples,
             double sample_rate, double center_freq, dp_sample_type_t type)
{
  if (!ctx)
    return DP_ERR_INVALID;

  /* The override is this send's, sent or refused: taken before the first
     return that could leave it for the next send. */
  const int stamped           = ctx->timestamp_override_set;
  ctx->timestamp_override_set = 0;

  if (!samples || num_samples == 0)
    return DP_ERR_INVALID;

  size_t elem = dp_element_size (ctx->kind, type);
  if (elem == 0)
    return DP_ERR_INVALID;

  /* payload_bytes is 32-bit by design: a frame this large cannot cross any
     broker anyway. The bound is checked BEFORE multiplying, because a
     num_samples near SIZE_MAX wraps the product under it and would put a
     header on the wire whose num_samples its payload does not carry. */
  if (num_samples > UINT32_MAX / elem)
    return DP_ERR_TOO_LARGE;
  size_t data_size = num_samples * elem;

  int rc = dp_ctx_retain (ctx);
  if (rc != DP_OK)
    return rc;

  dp_header_t header = { 0 };
  header.magic       = DP_STREAM_MAGIC;
  memcpy (header.data_rep, dp_host_rep (), 4);
  header.format        = (uint16_t)(ctx->kind == DP_KIND_IQ ? type : 0);
  header.kind          = (uint16_t)ctx->kind;
  header.version       = DP_WIRE_VERSION;
  header.flags         = 0;
  header.payload_bytes = (uint32_t)data_size;
  header.sequence      = ctx->sequence++;
  header.timestamp_ns
      = stamped ? ctx->timestamp_override_ns : dp_get_timestamp_ns ();
  header.sample_rate = sample_rate;
  header.center_freq = center_freq;
  header.num_samples = num_samples;

  rc = dp__nats_send_signal (ctx, &header, samples, data_size);
  (void)dp_ctx_release (ctx);
  return rc;
}

void
dp_ctx_set_timestamp_ns (dp_pub_t *ctx, uint64_t timestamp_ns)
{
  if (!ctx)
    return;
  ctx->timestamp_override_ns  = timestamp_ns;
  ctx->timestamp_override_set = 1;
}

static int
recv_signal (struct dp_ctx *ctx, dp_msg_t **out_msg, dp_header_t *out_hdr)
{
  if (!ctx || !out_msg)
    return DP_ERR_INVALID;
  int rc = dp_ctx_retain (ctx);
  if (rc != DP_OK)
    return rc;
  rc = dp__nats_recv_signal (ctx, out_msg, out_hdr);
  (void)dp_ctx_release (ctx);
  return rc;
}

static int
recv_raw (struct dp_ctx *ctx, dp_msg_t **out_msg, size_t *out_size)
{
  if (!ctx || !out_msg || !out_size)
    return DP_ERR_INVALID;
  int rc = dp_ctx_retain (ctx);
  if (rc != DP_OK)
    return rc;
  rc = dp__nats_recv_raw (ctx, out_msg, out_size);
  (void)dp_ctx_release (ctx);
  return rc;
}

static int
send_raw (struct dp_ctx *ctx, const void *data, size_t size)
{
  if (!ctx || !data || size == 0)
    return DP_ERR_INVALID;
  int rc = dp_ctx_retain (ctx);
  if (rc != DP_OK)
    return rc;
  rc = dp__nats_send_raw (ctx, data, size);
  (void)dp_ctx_release (ctx);
  return rc;
}

static void
set_recv_timeout (struct dp_ctx *ctx, int timeout_ms)
{
  if (!ctx)
    return;
  dp__nats_set_recv_timeout (ctx, timeout_ms);
}

/* =========================================================================
 * PUB/SUB
 * ========================================================================= */

dp_pub_t *
dp_pub_create (const char *endpoint, dp_sample_type_t sample_type)
{
  return ctx_create (DP_ROLE_PUB, endpoint, DP_KIND_IQ, sample_type);
}

int
dp_pub_send_ci32 (dp_pub_t *ctx, const int32_t *samples, size_t num_samples,
                  double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI32);
}

int
dp_pub_send_cf64 (dp_pub_t *ctx, const double _Complex *samples,
                  size_t num_samples, double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CF64);
}

int
dp_pub_send_ci8 (dp_pub_t *ctx, const int8_t *samples, size_t num_samples,
                 double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI8);
}

int
dp_pub_send_ci16 (dp_pub_t *ctx, const int16_t *samples, size_t num_samples,
                  double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI16);
}

int
dp_pub_send_cf32 (dp_pub_t *ctx, const float _Complex *samples,
                  size_t num_samples, double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CF32);
}

int
dp_pub_send_tlm16 (dp_pub_t *ctx, const void *records, size_t num_records,
                   double sample_rate, double center_freq)
{
  return send_signal (ctx, records, num_records, sample_rate, center_freq,
                      (dp_sample_type_t)0);
}

int
dp_pub_send_eos (dp_pub_t *ctx)
{
  int rc = dp_ctx_retain (ctx);
  if (rc != DP_OK)
    return rc;

  /* A statement, not data: no payload, no format, no samples. It does NOT
     go through send_signal, which rejects a zero-length send -- correctly,
     for a frame that is supposed to carry something. */
  dp_header_t header = { 0 };
  header.magic       = DP_STREAM_MAGIC;
  memcpy (header.data_rep, dp_host_rep (), 4);
  header.format               = 0;
  header.kind                 = (uint16_t)DP_KIND_EOS;
  header.version              = DP_WIRE_VERSION;
  header.flags                = 0;
  header.payload_bytes        = 0;
  header.sequence             = ctx->sequence++;
  header.timestamp_ns         = ctx->timestamp_override_set
                                    ? ctx->timestamp_override_ns
                                    : dp_get_timestamp_ns ();
  ctx->timestamp_override_set = 0;
  header.sample_rate          = 0.0;
  header.center_freq          = 0.0;
  header.num_samples          = 0;

  rc = dp__nats_send_signal (ctx, &header, NULL, 0);
  (void)dp_ctx_release (ctx);
  return rc;
}

dp_pub_t *
dp_pub_create_tlm (const char *endpoint)
{
  return ctx_create (DP_ROLE_PUB, endpoint, DP_KIND_TLM, (dp_sample_type_t)0);
}

int
dp_stream_drain (dp_pub_t *ctx, int timeout_ms)
{
  int rc = dp_ctx_retain (ctx);
  if (rc != DP_OK)
    return rc;
  rc = dp__nats_drain (ctx, timeout_ms);
  (void)dp_ctx_release (ctx);
  return rc;
}

int
dp_pub_flush (dp_pub_t *ctx, int timeout_ms)
{
  int rc = dp_ctx_retain (ctx);
  if (rc != DP_OK)
    return rc;
  rc = dp__nats_flush (ctx, timeout_ms);
  (void)dp_ctx_release (ctx);
  return rc;
}

int
dp_pub_destroy (dp_pub_t *ctx)
{
  return ctx_destroy (ctx);
}

dp_sub_t *
dp_sub_create (const char *endpoint)
{
  return ctx_create (DP_ROLE_SUB, endpoint, DP_KIND_IQ, DP_CF64);
}

int
dp_sub_recv (dp_sub_t *ctx, dp_msg_t **msg, dp_header_t *header)
{
  return recv_signal (ctx, msg, header);
}

void
dp_sub_set_timeout (dp_sub_t *ctx, int timeout_ms)
{
  set_recv_timeout (ctx, timeout_ms);
}

int
dp_sub_destroy (dp_sub_t *ctx)
{
  return ctx_destroy (ctx);
}

/* =========================================================================
 * PUSH/PULL
 * ========================================================================= */

dp_push_t *
dp_push_create (const char *endpoint, dp_sample_type_t sample_type)
{
  return ctx_create (DP_ROLE_PUSH, endpoint, DP_KIND_IQ, sample_type);
}

int
dp_push_send_ci32 (dp_push_t *ctx, const int32_t *samples, size_t num_samples,
                   double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI32);
}

int
dp_push_send_cf64 (dp_push_t *ctx, const double _Complex *samples,
                   size_t num_samples, double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CF64);
}

int
dp_push_send_ci8 (dp_push_t *ctx, const int8_t *samples, size_t num_samples,
                  double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI8);
}

int
dp_push_send_ci16 (dp_push_t *ctx, const int16_t *samples, size_t num_samples,
                   double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI16);
}

int
dp_push_send_cf32 (dp_push_t *ctx, const float _Complex *samples,
                   size_t num_samples, double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CF32);
}

dp_pull_t *
dp_pull_create (const char *endpoint)
{
  return ctx_create (DP_ROLE_PULL, endpoint, DP_KIND_IQ, DP_CF64);
}

int
dp_pull_recv (dp_pull_t *ctx, dp_msg_t **msg, dp_header_t *header)
{
  return recv_signal (ctx, msg, header);
}

void
dp_pull_set_timeout (dp_pull_t *ctx, int timeout_ms)
{
  set_recv_timeout (ctx, timeout_ms);
}

int
dp_push_destroy (dp_push_t *ctx)
{
  return ctx_destroy (ctx);
}

int
dp_pull_destroy (dp_pull_t *ctx)
{
  return ctx_destroy (ctx);
}

/* =========================================================================
 * REQ/REP
 * ========================================================================= */

dp_req_t *
dp_req_create (const char *endpoint)
{
  return ctx_create (DP_ROLE_REQ, endpoint, DP_KIND_IQ, DP_CF64);
}

dp_rep_t *
dp_rep_create (const char *endpoint)
{
  return ctx_create (DP_ROLE_REP, endpoint, DP_KIND_IQ, DP_CF64);
}

/* -- Raw-bytes send/recv ------------------------------------------------ */

int
dp_req_send (dp_req_t *ctx, const void *data, size_t size)
{
  return send_raw (ctx, data, size);
}

int
dp_rep_send (dp_rep_t *ctx, const void *data, size_t size)
{
  return send_raw (ctx, data, size);
}

int
dp_req_recv (dp_req_t *ctx, dp_msg_t **msg, size_t *size)
{
  return recv_raw (ctx, msg, size);
}

int
dp_rep_recv (dp_rep_t *ctx, dp_msg_t **msg, size_t *size)
{
  return recv_raw (ctx, msg, size);
}

/* -- Signal-frame send/recv --------------------------------------------- */

int
dp_req_send_ci32 (dp_req_t *ctx, const int32_t *samples, size_t num_samples,
                  double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI32);
}

int
dp_req_send_cf64 (dp_req_t *ctx, const double _Complex *samples,
                  size_t num_samples, double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CF64);
}

int
dp_req_send_ci8 (dp_req_t *ctx, const int8_t *samples, size_t num_samples,
                 double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI8);
}

int
dp_req_send_ci16 (dp_req_t *ctx, const int16_t *samples, size_t num_samples,
                  double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI16);
}

int
dp_req_send_cf32 (dp_req_t *ctx, const float _Complex *samples,
                  size_t num_samples, double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CF32);
}

int
dp_rep_send_ci32 (dp_rep_t *ctx, const int32_t *samples, size_t num_samples,
                  double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI32);
}

int
dp_rep_send_cf64 (dp_rep_t *ctx, const double _Complex *samples,
                  size_t num_samples, double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CF64);
}

int
dp_rep_send_ci8 (dp_rep_t *ctx, const int8_t *samples, size_t num_samples,
                 double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI8);
}

int
dp_rep_send_ci16 (dp_rep_t *ctx, const int16_t *samples, size_t num_samples,
                  double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CI16);
}

int
dp_rep_send_cf32 (dp_rep_t *ctx, const float _Complex *samples,
                  size_t num_samples, double sample_rate, double center_freq)
{
  return send_signal (ctx, samples, num_samples, sample_rate, center_freq,
                      DP_CF32);
}

int
dp_req_recv_signal (dp_req_t *ctx, dp_msg_t **msg, dp_header_t *header)
{
  return recv_signal (ctx, msg, header);
}

int
dp_rep_recv_signal (dp_rep_t *ctx, dp_msg_t **msg, dp_header_t *header)
{
  return recv_signal (ctx, msg, header);
}

/* -- Timeout setters ---------------------------------------------------- */

void
dp_req_set_timeout (dp_req_t *ctx, int timeout_ms)
{
  set_recv_timeout (ctx, timeout_ms);
}

void
dp_rep_set_timeout (dp_rep_t *ctx, int timeout_ms)
{
  set_recv_timeout (ctx, timeout_ms);
}

/* -- Destroy ------------------------------------------------------------ */

int
dp_req_destroy (dp_req_t *ctx)
{
  return ctx_destroy (ctx);
}

int
dp_rep_destroy (dp_rep_t *ctx)
{
  return ctx_destroy (ctx);
}
