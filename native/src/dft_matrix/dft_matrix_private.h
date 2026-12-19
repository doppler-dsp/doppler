/**
 * @file dft_matrix_private.h
 * @brief The matrix DFT object's storage, private to the library.
 *
 * The certification harness (native/validation/dft_matrix_certify.c) reads
 * the stored phasors to measure their phase error against the exact value,
 * which no public accessor exposes. This header is the one place that
 * storage is declared; it is not installed and not part of the C API.
 */
#ifndef DFT_MATRIX_PRIVATE_H
#define DFT_MATRIX_PRIVATE_H

#include <stddef.h>

#include "doppler/dft_matrix/dft_matrix_core.h"

/**
 * @brief One axis: its kernel rows, its phasors and its bin layout.
 *
 * The kernel rows are `2P` sine and cosine rows, then one row of ones when
 * `K` is odd. Each row has `L` floats.
 */
typedef struct
{
  size_t L;     /**< Samples per line on this axis. */
  size_t K;     /**< Bins on this axis. */
  size_t P;     /**< Pairs of offsets, `K / 2`. */
  size_t nrows; /**< Kernel rows, `2P` plus one when `K` is odd. */
  double df;    /**< Spacing, fixed at create. */
  double fc;    /**< Centre, retuned. */
  float *kern;  /**< `nrows * L` floats, built once at create. */
  float *a_re;  /**< Phasor real part, `L` floats. */
  float *a_im;  /**< Phasor imaginary part, `L` floats. */
} axis_t;

/**
 * @brief The matrix DFT object's state: the two axes, the scratch and the
 * output shape.
 *
 * `ay` is the row axis (`L = Ly`, `K = R`) and `ax` the column axis
 * (`L = Lx`, `K = C`). Scratch fields are not state: they are never
 * serialized, and reset leaves them as they are, because each execute
 * overwrites the scratch it reads before reading it. The struct is private,
 * so the harness
 * may read the stored phasors and kernel rows through it.
 */
struct dp_dft_matrix_state_t
{
  size_t ly;    /**< Input rows, Ly. */
  size_t lx;    /**< Input columns, Lx. */
  size_t nr;    /**< Row bins, R. */
  size_t nc;    /**< Column bins, C. */
  size_t nout;  /**< R * C, the output a call writes. */
  int    sign;  /**< -1 forward, +1 inverse. */
  double fc_r0; /**< Row centre given at create; reset returns to it. */
  double fc_c0; /**< Column centre given at create. */
  axis_t ay;    /**< Row axis: L = Ly, K = R. */
  axis_t ax;    /**< Column axis: L = Lx, K = C. */
  /* Scratch: not state, never serialized, zeroed by reset. */
  float _Complex *t;   /**< Ly * C: stage-x intermediate, `T[y][c]`. */
  float _Complex *u;   /**< Lx * R: stage-y intermediate, `U[x][r]`. */
  float          *zr;  /**< Mixed line, real part, max(Lx, Ly) floats. */
  float          *zi;  /**< Mixed line, imaginary part. */
  float          *dre; /**< Dot outputs, real, max kernel rows. */
  float          *dim; /**< Dot outputs, imaginary. */
};

/**
 * @brief Offset of pair `p` (1-based), in bins, for an axis of `K` bins.
 *
 * An odd `K` has integer offsets `p`. An even `K` has half-integer offsets
 * `p - 1/2`, because its centre falls between two bins.
 */
static inline double
pair_offset (size_t K, size_t p)
{
  return (K & 1u) ? (double)p : (double)p - 0.5;
}

#endif /* DFT_MATRIX_PRIVATE_H */
