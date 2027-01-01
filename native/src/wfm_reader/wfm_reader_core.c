/*
 * wfm_reader.c — input file types for generated IQ (the dual of wfm_writer).
 *
 * Auto-detects raw / CSV / BLUE type-1000 (attached or detached) / SigMF and
 * yields unit-scale float _Complex samples. File-type parsing and the
 * wire→unit conversion live here, in C; the Python `Reader` is a thin binding.
 */
#include "doppler/wfm_reader/wfm_reader_core.h"

#include "doppler/dp_interrupt.h"
#include "doppler/wfm/wfm_fd_private.h"
#include "doppler/wfm/wfm_time.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
/* For Sleep() in the follow-mode poll below. This is a .c, not a public
   header, so pulling windows.h in here costs no downstream consumer. */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <time.h>

#include "cJSON.h"
#include "doppler/dp_format.h"
#include "doppler/dp_isotime.h"
#include "doppler/i16_to_f32/i16_to_f32_core.h"
#include "doppler/i32_to_f32/i32_to_f32_core.h"
#include "doppler/i8_to_f32/i8_to_f32_core.h"
#include "doppler/wfm/wfm_keywords.h"
#include "doppler/wfm/wfm_path.h"

/* per sample_type (0 cf32, 1 cf64, 2 ci32, 3 ci16, 4 ci8) — mirror wfm_writer
 */
static const size_t ELEM[5] = { 4, 8, 4, 2, 1 }; /* bytes per component */
static const char   FMTCH[5]
    = { 'F', 'D', 'L', 'I', 'B' }; /* BLUE format char */
/* The wire types this reader decodes, in sample_type order, so full scale is
   asked of dp_format rather than tabulated a third time. There was a
   SCALE[] here; it and the writer's copy and wfm_sink's literals were three
   statements of one constant, which is how they came to disagree with the
   cvt converters (doppler#1117). */
static const dp_sample_type_t STYPE_FMT[5]
    = { DP_CF32, DP_CF64, DP_CI32, DP_CI16, DP_CI8 };

/* The longest CSV line read from a file that grows or from a pipe. This
   library's writer stays well under it. */
#define CSV_LINE_MAX 512

/* The queue's first size, and so what one system call may bring. */
#define PIPE_CHUNK 65536u

struct dp_wfm_reader_state
{
  FILE             *fp;
  int               file_type;   /* dp_wfm_filetype_t */
  int               sample_type; /* 0..4 */
  int               mode;        /* dp_wfm_mode_t: 0 complex, 1 scalar */
  int               endian;      /* 0 le, 1 be */
  double            fs, fc;      /* Hz; 0 if unknown */
  size_t            num_samples; /* total complex samples; 0 if unknown */
  uint8_t          *scratch;     /* read buffer for binary file types */
  size_t            scratch_cap;
  dp_wfm_keyword_t *kw; /* decoded extended-header keywords (BLUE only) */
  /* The sidecar's `annotations` array as JSON text, re-printed by cJSON
     (numbers at 15 significant digits when within one ulp), or NULL when there
     is none: a non-SigMF capture, or a sidecar without the key (doppler#2565).
   */
  char  *ann;
  size_t nkw;
  /* Every field of the 512-byte HCB, decoded and carried as keyword entries
     so the existing tag/value codec serves the header dict too -- no second
     marshaller, and `header` and `keywords` can never disagree about how a
     double or an ASCII field is turned into a Python object. */
  dp_wfm_keyword_t *hdr;
  size_t            nhdr;
  /* BLUE declares its payload length, and anything after it (an extended
     header, X-Midas slack) is NOT samples. `bounded` says the limit is known;
     `remaining` counts down the samples still owed. Raw/CSV/SigMF run to EOF,
     which for them is the same thing. */
  int    bounded;
  size_t remaining;
  long   data_off;   /* byte offset of the first sample; seek()'s origin */
  size_t data_bytes; /* declared payload length in BYTES; 0 = run to EOF */
  /* The read position, in SAMPLES from data_off -- what `position` reports
     and what seek() sets. Carried rather than derived from ftell() because a
     CSV has no stride to divide a byte offset by, and one counter every read
     path advances is the only way the two file-type families can report the
     same thing. */
  size_t pos;
  int    fc_source;   /* dp_wfm_fc_source_t: which tag `fc` came from */
  size_t trailing;    /* payload bytes past the last whole sample */
  int    csv_counted; /* CSV num_samples has been scanned for (lazy) */
  int    csv_stuck;   /* a pipe brought a line that is no sample */
  int    fs_source;   /* dp_wfm_fs_source_t: which metadata `fs` came from */
  /* Following a capture that is still being written. `ending` is why the
     last read_follow() came back empty -- a dp_wfm_follow_end_t index, which
     is what the `ending` property decodes to a string, corresponding 1:1 to
     DP_OK / DP_ERR_EOF / _TIMEOUT / _INTERRUPTED. `follow_bounded` latches
     once the writer patches data_size -- the 0 -> N transition is the writer
     having finished, OBSERVED, rather than the promise the header opened
     with. See docs/design/end-of-capture.md. */
  uint32_t follow_timeout_ms; /* 0 = wait forever */
  int      ending;
  int      follow_bounded;
  /* How the follow loop learns a stop was requested. A capture reader has no
     business depending on the process interrupt primitive -- that is the
     caller's policy, and hard-wiring it would put dp_interrupt.c on the link
     line of every consumer of wfm_reader_core. So the predicate is injected;
     dp_wfm_reader_create_interruptible installs dp_interrupt_poll(), a test
     passes its own. NULL never stops. */
  int (*stop_fn) (void);
  double t0_unix_sec; /* capture start, UNIX seconds; 0 if unknown */
  int    t0_source;   /* dp_wfm_t0_source_t: where `t0` came from */
  /* Reading a pipe: `fp` is NULL then. It only goes forward, so what was
     read to learn the file type, and what a stop left unread, waits in `q`,
     from q_at to q_len. */
  int         piped;
  int         own_fd;   /* not stdin: ours to close */
  int         failed;   /* a read of it failed: the errno */
  char        said[96]; /* the sentence of _read_checked() */
  dp__fd_in_t in;
  uint8_t    *q;
  size_t      q_at, q_len, q_cap;
};

/* Copy sz bytes of *src into *dst, reversing on big-endian so the host (LE on
   both wheel targets) sees a native value. Inverse of wfm_writer's put(). */
static void
swab_copy (void *dst, const uint8_t *src, size_t sz, int be)
{
  uint8_t *d = dst;
  for (size_t k = 0; k < sz; k++)
    d[k] = be ? src[sz - 1 - k] : src[k];
}

static int
ends_with (const char *s, const char *suffix)
{
  size_t ls = strlen (s), lx = strlen (suffix);
  return ls >= lx && strcmp (s + ls - lx, suffix) == 0;
}

/* Decode ONE wire component (an I, or a Q, or a scalar-mode real sample) into
   a unit-scale float. Per-component rather than per-pair because BLUE 'S'
   files carry one component per sample; complex is just two calls. */
static float
convert_elem (const uint8_t *p, int stype, int be)
{
  switch (stype)
    {
    case 0:
      {
        float a;
        swab_copy (&a, p, 4, be);
        return a;
      }
    case 1:
      {
        double a;
        swab_copy (&a, p, 8, be);
        return (float)a;
      }
    case 2:
      {
        int32_t a;
        swab_copy (&a, p, 4, be);
        dp_i32_to_f32_state_t c
            = { .iscale = 1.0f / (float)dp_format_full_scale (DP_CI32) };
        return dp_i32_to_f32_step (&c, a);
      }
    case 3:
      {
        int16_t a;
        swab_copy (&a, p, 2, be);
        dp_i16_to_f32_state_t c
            = { .iscale = 1.0f / (float)dp_format_full_scale (DP_CI16) };
        return dp_i16_to_f32_step (&c, a);
      }
    default:
      {
        dp_i8_to_f32_state_t c
            = { .iscale = 1.0f / (float)dp_format_full_scale (DP_CI8) };
        return dp_i8_to_f32_step (&c, (int8_t)p[0]);
      }
    }
}

/* Wire components per emitted sample: 2 for interleaved I/Q, 1 for scalar. */
static size_t
comps (int mode)
{
  return (mode == DP_WFM_MODE_SCALAR) ? 1u : 2u;
}

/* @p n samples at @p p, in the wire type, as complex64. */
static void
convert_block (const dp_wfm_reader_state_t *r, const uint8_t *p, size_t n,
               float _Complex *out)
{
  const size_t elem = ELEM[r->sample_type], nc = comps (r->mode);
  for (size_t i = 0; i < n; i++)
    {
      /* scalar mode has no Q component on the wire -- it reads as exactly 0,
         so an 'S' capture surfaces as a real signal on the real axis. */
      float re = convert_elem (p, r->sample_type, r->endian);
      float im = (nc == 2) ? convert_elem (p + elem, r->sample_type, r->endian)
                           : 0.0f;
      out[i]   = re + im * (float _Complex)I;
      p += nc * elem;
    }
}

/* Everything wfm_reader needs out of a 512-byte BLUE type-1000 HCB. */
typedef struct
{
  int    stype, mode, endian, detached;
  double fs;
  double timecode;   /* BLUE header byte 56: J1950 seconds, 0 = unset */
  double data_start; /* bytes from the start of the DATA file */
  size_t nsamples;
  size_t data_bytes; /* the HCB's data_size, unrounded */
  long   ext_off;    /* bytes from the start of the HEADER file; 0 = none */
  size_t ext_size;   /* extended-header length in bytes; 0 = none */
} blue_hcb_t;

/* Parse a 512-byte BLUE type-1000 HCB. Returns 0 on success, -1 if this is not
   a BLUE header — the "BLUE" magic at byte 0 is the gate, so a file that is
   not BLUE (a stray .hdr, a raw file that happens to be .det) is rejected,
   never mis-read. Every BLUE path (attached + detached) goes through here.

   The two-character `format` field (bytes 52..53) is [mode][type]: the mode
   says how many components make a sample, the type says how each component is
   stored. Both halves are validated — an unsupported mode (V/Q/M/T/…, three or
   more components per sample) is REJECTED rather than assumed to be
   interleaved I/Q, which would silently return garbage at the wrong stride. */
/* What the reader REPORTS as its sample type: one of the ten wavegen-order
   names, complex five then scalar five.

   `r->sample_type` is the ELEMENT index alone -- 0..4 -- because ELEM[],
   STYPE_FMT[] and convert_elem() are all indexed by it, and `r->mode` carries
   the component count separately. That split is right internally and wrong at
   the surface: a real float capture reporting `sample_type == "cf32"`
   alongside `mode == "scalar"` says two contradictory things, and the combined
   name is also exactly what dp_wfm_reader_create() accepts as a hint, so what
   you pass for a headerless file is what you get back. */
static int
reported_stype (const dp_wfm_reader_state_t *r)
{
  return r->sample_type + (r->mode == DP_WFM_MODE_SCALAR ? 5 : 0);
}

