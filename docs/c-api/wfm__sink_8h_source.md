

# File wfm\_sink.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_sink.h**](wfm__sink_8h.md)

[Go to the documentation of this file](wfm__sink_8h.md)


```C++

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

typedef struct dp_wfm_stream_sink dp_wfm_stream_sink_t;

int dp_wfm_stream_sink_available(void);

dp_wfm_stream_sink_t *dp_wfm_stream_sink_open(const char *endpoint, int sample_type);

DP_NODISCARD
int dp_wfm_stream_sink_send (dp_wfm_stream_sink_t *sink,
                             const float _Complex *iq, size_t n, double fs,
                             double fc);

DP_NODISCARD
int dp_wfm_stream_sink_send_eos(dp_wfm_stream_sink_t *sink);

DP_NODISCARD
int dp_wfm_stream_sink_drain(dp_wfm_stream_sink_t *sink, int timeout_ms);

void dp_wfm_stream_sink_close(dp_wfm_stream_sink_t *sink);

/* Clip detection, mirroring wfm_writer (peak always tracked on the integer
 * paths, where saturation can occur; the per-component fraction is opt-in). The
 * cf32 path is left untouched — it never clips and is the streaming hot path. */

void dp_wfm_stream_sink_track_clipping(dp_wfm_stream_sink_t *sink, int on);

void dp_wfm_stream_sink_set_gain(dp_wfm_stream_sink_t *sink, double gain);

double dp_wfm_stream_sink_peak(const dp_wfm_stream_sink_t *sink);

double dp_wfm_stream_sink_clip_fraction(const dp_wfm_stream_sink_t *sink);

#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_SINK_H */
```


