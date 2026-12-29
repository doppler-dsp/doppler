/*
 * wfm_synth_bridge.c — straight-C bridge for the generated Synth's standalone
 * generation (jm composer `source.generates`, gh-287 round 3).
 *
 * jm generates the CPython `Synth.steps()/.step()/.reset()` plumbing in
 * wfm_compose_ext.c; this file is the *construction algorithm only* — build a
 * `wfm_synth` engine from a `dp_wfm_source_t` config — with NO CPython in it.
 * It mirrors what the old Python `compose.py:Synth._engine()` did: create,
 * then attach the bit pattern (type=bits) and the RRC pulse taps
 * (pn/bpsk/qpsk/bits with pulse="rrc"). The unit-energy taps are scaled to
 * unit transmit power inside `dp_wfm_synth_set_rrc`, so standalone generation
 * stays byte-identical to the composed path.
 */
#include <limits.h> /* UINT_MAX: a negative wlan is no rate */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "doppler/ccsds_tc/ccsds_tc.h" /* the kernels its coded stages run */
#include "doppler/cellular/cellular_core.h" /* the ofdm type's lte and nr */
#include "doppler/dp_hash64.h"              /* the per-PPDU scrambler draw */
#include "doppler/wfm/wfm_compose.h"        /* dp_wfm_source_t */
#include "doppler/wfm/wfm_dsp.h"   /* dp_wfm_rrc_ntaps / dp_wfm_rrc_taps */
#include "doppler/wfm/wfm_frame.h" /* the frame descriptor both faces now read */
#include "doppler/wfm/wfm_surface.h" /* the exclusions every face refuses */
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "doppler/wlan/wlan_core.h" /* the ofdm type's renderer */
#include "wfm_draw.h" /* dp_wfm_whole_multiple: one rate rule, two units */

/* The bits a sequence field reads as, through dp_wfm_seq_bits (the one place
   a dp_wfm_seq_t becomes bits). With no buffer it only counts: a field with
   bits or a generated kind has `len` of them; DP_WFM_SEQ_DATA has none of its
   own. */
static size_t
seq_read (const dp_wfm_seq_t *s, uint8_t *out, size_t max)
{
  if (s->len == 0 || s->kind == DP_WFM_SEQ_DATA)
    return 0;
  if (!out)
    return (s->kind == DP_WFM_SEQ_LITERAL && !s->bits) ? 0 : s->len;
  return dp_wfm_seq_bits (s, out, max);
}

#define SEQ_READER(field)                                                     \
  size_t dp_wfm_source_##field##_bits (const dp_wfm_source_t *src, double fs, \
                                       uint8_t *out, size_t max)              \
  {                                                                           \
    (void)fs;                                                                 \
    return seq_read (&src->field, out, max);                                  \
  }
SEQ_READER (acq_code)
SEQ_READER (data_code)
SEQ_READER (data)
SEQ_READER (fill)
SEQ_READER (mac_header)

/* Pulse enum index 1 == "rrc" (see the wfm_pulse [[enum]] SSOT). */
#define WFM_PULSE_RRC 1

size_t
dp_wfm_source_bits_refuse_text (const char *text, uint8_t *out, size_t max_out,
                                const char **why)
{
  (void)text;
  (void)out;
  (void)max_out;
  if (why)
    *why = "a bit field takes bits (a uint8 array); build them from text "
           "with field_bits()";
  return 0;
}

size_t
dp_wfm_source_sync_refuse_text (const char *text, uint8_t *out, size_t max_out,
                                const char **why)
{
  (void)text;
  (void)out;
  (void)max_out;
  if (why)
    *why = dp_wfm_why_retired_sync;
  return 0;
}

size_t
dp_wfm_source_crc_refuse_text (const char *text, uint8_t *out, size_t max_out,
                               const char **why)
{
  (void)text;
  (void)out;
  (void)max_out;
  if (why)
    *why = dp_wfm_why_retired_crc;
  return 0;
}

dp_wfm_frame_desc_t *
dp_wfm_frame_refuse_text (const char *text, const char **why)
{
  (void)text;
  if (why)
    *why = "frame= takes a FrameDesc or a Frame; a description as JSON is a "
           "scene's \"frame\" key (Composer.from_json)";
  return NULL;
}

/* The two reasons a source cannot be framed from flags, said once. */
static const char WHY_CANNOT_FRAME[]
    = "--acq-code/--sync/--frame frame a waveform, and this type carries no "
      "bit stream to frame: use --type bits/bpsk/qpsk/pn, or --type dsss to "
      "spread it";
static const char WHY_NEEDS_DATA[]
    = "a frame's payload is a data source: give --data FIELD or "
      "--data-from-file PATH";

static int         type_can_frame (const dp_wfm_source_t *src);
static int         has_data (const dp_wfm_source_t *src);
static const char *ofdm_source_error (const dp_wfm_source_t *src);

const char *
dp_wfm_framing_flags_error (const dp_wfm_source_t *src)
{
  if (src->type == DP_WFM_SYNTH_DSSS)
    return NULL; /* a burst of preamble and sync alone is a burst */
  if (src->type == DP_WFM_SYNTH_FRAMES)
    return NULL; /* the PSDU is the payload; ofdm_source_error decides */
  if (!type_can_frame (src))
    return WHY_CANNOT_FRAME;
  if (!has_data (src))
    return WHY_NEEDS_DATA;
  return NULL;
}

int
dp_wfm_source_has_frame (const dp_wfm_source_t *src)
{
  /* A carried description, a preamble or a data source. A coded frame is
     always a carried description (a CADU's [ASM | codeblock] has no
     preamble), so the description is what frames it.

     Tested on LENGTH, never on the pointer -- the same rule
     dp_wfm_frame_fixed states. A GENERATED sequence (PN, Gold) has no array
     at all, so a pointer test would read a PN sync as unframed and quietly
     emit the payload unframed; and for a LITERAL, a length with no array is
     an unbuildable description that must REACH `dp_wfm_frame_assemble` to
     be refused there rather than be silently dropped here. */
  return src
         && (src->frame != NULL || (src->acq_code.len && src->acq_reps)
             || src->data.len || src->data_from_file);
}

/* A data source -- `data` or `data_from_file` -- fills this source's frame
   (docs/design/payload-data-source.md). Length, never the pointer: a
   generated Field has no array. */
static int
has_data (const dp_wfm_source_t *src)
{
  return src->data.len || src->data_from_file;
}

static int
is_cont_dsss (const dp_wfm_source_t *src)
{
  return src->type == DP_WFM_SYNTH_DSSS && src->symbol_rate > 0.0;
}

/* A continuous dsss stream with no frame: its data source is one bit per
   data symbol. A carried description makes it a stream of frames, one after
   another (doppler#3083). */
static int
is_raw_cont (const dp_wfm_source_t *src)
{
  return is_cont_dsss (src) && !src->frame;
}

/* sps is samples per CHIP for dsss, so chip_rate = fs/sps, and the data
   clock is symbol_rate -- non-integer, which is the asynchronicity.

   Fast math is off for this function alone, the way it is for
   dp_wfm_dsss_cont_edge (wfm_dsp.c), which places every symbol edge from
   this number: an edge is a decision, and it must be the same on every
   compiler. Under -ffast-math the two divisions may be reassociated into
   fs / (sps * symbol_rate) or a reciprocal multiply, a few ulps off the
   correctly rounded quotient, and that moves an edge wherever k * cps
   sits within rounding of a whole chip. It runs once per scene, so there
   is no speed to keep. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize("no-fast-math")
#endif
double
dp_wfm_source_dsss_cps (const dp_wfm_source_t *src, double fs)
{
#if defined(__clang__)
#pragma float_control(precise, on)
#endif
  if (!src || !is_cont_dsss (src) || src->sps <= 0)
    return 0.0;
  return (fs / (double)src->sps) / src->symbol_rate;
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

static int type_can_frame (const dp_wfm_source_t *src);

/* A carried frame of FIXED bits: no data:LEN field to fill, so no data
   source -- a finite source of one frame, sent once (doppler#1718). */
static int
fixed_frame (const dp_wfm_source_t *src)
{
  return src->frame && !has_data (src)
         && (type_can_frame (src) || is_cont_dsss (src));
}

/* Bits per frame of a data source on the COMMON frame: `data_len`, or 0 to
   take a finite source whole. 0 back means none could be decided -- stdin
   with no data_len, or a file that cannot be opened. */
static size_t wfcell_data_bits (const dp_wfm_source_t *src);

static size_t
common_data_len (const dp_wfm_source_t *src)
{
  if (src->data_len)
    return src->data_len;
  /* an lte or nr frame is one radio frame, whatever the source's length */
  if (src->type == DP_WFM_SYNTH_FRAMES && src->standard)
    return wfcell_data_bits (src);
  if (src->data.len)
    return src->data.len;
  return (size_t)dp_wfm_data_length_bits (NULL, src->data_from_file);
}

static int source_frame (const dp_wfm_source_t *src, dp_wfm_frame_desc_t *d);
static const char *data_error (const dp_wfm_source_t *src);

const char dp_wfm_why_pn_poly[]
    = "pn_poly has a bit at or above bit pn_length, outside the register "
      "it configures, and the generator would mask it away: give a pn_poly "
      "inside the pn_length-bit register, or 0 for its maximal-length "
      "polynomial";

/* doppler#1696. A dsss source's two codes do different jobs, and each one
   missing is its own sentence rather than a NULL from the builder:
   `acq_code` is the preamble a receiver acquires on, and `data_code` is what
   spreads the frame -- and, for a continuous stream, the only thing there
   is. A burst of just the preamble (no sync, no payload, no data_code) is
   valid: it is what an acquisition stimulus is, and waveforms.md says so. */
const char dp_wfm_why_dsss_frame_no_data_code[]
    = "a dsss burst spreads its frame (sync, payload, crc) with data_code, "
      "and none is given: give data_code, a spreading code such as pn:31:5 "
      "-- or no sync and no payload, for a preamble-only burst";
const char dp_wfm_why_dsss_empty[]
    = "a dsss burst has nothing to send: give acq_code, the preamble a "
      "receiver acquires on, or a payload spread by data_code, or both";
const char dp_wfm_why_dsss_cont_no_data_code[]
    = "a continuous dsss stream (symbol_rate > 0) is its spreading code, "
      "and no data_code is given: give data_code, a code such as pn:31:5";

/* The dsss half of dp_wfm_source_error: NULL, or which code is missing. A
   frame that does not lay out is not decided here -- that is
   dp_wfm_source_frame_error's, and it names its own reason. The frame's
   LAYOUT decides whether there are bits to spread, so a payload with no
   preamble, a sync word, a carried description and a data source are one
   question rather than four flags. */
static const char *
dsss_error (const dp_wfm_source_t *src)
{
  if (src->type != DP_WFM_SYNTH_DSSS)
    return NULL;
  if (src->symbol_rate > 0.0)
    return src->data_code.len ? NULL : dp_wfm_why_dsss_cont_no_data_code;
  dp_wfm_frame_desc_t        d;
  dp_wfm_frame_desc_layout_t l;
  if (source_frame (src, &d) != 0 || dp_wfm_frame_desc_layout (&d, &l) != 0)
    return NULL;
  if (l.out_bits && !src->data_code.len)
    return dp_wfm_why_dsss_frame_no_data_code;
  if (!l.out_bits && !(src->acq_code.len && src->acq_reps))
    return dp_wfm_why_dsss_empty;
  return NULL;
}

const char dp_wfm_why_retired_sync[]
    = "sync is retired: the frame-sync word is a field of the frame "
      "description -- pass frame= (a FrameDesc with the sync word as its "
      "first field); the CLI's --sync builds that description for you";

const char dp_wfm_why_retired_crc[]
    = "crc is retired: a CRC is a stage of the frame description -- pass "
      "frame= (a FrameDesc with a crc16 stage); the CLI's --crc builds that "
      "description for you";

const char dp_wfm_why_retired_bits[]
    = "bits is retired: a payload is drawn from a data source -- pass data= "
      "(payload= and pattern= with it)";

/* The per-frame code-only window: of every frame_symbols symbols the first
   code_only_symbols carry the code alone, and the data pauses through them.
   Asked here, for every face: the CLI, a scene and a Python Synth all reach
   a source through this one question, so each sentence names the FIELD, as
   dp_wfm_why_dsss_cont_no_data_code does -- a flag would be the wrong
   spelling on two faces of three. */