static int
parse_blue_hcb (const uint8_t h[512], blue_hcb_t *o)
{
  if (memcmp (h, "BLUE", 4) != 0) /* validate the magic before trusting it */
    return -1;
  int be = (memcmp (h + 4, "IEEE", 4) == 0); /* EEEI = le, IEEE = be */

  int md; /* format mode (byte 52): components per sample */
  if (h[52] == 'C')
    md = DP_WFM_MODE_COMPLEX;
  else if (h[52] == 'S')
    md = DP_WFM_MODE_SCALAR;
  else
    return -1;

  char fmt = (char)h[53]; /* format type (byte 53): per-component storage */
  int  st  = -1;
  for (int i = 0; i < 5; i++)
    if (FMTCH[i] == fmt)
      st = i;
  if (st < 0)
    return -1;
  double  ds, dsz, xdelta;
  int32_t det, xstart, xsize;
  swab_copy (&det, h + 12, 4, be);
  swab_copy (&xstart, h + 24, 4, be);
  swab_copy (&xsize, h + 28, 4, be);
  swab_copy (&ds, h + 32, 8, be);
  swab_copy (&dsz, h + 40, 8, be);
  swab_copy (&xdelta, h + 264, 8, be);
  swab_copy (&o->timecode, h + 56, 8, be);
  o->stype      = st;
  o->mode       = md;
  o->endian     = be;
  o->fs         = (xdelta != 0.0) ? 1.0 / xdelta : 0.0;
  o->data_start = ds;
  /* data_size is BYTES; a scalar file packs one component per sample, so
     dividing by the complex size would under-count by 2x. Both forms are
     kept: the sample count is what callers want, the unrounded byte count is
     what shows a payload that does not divide into whole samples. */
  o->data_bytes = (dsz > 0.0) ? (size_t)dsz : 0u;
  o->nsamples   = (size_t)(dsz / (double)(comps (md) * ELEM[st]));
  o->detached   = (int)det;
  /* ext_start counts 512-byte BLOCKS from the start of the file; ext_size is
     in BYTES (§3.1.1.7/.8). Both live in the HEADER file, which for a detached
     capture is not the file the samples come from. */
  o->ext_off  = (xstart > 0) ? (long)xstart * 512L : 0L;
  o->ext_size = (xsize > 0) ? (size_t)xsize : 0u;
  return 0;
}

/* Append a keyword to r->kw, taking a copy of the value. Shared by the two
   sources -- the HCB's own keyword area and the extended header -- so a
   caller cannot tell which block a key arrived from. */
static void
kw_append (dp_wfm_reader_state_t *r, const char *tag, char type, size_t count,
           const uint8_t *value)
{
  size_t esz = dp_wfm_kw_elem_size (type);
  if (esz == 0 || count == 0)
    return;
  dp_wfm_keyword_t *p = dp_reallocn (r->kw, r->nkw + 1u, sizeof *p);
  if (!p)
    return;
  r->kw               = p;
  dp_wfm_keyword_t *k = &r->kw[r->nkw];
  k->value            = (uint8_t *)dp_mallocn (count, esz);
  if (!k->value)
    return;
  snprintf (k->tag, sizeof k->tag, "%s", tag);
  k->type      = type;
  k->elem_size = esz;
  k->count     = count;
  memcpy (k->value, value, count * esz);
  r->nkw++;
}

/* Append one decoded HCB field. `src` is the raw header bytes; numeric types
   are swapped to host order, ASCII is copied verbatim. Best-effort: a failed
   allocation drops that one field rather than the whole header. */
static void
hdr_add (dp_wfm_reader_state_t *r, const char *tag, char type, size_t count,
         const uint8_t *src, int be)
{
  size_t esz = dp_wfm_kw_elem_size (type);
  if (esz == 0 || count == 0)
    return;
  dp_wfm_keyword_t *p = dp_reallocn (r->hdr, r->nhdr + 1u, sizeof *p);
  if (!p)
    return;
  r->hdr              = p;
  dp_wfm_keyword_t *k = &r->hdr[r->nhdr];
  k->value            = (uint8_t *)dp_mallocn (count, esz);
  if (!k->value)
    return;
  snprintf (k->tag, sizeof k->tag, "%s", tag);
  k->type      = type;
  k->elem_size = esz;
  k->count     = count;
  if (type == 'A')
    memcpy (k->value, src, count); /* ASCII: 1-byte elements, no swap */
  else
    for (size_t e = 0; e < count; e++)
      swab_copy (k->value + e * esz, src + e * esz, esz, be);
  r->nhdr++;
}

/* Decode the whole 512-byte HCB into r->hdr under the field names the format
   itself uses (Midas BLUE 1.1 §3.1.1) -- callers asked to see what is in the
   file, not a curated subset, so nothing is dropped or renamed. */
static void
load_header_fields (dp_wfm_reader_state_t *r, const uint8_t h[512], int be)
{
  hdr_add (r, "version", 'A', 4, h + 0, be);
  hdr_add (r, "head_rep", 'A', 4, h + 4, be);
  hdr_add (r, "data_rep", 'A', 4, h + 8, be);
  hdr_add (r, "detached", 'L', 1, h + 12, be);
  hdr_add (r, "protected", 'L', 1, h + 16, be);
  hdr_add (r, "pipe", 'L', 1, h + 20, be);
  hdr_add (r, "ext_start", 'L', 1, h + 24, be);
  hdr_add (r, "ext_size", 'L', 1, h + 28, be);
  hdr_add (r, "data_start", 'D', 1, h + 32, be);
  hdr_add (r, "data_size", 'D', 1, h + 40, be);
  hdr_add (r, "type", 'L', 1, h + 48, be);
  hdr_add (r, "format", 'A', 2, h + 52, be);
  hdr_add (r, "flagmask", 'I', 1, h + 54, be);
  hdr_add (r, "timecode", 'D', 1, h + 56, be);
  hdr_add (r, "inlet", 'I', 1, h + 64, be);
  hdr_add (r, "outlets", 'I', 1, h + 66, be);
  hdr_add (r, "outmask", 'L', 1, h + 68, be);
  hdr_add (r, "pipeloc", 'L', 1, h + 72, be);
  hdr_add (r, "pipesize", 'L', 1, h + 76, be);
  hdr_add (r, "in_byte", 'D', 1, h + 80, be);
  hdr_add (r, "out_byte", 'D', 1, h + 88, be);
  hdr_add (r, "outbytes", 'D', 8, h + 96, be);
  hdr_add (r, "keylength", 'L', 1, h + 160, be);
  /* type-1000 adjunct (bytes 256+). doppler reads and writes type 1000 only
     -- parse_blue_hcb has already rejected anything else -- so the adjunct
     layout is not in question here. */
  hdr_add (r, "xstart", 'D', 1, h + 256, be);
  hdr_add (r, "xdelta", 'D', 1, h + 264, be);
  hdr_add (r, "xunits", 'L', 1, h + 272, be);
}

/* Decode the HCB's own keyword area (`keylength` at 160, `keywords` at 164,
   92 bytes) -- "KEY=VALUE" pairs separated by NUL, all values ASCII. This is
   where X-Midas commonly puts small metadata, and doppler used to ignore it
   entirely: such a file read back with no keywords at all and no indication
   that anything had been skipped. Values land as type 'A', same as an
   extended-header string, so callers cannot tell which block a key came
   from -- which is the point. */
static void
load_hcb_keywords (dp_wfm_reader_state_t *r, const uint8_t h[512], int be)
{
  int32_t klen = 0;
  swab_copy (&klen, h + 160, 4, be);
  if (klen <= 0)
    return;
  size_t n = (size_t)klen;
  if (n > 92u) /* the area is 92 bytes; a larger keylength is malformed */
    n = 92u;
  const char *p   = (const char *)(h + 164);
  size_t      off = 0;
  while (off < n)
    {
      size_t end = off;
      while (end < n && p[end] != '\0')
        end++;
      size_t len = end - off;
      if (len == 0)
        {
          off = end + 1;
          continue;
        }
      const char *eq = (const char *)memchr (p + off, '=', len);
      if (eq)
        {
          size_t klen2 = (size_t)(eq - (p + off));
          size_t vlen  = len - klen2 - 1;
          char   tag[DP_WFM_KW_MAX_TAG + 1];
          if (klen2 > 0 && klen2 <= DP_WFM_KW_MAX_TAG)
            {
              memcpy (tag, p + off, klen2);
              tag[klen2] = '\0';
              kw_append (r, tag, 'A', vlen ? vlen : 1,
                         (const uint8_t *)(eq + 1));
            }
        }
      off = end + 1;
    }
}

/* The keywords of an extended header's @p got octets, into r->kw. */
static void
decode_keywords (dp_wfm_reader_state_t *r, const uint8_t *blob, size_t got)
{
  size_t off = 0;
  while (off + 8 <= got)
    {
      dp_wfm_keyword_t kw;
      size_t           used = 0;
      int rc = dp_wfm_kw_decode (blob + off, got - off, r->endian, &kw, &used);
      if (rc < 0 || used == 0)
        break; /* malformed: keep what we have, stop walking */
      off += used;
      if (rc > 0)
        continue; /* unsupported type: skipped, not fatal */
      /* Goes through the SAME append helper as the HCB keyword area. This
         used to grow r->kw with its own doubling `cap`, which was correct
         only while it was the sole writer: once load_hcb_keywords could
         append first, `cap` started at 0 against a non-empty array and the
         next write ran off the end. One array, one append path. */
      kw_append (r, kw.tag, kw.type, kw.count, kw.value);
      free (kw.value);
    }
}

/* Decode the extended header at [ext_off, ext_off + ext_size) of @p hf into
   r->kw. Best-effort by design: a file whose keyword region is truncated or
   malformed still yields its samples (and any keywords decoded before the bad
   entry), because metadata must never cost you the capture. Unrecognised
   keyword types are stepped over, per §3.3.1. */
static void
load_keywords (dp_wfm_reader_state_t *r, FILE *hf, long ext_off,
               size_t ext_size)
{
  if (ext_off <= 0 || ext_size < 8)
    return;
  long save = ftell (hf);
  if (fseek (hf, ext_off, SEEK_SET) != 0)
    return;
  uint8_t *blob = (uint8_t *)malloc (ext_size);
  if (!blob)
    return;
  size_t got = fread (blob, 1, ext_size, hf);
  if (save >= 0)
    fseek (hf, save, SEEK_SET);
  decode_keywords (r, blob, got);
  free (blob);
}

/* Tags that carry a capture's centre frequency, most-conventional first. The
   array index plus one IS the dp_wfm_fc_source_t value, so the enum and the
   search order cannot drift apart.

   BLUE type-1000 has no HCB field for centre frequency -- the adjunct's
   xstart/xdelta/xunits describe the abscissa, not the RF -- so an RF capture
   has to convey it as a keyword, and no tag for it is standardised: 1.1
   3.1.2.6.4.4 defines FREQ only as a type-6000 COLUMN name, under a heading
   that says those names "are not keyword names". FREQ in the HCB keyword area
   is nonetheless what captures in the wild carry, so it leads. */
static const char *const FC_TAGS[]
    = { "FREQ", "RF_FREQ", "CENTER_FREQ", "F_C" };

