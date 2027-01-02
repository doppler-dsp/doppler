/**
 * @file wfm_writer_core.h
 * @brief Output file types for generated IQ: raw / csv / BLUE-1000 + SigMF meta.
 *
 * A streaming writer over a FILE* that serialises cf32 blocks into one of three
 * on-disk file types, in the chosen wire sample type and byte order. The fourth
 * file-type, SigMF, writes its samples as `raw` (into `<base>.sigmf-data`) and
 * pairs with a sidecar `<base>.sigmf-meta` JSON from dp_wfm_sigmf_meta_json().
 *
 * A writer opened by PATH (dp_wfm_writer_create) emits that sidecar itself, at
 * close, so `sigmf` produces a readable pair with no further work — and for
 * that reason it REQUIRES a path ending in `.sigmf-data`, since both halves
 * of a SigMF capture are found by name. A writer opened on a FILE*
 * (dp_wfm_writer_open) has no name to derive the sidecar's from, so the caller
 * owns it — that is the path wfmgen and Composer take, and it is also how
 * they attach their per-segment annotations.
 *
 * The same mechanism keeps `raw` and `csv` interpretable. Both containers
 * take `fs`, `fc` and `t0` at construction and have nowhere to store them,
 * and until now simply discarded them — handing back a file that not even its
 * author could interpret afterwards. A path-opened raw/CSV writer therefore
 * gets a `<path>.sigmf-meta` sidecar too (`sidecar=false` opts out). It is
 * SigMF-SHAPED, not a SigMF capture: the name is appended rather than swapped
 * so it cannot collide with a real pair's metadata (see dp_wfm_meta_path), and
 * for CSV `core:datatype` names the value domain the samples were quantised
 * to rather than a byte layout. BLUE gets none — its header already carries
 * all three, and a second copy is only somewhere for them to drift.
 *
 * Axes (orthogonal to the file type):
 *   - sample_type (wavegen order): 0 cf32, 1 cf64, 2 ci32, 3 ci16, 4 ci8.
 *     Integer types quantise full-scale ±1.0 (ci32 2^31-1, ci16 32767, ci8 127).
 *   - endian: 0 little, 1 big (csv is text, so endian is ignored there).
 *
 * @code
 * // ..., fs, fc, total, t0 — 0.0 for t0 means "no capture time known",
 * // which leaves the BLUE timecode field unset rather than dating the
 * // capture to 1970.
 * dp_wfm_writer_state_t *w =
 *     dp_wfm_writer_open(fp, DP_WFM_FT_BLUE, 3, 0, 1e6, 2.4e9, 4096, 0.0);
 * dp_wfm_writer_write(w, iq, 4096);
 * dp_wfm_writer_close(w);   // patches the BLUE data_size from the actual count
 * @endcode
 */
#ifndef DP_WFM_WRITER_H
#define DP_WFM_WRITER_H

#include <stdbool.h>
#include <stdio.h>

#include "doppler/clib_common.h"
#include "doppler/wfm/wfm_compose.h" /* dp_wfm_segment_t for SigMF annotations */
#include "doppler/dp_interrupt_guard/dp_interrupt_guard_core.h" /* jm:depends_on dp_interrupt_guard */

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Output file type. */
typedef enum
{
  DP_WFM_FT_RAW  = 0, /**< interleaved I/Q, no header. */
  DP_WFM_FT_CSV  = 1, /**< text, one complex sample per line. */
  DP_WFM_FT_BLUE = 2, /**< X-Midas/REDHAWK BLUE type-1000 (512-byte header). */
  DP_WFM_FT_SIGMF
  = 3 /**< samples as raw; metadata via dp_wfm_sigmf_meta_json(). */
} dp_wfm_filetype_t;

/** @brief Opaque writer handle (struct defined in wfm_writer_core.c). */
typedef struct dp_wfm_writer_state dp_wfm_writer_state_t;


