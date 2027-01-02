/*
 * dp_tlm_capture_core.c — the boundary drain, owned.
 *
 * Consumer side only.  Nothing here runs on the producer thread and the emit
 * path (inline in dp_tlm/dp_tlm_core.h) is untouched: the whole mechanism is
 * one memcpy per block, on the caller's thread, at the moment the producer is
 * between blocks.  That placement is what makes the capture lossless — see
 * tlm_capture.h for the bound it rests on.
 *
 * The only thread here is the file writer, and it never touches the ring: it
 * consumes a staging buffer the boundary already filled.  So the ring keeps
 * exactly one producer and exactly one consumer at every instant, which is the
 * SPSC contract it has always had.
 */
#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"

#include "cJSON.h"
#include "doppler/dp_thread.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#endif

/* Staging buffers hold several blocks so the writer gets useful-sized writes
 * rather than one syscall per block, but never so many that a wide context on
 * a big block turns into a surprise allocation.  Whatever the multiplier ends
 * up being, a stage always holds at least ONE block — that is what lets a
 * boundary drain in a single dp_tlm_read with no partial-fill bookkeeping. */
#define DP_TLM_CAP_STAGE_BLOCKS 8u
#define DP_TLM_CAP_STAGE_MAX (1u << 20) /* records, ~16 MiB per stage */

/* Memory-mode accumulator seed; grows geometrically from here. */
#define DP_TLM_CAP_ACC_MIN 16384u

struct dp_tlm_capture
{
  dp_tlm_t *tlm;
  size_t    block_samples;
  size_t    bound; /* records one block can emit; sizes everything */

  /* Ping-pong staging.  `active` is the producer-side buffer the boundary
     drains into; the other is either free or held by the writer. */
  dp_tlm_rec_t *stage[2];
  size_t        stage_n[2];
  size_t        stage_cap;
  int           active;

  /* Memory sink (path == NULL): one growing contiguous capture. */
  dp_tlm_rec_t *acc;
  size_t        acc_n;
  size_t        acc_cap;

  /* File sink + its writer thread. */
  FILE       *fp;
  char       *path;
  char       *from; /* the file a loaded one was read from, else NULL */
  dp_thread_t thread;
  dp_mutex_t  mu;
  dp_cond_t   work_cv; /* -> writer: a buffer is pending   */
  dp_cond_t   free_cv; /* -> boundary: the writer is idle  */
  int         pending; /* stage index awaiting write, else -1 */
  int         quit;
  int         werr; /* first writer error, sticky */

  /* Borrowed, not copied: the pipeline's clock is the SSOT for the time base,
     and it may be corrected by dp_sample_clock_track() after we open.  Read
     at close() so the sidecar records the corrected epoch, not a stale one. */
  const dp_sample_clock_t *clock;

  uint64_t dropped_at_open;
  uint64_t dropped;
  size_t   count;
  int      closed;
  int      verdict; /* close()'s result, replayed on a second call */

  double  fs;                      /* from the clock at close; 0: none  */
  int     owns_tlm;                /* a loaded one made its own context */
  uint8_t held[DP_TLM_MAX_PROBES]; /* registers on a cadence, at close  */
};

/* ── sinks ──────────────────────────────────────────────────────────────── */

/* Append `n` records from `src` to the in-memory capture. */
static int
acc_append (dp_tlm_capture_t *c, const dp_tlm_rec_t *src, size_t n)
{
  if (c->acc_n + n > c->acc_cap)
    {
      size_t cap = c->acc_cap ? c->acc_cap : DP_TLM_CAP_ACC_MIN;
      while (cap < c->acc_n + n)
        {
          if (!dp_size_mul (cap, 2, &cap))
            return DP_ERR_MEMORY;
        }
      dp_tlm_rec_t *q = (dp_tlm_rec_t *)dp_reallocn (c->acc, cap, sizeof *q);
      if (!q)
        return DP_ERR_MEMORY;
      c->acc     = q;
      c->acc_cap = cap;
    }
  memcpy (c->acc + c->acc_n, src, n * sizeof *src);
  c->acc_n += n;
  return DP_OK;
}

/* Write one staging buffer out.  Runs on the writer thread in file mode and
   on the caller's thread in memory mode; either way it is the ONLY code that
   consumes a stage, so a stage has one owner at a time. */
static int
sink_write (dp_tlm_capture_t *c, const dp_tlm_rec_t *src, size_t n)
{
  if (n == 0)
    return DP_OK;
  if (!c->fp)
    return acc_append (c, src, n);
  return fwrite (src, sizeof *src, n, c->fp) == n ? DP_OK : DP_ERR_SEND;
}

