/**
 * @file wfm_reader_core.h
 * @brief Input file types for generated IQ — the dual of wfm_writer.
 *
 * Reads back what wfm_writer wrote: raw interleaved I/Q, CSV, BLUE type-1000
 * (attached or detached, `format` mode `S` or `C`), and SigMF. A BLUE file in
 * any other mode is rejected at open — see ::dp_wfm_mode_t.
 *
 * The file type is **auto-detected from the file's CONTENT**, not its name: the
 * BLUE magic at byte 0, a first line that parses as `I,Q` for CSV, a
 * `.sigmf-meta` sidecar alongside. The extension only breaks a tie the content
 * cannot (a `.det` payload, which is headerless by construction). So a CSV
 * called `capture.dat` reads as CSV, and a BLUE file called `capture.csv` reads
 * as BLUE — misnaming a capture costs nothing.
 *
 * Self-describing file types (BLUE, SigMF) recover the sample type, byte order,
 * sample rate and centre frequency from their metadata. Headerless file types
 * (raw, CSV) take the sample type / byte order as hints, and there is no way to
 * check a hint against the file — see ::dp_wfm_reader_get_trailing_bytes for the
 * one tell that is available.
 *
 * Samples come out as `float _Complex` at unit scale: float wire types are
 * reinterpreted, integer wire types are rescaled by their full-scale (the exact
 * inverse of the writer's quantiser).
 *
 * @code
 * // header-code: no-run=opens a capture file that is not on disk
 * dp_wfm_reader_state_t *r = dp_wfm_reader_create("cap.sigmf-data", 0, 0);
 * dp_wfm_reader_info_t info;
 * dp_wfm_reader_info(r, &info);                 // info.fs, info.sample_type, ...
 * float _Complex buf[4096];
 * size_t n, total = 0;
 * while ((n = dp_wfm_reader_read(r, 4096, buf, 4096)) > 0)   // (state, count, out)
 *   total += n;
 * dp_wfm_reader_destroy(r);
 * @endcode
 */
#ifndef DP_WFM_READER_H
#define DP_WFM_READER_H

#include "doppler/dp_complex.h"
#include <stddef.h>
#include <stdint.h>