/**
 * @brief Open a writer on an already-open stream.
 * @param fp            destination (binary mode for raw/blue; text-safe for csv).
 * @param ft            file type; SIGMF is treated as RAW here.
 * @param sample_type   wire type (wavegen order); see file header.
 * @param endian        0 little, 1 big (ignored for csv).
 * @param fs            sample rate (Hz) — BLUE xdelta = 1/fs. Pass 0.0 for
 *                      "not known", which writes xdelta 0 and omits SigMF's
 *                      core:sample_rate rather than claiming a rate.
 * @param fc            centre frequency (Hz). BLUE records it as a `FREQ`
 *                      keyword — see dp_wfm_writer_create; raw and CSV have
 *                      nowhere to put it and drop it.
 * @param total_samples expected complex-sample count for the BLUE header
 *                      (0 if unknown; close() patches the actual count when fp
 *                      is seekable).
 * @param t0_unix_sec   capture start, seconds since the UNIX epoch, or
 *                      ::DP_WFM_TIMECODE_UNSET (0.0) if unknown. BLUE stores
 *                      it as a J1950 timecode, SigMF as `core:datetime`; raw
 *                      and CSV have nowhere to put it and drop it. A zero
 *                      stays an unset field — it is never written as 1970.
 * @return Writer handle, or NULL on bad args / allocation. BLUE writes its
 *         512-byte header here.
 */
dp_wfm_writer_state_t *dp_wfm_writer_open(FILE *fp, dp_wfm_filetype_t ft, int sample_type,
                             int endian, double fs, double fc,
                             size_t total_samples, double t0_unix_sec);

/**
 * @brief Convert and write a block of samples.
 *
 * Takes `complex64` at unit scale and emits it in the writer's wire type.
 * Call as many times as you like; the capture is the concatenation.
 *
 * @param state  The writer; NULL writes nothing and returns 0.
 * @param x      Samples at unit full scale (±1.0 per axis), times the gain
 *               set by dp_wfm_writer_set_gain() / `headroom`.
 * @param x_len  Number of complex samples in @p x.
 * @return the number of samples the call took: @p x_len on success. Python
 *         raises `OSError` when a write failed (a full disk, a quota), with
 *         the system's reason, the file's name and how many samples the file
 *         holds; that can be less than the calls took, by what was still in a
 *         buffer. In C a failed write returns fewer, so the caller has to
 *         check it: `errno` says why, dp_wfm_writer_error() what there is of
 *         the capture. The failure is final: no later call takes a sample.
 *
 * @code
 * >>> import pathlib, tempfile
 * >>> from doppler.wfm import Composer, Reader, Segment, Writer
 * >>> tmp = tempfile.TemporaryDirectory()
 * >>> p = pathlib.Path(tmp.name) / "capture.blue"
 * >>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
 * >>> with Writer(p, file_type="blue", sample_type="ci16",
 * ...             fs=2.4e6, fc=1.2e9) as w:
 * ...     w.write(x)
 * 1024
 * >>> r = Reader(p)
 * >>> r.fs, r.fc, r.num_samples
 * (2400000.0, 1200000000.0, 1024)
 * >>> r.close()
 * >>> tmp.cleanup()   # directory and contents removed
 * @endcode
 */
size_t dp_wfm_writer_write(dp_wfm_writer_state_t *state, const float _Complex *x, size_t x_len);

/**
 * @brief What a failed write has left of the capture, as a sentence.
 *
 * `errno` says why the write failed. This says what is in the file: the number
 * of whole samples, which close() also puts into a BLUE header. CSV, an output
 * that is no file, and a stream that was not empty at open() get no number.
 *
 * @param state  The writer.
 * @return the sentence, or NULL as long as no write has failed. It belongs to
 *         the writer and is valid until close().
 *
 * @code
 * FILE *fp = tmpfile (); // or fopen ("cap.blue", "wb")
 * dp_wfm_writer_state_t *w
 *     = dp_wfm_writer_open (fp, DP_WFM_FT_BLUE, 3, 0, 1e6, 2.4e9, 0, 0.0);
 * float _Complex x[256] = { 0 };
 * if (dp_wfm_writer_write (w, x, 256) < 256)
 *   {
 *     perror ("cap.blue");            // why: No space left on device
 *     puts (dp_wfm_writer_error (w)); // what the file holds
 *   }
 * if (dp_wfm_writer_close (w) != 0)
 *   perror ("cap.blue"); // a small write fails only here
 * fclose (fp);
 * @endcode
 */
