/**
 * @file dft_matrix_core.h
 * @brief Matrix DFT: a few off-grid DFT bins of a 2-D section, with no FFT.
 *
 * The object evaluates the DFT directly at an R x C block of bins of an
 * unpadded Ly x Lx section. Each axis is centre-based: bin m of a count-bin
 * axis sits at `fc + (m - (count - 1) / 2.0) * df`, in cycles per sample, so a
 * caller retunes to a peak by passing the peak as the centre. The division is
 * real, not integer. An odd count has a bin at `fc`. An even count has none:
 * its bins sit at half-odd offsets, `fc +- df/2`, `fc +- 3df/2`, and so on.
 * For example, count 2 puts its bins at `fc - df/2` and `fc + df/2`. The contract
 * and its error bound are in `docs/design/matrix-dft.md`, decision 5.
 *
 * ### Configuration and bytes
 *
 * An output is a function of the object's configuration (geometry, both
 * centres, counts, order) and the input block only. Same configuration and
 * same input give the same bytes, whatever ran before on the object. The same
 * absolute frequency asked through a different centre or count agrees within
 * the decision-5 bound, not bit for bit: the object factors each frequency
 * into a centre phasor times a kernel offset, and that split depends on the
 * configuration, so the two float products round differently. The off-grid
 * and dyadic measurements behind this are in the validation report.
 *
 * ### Computation
 *
 * For a section `X` (row `y`, column `x`) the output is
 *
 *     Y[r][c] = sum_y sum_x E_y[r][y] X[y][x] E_x[c][x],
 *
 * with `E_x[c][n] = exp(j sign 2 pi (fc_x + o_c df_x) n)` and `o_c` the
 * centred offset of bin `c`. Each `E` is a fixed phasor `a[n]` times a
 * baseband kernel `B[c][n]` that depends only on `df` and `count`. The kernel
 * is built once at create. Retune rebuilds only the phasors `a[n]`.
 *
 * The two axes are evaluated in one of two orders, chosen by the cost
 * formula in decision 4: stage x first costs `Ly Lx C + R Ly C` multiplies,
 * stage y first costs `Lx Ly R + R Lx C`. The smaller total runs first, and a
 * tie runs x first. Both orders give the same result within the bound.
 *
 * ### Input stride
 *
 * The input is read at `in[y * in_row_stride + x]`. A stride of `Lx` is a
 * contiguous block, and a stride of 0 selects that same contiguous block:
 * 0 is never a usable stride, so it names the default. A larger stride lets a
 * C caller point at a `Lx`-wide window inside a larger 2-D array without
 * copying it, which is the use this exists for: the coarse-to-fine detector's
 * band is a window of a row stream.
 *
 * ### Sign
 *
 * `sign` is `-1` for the forward transform and `+1` for the inverse, so the
 * phasor is `exp(-j 2 pi ...)` for `-1`.
 *
 * ### Threads
 *
 * `nthreads` is accepted and ignored until the threads step lands. Results do
 * not depend on it, and a state blob does not record it, so a blob from one
 * thread count restores into an object built with another.
 *
 * ### Refusals
 *
 * `execute` returns `SIZE_MAX` and writes nothing when any of these holds:
 *
 * - `in_row_stride` between 1 and `Lx - 1`, which would make rows overlap
 *   (0 is not refused: it selects `Lx`);
 * - `(Ly - 1) * in_row_stride + Lx` overflows `size_t`;
 * - `n_in` is shorter than that extent, so the last row would read past the
 *   input;
 * - `max_out < R * C`, the output a call writes.
 *
 * `create` returns `NULL` for a zero length or count, a non-finite centre or
 * spacing, a `sign` other than `-1` or `+1`, or a product that overflows. A
 * finite centre or spacing is refused too when the largest phase the object
 * would form from it passes `DBL_MAX / 8`, which leaves room for any
 * grouping of the products: a centre unless `|fc| max(L - 1, 1) <= DBL_MAX /
 * 8`, and a spacing unless `2 pi d_max |df| max(L - 1, 1) <= DBL_MAX / 8`,
 * with `d_max = (K - 1) / 2` the largest bin offset. `max(L - 1, 1)` makes
 * the rule hold at `L = 1`, where the object forms no phase past `n = 0`.
 * A one-bin axis's spacing need only be finite. `retune` and `set_state`
 * refuse a centre by the same rule.
 * `dp_dft_matrix_create_flat` is the Python constructor. It unpacks scalars
 * into the two axes and calls `dp_dft_matrix_create`, so it refuses nothing
 * of its own.
 *
 * ### State
 *
 * The state is the create parameters and the two centres. A blob reject-keys
 * on `ly`, `lx`, both counts, `sign`, and both spacings, because each changes
 * what the blob describes. The centres are restored. The phasors and kernels
 * are recomputed on restore, never stored.
 *
 * ### Thread safety
 *
 * `execute` owns the scratch that holds the mixed lines and the stage-1
 * intermediate, so it takes a non-const state. One object serves one caller
 * at a time.
 *
 * ### Example
 *
 * A 4 x 8 contiguous section, evaluated at 3 row bins and 5 column bins around
 * a centre, then destroyed:
 *
 * @code
 * #include "doppler/dft_matrix/dft_matrix_core.h"
 * #include <stdio.h>
 *
 * int
 * main (void)
 * {
 *     dp_dft_matrix_state_t *s = dp_dft_matrix_create_flat (
 *         4, 8, 0.0, 0.125, 3, 0.25, 0.125, 5, -1, 1);
 *     float _Complex x[4 * 8] = { 0 };
 *     float _Complex y[3 * 5];
 *     x[0] = 1.0f;
 *     size_t n = dp_dft_matrix_execute (s, x, 4 * 8, 8, y, 3 * 5);
 *     printf ("%zu\n", n);
 *     dp_dft_matrix_destroy (s);
 *     return 0;
 * }
 * @endcode
 */