/* Read one keyword's value as a double, or -1 if it is not a lone number.

   BLUE has two encodings for the same quantity and a capture may use either.
   The HCB keyword area is ASCII by definition (3.1.1.24.1: "KEY=VALUE" text,
   NUL-terminated, no type field), so a frequency there arrives as characters
   and has to be parsed; an extended-header keyword is typed and binary, and
   has already been swapped to host order by the decoder. Both are accepted
   because both occur. */
static int
kw_as_double (const dp_wfm_keyword_t *k, double *out)
{
  if (!k || !k->value || k->count == 0)
    return -1;
  if (k->type == 'A')
    {
      /* An 'A' value is a character count, not a C string -- copy before
         handing it to strtod. */
      char   buf[64];
      size_t n = (k->count < sizeof buf - 1) ? k->count : sizeof buf - 1;
      memcpy (buf, k->value, n);
      buf[n]     = '\0';
      char  *end = NULL;
      double v   = strtod (buf, &end);
      if (end == buf)
        return -1; /* no number at all */
      while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')
        end++;
      if (*end != '\0')
        return -1; /* "2.4e9 Hz" is not a bare frequency; do not guess */
      *out = v;
      return 0;
    }
  if (k->elem_size != dp_wfm_kw_elem_size (k->type))
    return -1;
  switch (k->type)
    {
    case 'B':
      {
        int8_t v;
        memcpy (&v, k->value, 1);
        *out = v;
        return 0;
      }
    case 'I':
      {
        int16_t v;
        memcpy (&v, k->value, 2);
        *out = v;
        return 0;
      }
    case 'L':
    case 'T': /* deprecated 32-bit integer alias */
      {
        int32_t v;
        memcpy (&v, k->value, 4);
        *out = v;
        return 0;
      }
    case 'X':
      {
        int64_t v;
        memcpy (&v, k->value, 8);
        *out = (double)v;
        return 0;
      }
    case 'F':
      {
        float v;
        memcpy (&v, k->value, 4);
        *out = v;
        return 0;
      }
    case 'D':
      {
        double v;
        memcpy (&v, k->value, 8);
        *out = v;
        return 0;
      }
    default:
      return -1;
    }
}

/* Resolve the centre frequency from the decoded keywords, and record WHICH
   tag it came from. Without the provenance, fc == 0.0 is ambiguous: a genuine
   baseband capture and a capture whose frequency we failed to find report the
   same number, and a caller has no way to ask which happened.

   Precedence is tag order first (every FREQ beats any RF_FREQ), then, within
   one tag, a TYPED value over an ASCII one, then the later occurrence over
   the earlier. The two inner rules agree for a file this library wrote: the
   HCB's ASCII copy is appended first and the extended header's typed copy
   last, and the typed copy is the one that did not round-trip through a
   decimal string.

   Note that a keyword saying zero IS a reading -- FREQ=0 declares baseband,
   and fc_source records that it was declared rather than defaulted. */
static void
load_fc (dp_wfm_reader_state_t *r)
{
  for (size_t t = 0; t < sizeof FC_TAGS / sizeof *FC_TAGS; t++)
    {
      double best = 0.0;
      int    have = 0, have_typed = 0;
      for (size_t i = 0; i < r->nkw; i++)
        {
          double v;
          if (strcmp (r->kw[i].tag, FC_TAGS[t]) != 0)
            continue;
          if (kw_as_double (&r->kw[i], &v) != 0)
            continue;
          int typed = (r->kw[i].type != 'A');
          if (have && have_typed && !typed)
            continue; /* an ASCII copy never displaces a typed one */
          best       = v;
          have       = 1;
          have_typed = have_typed || typed;
        }
      if (have)
        {
          r->fc        = best;
          r->fc_source = (int)t + 1; /* FC_TAGS[0] is DP_WFM_FC_FREQ */
          return;
        }
    }
}

/* Does this head look like the CSV this reader parses -- a first line that
   scans as "<number> , <number>"? Deciding by CONTENT rather than by the
   `.csv` extension is what stops a CSV called `capture.dat` from being read
   as binary IQ, which returns plausible garbage and says nothing.

   A NUL anywhere in the head disqualifies it immediately: no text file holds
   one and binary IQ very often does, which is the cheap half of the test. The
   expensive half is the same scan read_csv itself performs, so detection and
   parsing cannot disagree about what CSV is. */
/* Is @p line exactly @p nc comma-separated numbers -- "<number>,<number>" in
   complex mode, one number in scalar? strtod rather than sscanf both because
   it reports where it stopped -- a trailing extra column means this is
   somebody else's CSV, and guessing at that would be worse than reading the
   file as raw -- and because it cannot silently mis-convert. */
static int
is_iq_line (const char *line, unsigned nc)
{
  const char *p = line;
  for (unsigned c = 0; c < nc; c++)
    {
      char *end = NULL;
      if (c > 0)
        {
          while (*p == ' ' || *p == '\t')
            p++;
          if (*p != ',')
            return 0;
          p++;
        }
      (void)strtod (p, &end);
      if (end == p)
        return 0;
      p = end;
    }
  while (*p == ' ' || *p == '\t')
    p++;
  return *p == '\0';
}

static int
looks_like_csv (const uint8_t *h, size_t n, unsigned nc)
{
  if (n == 0)
    return 0;
  for (size_t i = 0; i < n; i++)
    if (h[i] == '\0')
      return 0;

  char   line[256];
  size_t i = 0, k = 0;
  while (i < n && (h[i] == '\n' || h[i] == '\r'))
    i++; /* leading blank lines are not evidence either way */
  while (i < n && h[i] != '\n' && h[i] != '\r' && k + 1 < sizeof line)
    line[k++] = (char)h[i++];
  if (k + 1 >= sizeof line)
    return 0; /* a first "line" this long is not one of ours */
  line[k] = '\0';
  return is_iq_line (line, nc);
}

/* Map a SigMF datatype string ("cf32_le", "ci16_be", "ci8", "rf32_le", …) to
   element type, mode and endianness.

   The leading character is SigMF's own complex/real marker and is the mode:
   `c` is two components per sample, `r` is one. Reading an `rf32_le` sidecar
   as complex would return half as many samples with every other one landing
   in Q -- plausible-looking output from a file that said otherwise. */
static int
sigmf_datatype (const char *dt, int *stype, int *mode, int *endian)
{
  static const char *const ELEMNAME[5] = { "f32", "f64", "i32", "i16", "i8" };
  int                      md;
  if (dt == NULL)
    return -1;
  if (dt[0] == 'c')
    md = DP_WFM_MODE_COMPLEX;
  else if (dt[0] == 'r')
    md = DP_WFM_MODE_SCALAR;
  else
    return -1;
  for (int i = 0; i < 5; i++)
    {
      size_t L = strlen (ELEMNAME[i]);
      if (strncmp (dt + 1, ELEMNAME[i], L) == 0)
        {
          *stype  = i;
          *mode   = md;
          *endian = (strstr (dt + 1 + L, "be") != NULL);
          return 0;
        }
    }
  return -1;
}

/* Parse a SigMF .sigmf-meta sidecar for type/endian/fs/fc/t0, and, when
   @p ann is not NULL, its `annotations` array as JSON text (cJSON-allocated;
   NULL when the key is absent). Returns 0 on ok.  @p has_fc distinguishes a
   sidecar that declares `core:frequency` from one that omits it -- both leave
   *fc at 0.0, and only the first of those is a reading.  @p has_t0 does the
   same for `core:datetime`, where the stakes are higher: 0.0 there is 1970,
   and a capture dated 1970 by default is a confident wrong answer. */
static int
parse_sigmf_meta (const char *meta_path, int *stype, int *mode, int *endian,
                  double *fs, double *fc, int *has_fc, double *t0, int *has_t0,
                  char **ann)
{
  if (ann)
    *ann = NULL;
  FILE *mf = fopen (meta_path, "rb");
  if (!mf)
    return -1;
  fseek (mf, 0, SEEK_END);
  long sz = ftell (mf);
  fseek (mf, 0, SEEK_SET);
  if (sz <= 0)
    {
      fclose (mf);
      return -1;
    }
  char *buf = (char *)malloc ((size_t)sz + 1);
  if (!buf)
    {
      fclose (mf);
      return -1;
    }
  size_t got = fread (buf, 1, (size_t)sz, mf);
  buf[got]   = '\0';
  fclose (mf);
  cJSON *root = cJSON_Parse (buf);
  free (buf);
  if (!root)
    return -1;

  int    rc     = -1;
  cJSON *global = cJSON_GetObjectItem (root, "global");
  cJSON *dt = global ? cJSON_GetObjectItem (global, "core:datatype") : NULL;
  if (dt && cJSON_IsString (dt)
      && sigmf_datatype (dt->valuestring, stype, mode, endian) == 0)
    {
      cJSON *sr   = cJSON_GetObjectItem (global, "core:sample_rate");
      *fs         = (sr && cJSON_IsNumber (sr)) ? sr->valuedouble : 0.0;
      *fc         = 0.0;
      *has_fc     = 0;
      *t0         = 0.0;
      *has_t0     = 0;
      cJSON *caps = cJSON_GetObjectItem (root, "captures");
      if (caps && cJSON_GetArraySize (caps) > 0)
        {
          cJSON *c0 = cJSON_GetArrayItem (caps, 0);
          cJSON *fr = cJSON_GetObjectItem (c0, "core:frequency");
          if (fr && cJSON_IsNumber (fr))
            {
              *fc     = fr->valuedouble;
              *has_fc = 1;
            }
          /* `core:datetime` is the capture's start instant, as extended ISO
             8601. dp_isotime_parse() is the inverse of the formatter the
             writer renders it with, so the two faces of this library agree
             by construction rather than by two conventions. A stamp it
             refuses -- malformed, or carrying no zone -- leaves *has_t0 at
             0, which reads as "not found" rather than as 1970. */
          cJSON *dtm = cJSON_GetObjectItem (c0, "core:datetime");
          if (dtm && cJSON_IsString (dtm))
            {
              int64_t  isec;
              uint32_t insec;
              if (dp_isotime_parse (dtm->valuestring, &isec, &insec) == 0)
                {
                  *t0     = (double)isec + (double)insec * 1e-9;
                  *has_t0 = 1;
                }
            }
        }
      cJSON *anns = cJSON_GetObjectItem (root, "annotations");
      if (ann && anns && cJSON_IsArray (anns))
        *ann = cJSON_PrintUnformatted (anns);
      rc = 0;
    }
  cJSON_Delete (root);
  return rc;
}

/* Byte offset of the end of the file, leaving the read position where it was
   found; -1 if the stream cannot be positioned.

   The one implementation of "how much is on disk right now". fill_nsamples,
   follow_available and reader_length all need it, and three private copies of
   a seek-to-END-and-come-back is exactly how they would come to disagree
   about where a growing capture ends. Asking also clears stdio's latched
   end-of-file indicator, which follow_available relies on. */