const char *dp_wfm_writer_error(const dp_wfm_writer_state_t *state);

/**
 * @brief Attach a BLUE extended-header keyword (a tag/value pair).
 *
 * Keywords are buffered and written as one block by dp_wfm_writer_close(), after
 * the data — the layout BLUE §3.3 recommends for streaming, since the total
 * data size is not known until the stream ends. `ext_start`/`ext_size` are
 * patched into the HCB at the same time. Call as many times as you like,
 * before or between writes; order is preserved, and duplicate tags are
 * allowed (the format permits them).
 *
 * @param w     an open BLUE writer (any other file type returns an error —
 *              only BLUE has an extended header).
 * @param tag   NUL-terminated tag, 1..255 characters. Upper-case is strongly
 *              preferred: lower-case has limited support across the Midas
 *              baselines.
 * @param type  element type code — `B`/`I`/`L`/`X` (8/16/32/64-bit integer),
 *              `F`/`D` (32/64-bit float), or `A` (ASCII string, variable
 *              length in keyword context). `O`/`P`/`N` are not permitted in
 *              keywords and are rejected.
 * @param value @p count elements in host byte order; for `A`, @p count
 *              characters (no NUL is written or required).
 * @param count element count; must be non-zero.
 * @return 0 on success, non-zero if the file type is not BLUE, the arguments
 *         are invalid, or the buffer could not grow.
 *
 * @code
 * double fc = 1.2345e9;
 * dp_wfm_writer_add_keyword(w, "F_C", 'D', &fc, 1);
 * dp_wfm_writer_add_keyword(w, "COMMENT", 'A', "10 dB pad", 9);
 * dp_wfm_writer_close(w);   // keywords land after the data, HCB patched
 * @endcode
 */
int dp_wfm_writer_add_keyword(dp_wfm_writer_state_t *w, const char *tag, char type,
                          const void *value, size_t count);

/**
 * @brief Annotate the capture with a scene's sources: the SigMF sidecar
 *        close() writes gets one annotation per source per instance.
 *
 * The rows come from the same builder `wfmgen` and `Composer.to_sigmf()` use
 * (dp_wfm_sigmf_meta_json()), with this writer's own sample type, rate,
 * centre frequency and start, so the sidecar has one source for every field:
 * a frequency edge is `fc + freq +- bandwidth/2` with THIS writer's `fc`.
 * The scene is read at close, not here, because a data source's annotation
 * is final only once it has been rendered. Its sample offsets index the
 * scene's own samples, so write the scene's samples from the capture's first
 * sample. A second call replaces the scene (doppler#2564).
 *
 * @param state a writer opened by path that writes a sidecar: `sigmf`, or
 *              `raw`/`csv` with its SigMF-shaped sidecar.
 * @param scene the composer whose samples this capture holds. It is read at
 *              close, so it must still be alive then: a C caller keeps it
 *              alive itself; the Python binding keeps a reference for you.
 * @return DP_OK, or DP_ERR_INVALID for a NULL argument, a BLUE writer (its
 *         header has no annotations) or a writer with no sidecar (opened on
 *         a FILE*, or with the sidecar turned off).
 */
int dp_wfm_writer_annotate(dp_wfm_writer_state_t *state, const dp_wfm_compose_state_t * scene);