DP_THREAD_FN (writer_thread, arg)
{
  dp_tlm_capture_t *c = (dp_tlm_capture_t *)arg;
  for (;;)
    {
      dp_mutex_lock (&c->mu);
      while (c->pending < 0 && !c->quit)
        dp_cond_wait (&c->work_cv, &c->mu);
      if (c->pending < 0)
        { /* quit with nothing outstanding */
          dp_mutex_unlock (&c->mu);
          DP_THREAD_RETURN;
        }
      int    idx = c->pending;
      size_t n   = c->stage_n[idx];
      dp_mutex_unlock (&c->mu);

      int rc = sink_write (c, c->stage[idx], n);

      dp_mutex_lock (&c->mu);
      c->stage_n[idx] = 0;
      c->pending      = -1;
      if (rc != DP_OK && c->werr == DP_OK)
        c->werr = rc;
      dp_cond_signal (&c->free_cv);
      dp_mutex_unlock (&c->mu);
    }
}

/* Hand the active stage to the sink and switch to the other one.
 *
 * In file mode this WAITS for the writer to release the other buffer, and
 * that wait is the whole backpressure story: when the disk cannot keep up the
 * block boundary stalls, the producer stalls with it, and not one record is
 * lost.  Blocking here is safe because the producer is between blocks. */
static int
swap_stage (dp_tlm_capture_t *c)
{
  if (c->stage_n[c->active] == 0)
    return DP_OK;

  if (!c->fp)
    { /* memory mode: no thread, no handoff — append and reuse the buffer */
      int rc = sink_write (c, c->stage[c->active], c->stage_n[c->active]);
      c->stage_n[c->active] = 0;
      return rc;
    }

  dp_mutex_lock (&c->mu);
  while (c->pending >= 0 && c->werr == DP_OK)
    dp_cond_wait (&c->free_cv, &c->mu);
  int rc = c->werr;
  if (rc == DP_OK)
    {
      c->pending = c->active;
      c->active ^= 1;
      dp_cond_signal (&c->work_cv);
    }
  dp_mutex_unlock (&c->mu);
  return rc;
}

/* ── sizing ─────────────────────────────────────────────────────────────── */

static size_t
stage_cap_for (size_t bound)
{
  size_t mult = DP_TLM_CAP_STAGE_BLOCKS;
  while (mult > 1 && bound > DP_TLM_CAP_STAGE_MAX / mult)
    mult /= 2;
  return bound * mult;
}

/* Grow the ring and both staging buffers to accommodate `bound` records per
   block.  Called at open, and again at any boundary where probes have been
   registered since — safe there because the ring is about to be drained and
   the producer is quiescent. */
static int
resize_for (dp_tlm_capture_t *c, size_t bound)
{
  size_t want = stage_cap_for (bound);
  if (want > c->stage_cap)
    {
      /* The writer may be holding stage[1-active]; wait it out rather than
         realloc under its feet.
         NOT gated by a test, and said plainly rather than implied: removing
         this wait leaves the suite green, because firing it needs a probe
         registered mid-run AND the writer still inside fwrite at that exact
         instant, which cannot be scheduled deterministically. It stays as
         defensive code. Normally `pending` is already -1 at a boundary and
         this returns without blocking. */
      if (c->fp)
        {
          dp_mutex_lock (&c->mu);
          while (c->pending >= 0 && c->werr == DP_OK)
            dp_cond_wait (&c->free_cv, &c->mu);
          dp_mutex_unlock (&c->mu);
        }
      for (int i = 0; i < 2; i++)
        {
          dp_tlm_rec_t *q
              = (dp_tlm_rec_t *)dp_reallocn (c->stage[i], want, sizeof *q);
          if (!q)
            return DP_ERR_MEMORY;
          c->stage[i] = q;
        }
      c->stage_cap = want;
    }
  if (dp_tlm_resize (c->tlm, bound) != DP_OK)
    return DP_ERR_MEMORY;
  c->bound = bound;
  return DP_OK;
}

/* ── sidecar ────────────────────────────────────────────────────────────── */

/* A finite number, with a point whatever the program's locale writes, in
   enough digits to read back the same: 9 for a float, 17 for a double. */
static void
put_real (FILE *f, double v, int digits)
{
  char b[40];
  snprintf (b, sizeof b, "%.*g", digits, v);
  char *comma = strchr (b, ',');
  if (comma)
    *comma = '.';
  fputs (b, f);
}

/* Minimal JSON string escaping.  Probe names are ASCII identifiers by
   construction, but a sidecar that can emit invalid JSON for an unexpected
   name is a worse bug than a few lines of escaping. */
static void
json_str (FILE *f, const char *s)
{
  fputc ('"', f);
  for (; *s; s++)
    {
      unsigned char ch = (unsigned char)*s;
      if (ch == '"' || ch == '\\')
        fprintf (f, "\\%c", ch);
      else if (ch < 0x20)
        fprintf (f, "\\u%04x", ch);
      else
        fputc ((int)ch, f);
    }
  fputc ('"', f);
}