static const char *
window_error (const dp_wfm_source_t *src)
{
  const size_t w = src->code_only_symbols, f = src->frame_symbols;
  if (!w && !f)
    return NULL;
  if (!is_cont_dsss (src))
    return "code_only_symbols and frame_symbols frame a continuous dsss "
           "stream, and this source is not one: give type dsss with a "
           "symbol_rate, or drop them";
  if (!f)
    return "code_only_symbols opens a frame, and no frame_symbols is "
           "given: give frame_symbols, the frame's length in symbols";
  /* A frame exists only to place its window: without one it changes no
     sample, so it is refused rather than silently ignored. */
  if (!w)
    return "frame_symbols frames a code-only window, and no "
           "code_only_symbols is given: give code_only_symbols, or drop "
           "frame_symbols";
  if (w > f)
    return "code_only_symbols exceeds frame_symbols: the window opens the "
           "frame, so it is at most the frame";
  /* The one field whose spelling differs by face: Python's dsss_code_only
     is a scene's code_only, so the sentence names both. */
  if (src->dsss_code_only)
    return "a code-only stream (dsss_code_only, a scene's code_only) "
           "already sends the code alone on every symbol, so a code-only "
           "window changes nothing: drop one";
  /* A description may open with its own run of code alone, as
     dp_ccsds_415_frame_desc()'s does. The window would add a second one, on
     a clock of its own. */
  if (src->frame && dp_wfm_frame_desc_gap (src->frame))
    return "the frame description opens with zeros that no stage covers, "
           "which send the code alone, and code_only_symbols with "
           "frame_symbols sends it alone again: drop the two, or describe "
           "the frame without its gap";
  if (w == f && (has_data (src) || src->frame))
    return "code_only_symbols equal to frame_symbols leaves no data "
           "symbol, so the data source or the frame would never be sent: "
           "shorten the window";
  return NULL;
}

const char *
dp_wfm_source_error (const dp_wfm_source_t *src)
{
  /* First: a retired spelling is refused as such, before anything it would
     otherwise trip (doppler#1718). */
  if (src->retired_bits.len)
    return dp_wfm_why_retired_bits;
  if (src->retired_sync.len)
    return dp_wfm_why_retired_sync;
  if (src->retired_crc.len)
    return dp_wfm_why_retired_crc;
  /* Two members no face takes together (the manifest's `exclusive`). The
     CLI and a scene refuse the pair by flag and key, naming their own
     spelling; this is the object face's refusal -- a Python source or a C
     caller -- asked here, where every face asks about a source. */
  for (size_t k = 0; k < DP_WFM_SURFACE_N_EXCLUSIVE; k++)
    {
      const dp_wfm_surface_exclusive_t *e = &DP_WFM_SURFACE_EXCLUSIVE[k];
      if (DP_WFM_SURFACE[e->a].owner == DP_WFM_SURF_SOURCE
          && dp_wfm_surface_row_is_set (&DP_WFM_SURFACE[e->a], src)
          && dp_wfm_surface_row_is_set (&DP_WFM_SURFACE[e->b], src))
        return e->obj_why;
    }
  if (src->dsss_code_only && has_data (src))
    return "--code-only sends a continuous-dsss code alone, so a data "
           "source (--data or --data-from-file) would be ignored: drop one";
  if (src->dsss_code_only && src->frame && is_cont_dsss (src))
    return "a code-only stream (dsss_code_only, a scene's code_only) sends "
           "the code alone, so its frame would be ignored: drop one";
  const char *window_why = window_error (src);
  if (window_why)
    return window_why;
  const char *ofdm_why = ofdm_source_error (src);
  if (ofdm_why)
    return ofdm_why;
  /* A bits waveform sends its data source's bits -- or a carried frame of
     fixed bits, once -- and nothing else: there is no pattern of its own to
     cycle (doppler#1718). */
  if (src->type == DP_WFM_SYNTH_BITS && !has_data (src) && !src->frame)
    return "type=bits sends a data source's bits: give --data FIELD or "
           "--data-from-file PATH (and --data-len for its frames)";
  if (has_data (src))
    {
      const char *w = data_error (src);
      if (w)
        return w;
    }
  /* `data:LEN` is filled from a data source, so in any slot but a frame's
     payload it is a category error: a preamble and a spreading code carry
     their own bits. */
  if ((src->acq_code.kind == DP_WFM_SEQ_DATA && src->acq_code.len)
      || (src->data_code.kind == DP_WFM_SEQ_DATA && src->data_code.len))
    return "data:LEN is only a frame's payload, drawn from a data source; "
           "a preamble or a spreading code carries its own bits";
  /* Only where a PN register is built from it: a framed bpsk is built as a
     BITS synth (dp_wfm_source_synth_type), and a tone never reads it. */
  const int t = dp_wfm_source_synth_type (src);
  if (t >= DP_WFM_SYNTH_PN && t <= DP_WFM_SYNTH_QPSK && src->pn_poly
      && !dp_pn_fits_register (src->pn_poly, (uint32_t)src->pn_length))
    return dp_wfm_why_pn_poly;
  const char *why = dsss_error (src);
  return why ? why : dp_wfm_source_frame_error (src);
}

const char *
dp_wfm_source_frame_error (const dp_wfm_source_t *src)
{
  if (!dp_wfm_source_has_frame (src))
    return NULL;
  /* An ofdm source's PSDU is its data source's frame, built by the PHY:
     ofdm_source_error (asked by dp_wfm_source_error) has decided it. */
  if (src->type == DP_WFM_SYNTH_FRAMES)
    return NULL;
  /* One frame, said one way (docs/design/frame-description.md R). A carried
     description IS the frame, so an unspread preamble beside it is a second
     spelling of part of it -- and one that would be silently dropped,
     because the description wins. A DSSS preamble is not a frame field (it
     is sent unspread, outside the description), so it may sit beside one.
     (A sync word or a CRC beside it is the retired spelling, refused by
     name in dp_wfm_source_error.) */
  if (src->frame && src->type != DP_WFM_SYNTH_DSSS && src->acq_code.len
      && src->acq_reps)
    return "a carried frame (--frame FILE, or a scene's \"frame\") is the "
           "whole frame: put the preamble in it as a field, or drop it and "
           "use --acq-code/--sync/--crc for the common frame";
  if (src->type == DP_WFM_SYNTH_DSSS)
    {
      /* A CONTINUOUS dsss stream has a frame only when it carries a
         description. Without one its data is one bit per symbol, and there
         is nothing left to check. */
      if (is_raw_cont (src))
        return NULL;
      /* A burst SPREADS its frame, so frame bits without a code are not a
         geometry this can build. It used to leave a zero-length capture and
         exit 0 -- a refusal nobody was told about. The rule is dsss_error's,
         by the frame's layout, asked here too so this function answers for
         every frame it is shown. */
      const char *why = dsss_error (src);
      if (why)
        return why;
    }
  /* The common frame's payload is its data:LEN field, filled frame by
     frame from a data source (doppler#1718). A CARRIED description is the
     whole frame and may be fixed bits throughout -- sent once, never
     cycled -- or name a data:LEN field a data source fills, so it needs only
     a type that carries bits. Without one, the flags' rule applies: the CLI
     asks the same function before it builds a description, so the two cannot
     disagree about when a source can be framed. */
  else if (src->frame)
    {
      if (!type_can_frame (src))
        return WHY_CANNOT_FRAME;
    }
  else
    {
      const char *no = dp_wfm_framing_flags_error (src);
      if (no)
        return no;
    }

  /* Last, and deliberately last: does the description this source resolves to
     actually lay out? Every check above is about ONE flag's value, so it can
     name the flag. This one asks the geometry itself, which is the only way a
     CARRIED description gets checked at all -- a coding stage's own rules
     (an outer code's 223*I octets, an interleaver's whole number of units)
     are this layout's and its kernels', not a flag's.
     doppler#1155: a derived field naming no producing stage laid out at zero
     length and generated an empty capture, exit 0 and nothing on stderr,
     which is the refusal-nobody-was-told-about shape --data-code already had
     to be dragged out of. */
  dp_wfm_frame_desc_t        desc;
  dp_wfm_frame_desc_layout_t lay;
  if (source_frame (src, &desc) != 0
      || dp_wfm_frame_desc_layout (&desc, &lay) != 0)
    return "this frame description does not lay out: a field that declares a "
           "length but supplies no bits is DERIVED and must name the stage "
           "that fills it (`derived_by` = the stage's index plus one); a "
           "derived field must be the last field its stage covers; an "
           "emitting stage must be the last that runs, must cover the whole "
           "frame, and must not shrink it (its output is at least the frame's "
           "bits); a frame has at most one count field, and its count is a "
           "whole number of units that fits the field; "
           "and no field, cover, offset or output length may overflow a "
           "size_t";

  /* A frame with a data:LEN field lays out -- the description knows its
     length -- and its bits are a data source's. Without one it is named
     here, because the assembler below can only report it as a field it
     could not build. With one, the probe assembles over a zero chunk:
     geometry and kernels are what it asks, never the data. */
  const int di = dp_wfm_frame_desc_data_field (&desc, NULL);
  if (di >= 0 && !has_data (src))
    return "this frame's data:LEN field draws from a data source: give one "
           "with --data or --data-from-file";

  /* And does it ASSEMBLE? A layout is geometry; each stage's kernel has
     rules of its own that only running it can ask -- an outer code takes
     exactly 223*I octets (virtual fill is not implemented, gh-813), an
     interleaver a whole number of depth x unit units, a field's generator a
     register it can build. A kernel that refuses mid-assembly used to leave
     a zero-length capture, exit 0 and nothing on stderr (measured: an
     80-bit group under an 8 x 8 interleaver). The flags that once guarded
     each rule by name are gone; this one question guards every kernel,
     including a caller's own through the same table. A frame with no bits
     -- a DSSS burst that is preamble only -- has nothing to assemble. */
  if (lay.out_bits > 0)
    {
      dp_wfm_frame_ops_t ops;
      dp_ccsds_tc_frame_ops (&ops, 1);
      uint8_t     *scratch = dp_xmalloc (lay.out_bits);
      uint8_t     *chunk = di >= 0 ? dp_xcalloc (lay.field_bits[di], 1) : NULL;
      const size_t got   = dp_wfm_frame_assemble_data (&desc, &ops, chunk,
                                                       scratch, lay.out_bits);
      free (chunk);
      free (scratch);
      if (got != lay.out_bits)
        return "this frame does not assemble: a stage's kernel refused its "
               "span -- an rs stage needs exactly 223*depth octets to cover "
               "(virtual fill is not implemented), an interleave stage a "
               "whole number of depth x unit_bits units, a randomise stage "
               "a generator (depth 0 or 1 = 10.4.1, 2 = 10.4.2 legacy, 3 = "
               "the 231.0-B-4 uplink's), a bch stage whole codewords of 64 "
               "bits and no depth or unit_bits, and a generated field a "
               "register it can build";
    }
  return NULL;
}

/* The source's frame as a DESCRIPTION: the carried one, else the common
 * frame `dp_wfm_frame_fixed` builds from the four fields.
 *
 * One decision here is this face's own: the preamble is a field for an
 * unspread source and is NOT one for a spread burst. That is a physical fact
 * rather than an inconsistency: a DSSS preamble is transmitted unmodulated
 * and UNSPREAD, because it is the coherent pull-in target a receiver
 * correlates raw chips against. It is therefore outside anything a stage
 * could cover, and `dp_wfm_dsss_desc_chips` prepends it around the
 * description rather than inside it.
 *
 * A carried description is copied rather than aliased so the caller may
 * reuse or free their own; the SEQUENCES it points at stay borrowed, on the
 * same terms as everywhere else here. */
int
dp_wfm_source_common_frame (const dp_wfm_source_t *src,
                            const dp_wfm_seq_t *sync, int crc,
                            dp_wfm_frame_desc_t *d)
{
  const int spread = (src->type == DP_WFM_SYNTH_DSSS);
  /* The common frame's payload is `data:LEN`, its bits drawn per frame
     from the data source; with none (a dsss burst of preamble and sync
     only) it is empty. */
  const dp_wfm_seq_t dq
      = { .kind = DP_WFM_SEQ_DATA, .len = common_data_len (src) };
  const dp_wfm_seq_t none = { 0 };
  return dp_wfm_frame_fixed (d, spread ? NULL : &src->acq_code,
                             spread ? 0u : src->acq_reps, sync,
                             has_data (src) ? &dq : &none, crc);
}

static int
source_frame (const dp_wfm_source_t *src, dp_wfm_frame_desc_t *d)
{
  if (src->frame)
    {
      *d = *src->frame;
      return 0;
    }
  return dp_wfm_source_common_frame (src, NULL, 0, d);
}

/* What a data source refuses before the first sample, named with its fix
   (payload-data-source.md section 4.4). The source's own bits -- a remainder,
   an empty file -- are dp_wfm_data_create_seq's to refuse at build; this is
   the part a face can decide from the spec alone, without opening stdin. */