/**
 * @brief Flush, patch the BLUE data_size from the actual count (if seekable),
 *        write any attached extended-header keywords, and free the writer
 *        (does not close the FILE*).
 *
 * A writer from dp_wfm_writer_create() owns its FILE and closes it here,
 * then writes its SigMF / SigMF-shaped sidecar if it has one.  The writer
 * is freed whatever the status.
 *
 * After a failed write the capture is finished all the same, as far as the
 * disk allows: the samples in the file can be read, the BLUE header has their
 * number, and the sidecar is written without annotations, or not at all if
 * there is no room for it. Keywords of the extended header are left out. A CSV
 * file opened by path is cut back to its last whole line; on a stream given to
 * dp_wfm_writer_open() the last line may be half a one.
 *
 * @param w  The writer; NULL is a no-op returning 0.
 * @return 0 on success, non-zero on a write/seek error (including any
 *         earlier failed write, or a failed sidecar), with `errno` from the
 *         first failure.
 */
int dp_wfm_writer_close(dp_wfm_writer_state_t *w);

/**
 * @brief Finalise and free — the object binding's fallible destructor.
 *
 * Identical to dp_wfm_writer_close(); the object shape (gh-541) generates a
 * Python close() from this that raises when it returns non-zero, so the
 * finaliser's status reaches the caller and out of a `with` block. C callers
 * may use either name.
 *
 * @param state  The writer; NULL is a no-op returning 0.
 * @return 0 on success, non-zero on a write/seek error during finalisation.
 */
int dp_wfm_writer_destroy(dp_wfm_writer_state_t *state);

/* ── clip detection ───────────────────────────────────────────────────────
 * Full-scale is ±1.0 per axis; integer wire types saturate to it. The writer
 * always tracks the running peak |I|/|Q| (a fused max, free in the write loop),
 * so peak > 1.0 means an integer capture clipped — and the remedy is exactly
 * ceil(20*log10(peak)) dB of headroom. The per-component clipped *fraction* is
 * the one extra per-sample compare, so it is opt-in via
 * dp_wfm_writer_track_clipping(); off, clip_fraction() returns 0. Float types
 * (cf32/cf64) never clip but still report a peak. Call after writing. */

/**
 * @brief Enable the per-component clip *counter* (off by default; peak is
 *        always on).  Only writes made after enabling are counted.
 * @param state  The writer; NULL is a no-op.
 * @param on     Non-zero to count clipped components, 0 to stop.
 */
void dp_wfm_writer_track_clipping(dp_wfm_writer_state_t *state, int on);

/* ── headroom ──────────────────────────────────────────────────────────────
 * A common output gain applied to every sample just before quantisation, so
 * peaks fit under full-scale. `--headroom H` (dB) backs the composite off to
 * −H dBFS: gain = 10^(−H/20). It is a single scale, so it does not change any
 * power ratio (SNR is invariant); it only moves the absolute level. Default
 * gain 1.0 (H = 0) is a bit-exact no-op (×1.0), so output stays byte-identical.
 * Floats scale too (they just never clip); peak/clip tracking sees the scaled
 * values. */

/**
 * @brief Set the output gain (linear; default 1.0). For headroom H dB pass
 *        10^(−H/20).  Stored as float; applies to later writes only.
 * @param w     The writer; NULL is a no-op.
 * @param gain  Linear amplitude scale applied before quantization.
 */
void dp_wfm_writer_set_gain(dp_wfm_writer_state_t *w, double gain);

/** @brief Largest per-axis magnitude max(|I|,|Q|) written so far (pre-clip,
 *  after gain; full-scale 1.0). > 1.0 ⇒ integer output clipped;
 *  peak_dBFS = 20*log10(peak).
 *  @param w  The writer; NULL returns 0.0.
 *  @return The peak, 0.0 before anything is written. */
double dp_wfm_writer_peak(const dp_wfm_writer_state_t *w);

/** @brief Fraction (0..1) of I/Q components the integer quantizer
 *  saturated. Always 0 unless dp_wfm_writer_track_clipping() was enabled.
 *  @param w  The writer; NULL returns 0.0.
 *  @return Clipped components / components quantised while tracking was on
 *          (one per sample for a real type, two for a complex one), 0.0
 *          before any such write. Writes made with tracking off count in
 *          neither, so enabling it mid-stream measures only what follows. */
double dp_wfm_writer_clip_fraction(const dp_wfm_writer_state_t *w);