#ifndef DP_DFT_MATRIX_CORE_H
#define DP_DFT_MATRIX_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief One axis of the section: its centre, spacing and bin count.
 *
 * Bin `m` (0 to `count - 1`) sits at `fc + (m - (count - 1) / 2.0) * df`.
 * The division is real. An odd `count` puts a bin at `fc`; an even `count`
 * puts none there, and its bins sit at half-odd offsets from `fc` (count 2:
 * `fc - df/2` and `fc + df/2`). `count` is `R` for the rows and `C` for the
 * columns.
 */
typedef struct {
    double fc;     /**< Centre, in cycles per sample. Must be finite. */
    double df;     /**< Spacing, in cycles per sample. Must be finite. */
    size_t count;  /**< Number of bins on the axis. Must be non-zero. */
} dp_dft_axis_t;

/** @brief Opaque matrix DFT object. Allocate with dp_dft_matrix_create. */
typedef struct dp_dft_matrix_state_t dp_dft_matrix_state_t;

/**
 * @brief Create a matrix DFT object over an Ly x Lx section.
 *
 * Builds the two baseband kernels and the phasors for the given centres.
 *
 * @param ly       Rows of the input section, Ly. Must be non-zero.
 * @param lx       Columns of the input section, Lx. Must be non-zero.
 * @param rows     Row-axis centre, spacing and count (R bins).
 * @param cols     Column-axis centre, spacing and count (C bins).
 * @param sign     -1 for the forward transform, +1 for the inverse.
 * @param nthreads Accepted and ignored until the threads step lands.
 * @return A new object, or NULL when an argument is refused or memory runs
 *         out. Release it with dp_dft_matrix_destroy().
 */
dp_dft_matrix_state_t *dp_dft_matrix_create (size_t ly, size_t lx,
                                             dp_dft_axis_t rows,
                                             dp_dft_axis_t cols,
                                             int sign, int nthreads);

/**
 * @brief Create with scalar arguments: the Python constructor.
 *
 * Unpacks `fc_rows, df_rows, count_rows` into the row axis and the three
 * column arguments into the column axis, then calls dp_dft_matrix_create().
 * It refuses nothing of its own: every refusal is dp_dft_matrix_create()'s.
 *
 * A 4 x 8 section of ones holds one tone at zero frequency. Three row bins and
 * five column bins centred there peak at the middle bin, with the sum of the
 * 32 samples:
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.dft import MatrixDFT
 * >>> m = MatrixDFT(ly=4, lx=8, fc_rows=0.0, df_rows=0.125, count_rows=3,
 * ...               fc_cols=0.0, df_cols=0.0625, count_cols=5)
 * >>> y = m.execute(np.ones(32, dtype=np.complex64)).reshape(3, 5)
 * >>> [int(i) for i in np.unravel_index(np.abs(y).argmax(), y.shape)]
 * [1, 2]
 * >>> round(float(y[1, 2].real), 3)
 * 32.0
 * @endcode
 *
 * @param ly         Rows of the input section.
 * @param lx         Columns of the input section.
 * @param fc_rows    Row-axis centre.
 * @param df_rows    Row-axis spacing.
 * @param count_rows Row-axis bin count, R.
 * @param fc_cols    Column-axis centre.
 * @param df_cols    Column-axis spacing.
 * @param count_cols Column-axis bin count, C.
 * @param sign       -1 forward, +1 inverse.
 * @param nthreads   Accepted and ignored until the threads step lands.
 * @return As dp_dft_matrix_create().
 */
