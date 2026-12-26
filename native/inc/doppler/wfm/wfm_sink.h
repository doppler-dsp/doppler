/**
 * @file wfm_sink.h
 * @brief NATS PUB sink for generated IQ (Phase B).
 *
 * Streams cf32 blocks (from synth or the composer) to a NATS subject using
 * doppler's `dp_pub_*` wire layer (`dp_header_t`, magic "DPSTREAM"), converting to
 * the requested wire sample type per block. This is the `--output nats://…`
 * destination; a `dp_sub_*` receiver (e.g. native/examples/spectrum_analyzer) reads
 * the stream.
 *
 * Lifecycle: dp_wfm_stream_sink_open -> dp_wfm_stream_sink_send* ->
 * dp_wfm_stream_sink_drain -> dp_wfm_stream_sink_close
 *
 * @code
 * dp_wfm_stream_sink_t *s = dp_wfm_stream_sink_open("nats://127.0.0.1:4222/iq", 3); // ci16
 * if (dp_wfm_stream_sink_send(s, iq, 4096, 1e6, 2.4e9) != 0)
 *   fprintf(stderr, "block refused: it never left this process\n");
 * if (dp_wfm_stream_sink_drain(s, 0) != 0)
 *   fprintf(stderr, "the tail may not have reached the server\n");
 * dp_wfm_stream_sink_close(s);
 * @endcode
 */
#ifndef DP_WFM_SINK_H
#define DP_WFM_SINK_H

#include "doppler/clib_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The real stream sink lives in the optional `libdoppler_stream` component
 * (it pulls in the vendored nats.c client). The pure-C core embeds wfmgen,
 * which references these symbols on the `--output nats://` path.  So that
 * the core stays self-contained and links *everywhere* with no special
 * linker flags (ELF allows undefined symbols in a .so; Mach-O's ld64 does
 * not, neither in a dylib nor in a downstream's executable that statically
 * links libdoppler.a), the core ships **weak no-op definitions** of every
 * dp_wfm_stream_sink_* symbol (see wfm_sink_stub.c).  Linking `libdoppler_stream`
 * supplies the STRONG real definitions, which override the weak stubs.
 * wfmgen gates the path with `dp_wfm_stream_sink_available()` (0 from the stub,
 * 1 from the real component).
 *
 * NB: when linking the *static* stream archive, pull it whole
 * (`-Wl,--whole-archive` / `-Wl,-force_load`) or prefer the shared
 * libdoppler_stream — otherwise the linker keeps the core's weak stubs. */

/** Opaque stream sink. */
typedef struct dp_wfm_stream_sink dp_wfm_stream_sink_t;

/** @brief 1 if the real stream sink (libdoppler_stream) is linked, else 0
 *  (the pure-C core links only the weak no-op stubs). wfmgen checks this
 *  before the `--output nats://` path.
 *  @return 1 when the real sink is linked, 0 when only the stubs are. */
int dp_wfm_stream_sink_available(void);

/**
 * @brief Open a stream sink (PUB) bound to a NATS subject.
 * @param endpoint     Endpoint, e.g. "nats://127.0.0.1:4222/iq".
 * @param sample_type  Wire type (wavegen order): 0 cf32, 1 cf64, 2 ci32,
 *                     3 ci16, 4 ci8. Integer types use full-scale ±1.0.
 * @return Sink handle, or NULL on bad type / publisher-create failure.
 * @note Caller must dp_wfm_stream_sink_close() when done.
 */
dp_wfm_stream_sink_t *dp_wfm_stream_sink_open(const char *endpoint, int sample_type);

/**
 * @brief Convert a cf32 block to the wire type and publish it.
 *
 * A refused block never left this process: the client refuses publishes
 * while a reconnect has 8 MiB pending, and a drained sink refuses outright.
 * The stream goes on, so the next block may go; a caller that keeps sending
 * counts the refusals and reports them, as wfmgen does (#2011).
 *
 * @param sink  The sink handle.
 * @param iq    Complex-float samples.
 * @param n     Complex sample count.
 * @param fs    Sample rate (Hz), carried in the wire header.
 * @param fc    Center frequency (Hz), carried in the wire header.
 * @return 0 on success, non-zero on a refused send or an allocation error.
 */
DP_NODISCARD
int dp_wfm_stream_sink_send (dp_wfm_stream_sink_t *sink,
                             const float _Complex *iq, size_t n, double fs,
                             double fc);