/* The samplers by the names the sidecar gives them. */
static const struct
{
  uint32_t    bit;
  const char *name;
} samplers[] = {
  { DP_TLM_LAST, "last" },     { DP_TLM_NEXT, "next" },
  { DP_TLM_CHANGE, "change" }, { DP_TLM_MIN, "min" },
  { DP_TLM_MAX, "max" },       { DP_TLM_MEAN, "mean" },
};

/* Whether a probe on this sampler still has its last value where it has no
   record. The one place that says so: of a capture just closed, and of one
   loaded. */
static int
holds (uint32_t sampler)
{
  return (sampler & (DP_TLM_LAST | DP_TLM_NEXT | DP_TLM_CHANGE)) != 0;
}

/* Write "<path>-meta": everything the raw records cannot carry.  The dtype is
   in there deliberately — with it the file is self-describing, and reading a
   capture needs no doppler code at all. */
static int
write_sidecar (const dp_tlm_capture_t *c)
{
  size_t n    = strlen (c->path) + 6;
  char  *meta = (char *)malloc (n);
  if (!meta)
    return DP_ERR_MEMORY;
  snprintf (meta, n, "%s-meta", c->path);
  FILE *f = fopen (meta, "wb");
  free (meta);
  if (!f)
    return DP_ERR_SEND;

  dp_tlm_stats_t st = dp_tlm_stats (c->tlm);
  fprintf (f, "{\n  \"records\": %zu,\n", c->count);
  fprintf (f, "  \"dropped\": %llu,\n", (unsigned long long)c->dropped);
  fprintf (f, "  \"capacity\": %zu,\n", st.capacity);
  fprintf (f, "  \"block_samples\": %zu,\n", c->block_samples);
  /* The time base, read from the clock NOW so a dp_sample_clock_track()
     correction that landed mid-capture is what gets recorded.  An absent or
     unstated value is OMITTED, never written as a plausible-looking zero:
     "no rate given" and "exactly 0 Hz" must not be the same bytes. */
  if (c->clock)
    {
      if (c->clock->fs != 0.0)
        {
          fputs ("  \"fs\": ", f);
          put_real (f, c->clock->fs, 17);
          fputs (",\n", f);
        }
      /* Gated on has_anchor, NOT on the epoch being non-zero. dp_sample_clock
         _init() captures CLOCK_REALTIME at construction, so an unanchored
         clock always has a plausible-looking epoch -- and it is "now", which
         for a replayed 2019 capture is worse than no timestamp because it
         looks authoritative. Only an epoch adopted from ground truth via
         dp_sample_clock_track() is worth writing down. */
      if (c->clock->has_anchor)
        fprintf (f, "  \"epoch_real_ns\": %llu,\n",
                 (unsigned long long)c->clock->epoch_real_ns);
    }
  fprintf (f, "  \"dtype\": %s,\n", DP_TLM_REC_DTYPE_JSON);
  fprintf (f, "  \"probes\": {");
  size_t np = dp_tlm_probe_count (c->tlm);
  for (size_t i = 0; i < np; i++)
    {
      fprintf (f, "%s\n    ", i ? "," : "");
      json_str (f, dp_tlm_probe_name (c->tlm, (int)i));
      fprintf (f, ": %d", dp_tlm_probe_id_at (c->tlm, i));
    }
  /* What the times mean, without the source: the event each probe is sampled
     on, and how far its filters reach back from it. */
  fprintf (f, "%s},\n  \"probe_enables\": {", np ? "\n  " : "");
  for (size_t i = 0; i < np; i++)
    {
      fprintf (f, "%s\n    ", i ? "," : "");
      json_str (f, c->tlm->probes[i].name);
      fprintf (f, ": ");
      json_str (f, c->tlm->enables[c->tlm->probes[i].enable].name);
    }
  /* Without this a missing record cannot be told from a value that held. */
  fprintf (f, "%s},\n  \"cadences\": {", np ? "\n  " : "");
  const char *sep = "";
  for (size_t i = 0; i < np; i++)
    {
      uint32_t       sampler;
      const uint64_t cadence = dp_tlm_cadence (c->tlm, (int)i, &sampler);
      if (sampler == 0)
        continue;
      size_t k = 0;
      while (samplers[k].bit != sampler)
        k++;
      fprintf (f, "%s\n    ", sep);
      json_str (f, c->tlm->probes[i].name);
      fprintf (f, ": {\"samples\": %llu, \"sampler\": \"%s\"}",
               (unsigned long long)cadence, samplers[k].name);
      sep = ",";
    }
  fprintf (f, "%s}\n}\n", *sep ? "\n  " : "");
  return fclose (f) == 0 ? DP_OK : DP_ERR_SEND;
}

/* ── lifecycle ──────────────────────────────────────────────────────────── */

