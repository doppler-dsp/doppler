/*
 * wfm_writer.c — output file types (raw / csv / BLUE-1000) + SigMF meta.
 *
 * Host is assumed little-endian (doppler's targets); big-endian output is
 * produced by reversing each element on the way out.
 */
#include "doppler/wfm_writer/wfm_writer_core.h"

#include "doppler/dp_isotime.h" /* SigMF core:datetime is extended ISO 8601 */
#include "doppler/wfm/wfm_fd_private.h"
#include "doppler/wfm/wfm_keywords.h"
#include "doppler/wfm/wfm_path.h"
#include "doppler/wfm/wfm_time.h" /* J1950 <-> UNIX, DP_WFM_TIMECODE_UNSET */

#include "doppler/dp_complex.h"
#include "doppler/dp_interrupt.h"
#include "doppler/dp_interrupt_private.h"
#include <errno.h>
#include <inttypes.h> /* PRIx64: a data source's dp_hash64 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

#include "cJSON.h"
#include "doppler/dp_format.h" /* the BLUE codes, shared with the wire */
#include "doppler/f32_to_i16/f32_to_i16_core.h"
#include "doppler/f32_to_i32/f32_to_i32_core.h"
#include "doppler/f32_to_i8/f32_to_i8_core.h"

/* per sample_type (wavegen order 0 cf32,1 cf64,2 ci32,3 ci16,4 ci8) */
/* Element ENCODING per stype: what one component looks like on the wire.
   The five scalar types repeat the five complex ones' encodings, because
   only the component COUNT differs -- that is the whole of what BLUE's mode
   character means. Indexed by stype so the tables below are indexed by KIND
   and never restate a size or a scale twice. */
enum
{
  EK_F32 = 0,
  EK_F64,
  EK_I32,
  EK_I16,
  EK_I8
};
static const int    KIND[10] = { EK_F32, EK_F64, EK_I32, EK_I16, EK_I8,
                                 EK_F32, EK_F64, EK_I32, EK_I16, EK_I8 };
static const size_t ELEM[5]  = { 4, 8, 4, 2, 1 }; /* bytes per component */
/* There is no SCALE[] table here. Full scale per component is
   dp_format_full_scale(), and the scale-round-saturate arithmetic is the cvt
   converters' -- this file used to carry a private copy of both, which
   truncated where the converters round and cost 6 dB on every integer wire
   type (doppler#1117). Whether a format can CLIP is likewise asked of
   dp_format_full_scale() rather than index-tested: a `stype >= 2` test was
   right only while the five complex types were the only ones, and appending
   the scalar five made f32 and f64 answer yes to it. */
/* BLUE format char per wavegen-order stype. DERIVED from the stream
   layer's format codes rather than written out again: dp_sample_type_t's
   values ARE the two-character BLUE codes (stream/stream.h), so the file
   writer and the wire cannot disagree about what a `cf32` is. Three
   enumerations of these five types used to exist -- this table, the
   stream enum, and wfm_sink.c's WT_* -- with hand-written translation
   between them. */
static const dp_sample_type_t STYPE_FMT[10]
    = { DP_CF32, DP_CF64, DP_CI32, DP_CI16, DP_CI8,
        DP_SF32, DP_SF64, DP_SI32, DP_SI16, DP_SI8 };

/* Bytes per SAMPLE for a wavegen-order stype -- one component in scalar
   mode, two in complex. Was a second literal table (BPS[]); now the same
   switch dp_format_size() already is. */
static size_t
stype_bytes (int stype)
{
  return dp_format_size (STYPE_FMT[stype]);
}

/* Components per sample: 2 complex, 1 scalar. Asked of dp_format rather than
   derived from the stype index, so appending a format cannot desynchronise
   it. */
static unsigned
stype_comps (int stype)
{
  return dp_format_components (STYPE_FMT[stype]);
}

/* HCB bytes 52 and 53. Both come from the format code, which IS the two
   characters -- the mode used to be hardcoded 'C' here while this function
   discarded the very character that carried it, which is why doppler could
   read a scalar BLUE file and not write one (doppler#1032). */
static char
blue_mode_char (int stype)
{
  char code[2];
  dp_format_chars (STYPE_FMT[stype], code);
  return code[0];
}

static char
blue_format_char (int stype)
{
  char code[2];
  dp_format_chars (STYPE_FMT[stype], code);
  return code[1];
}

#include "doppler/wfm/wfm_names.h" /* DP_TYPE_NAMES / DP_N_TYPES / DP_MODE_NAMES (SSOT) */

struct dp_wfm_writer_state
{
  FILE    *fp;
  int      owns_fp; /* close fp in dp_wfm_writer_close (path-opened writers) */
  int      pipe;    /* a named pipe, opened by path: pipe_write() */
  int      cut;     /* CUT_*: the pipe did not get everything */
  int      ft;
  int      stype;
  int      be;
  int      err;     /* errno of the first failure, 0 before it: fault() */
  char     why[96]; /* and what to say of it: dp_wfm_writer_error() */
  size_t   written; /* samples taken; after a failure those in the file */
  uint8_t *buf;     /* convert scratch */
  size_t   cap;
  float    peak;  /* running max |I|/|Q| (pre-clip); always tracked */
  uint64_t nclip; /* saturated I/Q components (only when `track`) */
  uint64_t ntrk;  /* components quantised while `track`: clip denominator */
  int      satd;  /* any component saturated (always on, no opt-in) */
  int      track; /* count clips (opt-in); peak is always on */
  float    gain;  /* output gain (headroom); 1.0 = no-op */
  uint8_t *kw;    /* encoded extended-header keywords, written at close */
  size_t   kwlen, kwcap;
  /* The HCB's own keyword area (92 bytes at offset 164, length at 160) holds
     ASCII "KEY=VALUE" pairs. It is the first choice for a string keyword --
     it costs no extra block and every BLUE reader looks there -- but it
     cannot carry a type, so a numeric keyword still goes to the extended
     header where its type survives the round trip. */
  char   hcbkw[92];
  size_t hcbkwlen;
  /* Kept for the metadata sidecar, which cannot be written until close()
     knows the capture completed. */
  double fs, fc;
  /* Capture start in UNIX seconds, or DP_WFM_TIMECODE_UNSET (0.0). Kept for
     the same reason as fs/fc: the sidecar is written at close, long after the
     ctor argument that carried it. */
  double t0;
  /* The capture's own path, and the ONLY signal that this writer owes a
     sidecar: it is stored exactly when one is wanted, and the sidecar's name
     is derived from it (dp_wfm_meta_path). An fp-only writer
     (dp_wfm_writer_open) has no name to derive from, so it never has one and
     leaves the metadata to its caller -- which is why the sidecar is a
     create()-only guarantee. */
  char *path;
  /* The name of a CSV file opened by path, with a sidecar or without: a
     failed close cuts the file's last line by it (drop_half_a_line). */
  char *csv;
  int   from0; /* the output was empty at open: its length is this capture's */
  /* The scene this capture renders, if the caller named one
     (dp_wfm_writer_annotate): borrowed, and read at close -- not at the call
     -- because a data source's annotation is final only once it has been
     rendered (wfmgen reads its composer at close for the same reason). */
  const dp_wfm_compose_state_t *scene;
};

/* Update the running peak. One fused max in the write loop.
 *
 * Clips are NOT counted here any more. At a full scale of 2^(N-1) the
 * saturating inputs are those above (2^(N-1)-1)/2^(N-1), not those above
 * 1.0, so a `|v| > 1.0` test here would silently under-report -- on ci8 it
 * would miss everything in (0.9921875, 1.0]. The converter already decides
 * exactly which samples saturate, so the count is taken from its sticky
 * `clipped` flag at the point of conversion instead of predicted here. */
static inline void
track_peak (dp_wfm_writer_state_t *w, float re, float im)
{
  float ar = fabsf (re), ai = fabsf (im);
  float m = ar > ai ? ar : ai;
  if (m > w->peak)
    w->peak = m;
}

/* Full scale for this writer's wire type: the divisor dp_format owns, which
   is also what every cvt converter defaults to. 1.0 for a float format,
   which needs no conversion and cannot clip. */
static inline float
wire_scale (const dp_wfm_writer_state_t *w)
{
  return (float)dp_format_full_scale (STYPE_FMT[w->stype]);
}

/* One component, float -> the wire's integer code.

   The whole of the conversion -- the scale, the round-to-nearest and the
   saturation -- belongs to the cvt converters; this picks the one matching
   the element encoding and records what it did. The converter state is a
   two-field POD held by value, so nothing is allocated on the write path,
   and `clipped` starts cleared for every component so the sticky flag
   answers "did THIS component saturate". That makes the clip count the
   converter's own verdict rather than a threshold this file predicts. */