static const char *
data_error (const dp_wfm_source_t *src)
{
  if (is_raw_cont (src))
    {
      /* No frame: one bit per data symbol, so the frame's rows have nothing
         to mean here, and each says so rather than being ignored. */
      if (src->data_len)
        return "a continuous dsss source has no frame: its data is one bit "
               "per data symbol, so data_len does not apply";
      if (src->fill.len)
        return "a continuous dsss source has no frame to pad: its data is "
               "one bit per data symbol, so fill does not apply";
      if (src->data.kind == DP_WFM_SEQ_DATA)
        return "data:LEN has no bits of its own: it is the frame's field "
               "that --data fills, not a source or a fill";
      if (!dp_wfm_source_data_is_stream (src) && !src->data.len
          && dp_wfm_data_length_bits (NULL, src->data_from_file) == 0)
        return "--data-from-file: a file that cannot be opened, is empty, "
               "or is not a regular file (a stream is -, stdin)";
      return NULL;
    }
  if (!type_can_frame (src) && src->type != DP_WFM_SYNTH_DSSS
      && src->type != DP_WFM_SYNTH_FRAMES)
    return "a data source fills a frame's payload: use --type "
           "bits/bpsk/qpsk/pn/dsss/ofdm";
  if (src->data.kind == DP_WFM_SEQ_DATA || src->fill.kind == DP_WFM_SEQ_DATA)
    return "data:LEN has no bits of its own: it is the frame's field that "
           "--data fills, not a source or a fill";
  const int stdin_src
      = src->data_from_file && strcmp (src->data_from_file, "-") == 0;
  if (stdin_src && src->fill.len == 0)
    return "stdin is a stream: its last frame, and an idle frame when "
           "--realtime finds nothing yet, need --fill";
  size_t len;
  if (src->frame)
    {
      const int i = dp_wfm_frame_desc_data_field (src->frame, NULL);
      if (i < 0)
        return "a data source fills a data:LEN field, and this carried "
               "--frame has none: add one (the common frame has it)";
      len = src->frame->field[i].seq.len;
      if (src->data_len && src->data_len != len)
        return "--data-len must be 0 or the carried frame's data:LEN";
    }
  else
    {
      len = common_data_len (src);
      if (len == 0)
        return stdin_src ? "stdin has no length to take whole as one "
                           "frame: give --data-len"
                         : "--data-from-file: a file that cannot be opened, "
                           "is empty, or is not a regular file (a stream "
                           "is -, stdin)";
    }
  /* The remainder rule (section 4.4), decided here for every finite source
     whose length is known without reading it. */
  const uint64_t total
      = src->data.len
            ? (uint64_t)src->data.len
            : (stdin_src
                   ? 0u
                   : dp_wfm_data_length_bits (NULL, src->data_from_file));
  if (!stdin_src && total == 0)
    return "--data-from-file: a file that cannot be opened, is empty, or is "
           "not a regular file (a stream is -, stdin)";
  if (total % len && src->fill.len == 0)
    return "the data does not fill its last frame and no --fill is "
           "declared: give one, or a --data-len that divides it";
  return NULL;
}

/* Expand a sequence into a caller-owned array, whatever produced it.
 *
 * The DSSS chip builder takes RAW ARRAYS, not a description: the spreading
 * code and a spread preamble are chips, and chips are outside anything the
 * frame descriptor covers (`dp_wfm_dsss_desc_chips` prepends the preamble
 * AROUND the description). A generated sequence has `bits == NULL`, so
 * handing one to that path reads through a null pointer -- which it did,
 * for a `data_code_gen` arriving from a record, until this existed.
 *
 * Returns a malloc'd array the caller frees, or NULL. `*n` is its length. A
 * LITERAL is returned as a copy rather than borrowed, so one free() covers
 * both cases and the caller needs no branch. Both consumers COPY what they
 * are given (`dp_wfm_synth_set_dsss_cont`'s `code` is documented "copied";
 * `dp_wfm_dsss_desc_chips` reads it during the call), so a temporary is
 * enough.
 */
static uint8_t *
seq_to_chips (const dp_wfm_seq_t *q, size_t *n)
{
  *n = 0;
  if (!q || q->len == 0)
    return NULL;
  /* dp_xmalloc, not malloc: an OOM unwind here is a path no test can reach,
     which is exactly what the allocation-helper rule exists to remove. NULL
     from this function therefore means one thing only -- the sequence is
     unbuildable -- and that IS reachable and tested. */
  uint8_t *buf = dp_xmalloc (q->len);
  if (dp_wfm_seq_bits (q, buf, q->len) != q->len)
    {
      free (buf);
      return NULL;
    }
  *n = q->len;
  return buf;
}

/* The symbol mapping a framed source's bits take.
 *
 * A `bits` source says so with --modulation. The PN-sourced types SAY it in
 * their own name -- a framed --type qpsk is Gray-coded QPSK over the frame,
 * not over the PN stream it would otherwise have emitted -- so asking for a
 * --modulation there would be a second way to spell the type. */
static dp_wfm_bitmod_t
frame_modulation (const dp_wfm_source_t *src)
{
  switch (src->type)
    {
    case DP_WFM_SYNTH_QPSK:
      return DP_WFM_BITMOD_QPSK;
    case DP_WFM_SYNTH_BPSK:
    case DP_WFM_SYNTH_PN:
      return DP_WFM_BITMOD_BPSK;
    default:
      return (dp_wfm_bitmod_t)src->modulation;
    }
}

/* Bits per symbol of a mapping: what the synth's `bit_mod` counts, and what
 * a frame's symbol count divides by. Spelled out per mapping (#2647): the
 * enum's wire values happen to equal the counts today (bpsk 1, qpsk 2), but
 * an enum is an ordering, not a count, and a new mapping appended at 3 need
 * not carry 3 bits. 0 is `none`, the synth's 0/1 line (one bit per
 * symbol); -1 is a value no mapping has, which the synth refuses and the
 * symbol count treats as unknown. */
static int
bitmod_bits_per_symbol (dp_wfm_bitmod_t m)
{
  switch (m)
    {
    case DP_WFM_BITMOD_NONE:
      return 0;
    case DP_WFM_BITMOD_BPSK:
      return 1;
    case DP_WFM_BITMOD_QPSK:
      return 2;
    }
  return -1;
}

/* Can this waveform type carry a frame at all?
 *
 * BITS always could. The PN-sourced types could not, for one reason: their
 * data comes from the synth's own LFSR, which is endless, so there was no
 * length to bound a payload with and #755 refused them outright. A payload
 * LENGTH is exactly what removes that -- once the payload field has a size,
 * a framed --type bpsk is the same descriptor every other source builds
 * (gh-762). CHIRP, TONE, NOISE and SYMBOLS carry no bit stream at all and
 * still cannot. */
static int
type_can_frame (const dp_wfm_source_t *src)
{
  return src->type == DP_WFM_SYNTH_BITS || src->type == DP_WFM_SYNTH_BPSK
         || src->type == DP_WFM_SYNTH_QPSK || src->type == DP_WFM_SYNTH_PN;
}

int
dp_wfm_source_synth_type (const dp_wfm_source_t *src)
{
  /* Exactly the sources dp_wfm_source_attach_frame hands a FRAME to, less
     BITS (already one). A framed bpsk/qpsk/pn transmits the frame, and the
     only synth that plays a bit pattern is a BITS one -- set_bits is a no-op
     on any other -- so a synth created with the source's own type played
     its LFSR and dropped the frame (doppler#1616). The mapping the type
     names still reaches the wire: attach_frame passes frame_modulation(). */
  if (src->type != DP_WFM_SYNTH_BITS && type_can_frame (src)
      && dp_wfm_source_has_frame (src) && (src->frame || has_data (src)))
    return DP_WFM_SYNTH_BITS;
  return src->type;
}

int
dp_wfm_source_attach_frame (dp_wfm_synth_state_t  *syn,
                            const dp_wfm_source_t *src)
{
  /* A data source: each frame is pulled from it, the description assembled
     over its next chunk (dp_wfm_synth_attach_data). */
  if (has_data (src) && type_can_frame (src))
    {
      dp_wfm_frame_desc_t d;
      int                 i = -1;
      /* A spec dp_wfm_source_error passed always has both; a C caller that
         skipped it gets -1 rather than a frame built over nothing. */
      if (source_frame (src, &d) != 0
          || (i = dp_wfm_frame_desc_data_field (&d, NULL)) < 0)
        return -1;
      dp_wfm_data_src_t *ds = dp_wfm_data_create_seq (
          src->data_from_file ? NULL : &src->data, src->data_from_file,
          d.field[i].seq.len, &src->fill, NULL);
      if (!ds)
        return -1;
      dp_wfm_frame_ops_t ops;
      dp_ccsds_tc_frame_ops (&ops, 1);
      return dp_wfm_synth_attach_data (
          syn, &d, &ops, ds, DP_WFM_DATA_UNPACED,
          bitmod_bits_per_symbol (frame_modulation (src)));
    }
  if (!type_can_frame (src) || !src->frame)
    return 0; /* nothing to attach; mirrors dp_wfm_synth_set_bits */

  /* A carried frame of FIXED bits: assembled once and sent once -- the
     synth's cursor stops at its end (doppler#1718 deleted the cycle). The
     CCSDS kernels, because the stages a source may select are CCSDS's
     picks; wfm_frame.c cannot call them, so they arrive as a table, and
     NULL for the inner encoder's state because this is one frame. */
  dp_wfm_frame_desc_t        d = *src->frame;
  dp_wfm_frame_desc_layout_t lay;
  if (dp_wfm_frame_desc_layout (&d, &lay) != 0 || lay.out_bits == 0)
    return -1;
  uint8_t           *bits = dp_xmalloc (lay.out_bits);
  dp_wfm_frame_ops_t ops;
  dp_ccsds_tc_frame_ops (&ops, 1);
  int rc = -1;
  if (dp_wfm_frame_assemble (&d, &ops, bits, lay.out_bits) == lay.out_bits)
    rc = dp_wfm_synth_set_bits (
        syn, bits, lay.out_bits,
        bitmod_bits_per_symbol (frame_modulation (src)));
  free (bits); /* set_bits copies */
  return rc;
}

/* ── the pull: a frame per chunk of a data source ─────────────────────── */

typedef struct
{
  dp_wfm_frame_desc_t  d;
  dp_wfm_frame_ops_t   ops;
  int                  has_ops;
  dp_wfm_data_src_t   *src;
  dp_wfm_data_pacing_t pacing;
  size_t               reps, chunk_bits;
  uint8_t             *chunk;
  /* A dsss burst: the frame is spread after it is assembled, by these
     codes (dp_wfm_dsss_desc_chips_data). `dcode` NULL is a plain frame. */
  uint8_t *acq, *dcode;
  size_t   an, acq_reps, dn;
  /* No frame at all (continuous dsss without a description): the chunk IS
     the bits, copied as drawn -- one data bit per pull. */
  int raw;
  /* A continuous dsss stream, framed or raw: the synth holds the pattern
     dp_wfm_synth_set_dsss_cont() gave it, and pull_park sets no other. */
  int cont;
} data_pull_t;

static void
data_pull_free (void *u)
{
  data_pull_t *p = u;
  dp_wfm_data_destroy (p->src);
  free (p->chunk);
  free (p->acq);
  free (p->dcode);
  free (p);
}

/* One frame: the next chunk under the pacing rule, assembled into `bits`.
   Returns 0, or 1 when the data has ended (an error ends it too: a frame
   that cannot be built is not sent). */
static int
data_pull_refill (void *u, uint8_t *bits, size_t n)
{
  data_pull_t               *p  = u;
  const dp_wfm_data_status_t st = dp_wfm_data_frame (
      p->src, p->pacing, p->reps, p->chunk, p->chunk_bits);
  if (st != DP_WFM_DATA_FRAME && st != DP_WFM_DATA_IDLE)
    return 1;
  if (p->raw)
    {
      memcpy (bits, p->chunk, n);
      return 0;
    }
  const dp_wfm_frame_ops_t *ops = p->has_ops ? &p->ops : NULL;
  const size_t              got
      = p->dcode ? dp_wfm_dsss_desc_chips_data (&p->d, ops, p->chunk, p->acq,
                                                p->an, p->acq_reps, p->dcode,
                                                p->dn, bits, n)
                 : dp_wfm_frame_assemble_data (&p->d, ops, p->chunk, bits, n);
  return got == n ? 0 : 1;
}

/* The pull's state IS its source's: the chunk is scratch, rewritten before
   each frame is assembled from it, and the description, the codes and the
   pacing are config. So the synth nests the source's own blob, and a
   source that refuses (a pipe) refuses the synth's. */
static size_t
data_pull_state_bytes (const void *u)
{
  return dp_wfm_data_state_bytes (((const data_pull_t *)u)->src);
}

static void
data_pull_get_state (const void *u, void *blob)
{
  dp_wfm_data_get_state (((const data_pull_t *)u)->src, blob);
}

static int
data_pull_set_state (void *u, const void *blob)
{
  return dp_wfm_data_set_state (((data_pull_t *)u)->src, blob);
}

static const char *
data_pull_refusal (const void *u)
{
  return dp_wfm_data_state_refusal (((const data_pull_t *)u)->src);
}

static const dp_wfm_synth_refill_state_t data_pull_state
    = { data_pull_state_bytes, data_pull_get_state, data_pull_set_state,
        data_pull_refusal };

/* A pull over description `d`, owning `src` from here, success or not:
   NULL (and `src` destroyed) when `d` has no data:LEN field to fill. */