dp_tlm_capture_t *
dp_tlm_capture_open (dp_tlm_t *t, size_t block_samples, const char *path,
                     const dp_sample_clock_t *clock)
{
  if (!t || block_samples == 0 || t->capture)
    return NULL;
  size_t bound = dp_tlm_block_bound (t, block_samples);
  if (bound == 0)
    return NULL; /* no probes attached: nothing to capture, and no bound */

  dp_tlm_capture_t *c = (dp_tlm_capture_t *)calloc (1, sizeof *c);
  if (!c)
    return NULL;
  c->tlm           = t;
  c->block_samples = block_samples;
  c->pending       = -1;
  c->clock         = clock;

  if (path)
    {
      c->path = (char *)malloc (strlen (path) + 1);
      if (!c->path)
        goto fail;
      strcpy (c->path, path);
      c->fp = fopen (path, "wb");
      if (!c->fp)
        goto fail;
      dp_mutex_init (&c->mu);
      dp_cond_init (&c->work_cv);
      dp_cond_init (&c->free_cv);
    }

  if (resize_for (c, bound) != DP_OK)
    goto fail_threaded;
  if (c->fp && dp_thread_create (&c->thread, writer_thread, c) != 0)
    goto fail_threaded;

  /* Latch the monotonic drop count so `dropped` reports THIS capture. */
  c->dropped_at_open = dp_tlm_dropped (t);
  t->capture         = c;
  /* Register the drain by pointer; see dp_tlm_t.capture_drain. */
  t->capture_drain = dp_tlm_capture_block;
  dp_tlm_restate (t);
  return c;

fail_threaded:
  if (c->fp)
    {
      dp_cond_destroy (&c->free_cv);
      dp_cond_destroy (&c->work_cv);
      dp_mutex_destroy (&c->mu);
    }
fail:
  if (c->fp)
    fclose (c->fp);
  free (c->stage[0]);
  free (c->stage[1]);
  free (c->path);
  free (c);
  return NULL;
}

/* One boundary pass: drain the ring dry, then re-size for the next block.
 *
 * The loop, rather than a single read, is what makes an over-long step
 * survivable: whatever the ring holds ends up staged, swapping buffers as
 * often as it takes.  The bound guarantees ONE iteration suffices in the
 * contract-honouring case.
 *
 * The grow comes AFTER the drain, not before, and that ordering is load
 * bearing: dp_tlm_resize() replaces the ring outright, so growing first would
 * throw away exactly the records this boundary exists to collect. */
static int
drain (dp_tlm_capture_t *c)
{
  for (;;)
    {
      size_t room = c->stage_cap - c->stage_n[c->active];
      if (room == 0)
        {
          int rc = swap_stage (c);
          if (rc != DP_OK)
            return rc;
          continue;
        }
      size_t got = dp_tlm_read (
          c->tlm, room, c->stage[c->active] + c->stage_n[c->active], room);
      if (got == 0)
        break;
      c->stage_n[c->active] += got;
      c->count += got;
    }

  /* Probes registered since the last boundary raise the bound; catch up now,
     with the ring drained and the producer between blocks — the one moment a
     resize is safe. */
  size_t bound = dp_tlm_block_bound (c->tlm, c->block_samples);
  if (bound > c->bound)
    {
      int rc = resize_for (c, bound);
      if (rc != DP_OK)
        return rc;
    }

  /* Hand off early enough that the next block always finds a full block's
     worth of room — the property the single-read fast path relies on. */
  if (c->stage_cap - c->stage_n[c->active] < c->bound)
    return swap_stage (c);
  return DP_OK;
}

int
dp_tlm_capture_block (dp_tlm_capture_t *c)
{
  if (!c || c->closed)
    return DP_ERR_INVALID;
  return drain (c);
}

int
dp_tlm_capture_close (dp_tlm_capture_t *c)
{
  if (!c)
    return DP_ERR_INVALID;
  if (c->closed)
    return c->verdict;

  int rc = drain (c); /* the tail the last block left behind */
  /* Then the windows, into a ring that has just been emptied for them. */
  dp_tlm_flush (c->tlm);
  if (rc == DP_OK)
    rc = drain (c);
  c->fs = c->clock ? c->clock->fs : 0.0;
  for (size_t i = 0; i < dp_tlm_probe_count (c->tlm); i++)
    {
      uint32_t sampler;
      (void)dp_tlm_cadence (c->tlm, (int)i, &sampler);
      c->held[i] = (uint8_t)holds (sampler);
    }

  if (c->fp)
    {
      /* Retire the writer, then finish the active buffer on this thread —
         legal because the thread is joined, so there is still exactly one
         consumer of a stage at every instant. */
      dp_mutex_lock (&c->mu);
      while (c->pending >= 0 && c->werr == DP_OK)
        dp_cond_wait (&c->free_cv, &c->mu);
      c->quit = 1;
      dp_cond_signal (&c->work_cv);
      dp_mutex_unlock (&c->mu);
      dp_thread_join (c->thread);
      if (rc == DP_OK)
        rc = c->werr;
    }
  int wrc = sink_write (c, c->stage[c->active], c->stage_n[c->active]);
  c->stage_n[c->active] = 0;
  if (rc == DP_OK)
    rc = wrc;

  c->dropped = dp_tlm_dropped (c->tlm) - c->dropped_at_open;

  if (c->fp)
    {
      if (fclose (c->fp) != 0 && rc == DP_OK)
        rc = DP_ERR_SEND;
      c->fp   = NULL;
      int src = write_sidecar (c);
      if (rc == DP_OK)
        rc = src;
    }

  /* Stop delegating before anything else can call in through set_now. */
  if (c->tlm->capture == c)
    {
      c->tlm->capture       = NULL;
      c->tlm->capture_drain = NULL;
    }
  c->closed = 1;

  /* A hole is a wrong capture, not a small one — say so. */
  if (rc == DP_OK && c->dropped != 0)
    rc = DP_ERR_INVALID;
  c->verdict = rc;
  return rc;
}