/**
 * @brief Open a capture for writing.
 *
 * Streams `complex64` blocks to disk in the chosen file type, wire sample type
 * and byte order, quantising to full scale (±1.0) for the integer types.
 * Finish with close(): a BLUE capture's `data_size` and extended header are
 * only written there, so a capture that is never closed is incomplete.
 *
 * @param path        where to write -- a `str` or any `os.PathLike` from
 *                    Python. For `file_type="sigmf"` this MUST end in
 *                    `.sigmf-data`: a SigMF capture is a
 *                    `<base>.sigmf-data` + `<base>.sigmf-meta` pair found by
 *                    name, and close() writes the sidecar beside it.
 * @param file_type   `"raw"` (headerless interleaved I/Q), `"csv"` (one
 *                    `I,Q` line per sample), `"blue"` (self-describing
 *                    X-Midas/REDHAWK type-1000) or `"sigmf"`. BLUE and SigMF
 *                    record `fs`/`fc`/`t0` in the capture itself; raw and CSV
 *                    have nowhere to put them and keep them in the
 *                    `sidecar` instead.
 * @param sample_type wire type: `"cf32"`, `"cf64"`, `"ci32"`, `"ci16"` or
 *                    `"ci8"`. The integer types quantise ±1.0 to full scale
 *                    and can clip -- see track_clipping()/peak_dbfs.
 * @param endian      `"le"` or `"be"`; ignored for CSV, which is text.
 * @param fs          sample rate (Hz), and REQUIRED -- there is no default.
 *                    BLUE stores it as `xdelta = 1/fs`, SigMF and the raw/CSV
 *                    `sidecar` as `core:sample_rate`. Pass 0.0 to say the
 *                    rate is
 *                    not known: that writes `xdelta = 0` and omits
 *                    `core:sample_rate`, where a defaulted value would have
 *                    written a rate nobody supplied into a file that
 *                    outlives the process.
 * @param fc          centre frequency (Hz). BLUE records it as a `FREQ`
 *                    keyword, SigMF as `captures[0]["core:frequency"]`, raw
 *                    and CSV in the `sidecar`. 0.0 writes nothing, in every
 *                    one of them -- absent is how this library says "not
 *                    stated", which is what `Reader.fc_source` reports back.
 * @param total       expected sample count, for the BLUE header; close()
 *                    patches the real count, so 0 is fine when unknown.
 * @param headroom    dB of output backoff (gain = 10^(-H/20)) applied before
 *                    quantisation. A single scale, so it does not change any
 *                    power ratio -- only the absolute level. 0 is a bit-exact
 *                    no-op.
 * @param t0          capture start, seconds since the UNIX epoch. Optional
 *                    where `fs` is required, because a capture with no
 *                    wall-clock anchor is still readable and one with no
 *                    rate is not. BLUE stores it as a J1950 timecode, SigMF
 *                    as `captures[0]["core:datetime"]`, raw and CSV in the
 *                    `sidecar`.
 *                    0.0 means unset and stays unset -- it is never written
 *                    as 1970. `Reader.t0` / `Reader.t0_source` read it back.
 * @param sidecar     write a `<path>.sigmf-meta` JSON beside a `"raw"` or
 *                    `"csv"` capture, recording the `fs`, `fc` and `t0` those
 *                    containers have nowhere to keep. On by default: the
 *                    caller already supplied the values at construction, and
 *                    dropping them on the floor left a file nobody -- its own
 *                    author included -- could interpret. Only what was
 *                    actually stated is written; nothing is invented. It is
 *                    SigMF-SHAPED, not a SigMF capture: the spec pairs
 *                    `.sigmf-data`, so the name is APPENDED rather than
 *                    swapped (`cap.raw` -> `cap.raw.sigmf-meta`), which keeps
 *                    it 1:1 with its data file and unable to collide with a
 *                    real capture's metadata. Ignored for `"blue"` (its
 *                    header already carries all three) and for `"sigmf"`,
 *                    where the sidecar is half the capture and cannot be
 *                    turned off. Pass false when an extra file beside the
 *                    capture would break a downstream glob.
 * @return a writer, or NULL if the path cannot be opened for writing (or is
 *         a SigMF path not ending in `.sigmf-data`).
 *
 * @code
 * >>> import pathlib, tempfile
 * >>> import numpy as np
 * >>> from doppler.wfm import Reader, Writer
 * >>> tmp = tempfile.TemporaryDirectory()
 * >>> p = pathlib.Path(tmp.name) / "capture.blue"
 * >>> x = np.arange(1024, dtype=np.complex64) / 1024.0
 * >>> with Writer(p, file_type="blue", sample_type="cf32",
 * ...             fs=2.4e6, fc=1.2e9) as w:
 * ...     w.write(x)                              # samples in
 * ...     w.add_keyword("COMMENT", "A", "demo")   # tag the header
 * 1024
 * >>> p.exists()
 * True
 * >>> with Reader(p) as r:                    # everything round-trips
 * ...     back = r.read(len(x))
 * ...     r.fs, r.fc, r.num_samples, r.keywords["COMMENT"]
 * (2400000.0, 1200000000.0, 1024, 'demo')
 * >>> bool(np.array_equal(back, x))
 * True
 *
 * A raw capture has nowhere to put `fs`/`fc`, so they go beside it:
 *
 * >>> q = pathlib.Path(tmp.name) / "capture.raw"
 * >>> with Writer(q, fs=2.4e6, fc=1.2e9) as w:
 * ...     w.write(x)
 * 1024
 * >>> (q.parent / "capture.raw.sigmf-meta").exists()
 * True
 * >>> tmp.cleanup()
 * @endcode
 */