static data_pull_t *
pull_new (const dp_wfm_frame_desc_t *d, const dp_wfm_frame_ops_t *ops,
          dp_wfm_data_src_t *src, dp_wfm_data_pacing_t pacing)
{
  data_pull_t *p = dp_xcalloc (1, sizeof *p);
  p->src         = src;
  dp_wfm_frame_desc_layout_t l;
  int                        at = -1;
  if (d && dp_wfm_frame_desc_layout (d, &l) == 0)
    at = dp_wfm_frame_desc_data_field (d, NULL);
  if (!src || at < 0 || l.out_bits == 0)
    {
      data_pull_free (p);
      return NULL;
    }
  p->d          = *d;
  p->has_ops    = ops != NULL;
  p->ops        = ops ? *ops : (dp_wfm_frame_ops_t){ 0 };
  p->pacing     = pacing;
  p->reps       = d->field[at].reps ? d->field[at].reps : 1u;
  p->chunk_bits = l.field_bits[at];
  p->chunk      = dp_xcalloc (p->chunk_bits, 1);
  /* The pull is lazy -- no frame is assembled until its first bit is due --
     so a description that cannot assemble (a field that cannot be built, a
     stage with no kernel) is found HERE, over a zero chunk, and refuses the
     build. Found at the first bit, it would end the data in silence: a
     refusal nobody is told about. */
  uint8_t     *dry = dp_xmalloc (l.out_bits);
  const size_t got
      = dp_wfm_frame_assemble_data (d, ops, p->chunk, dry, l.out_bits);
  free (dry);
  if (got != l.out_bits)
    {
      data_pull_free (p);
      return NULL;
    }
  return p;
}

/* Hand `p` to the synth as its refill, the pattern `n` long -- a frame's
   bits, or a burst's chips -- and PARK the cursor at its end.

   NOTHING is drawn here, not even the first frame: the cursor is parked at
   the frame boundary, so frame 1 is pulled at the first bit, like every
   frame after it. That is what lets a composer build a source just to
   validate it, and Plan or a repeat build it again, without reading a byte
   of stdin (payload-data-source.md, D-c). The pattern set here is a
   placeholder of the frame's length, never sent. */
static int
pull_park (dp_wfm_synth_state_t *syn, data_pull_t *p, size_t n, int modulation)
{
  uint8_t *blank = dp_xcalloc (n, 1);
  /* A continuous stream's placeholder is the payload
     dp_wfm_synth_set_dsss_cont() already installed; a frame's or a burst's
     is set here. */
  const int rc = p->cont ? 0
                 : p->dcode
                     ? dp_wfm_synth_set_dsss_chips (syn, blank, n)
                     : dp_wfm_synth_set_bits (syn, blank, n, modulation);
  free (blank);
  /* Only a bits synth is fed FRAMES (set_bits is a no-op on any other, so
     the type is checked here, where every kind of pull parks); a dsss
     pull is checked by set_refill, which takes a dsss synth. */
  if (rc != 0 || (!p->dcode && !p->cont && syn->wtype != DP_WFM_SYNTH_BITS)
      || dp_wfm_synth_set_refill (syn, data_pull_refill, p, data_pull_free)
             != 0)
    {
      data_pull_free (p);
      return -1;
    }
  (void)dp_wfm_synth_set_refill_state (syn, &data_pull_state);
  syn->bit_idx = syn->n_bits;
  return 0;
}

/* A continuous stream that carries a description: its data symbols are the
   frame's bits, frame after frame, each drawn over the next chunk of the
   data source when its first bit is due. With no data source the frame is
   fixed bits, sent once, as on every other type. */
static int
attach_cont_frame (dp_wfm_synth_state_t *syn, const dp_wfm_source_t *src,
                   const uint8_t *code, size_t code_len, double cps)
{
  const dp_wfm_frame_desc_t *d = src->frame;
  dp_wfm_frame_desc_layout_t l;
  if (dp_wfm_frame_desc_layout (d, &l) != 0 || l.out_bits == 0)
    return -1;
  dp_wfm_frame_ops_t ops;
  dp_ccsds_tc_frame_ops (&ops, 1);
  const int drawn = has_data (src);
  uint8_t  *bits  = dp_xcalloc (l.out_bits, 1);
  int       rc    = 0;
  if (!drawn
      && dp_wfm_frame_assemble (d, &ops, bits, l.out_bits) != l.out_bits)
    rc = -1;
  /* With a data source these bits are a placeholder of the frame's length,
     never sent: pull_park leaves the cursor at its end. */
  if (rc == 0)
    rc = dp_wfm_synth_set_dsss_cont (syn, code, code_len, cps,
                                     DP_WFM_DSSS_DATA_BITS, bits, l.out_bits);
  free (bits);
  if (rc != 0 || !drawn)
    return rc;
  const int i = dp_wfm_frame_desc_data_field (d, NULL);
  if (i < 0)
    return -1;
  data_pull_t *p = pull_new (
      d, &ops,
      dp_wfm_data_create_seq (src->data_from_file ? NULL : &src->data,
                              src->data_from_file, d->field[i].seq.len,
                              &src->fill, NULL),
      DP_WFM_DATA_UNPACED);
  if (!p)
    return -1;
  p->cont = 1;
  return pull_park (syn, p, l.out_bits, 0);
}

int
dp_wfm_source_attach_dsss (dp_wfm_synth_state_t  *syn,
                           const dp_wfm_source_t *src, double fs)
{
  if (src->type != DP_WFM_SYNTH_DSSS)
    return 0; /* no-op, mirrors dp_wfm_synth_set_dsss_chips */
  if (src->symbol_rate > 0.0)
    {
      /* The per-frame code-only window rides on either data path below; its
         order against dp_wfm_synth_set_dsss_cont does not matter. A window
         breaking its rule is refused by dp_wfm_source_error first. */
      if (dp_wfm_synth_set_dsss_window (syn, src->code_only_symbols,
                                        src->frame_symbols)
          != 0)
        return -1;
      /* Continuous async: the data clock is independent of the code. sps is
         samples-per-CHIP for dsss, so chip_rate = fs/sps and chips/symbol =
         chip_rate/symbol_rate (non-integer — the asynchronicity). Data comes
         from a data source when one is given, else the seeded PN a receiver
         can regenerate, or nothing at all with --code-only. */
      const double cps  = dp_wfm_source_dsss_cps (src, fs);
      size_t       dn   = 0;
      uint8_t     *dchp = seq_to_chips (&src->data_code, &dn);
      if (!dchp)
        return -1;
      if (src->frame)
        {
          const int rc = attach_cont_frame (syn, src, dchp, dn, cps);
          free (dchp);
          return rc;
        }
      if (has_data (src))
        {
          /* A data source (doppler#1719): no frame, so one bit per pull,
             one per data symbol -- a pull size of one needs no fill, and a
             finite source ends exactly at its last bit. */
          static const uint8_t one[1] = { 0 };
          const int            rc     = dp_wfm_synth_set_dsss_cont (
              syn, dchp, dn, cps, DP_WFM_DSSS_DATA_BITS, one, 1);
          free (dchp);
          dp_wfm_data_src_t *ds = dp_wfm_data_create_seq (
              src->data_from_file ? NULL : &src->data, src->data_from_file, 1,
              NULL, NULL);
          if (rc != 0 || !ds)
            {
              dp_wfm_data_destroy (ds);
              return -1;
            }
          data_pull_t *p = dp_xcalloc (1, sizeof *p);
          p->src         = ds;
          p->pacing      = DP_WFM_DATA_UNPACED;
          p->reps        = 1;
          p->chunk_bits  = 1;
          p->chunk       = dp_xmalloc (1);
          p->raw         = 1;
          p->cont        = 1;
          return pull_park (syn, p, 1, 0);
        }
      const int mode = src->dsss_code_only ? DP_WFM_DSSS_DATA_NONE
                                           : DP_WFM_DSSS_DATA_PRBS;
      const int rc
          = dp_wfm_synth_set_dsss_cont (syn, dchp, dn, cps, mode, NULL, 0);
      free (dchp);
      return rc;
    }
  /* A BURST is a frame that is spread. The frame comes from the same
     description every other source is built from -- so a coding stage in a
     carried description reaches a DSSS burst by existing, instead of being
     read from the scene and then silently dropped (doppler#1017). */
  dp_wfm_frame_desc_t d;
  if (source_frame (src, &d) != 0)
    return -1;
  const size_t n = dp_wfm_dsss_desc_nchips (&d, src->acq_code.len,
                                            src->acq_reps, src->data_code.len);
  if (n == 0)
    return -1; /* frame bits with no data code, or an empty burst */
  uint8_t *chips = malloc (n);
  if (!chips)
    return -1;
  dp_wfm_frame_ops_t ops;
  dp_ccsds_tc_frame_ops (&ops, 1);
  /* Both codes are chips, so both are expanded here rather than in the
     description -- see seq_to_chips above for why they cannot come from it. */
  size_t   an = 0, dn = 0;
  uint8_t *achp = seq_to_chips (&src->acq_code, &an);
  uint8_t *dchp = seq_to_chips (&src->data_code, &dn);
  if ((src->acq_code.len && !achp) || (src->data_code.len && !dchp))
    {
      free (achp);
      free (dchp);
      free (chips);
      return -1;
    }
  /* A data source: one burst per chunk, assembled and spread when it is
     due, in place of the one burst assembled below and cycled. The pull
     owns the codes from here. */
  if (has_data (src))
    {
      free (chips);
      const int    i = dp_wfm_frame_desc_data_field (&d, NULL);
      data_pull_t *p = NULL;
      if (i >= 0)
        p = pull_new (
            &d, &ops,
            dp_wfm_data_create_seq (src->data_from_file ? NULL : &src->data,
                                    src->data_from_file, d.field[i].seq.len,
                                    &src->fill, NULL),
            DP_WFM_DATA_UNPACED);
      if (!p)
        {
          free (achp);
          free (dchp);
          return -1;
        }
      p->acq      = achp;
      p->an       = an;
      p->acq_reps = src->acq_reps;
      p->dcode    = dchp;
      p->dn       = dn;
      return pull_park (syn, p, n, 1);
    }
  const size_t got = dp_wfm_dsss_desc_chips (&d, &ops, achp, an, src->acq_reps,
                                             dchp, dn, chips, n);
  free (achp);
  free (dchp);
  if (got != n)
    {
      /* A stage the description names and nothing can run, or a geometry the
         stage refuses (RS wants exactly 223*depth octets). Refuse the burst;
         a waveform missing a stage its caller asked for decodes against
         itself and syncs to nothing. */
      free (chips);
      return -1;
    }
  const int rc = dp_wfm_synth_set_dsss_chips (syn, chips, n);
  free (chips);
  return rc;
}

size_t
dp_wfm_source_dsss_nchips (const dp_wfm_source_t *src)
{
  dp_wfm_frame_desc_t d;
  if (!src || src->type != DP_WFM_SYNTH_DSSS || src->symbol_rate > 0.0
      || source_frame (src, &d) != 0)
    return 0;
  return dp_wfm_dsss_desc_nchips (&d, src->acq_code.len, src->acq_reps,
                                  src->data_code.len);
}

dp_wfm_synth_state_t *
dp_wfm_source_to_synth (const dp_wfm_source_t *given, double fs)
{
  /* An ofdm source's zero-config defaults, and the rate it renders at, on
     a copy: everything below builds what the source means. */
  dp_wfm_source_t resolved;
  if (dp_wfm_source_ofdm_defaults (given, fs, &resolved, &fs))
    return NULL;
  const dp_wfm_source_t *src = &resolved;
  /* A "symbols" waveform needs a constellation stream. */
  if (src->type == DP_WFM_SYNTH_SYMBOLS && (!src->symbols || !src->n_symbols))
    return NULL;
  /* A frame this waveform type cannot carry, a dsss source missing a code,
     a continuous one below a chip per symbol at this fs. Refusing is the
     whole point: these fields used to be accepted and dropped, so the caller
     got an unframed waveform and no way to find out. Asked through the one
     validator, so Synth.steps() raises the sentence every face gives. */
  if (dp_wfm_source_to_synth_error (src, fs) != NULL)
    return NULL;
  /* A "dsss" BURST needs valid frame geometry, checked through the ONE
     compiler the render uses, so a carried frame and its stages are what is
     validated -- not a four-field sum the render never reads
     (doppler#1593). */
  if (src->type == DP_WFM_SYNTH_DSSS && src->symbol_rate <= 0.0
      && dp_wfm_source_dsss_nchips (src) == 0)
    return NULL;
  /* A sweeping chirp needs its span, and standalone there is no segment to
     lend one. It used to lock to the length of the first read, so step(),
     steps(N) and steps(64) x 16 were three different waveforms from one
     configuration (#1115). A flat chirp (f_end == freq) is a tone and has no
     slope to lose. */
  if (src->type == DP_WFM_SYNTH_CHIRP && src->span == 0
      && src->f_end != src->freq)
    return NULL;

  /* Refer a dsss data-symbol Es/N0 to fs before create (the SSOT helper the
     composer also uses, so both faces agree to the bit). */
  int    snr_mode = 0;
  double snr_c    = dp_wfm_source_create_snr (src, fs, src->snr, &snr_mode);
  dp_wfm_synth_state_t *eng = dp_wfm_synth_create (
      dp_wfm_source_synth_type (src), fs, src->freq, snr_c, snr_mode,
      src->seed, src->sps, src->pn_length, src->pn_poly, src->lfsr,
      src->f_end);
  if (!eng)
    return NULL;
  dp_wfm_synth_set_chirp_span (eng, src->span); /* no-op for non-chirp */

  if (dp_wfm_source_attach_frame (eng, src) != 0)
    {
      dp_wfm_synth_destroy (eng);
      return NULL;
    }

  if (src->type == DP_WFM_SYNTH_SYMBOLS && src->symbols && src->n_symbols)
    dp_wfm_synth_set_symbols (eng, src->symbols, src->n_symbols);

  if (dp_wfm_source_attach_dsss (eng, src, fs) != 0)
    {
      dp_wfm_synth_destroy (eng);
      return NULL;
    }

  if (dp_wfm_source_attach_ofdm (eng, src, fs, src->seed) != 0)
    {
      dp_wfm_synth_destroy (eng);
      return NULL;
    }

  if (src->pulse == WFM_PULSE_RRC
      && (src->type == DP_WFM_SYNTH_PN || src->type == DP_WFM_SYNTH_BPSK
          || src->type == DP_WFM_SYNTH_QPSK || src->type == DP_WFM_SYNTH_BITS
          || src->type == DP_WFM_SYNTH_SYMBOLS
          || src->type == DP_WFM_SYNTH_DSSS))
    {
      int    ntaps = dp_wfm_rrc_ntaps (src->sps, src->rrc_span);
      float *taps  = dp_mallocn ((size_t)ntaps, sizeof *taps);
      if (taps)
        {
          dp_wfm_rrc_taps (src->rrc_beta, src->sps, src->rrc_span, taps);
          dp_wfm_synth_set_rrc (eng, taps, ntaps);
          free (taps); /* set_rrc copies the taps */
        }
    }
  return eng;
}