#include "doppler/wfm/wfm_keywords.h" /* dp_wfm_keyword_t */
#include "doppler/wfm_writer/wfm_writer_core.h"   /* dp_wfm_filetype_t */
#include "doppler/wfm/wfm_stream.h" /* DP_STREAM_BLOCK */
#include "doppler/dp_interrupt_guard/dp_interrupt_guard_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /** Opaque reader handle; the layout is private to wfm_reader_core.c. */
  typedef struct dp_wfm_reader_state dp_wfm_reader_state_t;


  /** Components per sample — the BLUE `format` field's *mode* designator
   *  (HCB byte 52). Only these two are supported; every other Midas mode
   *  (V/Q/M/T/…, 3..10 components) is rejected at open rather than
   *  misinterpreted as interleaved I/Q. Non-BLUE file types are complex. */
  typedef enum
  {
    DP_WFM_MODE_COMPLEX = 0, /**< 'C' — interleaved I/Q, two components. */
    DP_WFM_MODE_SCALAR = 1   /**< 'S' — real, one component (Q read as 0). */
  } dp_wfm_mode_t;

  /** Where a capture's centre frequency came from.
   *
   *  BLUE type-1000 has **no HCB field for centre frequency** — the adjunct
   *  carries `xstart`/`xdelta`/`xunits`, which describe the abscissa (time),
   *  not the RF the capture was taken at. So an RF capture conveys it as a
   *  keyword, and which tag it uses is X-Midas convention rather than anything
   *  BLUE 1.1 mandates: 3.1.2.6.4.4 defines `FREQ`, but only as a type-6000
   *  *column* name, under a heading stating those names "are not keyword
   *  names". `FREQ` in the HCB keyword area is nonetheless what real captures
   *  carry, so it is what this reader looks for first.
   *
   *  Reporting the tag matters because 0.0 is a legitimate answer: a genuine
   *  baseband capture and a capture whose frequency this library failed to
   *  find are otherwise indistinguishable. ::DP_WFM_FC_NONE says "not found",
   *  and only then is `fc == 0.0` a guess rather than a reading. */
  typedef enum
  {
    DP_WFM_FC_NONE = 0,      /**< no source found; `fc` is 0.0 by default. */
    DP_WFM_FC_FREQ,          /**< `FREQ` keyword — the usual X-Midas tag. */
    DP_WFM_FC_RF_FREQ,       /**< `RF_FREQ` keyword. */
    DP_WFM_FC_CENTER_FREQ,   /**< `CENTER_FREQ` keyword. */
    DP_WFM_FC_F_C,           /**< `F_C` keyword. */
    DP_WFM_FC_SIGMF          /**< SigMF `captures[0]["core:frequency"]`. */
  } dp_wfm_fc_source_t;

  /** Where `fs` came from, for the same reason ::dp_wfm_fc_source_t exists.
   *
   *  `fs == 0.0` is not a rate anyone captured at, so it is less ambiguous
   *  than `fc == 0.0` — but "which metadata said so" is still the difference
   *  between a capture that declares its rate and one this library had to
   *  give up on, and a caller about to build a timeline on it wants to know
   *  which it has. */
  typedef enum
  {
    DP_WFM_FS_NONE = 0,    /**< nothing carried a rate; `fs` is 0.0. */
    DP_WFM_FS_BLUE_XDELTA, /**< BLUE type-1000 adjunct `xdelta`, as 1/xdelta.
                            */
    DP_WFM_FS_SIGMF        /**< SigMF `core:sample_rate`. */
  } dp_wfm_fs_source_t;

  /** Where the capture's absolute start time came from.
   *
   *  This is the `t0` of `t = t0 + n/fs` — the epoch belonging to the DATA,
   *  which is what makes a replayed capture's telemetry line up with the
   *  recording rather than with the machine replaying it. Hand it to
   *  `dp_sample_clock_track()`; the sample clock owns the arithmetic.
   *
   *  ::DP_WFM_T0_NONE is the common case and has to stay visible: doppler's
   *  own BLUE writer leaves the timecode field zero unless it is given a `t0`,
   *  so a zero there means "unset", never 1950-01-01 (see `wfm/wfm_time.h`).
   *  A caller that cannot tell those apart will confidently date every such
   *  capture to 1950. */
  typedef enum
  {
    DP_WFM_T0_NONE = 0,      /**< no start time found; `t0_unix_sec` is 0.0. */
    DP_WFM_T0_BLUE_TIMECODE, /**< BLUE header `timecode`, from J1950. */
    DP_WFM_T0_SIGMF          /**< SigMF `captures[0]["core:datetime"]`. */
    /* The SigMF spelling is an ISO 8601 string, parsed by
       dp_isotime_parse(). A stamp carrying no zone is REFUSED there rather
       than read as UTC, so such a capture still reports DP_WFM_T0_NONE: being
       wrong by hours looks authoritative in a way that reporting nothing
       does not. */
  } dp_wfm_t0_source_t;

  /** Why a following read came back empty.
   *
   *  Indices, because that is what the `ending` property decodes to a
   *  string. Each corresponds 1:1 to the doppler return code a C caller
   *  would expect from any other transport -- ::DP_WFM_FOLLOW_EOF is
   *  ::DP_ERR_EOF, and so on -- so the two faces name the same states
   *  even though the property carries the index. */
  typedef enum
  {
    DP_WFM_FOLLOW_NONE = 0, /**< DP_OK -- the capture is still live. */
    DP_WFM_FOLLOW_EOF,     /**< DP_ERR_EOF -- the writer closed and said so. */
    DP_WFM_FOLLOW_TIMEOUT, /**< DP_ERR_TIMEOUT -- a bounded wait expired. */
    DP_WFM_FOLLOW_INTERRUPTED, /**< DP_ERR_INTERRUPTED -- a stop was
                                requested. */
    DP_WFM_FOLLOW_ERROR, /**< DP_ERR_RECV -- a pipe could not be read. */
    DP_WFM_FOLLOW_MALFORMED /**< DP_ERR_INVALID -- a pipe brought a line of
                              CSV that is no sample. */
  } dp_wfm_follow_end_t;

  /** The `sample_type` hint ::dp_wfm_reader_create takes, by name.
   *
   *  Ten wire types in wavegen order (the same indices as the `stype`
   *  manifest enum and `DP_STYPE_NAMES[]`) plus ::DP_WFM_READER_STYPE_AUTO,
   *  which is NOT one of them. It is the reason this is an enum rather than
   *  the
   *  `stype` table: "auto" is -1, so a binding that numbered the names by
   *  position would make it 0 and slide every other name up by one. */
  /* SSOT: enum=reader_stype */
  typedef enum
  {
    /** The caller said nothing. Distinct from cf32 deliberately:
     *  `Reader(p)` and `Reader(p, sample_type="cf32")` have to mean
     *  different things for a stale sidecar to be overridable, and they
     *  cannot if the default IS cf32. -1 was free -- ::dp_wfm_reader_create
     *  returned NULL for it -- so giving it a meaning changed nothing any
     *  existing caller got. */
    DP_WFM_READER_STYPE_AUTO = -1,
    DP_WFM_READER_STYPE_CF32 = 0,  /**< interleaved float32 I/Q. */
    DP_WFM_READER_STYPE_CF64,      /**< interleaved float64 I/Q. */
    DP_WFM_READER_STYPE_CI32,      /**< interleaved int32 I/Q. */
    DP_WFM_READER_STYPE_CI16,      /**< interleaved int16 I/Q. */
    DP_WFM_READER_STYPE_CI8,       /**< interleaved int8 I/Q. */
    DP_WFM_READER_STYPE_F32,       /**< real float32. */
    DP_WFM_READER_STYPE_F64,       /**< real float64. */
    DP_WFM_READER_STYPE_I32,       /**< real int32. */
    DP_WFM_READER_STYPE_I16,       /**< real int16. */
    DP_WFM_READER_STYPE_I8         /**< real int8. */
  } dp_wfm_reader_stype_t;

  /** Resolved metadata for an open capture. Fields the file type does not
   *  carry are 0 (`fs`/`fc` for raw/CSV, `num_samples` for a stream). */
  typedef struct
  {
    int    file_type;   /**< detected dp_wfm_filetype_t. */
    /** The ::dp_wfm_reader_stype_t index of the wire type, 0..9: element type
        plus 5 for a scalar (one-component) capture -- 0 cf32 .. 4 ci8,
        5 f32 .. 9 i8. The same combined index ::dp_wfm_reader_create takes
        as a hint and ::dp_wfm_reader_get_sample_type returns; @c mode
        repeats the component count on its own. */
    int    sample_type;
    int    mode;        /**< dp_wfm_mode_t: 0 complex, 1 scalar (BLUE 'S'). */
    int    endian;      /**< 0 little, 1 big. */
    double fs;          /**< sample rate (Hz); 0 if unknown. */
    double fc;          /**< centre frequency (Hz); 0 if unknown. */
    size_t num_samples; /**< total complex samples; 0 if unknown. */
    int    fc_source;   /**< dp_wfm_fc_source_t: where `fc` was read from. */
    size_t trailing_bytes; /**< payload bytes past the last whole sample. */
    int    fs_source;   /**< dp_wfm_fs_source_t: where `fs` was read from. */
    double t0_unix_sec; /**< capture start, UNIX seconds; 0 if unknown. */
    int    t0_source;   /**< dp_wfm_t0_source_t: where `t0` was read from. */
  } dp_wfm_reader_info_t;

  /**
   * @brief Open a capture exactly as ::dp_wfm_reader_create_why does, but
   *        install no stop predicate.
   *
   * The one difference: the stop predicate is left NULL, so a
   * `read_follow()` ends only with the capture or a bounded budget until the
   * caller installs one with ::dp_wfm_reader_set_stop_fn. Detection, the
   * hints, the sidecar rules and what a pipe can do are described under
   * ::dp_wfm_reader_create_why.
   *
   * @param path         file to open (header file for a detached BLUE
   *                     capture, or its `.det`; `.sigmf-data` for SigMF).
   *                     Copied during the call. NULL returns NULL.
   * @param sample_type  wire-type hint for headerless raw/CSV, a
   *                     ::dp_wfm_reader_stype_t: ::DP_WFM_READER_STYPE_AUTO
   *                     (-1) or 0..9. Anything else returns NULL.
   * @param endian       byte-order hint for headerless raw: 0 little,
   *                     non-zero big.
   * @return a reader the caller frees with ::dp_wfm_reader_destroy, or NULL
   *         on a bad argument or an open/parse failure (missing file,
   *         unsupported BLUE mode, ...).
   */