static long
payload_end (dp_wfm_reader_state_t *r)
{
  long cur = ftell (r->fp);
  if (cur < 0 || fseek (r->fp, 0, SEEK_END) != 0)
    return -1;
  long end = ftell (r->fp);
  if (fseek (r->fp, cur, SEEK_SET) != 0)
    return -1;
  return end;
}

/* Fill nsamples from the bytes remaining between the current offset and EOF.
 */
static void
fill_nsamples (dp_wfm_reader_state_t *r)
{
  long cur = ftell (r->fp);
  long end = payload_end (r);
  if (cur >= 0 && end >= cur)
    r->num_samples
        = (size_t)(end - cur) / (comps (r->mode) * ELEM[r->sample_type]);
}

/* Copy the parsed HCB fields the reader keeps. Split out so both BLUE entry
   points (header-first and .det-first) agree on what the header decides. */
static void
apply_hcb (dp_wfm_reader_state_t *r, const blue_hcb_t *h)
{
  r->sample_type = h->stype;
  r->mode        = h->mode;
  r->endian      = h->endian;
  r->fs          = h->fs;
  r->num_samples = h->nsamples;
  r->data_bytes  = h->data_bytes;
  r->bounded     = 1;
  r->remaining   = h->nsamples;
  /* parse_blue_hcb derives fs as 1/xdelta and leaves it 0 when xdelta is 0,
     so a rate is declared exactly when it is non-zero. */
  r->fs_source = (h->fs != 0.0) ? DP_WFM_FS_BLUE_XDELTA : DP_WFM_FS_NONE;
  /* A zero timecode is UNSET, not 1950-01-01 -- doppler's own writer leaves
     the field zero, so converting it through would date every capture this
     library produces to 1950. dp_wfm_timecode_is_set is the gate. */
  if (dp_wfm_timecode_is_set (h->timecode))
    {
      r->t0_unix_sec = dp_wfm_j1950_to_unix_sec (h->timecode);
      r->t0_source   = DP_WFM_T0_BLUE_TIMECODE;
    }
  else
    {
      r->t0_unix_sec = 0.0;
      r->t0_source   = DP_WFM_T0_NONE;
    }
}

/* Measure the payload bytes that do not complete a sample.

   Taken from what is actually on disk and then clamped to the declared
   payload, so one measurement catches both failure modes: a stride that does
   not divide the file (the sample_type hint is wrong for a headerless
   file type, or a BLUE data_size was written mid-sample) and a capture that
   was cut short of what its header promises. Called once the file is
   positioned at the first sample, and it leaves the position where it found
   it. */
static void
compute_trailing (dp_wfm_reader_state_t *r)
{
  if (!r->fp || r->file_type == DP_WFM_FT_CSV)
    return; /* CSV is delimited, not strided: there is no partial sample */
  long cur = ftell (r->fp);
  if (cur < 0 || fseek (r->fp, 0, SEEK_END) != 0)
    return;
  long end = ftell (r->fp);
  if (fseek (r->fp, cur, SEEK_SET) != 0 || end < cur)
    return;
  size_t avail  = (size_t)(end - cur);
  size_t stride = comps (r->mode) * ELEM[r->sample_type];
  if (r->data_bytes && r->data_bytes < avail)
    avail = r->data_bytes;
  r->trailing = avail % stride;
}

/* The CSV sample formats, ONE home: csv_skip counts with them, read_csv
   converts with them, and the follow path parses each complete line with
   them, so the three can never disagree about what a CSV sample is. */
#define CSV_FMT_IQ " %lf , %lf"
#define CSV_FMT_I " %lf"

/* Consume up to @p n whole samples from the current CSV position, discarding
   them, and return how many it managed.

   Parses with exactly the format read_csv() converts with, which is what
   keeps counting, reading and seeking from ever disagreeing about what a CSV
   sample is: there is one scanf format for the container, not three. */
static size_t
csv_skip (dp_wfm_reader_state_t *r, size_t n)
{
  const unsigned nc = comps (r->mode);
  size_t         i  = 0;
  double         a, b;
  if (nc == 2u)
    for (; i < n && fscanf (r->fp, CSV_FMT_IQ, &a, &b) == 2; i++)
      ;
  else
    for (; i < n && fscanf (r->fp, CSV_FMT_I, &a) == 1; i++)
      ;
  clearerr (r->fp); /* the scan ends at EOF by design; that is not an error */
  return i;
}

/* Count the samples a CSV holds, then put the file position back.

   Called lazily from the num_samples getter rather than at open: a CSV has no
   header to declare its length, the only way to know is to walk the whole
   file, and a caller streaming a large capture should not pay for a scan it
   never asked for. Opening stays O(1). */
static void
count_csv (dp_wfm_reader_state_t *r)
{
  long cur = ftell (r->fp);
  if (cur < 0 || fseek (r->fp, r->data_off, SEEK_SET) != 0)
    return;
  size_t n = csv_skip (r, (size_t)-1);
  if (fseek (r->fp, cur, SEEK_SET) != 0)
    return;
  r->num_samples = n;
  r->csv_counted = 1;
}

/* Open @p path as SigMF, taking its metadata from @p meta. Shared by the two
   ways a SigMF capture is reached: the `.sigmf-data` name, and any other name
   that turns out to have a `<base>.sigmf-meta` sidecar beside it. Returns 0
   on success. */
static int
open_sigmf (dp_wfm_reader_state_t *r, const char *path, const char *meta)
{
  int    has_fc = 0, has_t0 = 0;
  double t0  = 0.0;
  char  *ann = NULL;
  if (parse_sigmf_meta (meta, &r->sample_type, &r->mode, &r->endian, &r->fs,
                        &r->fc, &has_fc, &t0, &has_t0, &ann)
      != 0)
    return -1;
  cJSON_free (r->ann);
  r->ann = ann;
  if (has_fc)
    r->fc_source = DP_WFM_FC_SIGMF;
  /* `core:sample_rate` is optional, so parse_sigmf_meta leaves fs at 0.0 when
     it is absent -- non-zero is exactly "the metadata declared one". */
  r->fs_source = (r->fs != 0.0) ? DP_WFM_FS_SIGMF : DP_WFM_FS_NONE;
  /* `core:datetime`, through dp_isotime_parse() -- the inverse of the
     formatter the writer's sidecar is rendered with. Absent, malformed, or
     carrying no zone leaves this DP_WFM_T0_NONE, which is the honest answer:
     0.0 here would be 1970 and would look like a reading. */
  r->t0_unix_sec = has_t0 ? t0 : 0.0;
  r->t0_source   = has_t0 ? DP_WFM_T0_SIGMF : DP_WFM_T0_NONE;
  r->file_type   = DP_WFM_FT_SIGMF;
  if (r->fp)
    fclose (r->fp);
  r->fp = fopen (path, "rb");
  if (!r->fp)
    return -1;
  fill_nsamples (r);
  return 0;
}

/* Adopt the `<path>.sigmf-meta` sidecar this library's own writer leaves
   beside a headerless capture. Raw and CSV carry no datatype and no rate, so
   without this a doppler round trip through Writer and Reader returned garbage
   at the wrong stride, silently: the writer wrote the answer down and the
   reader declined to read it (doppler#1120).

   Only for the headerless two. BLUE and SigMF carry their own metadata in the
   artifact being read, and a sidecar must never get a vote against it.

   The NAME is the whole reason this is safe, and it is why dp_wfm_meta_path()
   is called rather than the derivation being repeated here. A raw capture's
   sidecar is `<path>.sigmf-meta` -- APPENDED, so it is 1:1 with the file it
   describes. The comment further down in this function refuses to SNIFF for
   `<base>.sigmf-meta` (the SWAPPED form) beside an arbitrary file, because a
   shared base name hijacked two unrelated files the first time that was
   tried. That refusal stands and this does not weaken it: `cap.csv` and a
   genuine `cap.sigmf-data` still resolve to different sidecars.

   PRECEDENCE. An explicit hint wins over the sidecar for the type it names,
   so a caller can override a stale one -- that is what AUTO is for, and why
   it is a distinct value rather than a re-reading of the cf32 default. fs,
   fc and t0 are adopted regardless, because the hint cannot carry them and
   the alternative is the 0.0 this function exists to stop reporting. */
static void
adopt_sidecar (dp_wfm_reader_state_t *r, const char *path, int hint_is_auto)
{
  char meta[1024];
  dp_wfm_meta_path (path, meta, sizeof meta);

  int    stype = 0, mode = 0, endian = 0, has_fc = 0, has_t0 = 0;
  double fs = 0.0, fc = 0.0, t0 = 0.0;
  char  *ann = NULL;
  if (parse_sigmf_meta (meta, &stype, &mode, &endian, &fs, &fc, &has_fc, &t0,
                        &has_t0, &ann)
      != 0)
    return;
  /* The annotations are adopted like fs/fc/t0: the hint cannot carry them,
     and this library's writer puts them in a raw or CSV sidecar too. */
  cJSON_free (r->ann);
  r->ann = ann;

  if (hint_is_auto)
    {
      r->sample_type = stype;
      r->mode        = mode;
      r->endian      = endian;
    }
  if (fs > 0.0)
    {
      r->fs        = fs;
      r->fs_source = DP_WFM_FS_SIGMF;
    }
  if (has_fc)
    {
      r->fc        = fc;
      r->fc_source = DP_WFM_FC_SIGMF;
    }
  if (has_t0)
    {
      r->t0_unix_sec = t0;
      r->t0_source   = DP_WFM_T0_SIGMF;
    }
}

/* Record where the samples begin, so reset() can rewind to exactly here. The
   offset differs per file type (512 into an attached BLUE, 0 for a .det, raw
   or SigMF payload), so it is captured once each path is positioned -- which
   is also the moment the payload can be measured. */
static dp_wfm_reader_state_t *
ready (dp_wfm_reader_state_t *r)
{
  long p      = ftell (r->fp);
  r->data_off = (p > 0) ? p : 0;
  compute_trailing (r);
  return r;
}

/* -- Reading a pipe ------------------------------------------------------
 * No seek and no length: the octets come once, and the end is the sender
 * closing. Everything taken from the pipe goes through `q`, so a read that is
 * stopped leaves in it what has come, and the next one begins there. */

/* Read until `q` holds @p need octets or the pipe has ended. 1 then; 0 when
   @p timeout_ms ran out or a stop came first (in.stopped says which). A pipe
   that can't be read brings no more either: `failed` says so. */
static int
pipe_fill (dp_wfm_reader_state_t *r, size_t need, int timeout_ms)
{
  while (r->q_len - r->q_at < need && !r->in.eof)
    {
      if (r->q_at)
        {
          memmove (r->q, r->q + r->q_at, r->q_len - r->q_at);
          r->q_len -= r->q_at;
          r->q_at = 0;
        }
      if (r->q_len == r->q_cap) /* grows with what comes, not with what was
                                   asked for */
        {
          r->q_cap = r->q_cap ? 2u * r->q_cap : PIPE_CHUNK;
          r->q     = (uint8_t *)dp_xrealloc (r->q, r->q_cap);
        }
      size_t    got;
      const int rc = dp__fd_in_read (&r->in, r->q + r->q_len,
                                     r->q_cap - r->q_len, timeout_ms, &got);
      if (rc == 0)
        return 0;
      if (rc < 0)
        {
          r->failed = errno ? errno : EIO;
          r->in.eof = 1;
        }
      r->q_len += got;
    }
  return 1;
}

