

# File dft\_matrix\_core.h

[**File List**](files.md) **>** [**dft\_matrix**](dir_8f186e4f760edeeb81122f1228a7fada.md) **>** [**dft\_matrix\_core.h**](dft__matrix__core_8h.md)

[Go to the documentation of this file](dft__matrix__core_8h.md)


```C++

#ifndef DP_DFT_MATRIX_CORE_H
#define DP_DFT_MATRIX_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    double fc;     
    double df;     
    size_t count;  
} dp_dft_axis_t;

typedef struct dp_dft_matrix_state_t dp_dft_matrix_state_t;

dp_dft_matrix_state_t *dp_dft_matrix_create (size_t ly, size_t lx,
                                             dp_dft_axis_t rows,
                                             dp_dft_axis_t cols,
                                             int sign, int nthreads);

dp_dft_matrix_state_t *dp_dft_matrix_create_flat (
    size_t ly, size_t lx, double fc_rows, double df_rows, size_t count_rows,
    double fc_cols, double df_cols, size_t count_cols, int sign, int nthreads);

void dp_dft_matrix_destroy (dp_dft_matrix_state_t *s);

void dp_dft_matrix_reset (dp_dft_matrix_state_t *s);

void dp_dft_matrix_retune (dp_dft_matrix_state_t *s, double fc_rows,
                           double fc_cols);

size_t dp_dft_matrix_execute_max_out (const dp_dft_matrix_state_t *s,
                                      size_t n_in);

size_t dp_dft_matrix_execute (dp_dft_matrix_state_t *s,
                              const float _Complex *in, size_t n_in,
                              size_t in_row_stride, float _Complex *out,
                              size_t max_out);

size_t dp_dft_matrix_execute_order (dp_dft_matrix_state_t *s,
                                    const float _Complex *in, size_t n_in,
                                    size_t in_row_stride, float _Complex *out,
                                    size_t max_out, int x_first);

size_t dp_dft_matrix_get_ly (const dp_dft_matrix_state_t *s);

size_t dp_dft_matrix_get_lx (const dp_dft_matrix_state_t *s);

size_t dp_dft_matrix_get_count_rows (const dp_dft_matrix_state_t *s);

size_t dp_dft_matrix_get_count_cols (const dp_dft_matrix_state_t *s);

size_t dp_dft_matrix_state_bytes (const dp_dft_matrix_state_t *s);

void dp_dft_matrix_get_state (const dp_dft_matrix_state_t *s, void *blob);

int dp_dft_matrix_set_state (dp_dft_matrix_state_t *s, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DP_DFT_MATRIX_CORE_H */
```