/**
 * @brief Tell subscribers this stream has ended.
 *
 * Publishes an end-of-stream frame, so a consumer learns the sender
 * finished rather than inferring it from silence. Send it BEFORE draining:
 * a drain cannot be reversed and refuses sends once it reaches its
 * publish-flushing phase.
 *
 * @param sink Sink; NULL is DP_OK (there is no stream to end).
 * @return DP_OK, or the stream layer's error.
 */
DP_NODISCARD
int dp_wfm_stream_sink_send_eos(dp_wfm_stream_sink_t *sink);

/**
 * @brief Let everything already sent reach the server, then stop.
 *
 * A send hands a block to the NATS client and returns; the
 * client writes it in the background. So "send returned" is not "the server
 * has it", and closing without asking relies on the client's own
 * best-effort flush -- capped at 500 ms, with no way to report failure, so
 * a backlog that cannot clear in half a second is dropped silently.
 *
 * Call this before closing the sink on any run whose tail matters.
 * After it returns the sink is finished: close it next, which is then just
 * the free.
 *
 * @param sink       Sink; NULL is DP_OK (nothing was buffered).
 * @param timeout_ms Budget; <= 0 uses the stream layer's 5 s default.
 * @return DP_OK once drained, or the stream layer's error -- DP_ERR_TIMEOUT
 *         if the budget ran out with the drain still in progress, in which
 *         case the sink is still safe to close.
 */
DP_NODISCARD
int dp_wfm_stream_sink_drain(dp_wfm_stream_sink_t *sink, int timeout_ms);

/**
 * @brief Close the sink and destroy the publisher.
 *
 * Best-effort on its own: the client flushes what is still buffered for at
 * most 500 ms, and if the server has stopped reading, the close gives up
 * after 1 s, as dp_pub_destroy() does. This call reports neither, so a tail
 * that did not get out in time is dropped silently. Call
 * dp_wfm_stream_sink_drain() first on any run whose tail matters; close is
 * then just the free.
 *
 * @param sink May be NULL.
 */
void dp_wfm_stream_sink_close(dp_wfm_stream_sink_t *sink);

/* Clip detection, mirroring wfm_writer (peak always tracked on the integer
 * paths, where saturation can occur; the per-component fraction is opt-in). The
 * cf32 path is left untouched — it never clips and is the streaming hot path. */

/**
 * @brief Enable or disable the per-component clip counter.
 *
 * Off by default; the peak is tracked regardless. Only components sent
 * while tracking is on are counted, in both the clips and the
 * dp_wfm_stream_sink_clip_fraction() denominator, so enabling it
 * mid-stream measures only what follows.
 *
 * @param sink  Sink; NULL is a no-op.
 * @param on    Non-zero to count clips, 0 to stop counting.
 */
void dp_wfm_stream_sink_track_clipping(dp_wfm_stream_sink_t *sink, int on);

/**
 * @brief Set the output gain applied to every sample before conversion.
 *
 * Linear; default 1.0. For headroom H dB pass 10^(-H/20). The gain scales
 * all wire types, cf32 included; at exactly 1.0 cf32 is sent unscaled (the
 * direct, byte-identical path). The stub build ignores it.
 *
 * @param sink  Sink; NULL is a no-op.
 * @param gain  Linear amplitude gain (stored as float).
 */
void dp_wfm_stream_sink_set_gain(dp_wfm_stream_sink_t *sink, double gain);

/**
 * @brief Largest per-axis magnitude seen on an integer path.
 *
 * Measured after the gain and before saturation, relative to full scale
 * 1.0, over everything sent since open (ci32/ci16/ci8 only; cf32/cf64 do
 * not update it). A value > 1.0 means the stream clipped;
 * peak_dBFS = 20*log10(peak).
 *
 * @param sink  Sink, or NULL.
 * @return The peak, or 0.0 for NULL, before any integer-path send, or in
 *         the stub build.
 */
double dp_wfm_stream_sink_peak(const dp_wfm_stream_sink_t *sink);

/**
 * @brief Fraction (0..1) of integer I/Q components that saturated.
 *
 * Clips counted while dp_wfm_stream_sink_track_clipping() is on, divided
 * by the integer-path I and Q components sent while it was on. The generated
 * StreamSink handle binds peak/clip_fraction directly as per-field
 * getters (jm#320), so no stats-snapshot struct shim is needed.
 *
 * @param sink  Sink, or NULL.
 * @return The fraction; 0.0 for NULL, before any integer-path send, when
 *         tracking was never on, or in the stub build.
 */
double dp_wfm_stream_sink_clip_fraction(const dp_wfm_stream_sink_t *sink);

#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_SINK_H */