dp_tlm_capture_t *
dp_tlm_capture_open_memory (dp_tlm_t *t, size_t block_samples,
                            const dp_sample_clock_t *clock)
{
  /* Memory mode IS open() with no path — a separate entry point rather than a
     separate implementation, so the two flavours cannot acquire different
     sizing or latching behaviour. */
  return dp_tlm_capture_open (t, block_samples, NULL, clock);
}

size_t
dp_tlm_capture_count (const dp_tlm_capture_t *c)
{
  return c ? c->count : 0;
}

const dp_tlm_rec_t *
dp_tlm_capture_records (const dp_tlm_capture_t *c)
{
  return (c && c->acc_n) ? c->acc : NULL;
}

size_t
dp_tlm_capture_read_max_out (const dp_tlm_capture_t *c)
{
  return c ? c->acc_n : 0;
}

size_t
dp_tlm_capture_read (const dp_tlm_capture_t *c, size_t n, dp_tlm_rec_t *out,
                     size_t max_out)
{
  if (!c || !out || !c->acc_n)
    return 0;
  /* Clamped to the smaller of the request and the destination, exactly as
     dp_tlm_read() does — n == 0 means "everything", so it is the request that
     drops out of the min, not the capacity. */
  size_t want = (n == 0 || n > c->acc_n) ? c->acc_n : n;
  if (want > max_out)
    want = max_out;
  memcpy (out, c->acc, want * sizeof *out);
  return want;
}

uint64_t
dp_tlm_capture_dropped (const dp_tlm_capture_t *c)
{
  return c ? c->dropped : 0;
}

dp_tlm_t *
dp_tlm_capture_context (const dp_tlm_capture_t *c)
{
  return c ? c->tlm : NULL;
}

int
dp_tlm_capture_destroy (dp_tlm_capture_t *c)
{
  if (!c)
    return DP_OK;
  /* The verdict is REPORTED, not discarded: a `with` block's exit and a
     garbage collection both arrive here, and those are exactly the paths a
     hole would otherwise slip out through. Freeing happens either way — the
     return value carries the bad news, it does not withhold the cleanup. */
  int rc = c->closed ? c->verdict : dp_tlm_capture_close (c);
  if (c->path)
    {
      dp_cond_destroy (&c->free_cv);
      dp_cond_destroy (&c->work_cv);
      dp_mutex_destroy (&c->mu);
    }
  free (c->stage[0]);
  free (c->stage[1]);
  free (c->acc);
  free (c->path);
  free (c->from);
  if (c->owns_tlm)
    dp_tlm_destroy (c->tlm);
  free (c);
  return rc;
}

double
dp_tlm_capture_fs (const dp_tlm_capture_t *c)
{
  return c ? c->fs : 0.0;
}

/* ── reading one back ───────────────────────────────────────────────────── */

/* A whole file, with a 0 after it. NULL with errno set, or with errno 0 if it
   is larger than memory can hold. */
static char *
read_file (const char *path, size_t *size)
{
  FILE *f = fopen (path, "rb");
  if (!f)
    return NULL;
  char  *buf = NULL;
  size_t cap = 0, n = 0;
  for (;;)
    {
      if (n + 1 >= cap)
        {
          size_t want = 1u << 16;
          char  *q    = NULL;
          if (cap == 0 || dp_size_mul (cap, 2, &want))
            q = (char *)dp_reallocn (buf, want, 1);
          if (!q)
            break;
          buf = q;
          cap = want;
        }
      const size_t got = fread (buf + n, 1, cap - n - 1, f);
      n += got;
      if (got == 0)
        {
          if (ferror (f))
            break;
          fclose (f);
          buf[n] = '\0';
          *size  = n;
          return buf;
        }
    }
  fclose (f);
  free (buf);
  return NULL;
}