/* Let @p n octets of the pipe go by, a piece at a time: a header may name any
   number. 1, also when the pipe ends first; 0 on a stop. */
static int
pipe_skip (dp_wfm_reader_state_t *r, size_t n)
{
  while (n)
    {
      if (!pipe_fill (r, n < PIPE_CHUNK ? n : PIPE_CHUNK, -1))
        return 0;
      const size_t have = r->q_len - r->q_at, k = n < have ? n : have;
      if (k == 0)
        return 1;
      r->q_at += k;
      n -= k;
    }
  return 1;
}

/* A pipe's first octets, read to learn what it carries. */
#define SNIFF 512u

/* Learn what the pipe @p r is reading carries, and stand at its first sample.
   The rules are the file's, the name's vote for CSV included, less what needs
   a second file: a sidecar, a detached payload. 0, or -1 with the reason at
   @p why. */
static int
open_pipe (dp_wfm_reader_state_t *r, const char *path, const char **why)
{
  r->piped = 1;
  if (!pipe_fill (r, SNIFF, -1))
    {
      *why = "the open was stopped before the pipe had brought 512 bytes";
      return -1;
    }
  if (r->failed)
    {
      *why = "the pipe can't be read";
      return -1;
    }
  const uint8_t *h   = r->q + r->q_at;
  const size_t   got = r->q_len - r->q_at;
  if (got >= 4 && memcmp (h, "BLUE", 4) == 0)
    {
      blue_hcb_t hcb;
      if (got < SNIFF || parse_blue_hcb (h, &hcb) != 0)
        return -1;
      if (hcb.detached != 0)
        {
          *why = "a detached BLUE capture is two files and can't come from a "
                 "pipe: open its header file by name";
          return -1;
        }
      size_t start = 0;
      if (!dp_size_from_double (hcb.data_start, &start))
        {
          *why = "the BLUE header's data_start is no place in a stream";
          return -1;
        }
      apply_hcb (r, &hcb);
      r->file_type = DP_WFM_FT_BLUE;
      /* A sender can't go back to fill in a size, so 0 is "unknown" here, and
         the samples end where the pipe does. */
      r->bounded = r->data_bytes != 0;
      if (r->bounded)
        r->trailing = r->data_bytes % (comps (r->mode) * ELEM[r->sample_type]);
      load_header_fields (r, h, hcb.endian);
      load_hcb_keywords (r, h, hcb.endian);
      /* An extended header ahead of the samples is read on the way to them.
         One behind them has not come yet. */
      const size_t ext = hcb.ext_off > 0 ? (size_t)hcb.ext_off : 0u;
      const size_t kws = ext && ext <= start && hcb.ext_size <= start - ext
                             ? hcb.ext_size
                             : 0u;
      int          ok  = pipe_skip (r, kws ? ext : start);
      if (ok && kws)
        {
          ok = pipe_fill (r, kws, -1);
          if (ok && r->q_len - r->q_at >= kws)
            decode_keywords (r, r->q + r->q_at, kws);
          ok = ok && pipe_skip (r, start - ext);
        }
      if (!ok)
        {
          *why = "the open was stopped before the pipe had brought the header";
          return -1;
        }
      load_fc (r);
      return 0;
    }
  r->file_type = looks_like_csv (h, got < SNIFF ? got : SNIFF, comps (r->mode))
                         || ends_with (path, ".csv")
                     ? DP_WFM_FT_CSV
                     : DP_WFM_FT_RAW;
  return 0;
}

/* Is @p path a pipe, or `-`? 1 with it open in r->in, 0 for a file, -1 when
   there is nothing to open. Standard input is read as a pipe also when it is
   a file, so that one rule holds for it. */
static int
find_pipe (dp_wfm_reader_state_t *r, const char *path, const char **why)
{
  int                regular = 0;
  unsigned long long bytes;
  const int          std = strcmp (path, "-") == 0;
  const int          fd  = std ? DP__STDIN_FD : dp__fd_open (path);
  if (fd < 0)
    return -1;
  r->in.fd     = fd;
  r->own_fd    = !std;
  const int ok = dp__fd_stat (fd, &regular, &bytes) == 0;
  if (!ok && errno == EISDIR)
    *why = "cannot open capture: the path is a directory";
  r->in.stream = !regular;
  if (ok && (std || !regular))
    return 1;
  if (!std)
    dp__fd_close (fd);
  r->own_fd = 0;
  return ok ? 0 : -1;
}

/* Every create. @p stop is asked while a pipe has nothing yet. */
static dp_wfm_reader_state_t *
reader_open (const char *path, int hint_stype, int hint_endian,
             int (*stop) (void), const char **why)
{
  const char *unused;
  if (!why)
    why = &unused;
  *why = "cannot open capture: no such file, unrecognised file type, or an "
         "unsupported BLUE format mode (only S and C are supported)";
  /* The hint names one of the ten wavegen-order sample types. Indices 5..9
     are the SCALAR five, and they are the only way to say "this headerless
     file is real": raw and CSV carry no metadata, so without them a real
     capture could only be read as interleaved I/Q at half the sample count
     and with every other sample landing in Q.

     Split rather than widened. `sample_type` stays the 0..4 ELEMENT index
     that ELEM[], STYPE_FMT[] and convert_elem() are all indexed by, and the
     mode goes where the mode goes -- a header-bearing file sets both from its
     own bytes further down, and this is the same two fields set from a hint.

     DP_WFM_READER_STYPE_AUTO is the ELEVENTH value and means the caller said
     nothing: a headerless file then takes its type from the sidecar beside
     it, and falls back to cf32/le when there is none. It has to be its own
     value rather than a re-reading of the cf32 default, because
     `Reader(p, sample_type="cf32")` is a caller who HAS said something and
     must still win over a stale sidecar. -1 was free -- it returned NULL
     here until now -- so no C caller can be relying on the old meaning. */
  if (!path || hint_stype < DP_WFM_READER_STYPE_AUTO || hint_stype > 9)
    return NULL;
  dp_wfm_reader_state_t *r = (dp_wfm_reader_state_t *)calloc (1, sizeof *r);
  if (!r)
    return NULL;
  const int hint_is_auto = (hint_stype == DP_WFM_READER_STYPE_AUTO);
  r->sample_type         = hint_is_auto ? 0 : hint_stype % 5;
  r->mode    = (!hint_is_auto && hint_stype >= 5) ? DP_WFM_MODE_SCALAR
                                                  : DP_WFM_MODE_COMPLEX;
  r->endian  = hint_endian ? 1 : 0;
  r->stop_fn = r->in.stop = stop;
  char side[1024];

  /* SigMF named as such: <base>.sigmf-data REQUIRES its <base>.sigmf-meta
     sidecar. A .sigmf-data with no sidecar is not a capture with missing
     metadata, it is half a capture -- the datatype lives only in the sidecar,
     so there is nothing to fall back to. (A file reached under any other name
     that happens to have a sidecar is picked up further down; there, falling
     back to raw is reasonable.) */
  if (ends_with (path, ".sigmf-data"))
    {
      dp_wfm_swap_ext (path, ".sigmf-meta", side, sizeof side);
      if (open_sigmf (r, path, side) != 0)
        goto fail;
      return ready (r);
    }

  /* BLUE detached, entered from the DATA side: <base>.det + its header
     sibling. The header is conventionally <base>.tmp or <base>.prm (spec
     3.1.1.4); doppler's own writer emits <base>.hdr. Try each — the usual
     entry point is the header itself, handled by the magic-peek path below. */
  if (ends_with (path, ".det"))
    {
      static const char *const HDR_EXT[] = { ".hdr", ".prm", ".tmp" };
      FILE                    *hf        = NULL;
      for (size_t i = 0; i < sizeof HDR_EXT / sizeof *HDR_EXT && !hf; i++)
        {
          dp_wfm_swap_ext (path, HDR_EXT[i], side, sizeof side);
          hf = fopen (side, "rb");
        }
      if (!hf)
        goto fail;
      uint8_t    h[512];
      int        ok = (fread (h, 1, 512, hf) == 512);
      blue_hcb_t hcb;
      if (!ok || parse_blue_hcb (h, &hcb) != 0)
        {
          fclose (hf);
          goto fail;
        }
      apply_hcb (r, &hcb);
      /* the extended header lives in the HEADER file, which is not the file
         the samples come from — decode it before letting go of hf. */
      load_header_fields (r, h, hcb.endian);
      load_hcb_keywords (r, h, hcb.endian);
      load_keywords (r, hf, hcb.ext_off, hcb.ext_size);
      load_fc (r); /* after BOTH keyword blocks: either may carry it */
      fclose (hf);
      r->file_type = DP_WFM_FT_BLUE;
      r->fp        = fopen (path, "rb"); /* .det is raw from byte 0 */
      if (!r->fp)
        goto fail;
      return ready (r);
    }

  /* Everything else is decided by looking INSIDE the file. The name is only
     consulted where the content cannot settle it (below), because a capture
     that got renamed, or saved with whatever extension a tool felt like, is
     still the capture -- and the failure mode of guessing wrong here is not
     an error, it is plausible garbage at the wrong stride. */
  const int pipe = find_pipe (r, path, why);
  if (pipe < 0 || (pipe > 0 && open_pipe (r, path, why) != 0))
    goto fail;
  if (pipe)
    return r;
  r->fp = fopen (path, "rb");
  if (!r->fp)
    goto fail;
  uint8_t h[512];
  size_t  got = fread (h, 1, 512, r->fp);
  if (got >= 4 && memcmp (h, "BLUE", 4) == 0)
    {
      blue_hcb_t hcb;
      if (got != 512 || parse_blue_hcb (h, &hcb) != 0)
        goto fail;
      apply_hcb (r, &hcb);
      r->file_type = DP_WFM_FT_BLUE;
      /* this file IS the header (attached or detached), so its extended
         header is here regardless of where the samples end up. */
      load_header_fields (r, h, hcb.endian);
      load_hcb_keywords (r, h, hcb.endian);
      load_keywords (r, r->fp, hcb.ext_off, hcb.ext_size);
      load_fc (r); /* after BOTH keyword blocks: either may carry it */
      if (hcb.detached != 0)
        {
          /* Detached (spec 3.1.1.4): this file holds ONLY the header +
             extended keywords; the payload is a separate <base>.det. The
             header file is conventionally <base>.tmp or <base>.prm (doppler's
             own writer uses <base>.hdr) — the extension is irrelevant, the
             `detached` field is what decides. det == 1 means the collocated
             .det; 2..127 name an X-Midas auxiliary path (3.1.1.4.1) that
             cannot be resolved without an X-Midas environment, so we try the
             collocated file and fail loudly rather than misread. WITHOUT this
             branch data_start (0 for a detached capture) seeks back to byte 0
             of the HEADER file and the 512-byte HCB is returned as IQ. */
          dp_wfm_swap_ext (path, ".det", side, sizeof side);
          fclose (r->fp);
          r->fp = fopen (side, "rb");
          if (!r->fp)
            goto fail;
          return ready (r); /* .det carries raw payload from byte 0 */
        }
      fseek (r->fp, (long)hcb.data_start, SEEK_SET);
      return ready (r);
    }

  /* No sidecar probe here, deliberately. Sniffing for `<base>.sigmf-meta`
     beside any file would make a SigMF pair readable whatever the data half
     is called -- but the base name is shared, so `cap.csv` sitting next to an
     unrelated `cap.sigmf-meta` would be read with that capture's datatype.
     Verified: it hijacked two files in the very first round of testing. The
     `.sigmf-data` name is part of the format, so it is required on both
     sides; dp_wfm_writer_create rejects a SigMF path that does not use it. */

  /* Text that parses as `I,Q` is CSV, whatever the file is called -- checked
     after BLUE, so a BLUE capture misnamed `.csv` still reads as BLUE.

     The extension stays as a fallback rather than being dropped: a CSV whose
     first line is a column header ("I,Q") fails the content test, and reading
     such a file as binary IQ would be a regression on the old behaviour.
     Content decides; the name still gets a vote. */
  if (looks_like_csv (h, got, comps (r->mode)) || ends_with (path, ".csv"))
    {
      fclose (r->fp);
      r->file_type = DP_WFM_FT_CSV;
      /* "rb", like every other path here, though CSV is text. seek_csv saves
         and restores its place with ftell/fseek, and on Windows a TEXT-mode
         stream's ftell is not a byte offset: over a file with LF line
         endings -- which is what wfm_writer produces, opened "wb" -- the CRT
         reports positions that do not round-trip, and a seek back read the
         wrong samples. Binary mode makes positions plain byte offsets on
         every platform. The parser already treats '\r' as a line end and as
         whitespace, so a CRLF file from another tool still reads. */
      r->fp = fopen (path, "rb");
      if (!r->fp)
        goto fail;
      adopt_sidecar (r, path, hint_is_auto);
      return ready (r);
    }

  rewind (r->fp);
  r->file_type = DP_WFM_FT_RAW;
  /* Before fill_nsamples() and ready(): both measure the payload in units of
     the sample type, so adopting after them would count the file at the
     wrong stride and leave trailing bytes that are an artifact of the order.
   */
  adopt_sidecar (r, path, hint_is_auto);
  fill_nsamples (r);
  return ready (r);

fail:
  dp_wfm_reader_destroy (r);
  return NULL;
}