dp_wfm_reader_state_t *dp_wfm_reader_create(const char *path, int sample_type, int endian);

  /**
   * @brief Open a capture, auto-detecting its file type from its content.
   *
   * This is the constructor the Python `Reader` calls: it opens exactly as
   * ::dp_wfm_reader_create does, with dp_interrupt_poll() as the stop
   * predicate (::dp_wfm_reader_set_stop_fn), so Ctrl-C ends a following read
   * and every wait for a pipe.
   * Without a predicate a follow read has no escape at all, because the
   * wait defaults to "forever" on purpose. A C consumer that wants a
   * different predicate, or none, keeps ::dp_wfm_reader_create. The link cost
   * is nil: this object already links `dp_interrupt_guard_core`, and only a
   * caller of this function pulls `dp_interrupted` out of an archive.
   *
   * Detection order, first match wins: the BLUE magic at byte 0; a first
   * line that scans as `I,Q`; otherwise headerless raw. Two suffixes are
   * decided by name instead, because neither has content that identifies
   * it — `.det`, a detached payload described by its header sibling, and
   * `.sigmf-data`, half of a pair whose other half carries the datatype.
   *
   * Nothing is refused for looking unfamiliar: an unrecognised file opens as
   * raw at the caller's @p sample_type, because a truncated or partial
   * recording is a real thing and a reader that rejects it is useless. What
   * you get instead of a refusal is ::dp_wfm_reader_get_trailing_bytes.
   *
   * **A pipe.** `-` is standard input, and the path of a named pipe or
   * `/dev/stdin` works as well (a file called `-` is `./-`). Raw, CSV and BLUE
   * are told apart as in a file; the open waits for the first 512 bytes, or
   * the end. ::dp_wfm_reader_read then waits for every sample it was asked
   * for or the end, and ::dp_wfm_reader_read_follow gives what has arrived. A
   * BLUE stream whose header gives no size is read to the end of the pipe.
   * What needs to go back or to know the length is refused: seeking, a reset
   * once samples have been read, and the sample count, which is known from a
   * finished BLUE file's header or once the end has been read. Two files
   * can't come through one pipe, so a detached BLUE header is refused, and no
   * sidecar is looked for. BLUE keywords that stand behind the samples are not
   * read, not at the end either. Opening from Python holds the interpreter: a
   * sender that is a thread of the same program has to have written its first
   * 512 bytes before, or closed; to have been started is not enough. One
   * reader is for one thread at a time.
   *
   * @param path           file to read -- a `str` or any `os.PathLike` from
   *                       Python. For a DETACHED BLUE capture this is
   *                       normally the HEADER file -- `<base>.tmp` or
   *                       `<base>.prm` per BLUE 3.1.1.4 (this library's own
   *                       writer emits `<base>.hdr`) -- whose HCB `detached`
   *                       field points at the collocated `<base>.det`
   *                       payload; the extension does not decide, `detached`
   *                       does. Passing the `<base>.det` directly also works
   *                       (its header sibling is resolved). A SigMF
   *                       `.sigmf-data` file resolves its `.sigmf-meta`
   *                       sidecar the same way.
   * @param sample_type    the wire sample type, used only as a HINT for the
   *                       headerless file types (raw, CSV) -- BLUE and SigMF
   *                       carry their own and ignore it. The five complex
   *                       names `"cf32"`, `"cf64"`, `"ci32"`, `"ci16"`,
   *                       `"ci8"` or the five real ones `"f32"`, `"f64"`,
   *                       `"i32"`, `"i16"`, `"i8"` from Python; the matching
   *                       0..9 from C. A real hint is the only way to say
   *                       that a headerless file carries one component per
   *                       sample rather than interleaved I/Q.
   *                       `"auto"` (::DP_WFM_READER_STYPE_AUTO from C) is the
   *                       DEFAULT and says the caller has no opinion: a
   *                       headerless capture takes its type, byte order and
   *                       rate from the `<path>.sigmf-meta` sidecar this
   *                       library's own writer leaves beside it, falling
   *                       back to cf32/le when there is none. A NAMED type
   *                       still wins over the sidecar, so a stale one can be
   *                       overridden. A wrong hint does not fail, and
   *                       ::dp_wfm_reader_get_trailing_bytes is NOT the way to
   *                       notice -- see what it says about itself.
   * @param endian         byte order, likewise a hint that only headerless
   *                       raw uses; `"le"` or `"be"` from Python, 0 or 1
   *                       from C.
   * @param why            on a refusal, receives a static sentence; may be
   *                       NULL.
   * @return a reader, or NULL on open/parse failure, or when a stop ended the
   *         wait for a pipe.
   *
   * @code
   * >>> import pathlib, tempfile
   * >>> from doppler.wfm import Composer, Reader, Segment, Writer
   * >>> tmp = tempfile.TemporaryDirectory()
   * >>> p = pathlib.Path(tmp.name) / "capture.blue"
   * >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
   * >>> w = Writer(p, file_type="blue", sample_type="ci16", fs=2.4e6)
   * >>> w.add_keyword("NAME", "A", "demo")   # tag the header
   * >>> _ = w.write(x)
   * >>> w.close()
   * >>> r = Reader(p)                         # file type auto-detected
   * >>> r.file_type, r.sample_type, r.fs
   * ('blue', 'ci16', 2400000.0)
   * >>> r.keywords["NAME"]                    # keyword round-trips
   * 'demo'
   * >>> total = 0
   * >>> while len(block := r.read(256)):      # read returns 0 at EOF
   * ...     total += len(block)
   * >>> total == r.num_samples == 1024
   * True
   * >>> r.close()
   * >>> tmp.cleanup()
   * @endcode
   */
dp_wfm_reader_state_t *dp_wfm_reader_create_why(const char *path, int sample_type, int endian, const char **why);

  /**
   * @brief ::dp_wfm_reader_create_why without the sentence.
   *
   * @param path         as ::dp_wfm_reader_create_why has it.
   * @param sample_type  as ::dp_wfm_reader_create_why has it.
   * @param endian       as ::dp_wfm_reader_create_why has it.
   * @return a reader with the process's stop predicate, or NULL.
   */