int
dp_wfm_synth_attach_data (dp_wfm_synth_state_t      *syn,
                          const dp_wfm_frame_desc_t *d,
                          const dp_wfm_frame_ops_t  *ops,
                          dp_wfm_data_src_t *src, dp_wfm_data_pacing_t pacing,
                          int modulation)
{
  data_pull_t *p = pull_new (d, ops, src, pacing);
  if (!p)
    return -1;
  dp_wfm_frame_desc_layout_t l;
  (void)dp_wfm_frame_desc_layout (d, &l); /* pull_new has checked it */
  return pull_park (syn, p, l.out_bits, modulation);
}

/* ── the ofdm type: 802.11 PPDUs, one per frame of the data source ────────

   The bridge installs a frame callback (dp_wfm_synth_attach_frames) that
   builds a PPDU through the `wlan` object from the frame's bits, and nests
   the callback's configuration as its state triplet's reject keys. Design:
   docs/design/wlan.md, section 5. The 802.11 numbers arrive from
   wlan_core.h's tables; nothing of the standard is written here. */

/* One octet is eight bits of the frame, the first bit its MOST significant:
   the order every byte-to-bit unpacking here uses (a data file's bytes, a
   hex Field), so a file of PSDU octets, or `--data 0x08...`, is those octets.
   The PHY's own least-significant-first order on the air is wlan's. */

/* The names tables (wfm_names.h) are indexed by these values: the order is
   the contract, held here for the two C enums and in test_wfm_ofdm_bridge.c
   for each name against its value. */
_Static_assert (DP_WLAN_CODE_1_2 == 0 && DP_WLAN_CODE_2_3 == 1
                    && DP_WLAN_CODE_3_4 == 2 && DP_WLAN_CODE_5_6 == 3,
                "DP_OFDM_CODE_RATE_NAMES is indexed by dp_wlan_code_t");
_Static_assert (DP_WLAN_MAC_NONE == 0 && DP_WLAN_MAC_FCS == 1
                    && DP_WLAN_MAC_DATA == 2 && DP_WLAN_MAC_AUTO == 3,
                "DP_OFDM_MAC_NAMES is indexed by dp_wlan_mac_t");
_Static_assert (DP_WLAN_CODE_AUTO == 4 && DP_WLAN_CONSTELLATION_AUTO == 4,
                "auto is the last name in DP_OFDM_CODE_RATE_NAMES and the "
                "fifth in DP_OFDM_CONSTELLATION_NAMES");

/* ofdm_standard's values: auto 0, then dp_cellular's standards plus one. */
#define WFOFDM_STD_AUTO 0
#define WFOFDM_STD_LTE (DP_CELLULAR_LTE + 1)
#define WFOFDM_STD_NR (DP_CELLULAR_NR + 1)
_Static_assert (WFOFDM_STD_LTE == 1 && WFOFDM_STD_NR == 2,
                "DP_OFDM_STANDARD_NAMES is auto, lte, nr");
/* DP_OFDM_CONSTELLATION_NAMES' qam256, appended after auto. */
#define WFOFDM_QAM256 (DP_WLAN_CONSTELLATION_AUTO + 1)
/* The sentence for a constellation 802.11 does not build, qam256 above
   all: given alone it speaks before the half-pair rule, since no code rate
   would make it buildable. */
#define WFOFDM_NOT_80211_WHY                                                  \
  "constellation is one of bpsk, qpsk, qam16 or qam64 for 802.11 "            \
  "(qam256 is lte's and nr's)"

/* A data frame's longest header: 24 octets, or 30 with the fourth address. */
#define WFOFDM_HDR_MAX 30u

/* The octets of `n_oct * 8` bits, the first bit of each eight the most
   significant. */
static void
wfofdm_pack (const uint8_t *bits, size_t n_oct, uint8_t *out)
{
  for (size_t k = 0; k < n_oct; k++)
    out[k] = (uint8_t)dp_bin_to_int (bits + 8u * k, 8u, DP_BITORDER_BIG);
}

typedef struct
{
  int      constellation; /* wlan's index: 0 BPSK ... 3 64-QAM */
  int      code_rate;     /* wlan's index: 0 1/2 ... 3 5/6 */
  unsigned oversample;    /* M = fs / bandwidth */
  size_t   n_bits;        /* data_len: the frame's bits */
  size_t   psdu_len;      /* octets, the FCS included */
  size_t   window;        /* samples at fs: dp_wfm_source_window's count */
  size_t   n_sym, ppdu_len, n_out;
} wfofdm_geom_t;

/* The rate pair of two indexes, which dp_wlan_n_bpsc has already vouched
   for. */
static dp_wlan_rate_t
wfofdm_rate (int c, int r)
{
  return (dp_wlan_rate_t){ dp_wlan_n_bpsc (c), (dp_wlan_code_t)r };
}

/* The (constellation, code rate) a source renders: the resolver's pair
   (wlan N through Table 17-6, or the default's), then an index outside the
   four a face offers (a C or Python source can give one) refused in the
   field's own words. */
static const char *wfofdm_resolve_pair (const dp_wfm_source_t *src, int *c,
                                        int *r);

static const char *
wfofdm_pair (const dp_wfm_source_t *src, int *c, int *r)
{
  const char *why = wfofdm_resolve_pair (src, c, r);
  if (why)
    return why;
  if (!dp_wlan_n_bpsc (*c))
    return WFOFDM_NOT_80211_WHY;
  if (*r < 0 || *r > 3)
    return "code_rate is one of 1/2, 2/3, 3/4 or 5/6";
  return NULL;
}

/* The pair a source's rate fields name, by the one resolver both faces
   call (dp_wlan_rate_resolve): wlan N is the mbps, the two fields the pair.
   Leaves *c, *r as stored on a refusal. */
static const char *
wfofdm_resolve_pair (const dp_wfm_source_t *src, int *c, int *r)
{
  *c = src->constellation;
  *r = src->code_rate;
  if (*c == WFOFDM_QAM256)
    return WFOFDM_NOT_80211_WHY;
  /* a negative wlan is no row of the table either, so the resolver
     refuses it in its own words */
  return dp_wlan_rate_resolve (dp_wlan_tables_standard (), c, r,
                               src->wlan < 0 ? UINT_MAX : (unsigned)src->wlan);
}

/* ---- lte and nr: a radio frame of dp_cellular's carrier ----------------

   An ofdm source with a standard is a Downlink's radio frame per data frame
   (docs/design/cellular.md, section 6). The standard's numbers are
   cellular's: bandwidth picks n_rb from its table, fs gives n_fft, and
   dp_cellular_create() refuses what it does not build, in its own words.
   Nothing here restates a layout rule. */

static int
wfcell_is (const dp_wfm_source_t *src)
{
  return src->type == DP_WFM_SYNTH_FRAMES && src->standard != WFOFDM_STD_AUTO;
}

/* The DP_CELLULAR_* constellation of an ofdm_constellation index, auto being
   the Downlink's own default, 64-QAM; -1 for bpsk or no value. */
static int
wfcell_constellation (int c)
{
  switch (c)
    {
    case 1: /* qpsk */
      return DP_CELLULAR_QPSK;
    case 2: /* qam16 */
      return DP_CELLULAR_QAM16;
    case 3: /* qam64 */
    case DP_WLAN_CONSTELLATION_AUTO:
      return DP_CELLULAR_QAM64;
    case WFOFDM_QAM256:
      return DP_CELLULAR_QAM256;
    default:
      return -1;
    }
}

/* The read-back of an lte or nr constellation: auto is 64-QAM's index. */
static int
wfcell_read_constellation (const dp_wfm_source_t *src)
{
  return src->constellation == DP_WLAN_CONSTELLATION_AUTO ? 3
                                                          : src->constellation;
}

/* The resource blocks the source's bandwidth names, 0 when the table has
   none (or the standard is no value). */
static uint32_t
wfcell_n_rb (const dp_wfm_source_t *src)
{
  if (src->standard != WFOFDM_STD_LTE && src->standard != WFOFDM_STD_NR)
    return 0u;
  return dp_cellular_n_rb_for_bandwidth (src->standard - 1,
                                         dp_wfm_source_bandwidth (src));
}

/* The Downlink the source names at n_fft and window (n_fft 0: the
   standard's default), or NULL with *why. */
static dp_cellular_state_t *
wfcell_create (const dp_wfm_source_t *src, uint32_t n_fft, uint32_t window,
               const char **why)
{
  const char *bad = NULL;
  if (src->standard != WFOFDM_STD_LTE && src->standard != WFOFDM_STD_NR)
    bad = "standard is auto, lte or nr";
  else if (src->bandwidth < 0.0)
    bad = "bandwidth is a channel bandwidth in Hz, not negative";
  else if (!wfcell_n_rb (src))
    bad = src->standard == WFOFDM_STD_LTE
              ? "bandwidth is 1.4e6, 3e6, 5e6, 10e6, 15e6 or 20e6 Hz for "
                "lte (TS 36.101 Table 5.6-1)"
              : "bandwidth is 5e6, 7e6, 10e6 or a multiple of 5e6 to 50e6 "
                "Hz for nr (the 15 kHz row of TS 38.101-1 Table 5.3.2-1; "
                "3 MHz's 15 resource blocks cannot hold the SS/PBCH block)";
  else if (wfcell_constellation (src->constellation) < 0)
    bad = "constellation is qpsk, qam16, qam64 or qam256 for lte and nr "
          "(bpsk is 802.11's)";
  if (bad)
    {
      *why = bad;
      return NULL;
    }
  /* A negative cell_id or control_symbols is out of range as a uint32_t
     too, so dp_cellular_create refuses it in its own words. */
  return dp_cellular_create (src->standard - 1, wfcell_n_rb (src),
                             (uint32_t)src->cell_id,
                             wfcell_constellation (src->constellation), n_fft,
                             (uint32_t)src->control_symbols, window, why);
}

/* data_bits of the source's radio frame, 0 when it does not build. */
static size_t
wfcell_data_bits (const dp_wfm_source_t *src)
{
  const char          *why = NULL;
  dp_cellular_state_t *d   = wfcell_create (src, 0u, 0u, &why);
  const size_t         n   = d ? d->data_bits : 0u;
  dp_cellular_destroy (d);
  return n;
}

/* The default fs of an lte or nr source, n_fft's default times 15 kHz
   (TS 36.211 6.2.3; TS 38.211 Table 4.2-1, mu = 0); 0 when its bandwidth
   names no carrier. */
static double
wfcell_default_fs (const dp_wfm_source_t *src)
{
  const uint32_t n_rb = wfcell_n_rb (src);
  return n_rb ? 15e3
                    * (double)dp_cellular_n_fft_default (src->standard - 1,
                                                         n_rb)
              : 0.0;
}

/* n_fft = fs / 15 kHz (the subcarrier spacing, as above), which must be
   whole; dp_cellular_create rules on the value. */
static const char *
wfcell_n_fft (double fs, uint32_t *n_fft)
{
  const double m = dp_wfm_whole_multiple (fs, 15e3);
  if (m == 0.0 || m > (double)DP_OFDM_N_FFT_MAX)
    return "fs is n_fft * 15 kHz for lte and nr, n_fft a multiple of 128 "
           "that holds the occupied subcarriers: 1.92e6 Hz a step of 128";
  *n_fft = (uint32_t)m;
  return NULL;
}

/* The Downlink an lte or nr source renders with at fs, or NULL with *why:
   the rules that need a rate. */
static dp_cellular_state_t *
wfcell_at_fs (const dp_wfm_source_t *src, double fs, const char **why)
{
  uint32_t    n_fft;
  const char *bad = wfcell_n_fft (fs, &n_fft);
  if (!bad && dp_wfm_source_window (src, fs) > UINT32_MAX)
    bad = "window is no longer than the shorter prefix, 144 n_fft / 2048";
  if (bad)
    {
      *why = bad;
      return NULL;
    }
  dp_cellular_state_t *d = wfcell_create (
      src, n_fft, (uint32_t)dp_wfm_source_window (src, fs), why);
  if (d && d->frame_len + d->window > DP_WFM_SYNTH_FRAME_MAX)
    {
      dp_cellular_destroy (d);
      *why = "a radio frame and its window are at most 2^24 samples";
      return NULL;
    }
  return d;
}