static inline long
quantise (dp_wfm_writer_state_t *w, int kind, float fs, float v)
{
  long code = 0;
  int  hit  = 0;
  switch (kind)
    {
    case EK_I32:
      {
        dp_f32_to_i32_state_t q = { .scale = fs, .clipped = 0 };
        code                    = dp_f32_to_i32_step (&q, v);
        hit                     = q.clipped;
        break;
      }
    case EK_I16:
      {
        dp_f32_to_i16_state_t q = { .scale = fs, .clipped = 0 };
        code                    = dp_f32_to_i16_step (&q, v);
        hit                     = q.clipped;
        break;
      }
    default:
      {
        dp_f32_to_i8_state_t q = { .scale = fs, .clipped = 0 };
        code                   = dp_f32_to_i8_step (&q, v);
        hit                    = q.clipped;
        break;
      }
    }
  /* `satd` is always on and `nclip` is opt-in, so the cheap question ("did
     anything clip?") needs no setup while the expensive one (how much?)
     still does. Both come from the same verdict, so they cannot disagree --
     which a peak-magnitude proxy could not manage: peak is a magnitude, and
     at a full scale of 2^(N-1) the extremes are asymmetric, so -1.0 and
     +1.0 have the same peak and only one of them saturates. */
  w->satd |= hit;
  /* Counted per component actually quantised, and only while tracking: a
     real (one-component) type has one per sample, not two, and a counter
     enabled mid-stream must not divide by what it never looked at (#2651). */
  if (w->track)
    {
      w->ntrk++;
      w->nclip += (uint64_t)(hit != 0);
    }
  return code;
}

/* Copy sz host (LE) bytes of *src into *p, reversed when big-endian. */
static void
put (uint8_t **p, const void *src, size_t sz, int be)
{
  const uint8_t *s = src;
  for (size_t k = 0; k < sz; k++)
    (*p)[k] = be ? s[sz - 1 - k] : s[k];
  *p += sz;
}

static void
put_at (uint8_t *h, size_t off, const void *src, size_t sz, int be)
{
  uint8_t *p = h + off;
  put (&p, src, sz, be);
}

static int
grow (dp_wfm_writer_state_t *w, size_t need)
{
  if (w->cap >= need)
    return 0;
  uint8_t *q = realloc (w->buf, need);
  if (!q)
    return -1;
  w->buf = q;
  w->cap = need;
  return 0;
}

/* Pack "FREQ=<value>\0" for the HCB keyword area, returning the bytes written
   (terminator included) or 0 if there is nothing to write.

   ONE formatter, because two different code paths emit this same pair and
   they must produce identical bytes: the HCB layout below (which also serves
   the DETACHED header, where there is no writer state and therefore no
   extended header to hold a typed copy) and the streaming writer's keyword
   area, whose close()-time patch would otherwise rewrite — or drop — what the
   header already said. */
static size_t
fc_hcb_pair (char *out, size_t cap, double fc)
{
  if (fc == 0.0)
    return 0; /* also the default for "not supplied"; indistinguishable here */
  int n = snprintf (out, cap, "FREQ=%.17g", fc);
  if (n <= 0 || (size_t)n + 1u > cap)
    return 0;
  out[n] = '\0';
  return (size_t)n + 1u;
}

/* Write a complete 512-byte BLUE/Platinum type-1000 Header Control Block.
   data_start = 512 for an attached file (data follows the header), 0 for a
   detached file (data is a separate .det starting at byte 0). detached sets
   the HCB `detached` field. All other standard fields are written (zero by
   default). The header is laid out in head_rep byte order (LE "EEEI" / BE
   "IEEE"). */
int
dp_wfm_blue_write_hcb (FILE *fp, int sample_type, int endian, double fs,
                       double fc, double data_start, size_t total_samples,
                       int detached, double t0_unix_sec)
{
  if (!fp || sample_type < 0 || sample_type >= (int)DP_N_STYPES)
    return -1;
  int     be     = endian ? 1 : 0;
  uint8_t h[512] = { 0 }; /* every standard field defaults to 0 */
  int32_t i32;
  double  f64;

  /* ── main header (bytes 0..255) ─────────────────────────────────────── */
  memcpy (h + 0, "BLUE", 4);               /* version_control */
  memcpy (h + 4, be ? "IEEE" : "EEEI", 4); /* head_rep */
  memcpy (h + 8, be ? "IEEE" : "EEEI", 4); /* data_rep */
  i32 = detached ? 1 : 0;
  put_at (h, 12, &i32, 4, be); /* detached */
  /* protected (16), pipe (20), ext_start (24), ext_size (28) = 0 */
  put_at (h, 32, &data_start, 8, be); /* data_start (bytes) */
  f64 = (double)(total_samples * stype_bytes (sample_type));
  put_at (h, 40, &f64, 8, be); /* data_size (bytes) */
  i32 = 1000;
  put_at (h, 48, &i32, 4, be);            /* type = 1000 (1-D vector) */
  h[52] = blue_mode_char (sample_type);   /* C complex / S scalar */
  h[53] = blue_format_char (sample_type); /* B/I/L/F/D */
  /* timecode (56): seconds since J1950, which is what BLUE counts from.
     An UNSET t0 leaves the field at its zeroed default rather than writing
     the J1950 value of the UNIX epoch -- a reader tests the field against
     zero to decide whether a capture time is present at all (see
     wfm_time.h), so writing 1970 through would claim a capture time nobody
     supplied. This is the write half of wfm_reader's t0_source. */
  if (dp_wfm_timecode_is_set (t0_unix_sec))
    {
      f64 = dp_wfm_unix_to_j1950_sec (t0_unix_sec);
      put_at (h, 56, &f64, 8, be);
    }
  /* flagmask (54), inlet (64), outlets (66), outmask (68), pipeloc (72),
     pipesize (76), in_byte (80), out_byte (88), outbytes[8] (96) = 0.
     keylength (160) / keywords (164) start with the centre frequency, if
     there is one, and are patched again by dp_wfm_writer_close once the
     caller's own keywords are known. */
  char   kwarea[92];
  size_t klen = fc_hcb_pair (kwarea, sizeof kwarea, fc);
  if (klen)
    {
      i32 = (int32_t)klen;
      put_at (h, 160, &i32, 4, be);
      memcpy (h + 164, kwarea, klen);
    }

  /* ── type-1000 adjunct (bytes 256..511) ─────────────────────────────── */
  f64 = 0.0;
  put_at (h, 256, &f64, 8, be); /* xstart */
  f64 = (fs != 0.0) ? 1.0 / fs : 0.0;
  put_at (h, 264, &f64, 8, be); /* xdelta = 1/fs */
  i32 = 1;
  put_at (h, 272, &i32, 4, be); /* xunits = 1 (seconds/time) */
  /* subsize (276) = 0 (type-2000 only) */

  return fwrite (h, 1, 512, fp) == 512 ? 0 : -1;
}

/* Append one ASCII "TAG=VALUE\0" pair to the HCB keyword area (BLUE 1.1
   3.1.1.24.1). Returns 0 if it fit, -1 if it did not -- the area is a fixed
   92 bytes inside the header that is already on disk, so there is no growing
   it. Callers decide what a non-fit means; nothing here silently drops a
   keyword without telling them. */
static int
hcb_kw_append (dp_wfm_writer_state_t *w, const char *tag, const char *value,
               size_t count)
{
  size_t tl = strlen (tag);
  size_t nb = tl + 1u + count + 1u; /* TAG '=' VALUE NUL */
  if (tl == 0 || w->hcbkwlen + nb > sizeof w->hcbkw)
    return -1;
  char *d = w->hcbkw + w->hcbkwlen;
  memcpy (d, tag, tl);
  d[tl] = '=';
  memcpy (d + tl + 1, value, count);
  d[tl + 1 + count] = '\0';
  w->hcbkwlen += nb;
  return 0;
}