dp_dft_matrix_state_t *dp_dft_matrix_create_flat (
    size_t ly, size_t lx, double fc_rows, double df_rows, size_t count_rows,
    double fc_cols, double df_cols, size_t count_cols, int sign, int nthreads);

/**
 * @brief Release an object and its kernels, phasors and scratch.
 * @param s May be NULL.
 */
void dp_dft_matrix_destroy (dp_dft_matrix_state_t *s);

/**
 * @brief Return the object to its post-create state.
 *
 * The centres are the ones given at create. The scratch is not cleared: each
 * execute overwrites the scratch it reads, so a reset would only spend a
 * memset. Nothing here changes what a blob records.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.dft import MatrixDFT
 * >>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,
 * ...               fc_cols=0.2, df_cols=0.25, count_cols=1)
 * >>> x = np.arange(8, dtype=np.complex64)
 * >>> at_create = m.execute(x)
 * >>> m.retune(0.3, 0.4)
 * >>> bool((m.execute(x) == at_create).all())  # moved to 0.3 and 0.4
 * False
 * >>> m.reset()  # back to 0.1 and 0.2; the scratch is left as it is
 * >>> bool((m.execute(x) == at_create).all())
 * True
 * @endcode
 *
 * @param s Must be non-NULL.
 */
void dp_dft_matrix_reset (dp_dft_matrix_state_t *s);

/**
 * @brief Move the two centres and rebuild the phasors.
 *
 * The spacings and counts are fixed at create, so the baseband kernels are
 * not rebuilt. Only the phasors `a[n]` of both axes are recomputed, which is
 * the cost one candidate pays per retune.
 *
 * A non-finite centre is refused before anything is written, so the object
 * keeps the centres it had. So is a finite centre past the range rule of
 * create, `|fc| max(L - 1, 1) <= DBL_MAX / 8` on its axis (`1e308` on an
 * axis of any length). The Python method raises ValueError on refusal.
 *
 * @code
 * >>> from doppler.dft import MatrixDFT
 * >>> m = MatrixDFT(ly=2, lx=4, fc_rows=0.1, df_rows=0.5, count_rows=1,
 * ...               fc_cols=0.2, df_cols=0.25, count_cols=1)
 * >>> m.retune(0.3, 0.4)  # moves the centres; the kernels are not rebuilt
 * @endcode
 *
 * @param s       Must be non-NULL.
 * @param fc_rows New row-axis centre. Refused unless
 *                `|fc_rows| max(Ly - 1, 1) <= DBL_MAX / 8`.
 * @param fc_cols New column-axis centre. Refused unless
 *                `|fc_cols| max(Lx - 1, 1) <= DBL_MAX / 8`.
 * @return DP_OK when the centres moved; DP_ERR_INVALID when either was
 *         refused.
 */
int dp_dft_matrix_retune (dp_dft_matrix_state_t *s, double fc_rows,
                          double fc_cols);

/**
 * @brief The largest output a call can write, R * C.
 *
 * Independent of @p n_in. Use it to size an `out` buffer before execute().
 *
 * @param s    Must be non-NULL.
 * @param n_in Ignored. Present so the size query matches execute().
 * @return R * C samples.
 */
size_t dp_dft_matrix_execute_max_out (const dp_dft_matrix_state_t *s,
                                      size_t n_in);