dp_wfm_reader_state_t *dp_wfm_reader_create_interruptible(const char *path, int sample_type, int endian);


  /**
   * @brief Copy the resolved capture metadata into @p info.
   *
   * One snapshot of every getter below. For a CSV this counts the file on
   * the first call (as ::dp_wfm_reader_get_num_samples does), so
   * `num_samples` is the real length rather than 0.
   *
   * @param r          the reader.
   * @param[out] info  filled field-by-field; must be non-NULL.
   */
  void dp_wfm_reader_info (const dp_wfm_reader_state_t *r, dp_wfm_reader_info_t *info);

  /**
   * @brief Read up to @p count samples, returning them as `complex64`.
   *
   * Samples come out at unit scale whatever the wire type was: a float type
   * is reinterpreted, an integer type is divided by its full scale. Returns
   * fewer than asked at the end of the capture, and 0 once it is exhausted,
   * so a `while` over the result terminates. Never returns more than the
   * file's declared payload — trailing bytes past `data_size` (an extended
   * header, X-Midas slack) are not samples.
   *
   * From a pipe it waits until it has all @p n samples or the sender has
   * closed. A stop ends that wait with 0: nothing is lost, the next read
   * begins with what had come. `ending` then says why a read came back empty.
   *
   * A pipe that can't be read, and a line of CSV in it that is no sample, are
   * not its end: the samples before them come first, and the next call refuses.
   * A last line that the end cut off counts as ::dp_wfm_reader_get_trailing_bytes.
   *
   * @param state   the reader.
   * @param n       how many samples to read (`count` in the Python binding,
   *                which also accepts an optional pre-allocated `out=` array
   *                to avoid an allocation per block in a streaming loop).
   * @param out     destination, at least @p max_out samples.
   * @param max_out capacity of @p out; emission stops there.
   * @param status  on a refusal, receives why: ::DP_ERR_RECV where the pipe
   *                could not be read, ::DP_ERR_INVALID for the line.
   * @param why     on a refusal, receives a sentence that says after how many
   *                samples; it is the reader's, good until its next read.
   * @return samples written to @p out, at most min(@p n, @p max_out); 0 at
   *         the end of the capture (or when @p n or @p max_out is 0).
   *         In C `SIZE_MAX` on a refusal.
   *
   * @code
   * >>> import pathlib, tempfile
   * >>> from doppler.wfm import Composer, Reader, Segment, Writer
   * >>> tmp = tempfile.TemporaryDirectory()
   * >>> p = pathlib.Path(tmp.name) / "capture.blue"
   * >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
   * >>> with Writer(p, file_type="blue", sample_type="ci16",
   * ...             fs=2.4e6, fc=1.2e9) as w:
   * ...     _ = w.write(x)
   * >>> r = Reader(p)
   * >>> r.file_type, r.sample_type, r.endian
   * ('blue', 'ci16', 'le')
   * >>> r.fs, r.fc, r.fc_source
   * (2400000.0, 1200000000.0, 'FREQ')
   * >>> total = 0
   * >>> while len(block := r.read(256)):
   * ...     total += len(block)
   * >>> total
   * 1024
   * >>> r.close()
   * >>> tmp.cleanup()   # directory and contents removed
   * @endcode
   */
size_t dp_wfm_reader_read_checked(dp_wfm_reader_state_t *state, size_t n,
                          float _Complex *out, size_t max_out, int *status,
                          const char **why);

  /**
   * @brief ::dp_wfm_reader_read_checked without the status and the sentence.
   *
   * A broken pipe gives 0 as its end does, so after a 0 from a pipe ask
   * ::dp_wfm_reader_get_ending: ::DP_WFM_FOLLOW_ERROR or
   * ::DP_WFM_FOLLOW_MALFORMED is no end.
   *
   * @param state   the reader.
   * @param n       how many samples to read.
   * @param out     destination, at least @p max_out samples.
   * @param max_out capacity of @p out; emission stops there.
   * @return samples written to @p out; 0 when there are no more.
   */
size_t dp_wfm_reader_read(dp_wfm_reader_state_t *state, size_t n,
                       float _Complex *out, size_t max_out);

  /** @brief Maximum samples one read(n) yields: n (fewer at EOF).
   *
   *  A reader streams, so a read of n produces at most n samples; the binding
   *  sizes its buffer to this per-call bound (gh-607) and resizes down to the
   *  actual count, never pre-allocating the whole capture.
   *
   *  @param state  the reader (unused).
   *  @param n      the requested sample count.
   *  @return @p n. */
size_t dp_wfm_reader_read_max_out(dp_wfm_reader_state_t *state, size_t n);

  /**
   * @brief ::dp_wfm_reader_read_max_out, of the checked form.
   * @param state  the reader.
   * @param n      the requested sample count.
   * @return the most samples one ::dp_wfm_reader_read_checked of @p n gives.
   */
size_t dp_wfm_reader_read_checked_max_out(dp_wfm_reader_state_t *state, size_t n);

  /**
   * @brief Number of extended-header keywords recovered from the capture.
   *
   * BLUE only, and 0 unless the file carries an extended header. Keywords of
   * a type this library cannot decode are skipped during the walk (BLUE
   * §3.3.1) and are not counted; a truncated or malformed keyword region
   * yields whatever decoded cleanly before it, since metadata must never cost
   * you the samples. For a detached capture the keywords come from the HEADER
   * file, not the `.det`.
   *
   * @param state  the reader.
   * @return the keyword count; valid indices for ::dp_wfm_reader_keyword are
   *         0 to this minus one.
   */
size_t dp_wfm_reader_num_keywords(const dp_wfm_reader_state_t *state);

/**
 * @brief The capture's SigMF annotations, as the JSON text of the sidecar's
 *        `annotations` array (doppler#2565).
 *
 * Keys and strings are the file's. Numbers are re-printed by cJSON at 15
 * significant digits whenever that is within one ulp, so in a sidecar
 * written elsewhere an integer past 2^53 comes back rounded, and a float with
 * more than 15 significant digits can move by one ulp (and read back as an
 * int if that lands on a whole number). A capture this library wrote reads
 * back exactly, since its writer prints through the same cJSON: a capture
 * written from a scene gives the rows `Composer.to_sigmf()` gives for it.
 * `"[]"` when there are none: a BLUE capture, a sidecar
 * without the key, or a raw/CSV capture with no sidecar. A raw or CSV
 * capture reads its annotations from the sidecar this library's writer
 * leaves beside it, like its rate and centre frequency.
 *
 * @param state the reader.
 * @return a malloc'd, NUL-terminated JSON array the caller free()s; never
 *         NULL (it allocates through the abort-on-OOM helper).
 */