dp_wfm_writer_state_t *dp_wfm_writer_create(const char *path, double fs, int file_type, int sample_type, int endian, double fc, size_t total, double headroom, double t0, bool sidecar);

/**
 * @brief Write a complete 512-byte BLUE/Platinum type-1000 Header Control Block.
 *
 * Used for the `blue` file type — both attached (the writer calls this with
 * `data_start = 512`, `detached = 0`, then streams the data after it) and
 * detached (the caller writes the data to a separate `.det` file and this HCB to
 * a `.hdr` file with `data_start = 0`, `detached = 1`). Every standard field is
 * written; the header byte order follows `endian`.
 *
 * @param fp            destination (binary).
 * @param sample_type   wire type (wavegen order) → BLUE format char C{B,I,L,F,D}.
 * @param endian        0 little (`EEEI`) / 1 big (`IEEE`).
 * @param fs            sample rate (Hz) → `xdelta = 1/fs`. A zero writes
 *                      `xdelta = 0`, the header's own way of saying the rate
 *                      is not known.
 * @param fc            centre frequency (Hz). Type 1000 has no HCB field for
 *                      it, so a non-zero value is written as an ASCII
 *                      `FREQ=<value>` pair in the HCB keyword area.
 * @param data_start    `data_start` field: 512 attached, 0 detached.
 * @param total_samples complex-sample count → `data_size`.
 * @param detached      non-zero sets the HCB `detached` flag.
 * @param t0_unix_sec   capture start in UNIX seconds → the `timecode` field
 *                      at byte 56, converted to the J1950 epoch BLUE counts
 *                      from. ::DP_WFM_TIMECODE_UNSET (0.0) leaves the field
 *                      zero, which is what a reader tests for; it does not
 *                      write 1970 (nor 1950).
 * @return 0 on success, non-zero on a write error.
 */
int dp_wfm_blue_write_hcb(FILE *fp, int sample_type, int endian, double fs,
                       double fc, double data_start, size_t total_samples,
                       int detached, double t0_unix_sec);