const char *
dp_wfm_source_ofdm_defaults (const dp_wfm_source_t *src, double fs,
                             dp_wfm_source_t *out, double *fs_out)
{
  *out = *src;
  if (fs_out)
    *fs_out = fs;
  if (src->type != DP_WFM_SYNTH_FRAMES)
    return NULL;
  if (wfcell_is (src))
    {
      /* the constellation resolved; one radio frame of data, and of the
         PN15 m-sequence when no source is given (data_len is the frame's,
         never another). A frame can hold more bits than a Field may
         (DP_WFM_FIELD_MAX_BITS), so the data is at most one period and the
         fill is that period: tiled from its first bit, it continues the
         sequence, and a record of the source reads back within bounds. */
      const char          *bad = NULL;
      dp_cellular_state_t *d   = wfcell_create (src, 0u, 0u, &bad);
      if (!d)
        return bad;
      out->constellation   = wfcell_read_constellation (src);
      out->control_symbols = (int)d->control_symbols;
      /* code_rate 1/2 and mac none are 0, which cellular_source_error
         reads as not given: they resolve to auto, which a record omits */
      if (out->code_rate == DP_WLAN_CODE_1_2)
        out->code_rate = DP_WLAN_CODE_AUTO;
      if (out->mac == DP_WLAN_MAC_NONE)
        out->mac = DP_WLAN_MAC_AUTO;
      if (!src->data_len)
        out->data_len = d->data_bits;
      if (!has_data (src))
        {
          /* PN15's period, 2^15 - 1: a degree-15 m-sequence's, derived */
          const size_t period = 32767u;
          out->data
              = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_PN,
                                .len  = d->data_bits < period ? d->data_bits
                                                              : period,
                                .reg_bits = 15u };
          if (d->data_bits > period)
            out->fill = (dp_wfm_seq_t){ .kind     = DP_WFM_SEQ_PN,
                                        .len      = period,
                                        .reg_bits = 15u };
        }
      dp_cellular_destroy (d);
      if (fs_out)
        *fs_out = dp_wfm_source_fs (src, fs);
      return NULL;
    }
  int         c, r;
  const char *why = wfofdm_resolve_pair (src, &c, &r);
  if (why)
    return why;
  /* A wlan source keeps its pair unset: wlan is its one spelling. */
  if (!src->wlan)
    {
      out->constellation = c;
      out->code_rate     = r;
    }
  out->mac = (int)dp_wlan_mac_resolve (src->mac);
  if (!has_data (src))
    out->data = (dp_wfm_seq_t){ .kind     = DP_WFM_SEQ_PN,
                                .len      = 768u,
                                .reg_bits = 15u };
  if (fs_out)
    *fs_out = dp_wfm_source_fs (src, fs);
  return NULL;
}

/* The default fs, 1.0, is read as unset. It is a whole multiple of no
   bandwidth ofdm takes (20e6, 10e6, 5e6, or a cellular carrier's), so no
   source could render at it and none reads differently.
   test_wfm_ofdm_bridge.c's test_no_bandwidth_makes_the_default_fs_legal
   asks the validator that, for every bandwidth that would make it legal: a
   new bandwidth that made one legal turns it red. The rate needs no pair,
   so a live half pair reads its rate too. */
double
dp_wfm_source_fs (const dp_wfm_source_t *src, double fs)
{
  if (src->type == DP_WFM_SYNTH_FRAMES && fs == DP_WFM_SEGMENT_FS_DEFAULT)
    {
      /* lte and nr: n_fft's default times 15 kHz, a multiple of 1.92e6, so
         neither default is ever one; a bandwidth with no carrier leaves fs
         as given, for the bandwidth's own refusal */
      if (wfcell_is (src))
        {
          const double d = wfcell_default_fs (src);
          return d > 0.0 ? d : fs;
        }
      return dp_wfm_source_bandwidth (src);
    }
  return fs;
}

/* The pair an ofdm source reads back as: the resolved one, or, for a pair
   that does not resolve (a C struct's half pair or bad index; a live
   object's setters keep its pair whole), each half as stored when it is a
   value, and the default pair's half where it is auto or no value. So a
   read agrees with every write, `auto` is never read, and a half pair
   reads as the setters would leave it (the other half at the value read). The
   source is refused naming why when it builds; a pair Table 17-6 lacks, as
   (qam16, 5/6), reads as written and is refused with "no SIGNAL RATE bits", as
   a whole pair it lacks is. */
static void
wfofdm_read_pair (const dp_wfm_source_t *src, int *c, int *r)
{
  /* the resolver returns a given pair unchecked (params_why ranges it), so
     the range is held here on every path, the resolved one too */
  if (wfofdm_resolve_pair (src, c, r))
    {
      *c = src->constellation;
      *r = src->code_rate;
    }
  int dc = DP_WLAN_CONSTELLATION_AUTO, dr = DP_WLAN_CODE_AUTO;
  (void)dp_wlan_rate_resolve (dp_wlan_tables_standard (), &dc, &dr, 0u);
  if (!dp_wlan_n_bpsc (*c))
    *c = dc;
  /* a code is valid when wlan's own predicate says so (dp_wlan_rate_ok
     reads the one list of codes), never by its place beside auto */
  const dp_wlan_rate_t pr = { dp_wlan_n_bpsc (*c), (dp_wlan_code_t)*r };
  if (!dp_wlan_rate_ok (&pr))
    *r = dr;
}

/* Another type has no constellation, code rate or MAC: it reads back what
   was given, auto unless set, rather than claim an ofdm source's. */
int
dp_wfm_source_constellation (const dp_wfm_source_t *src, double fs)
{
  (void)fs;
  if (src->type != DP_WFM_SYNTH_FRAMES)
    return src->constellation;
  if (wfcell_is (src))
    return wfcell_read_constellation (src);
  int c, r;
  wfofdm_read_pair (src, &c, &r);
  return c;
}

int
dp_wfm_source_control_symbols (const dp_wfm_source_t *src, double fs)
{
  (void)fs;
  /* an lte or nr source's 0 is the standard's control region; any other
     value, and any other source, reads back as given */
  if (!wfcell_is (src) || src->control_symbols != 0
      || (src->standard != WFOFDM_STD_LTE && src->standard != WFOFDM_STD_NR))
    return src->control_symbols;
  return (int)dp_cellular_control_symbols_default (src->standard - 1);
}

int
dp_wfm_source_code_rate (const dp_wfm_source_t *src, double fs)
{
  (void)fs;
  /* an lte or nr source has no code: it reads back what was given */
  if (src->type != DP_WFM_SYNTH_FRAMES || wfcell_is (src))
    return src->code_rate;
  int c, r;
  wfofdm_read_pair (src, &c, &r);
  return r;
}

/* The two refusals of a second spelling, worded as a pair: wlan beside a
   given half, and a half beside wlan. */
#define WFOFDM_HALF_BESIDE_WLAN                                               \
  "the rate is set by wlan: set wlan to 0 before setting constellation or "   \
  "code_rate"
#define WFOFDM_WLAN_BESIDE_HALF                                               \
  "the rate is set by constellation and code_rate: set either to auto "       \
  "(which returns the pair to auto) before setting wlan"

/* The one rule every write of a source keeps: an ofdm source it leaves
   names its rate as the build reads it, so no write leaves a source that
   reads as a valid pair and is refused when it builds (docs/design/wlan.md,
   "A live object's pair stays whole"). Another type has no rate, so any
   value is written. `beside` is a setter's own sentence for wlan beside a
   given half; NULL leaves that to the resolver's sentence. Then the build's
   own resolver: half a pair, or a wlan no row of Table 17-6 names; and wlan
   at a bandwidth other than 20 MHz, which reads only these fields. A given
   pair the table lacks reads as written, not as a valid pair, so it stays
   the build's to refuse ("no SIGNAL RATE bits"). */
static const char *
wfofdm_rate_why (const dp_wfm_source_t *src, const char *beside)
{
  /* an lte or nr source has no rate pair: its fields are refused, if at
     all, when it builds */
  if (src->type != DP_WFM_SYNTH_FRAMES || wfcell_is (src))
    return NULL;
  if (beside && src->wlan != 0
      && (src->constellation != DP_WLAN_CONSTELLATION_AUTO
          || src->code_rate != DP_WLAN_CODE_AUTO))
    return beside;
  int         c, r;
  const char *why = wfofdm_resolve_pair (src, &c, &r);
  if (why)
    return why;
  if (src->wlan && dp_wfm_source_bandwidth (src) != 20e6)
    return "wlan is the data rate at 20 MHz, and a bandwidth other than "
           "20 MHz carries a different rate for the same pair: give "
           "constellation and code_rate with that bandwidth, or drop wlan";
  return NULL;
}

const char *
dp_wfm_source_rate_why (const dp_wfm_source_t *src)
{
  return wfofdm_rate_why (src, NULL);
}

/* Store `next` in `src` only if it keeps the rule, so a refused write
   leaves the source as it was. */
static const char *
wfofdm_commit (dp_wfm_source_t *src, const dp_wfm_source_t *next,
               const char *beside)
{
  const char *why = wfofdm_rate_why (next, beside);
  if (!why)
    *src = *next;
  return why;
}

/* One half of an ofdm source's pair, written so the pair stays whole:
   `is_c` picks constellation, else code_rate. The sibling is fixed at the
   value it read before the write. */
static const char *
wfofdm_set_half (dp_wfm_source_t *src, int is_c, int v)
{
  dp_wfm_source_t next  = *src;
  int            *mine  = is_c ? &next.constellation : &next.code_rate;
  int            *other = is_c ? &next.code_rate : &next.constellation;
  const int mine_au  = is_c ? DP_WLAN_CONSTELLATION_AUTO : DP_WLAN_CODE_AUTO;
  const int other_au = is_c ? DP_WLAN_CODE_AUTO : DP_WLAN_CONSTELLATION_AUTO;
  if (src->type != DP_WFM_SYNTH_FRAMES || wfcell_is (src))
    *mine = v; /* no pair to keep whole */
  else if (v == mine_au)
    {
      /* auto is the pair's, not a half's: both return to it */
      *mine  = mine_au;
      *other = other_au;
    }
  else
    {
      if (*other == other_au)
        *other = is_c ? dp_wfm_source_code_rate (src, 0.0)
                      : dp_wfm_source_constellation (src, 0.0);
      *mine = v;
    }
  return wfofdm_commit (src, &next, WFOFDM_HALF_BESIDE_WLAN);
}

const char *
dp_wfm_source_set_constellation (dp_wfm_source_t *src, int constellation)
{
  return wfofdm_set_half (src, 1, constellation);
}

const char *
dp_wfm_source_set_code_rate (dp_wfm_source_t *src, int code_rate)
{
  return wfofdm_set_half (src, 0, code_rate);
}

const char *
dp_wfm_source_set_wlan (dp_wfm_source_t *src, int wlan)
{
  dp_wfm_source_t next = *src;
  next.wlan            = wlan;
  return wfofdm_commit (src, &next, WFOFDM_WLAN_BESIDE_HALF);
}

const char *
dp_wfm_source_set_standard (dp_wfm_source_t *src, int standard)
{
  dp_wfm_source_t next = *src;
  next.standard        = standard;
  /* Into lte or nr, an ofdm source's code rate returns to auto: an lte or
     nr carrier is uncoded, and the half the constellation setter fixed to
     keep the 802.11 pair whole was never the caller's. */
  if (src->type == DP_WFM_SYNTH_FRAMES && wfcell_is (&next)
      && !wfcell_is (src))
    next.code_rate = DP_WLAN_CODE_AUTO;
  return wfofdm_commit (src, &next, NULL);
}

const char *
dp_wfm_source_set_bandwidth (dp_wfm_source_t *src, double bandwidth)
{
  dp_wfm_source_t next = *src;
  next.bandwidth       = bandwidth;
  return wfofdm_commit (src, &next, NULL);
}

const char *
dp_wfm_source_set_type (dp_wfm_source_t *src, int type)
{
  dp_wfm_source_t next = *src;
  next.type            = type;
  return wfofdm_commit (src, &next, NULL);
}

int
dp_wfm_source_mac (const dp_wfm_source_t *src, double fs)
{
  (void)fs;
  if (src->type != DP_WFM_SYNTH_FRAMES || wfcell_is (src))
    return src->mac;
  const int m = src->mac;
  return m == DP_WLAN_MAC_NONE || m == DP_WLAN_MAC_DATA ? m
                                                        : (int)DP_WLAN_MAC_FCS;
}