char *dp_wfm_reader_get_annotations(const dp_wfm_reader_state_t *state);

  /**
   * @brief The @p i'th keyword in file order, or NULL if @p i is out of range.
   *
   * The returned pointer (and its `value` buffer) is owned by the reader and
   * is freed by dp_wfm_reader_destroy().
   *
   * @param r  the reader.
   * @param i  keyword index, 0 to ::dp_wfm_reader_num_keywords minus one.
   * @return the keyword (tag, type code, count, decoded value), or NULL.
   */
  const dp_wfm_keyword_t *dp_wfm_reader_keyword (const dp_wfm_reader_state_t *r, size_t i);

  /**
   * @brief The tag of the @p i'th keyword (key_fn for the `.keywords` dict).
   *
   * jm's generated dict loop (gh-543) calls this for every index in
   * [0, dp_wfm_reader_num_keywords()), so @p i is always in range. The returned
   * pointer is owned by the reader.
   *
   * @param state  the reader.
   * @param i      keyword index; NOT bounds-checked, so an out-of-range
   *               @p i is undefined behavior.
   * @return the NUL-terminated tag, valid until ::dp_wfm_reader_destroy.
   */
const char *dp_wfm_reader_keyword_tag(const dp_wfm_reader_state_t *state, size_t i);

  /**
   * @brief Number of decoded HCB fields (0 for a non-BLUE file type).
   *
   * @param state  the reader.
   * @return the field count; valid indices for ::dp_wfm_reader_header_field
   *         are 0 to this minus one.
   */
  size_t dp_wfm_reader_num_header_fields(const dp_wfm_reader_state_t *state);

  /**
   * @brief The i-th decoded HCB field, or NULL if @p i is out of range.
   *
   * Every field of the 512-byte header control block is carried as a
   * `dp_wfm_keyword_t`, under the name the format itself uses -- `data_start`,
   * `ext_size`, `xdelta` and so on (Midas BLUE 1.1 3.1.1). Reusing the
   * keyword struct means the header and the keywords share one tag/value
   * codec, so a double or an ASCII field can never be turned into a Python
   * object two different ways.
   *
   * @param state  the reader.
   * @param i      field index, 0 to ::dp_wfm_reader_num_header_fields minus
   *               one.
   * @return the field, owned by the reader, or NULL.
   */
  const dp_wfm_keyword_t *dp_wfm_reader_header_field(const dp_wfm_reader_state_t *state,
                                               size_t i);

  /**
   * @brief The i-th HCB field's name, for the `.header` dict binding.
   *
   * @param state  the reader.
   * @param i      field index; NOT bounds-checked (the generated dict loop
   *               only passes indices below
   *               ::dp_wfm_reader_num_header_fields).
   * @return the NUL-terminated field name, owned by the reader.
   */
  const char *dp_wfm_reader_header_tag(const dp_wfm_reader_state_t *state, size_t i);

  /**
   * @brief Look up one HCB field by name, or NULL if absent.
   *
   * @param state  the reader.
   * @param name   the field name as the format spells it (`data_size`,
   *               `xdelta`, ...); exact, case-sensitive match.
   * @return the field, owned by the reader, or NULL (always NULL for a
   *         non-BLUE file type).
   */
  const dp_wfm_keyword_t *
  dp_wfm_reader_find_header_field(const dp_wfm_reader_state_t *state,
                               const char *name);

  /**
   * @brief The first keyword whose tag equals @p tag, or NULL if absent.
   *
   * Tags are not required to be unique; this returns the earliest match.
   *
   * @param r    the reader.
   * @param tag  the keyword tag; exact, case-sensitive match.
   * @return the keyword, owned by the reader, or NULL.
   */
  const dp_wfm_keyword_t *dp_wfm_reader_find_keyword (const dp_wfm_reader_state_t *r,
                                                const char        *tag);

  /**
   * @brief Rewind to the first sample of the capture.
   *
   * `seek()` at index 0, and nothing else — one implementation of
   * "put the read position at sample k" rather than two that can drift. It
   * lands where the payload starts (512 bytes into an attached BLUE file,
   * byte 0 of a `.det` or a raw/SigMF payload), so the capture reads again
   * from the top. The file's metadata and decoded keywords are unaffected:
   * they came from the header and do not change.
   *
   * @param state  the reader; NULL is a no-op.
   * @return ::DP_OK, or ::DP_ERR_INVALID on a pipe that samples have been read
   *         from: it can't go back.
   */
int dp_wfm_reader_reset(dp_wfm_reader_state_t *state);

  /**
   * @brief Move the read position to sample @p index.
   *
   * Random access, in the timebase the data owns. The index is **absolute**
   * — 0 is the first sample, there is no `whence` — and it is in SAMPLES,
   * which is the only unit every container can answer: `fs` is 0.0 on a
   * headerless capture, so a time would mean nothing there — see
   * `seek_time()`, which refuses rather than pretend.
   *
   * Cost follows the container. Raw, BLUE and SigMF are strided, so this is
   * one `fseek` to `data_start + index * bytes_per_sample`. **CSV is
   * delimited rather than strided** and has no byte arithmetic at all, so it
   * is a scan: forward from the current position when seeking forward, from
   * the first sample when seeking back. A loop that seeks forward
   * monotonically therefore walks the file once, not once per seek.
   *
   * Seeking to `num_samples` exactly is legal and lands at the end, where
   * `read()` returns 0. Past it is refused, as is a negative index:
   * that is a caller's arithmetic gone wrong, and a silent empty read would
   * hide it. **A refused seek does not move the read position** — the bound
   * is checked before anything moves, and the CSV scan puts the position
   * back if it runs out.
   *
   * On a capture still being written, the bound is what is on disk right
   * now, measured at the call. A BLUE capture whose writer has not closed
   * yet still carries the placeholder `data_size` it opened with, so its
   * declared length is not used until the writer patches it in;
   * `read_follow()` is the read that works on such a capture, and seeking
   * does not change that.
   *
   * A pipe only goes forward: every index but the current position is
   * refused.
   *
   * @param state  the reader.
   * @param index  sample to move to; 0 to `num_samples` inclusive.
   * @return ::DP_OK, or ::DP_ERR_INVALID if @p index is negative or past the
   *         end of the capture, or the capture is a pipe.
   *
   * @code
   * >>> import pathlib, tempfile
   * >>> import numpy as np
   * >>> from doppler.wfm import Composer, Reader, Segment, Writer
   * >>> tmp = tempfile.TemporaryDirectory()
   * >>> p = pathlib.Path(tmp.name) / "capture.blue"
   * >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
   * >>> w = Writer(p, file_type="blue", sample_type="cf32", fs=2.4e6)
   * >>> _ = w.write(x)
   * >>> w.close()
   * >>> r = Reader(p)
   * >>> r.seek(600)                  # straight there, no decode first
   * >>> np.array_equal(r.read(424), x[600:])
   * True
   * >>> r.position                      # the read left us at the end
   * 1024
   * >>> try:                            # past the end is a refusal...
   * ...     r.seek(1025)
   * ... except ValueError:
   * ...     print("refused")
   * refused
   * >>> r.position                      # ...that did not move us
   * 1024
   * >>> r.close()
   * >>> tmp.cleanup()
   * @endcode
   */