dp_wfm_reader_state_t *
dp_wfm_reader_create (const char *path, int hint_stype, int hint_endian)
{
  return reader_open (path, hint_stype, hint_endian, NULL, NULL);
}

void
dp_wfm_reader_info (const dp_wfm_reader_state_t *r, dp_wfm_reader_info_t *info)
{
  info->file_type   = r->file_type;
  info->sample_type = reported_stype (r);
  info->mode        = r->mode;
  info->endian      = r->endian;
  info->fs          = r->fs;
  info->fc          = r->fc;
  /* through the getter, so a CSV reports its length here too rather than the
     0 that means "not counted yet"; a pipe's unknown length is 0 */
  (void)dp_wfm_reader_get_num_samples (r, &info->num_samples);
  info->fc_source      = r->fc_source;
  info->fs_source      = r->fs_source;
  info->t0_unix_sec    = r->t0_unix_sec;
  info->t0_source      = r->t0_source;
  info->trailing_bytes = r->trailing;
}

/* One parsed CSV value pair as a sample: integer wire types are divided
   back by full-scale. Shared by read_csv and the follow path. */
static float _Complex csv_sample (const dp_wfm_reader_state_t *r, double a,
                                  double b)
{
  double scale = dp_format_full_scale (STYPE_FMT[r->sample_type]);
  return (float)(a / scale) + (float)(b / scale) * (float _Complex)I;
}

/* The CSV half of pipe_read(): samples from whole lines, and from the last
   one without its newline once the pipe has ended. */
static size_t
pipe_csv (dp_wfm_reader_state_t *r, size_t max, float _Complex *out,
          int follow, int timeout_ms)
{
  const unsigned nc = comps (r->mode);
  size_t         i = 0, at = 0;
  while (i < max)
    {
      const size_t   have = r->q_len - r->q_at - at;
      const uint8_t *p    = have ? r->q + r->q_at + at : NULL;
      const uint8_t *nl   = have ? memchr (p, '\n', have) : NULL;
      if (!nl && !r->in.eof && have < CSV_LINE_MAX)
        {
          if (pipe_fill (r, at + have + 1u, follow && i ? 0 : timeout_ms))
            continue;
          if (!follow)
            return 0; /* stopped: every sample waits for the next call */
          break;
        }
      const size_t len = nl ? (size_t)(nl - p) + 1u : have;
      char         line[CSV_LINE_MAX];
      double       a, b = 0.0;
      int          used = 0;
      if (len == 0)
        break; /* the end */
      if (len >= sizeof line)
        {
          r->csv_stuck = 1;
          break;
        }
      memcpy (line, p, len);
      line[len]    = '\0';
      const int ok = nc == 2u
                         ? sscanf (line, CSV_FMT_IQ "%n", &a, &b, &used) == 2
                         : sscanf (line, CSV_FMT_I "%n", &a, &used) == 1;
      if (ok)
        {
          out[i++] = csv_sample (r, a, b);
          at += (size_t)used; /* a line may hold more than one sample */
        }
      else if (strspn (line, " \t\r\n") == len)
        at += len;
      else if (!nl)
        {
          r->trailing = len; /* cut off by the end, as inside a raw sample */
          break;
        }
      else
        {
          r->csv_stuck = 1; /* not a sample */
          break;
        }
    }
  r->q_at += at;
  return i;
}

/* read() and, with @p follow, read_follow() from a pipe. The first waits for
   @p max samples or the end, the second for one and takes what has come with
   it. A stop or a timeout gives 0 and loses nothing. */
static size_t
pipe_read (dp_wfm_reader_state_t *r, size_t max, float _Complex *out,
           int follow)
{
  const size_t stride = comps (r->mode) * ELEM[r->sample_type];
  const int    wait   = follow && r->follow_timeout_ms
                            ? (r->follow_timeout_ms < (uint32_t)INT_MAX
                                   ? (int)r->follow_timeout_ms
                                   : INT_MAX)
                            : -1;
  size_t       n      = 0;
  r->in.stopped       = 0;
  r->ending           = DP_WFM_FOLLOW_NONE;
  if (r->file_type == DP_WFM_FT_CSV)
    n = r->csv_stuck ? 0 : pipe_csv (r, max, out, follow, wait);
  else
    {
      if (r->bounded && max > r->remaining)
        max = r->remaining;
      int full
          = pipe_fill (r, dp_size_mul_sat (max, stride), follow ? 0 : wait);
      if (follow && max && r->q_len - r->q_at < stride && !full)
        full = pipe_fill (r, stride, wait);
      if (full || follow)
        n = (r->q_len - r->q_at) / stride;
      if (n > max)
        n = max;
      if (n)
        convert_block (r, r->q + r->q_at, n, out);
      r->q_at += n * stride;
      if (r->bounded)
        r->remaining -= n;
    }
  r->pos += n;
  if (n)
    return n;
  if (r->in.stopped)
    r->ending = DP_WFM_FOLLOW_INTERRUPTED;
  else if (r->csv_stuck)
    r->ending = DP_WFM_FOLLOW_MALFORMED;
  else if (r->failed && !(r->bounded && !r->remaining))
    r->ending = DP_WFM_FOLLOW_ERROR;
  else if (!r->in.eof && !(r->bounded && !r->remaining))
    r->ending = DP_WFM_FOLLOW_TIMEOUT;
  else
    {
      r->ending = DP_WFM_FOLLOW_EOF;
      if (!r->bounded)
        r->num_samples = r->pos;
      if (r->file_type != DP_WFM_FT_CSV && !(r->bounded && !r->remaining))
        r->trailing = r->q_len - r->q_at; /* it ended inside a sample */
    }
  return 0;
}

/* CSV: one "I,Q" per line. */
static size_t
read_csv (dp_wfm_reader_state_t *r, float _Complex *out, size_t max)
{
  const unsigned nc = comps (r->mode);
  size_t         i;
  for (i = 0; i < max; i++)
    {
      double a, b = 0.0;
      if (nc == 2u)
        {
          if (fscanf (r->fp, CSV_FMT_IQ, &a, &b) != 2)
            break;
        }
      else if (fscanf (r->fp, CSV_FMT_I, &a) != 1)
        break;
      out[i] = csv_sample (r, a, b);
    }
  return i;
}

/* Convert up to `max` whole samples from the current position. The one place
   bytes become samples -- dp_wfm_reader_read applies the declared-payload
   bound around it, dp_wfm_reader_read_follow applies its own.

   A PARTIAL sample at the end is un-consumed rather than dropped. fread has
   already taken those bytes from the stream, so dropping them leaves the next
   read one element out of phase and every sample after it wrong -- silently,
   and forever. Only reachable on a file being appended to (a finished capture
   has no partial tail to meet), but the fix belongs here, where the bytes
   are. docs/design/end-of-capture.md section 2b. */
static size_t
read_block (dp_wfm_reader_state_t *r, size_t max, float _Complex *out)
{
  size_t elem = ELEM[r->sample_type], nc = comps (r->mode);
  size_t need = max * nc * elem;
  if (r->scratch_cap < need)
    {
      uint8_t *q = (uint8_t *)realloc (r->scratch, need);
      if (!q)
        return 0;
      r->scratch     = q;
      r->scratch_cap = need;
    }
  size_t got   = fread (r->scratch, 1, need, r->fp);
  size_t nsamp = got / (nc * elem);
  size_t rem   = got - nsamp * (nc * elem);
  if (rem)
    (void)fseek (r->fp, -(long)rem, SEEK_CUR);
  convert_block (r, r->scratch, nsamp, out);
  return nsamp;
}

size_t
dp_wfm_reader_read (dp_wfm_reader_state_t *r, size_t max, float _Complex *out,
                    size_t max_out)
{
  /* Emission stops at the caller's capacity (jm gh-138). Clamped before
     the CSV branch so read_csv inherits the bound too. */
  if (max > max_out)
    max = max_out;
  if (max == 0)
    return 0;
  if (r->piped)
    return pipe_read (r, max, out, 0);
  if (r->file_type == DP_WFM_FT_CSV)
    {
      size_t ncsv = read_csv (r, out, max);
      r->pos += ncsv;
      return ncsv;
    }

  if (r->bounded)
    {
      if (r->remaining == 0)
        return 0; /* the payload is spent; whatever follows is not samples */
      if (max > r->remaining)
        max = r->remaining;
    }
  size_t nsamp = read_block (r, max, out);
  if (r->bounded)
    r->remaining -= nsamp;
  r->pos += nsamp;
  return nsamp;
}