/* The rules every ofdm source keeps, whatever its standard. */
static const char *
ofdm_common_error (const dp_wfm_source_t *src)
{
  if (src->snr_mode == 2 || src->snr_mode == 3)
    return "snr_mode ebno and esno are refused for ofdm: its noise is "
           "referred to the signal power in the full band (auto or fs)";
  if (src->sps > 1 || src->pulse != 0 || src->symbol_rate > 0.0 || src->symbols
      || src->data_code.len || src->acq_code.len || src->frame)
    return "ofdm renders finished samples: sps, pulse, symbols, "
           "symbol_rate, data_code, acq_code and frame describe a "
           "symbol-rate stream or a frame the PHY builds itself";
  return NULL;
}

/* The rules of an lte or nr source that need no sample rate: 802.11's
   fields refused, then the carrier dp_cellular_create() builds at the
   standard's n_fft (fs is dp_wfm_ofdm_fs_error's), then one radio frame of
   data a frame. */
static const char *
cellular_source_error (const dp_wfm_source_t *src)
{
  if (src->wlan)
    return "wlan is an 802.11 data rate: an lte or nr carrier is spelled "
           "by constellation and bandwidth, so drop wlan";
  /* Not given is auto (a face's default) or 0 (a C source that skipped
     the defaults: 1/2 and none, which a carrier with no code and no MAC has
     no use for), as on every other type; constellation's 0 is bpsk, which
     dp_cellular_create refuses in its own words. */
  if ((src->code_rate != DP_WLAN_CODE_AUTO
       && src->code_rate != DP_WLAN_CODE_1_2)
      || src->scrambler_init
      || (src->mac != DP_WLAN_MAC_AUTO && src->mac != DP_WLAN_MAC_NONE)
      || src->mac_header.len || src->gap)
    return "code_rate, scrambler_init, mac, mac_header and gap are "
           "802.11's: an lte or nr downlink is uncoded, has no MAC and no "
           "gap, so drop them";
  const char *common = ofdm_common_error (src);
  if (common)
    return common;
  const char          *why = NULL;
  dp_cellular_state_t *d   = wfcell_create (src, 0u, 0u, &why);
  if (!d)
    return why;
  const size_t bits = d->data_bits;
  dp_cellular_destroy (d);
  if (src->data_len && src->data_len != bits)
    return "an lte or nr frame is one radio frame of data_bits payload "
           "bits: give data_len 0, which is that count";
  return NULL;
}

/* The rules of an ofdm source that need no sample rate. */
static const char *
ofdm_source_error (const dp_wfm_source_t *given)
{
  const int is_ofdm = given->type == DP_WFM_SYNTH_FRAMES;
  if (!is_ofdm)
    {
      const dp_wfm_source_t *src = given;
      if (src->wlan)
        return "wlan is the 802.11 data rate of an ofdm source: give type "
               "ofdm, or drop wlan";
      /* Not given is auto (a face's default) or 0 (a C source that skipped
         the defaults), so only another value is refused. */
      if ((src->constellation
           && src->constellation != DP_WLAN_CONSTELLATION_AUTO)
          || (src->code_rate && src->code_rate != DP_WLAN_CODE_AUTO)
          || src->scrambler_init
          || (src->window && src->window != DP_WFM_WINDOW_UNSET)
          || (src->mac && src->mac != DP_WLAN_MAC_AUTO) || src->gap
          || src->mac_header.len
          || (src->bandwidth != 0.0 && src->bandwidth != 20e6) || src->standard
          || src->cell_id || src->control_symbols)
        return "constellation, code_rate, scrambler_init, window, mac, "
               "mac_header, gap, bandwidth, standard, cell_id and "
               "control_symbols are fields of an ofdm source: give type "
               "ofdm, or drop them";
      return NULL;
    }
  if (wfcell_is (given))
    return cellular_source_error (given);
  if (given->cell_id || given->control_symbols)
    return "cell_id and control_symbols are an lte or nr carrier's: give "
           "standard lte or nr, or drop them";
  /* The rate's own rules, the one check every setter writes through. */
  const char *rate = wfofdm_rate_why (given, NULL);
  if (rate)
    return rate;
  /* The rules below hold the source as it renders: its defaults filled in,
     and the rate's spellings checked, by dp_wfm_source_ofdm_defaults. */
  dp_wfm_source_t resolved;
  const char *bad = dp_wfm_source_ofdm_defaults (given, 0.0, &resolved, NULL);
  if (bad)
    return bad;
  const dp_wfm_source_t *src = &resolved;
  if (src->bandwidth < 0.0)
    return "bandwidth is 20e6, 10e6 or 5e6 Hz for an 802.11a/g/p/j ofdm "
           "source, not negative";
  if (dp_wfm_source_bandwidth (src) != 20e6
      && dp_wfm_source_bandwidth (src) != 10e6
      && dp_wfm_source_bandwidth (src) != 5e6)
    return "bandwidth is 20e6, 10e6 or 5e6 Hz for an 802.11a/g/p/j ofdm "
           "source";
  int         c, r;
  const char *why = wfofdm_pair (src, &c, &r);
  if (why)
    return why;
  const dp_wlan_rate_t pair = wfofdm_rate (c, r);
  unsigned             mbps;
  if (!dp_wlan_mbps (dp_wlan_tables_standard (), &pair, &mbps))
    return "this constellation and code_rate have no SIGNAL RATE bits "
           "(Table 17-6 lists eight of the sixteen pairs)";
  if (src->scrambler_init < 0 || src->scrambler_init > 127)
    return "scrambler_init is the 7-bit initial state: 1 to 127, or 0 to "
           "draw one per PPDU from seed";
  if (src->mac != DP_WLAN_MAC_NONE && src->mac != DP_WLAN_MAC_FCS
      && src->mac != DP_WLAN_MAC_DATA)
    return "mac is one of none, fcs or data";
  if (src->mac_header.kind == DP_WFM_SEQ_DATA && src->mac_header.len)
    return "data:LEN has no bits of its own: it is the frame's field that "
           "--data fills, not a mac_header";
  if (src->mac != DP_WLAN_MAC_DATA && src->mac_header.len)
    return "mac_header is the MAC header of mac data: give mac data, or "
           "drop the mac_header";
  if (src->mac == DP_WLAN_MAC_DATA && !src->mac_header.len)
    return "mac data needs a mac_header: its octets, 24 or 30, as a Field "
           "(a hex Field 0x0802... is the octets it spells)";
  if (src->mac_header.len % 8u)
    return "mac_header is whole octets: its bits must be a multiple of 8";
  if (src->mac == DP_WLAN_MAC_DATA && src->mac_header.len != 8u * 24u
      && src->mac_header.len != 8u * 30u)
    return "mac_header is a data frame's header: 24 octets, or 30 with the "
           "fourth address";
  uint8_t hbits[8u * WFOFDM_HDR_MAX];
  if (src->mac_header.len
      && dp_wfm_seq_bits (&src->mac_header, hbits, src->mac_header.len)
             != src->mac_header.len)
    return "mac_header is a Field that does not build: check its generator";
  const char *common = ofdm_common_error (src);
  if (common)
    return common;
  if (!has_data (src))
    return "an ofdm source sends a data source's octets as PSDUs: give "
           "--data FIELD or --data-from-file PATH";
  const size_t bits = common_data_len (src);
  if (bits == 0 || bits % 8u)
    return "an ofdm frame is whole octets: data_len must be a multiple of 8";
  if (!dp_wlan_mpdu_len ((dp_wlan_mac_t)src->mac, src->mac_header.len / 8u,
                         bits / 8u))
    return "an ofdm frame's PSDU is 1 to 4095 octets, the FCS included: "
           "data_len is out of range";
  return NULL;
}

/* The rules that need fs, and the geometry they decide. Every size_t field is
   range-checked BEFORE it is narrowed or summed: a wrapped sum allocates a
   frame smaller than the renderer writes. */
static const char *
wfofdm_geom (const dp_wfm_source_t *src, double fs, wfofdm_geom_t *g)
{
  int c, r;
  (void)wfofdm_pair (src, &c, &r); /* ofdm_source_error has accepted it */
  const char    *no = NULL;
  const unsigned m  = dp_wfm_source_oversample (src, fs, &no);
  if (no)
    return no;
  g->constellation = c;
  g->code_rate     = r;
  g->oversample    = m;
  g->window        = dp_wfm_source_window (src, fs); /* M is checked above */
  if (g->window > (size_t)DP_WLAN_SYM_LEN * g->oversample)
    return "window is 0 to 80 times fs over bandwidth samples: the "
           "shortest OFDM symbol";
  g->n_bits   = common_data_len (src);
  g->psdu_len = dp_wlan_mpdu_len (dp_wlan_mac_resolve (src->mac),
                                  src->mac_header.len / 8u, g->n_bits / 8u);
  const dp_wlan_rate_t pair = wfofdm_rate (c, r);
  g->n_sym                  = dp_wlan_rate_n_sym (&pair, g->psdu_len);
  /* A PSDU of 1 to 4095 octets is 1 to DP_WLAN_N_SYM_MAX Data symbols at the
     slowest rate (test_wlan_core.c pins both ends), so a PPDU always fits. */
  g->ppdu_len
      = dp_wlan_ppdu_len (g->n_sym, (unsigned)g->window, g->oversample);
  if (g->ppdu_len > DP_WFM_SYNTH_FRAME_MAX
      || src->gap > DP_WFM_SYNTH_FRAME_MAX - g->ppdu_len)
    return "an ofdm frame, its gap included, is at most 2^24 samples";
  g->n_out = g->ppdu_len + src->gap;
  return NULL;
}

const char *
dp_wfm_ofdm_fs_error (const dp_wfm_source_t *src, double fs)
{
  if (src->type != DP_WFM_SYNTH_FRAMES || ofdm_source_error (src))
    return NULL; /* not ofdm, or already refused at its own rules */
  if (wfcell_is (src))
    {
      const char          *why = NULL;
      dp_cellular_state_t *d   = wfcell_at_fs (src, fs, &why);
      dp_cellular_destroy (d);
      return why;
    }
  wfofdm_geom_t g;
  return wfofdm_geom (src, fs, &g);
}

/* The renderer: a pure function of this and (frame, bits). */
typedef struct
{
  dp_wlan_state_t *w;
  int              mac;
  uint32_t         scrambler_init; /* 0: drawn per PPDU from seed and frame */
  uint64_t         seed, gap;
  uint32_t         constellation, code_rate, window, oversample;
  uint32_t         hdr_len;             /* octets, 0 unless mac data */
  uint8_t          hdr[WFOFDM_HDR_MAX]; /* the MAC header's octets */
  size_t           n_bits, n_out, ppdu_len;
} wfofdm_render_t;

static int
wfofdm_frame (void *u, uint64_t frame, const uint8_t *bits, size_t n_bits,
              float _Complex *out, size_t n_out)
{
  wfofdm_render_t *r = u;
  uint8_t          psdu[DP_WLAN_PSDU_MAX];
  uint8_t          body[DP_WLAN_PSDU_MAX];
  /* The synth calls with the n_bits and n_out fixed at attach. */
  const size_t n_oct = n_bits / 8u;
  wfofdm_pack (bits, n_oct, body);
  const size_t len = dp_wlan_mpdu ((dp_wlan_mac_t)r->mac, r->hdr, r->hdr_len,
                                   body, n_oct, psdu, sizeof psdu);
  uint32_t     scr = r->scrambler_init;
  if (!scr)
    {
      uint64_t h = dp_hash64 (DP_HASH64_INIT, &r->seed, sizeof r->seed);
      h          = dp_hash64 (h, &frame, sizeof frame);
      scr        = 1u + (uint32_t)(h % 127u);
    }
  const char   *why = NULL;
  const int64_t got
      = dp_wlan_ppdu_why (r->w, psdu, len, scr, out, r->ppdu_len, &why);
  memset (out + r->ppdu_len, 0, (n_out - r->ppdu_len) * sizeof *out);
  /* The geometry was validated at attach, so a PPDU is rendered; a refusal
     is the synth's to report. */
  return got != (int64_t)r->ppdu_len;
}

static void
wfofdm_free (void *u)
{
  wfofdm_render_t *r = u;
  dp_wlan_destroy (r->w);
  free (r);
}

/* The renderer's configuration, as bytes: the reject keys. Only what no other
   key already decides: the frame's bit count and length are the synth's own
   keys, and the gap is n_out less the PPDU's length, which the keys below
   (rate, window, M, mac) and the bit count fix. Each key here is proved
   alone by test_wfm_ofdm_bridge.c, at an equal n_out. */
#define WFOF_STATE_MAGIC DP_FOURCC ('W', 'F', 'O', 'F')
#define WFOF_STATE_VERSION 1u
#define WFOF_STATE_BYTES                                                      \
  (sizeof (dp_state_hdr_t) + 7u * 4u + 8u + WFOFDM_HDR_MAX)

static size_t
wfofdm_state_bytes (const void *u)
{
  (void)u;
  return WFOF_STATE_BYTES;
}

static void
wfofdm_get_state (const void *u, void *blob)
{
  const wfofdm_render_t *r = u;
  DP_GET_OPEN (WFOF_STATE_MAGIC, WFOF_STATE_VERSION, WFOF_STATE_BYTES);
  dp_w_u32 (&_w, r->constellation);
  dp_w_u32 (&_w, r->code_rate);
  dp_w_u32 (&_w, r->window);
  dp_w_u32 (&_w, r->oversample);
  dp_w_u32 (&_w, (uint32_t)r->mac);
  dp_w_u32 (&_w, r->scrambler_init);
  dp_w_u32 (&_w, r->hdr_len);
  dp_w_u64 (&_w, r->seed);
  dp_w_bytes (&_w, r->hdr, WFOFDM_HDR_MAX);
}