int dp_wfm_reader_seek(dp_wfm_reader_state_t *state, int64_t index);

  /**
   * @brief Move the read position to @p seconds into the capture.
   *
   * `seek()` over `index = round(seconds * fs)`, and the rounding is to
   * nearest. The conversion is the whole method; the REFUSAL is the
   * point of having it.
   *
   * A capture that declares no sample rate reports `fs == 0.0`, and that is
   * raw and CSV always — neither container has anywhere to record one. A
   * caller computing `round(t * r.fs)` for itself gets sample 0 for every
   * time, silently. So this refuses when `fs_source` says nothing declared
   * a rate, rather than convert through one — the same reason the
   * provenance accessors exist at all.
   *
   * **Seconds are measured from the FIRST SAMPLE of the capture, never from
   * the UNIX epoch.** A capture's absolute start is `t0`, and `t0_source` is
   * `none` on every capture written without one — doppler's own writer
   * included, unless it is given a `t0` — so an absolute face would be
   * unusable by default. Converting is the caller's,
   * and it is `r.seek_time(t_unix - r.t0)` once `t0_source` says there is a
   * `t0` to subtract.
   *
   * @param state    the reader.
   * @param seconds  offset from the first sample; 0 to
   *                 `num_samples / fs` inclusive.
   * @return ::DP_OK, or ::DP_ERR_INVALID if the capture declares no sample
   *         rate, or is a pipe, or @p seconds is negative, not finite, or past
   *         the end.
   *
   * @code
   * >>> import pathlib, tempfile
   * >>> import numpy as np
   * >>> from doppler.wfm import Composer, Reader, Segment, Writer
   * >>> tmp = tempfile.TemporaryDirectory()
   * >>> p = pathlib.Path(tmp.name) / "capture.blue"
   * >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
   * >>> w = Writer(p, file_type="blue", sample_type="cf32", fs=1e6)
   * >>> _ = w.write(x)
   * >>> w.close()
   * >>> r = Reader(p)
   * >>> r.fs, r.fs_source            # the rate it converts through
   * (1000000.0, 'xdelta')
   * >>> r.seek_time(250e-6)             # 250 us at 1 MHz is sample 250
   * >>> r.position
   * 250
   * >>> np.array_equal(r.read(774), x[250:])
   * True
   * >>> r.close()
   * >>> raw = pathlib.Path(tmp.name) / "capture.raw"
   * >>> w = Writer(raw, 0.0, file_type="raw", sample_type="cf32",
   * ...            sidecar=False)   # no sidecar: nothing records a rate
   * >>> _ = w.write(x)
   * >>> w.close()
   * >>> h = Reader(raw, sample_type="cf32")
   * >>> h.fs, h.fs_source            # headerless: no rate declared
   * (0.0, 'none')
   * >>> try:                            # so a time cannot mean anything
   * ...     h.seek_time(250e-6)
   * ... except ValueError:
   * ...     print("refused")
   * refused
   * >>> h.seek(250)                  # ...the sample index still does
   * >>> h.position
   * 250
   * >>> h.close()
   * >>> tmp.cleanup()
   * @endcode
   */
int dp_wfm_reader_seek_time(dp_wfm_reader_state_t *state, double seconds);

  /**
   * @brief Tell a following read how to learn that a stop was requested.
   *
   * `read_follow()` blocks until data arrives; @p fn is what lets it stop
   * for a reason other than the capture ending. It is INJECTED rather than
   * hard-wired because a capture reader has no business depending on the
   * process interrupt primitive: doing so would put `dp_interrupt.c` on the
   * link line of every consumer of `wfm_reader_core`, and the policy is the
   * caller's anyway. doppler passes dp_interrupt_poll(); a test passes its own.
   *
   * NULL (the default) means the follow read never stops early -- only the
   * capture's end or a bounded budget finishes it.
   *
   * @p fn returns 0 for "go on", non-zero for "stop". The follow read asks
   * it only when it has returned everything the file holds, so a stop costs
   * no sample that is already there; it then returns 0 at once, with ending
   * ::DP_WFM_FOLLOW_INTERRUPTED. It does not wait for the writer.
   *
   * @param state  the reader.
   * @param fn     the stop predicate, polled once per wait slice; NULL
   *               removes it.
   *
   * @code
   * dp_wfm_reader_set_stop_fn (r, dp_interrupted);
   * @endcode
   */
  void dp_wfm_reader_set_stop_fn (dp_wfm_reader_state_t *state, int (*fn) (void));


  /** @brief Close the file, free the reader and its decoded keywords.
   *
   *  Every pointer the reader handed out (keywords, header fields, tags)
   *  dies with it.
   *
   *  @param state  the reader; NULL is a no-op. */
void dp_wfm_reader_destroy(dp_wfm_reader_state_t *state);

  /**
   * @brief Which keyword ::dp_wfm_reader_get_fc read the centre frequency from.
   *
   * A ::dp_wfm_fc_source_t. ::DP_WFM_FC_NONE means nothing was found, which is
   * the only way to tell a baseband capture (`fc` genuinely 0 Hz) from one
   * whose frequency this library could not locate — both report `fc == 0.0`.
   *
   * @param state  the reader.
   * @return a ::dp_wfm_fc_source_t value, fixed at open.
   */