/* ── Following a capture that is still being written ──────────────────────
 * docs/design/end-of-capture.md.
 *
 * The one rule: a short read means NOTHING. Only an explicit marker ends
 * the wait -- never the file going quiet, which is a slow writer, a stalled
 * writer and a finished writer wearing the same face.
 *
 * Two hazards that bite the NAIVE approach (call read() in a loop) do not
 * arise here, and it is worth saying why rather than defending against them
 * twice. follow_available() seeks and divides: it reports whole samples, so
 * read_block is never asked for a partial one, and the seek clears stdio's
 * latched end-of-file indicator as a side effect of asking. Both hazards
 * are real on the plain read() path -- see read_block, and
 * test_read_never_consumes_a_partial_sample. */

/* Whole samples readable right now. Consumes nothing and leaves the read
   position where it found it. */
static size_t
follow_available (dp_wfm_reader_state_t *r)
{
  long cur = ftell (r->fp);
  long end = payload_end (r);
  if (cur < 0 || end < cur)
    return 0;
  size_t stride = comps (r->mode) * ELEM[r->sample_type];
  size_t avail  = (size_t)(end - cur) / stride;
  /* Once the length is real, anything past the payload (the extended
     header) is not samples. */
  if (r->follow_bounded)
    {
      size_t used = (size_t)(cur - r->data_off);
      size_t left
          = (r->data_bytes > used) ? (r->data_bytes - used) / stride : 0;
      if (avail > left)
        avail = left;
    }
  return avail;
}

/* Has the writer declared the capture finished? Explicit only -- a file that
   has merely stopped growing is NOT an ending, which is the inference this
   whole contract exists to remove.

   BLUE patches data_size at close(), so the placeholder -> real transition
   is the writer having finished, observed.

   Raw and CSV never end, and the reason is DISCARDABILITY rather than a
   lack of room. They do have somewhere to put one: a raw or CSV capture
   already gets a `<path>.sigmf-meta` sidecar carrying the fs/fc/t0 those
   containers cannot hold. A marker could go there too -- and it would not
   be a guarantee, because that sidecar is a SECOND FILE. It is opt-out
   (`sidecar=false`, for a downstream whose glob an extra file would
   break), and it can be moved, dropped or copied away from its data
   independently. Inside the container is no better: raw has no framing, so
   anything written inline is indistinguishable from samples and would be
   read as them.

   What makes DP_ERR_EOF a guarantee on BLUE is that its marker lives in
   the artifact the reader is ALREADY reading -- a header field, patched in
   place at close(). A best-effort marker in a file that may not arrive is
   a worse answer than no marker, because a reader would learn to trust it.
   So only a stop request can finish that wait. */
static int
follow_ended (dp_wfm_reader_state_t *r)
{
  if (r->follow_bounded)
    return 1;
  if (r->file_type != DP_WFM_FT_BLUE)
    return 0;
  long cur = ftell (r->fp);
  if (cur < 0 || fseek (r->fp, 40, SEEK_SET) != 0)
    return 0;
  uint8_t h[8];
  size_t  got = fread (h, 1, 8, r->fp);
  if (fseek (r->fp, cur, SEEK_SET) != 0 || got != 8)
    return 0;
  double ds = 0.0;
  swab_copy (&ds, h, 8, r->endian);
  if (!(ds > 0.0))
    return 0; /* still the placeholder the writer opened with */
  r->data_bytes     = (size_t)ds;
  r->follow_bounded = 1;
  return 1;
}

/* Sleep one interrupt slice, or the remaining budget if that is shorter. */
static uint32_t
follow_nap (uint32_t remaining_ms)
{
  /* The same slice every other doppler wait uses. The MACRO, not the
     accessor: a compile-time constant costs no link dependency, which is the
     whole point of stop_fn above. */
  uint32_t slice = DP_INTERRUPT_LATENCY_DEFAULT_MS;
  if (remaining_ms && slice > remaining_ms)
    slice = remaining_ms;
#ifdef _WIN32
  /* Sleep() takes milliseconds, which is exactly the unit `slice` is in --
     and unlike the pacing path in timing_core.c this is a follow-mode POLL
     interval, so the ~15.6 ms scheduler granularity is well inside the
     tolerance rather than something to defeat with a waitable timer. */
  Sleep ((DWORD)slice);
#else
  struct timespec ts
      = { (time_t)(slice / 1000u), (long)(slice % 1000u) * 1000000L };
  nanosleep (&ts, NULL);
#endif
  return slice;
}

/* The CSV half of following (#2658): up to @p n samples from the complete
   lines readable right now. A CSV writer appends whole lines, so a line is
   the unit a follow reader must never split: the last line of a growing
   file may be half written ("0.12" of "0.125,0.5\n"), and parsing it would
   return a wrong value and leave the position mid-number. So only a line
   that ends in '\n' is consumed; anything else is put back for the next
   call, as read_block puts back a partial binary sample. Blank lines are
   skipped. A complete line that does not parse is put back too and stops
   the read where it is, as read() stops at one -- the follow then waits, as
   it waits on a file that has stopped growing. Lines are what this
   library's writer emits, well under CSV_LINE_MAX bytes. */
static size_t
follow_csv (dp_wfm_reader_state_t *r, size_t n, float _Complex *out)
{
  const unsigned nc = comps (r->mode);
  char           line[CSV_LINE_MAX];
  size_t         i     = 0;
  long           start = ftell (r->fp);
  /* Re-seek where we are: drops stdio's buffer and its latched EOF, so the
     lines a writer appended since the last call are seen. */
  if (start < 0 || fseek (r->fp, start, SEEK_SET) != 0)
    return 0;
  while (i < n)
    {
      start = ftell (r->fp);
      if (!fgets (line, sizeof line, r->fp))
        break;
      size_t len = strlen (line);
      if (len == 0 || line[len - 1] != '\n')
        break; /* a line the writer has not finished */
      double a, b = 0.0;
      int    ok = (nc == 2u) ? sscanf (line, CSV_FMT_IQ, &a, &b) == 2
                             : sscanf (line, CSV_FMT_I, &a) == 1;
      if (!ok)
        {
          if (strspn (line, " \t\r\n") == len)
            continue; /* blank */
          break;      /* malformed: stop here, as read() does */
        }
      out[i++] = csv_sample (r, a, b);
      start    = -1; /* consumed: nothing to put back */
    }
  clearerr (r->fp);
  if (start >= 0)
    (void)fseek (r->fp, start, SEEK_SET); /* put the unfinished line back */
  return i;
}

size_t
dp_wfm_reader_read_follow_max_out (dp_wfm_reader_state_t *r, size_t n)
{
  (void)r;
  /* The caller's ask, NOT what is available: jm's binding calls this to size
     the output array BEFORE the kernel runs, so answering "available now"
     would hand a blocking read a zero-length buffer at exactly the moment it
     is supposed to wait. */
  return n;
}

int
dp_wfm_reader_get_ending (const dp_wfm_reader_state_t *r)
{
  return r->ending;
}

uint32_t
dp_wfm_reader_get_follow_timeout_ms (const dp_wfm_reader_state_t *r)
{
  return r->follow_timeout_ms;
}

void
dp_wfm_reader_set_follow_timeout_ms (dp_wfm_reader_state_t *r, uint32_t val)
{
  r->follow_timeout_ms = val;
}

void
dp_wfm_reader_set_stop_fn (dp_wfm_reader_state_t *r, int (*fn) (void))
{
  r->stop_fn = fn;
  r->in.stop = fn;
}

static int
follow_stop (void)
{
  return dp_interrupt_poll (0);
}

dp_wfm_reader_state_t *
dp_wfm_reader_create_interruptible (const char *path, int hint_stype,
                                    int hint_endian)
{
  return dp_wfm_reader_create_why (path, hint_stype, hint_endian, NULL);
}

dp_wfm_reader_state_t *
dp_wfm_reader_create_why (const char *path, int hint_stype, int hint_endian,
                          const char **why)
{
  /* Ctrl+C must be able to end a follow read. The wait defaults to
     "forever" on purpose (a stream with no rhythm we control turns any finite
     budget into a spurious ending), so with no predicate a stopped process
     still waits for the writer to close.

     Across modules this only works because dp_interrupt_guard is
     `process_global` (doppler#976): the flag Interrupt() sets in
     doppler.interrupt is the same object dp_interrupt_poll() reads here. */
  return reader_open (path, hint_stype, hint_endian, follow_stop, why);
}

size_t
dp_wfm_reader_read_follow (dp_wfm_reader_state_t *r, size_t n,
                           float _Complex *out, size_t max_out)
{
  if (max_out < n)
    n = max_out;
  r->ending = DP_WFM_FOLLOW_NONE;
  if (n == 0)
    return 0;
  if (r->piped)
    return pipe_read (r, n, out, 1);

  /* 0 waits forever: the escape is the stop, not a clock. */
  uint32_t budget = r->follow_timeout_ms;

  for (;;)
    {
      /* CSV is delimited, not strided: follow_available's byte arithmetic
         does not apply, so a CSV follows by complete lines (#2658). Same
         rules otherwise -- data first, and no marker ever ends it. */
      if (r->file_type == DP_WFM_FT_CSV)
        {
          size_t ncsv = follow_csv (r, n, out);
          if (ncsv > 0)
            {
              r->pos += ncsv;
              return ncsv;
            }
        }
      size_t avail
          = (r->file_type == DP_WFM_FT_CSV) ? 0 : follow_available (r);
      if (avail > 0)
        {
          /* Drain outranks the stop: data already in the file is returned
             even once a stop has been requested, or Ctrl+C discards a tail
             that is already safely on disk. */
          if (avail < n)
            n = avail;
          size_t nsamp = read_block (r, n, out);
          r->pos += nsamp;
          return nsamp;
        }
      if (follow_ended (r))
        {
          /* The marker may have landed with samples still unread. */
          if (follow_available (r) > 0)
            continue;
          r->ending = DP_WFM_FOLLOW_EOF;
          return 0;
        }
      /* Only now, with nothing in hand: everything already in the file has
         been returned first, so a stop never costs a sample. */
      if (r->stop_fn && r->stop_fn ())
        {
          r->ending = DP_WFM_FOLLOW_INTERRUPTED;
          return 0;
        }
      const uint32_t slept = follow_nap (budget);
      if (budget == 0)
        continue;
      budget = (slept >= budget) ? 0 : budget - slept;
      if (budget == 0)
        {
          r->ending = DP_WFM_FOLLOW_TIMEOUT;
          return 0;
        }
    }
}

/* @p n, what a read gave, or SIZE_MAX with the reason where a pipe broke. */
static size_t
checked (dp_wfm_reader_state_t *r, size_t n, int *status, const char **why)
{
  const int bad = r->ending == DP_WFM_FOLLOW_MALFORMED;
  if (n || !(bad || r->ending == DP_WFM_FOLLOW_ERROR))
    return n;
  *status = bad ? DP_ERR_INVALID : DP_ERR_RECV;
  if (bad)
    (void)snprintf (r->said, sizeof r->said,
                    "after %zu samples the pipe brought a line that is no "
                    "sample",
                    r->pos);
  else
    (void)snprintf (r->said, sizeof r->said,
                    "after %zu samples the pipe could not be read (errno %d)",
                    r->pos, r->failed);
  *why = r->said;
  return SIZE_MAX;
}