/**
 * @brief Build a SigMF `.sigmf-meta` JSON document for a generated capture.
 *
 * `global` carries core:datatype (from sample_type+endian, e.g. "ci16_le"),
 * core:version "1.0.0", a wfmgen description/author, and core:sample_rate
 * *if* `fs` is non-zero. `captures` is a single capture at sample 0 /
 * frequency `fc`, carrying core:datetime *if* `t0_unix_sec` is set.
 * `annotations` has one entry per composer segment — sample span, frequency
 * edges (fc + freq ± bandwidth/2, bandwidth ≈ fs/sps for symbol/chip types),
 * a core:label of the waveform type, and custom `wfmgen:*` parameters.
 *
 * Both optional keys are OMITTED rather than defaulted when their input is
 * unset. SigMF 1.0.0 requires only core:datatype and core:version in
 * `global`, so an absent sample rate is legal — and it is the honest answer,
 * where a fabricated one is a number a downstream tool will act on.
 *
 * @param sample_type wire type (wavegen order) — with @p endian this becomes
 *                    core:datatype, e.g. `"ci16_le"`.
 * @param endian      0 little, 1 big.
 * @param fs          sample rate (Hz). 0.0 means "not stated by the caller",
 *                    and is then DERIVED from @p segs when they carry one and
 *                    agree on it — the annotations below are already computed
 *                    from each segment's own `fs`, so omitting
 *                    `core:sample_rate` would withhold a rate this document
 *                    demonstrably knows. Segments that disagree leave it
 *                    unstated (no single rate is true of the stream), as does
 *                    a NULL @p segs. A non-zero @p fs always wins: a caller
 *                    rendering at a resampled rate is describing the FILE.
 * @param fc          centre frequency (Hz) → `captures[0]["core:frequency"]`.
 * @param t0_unix_sec capture start in UNIX seconds, or
 *                    ::DP_WFM_TIMECODE_UNSET.
 *                    Rendered as extended ISO 8601 (`core:datetime` requires
 *                    the separators; doppler's filename stamps do not).
 * @param segs        composer segments to annotate, or NULL for none.
 * @param n_segs      number of entries in @p segs.
 * @return malloc'd JSON string (caller frees), or NULL on allocation failure.
 */
char *dp_wfm_sigmf_meta_json(int sample_type, int endian, double fs, double fc,
                          double t0_unix_sec, const dp_wfm_segment_t *segs,
                          size_t n_segs);

/**
 * @brief dp_wfm_sigmf_meta_json() plus the two things a caller can add to it.
 *
 * The same document, from the same code — this IS the implementation and
 * dp_wfm_sigmf_meta_json() is the call with both extras absent. It exists so an
 * events sidecar (dp_event_log/dp_event_log_core.h) is this emitter with
 * annotations of its own, rather than a second builder free to spell
 * `global` and `captures`, and their omit-when-unknown rules, differently.
 *
 * @param sample_type       wire type (wavegen order) -> `core:datatype`.
 * @param endian            0 little, 1 big.
 * @param fs                sample rate (Hz); 0.0 derives from @p segs or is
 *                          omitted -- see dp_wfm_sigmf_meta_json().
 * @param fc                centre frequency (Hz) -> `captures[0]`.
 * @param t0_unix_sec       capture start, or ::DP_WFM_TIMECODE_UNSET.
 * @param segs              composer segments to annotate, or NULL for none.
 * @param n_segs            number of entries in @p segs.
 * @param extra_global_json a JSON OBJECT whose members are merged into
 *                          `global`, or NULL. A member replaces a key already
 *                          there rather than duplicating it. Text that is not
 *                          a JSON object is ignored.
 * @param annotations       JSON object strings appended to `annotations`
 *                          after the segments', or NULL. A string that does
 *                          not parse as an object is skipped, not fatal.
 * @param n_ann             number of entries in @p annotations.
 * @return malloc'd JSON string (caller frees), or NULL on allocation failure.
 */
char *dp_wfm_sigmf_meta_json_ex(int sample_type, int endian, double fs, double fc,
                             double t0_unix_sec, const dp_wfm_segment_t *segs,
                             size_t n_segs, const char *extra_global_json,
                             const char *const *annotations, size_t n_ann);

/* No wfm_writer_reset: the object declares `no_reset` (gh-542), so jm emits no
   reset() binding and no call site. A writer has nothing coherent to reset --
   the samples are on disk and the written count drives the BLUE data_size patch
   -- so the method is absent rather than a no-op or a raise. */