int dp_wfm_reader_get_fc_source(const dp_wfm_reader_state_t *state);

  /**
   * @brief Which metadata ::dp_wfm_reader_get_fs read the sample rate from.
   *
   * A ::dp_wfm_fs_source_t. ::DP_WFM_FS_NONE means nothing carried a rate —
   * raw and CSV always, and any BLUE header whose `xdelta` is zero.
   *
   * @param state  the reader.
   * @return a ::dp_wfm_fs_source_t value, fixed at open.
   */
int dp_wfm_reader_get_fs_source(const dp_wfm_reader_state_t *state);

  /**
   * @brief Capture start time in seconds since the UNIX epoch, or 0.0.
   *
   * The `t0` of `t = t0 + n/fs`, belonging to the capture rather than to
   * whatever is reading it — hand it to `dp_sample_clock_track()` and a
   * replayed recording's timeline lands where the samples were taken, not
   * where they were played back.
   *
   * **0.0 does not mean 1970.** Check ::dp_wfm_reader_get_t0_source first:
   * ::DP_WFM_T0_NONE is "not found", which is the usual answer, including for
   * every capture doppler itself writes.
   *
   * @param state  the reader.
   * @return capture start (seconds since 1970-01-01 UTC), or 0.0 when none
   *         was found.
   */
double dp_wfm_reader_get_t0(const dp_wfm_reader_state_t *state);

  /**
   * @brief Where ::dp_wfm_reader_get_t0 read the capture start time from.
   *
   * A ::dp_wfm_t0_source_t. ::DP_WFM_T0_NONE is the common case and the one
   * that matters: a zero BLUE timecode means the field was never set, not
   * 1950-01-01, so a caller that skips this check dates every such capture
   * to 1950.
   *
   * @param state  the reader.
   * @return a ::dp_wfm_t0_source_t value, fixed at open.
   */
int dp_wfm_reader_get_t0_source(const dp_wfm_reader_state_t *state);

  /**
   * @brief Payload bytes left over after the last whole sample.
   *
   * A capture is a whole number of samples, so this is 0 for every file whose
   * declared sample type and mode match its content. Non-zero means one of
   * two things, and the reader cannot tell them apart:
   *
   * - the `sample_type`/`endian` hint is wrong for a headerless file type
   *   (reading a `ci16` file as `cf32` leaves a remainder unless the length
   *   happens to divide), or
   * - the capture is truncated — a recording that was cut mid-sample.
   *
   * Either way the leftover bytes are dropped: ::dp_wfm_reader_read stops at the
   * last complete sample.
   *
   * @warning **This is not a check for a wrong hint, and cannot be made into
   * one.** It only fires when the byte count fails to divide, so it is 0 for
   * every EVEN sample count -- which is most captures, and every
   * power-of-two one. Worse, a `ci32` file read as `cf32` is 8 bytes per
   * sample either way: the count divides at every length, `num_samples` is
   * correct, this reads 0, and every sample is wrong. It is a truncation
   * signal that a wrong hint sometimes also trips. Measured in doppler#1120;
   * the answer to a wrong hint is not to detect it afterwards but to stop
   * guessing -- pass `"auto"` (the default) and let the capture's own
   * sidecar name its type.
   *
   * 0 for a CSV file, which is delimited rather than strided; from a pipe, a
   * last line that the end cut off.
   *
   * @param state  the reader.
   * @return the leftover byte count, computed at open; for a pipe, once its end
   *         has been read.
   */
size_t dp_wfm_reader_get_trailing_bytes(const dp_wfm_reader_state_t *state);

  /**
   * @brief The read position, in samples from the first sample.
   *
   * The dual of `seek()`, and what every read advances: 0 at open and
   * after `reset()`, `num_samples` once the capture is
   * exhausted. Counted in samples rather than bytes so that it means the
   * same thing on a CSV, which has no fixed stride to divide by.
   *
   * @param state  the reader.
   * @return the index of the next sample a read will return.
   */
size_t dp_wfm_reader_get_position(const dp_wfm_reader_state_t *state);

  /**
   * @brief The detected file type.
   * @param state  the reader.
   * @return a dp_wfm_filetype_t value (raw, CSV, BLUE or SigMF), decided from
   *         the content at open; raw is also the fallback for a file nothing
   *         else recognised.
   */
int dp_wfm_reader_get_file_type(const dp_wfm_reader_state_t *state);
  /**
   * @brief The wire sample type being decoded.
   * @param state  the reader.
   * @return a ::dp_wfm_reader_stype_t index, 0..9 (complex five, then the
   *         scalar five). Read from the metadata for BLUE/SigMF (or an
   *         adopted sidecar); otherwise the constructor hint echoed back,
   *         or 0 (cf32) for a ::DP_WFM_READER_STYPE_AUTO hint with no
   *         sidecar. Never ::DP_WFM_READER_STYPE_AUTO.
   */
int dp_wfm_reader_get_sample_type(const dp_wfm_reader_state_t *state);
  /**
   * @brief Components per wire sample.
   * @param state  the reader.
   * @return a ::dp_wfm_mode_t: ::DP_WFM_MODE_COMPLEX or ::DP_WFM_MODE_SCALAR
   *         (a scalar capture reads back with Q exactly 0).
   */
int dp_wfm_reader_get_mode(const dp_wfm_reader_state_t *state);
  /**
   * @brief Byte order of the samples on the wire.
   * @param state  the reader.
   * @return 0 little-endian, 1 big-endian; from the metadata for BLUE and
   *         SigMF; for raw, from the sidecar when the type hint was
   *         ::DP_WFM_READER_STYPE_AUTO and one was adopted, else the
   *         constructor hint; meaningless for CSV.
   */
int dp_wfm_reader_get_endian(const dp_wfm_reader_state_t *state);
  /**
   * @brief Sample rate.
   * @param state  the reader.
   * @return Hz, or 0.0 when nothing declared one (raw/CSV without a
   *         sidecar); see ::dp_wfm_reader_get_fs_source.
   */
double dp_wfm_reader_get_fs(const dp_wfm_reader_state_t *state);
  /**
   * @brief Centre frequency.
   * @param state  the reader.
   * @return Hz, or 0.0 when nothing declared one -- ambiguous with a true
   *         baseband capture; see ::dp_wfm_reader_get_fc_source.
   */
