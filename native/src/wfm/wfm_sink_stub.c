/*
 * wfm_sink_stub.c — weak no-op fallbacks for the stream sink, compiled into
 * the pure-C core (libdoppler).
 *
 * wfmgen lives in the core and references the dp_wfm_stream_sink_* symbols on
 * its `--output nats://` path, but the real sink (which pulls in the
 * vendored nats.c client) lives in the optional libdoppler_stream component.
 * Shipping WEAK DEFINITIONS here keeps libdoppler self-contained — it links
 * everywhere with no special linker flags, on ELF and on Mach-O (whose ld64
 * rejects undefined symbols in both a dylib and a downstream's static-linked
 * executable).
 *
 * Linking libdoppler_stream supplies the STRONG real definitions (wfm_sink.c),
 * which override these weak stubs.  wfmgen never calls the operational stubs:
 * it gates the whole path on dp_wfm_stream_sink_available(), which the stub
 * reports as 0 (unavailable) and the real component reports as 1.
 *
 * These stubs are pure C (no nats.c, no vendored client), so the core stays
 * self-contained.
 */

#include "doppler/wfm/wfm_sink.h"

/* __clang__ too: clang-cl -- the shipped Windows compiler -- defines
   _MSC_VER and not __GNUC__, but honours the attribute on COFF. Without it
   these were STRONG there, a duplicate of libdoppler_stream's definitions
   the moment both reached one static link (#1575 follow-up). */
#if defined(__GNUC__) || defined(__clang__)
#define WFM_STUB __attribute__ ((weak))
#else
#define WFM_STUB
#endif

WFM_STUB int
dp_wfm_stream_sink_available (void)
{
  return 0;
}

WFM_STUB dp_wfm_stream_sink_t *
dp_wfm_stream_sink_open (const char *endpoint, int sample_type)
{
  (void)endpoint;
  (void)sample_type;
  return NULL;
}

WFM_STUB int
dp_wfm_stream_sink_send (dp_wfm_stream_sink_t *sink, const float _Complex *iq,
                         size_t n, double fs, double fc)
{
  (void)sink;
  (void)iq;
  (void)n;
  (void)fs;
  (void)fc;
  return -1;
}

WFM_STUB int
dp_wfm_stream_sink_send_eos (dp_wfm_stream_sink_t *sink)
{
  (void)sink;
  return DP_OK;
}

WFM_STUB int
dp_wfm_stream_sink_drain (dp_wfm_stream_sink_t *sink, int timeout_ms)
{
  (void)sink;
  (void)timeout_ms;
  return DP_OK;
}

WFM_STUB int
dp_wfm_stream_sink_close (dp_wfm_stream_sink_t *sink)
{
  (void)sink;
  return DP_OK;
}

WFM_STUB void
dp_wfm_stream_sink_track_clipping (dp_wfm_stream_sink_t *sink, int on)
{
  (void)sink;
  (void)on;
}

WFM_STUB void
dp_wfm_stream_sink_set_gain (dp_wfm_stream_sink_t *sink, double gain)
{
  (void)sink;
  (void)gain;
}

WFM_STUB double
dp_wfm_stream_sink_peak (const dp_wfm_stream_sink_t *sink)
{
  (void)sink;
  return 0.0;
}

WFM_STUB double
dp_wfm_stream_sink_clip_fraction (const dp_wfm_stream_sink_t *sink)
{
  (void)sink;
  return 0.0;
}