/* Record a BLUE capture's centre frequency, in BOTH places a reader looks.

   Type-1000 has no HCB field for it -- the adjunct's xstart/xdelta/xunits
   describe the abscissa, not the RF -- so it travels as a keyword, and there
   is no standard tag: 3.1.2.6.4.4 defines FREQ only as a type-6000 COLUMN
   name, explicitly "not keyword names". FREQ is nonetheless what captures in
   the wild carry, and they carry it in the HCB keyword area as ASCII.

   So both copies are written, deliberately:

   - The extended header gets a typed 'D'. This is the 3.4-compliant home for
     a non-standard keyword, it survives at full double precision, and it does
     not compete for the 92-byte HCB area.
   - The HCB area gets an ASCII mirror, which is where an X-Midas reader will
     actually look. 3.4 reserves that area for six standard keywords and warns
     that X-Midas may DELETE a user keyword found there to make room for
     IO/VER -- which is exactly why it is the mirror and not the original. If
     it is dropped, or does not fit, the typed copy is still there.

   The reader resolves the pair by preferring the typed value, so the two can
   never be read as disagreeing. This is why is_hcb_keyword's closed list is
   not widened: a general user keyword still has no business in that area, and
   this one exception is a documented interop concession, not a policy change.
   fc == 0.0 writes nothing -- it is also the default for "not supplied", and
   the two are indistinguishable at this layer. */
static void
emit_fc_keyword (dp_wfm_writer_state_t *w, double fc)
{
  (void)dp_wfm_writer_add_keyword (w, "FREQ", 'D', &fc, 1);
  /* Seed the keyword area with exactly the bytes dp_wfm_blue_write_hcb has
     just put on disk, so that a close()-time re-patch (which any other HCB
     keyword triggers) rewrites it unchanged rather than overwriting it away.
   */
  w->hcbkwlen = fc_hcb_pair (w->hcbkw, sizeof w->hcbkw, fc);
}

dp_wfm_writer_state_t *
dp_wfm_writer_open (FILE *fp, dp_wfm_filetype_t ft, int sample_type,
                    int endian, double fs, double fc, size_t total_samples,
                    double t0_unix_sec)
{
  if (!fp || sample_type < 0 || sample_type >= (int)DP_N_STYPES || ft < 0
      || ft > 3)
    {
      errno = EINVAL;
      return NULL;
    }
  dp_wfm_writer_state_t *w = calloc (1, sizeof (*w));
  if (!w)
    return NULL;
  w->fp                      = fp;
  w->ft                      = ft;
  w->stype                   = sample_type;
  w->be                      = endian ? 1 : 0;
  w->gain                    = 1.0f;
  w->fs                      = fs;
  w->fc                      = fc;
  w->t0                      = t0_unix_sec;
  int                regular = 0;
  unsigned long long bytes   = 0;
  w->from0 = dp__fd_stat (fileno (fp), &regular, &bytes) == 0 && regular
             && bytes == 0 && ftell (fp) == 0;
  if (ft == DP_WFM_FT_BLUE
      && dp_wfm_blue_write_hcb (fp, sample_type, w->be, fs, fc, 512.0,
                                total_samples, 0, t0_unix_sec))
    {
      const int err = errno;
      free (w);
      errno = err;
      return NULL;
    }
  if (ft == DP_WFM_FT_BLUE && fc != 0.0)
    emit_fc_keyword (w, fc);
  return w;
}

/* ── a named pipe ─────────────────────────────────────────────────────────
   Its open waits for a reader and its writes for one that has stopped
   reading, and Ctrl+C has to end both. So the descriptor does not block, the
   waits are taken in slices that ask the stop, and nothing is kept back in
   stdio's buffer, which close() would have to wait to get rid of. An
   ordinary file comes to none of this. */
enum
{
  CUT_LOST = 1, /* close() has to say so */
  CUT_TOLD = 2  /* the host raises for the stop: close() says no more */
};

/* How many whole samples the file holds, in `*n`. 0 where that can't be told:
   no regular file, one that held something before, or lines of text, whose
   length varies. */
static int
samples_in_file (const dp_wfm_writer_state_t *w, size_t *n)
{
  const size_t       head    = w->ft == DP_WFM_FT_BLUE ? 512u : 0u;
  int                regular = 0;
  unsigned long long bytes   = 0;
  if (w->ft == DP_WFM_FT_CSV || !w->from0
      || dp__fd_stat (fileno (w->fp), &regular, &bytes) || !regular)
    return 0;
  *n = bytes > head ? (size_t)((bytes - head) / stype_bytes (w->stype)) : 0u;
  return 1;
}

/* The first failure of a write. It is final: what comes after a hole would be
   read as the samples that are missing. What stdio had taken and could not get
   rid of is lost, so the file is asked how much it holds. */
static void
fault (dp_wfm_writer_state_t *w, int err)
{
  size_t n;
  if (w->err)
    return;
  w->err = err ? err : EIO;
  if (!w->pipe)
    dp__fd_forget (w->fp);
  if (w->pipe)
    (void)snprintf (w->why, sizeof w->why, "%s",
                    w->err == EINTR ? "stopped before the pipe's reader had "
                                      "taken all of it"
                                    : "the pipe's reader takes no more");
  else if (samples_in_file (w, &n))
    {
      w->written = n < w->written ? n : w->written;
      (void)snprintf (w->why, sizeof w->why,
                      "the file holds the first %zu samples", w->written);
    }
  else
    (void)snprintf (w->why, sizeof w->why, "the output is not complete");
}

const char *
dp_wfm_writer_error (const dp_wfm_writer_state_t *state)
{
  return state && state->err ? state->why : NULL;
}

/* Cut a CSV file back to the end of its last whole line. A full disk cuts a
   line anywhere, and what is left of "0.483" can read as 0.4: a sample nobody
   wrote, which no reader can tell from a real one, for a last line without its
   newline is legal. Done by name, when the file is closed: stdio may still
   hold bytes, and close is where the last of them can arrive. */
static void
drop_half_a_line (const char *path)
{
  char               tail[256]; /* longer than any line of write_csv() */
  int                regular = 0;
  unsigned long long bytes   = 0;
  FILE              *fp      = fopen (path, "r+b");
  if (!fp)
    return;
  const int fd = fileno (fp);
  if (dp__fd_stat (fd, &regular, &bytes) == 0 && regular)
    {
      const size_t    n    = bytes < sizeof tail ? (size_t)bytes : sizeof tail;
      const long long at   = (long long)(bytes - n);
      size_t          keep = n;
      if (dp__fd_seek (fd, at) == 0
          && dp__fd_read (fd, tail, n) == (long long)n)
        {
          while (keep && tail[keep - 1u] != '\n')
            keep--;
          if (keep < n)
            (void)dp__fd_cut (fd, at + (long long)keep);
        }
    }
  (void)fclose (fp);
}

/* How long after a stop the reader may still take the write under way. */
#define PIPE_GRACE_MS 500