/**
 * @brief Evaluate the R x C bins of one section.
 *
 * The input is read at `in[y * in_row_stride + x]` for `y < Ly` and `x < Lx`.
 * The output is R x C row-major, `out[r * C + c]`. The stage order is the
 * one the cost formula chooses (see the file comment).
 *
 * The output is flat, R * C samples, row-major: sample `r * C + c` is bin
 * `(r, c)`, with rows the y bins. Reshape it to `(R, C)` to read it that way.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.dft import MatrixDFT
 * >>> m = MatrixDFT(ly=4, lx=8, fc_rows=0.1, df_rows=0.0625,
 * ...               count_rows=3, fc_cols=0.2, df_cols=0.125,
 * ...               count_cols=5)
 * >>> y = m.execute(np.ones(32, dtype=np.complex64), in_row_stride=8)
 * >>> y.reshape(3, 5).shape
 * (3, 5)
 * @endcode
 *
 * Takes a non-const state because it owns the scratch.
 *
 * @param s             Must be non-NULL.
 * @param in            The input, at least `n_in` samples.
 * @param n_in          Length of @p in, in samples.
 * @param in_row_stride Distance between row starts. 0 selects `Lx`; any
 *                      other value must be at least `Lx`.
 * @param out           Receives R * C samples.
 * @param max_out       Length of @p out, in samples.
 * @return R * C on success. `SIZE_MAX` with nothing written when any refusal
 *         in the file comment holds.
 */
size_t dp_dft_matrix_execute (dp_dft_matrix_state_t *s,
                              const float _Complex *in, size_t n_in,
                              size_t in_row_stride, float _Complex *out,
                              size_t max_out);

/**
 * @brief Test seam: execute with the stage order chosen by the caller.
 *
 * Has the same contract and refusals as dp_dft_matrix_execute(). Only
 * `x_first` differs: nonzero runs stage x first, zero runs stage y first. The
 * tests use it to check that both orders agree within the bound. Callers do
 * not need it, because the formula's order is the one that is fast.
 *
 * @param s       Must be non-NULL.
 * @param in      As dp_dft_matrix_execute().
 * @param n_in    As dp_dft_matrix_execute().
 * @param in_row_stride As dp_dft_matrix_execute().
 * @param out     As dp_dft_matrix_execute().
 * @param max_out As dp_dft_matrix_execute().
 * @param x_first Nonzero for stage x first, zero for stage y first.
 * @return As dp_dft_matrix_execute().
 */
size_t dp_dft_matrix_execute_order (dp_dft_matrix_state_t *s,
                                    const float _Complex *in, size_t n_in,
                                    size_t in_row_stride, float _Complex *out,
                                    size_t max_out, int x_first);

/**
 * @brief Input length Ly of the object.
 * @param s Must be non-NULL.
 * @return The row-axis input length, fixed at create.
 */
size_t dp_dft_matrix_get_ly (const dp_dft_matrix_state_t *s);

/**
 * @brief Input length Lx of the object.
 * @param s Must be non-NULL.
 * @return The column-axis input length, fixed at create.
 */
size_t dp_dft_matrix_get_lx (const dp_dft_matrix_state_t *s);

/**
 * @brief Row-bin count R.
 * @param s Must be non-NULL.
 * @return The number of row bins, fixed at create.
 */
size_t dp_dft_matrix_get_count_rows (const dp_dft_matrix_state_t *s);

/**
 * @brief Column-bin count C.
 * @param s Must be non-NULL.
 * @return The number of column bins, fixed at create.
 */
size_t dp_dft_matrix_get_count_cols (const dp_dft_matrix_state_t *s);

/**
 * @brief Bytes in the blob dp_dft_matrix_get_state() writes.
 * @param s Must be non-NULL.
 * @return The envelope plus payload size, in bytes.
 */
size_t dp_dft_matrix_state_bytes (const dp_dft_matrix_state_t *s);

/**
 * @brief Write the create parameters and the two centres into @p blob.
 * @param s    Must be non-NULL.
 * @param blob At least dp_dft_matrix_state_bytes(s) bytes.
 */
void dp_dft_matrix_get_state (const dp_dft_matrix_state_t *s, void *blob);

/**
 * @brief Restore a blob into @p s.
 *
 * The blob is checked whole before anything is written. It is rejected, and
 * @p s is left unchanged, when its envelope does not match, or when `ly`,
 * `lx`, either count, `sign` or either spacing differs from @p s. The thread
 * count is not in the blob, so any blob of the same geometry restores.
 *
 * @param s    Must be non-NULL.
 * @param blob A blob from dp_dft_matrix_get_state().
 * @return DP_OK, or DP_ERR_INVALID on any rejection.
 */
int dp_dft_matrix_set_state (dp_dft_matrix_state_t *s, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* DP_DFT_MATRIX_CORE_H */