size_t
dp_wfm_reader_read_checked (dp_wfm_reader_state_t *r, size_t n,
                            float _Complex *out, size_t max_out, int *status,
                            const char **why)
{
  return checked (r, dp_wfm_reader_read (r, n, out, max_out), status, why);
}

size_t
dp_wfm_reader_read_follow_checked (dp_wfm_reader_state_t *r, size_t n,
                                   float _Complex *out, size_t max_out,
                                   int *status, const char **why)
{
  return checked (r, dp_wfm_reader_read_follow (r, n, out, max_out), status,
                  why);
}

size_t
dp_wfm_reader_read_max_out (dp_wfm_reader_state_t *r, size_t n)
{
  /* gh-607: a read(n) yields at most n samples (fewer at EOF), so report n
     as the per-call bound; the binding sizes its buffer to this and resizes
     down to the actual count read. A reader streams, so it never needs the
     whole capture pre-allocated. */
  (void)r;
  return n;
}

size_t
dp_wfm_reader_read_checked_max_out (dp_wfm_reader_state_t *r, size_t n)
{
  return dp_wfm_reader_read_max_out (r, n);
}

size_t
dp_wfm_reader_read_follow_checked_max_out (dp_wfm_reader_state_t *r, size_t n)
{
  return dp_wfm_reader_read_follow_max_out (r, n);
}

/* The capture's length in samples as it can be known RIGHT NOW, into *n.
   Returns 1 when the file DECLARES that length and 0 when it had to be
   measured off the disk.

   The distinction is not cosmetic. apply_hcb() marks every BLUE capture
   `bounded`, but one whose writer has not closed yet still carries the
   placeholder data_size it opened with -- follow_ended() is what latches the
   real one -- so its declared length is 0. Refusing every seek into a live
   capture because its header has not been patched yet would be wrong, and
   what is on disk is the honest bound until the writer says otherwise.

   Not for CSV, which is delimited: its length comes from a scan, and so does
   its seek. */
static int
reader_length (dp_wfm_reader_state_t *r, size_t *n)
{
  if (r->bounded && r->data_bytes)
    {
      *n = r->num_samples;
      return 1;
    }
  long end = payload_end (r);
  *n = (end > r->data_off) ? (size_t)(end - r->data_off)
                                 / (comps (r->mode) * ELEM[r->sample_type])
                           : 0u;
  return 0;
}

/* Seek a CSV by scanning, because it is delimited and has no stride to
   multiply: forward from where we are, or from the first sample when going
   back. So a loop that seeks forward monotonically walks the file once
   rather than once per seek.

   Running out is the only way this fails, and it must not also cost the
   caller their place -- so the position is restored on the way out. */
static int
seek_csv (dp_wfm_reader_state_t *r, size_t n)
{
  long   cur = ftell (r->fp);
  size_t p0  = r->pos;
  if (cur < 0)
    return DP_ERR_INVALID;
  if (n < p0)
    {
      if (fseek (r->fp, r->data_off, SEEK_SET) != 0)
        return DP_ERR_INVALID;
      r->pos = 0;
    }
  size_t want = n - r->pos;
  size_t got  = csv_skip (r, want);
  r->pos += got;
  if (got < want)
    {
      (void)fseek (r->fp, cur, SEEK_SET);
      r->pos = p0;
      return DP_ERR_INVALID;
    }
  return DP_OK;
}

int
dp_wfm_reader_seek (dp_wfm_reader_state_t *r, int64_t index)
{
  if (!r || index < 0)
    return DP_ERR_INVALID;
  size_t n = (size_t)index;
  /* A pipe only goes forward. Where it stands is not a move. */
  if (r->piped)
    return n == r->pos ? DP_OK : DP_ERR_INVALID;
  if (r->file_type == DP_WFM_FT_CSV)
    return seek_csv (r, n);

  size_t len      = 0;
  int    declared = reader_length (r, &len);
  /* Checked BEFORE anything moves, so a refused seek leaves the read
     position exactly where it was. n <= len also bounds the multiply below:
     the product is at most the file's own length. */
  if (n > len)
    return DP_ERR_INVALID;
  size_t stride = comps (r->mode) * ELEM[r->sample_type];
  if (fseek (r->fp, r->data_off + (long)(n * stride), SEEK_SET) != 0)
    return DP_ERR_INVALID;
  r->pos = n;
  /* `remaining` is the DECLARED payload still owed, so it only means anything
     when the length was declared. On a live BLUE capture it keeps the 0 the
     placeholder header gave it: read() correctly reports the payload spent,
     and read_follow() -- which is the read for a growing capture -- never
     consults it. */
  if (declared)
    r->remaining = len - n;
  return DP_OK;
}

int
dp_wfm_reader_seek_time (dp_wfm_reader_state_t *r, double seconds)
{
  if (!r)
    return DP_ERR_INVALID;
  /* The refusal this method exists for: raw and CSV have nowhere to record a
     rate, so converting through their fs would put every time at sample 0. */
  if (r->fs_source == DP_WFM_FS_NONE || !(r->fs > 0.0))
    return DP_ERR_INVALID;
  /* Written as a negated >= so a NaN is refused by the same test. */
  if (!(seconds >= 0.0) || !isfinite (seconds))
    return DP_ERR_INVALID;
  double idx = floor (seconds * r->fs + 0.5); /* round to nearest */
  if (idx > (double)INT64_MAX)
    return DP_ERR_INVALID;
  return dp_wfm_reader_seek (r, (int64_t)idx);
}

int
dp_wfm_reader_reset (dp_wfm_reader_state_t *r)
{
  if (!r)
    return DP_OK;
  /* seek(0), not a second copy of it: one implementation of "put the read
     position at sample k" cannot drift from itself. */
  return dp_wfm_reader_seek (r, 0);
}

/* Property accessors for the generated binding (the "computed" property kind).
   Keeping these instead of exposing the struct is what lets the layout above
   stay private -- jm only needs a pointer to an incomplete type. */
size_t
dp_wfm_reader_get_position (const dp_wfm_reader_state_t *r)
{
  return r->pos;
}

int
dp_wfm_reader_get_file_type (const dp_wfm_reader_state_t *r)
{
  return r->file_type;
}

int
dp_wfm_reader_get_sample_type (const dp_wfm_reader_state_t *r)
{
  return reported_stype (r);
}

int
dp_wfm_reader_get_mode (const dp_wfm_reader_state_t *r)
{
  return r->mode;
}

int
dp_wfm_reader_get_endian (const dp_wfm_reader_state_t *r)
{
  return r->endian;
}

double
dp_wfm_reader_get_fs (const dp_wfm_reader_state_t *r)
{
  return r->fs;
}

double
dp_wfm_reader_get_fc (const dp_wfm_reader_state_t *r)
{
  return r->fc;
}

int
dp_wfm_reader_get_num_samples (const dp_wfm_reader_state_t *r, size_t *out)
{
  *out = 0;
  /* A pipe says it in a finished BLUE file's header, or at its end. */
  if (r->piped && !r->bounded && r->ending != DP_WFM_FOLLOW_EOF)
    return DP_ERR_INVALID;
  /* Every other file type declares its length in a header; a CSV's has to be
     counted, so it is counted here, once, on the first caller who asks. The
     const cast is the price of that laziness behind jm's const getter --
     nothing observable changes, count_csv restores the file position, and the
     alternative is either a full scan of every CSV at open or the 0 this used
     to return, which reads as "empty capture". */
  if (!r->piped && r->file_type == DP_WFM_FT_CSV && !r->csv_counted)
    count_csv ((dp_wfm_reader_state_t *)r);
  *out = r->num_samples;
  return DP_OK;
}

int
dp_wfm_reader_get_fc_source (const dp_wfm_reader_state_t *r)
{
  return r->fc_source;
}

int
dp_wfm_reader_get_fs_source (const dp_wfm_reader_state_t *r)
{
  return r->fs_source;
}

double
dp_wfm_reader_get_t0 (const dp_wfm_reader_state_t *r)
{
  return r->t0_unix_sec;
}

int
dp_wfm_reader_get_t0_source (const dp_wfm_reader_state_t *r)
{
  return r->t0_source;
}

size_t
dp_wfm_reader_get_trailing_bytes (const dp_wfm_reader_state_t *r)
{
  return r->trailing;
}

size_t
dp_wfm_reader_num_keywords (const dp_wfm_reader_state_t *r)
{
  return r->nkw;
}

const dp_wfm_keyword_t *
dp_wfm_reader_keyword (const dp_wfm_reader_state_t *r, size_t i)
{
  return (i < r->nkw) ? &r->kw[i] : NULL;
}

/* key_fn for the `.keywords` dict property (gh-543): the tag of the i-th
   keyword. jm's generated loop calls it for 0 <= i <
   dp_wfm_reader_num_keywords, so the index is always in range. */
const char *
dp_wfm_reader_keyword_tag (const dp_wfm_reader_state_t *r, size_t i)
{
  return r->kw[i].tag;
}

size_t
dp_wfm_reader_num_header_fields (const dp_wfm_reader_state_t *r)
{
  return r->nhdr;
}

/* entry_fn for the `.header` dict property: the i-th decoded HCB field. */
const dp_wfm_keyword_t *
dp_wfm_reader_header_field (const dp_wfm_reader_state_t *r, size_t i)
{
  return (i < r->nhdr) ? &r->hdr[i] : NULL;
}

/* key_fn for `.header`: the field's name as the format spells it. */
const char *
dp_wfm_reader_header_tag (const dp_wfm_reader_state_t *r, size_t i)
{
  return r->hdr[i].tag;
}

/* Look a header field up by name, for callers that want one value rather
   than the whole dict. */
const dp_wfm_keyword_t *
dp_wfm_reader_find_header_field (const dp_wfm_reader_state_t *r,
                                 const char                  *name)
{
  for (size_t i = 0; i < r->nhdr; i++)
    if (strcmp (r->hdr[i].tag, name) == 0)
      return &r->hdr[i];
  return NULL;
}

const dp_wfm_keyword_t *
dp_wfm_reader_find_keyword (const dp_wfm_reader_state_t *r, const char *tag)
{
  for (size_t i = 0; i < r->nkw; i++)
    if (strcmp (r->kw[i].tag, tag) == 0)
      return &r->kw[i];
  return NULL;
}

void
dp_wfm_reader_destroy (dp_wfm_reader_state_t *r)
{
  if (!r)
    return;
  if (r->fp)
    fclose (r->fp);
  if (r->own_fd)
    dp__fd_close (r->in.fd);
  free (r->q);
  for (size_t i = 0; i < r->nkw; i++)
    free (r->kw[i].value);
  free (r->kw);
  cJSON_free (r->ann);
  for (size_t i = 0; i < r->nhdr; i++)
    free (r->hdr[i].value);
  free (r->hdr);
  free (r->scratch);
  free (r);
}

char *
dp_wfm_reader_get_annotations (const dp_wfm_reader_state_t *r)
{
  const char *src = (r && r->ann) ? r->ann : "[]";
  size_t      n   = strlen (src) + 1u;
  char       *out = (char *)dp_xmalloc (n);
  memcpy (out, src, n);
  return out;
}