/* The member of @p o that says what sits at probe id @p id. */
static const cJSON *
probe_with_id (const cJSON *o, int id)
{
  const cJSON *p;
  cJSON_ArrayForEach (p,
                      o) if (cJSON_IsNumber (p) && p->valueint == id) return p;
  return NULL;
}

/* Fill @p c, records and all, from what the sidecar says. */
static int
load_meta (dp_tlm_capture_t *c, const cJSON *meta)
{
  const cJSON *probes = cJSON_GetObjectItemCaseSensitive (meta, "probes");
  const cJSON *on   = cJSON_GetObjectItemCaseSensitive (meta, "probe_enables");
  const cJSON *cads = cJSON_GetObjectItemCaseSensitive (meta, "cadences");
  const cJSON *num  = cJSON_GetObjectItemCaseSensitive (meta, "records");
  if (!cJSON_IsObject (probes)
      || (cJSON_IsNumber (num) && num->valuedouble != (double)c->acc_n))
    return DP_ERR_INVALID; /* not a sidecar, or not this file's */
  const int n = cJSON_GetArraySize (probes);
  for (int id = 0; id < n; id++)
    {
      const cJSON *p = probe_with_id (probes, id);
      if (!p)
        return DP_ERR_INVALID;
      const cJSON *e      = cJSON_GetObjectItemCaseSensitive (on, p->string);
      int          enable = 0;
      if (cJSON_IsString (e) && strcmp (e->valuestring, "block") != 0)
        enable = dp_tlm_enable (c->tlm, e->valuestring);
      if (dp_tlm_probe_on (c->tlm, p->string, 1, enable) != id)
        return DP_ERR_INVALID;
      const cJSON *sampler = cJSON_GetObjectItemCaseSensitive (
          cJSON_GetObjectItemCaseSensitive (cads, p->string), "sampler");
      for (size_t k = 0; k < sizeof samplers / sizeof *samplers; k++)
        if (cJSON_IsString (sampler)
            && strcmp (sampler->valuestring, samplers[k].name) == 0)
          c->held[id] = (uint8_t)holds (samplers[k].bit);
    }
  num              = cJSON_GetObjectItemCaseSensitive (meta, "fs");
  c->fs            = cJSON_IsNumber (num) ? num->valuedouble : 0.0;
  num              = cJSON_GetObjectItemCaseSensitive (meta, "dropped");
  c->dropped       = cJSON_IsNumber (num) ? (uint64_t)num->valuedouble : 0;
  num              = cJSON_GetObjectItemCaseSensitive (meta, "block_samples");
  c->block_samples = cJSON_IsNumber (num) ? (size_t)num->valuedouble : 0;
  return DP_OK;
}

dp_tlm_capture_t *
dp_tlm_capture_load (const char *path)
{
  errno = 0;
  if (!path)
    return NULL;
  const size_t      n    = strlen (path) + 6;
  char             *side = (char *)dp_xmalloc (n);
  dp_tlm_capture_t *c    = (dp_tlm_capture_t *)dp_xcalloc (1, sizeof *c);
  char             *json = NULL;
  size_t            size = 0;
  int               rc   = DP_ERR_INVALID;
  snprintf (side, n, "%s-meta", path);
  c->closed   = 1;
  c->verdict  = DP_OK;
  c->pending  = -1;
  c->owns_tlm = 1;
  /* Aligned as malloc aligns, so the records can be used where they are. */
  c->acc = (dp_tlm_rec_t *)(void *)read_file (path, &size);
  if (!c->acc)
    goto done;
  c->acc_n = c->acc_cap = c->count = size / sizeof (dp_tlm_rec_t);
  json                             = read_file (side, &(size_t){ 0 });
  if (!json)
    goto done;
  errno   = 0; /* from here on it is what is in the files */
  c->from = (char *)dp_xmalloc (strlen (path) + 1);
  strcpy (c->from, path);
  c->tlm = dp_tlm_create (1);
  if (c->tlm && size % sizeof (dp_tlm_rec_t) == 0)
    {
      cJSON *meta = cJSON_Parse (json);
      rc          = load_meta (c, meta);
      cJSON_Delete (meta);
    }
done:;
  const int why = errno;
  free (json);
  free (side);
  if (rc != DP_OK)
    {
      free (c->acc);
      free (c->from);
      dp_tlm_destroy (c->tlm);
      free (c);
      c = NULL;
    }
  errno = why;
  return c;
}

/* ── as a table ─────────────────────────────────────────────────────────── */

typedef struct
{
  uint64_t n;   /* the sample                                     */
  size_t   rep; /* how many this probe had at that sample before  */
  size_t   i;   /* which record                                   */
} csv_key_t;

static int
csv_order (const void *a, const void *b)
{
  const csv_key_t *x = (const csv_key_t *)a, *y = (const csv_key_t *)b;
  if (x->n != y->n)
    return x->n < y->n ? -1 : 1;
  if (x->rep != y->rep)
    return x->rep < y->rep ? -1 : 1;
  return x->i < y->i ? -1 : x->i > y->i;
}

