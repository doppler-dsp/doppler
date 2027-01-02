

# File wfm\_writer\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm\_writer**](dir_b07d3bab2c69a70a146b9de213e56c65.md) **>** [**wfm\_writer\_core.h**](wfm__writer__core_8h.md)

[Go to the documentation of this file](wfm__writer__core_8h.md)


```C++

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

typedef enum
{
  DP_WFM_FT_RAW  = 0, 
  DP_WFM_FT_CSV  = 1, 
  DP_WFM_FT_BLUE = 2, 
  DP_WFM_FT_SIGMF
  = 3 
} dp_wfm_filetype_t;

typedef struct dp_wfm_writer_state dp_wfm_writer_state_t;


dp_wfm_writer_state_t *dp_wfm_writer_open(FILE *fp, dp_wfm_filetype_t ft, int sample_type,
                             int endian, double fs, double fc,
                             size_t total_samples, double t0_unix_sec);

size_t dp_wfm_writer_write(dp_wfm_writer_state_t *state, const float _Complex *x, size_t x_len);

const char *dp_wfm_writer_error(const dp_wfm_writer_state_t *state);

int dp_wfm_writer_add_keyword(dp_wfm_writer_state_t *w, const char *tag, char type,
                          const void *value, size_t count);

int dp_wfm_writer_annotate(dp_wfm_writer_state_t *state, const dp_wfm_compose_state_t * scene);

int dp_wfm_writer_close(dp_wfm_writer_state_t *w);

int dp_wfm_writer_destroy(dp_wfm_writer_state_t *state);

/* ── clip detection ───────────────────────────────────────────────────────
 * Full-scale is ±1.0 per axis; integer wire types saturate to it. The writer
 * always tracks the running peak |I|/|Q| (a fused max, free in the write loop),
 * so peak > 1.0 means an integer capture clipped — and the remedy is exactly
 * ceil(20*log10(peak)) dB of headroom. The per-component clipped *fraction* is
 * the one extra per-sample compare, so it is opt-in via
 * dp_wfm_writer_track_clipping(); off, clip_fraction() returns 0. Float types
 * (cf32/cf64) never clip but still report a peak. Call after writing. */

void dp_wfm_writer_track_clipping(dp_wfm_writer_state_t *state, int on);

/* ── headroom ──────────────────────────────────────────────────────────────
 * A common output gain applied to every sample just before quantisation, so
 * peaks fit under full-scale. `--headroom H` (dB) backs the composite off to
 * −H dBFS: gain = 10^(−H/20). It is a single scale, so it does not change any
 * power ratio (SNR is invariant); it only moves the absolute level. Default
 * gain 1.0 (H = 0) is a bit-exact no-op (×1.0), so output stays byte-identical.
 * Floats scale too (they just never clip); peak/clip tracking sees the scaled
 * values. */

void dp_wfm_writer_set_gain(dp_wfm_writer_state_t *w, double gain);

double dp_wfm_writer_peak(const dp_wfm_writer_state_t *w);

double dp_wfm_writer_clip_fraction(const dp_wfm_writer_state_t *w);

dp_wfm_writer_state_t *dp_wfm_writer_create(const char *path, double fs, int file_type, int sample_type, int endian, double fc, size_t total, double headroom, double t0, bool sidecar);

int dp_wfm_blue_write_hcb(FILE *fp, int sample_type, int endian, double fs,
                       double fc, double data_start, size_t total_samples,
                       int detached, double t0_unix_sec);

char *dp_wfm_sigmf_meta_json(int sample_type, int endian, double fs, double fc,
                          double t0_unix_sec, const dp_wfm_segment_t *segs,
                          size_t n_segs);

char *dp_wfm_sigmf_meta_json_ex(int sample_type, int endian, double fs, double fc,
                             double t0_unix_sec, const dp_wfm_segment_t *segs,
                             size_t n_segs, const char *extra_global_json,
                             const char *const *annotations, size_t n_ann);

/* No wfm_writer_reset: the object declares `no_reset` (gh-542), so jm emits no
   reset() binding and no call site. A writer has nothing coherent to reset --
   the samples are on disk and the written count drives the BLUE data_size patch
   -- so the method is absent rather than a no-op or a raise. */
double dp_wfm_writer_get_clip_fraction(const dp_wfm_writer_state_t *state);
double dp_wfm_writer_get_peak_dbfs(const dp_wfm_writer_state_t *state);
bool dp_wfm_writer_get_clipped(const dp_wfm_writer_state_t *state);
int dp_write_blue_header(const char *path, double fs, int sample_type, int endian, double fc, double data_start, size_t total, int detached, double t0);
int dp_wfm_writer_flush(dp_wfm_writer_state_t *state);
#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_WRITER_H */
```