/**
 * @brief Fraction (0..1) of I/Q components that saturated: the `clip_fraction`
 *        property, identical to dp_wfm_writer_clip_fraction().
 * @param state  The writer; NULL returns 0.0.
 * @return 0.0 unless dp_wfm_writer_track_clipping() was enabled before
 *         writing.
 */
double dp_wfm_writer_get_clip_fraction(const dp_wfm_writer_state_t *state);
/**
 * @brief Largest per-axis magnitude written so far, in dBFS: the
 *        `peak_dbfs` property.
 *
 * Full scale is 0 dBFS, so a value above 0 on an integer wire type means
 * the capture clipped, and `ceil(peak_dbfs)` dB of headroom is the remedy.
 *
 * @param state  The writer.
 * @return `20*log10(dp_wfm_writer_peak())`, or -INFINITY before anything
 *         is written.
 */
double dp_wfm_writer_get_peak_dbfs(const dp_wfm_writer_state_t *state);
/**
 * @brief Whether the integer quantizer saturated any component: the
 *        `clipped` property.
 *
 * Always tracked (no opt-in), and taken from the quantizer's own verdict
 * rather than the peak, so -1.0 (exact on an integer type) does not count
 * while +1.0 (one code past full scale) does.  Always false for float wire
 * types, which cannot clip.
 *
 * @param state  The writer; NULL returns false.
 * @return true once any written component saturated.
 */
bool dp_wfm_writer_get_clipped(const dp_wfm_writer_state_t *state);
/**
 * @brief Write a 512-byte BLUE type-1000 header to a file by path.
 *
 * Opens @p path for writing (truncating it), writes the HCB through
 * dp_wfm_blue_write_hcb(), and closes it.  The Python `write_blue_header`
 * function raises when this returns non-zero.
 *
 * @param path         Destination file; created or truncated.
 * @param fs           Sample rate (Hz) -> `xdelta = 1/fs`; 0.0 writes
 *                     `xdelta = 0` (rate unknown).
 * @param sample_type  Wire type (wavegen order; see the file header).
 * @param endian       0 little, 1 big.
 * @param fc           Center frequency (Hz); non-zero adds a `FREQ`
 *                     keyword in the HCB keyword area.
 * @param data_start   `data_start` field: 512 attached, 0 detached.
 * @param total        Complex-sample count -> `data_size`.
 * @param detached     Non-zero sets the HCB `detached` flag.
 * @param t0           Capture start in UNIX seconds, or
 *                     ::DP_WFM_TIMECODE_UNSET (0.0) to leave the timecode
 *                     unset.
 * @return 0 on success, -1 if the file cannot be opened, a write fails or
 *         the close fails.
 */
int dp_write_blue_header(const char *path, double fs, int sample_type, int endian, double fc, double data_start, size_t total, int detached, double t0);
/**
 * @brief Make written samples durable and observable, without finishing.
 *
 * Leaves the file on a sample boundary -- write() emits whole samples, so
 * a flush BETWEEN write calls is what lets a follower read the capture
 * without meeting a partial one. Raises `OSError` if this or any earlier
 * write failed; a capture is not complete until close().
 *
 * @param state  The writer.
 * @return 0 on success, -1 for a NULL writer, an earlier write error on the
 *         stream, or a failed fflush(), with `errno` from the first failure.
 *
 * @code
 * >>> import pathlib, tempfile
 * >>> import numpy as np
 * >>> from doppler.wfm import Reader, Writer
 * >>> tmp = tempfile.TemporaryDirectory()
 * >>> p = pathlib.Path(tmp.name) / "live.blue"
 * >>> w = Writer(p, file_type="blue", sample_type="ci16", fs=2.4e6)
 * >>> _ = w.write(np.zeros(16, dtype=np.complex64))
 * >>> w.flush()                    # the samples are on disk now
 * >>> Reader(p).read_follow(16).size
 * 16
 * >>> w.close()
 * >>> tmp.cleanup()
 * @endcode
 */
int dp_wfm_writer_flush(dp_wfm_writer_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_WRITER_H */