typedef struct
{
  size_t  n;                       /* columns                          */
  int     id[DP_TLM_MAX_PROBES];   /* the probe of each                */
  int     col[DP_TLM_MAX_PROBES];  /* the column of each probe, or -1  */
  float   v[DP_TLM_MAX_PROBES];    /* a column's latest value          */
  uint8_t now[DP_TLM_MAX_PROBES];  /* it has a record in this row      */
  uint8_t ever[DP_TLM_MAX_PROBES]; /* it has had one                   */
  size_t  reps[DP_TLM_MAX_PROBES]; /* records at this sample, by probe */
} csv_table_t;

/* The columns a list of names and prefixes asks for; 0 if one names none. */
static int
csv_columns (csv_table_t *k, const dp_tlm_t *t, const char *probes)
{
  const size_t np = dp_tlm_probe_count (t);
  for (size_t i = 0; i < np; i++)
    k->col[i] = -1;
  const int all = !probes || !*probes;
  for (const char *s = all ? "" : probes;;)
    {
      const size_t len = strcspn (s, ",");
      char         want[DP_TLM_NAME_MAX];
      int          hits = 0;
      if (len >= sizeof want)
        return 0;
      memcpy (want, s, len);
      want[len] = '\0';
      for (size_t i = 0; i < np; i++)
        if (all || dp_tlm_name_under (t->probes[i].name, want))
          {
            hits++;
            if (k->col[i] >= 0)
              continue; /* named twice: the first place counts */
            k->col[i]   = (int)k->n;
            k->id[k->n] = (int)i;
            k->n++;
          }
      if (!all && !hits)
        return 0;
      if (s[len] == '\0')
        return 1;
      s += len + 1;
    }
}

static void
csv_name (FILE *f, const char *s)
{
  if (!strpbrk (s, ",\"\r\n"))
    {
      fputs (s, f);
      return;
    }
  fputc ('"', f);
  for (; *s; s++)
    {
      if (*s == '"')
        fputc ('"', f);
      fputc (*s, f);
    }
  fputc ('"', f);
}

static void
csv_value (FILE *f, float v)
{
  /* printf spells these differently on Windows. */
  if (isnan (v) || isinf (v))
    {
      fputs (isnan (v) ? "nan" : v < 0 ? "-inf" : "inf", f);
      return;
    }
  put_real (f, (double)v, 9);
}

/* The records of the table's probes in the order of its rows, `*n` of them;
   NULL with no memory. */
static csv_key_t *
table_sort (const dp_tlm_capture_t *c, csv_table_t *k, size_t *n)
{
  const size_t np = dp_tlm_probe_count (c->tlm);
  csv_key_t *key  = (csv_key_t *)dp_reallocn (NULL, c->acc_n + 1, sizeof *key);
  *n              = 0;
  if (!key)
    return NULL;
  for (size_t i = 0; i < c->acc_n; i++)
    {
      const dp_tlm_rec_t *r = &c->acc[i];
      if (r->probe >= np || k->col[r->probe] < 0)
        continue;
      key[(*n)++] = (csv_key_t){ r->n, 0, i };
    }
  qsort (key, *n, sizeof *key, csv_order);
  /* A cadence's record is written after others of its sample, so the rows of
     one sample are not the records' order: a probe's first record there goes
     into the first row, its second into the second. */
  for (size_t i = 0; i < *n; i++)
    {
      if (i == 0 || key[i].n != key[i - 1].n)
        memset (k->reps, 0, np * sizeof *k->reps);
      key[i].rep = k->reps[c->acc[key[i].i].probe]++;
    }
  qsort (key, *n, sizeof *key, csv_order);
  return key;
}

/* Take the row that begins at key `*i`: its sample, and into the table what
   each column has there. 0 when there is none left. */
static int
table_row (const dp_tlm_capture_t *c, csv_table_t *k, const csv_key_t *key,
           size_t n, size_t *i, uint64_t *sample)
{
  if (*i >= n)
    return 0;
  const csv_key_t *first = &key[*i];
  *sample                = first->n;
  memset (k->now, 0, k->n * sizeof *k->now);
  for (; *i < n && key[*i].n == first->n && key[*i].rep == first->rep; ++*i)
    {
      const dp_tlm_rec_t *r   = &c->acc[key[*i].i];
      const int           col = k->col[r->probe];
      k->v[col]               = r->value;
      k->now[col] = k->ever[col] = 1;
    }
  return 1;
}

/* Whether column `col` has a value in the row taken: a record, or the value
   its probe still has. */
static int
table_has (const dp_tlm_capture_t *c, const csv_table_t *k, size_t col)
{
  return k->now[col] || (k->ever[col] && c->held[k->id[col]]);
}