#ifndef _WIN32
static int64_t
now_ms (void)
{
  struct timespec t;
  (void)clock_gettime (CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static FILE *
open_path (const char *path, int *is_pipe)
{
  struct stat sb;
  *is_pipe = stat (path, &sb) == 0 && S_ISFIFO (sb.st_mode);
  if (!*is_pipe)
    return fopen (path, "wb");
  for (;;)
    {
      const int fd = open (path, O_WRONLY | O_NONBLOCK);
      if (fd >= 0)
        {
          /* macOS opens /dev/stdout as the descriptor that other programs
             share, so it has to go on blocking, and a stop has to end a write
             that waits. */
          if (!(fcntl (fd, F_GETFL) & O_NONBLOCK))
            dp_interrupt_ends_calls ();
          return fdopen (fd, "wb");
        }
      if ((errno != ENXIO && errno != EINTR) || dp_interrupt_poll (0))
        return NULL;
      (void)poll (NULL, 0, 10); /* nobody reads it yet */
    }
}

/* Bytes the pipe took: all of them, unless it broke, or a stop came and the
   reader did not take the rest in PIPE_GRACE_MS. */
static size_t
pipe_write (dp_wfm_writer_state_t *w, const uint8_t *p, size_t n)
{
  const int fd      = fileno (w->fp);
  const int slice   = (int)dp_interrupt_latency_ms ();
  const int blocks  = !(fcntl (fd, F_GETFL) & O_NONBLOCK);
  int       stopped = 0;
  int64_t   asked = 0, end = 0;
  size_t    done = 0;
  if (n && w->cut)
    w->cut = CUT_LOST; /* the caller went on after the stop: tell it */
  while (done < n && !w->cut)
    {
      struct pollfd q    = { fd, POLLOUT, 0 };
      size_t        most = n - done;
      ssize_t       took = -1;
      /* One that blocks (open_path()) is written as it is until the stop.
         Then poll() goes first: ready means room for PIPE_BUF bytes. */
      if (blocks && !stopped)
        stopped = dp_interrupt_poll (0);
      if (blocks && stopped && most > PIPE_BUF)
        most = PIPE_BUF;
      errno = EAGAIN;
      if (!blocks || !stopped || poll (&q, 1, 0) > 0)
        took = write (fd, p + done, most);
      if (took >= 0)
        {
          done += (size_t)took;
          continue;
        }
      if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
        {
          fault (w, errno);
          w->cut = CUT_LOST;
          break;
        }
      const int64_t now = now_ms ();
      if (end && now >= end)
        w->cut = dp_interrupt_raised () ? CUT_TOLD : CUT_LOST;
      else if (!end && now - asked >= slice)
        {
          asked   = now;
          stopped = stopped || dp_interrupt_poll (0);
          if (stopped)
            end = now + PIPE_GRACE_MS;
        }
      if (!w->cut)
        (void)poll (&q, 1, slice);
    }
  if (w->cut)
    fault (w, EINTR); /* unless it broke first */
  return done;
}
#else
static FILE *
open_path (const char *path, int *is_pipe)
{
  *is_pipe = 0;
  return fopen (path, "wb");
}

static size_t
pipe_write (dp_wfm_writer_state_t *w, const uint8_t *p, size_t n)
{
  (void)w;
  (void)p;
  (void)n;
  return 0; /* open_path() finds no pipe here */
}
#endif

/* CSV: one sample per line -- `I,Q` in complex mode, one value in scalar. */
static size_t
write_csv (dp_wfm_writer_state_t *w, FILE *to, const float _Complex *iq,
           size_t n)
{
  const int      k     = KIND[w->stype];
  const unsigned comps = stype_comps (w->stype);
  const float    fs    = wire_scale (w);
  for (size_t i = 0; i < n; i++)
    {
      float re = crealf (iq[i]) * w->gain, im = cimagf (iq[i]) * w->gain;
      int   ok;
      track_peak (w, re, im);
      if (k == EK_F32)
        ok = (comps == 2u)
                 ? fprintf (to, "%0.9f,%0.9f\n", (double)re, (double)im) > 0
                 : fprintf (to, "%0.9f\n", (double)re) > 0;
      else if (k == EK_F64)
        ok = (comps == 2u)
                 ? fprintf (to, "%0.17g,%0.17g\n", (double)re, (double)im) > 0
                 : fprintf (to, "%0.17g\n", (double)re) > 0;
      else
        {
          /* CSV writes the same integer codes the binary path would, so it
             quantises through the same converters -- a text capture and a
             raw one of the same samples must not disagree. */
          long qi = quantise (w, k, fs, re);
          long qq = (comps == 2u) ? quantise (w, k, fs, im) : 0;
          ok      = (comps == 2u) ? fprintf (to, "%ld,%ld\n", qi, qq) > 0
                                  : fprintf (to, "%ld\n", qi) > 0;
        }
      if (!ok)
        return i;
    }
  return n;
}

/* The same lines, as whole as the pipe takes them. */
static size_t
write_csv_pipe (dp_wfm_writer_state_t *w, const float _Complex *iq, size_t n)
{
  size_t lines = 0;
#ifndef _WIN32
  char  *text = NULL;
  size_t len  = 0;
  FILE  *to   = open_memstream (&text, &len);
  if (!to)
    return 0;
  (void)write_csv (w, to, iq, n);
  if (fclose (to) == 0)
    {
      const size_t took = pipe_write (w, (const uint8_t *)text, len);
      for (size_t i = 0; i < took; i++)
        lines += text[i] == '\n';
    }
  free (text);
#else
  (void)w;
  (void)iq;
  (void)n;
#endif
  return lines;
}

/* The keywords BLUE 1.1 3.4.1 places in the HCB keyword area, so that a
   reader can find them without parsing an extended header. The list is
   closed: everything else belongs in the extended header. */
static int
is_hcb_keyword (const char *tag)
{
  static const char *const HCB_KW[]
      = { "CREATOR", "IO", "PACKET", "PKT_BYTE_COUNT", "TC_PREC", "VER" };
  for (size_t i = 0; i < sizeof HCB_KW / sizeof *HCB_KW; i++)
    if (strcmp (tag, HCB_KW[i]) == 0)
      return 1;
  return 0;
}

/* raw / blue body: interleaved I/Q in the wire type + byte order. */
/* Binary: `comps` components per sample, each in the stype's element
   encoding. One loop over components rather than a re/im pair, because the
   only difference between mode 'C' and mode 'S' is how many of them there
   are -- a second switch for the scalar case would be the same five
   encodings written twice, and the two copies would drift. */
/* The samples in the wire's type, into w->buf. `k` is a constant in each call:
   a loop that chose the type at every sample ran up to 1.5 times slower or
   faster by where the linker put it. */
static JM_FORCEINLINE void
convert (dp_wfm_writer_state_t *w, const float _Complex *iq, size_t n, int k,
         unsigned comps, size_t be, float fs)
{
  uint8_t *p = w->buf;
  for (size_t i = 0; i < n; i++)
    {
      const float v[2]
          = { crealf (iq[i]) * w->gain, cimagf (iq[i]) * w->gain };
      track_peak (w, v[0], v[1]);
      for (unsigned c = 0; c < comps; c++)
        switch (k)
          {
          case EK_F32:
            {
              float f = v[c];
              put (&p, &f, 4, be);
              break;
            }
          case EK_F64:
            {
              double d = v[c];
              put (&p, &d, 8, be);
              break;
            }
          case EK_I32:
            {
              int32_t q = (int32_t)quantise (w, k, fs, v[c]);
              put (&p, &q, 4, be);
              break;
            }
          case EK_I16:
            {
              int16_t q = (int16_t)quantise (w, k, fs, v[c]);
              put (&p, &q, 2, be);
              break;
            }
          default:
            {
              int8_t q = (int8_t)quantise (w, k, fs, v[c]);
              put (&p, &q, 1, be);
              break;
            }
          }
    }
}

static size_t
write_binary (dp_wfm_writer_state_t *w, const float _Complex *iq, size_t n)
{
  const int      k     = KIND[w->stype];
  const size_t   elem  = ELEM[k];
  const size_t   be    = w->be;
  const unsigned comps = stype_comps (w->stype);
  const float    fs    = wire_scale (w);
  if (grow (w, n * comps * elem))
    return 0;
  switch (k)
    {
    case EK_F32:
      convert (w, iq, n, EK_F32, comps, be, fs);
      break;
    case EK_F64:
      convert (w, iq, n, EK_F64, comps, be, fs);
      break;
    case EK_I32:
      convert (w, iq, n, EK_I32, comps, be, fs);
      break;
    case EK_I16:
      convert (w, iq, n, EK_I16, comps, be, fs);
      break;
    default:
      convert (w, iq, n, EK_I8, comps, be, fs);
      break;
    }
  const size_t stride = comps * elem;
  size_t       bytes  = n * stride;
  if (w->pipe)
    return pipe_write (w, w->buf, bytes) / stride;
  return fwrite (w->buf, 1, bytes, w->fp) / stride;
}

size_t
dp_wfm_writer_write (dp_wfm_writer_state_t *w, const float _Complex *iq,
                     size_t n)
{
  if (!w || (n && !iq))
    return 0;
  if (n && w->err && !w->pipe) /* a pipe says more: pipe_write() */
    {
      errno = w->err;
      return 0;
    }
  size_t done = w->ft != DP_WFM_FT_CSV ? write_binary (w, iq, n)
                : w->pipe              ? write_csv_pipe (w, iq, n)
                                       : write_csv (w, w->fp, iq, n);
  w->written += done;
  if (done < n)
    {
      if (!w->pipe && ferror (w->fp))
        fault (w, errno);
      if (w->err)
        errno = w->err;
    }
  return done;
}

int
dp_wfm_writer_add_keyword (dp_wfm_writer_state_t *w, const char *tag,
                           char type, const void *value, size_t count)
{
  if (!w || w->ft != DP_WFM_FT_BLUE) /* only BLUE has an extended header */
    return -1;
  size_t esz = dp_wfm_kw_elem_size (type);
  if (esz == 0 || !tag || !value || count == 0)
    return -1;
  /* The HCB keyword area is NOT general-purpose storage. BLUE 1.1 3.4 is
     explicit: "only those keywords explicitly listed below belong in the HCB
     keywords area; all other keywords belong in the Extended Header", the
     area being 92 bytes total. Steering a user keyword there is not merely
     discouraged -- 3.4 also says that when the block fills, X-Midas and
     NeXtMidas "will delete (or refuse to insert) user-defined keywords in
     the HCB in order to make room" for IO and VER. So a user keyword put
     here is one another tool is licensed to silently drop.
     Only the six standard main-header keywords qualify, and only as ASCII
     (the area has no type field, so a numeric value would come back a
     string). Everything else goes to the extended header below. */
  if (type == 'A' && is_hcb_keyword (tag)
      && hcb_kw_append (w, tag, (const char *)value, count) == 0)
    return 0;
  /* A standard keyword that did not fit falls through to the extended header
     rather than being lost — its meaning is defined by its tag, and 3.4's
     own remedy for a full HCB area is to move keywords out of it. */

  size_t need = dp_wfm_kw_entry_size (strlen (tag), count * esz);
  if (w->kwlen + need > w->kwcap)
    {
      size_t   ncap = w->kwcap ? w->kwcap * 2 : 256;
      uint8_t *p;
      while (ncap < w->kwlen + need)
        ncap *= 2;
      p = (uint8_t *)realloc (w->kw, ncap);
      if (!p)
        return -1;
      w->kw    = p;
      w->kwcap = ncap;
    }
  size_t got = dp_wfm_kw_encode (w->kw + w->kwlen, w->kwcap - w->kwlen, tag,
                                 type, value, count, w->be);
  if (got == 0)
    return -1;
  w->kwlen += got;
  return 0;
}

/* Patch the HCB's own keyword area (keylength at 160, keywords at 164) with
   whatever add_keyword steered there. Written at close for symmetry with the
   extended header, though unlike that one it needs no new blocks -- the area
   is part of the 512-byte header that is already on disk. */
static int
write_hcb_keywords (dp_wfm_writer_state_t *w)
{
  uint8_t  b[4];
  int32_t  klen = (int32_t)w->hcbkwlen;
  uint8_t *q    = b;
  put (&q, &klen, 4, w->be);
  if (fseek (w->fp, 160, SEEK_SET) != 0 || fwrite (b, 1, 4, w->fp) != 4)
    return -1;
  if (fwrite (w->hcbkw, 1, w->hcbkwlen, w->fp) != w->hcbkwlen)
    return -1;
  return fseek (w->fp, 0, SEEK_END);
}

/* Append the buffered keywords as the extended header and patch ext_start /
   ext_size into the HCB. Called from close, after the data is complete: BLUE
   §3.3 explicitly allows the extended header to follow the data section, which
   is the only workable order for a stream whose length is unknown up front.
   The extended header must begin on a 512-byte boundary, so the gap is zero-
   filled -- also §3.3's suggested use for that slack. */
static int
write_ext_header (dp_wfm_writer_state_t *w)
{
  if (fseek (w->fp, 0, SEEK_END) != 0)
    return -1;
  long end = ftell (w->fp);
  if (end < 0)
    return -1;
  long pad = (512 - (end % 512)) % 512;
  for (long i = 0; i < pad; i++)
    if (fputc (0, w->fp) == EOF)
      return -1;
  long start = end + pad;
  if (fwrite (w->kw, 1, w->kwlen, w->fp) != w->kwlen)
    return -1;

  int32_t  blocks = (int32_t)(start / 512);
  int32_t  size   = (int32_t)w->kwlen;
  uint8_t  b[8];
  uint8_t *p = b;
  put (&p, &blocks, 4, w->be); /* ext_start, in 512-byte blocks */
  put (&p, &size, 4, w->be);   /* ext_size, in bytes */
  if (fseek (w->fp, 24, SEEK_SET) != 0 || fwrite (b, 1, 8, w->fp) != 8)
    return -1;
  return fseek (w->fp, 0, SEEK_END);
}

/* Property accessors for the generated binding's computed properties. Keeping
   these means the state layout stays private to this file. */
double
dp_wfm_writer_get_clip_fraction (const dp_wfm_writer_state_t *w)
{
  return dp_wfm_writer_clip_fraction (w);
}

double
dp_wfm_writer_get_peak_dbfs (const dp_wfm_writer_state_t *w)
{
  double p = dp_wfm_writer_peak (w);
  return (p > 0.0) ? 20.0 * log10 (p) : -INFINITY;
}

bool
dp_wfm_writer_get_clipped (const dp_wfm_writer_state_t *w)
{
  /* What actually saturated, not what a threshold predicts would have.
     This used to be `peak > 1.0 && stype >= 2`, which was wrong twice: the
     index test called SF32 and SF64 integers once the scalar types were
     appended after the complex ones, and a peak is a MAGNITUDE, so it
     cannot separate -1.0 (exact, -32768) from +1.0 (saturates, 32768 ->
     32767) even though only one of them clips. A float format never reaches
     the quantiser, so its flag is never set and it correctly reports
     false -- a float capture above full scale is merely loud. */
  return w && w->satd;
}

/* Emit the metadata sidecar for a path-opened writer.

   For SigMF it is half the capture: the data file is undecodable on its own,
   because the datatype, sample rate and centre frequency live only in the
   sidecar. A writer that emits one half is not writing a lean capture, it is
   writing an unreadable one — which is what this used to do unless the caller
   went through Composer and produced the JSON itself.

   For raw and CSV it is the answer to a footgun of the same family: the
   constructor already takes fs, fc and t0 for every file type and those two
   simply DROPPED them, handing back a file whose own author's metadata no
   longer existed anywhere. Nothing about raw or CSV forbids the metadata; the
   containers just have no room for it, and a sidecar is room. It is
   SigMF-SHAPED rather than a SigMF capture (the spec pairs `.sigmf-data`, and
   for CSV `core:datatype` names the value domain the samples were quantised
   to rather than a byte layout), so it is named by appending — see
   dp_wfm_meta_path — and documented as a sidecar, never advertised as SigMF.

   BLUE never gets one: its header already carries fs, fc and the timecode, so
   a sidecar would be a second copy of all three, free to drift.

   Written at close, not at open, because the annotations describe a completed
   capture. A writer with no scene has nothing to annotate, so `annotations`
   comes out empty; one given a scene (dp_wfm_writer_annotate) reads its
   resolved segments here and gets one row per source per instance, through
   the builder wfmgen and Composer.to_sigmf use, with THIS writer's sample
   type, rate, centre frequency and start: one source for every field
   (doppler#2564). They describe the scene whole, so a capture that a full
   disk cut short goes without. Returns 0 on success, and leaves no half a
   sidecar. */
static int
write_sigmf_sidecar (dp_wfm_writer_state_t *w)
{
  char meta_path[1024];
  dp_wfm_meta_path (w->path, meta_path, sizeof meta_path);
  size_t                  n_segs = 0;
  const dp_wfm_segment_t *segs
      = w->scene && !w->err ? dp_wfm_scene_segments (w->scene, &n_segs) : NULL;
  char *json = dp_wfm_sigmf_meta_json (w->stype, w->be, w->fs, w->fc, w->t0,
                                       segs, segs ? n_segs : 0);
  if (!json)
    return -1;
  FILE *mf  = fopen (meta_path, "w");
  int   rc  = -1;
  int   err = errno;
  if (mf)
    {
      rc  = (fputs (json, mf) >= 0) ? 0 : -1;
      err = errno;
      if (fclose (mf) != 0)
        {
          err = rc ? err : errno;
          rc  = -1;
        }
      if (rc)
        (void)remove (meta_path);
    }
  free (json);
  errno = err;
  return rc;
}

/* Make what has been written observable, without finishing the capture.
   close()'s error discipline minus the finalisation, and the ferror() check
   is first for the reason close() documents at length: a rejected write
   leaves nothing buffered, so fflush alone reports success afterwards.

   The second reason to have this is alignment, not durability. write() emits
   whole samples, so a flush BETWEEN write calls leaves the file ending on a
   sample boundary -- which is what lets a follower read it without meeting a
   partial sample. An implicit stdio flush, triggered mid-fwrite when the
   buffer fills, does not. See docs/design/end-of-capture.md. */
int
dp_wfm_writer_flush (dp_wfm_writer_state_t *w)
{
  if (!w || !w->fp)
    return -1;
  if (!w->err && (w->cut || ferror (w->fp)))
    fault (w, EIO); /* not by a write of ours: nobody knows why */
  if (!w->err && fflush (w->fp) != 0)
    fault (w, errno);
  if (!w->err)
    return 0;
  errno = w->err;
  return -1;
}

int
dp_wfm_writer_close (dp_wfm_writer_state_t *w)
{
  int rc = 0, err = 0;
  if (w)
    {
      /* Did the capture actually land? Asked first, because the header and the
         sidecar say what the file holds. ferror() is the durable record that
         an earlier write failed: a rejected write leaves nothing buffered, so
         fflush() alone would cheerfully report success afterwards. And
         fflush() is where buffered data finally reaches the disk. */
      if (!w->pipe && (ferror (w->fp) || fflush (w->fp) != 0))
        fault (w, errno);
      if (w->cut == CUT_LOST || (w->err && !w->pipe))
        {
          rc  = -1;
          err = w->err;
        }
      /* patch BLUE data_size from the actual count when the stream seeks */
      if (w->ft == DP_WFM_FT_BLUE && fseek (w->fp, 0, SEEK_CUR) == 0)
        {
          double   data_size = (double)(w->written * stype_bytes (w->stype));
          uint8_t  b[8];
          uint8_t *p = b;
          put (&p, &data_size, 8, w->be);
          if (fseek (w->fp, 40, SEEK_SET) != 0 || fwrite (b, 1, 8, w->fp) != 8
              || fseek (w->fp, 0, SEEK_END) != 0
              || (w->hcbkwlen && write_hcb_keywords (w) != 0)
              || (w->kwlen && !w->err && write_ext_header (w) != 0))
            {
              err = rc ? err : errno;
              rc  = -1;
            }
        }
      int                regular = 0;
      unsigned long long bytes   = 0;
      const int          in_file
          = dp__fd_stat (fileno (w->fp), &regular, &bytes) == 0 && regular;
      /* Only a path-opened writer owns its FILE; when the caller supplied it,
         closing is theirs, so we fflush to learn whether OUR writes made it
         out and leave the stream open. */
      if ((w->owns_fp ? fclose (w->fp) : fflush (w->fp)) != 0)
        {
          err = rc ? err : errno;
          rc  = -1;
        }
      if (rc && w->csv && in_file)
        drop_half_a_line (w->csv);
      /* After the data half is safely down, and for a capture that a full
         disk cut short too: what is in the file is right, and without its
         sidecar nobody can read it. A failed sidecar fails the close for raw
         and CSV too, and deliberately: the caller asked for their metadata to
         be preserved, and silently landing a capture whose fs and fc exist
         nowhere is the very outcome this writes the file to prevent. Opt out
         with sidecar=false to make the data file the only thing that can
         fail. */
      if (!w->cut && w->path && (!w->err || in_file)
          && write_sigmf_sidecar (w) != 0)
        {
          err = rc ? err : errno;
          rc  = -1;
        }
      free (w->path);
      free (w->csv);
      free (w->kw);
      free (w->buf);
      free (w);
      if (rc)
        errno = err; /* the first failure's, whatever came after it */
    }
  return rc;
}

int
dp_wfm_writer_annotate (dp_wfm_writer_state_t        *w,
                        const dp_wfm_compose_state_t *scene)
{
  /* Only a writer that owes a sidecar has anywhere to put the rows, and
     `path` is set exactly then (never for BLUE, whose header has no
     annotations, nor for an fp-opened or sidecar=false writer). Refused
     rather than accepted and dropped at close. */
  if (!w || !scene || !w->path)
    return DP_ERR_INVALID;
  w->scene = scene;
  return DP_OK;
}

/* The object binding's fallible destructor (gh-541): jm generates a close()
   that raises when this returns non-zero, so the finaliser's status reaches
   the caller. dp_wfm_writer_close() is the implementation; C callers use it
   directly. */
int
dp_wfm_writer_destroy (dp_wfm_writer_state_t *w)
{
  return dp_wfm_writer_close (w);
}

static char *
copy_of (const char *text)
{
  const size_t n   = strlen (text) + 1u;
  char        *out = malloc (n);
  return out ? memcpy (out, text, n) : NULL;
}

/* Path-opening + FILE-owning variant for the generated `Writer` handle (jm
 * kind="handle"): the handle wants create(path,…) -> writer*, and close must
 * release the FILE (the old CPython capsule owned it). Opens the file,
 * delegates to dp_wfm_writer_open, and marks the FILE owned so
 * dp_wfm_writer_close fclose's it. */
dp_wfm_writer_state_t *
dp_wfm_writer_create (const char *path, double fs, int file_type,
                      int sample_type, int endian, double fc, size_t total,
                      double headroom, double t0, bool sidecar)
{
  /* A SigMF capture is a PAIR whose two halves are found by name:
     `<base>.sigmf-data` holds the samples, `<base>.sigmf-meta` holds the
     datatype without which they cannot be decoded. Naming is part of the
     format, not decoration, so the extension is required rather than
     silently corrected -- writing `other.bin` plus `other.sigmf-meta` would
     produce a pair no SigMF reader looks for, and rewriting the caller's path
     under them would be a worse surprise than saying so. */
  if (file_type == DP_WFM_FT_SIGMF
      && !(strlen (path) >= 11
           && strcmp (path + strlen (path) - 11, ".sigmf-data") == 0))
    {
      errno = EINVAL;
      return NULL;
    }
  int   is_pipe;
  FILE *fp = open_path (path, &is_pipe);
  if (!fp)
    return NULL;
  dp_wfm_writer_state_t *w
      = dp_wfm_writer_open (fp, (dp_wfm_filetype_t)file_type, sample_type,
                            endian, fs, fc, total, t0);
  if (!w)
    {
      const int err = errno;
      fclose (fp);
      errno = err;
      return NULL;
    }
  w->owns_fp = 1;
  w->pipe    = is_pipe;
  if (is_pipe)
    (void)fflush (fp); /* a BLUE header: an empty pipe has room for it */
  /* Remembering the path is what commits this writer to a sidecar at close.
     SigMF always: the sidecar is half the capture, so `sidecar=false` cannot
     turn it off -- a lone `.sigmf-data` is not a leaner capture, it is an
     undecodable one, and the flag would be a way to write a broken file.
     Raw and CSV by default, because they have nowhere else to keep the fs,
     fc and t0 the caller already supplied. BLUE never: its header carries all
     three already. */
  if (w->ft == DP_WFM_FT_SIGMF
      || (sidecar && (w->ft == DP_WFM_FT_RAW || w->ft == DP_WFM_FT_CSV)))
    w->path = copy_of (path);
  if (w->ft == DP_WFM_FT_CSV && !is_pipe)
    w->csv = copy_of (path);
  /* headroom dB → a single output gain (10^(-H/20)); 0 dB is a no-op. Folded
   * in here so headroom is a plain ctor arg, not a create_post over a non-ctor
   * param the generated create-call would mis-pass. */
  if (headroom != 0.0)
    dp_wfm_writer_set_gain (w, pow (10.0, -headroom / 20.0));
  return w;
}

void
dp_wfm_writer_track_clipping (dp_wfm_writer_state_t *w, int on)
{
  if (w)
    w->track = on ? 1 : 0;
}

void
dp_wfm_writer_set_gain (dp_wfm_writer_state_t *w, double gain)
{
  if (w)
    w->gain = (float)gain;
}

double
dp_wfm_writer_peak (const dp_wfm_writer_state_t *w)
{
  return w ? (double)w->peak : 0.0;
}

double
dp_wfm_writer_clip_fraction (const dp_wfm_writer_state_t *w)
{
  if (!w || w->ntrk == 0)
    return 0.0;
  return (double)w->nclip / (double)w->ntrk;
}

/* SigMF "cf32_le"-style datatype string (a single-byte element has no endian
   suffix, because it has no byte order to state).

   SigMF spells real types `rf32_le`, NOT `f32_le` -- its complex/real prefix
   is its own vocabulary and does not match doppler's `--sample-type` names.
   Writing `cf32_le` for a real capture would be a sidecar that lies about
   its own data, which is worse than refusing one. */
static void
sigmf_datatype (int stype, int be, char *out, size_t cap)
{
  static const char *const ELEMNAME[5] = { "f32", "f64", "i32", "i16", "i8" };
  const int                k           = KIND[stype];
  const char               pfx = (stype_comps (stype) == 2u) ? 'c' : 'r';
  if (k == EK_I8)
    snprintf (out, cap, "%c%s", pfx, ELEMNAME[k]);
  else
    snprintf (out, cap, "%c%s_%s", pfx, ELEMNAME[k], be ? "be" : "le");
}

/* Merge one caller-supplied JSON object's members into `dst`, replacing a key
   that is already there rather than adding a second copy of it -- cJSON is
   happy to hold duplicates, and a document with two "core:dataset" keys is a
   document whose meaning depends on which one the reader finds first. */
static void
merge_object (cJSON *dst, const char *json)
{
  if (!dst || !json || !*json)
    return;
  cJSON *extra = cJSON_Parse (json);
  if (!extra || !cJSON_IsObject (extra))
    {
      cJSON_Delete (extra);
      return;
    }
  cJSON *it = extra->child;
  while (it)
    {
      cJSON *next = it->next;
      cJSON *dup  = cJSON_Duplicate (it, 1);
      if (dup)
        {
          if (cJSON_GetObjectItemCaseSensitive (dst, it->string))
            cJSON_ReplaceItemInObjectCaseSensitive (dst, it->string, dup);
          else
            cJSON_AddItemToObject (dst, it->string, dup);
        }
      it = next;
    }
  cJSON_Delete (extra);
}

char *
dp_wfm_sigmf_meta_json (int sample_type, int endian, double fs, double fc,
                        double t0_unix_sec, const dp_wfm_segment_t *segs,
                        size_t n_segs)
{
  return dp_wfm_sigmf_meta_json_ex (sample_type, endian, fs, fc, t0_unix_sec,
                                    segs, n_segs, NULL, NULL, 0);
}

char *
dp_wfm_sigmf_meta_json_ex (int sample_type, int endian, double fs, double fc,
                           double t0_unix_sec, const dp_wfm_segment_t *segs,
                           size_t n_segs, const char *extra_global_json,
                           const char *const *annotations, size_t n_ann)
{
  cJSON *root = cJSON_CreateObject ();
  if (!root)
    return NULL;

  /* An unstated rate is DERIVED from the segments being serialised, because
     they already carry one and this same document is already using it: the
     annotation edges below are ±fs/(2*sps) computed from `s->fs`. Omitting
     `core:sample_rate` while emitting those edges withheld a rate the
     document demonstrably knew -- the caller was made to restate, as an
     argument, a value the scene already holds.

     Only when every segment AGREES. `fs` is per segment, and no single
     core:sample_rate is true of a stream whose segments disagree, so that
     case stays unstated rather than picking one.

     An explicit `fs` always wins and is never second-guessed: a caller
     rendering the scene at a resampled rate is describing the FILE, and the
     file is what this document annotates. */
  if (fs == 0.0)
    fs = dp_wfm_scene_fs (segs, n_segs); /* the one rule (doppler#1733) */

  cJSON *g = cJSON_AddObjectToObject (root, "global");
  char   dt[16];
  sigmf_datatype (sample_type, endian, dt, sizeof dt);
  cJSON_AddStringToObject (g, "core:datatype", dt);
  /* core:sample_rate is OPTIONAL in SigMF 1.0.0 -- `core:datatype` and
     `core:version` are the only required members of `global` -- so an
     unknown rate is OMITTED rather than emitted as a number. Writing the
     ctor's old 1e6 default here is what made an undeclared capture claim
     1 MHz in a file that outlives the process; an absent key says "not
     stated", which is the truth and is what a reader can act on. */
  if (fs != 0.0)
    cJSON_AddNumberToObject (g, "core:sample_rate", fs);
  cJSON_AddStringToObject (g, "core:version", "1.0.0");
  cJSON_AddStringToObject (g, "core:description", "doppler wfmgen");
  cJSON_AddStringToObject (g, "core:author", "doppler wfmgen");
  /* The caller's own `global` members -- a `core:dataset` naming the file
     these annotations index, a `core:metadata_only` when nothing was
     recorded, a `doppler:telemetry` pointing at the run's record file. They
     go in HERE, through the one emitter, rather than in a second document
     builder that would have to restate the omit rules above. */
  merge_object (g, extra_global_json);

  cJSON *caps = cJSON_AddArrayToObject (root, "captures");
  cJSON *cap0 = cJSON_CreateObject ();
  cJSON_AddNumberToObject (cap0, "core:sample_start", 0);
  /* core:datetime is the capture's start instant, and SigMF specifies it as
     ISO 8601 with separators -- the extended spelling, not the filename-safe
     basic one doppler names files with. Same omit-when-unset rule as the
     sample rate: an unset t0 must not be rendered as 1970. Microseconds is
     the useful precision here; a BLUE timecode is a double of seconds, whose
     own resolution near the present is about half a microsecond. */
  if (dp_wfm_timecode_is_set (t0_unix_sec))
    {
      double   whole = floor (t0_unix_sec);
      uint32_t nsec  = (uint32_t)((t0_unix_sec - whole) * 1e9);
      char     iso[DP_ISOTIME_MAX];
      if (dp_isotime_format_as (iso, sizeof iso, (int64_t)whole, nsec,
                                DP_ISOTIME_USEC, DP_ISOTIME_EXTENDED)
          > 0)
        cJSON_AddStringToObject (cap0, "core:datetime", iso);
    }
  /* Omitted when unstated, for the same reason as the rate above and by the
     same convention the rest of the library already follows: the BLUE writer
     has always skipped its `FREQ` keyword at fc == 0.0, and the reader's
     `has_fc` / DP_WFM_FC_NONE exist precisely so an absent centre frequency
     reads as "not found" instead of "DC". `core:frequency` is optional in
     SigMF 1.0.0, so writing a confident 0 was the odd one out -- and it
     asserts a baseband capture on every file that simply never said. */
  if (fc != 0.0)
    cJSON_AddNumberToObject (cap0, "core:frequency", fc);
  cJSON_AddItemToArray (caps, cap0);

  cJSON *anns = cJSON_AddArrayToObject (root, "annotations");
  /* One annotation per SOURCE per rendered INSTANCE, from ONE row.
   *
   * dp_wfm_compose_draws() replays the ranged draws (repeats instancing,
   * jittered delays/gaps, intrinsic dsss on-times) AND the drawn
   * freq/f_end/snr/level, through the same helpers the composer renders
   * through. Reading the timing from a replay and the values from the source
   * struct is what this used to do, and for a ranged field that struct still
   * holds `lo`: a `--freq 11200:12800 --snr 8:14` scene wrote 11200 Hz and
   * 8 dB on EVERY annotation, beside a sample-accurate start. Measured
   * against the capture, up to 1224 Hz and 6.0 dB out (doppler#1086). The
   * exact half is what stopped anyone looking at the other. */
  size_t         n_rows = dp_wfm_compose_draws (segs, n_segs, NULL, 0);
  dp_wfm_draw_t *rows   = n_rows ? dp_mallocn (n_rows, sizeof *rows) : NULL;
  if (rows)
    (void)dp_wfm_compose_draws (segs, n_segs, rows, n_rows);
  for (size_t r = 0; rows && r < n_rows; r++)
    {
      const dp_wfm_draw_t    *d     = &rows[r];
      const dp_wfm_segment_t *s     = &segs[d->seg];
      size_t                  start = d->start + d->delay;
      {
        const dp_wfm_source_t *src = &s->sources[d->src];
        cJSON                 *a   = cJSON_CreateObject ();
        cJSON_AddNumberToObject (a, "core:sample_start", (double)start);
        cJSON_AddNumberToObject (a, "core:sample_count", (double)d->on);
        /* Occupied band: a chirp spans f_start..f_end; a modulated source
         * (pn/bpsk/qpsk) is ~fs/sps wide about its centre; tone/noise are a
         * line at the offset. Every frequency here is the DRAWN one. */
        double bw, center;
        if (src->type == DP_WFM_SYNTH_CHIRP)
          {
            double lo = d->freq < d->f_end ? d->freq : d->f_end;
            double hi = d->freq < d->f_end ? d->f_end : d->freq;
            cJSON_AddNumberToObject (a, "core:freq_lower_edge", fc + lo);
            cJSON_AddNumberToObject (a, "core:freq_upper_edge", fc + hi);
          }
        else
          {
            /* An ofdm source occupies its channel, not fs / sps: the
               bandwidth field (0 is the 20 MHz default of a C source that
               skipped the defaults). */
            bw = src->type == DP_WFM_SYNTH_FRAMES
                     ? (src->bandwidth > 0.0 ? src->bandwidth : 20e6)
                 : (src->type >= 2 && src->sps > 0) ? s->fs / (double)src->sps
                                                    : 0.0;
            center = fc + d->freq;
            cJSON_AddNumberToObject (a, "core:freq_lower_edge",
                                     center - bw / 2.0);
            cJSON_AddNumberToObject (a, "core:freq_upper_edge",
                                     center + bw / 2.0);
          }
        if (src->type >= 0 && src->type < DP_N_TYPES)
          cJSON_AddStringToObject (a, "core:label", DP_TYPE_NAMES[src->type]);
        cJSON_AddNumberToObject (a, "wfmgen:snr", d->snr);
        /* Emitted because it is DRAWN and otherwise unrecoverable: a ranged
           --level had no annotation key at all, so its per-instance value was
           the one drawn quantity a scorer could not read back. */
        cJSON_AddNumberToObject (a, "wfmgen:level_db", d->level);
        if (src->snr_mode >= 0 && src->snr_mode < 4)
          cJSON_AddStringToObject (a, "wfmgen:snr_mode",
                                   DP_MODE_NAMES[src->snr_mode]);
        cJSON_AddNumberToObject (a, "wfmgen:sps", src->sps);
        cJSON_AddNumberToObject (a, "wfmgen:seed", src->seed);
        cJSON_AddNumberToObject (a, "wfmgen:pn_length", src->pn_length);
        cJSON_AddNumberToObject (a, "wfmgen:pn_poly", src->pn_poly);
        /* The "dsss" core:label can't distinguish a synchronous burst
         * (integer chips/symbol, framed) from a continuous asynchronous
         * stream — only symbol_rate does. Emit it for a continuous source so
         * a scorer knows the outer symbol clock; mirror the JSON face's
         * data-source label ("none" for code-only, omitted for the
         * data-modulated default), and the code-only window when there is
         * one. Burst dsss and every other type omit these keys
         * (symbol_rate <= 0). */
        if (src->type == DP_WFM_SYNTH_DSSS && src->symbol_rate > 0.0)
          {
            cJSON_AddNumberToObject (a, "wfmgen:symbol_rate",
                                     src->symbol_rate);
            if (src->dsss_code_only)
              cJSON_AddStringToObject (a, "wfmgen:data", "none");
            /* The per-frame code-only window, when the stream has one: a
               scorer needs it to know which symbols carry no data. */
            if (src->frame_symbols)
              {
                cJSON_AddNumberToObject (a, "wfmgen:code_only_symbols",
                                         (double)src->code_only_symbols);
                cJSON_AddNumberToObject (a, "wfmgen:frame_symbols",
                                         (double)src->frame_symbols);
              }
          }
        /* An ofdm source's configuration, as given, by the names its faces
           use: what a scorer needs to know which PPDUs the frames below are.
           The rate is `wlan` (Mb/s) when that is how the source spelled it,
           else the constellation and code rate: the two spellings are
           exclusive, so the unused pair is not written (it would read as
           bpsk 1/2). The MAC header's octets are written when the header is
           literal bits; a generated Field (a PN header) is in the scene
           record under its own spelling. The idle gap is noise, not signal. */
        if (src->type == DP_WFM_SYNTH_FRAMES)
          {
            /* lte or nr: the standard, its cell and control region (the
               resolved source's, the standard's own when not given),
               beside the constellation below. A downlink has no code rate,
               MAC, scrambler or gap, so none of those is written. */
            const int cell
                = src->standard > 0 && src->standard < DP_N_OFDM_STANDARDS;
            if (cell)
              {
                cJSON_AddStringToObject (
                    a, "wfmgen:standard",
                    DP_OFDM_STANDARD_NAMES[src->standard]);
                cJSON_AddNumberToObject (a, "wfmgen:cell_id",
                                         (double)src->cell_id);
                cJSON_AddNumberToObject (a, "wfmgen:control_symbols",
                                         (double)src->control_symbols);
              }
            if (src->wlan)
              cJSON_AddNumberToObject (a, "wfmgen:wlan", (double)src->wlan);
            else
              {
                /* every name but auto, which a record never holds: qam256
                   follows it */
                if (src->constellation >= 0
                    && src->constellation < DP_N_OFDM_CONSTELLATIONS
                    && src->constellation != DP_OFDM_CONSTELLATION_AUTO)
                  cJSON_AddStringToObject (
                      a, "wfmgen:constellation",
                      DP_OFDM_CONSTELLATION_NAMES[src->constellation]);
                if (!cell && src->code_rate >= 0 && src->code_rate < 4)
                  cJSON_AddStringToObject (
                      a, "wfmgen:code_rate",
                      DP_OFDM_CODE_RATE_NAMES[src->code_rate]);
              }
            if (!cell && src->mac >= 0 && src->mac < 3)
              cJSON_AddStringToObject (a, "wfmgen:mac",
                                       DP_OFDM_MAC_NAMES[src->mac]);
            if (!cell && src->mac_header.bits && src->mac_header.len >= 8u)
              {
                /* octets, the first bit of each eight most significant */
                char hex[2u * 32u + 1u];
                /* a validated header is 24 or 30 octets; clamp for a caller
                   that skipped the validator */
                const size_t n_oct = src->mac_header.len / 8u < 32u
                                         ? src->mac_header.len / 8u
                                         : 32u;
                for (size_t k = 0; k < n_oct; k++)
                  {
                    unsigned b = 0;
                    for (unsigned q = 0; q < 8u; q++)
                      b = (b << 1) | (src->mac_header.bits[8u * k + q] & 1u);
                    (void)snprintf (hex + 2u * k, 3u, "%02x", b);
                  }
                cJSON_AddStringToObject (a, "wfmgen:mac_header", hex);
              }
            if (!cell)
              cJSON_AddNumberToObject (a, "wfmgen:scrambler_init",
                                       (double)src->scrambler_init);
            cJSON_AddNumberToObject (
                a, "wfmgen:window", (double)dp_wfm_source_window (src, s->fs));
            if (!cell)
              cJSON_AddNumberToObject (a, "wfmgen:gap", (double)src->gap);
            cJSON_AddNumberToObject (a, "wfmgen:bandwidth",
                                     dp_wfm_source_bandwidth (src));
          }
        /* The truth for scoring (docs/design/frames.md): what the
         * source's data sent, as the record carries it -- frames, the fill
         * bits padding the last, idle frames, the source bits read and a
         * file's or stdin's hash. Per instance, which is what a row is: a
         * finite source sends the same frames in every instance, and a
         * stream has only one. Written at close, after the run, so the idle
         * count is final; a source that sent nothing writes none. */
        const dp_wfm_data_stats_t *ds = &src->data_sent;
        if (ds->frames || ds->idle_frames)
          {
            cJSON_AddNumberToObject (a, "wfmgen:frames", (double)ds->frames);
            cJSON_AddNumberToObject (a, "wfmgen:pad_bits",
                                     (double)ds->pad_bits);
            cJSON_AddNumberToObject (a, "wfmgen:idle_frames",
                                     (double)ds->idle_frames);
            cJSON_AddNumberToObject (a, "wfmgen:data_bits", (double)ds->bits);
            if (ds->hashed)
              {
                char h[19]; /* "0x" + 16 hex digits */
                (void)snprintf (h, sizeof h, "0x%016" PRIx64, ds->hash);
                cJSON_AddStringToObject (a, "wfmgen:data_hash", h);
              }
          }
        /* Clock Doppler, from the DRAWN row for the same reason snr and
         * level are: a ranged `--doppler 0:5` scene has one span in the spec
         * and a different value on every instance, and the annotation is the
         * only place the instance's own value survives. Emitted only when a
         * channel was actually built (both zero means none), so a scene
         * without Doppler writes exactly the sidecar it always did. */
        if (d->doppler != 0.0 || d->doppler_rate != 0.0)
          {
            cJSON_AddNumberToObject (a, "wfmgen:doppler_ppm", d->doppler);
            cJSON_AddNumberToObject (a, "wfmgen:doppler_rate_ppm_s",
                                     d->doppler_rate);
            /* The carrier the ppm is referred to: without it the two numbers
               above do not name a frequency shift, only a time-base scale. */
            if (src->carrier_hz != 0.0)
              cJSON_AddNumberToObject (a, "wfmgen:carrier_hz",
                                       src->carrier_hz);
            cJSON_AddStringToObject (
                a, "wfmgen:doppler_lifetime",
                DP_DOPPLER_LIFETIME_NAMES[(src->doppler_lifetime
                                           == DP_WFM_DOPPLER_PERSIST)
                                              ? DP_WFM_DOPPLER_PERSIST
                                              : DP_WFM_DOPPLER_PER_INSTANCE]);
          }
        cJSON_AddItemToArray (anns, a);
      }
    }
  free (rows);

  /* Annotations the caller already rendered (dp_event_log's flat file is one
     JSON object per line). Appended AFTER the segments' so a document that
     carries both reads in the order it was produced. A line cJSON rejects is
     skipped rather than fatal: a killed run leaves a truncated last line, and
     losing the whole run to it would be the wrong trade. */
  for (size_t i = 0; annotations && i < n_ann; i++)
    {
      if (!annotations[i])
        continue;
      cJSON *a = cJSON_Parse (annotations[i]);
      if (a && cJSON_IsObject (a))
        cJSON_AddItemToArray (anns, a);
      else
        cJSON_Delete (a);
    }

  char *out = cJSON_PrintUnformatted (root);
  cJSON_Delete (root);
  return out;
}