double dp_wfm_reader_get_fc(const dp_wfm_reader_state_t *state);
  /**
   * @brief Total samples in the capture.
   *
   * BLUE takes it from the header's `data_size`; raw and SigMF divide the
   * payload length by the sample stride. A CSV is counted by a full scan on
   * the first call (exact, and the read position is restored); later calls
   * are free. A pipe's is known from a finished BLUE file's header, and
   * otherwise once a read has met the end.
   *
   * @param state     the reader.
   * @param[out] out  receives the sample count, 0 when it is refused.
   * @return ::DP_OK, or ::DP_ERR_INVALID for a pipe whose length is not known
   *         yet.
   */
int dp_wfm_reader_get_num_samples(const dp_wfm_reader_state_t *state, size_t *out);
  /**
   * @brief Output capacity for one ::dp_wfm_reader_read_follow of @p n.
   *
   * Returns the caller's ask, NOT what is available now: the binding sizes
   * the output before the blocking read starts, so "available now" would
   * hand the wait a zero-length buffer.
   *
   * @param state  the reader (unused).
   * @param n      the requested sample count.
   * @return @p n.
   */
size_t dp_wfm_reader_read_follow_max_out(dp_wfm_reader_state_t *state, size_t n);
/**
 * @brief ::dp_wfm_reader_read_follow_max_out, of the checked form.
 * @param state  the reader (unused).
 * @param n      the requested sample count.
 * @return @p n.
 */
size_t dp_wfm_reader_read_follow_checked_max_out(dp_wfm_reader_state_t *state, size_t n);
/**
 * @brief Read from a capture that is still being written.
 *
 * Blocks until whole samples arrive. A short result does not mean
 * end-of-file the way ::dp_wfm_reader_read's does -- the reader waits.
 * **Zero means there is no more to wait for**: the call does not come back
 * for "not yet". ::dp_wfm_reader_get_ending says why: the writer closed, a
 * stop was requested, or a bounded wait ran out.
 *
 * Polls the file once per interrupt slice. Data already on disk is returned
 * before any stop is honored; in a pipe it stays there for the next call.
 * Only whole samples are consumed, so a writer flushing mid-sample cannot
 * desynchronize the stream. For a BLUE capture
 * the end is the writer patching `data_size` at close; raw, CSV and SigMF
 * carry no end marker, so only a stop or a bounded budget ends their wait.
 *
 * A CSV capture is followed as ::dp_wfm_reader_read reads it, line by line,
 * and gives the same samples (#2658). Its unit is a complete line: one
 * the writer has not finished with a newline is left unread until it is,
 * and a complete line that does not parse stops the read there, as it
 * stops ::dp_wfm_reader_read, so the follow then waits.
 *
 * A pipe does say when it ends: when the sender closes, this returns 0 with
 * ending ::DP_WFM_FOLLOW_EOF, whatever the file type.
 *
 * A pipe that can't be read, and a line of CSV in it that is no sample, are
 * not its end: the samples before them come first, and the next call refuses.
 * A last line that the end cut off counts as ::dp_wfm_reader_get_trailing_bytes.
 *
 * @param state    the reader.
 * @param n        the most samples to return (`count` in Python).
 * @param out      destination, at least @p max_out samples.
 * @param max_out  capacity of @p out; caps @p n.
 * @param status  on a refusal, receives why: ::DP_ERR_RECV where the pipe
 *                could not be read, ::DP_ERR_INVALID for the line.
 * @param why     on a refusal, receives a sentence that says after how many
 *                samples; it is the reader's, good until its next read.
 * @return samples written (at most min(@p n, @p max_out)), or 0 when the
 *         capture ended -- then ::dp_wfm_reader_get_ending says why. Also 0,
 *         with ending ::DP_WFM_FOLLOW_NONE, if @p n or @p max_out is 0.
 *         In C `SIZE_MAX` on a refusal.
 *
 * @code
 * >>> import pathlib, tempfile
 * >>> import numpy as np
 * >>> from doppler.wfm import Reader, Writer
 * >>> tmp = tempfile.TemporaryDirectory()
 * >>> p = pathlib.Path(tmp.name) / "capture.blue"
 * >>> x = np.zeros(8, dtype=np.complex64)
 * >>> with Writer(p, file_type="blue", sample_type="ci16", fs=2.4e6) as w:
 * ...     _ = w.write(x)
 * >>> r = Reader(p)
 * >>> total = 0
 * >>> while len(block := r.read_follow(4)):   # 0 only when the capture ends
 * ...     total += len(block)
 * >>> total, r.ending
 * (8, 'eof')
 * >>> r.close()
 * >>> tmp.cleanup()
 * @endcode
 */
size_t dp_wfm_reader_read_follow_checked(dp_wfm_reader_state_t *state, size_t n, float _Complex *out, size_t max_out, int *status, const char **why);

/**
 * @brief ::dp_wfm_reader_read_follow_checked without the status and the
 *        sentence.
 *
 * A broken pipe gives 0 as its end does, and ::dp_wfm_reader_get_ending tells
 * them apart.
 *
 * @param state    the reader.
 * @param n        the most samples to return.
 * @param out      destination, at least @p max_out samples.
 * @param max_out  capacity of @p out; caps @p n.
 * @return samples written, or 0: then ask ::dp_wfm_reader_get_ending.
 */
size_t dp_wfm_reader_read_follow(dp_wfm_reader_state_t *state, size_t n, float _Complex *out, size_t max_out);
/**
 * @brief How long ::dp_wfm_reader_read_follow waits for data.
 * @param state  the reader.
 * @return the budget in ms; 0 (the default) means wait forever.
 */
uint32_t dp_wfm_reader_get_follow_timeout_ms(const dp_wfm_reader_state_t *state);
/**
 * @brief Bound the wait for data in ::dp_wfm_reader_read_follow.
 *
 * A finite budget fires during any ordinary quiet patch, so leave it 0 for
 * a stream with no end. When it expires the read
 * returns 0 with ending ::DP_WFM_FOLLOW_TIMEOUT.
 *
 * @param state  the reader.
 * @param val    budget in ms, per call; 0 waits forever.
 */
void dp_wfm_reader_set_follow_timeout_ms(dp_wfm_reader_state_t *state, uint32_t val);
/**
 * @brief Why the last ::dp_wfm_reader_read_follow came back empty.
 * @param state  the reader.
 * @return a ::dp_wfm_follow_end_t; ::DP_WFM_FOLLOW_NONE before the first
 *         follow read and after any that returned samples.
 */
int dp_wfm_reader_get_ending(const dp_wfm_reader_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_READER_H */