static void
csv_row (FILE *f, uint64_t n, double fs, const dp_tlm_capture_t *t,
         const csv_table_t *k)
{
  fprintf (f, "%llu", (unsigned long long)n);
  if (fs > 0.0)
    { /* 15 digits: the sample again at any rate, and 0.1 as 0.1 */
      fputc (',', f);
      put_real (f, (double)n / fs, 15);
    }
  for (size_t c = 0; c < k->n; c++)
    {
      fputc (',', f);
      if (table_has (t, k, c))
        csv_value (f, k->v[c]);
    }
  fputc ('\n', f);
}

/* Whether two paths name one file that exists, by any spelling or link. */
static int
same_file (const char *a, const char *b)
{
#ifdef _WIN32
  char full_a[_MAX_PATH], full_b[_MAX_PATH];
  return _fullpath (full_a, a, sizeof full_a)
         && _fullpath (full_b, b, sizeof full_b)
         && _stricmp (full_a, full_b) == 0;
#else
  struct stat sa, sb;
  return stat (a, &sa) == 0 && stat (b, &sb) == 0 && sa.st_dev == sb.st_dev
         && sa.st_ino == sb.st_ino;
#endif
}

/* Writing the table to `path` would replace the capture's file, or its
   sidecar: the one it wrote, or the one it was loaded from. */
static int
csv_over_itself (const dp_tlm_capture_t *c, const char *path)
{
  const char *file = c->path ? c->path : c->from;
  if (!file)
    return 0;
  const size_t n    = strlen (file) + 6;
  char        *meta = (char *)dp_xmalloc (n);
  snprintf (meta, n, "%s-meta", file);
  const int hit = same_file (path, file) || same_file (path, meta);
  free (meta);
  return hit;
}

int
dp_tlm_capture_write_csv (const dp_tlm_capture_t *c, const char *path,
                          const char *probes, bool seconds, double fs)
{
  if (!c || !path || !c->closed)
    return DP_ERR_INVALID;
  const double rate = !seconds ? 0.0 : fs == 0.0 ? c->fs : fs;
  if (seconds && !(rate > 0.0 && isfinite (rate)))
    return DP_ERR_INVALID;
  if (csv_over_itself (c, path))
    return DP_ERR_INVALID;
  if (c->path)
    { /* the file is the capture */
      dp_tlm_capture_t *m = dp_tlm_capture_load (c->path);
      if (!m)
        return DP_ERR_SEND;
      const int rc = dp_tlm_capture_write_csv (m, path, probes, seconds, rate);
      (void)dp_tlm_capture_destroy (m);
      return rc;
    }

  int          rc  = DP_ERR_INVALID;
  size_t       n   = 0;
  csv_table_t *k   = (csv_table_t *)dp_xcalloc (1, sizeof *k);
  csv_key_t   *key = NULL;
  FILE        *f   = NULL;
  if (!csv_columns (k, c->tlm, probes))
    goto done;
  rc  = DP_ERR_MEMORY;
  key = table_sort (c, k, &n);
  if (!key)
    goto done;
  rc = DP_OK;

  f = fopen (path, "wb");
  if (!f)
    {
      rc = DP_ERR_SEND;
      goto done;
    }
  fputs (seconds ? "sample,seconds" : "sample", f);
  for (size_t i = 0; i < k->n; i++)
    {
      fputc (',', f);
      csv_name (f, c->tlm->probes[k->id[i]].name);
    }
  fputc ('\n', f);
  uint64_t sample;
  for (size_t i = 0; table_row (c, k, key, n, &i, &sample);)
    csv_row (f, sample, rate, c, k);
  const int bad = ferror (f);
  if (fclose (f) != 0 || bad)
    rc = DP_ERR_SEND;
done:
  free (key);
  free (k);
  return rc;
}

int
dp_tlm_capture_at (const dp_tlm_capture_t *c, int id, uint64_t *n,
                   float *values, size_t rows)
{
  if (!c || !c->closed || c->path || id < 0
      || (size_t)id >= dp_tlm_probe_count (c->tlm) || (rows && !values))
    return DP_ERR_INVALID;
  csv_table_t *k = (csv_table_t *)dp_xcalloc (1, sizeof *k);
  (void)csv_columns (k, c->tlm, NULL); /* a column for each probe id */
  size_t     n_key = 0, got = 0;
  uint64_t   sample;
  csv_key_t *key = table_sort (c, k, &n_key);
  int        rc  = key ? DP_OK : DP_ERR_MEMORY;
  for (size_t i = 0; key && table_row (c, k, key, n_key, &i, &sample);)
    {
      if (!k->now[id])
        continue;
      if (got < rows)
        {
          if (n)
            n[got] = sample;
          for (size_t p = 0; p < k->n; p++)
            values[p * rows + got] = table_has (c, k, p) ? k->v[p] : NAN;
        }
      got++;
    }
  if (key && got != rows)
    rc = DP_ERR_INVALID;
  free (key);
  free (k);
  return rc;
}