/* The synth compares get_state's bytes and never calls a renderer's
   set_state, so the triplet has none. */
static const dp_wfm_synth_refill_state_t wfofdm_state_ops
    = { wfofdm_state_bytes, wfofdm_get_state, NULL, NULL };

/* The pull every ofdm renderer is fed by: the data source's frames, one a
   frame of n_bits, copied as drawn (no description to assemble), then the
   renderer's configuration triplet. The synth owns the renderer already. */
static int
ofdm_attach_pull (dp_wfm_synth_state_t *syn, const dp_wfm_source_t *src,
                  size_t n_bits, const dp_wfm_synth_refill_state_t *ops)
{
  dp_wfm_data_src_t *ds
      = dp_wfm_data_create_seq (src->data_from_file ? NULL : &src->data,
                                src->data_from_file, n_bits, &src->fill, NULL);
  if (!ds)
    return -1;
  data_pull_t *p = dp_xcalloc (1, sizeof *p);
  p->src         = ds;
  p->pacing      = DP_WFM_DATA_UNPACED;
  p->reps        = 1u;
  p->chunk_bits  = n_bits;
  p->chunk       = dp_xcalloc (n_bits, 1);
  p->raw         = 1;
  /* A frames synth with its renderer installed takes a refill. */
  (void)dp_wfm_synth_set_refill (syn, data_pull_refill, p, data_pull_free);
  (void)dp_wfm_synth_set_refill_state (syn, &data_pull_state);
  return dp_wfm_synth_attach_frames_state (syn, ops);
}

/* The lte or nr renderer: a radio frame and its window's tail, a pure
   function of the Downlink and the bits. The tail is the synth's to add
   onto the next frame (dp_wfm_synth_attach_frames_overlap), so the renderer
   holds no running state and its triplet is configuration alone
   (docs/design/cellular.md, section 6). */
typedef struct
{
  dp_cellular_state_t *d;
} wfcell_render_t;

static int
wfcell_frame (void *u, uint64_t frame, const uint8_t *bits, size_t n_bits,
              float _Complex *out, size_t n_out)
{
  (void)frame; /* every radio frame has the one layout */
  const wfcell_render_t *r = u;
  /* The geometry was validated at attach, so a frame is rendered; a
     refusal is the synth's to report. */
  return dp_cellular_frame_tail (r->d, bits, n_bits, out, n_out, NULL)
         != (int64_t)n_out;
}

static void
wfcell_free (void *u)
{
  wfcell_render_t *r = u;
  dp_cellular_destroy (r->d);
  free (r);
}

/* The renderer's configuration, as bytes: the reject keys. The frame's bit
   count and length, and the overlap, are the synth's own keys; what else
   decides a frame's samples is the Downlink's resolved arguments, every
   one, since two cells or two constellations can share both counts. */
#define WFCL_STATE_MAGIC DP_FOURCC ('W', 'F', 'C', 'L')
#define WFCL_STATE_VERSION 1u
#define WFCL_STATE_BYTES (sizeof (dp_state_hdr_t) + 7u * 4u)

static size_t
wfcell_state_bytes (const void *u)
{
  (void)u;
  return WFCL_STATE_BYTES;
}

static void
wfcell_get_state (const void *u, void *blob)
{
  const dp_cellular_state_t *d = ((const wfcell_render_t *)u)->d;
  DP_GET_OPEN (WFCL_STATE_MAGIC, WFCL_STATE_VERSION, WFCL_STATE_BYTES);
  dp_w_u32 (&_w, (uint32_t)d->standard);
  dp_w_u32 (&_w, d->n_rb);
  dp_w_u32 (&_w, d->cell_id);
  dp_w_u32 (&_w, (uint32_t)d->constellation);
  dp_w_u32 (&_w, d->n_fft);
  dp_w_u32 (&_w, d->control_symbols);
  dp_w_u32 (&_w, d->window);
}

/* As wfofdm's: compared, never set. */
static const dp_wfm_synth_refill_state_t wfcell_state_ops
    = { wfcell_state_bytes, wfcell_get_state, NULL, NULL };

static int
wfcell_attach (dp_wfm_synth_state_t *syn, const dp_wfm_source_t *src,
               double fs)
{
  const char          *why = NULL;
  dp_cellular_state_t *d
      = ofdm_source_error (src) ? NULL : wfcell_at_fs (src, fs, &why);
  if (!d)
    return -1;
  wfcell_render_t *r  = dp_xcalloc (1, sizeof *r);
  r->d                = d;
  const size_t n_bits = d->data_bits, window = d->window;
  if (dp_wfm_synth_attach_frames (syn, wfcell_frame, r, wfcell_free, n_bits,
                                  d->frame_len)
      != 0)
    {
      wfcell_free (r);
      return -1;
    }
  /* From here the synth owns the renderer. A window's tail spills into the
     next radio frame, and the synth adds it there. */
  if (dp_wfm_synth_attach_frames_overlap (syn, window) != 0)
    return -1;
  return ofdm_attach_pull (syn, src, n_bits, &wfcell_state_ops);
}

int
dp_wfm_source_attach_ofdm (dp_wfm_synth_state_t  *syn,
                           const dp_wfm_source_t *src, double fs,
                           uint32_t seed)
{
  if (src->type != DP_WFM_SYNTH_FRAMES)
    return 0;
  /* No data source: nothing to render, as set_bits is a no-op without a
     pattern. The Plan's noise-only copy of a noisy source is such a source
     (its data is the composer's, dropped), and it only draws the noise. A
     source with data must pass the validator, which refuses none. */
  if (!has_data (src))
    return 0;
  if (wfcell_is (src))
    return wfcell_attach (syn, src, fs);
  wfofdm_geom_t g;
  if (ofdm_source_error (src) || wfofdm_geom (src, fs, &g))
    return -1;
  wfofdm_render_t *r = dp_xcalloc (1, sizeof *r);
  /* The arguments were validated by ofdm_source_error and wfofdm_geom, so
     the constructor cannot refuse them. */
  r->w = dp_wlan_create (g.constellation, g.code_rate, 0u, (uint32_t)g.window,
                         g.oversample);
  r->mac = (int)dp_wlan_mac_resolve (src->mac); /* a reject key: never auto */
  r->hdr_len = (uint32_t)(src->mac_header.len / 8u);
  if (r->hdr_len)
    {
      /* a Field of any kind (literal, PN, Gold, dotted) becomes its bits;
         ofdm_source_error has built it once, so it builds */
      uint8_t hbits[8u * WFOFDM_HDR_MAX];
      (void)dp_wfm_seq_bits (&src->mac_header, hbits, src->mac_header.len);
      wfofdm_pack (hbits, r->hdr_len, r->hdr);
    }
  r->scrambler_init = (uint32_t)src->scrambler_init;
  r->seed           = seed;
  r->gap            = src->gap;
  r->constellation  = (uint32_t)g.constellation;
  r->code_rate      = (uint32_t)g.code_rate;
  r->window         = (uint32_t)g.window;
  r->oversample     = g.oversample;
  r->n_bits         = g.n_bits;
  r->n_out          = g.n_out;
  r->ppdu_len       = g.ppdu_len;
  if (dp_wfm_synth_attach_frames (syn, wfofdm_frame, r, wfofdm_free, g.n_bits,
                                  g.n_out)
      != 0)
    {
      wfofdm_free (r);
      return -1;
    }
  /* From here the synth owns the renderer. */
  return ofdm_attach_pull (syn, src, g.n_bits, &wfofdm_state_ops);
}

int
dp_wfm_source_data_is_stream (const dp_wfm_source_t *src)
{
  return src && src->data_from_file && strcmp (src->data_from_file, "-") == 0;
}

/* The symbol after the frames-th data symbol of a continuous dsss stream.
   Without a window every symbol carries data. With one, the data pauses
   through each frame's code_only_symbols, so data symbol k (0-based) is
   symbol (k / d) * frame_symbols + code_only_symbols + k % d, with
   d = frame_symbols - code_only_symbols data symbols a frame. A trailing
   window after the last data symbol is not data, so the run stops before
   it, as it stops before the next data symbol without a window. */
static uint64_t
data_symbol_end (const dp_wfm_source_t *src, uint64_t frames)
{
  const uint64_t f = src->frame_symbols, w = src->code_only_symbols;
  if (!frames || !f || w >= f) /* w >= f with data is refused upstream */
    return frames;
  const uint64_t d = f - w, k = frames - 1u;
  return (k / d) * f + w + k % d + 1u;
}

uint64_t
dp_wfm_source_data_samples (const dp_wfm_source_t *src, double fs,
                            uint64_t frames)
{
  if (!src || (!has_data (src) && !fixed_frame (src)))
    return 0;
  const uint64_t sps = src->sps > 0 ? (uint64_t)src->sps : 1u;
  if (is_cont_dsss (src))
    {
      /* Without a description a frame here is one data bit; with one it is
         the frame's bits. Either way a bit is a data symbol, and the run is
         every chip before the symbol after the last: that symbol's edge, on
         the one symbol clock the synth's kernel runs on, so the run ends on
         the chip where the waveform's data does by construction. */
      const double cps = dp_wfm_source_dsss_cps (src, fs);
      if (!(cps >= 1.0))
        return 0;
      dp_wfm_frame_desc_layout_t l = { .out_bits = 1u };
      if (src->frame && dp_wfm_frame_desc_layout (src->frame, &l) != 0)
        return 0;
      return dp_wfm_dsss_cont_edge (data_symbol_end (src, frames * l.out_bits),
                                    cps)
             * sps;
    }
  if (wfcell_is (src))
    {
      /* A frame is one radio frame, frame_len samples: a window's tail is
         added onto the next frame, not appended. */
      const char          *why = NULL;
      dp_cellular_state_t *d
          = ofdm_source_error (src) ? NULL : wfcell_at_fs (src, fs, &why);
      const uint64_t n = d ? frames * d->frame_len : 0u;
      dp_cellular_destroy (d);
      return n;
    }
  if (src->type == DP_WFM_SYNTH_FRAMES)
    {
      /* A frame is one PPDU and its gap, n_out samples at the output rate. */
      wfofdm_geom_t g;
      return ofdm_source_error (src) || wfofdm_geom (src, fs, &g)
                 ? 0
                 : frames * g.n_out;
    }
  dp_wfm_frame_desc_t        d;
  dp_wfm_frame_desc_layout_t l;
  if (source_frame (src, &d) != 0 || dp_wfm_frame_desc_layout (&d, &l) != 0)
    return 0;
  /* A dsss burst is a frame spread: its chips, sps samples each. */
  if (src->type == DP_WFM_SYNTH_DSSS)
    return frames * dp_wfm_source_dsss_nchips (src) * sps;
  /* Symbols per frame at the frame's own mapping (a bpsk/pn frame is one
     bit per symbol, qpsk two, a bits pattern its `modulation`, 0 meaning
     one), then sps samples each -- what the synth emits per frame. A frame
     that does not divide into symbols ends on a symbol the next frame
     completes (dp_wfm_synth_bit_symbol), so it rounds UP. */
  const int b = bitmod_bits_per_symbol (frame_modulation (src));
  if (b < 0)
    return 0; /* a mapping with no bit count: the length is unknown */
  const uint64_t bps = b > 0 ? (uint64_t)b : 1u;
  return frames * ((l.out_bits + bps - 1u) / bps * sps);
}

uint64_t
dp_wfm_source_data_frames (const dp_wfm_source_t *src)
{
  if (src && fixed_frame (src))
    return 1; /* the frame itself, sent once */
  if (!src || !has_data (src) || dp_wfm_source_data_is_stream (src))
    return 0;
  const uint64_t total
      = src->data.len ? (uint64_t)src->data.len
                      : dp_wfm_data_length_bits (NULL, src->data_from_file);
  if (is_raw_cont (src))
    return total; /* no frame: one bit per data symbol */
  if (src->type == DP_WFM_SYNTH_FRAMES)
    {
      const uint64_t len = common_data_len (src);
      return len ? (total + len - 1u) / len : 0;
    }
  dp_wfm_frame_desc_t d;
  int                 i = -1;
  if (source_frame (src, &d) != 0
      || (i = dp_wfm_frame_desc_data_field (&d, NULL)) < 0
      || d.field[i].seq.len == 0)
    return 0;
  const uint64_t len = d.field[i].seq.len;
  return (total + len - 1u) / len;
}

void
dp_wfm_synth_set_data_pacing (dp_wfm_synth_state_t *syn,
                              dp_wfm_data_pacing_t  pacing)
{
  if (syn && syn->refill == data_pull_refill)
    ((data_pull_t *)syn->refill_user)->pacing = pacing;
}

const dp_wfm_data_src_t *
dp_wfm_synth_data_source (const dp_wfm_synth_state_t *syn)
{
  return syn && syn->refill == data_pull_refill
             ? ((const data_pull_t *)syn->refill_user)->src
             : NULL;
}
