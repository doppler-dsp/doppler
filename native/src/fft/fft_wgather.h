/**
 * @file fft_wgather.h
 * @brief execute_many's weighted gather (fft_wgather.c).
 *
 * Private to the FFT module: it lives under native/src, which is never
 * installed, and its functions are internal (the dp__ prefix).
 */
#ifndef DP_FFT_WGATHER_H
#define DP_FFT_WGATHER_H

#include "doppler/dp_complex.h"
#include <stddef.h>

/**
 * @brief Gather @p nc weighted sequences of @p len samples into @p g.
 *
 * Sequence q lands at g + q * n, each sample multiplied by its weight as
 * it is read: sample j of sequence q is
 * in[q * in_dist + j * in_stride] * w[j].  Row-major over the gather, as
 * the unweighted gather is (#2666).  The product is dp_cmul_cf32()'s,
 * element for element and bit for bit (native/src/arith/cmul_elem.h), so
 * a sequence gathered here is the bytes of the same sequence gathered and
 * then put through dp_cmul_cf32(), wherever it sits in the batch (#3806).
 *
 * @param in        first sample of the first sequence
 * @param len       samples per sequence, at most @p n
 * @param nc        sequences to gather
 * @param n         stride between gathered sequences in @p g
 * @param in_stride elements between a sequence's samples in @p in
 * @param in_dist   elements between sequences' first samples in @p in
 * @param w         @p len weights, one per sample position
 * @param g         destination, at least (nc - 1) * n + len elements
 */
void dp__fft_gather_w_cf32 (const float _Complex *in, size_t len, size_t nc,
                            size_t n, ptrdiff_t in_stride, ptrdiff_t in_dist,
                            const float _Complex *w, float _Complex *g);

/**
 * @brief dp__fft_gather_w_cf32() for complex double: dp_cmul_cf64()'s
 *        product, with the same parameters.
 *
 * @param in        first sample of the first sequence
 * @param len       samples per sequence, at most @p n
 * @param nc        sequences to gather
 * @param n         stride between gathered sequences in @p g
 * @param in_stride elements between a sequence's samples in @p in
 * @param in_dist   elements between sequences' first samples in @p in
 * @param w         @p len weights, one per sample position
 * @param g         destination, at least (nc - 1) * n + len elements
 */
void dp__fft_gather_w_cf64 (const double _Complex *in, size_t len, size_t nc,
                            size_t n, ptrdiff_t in_stride, ptrdiff_t in_dist,
                            const double _Complex *w, double _Complex *g);

/**
 * @brief The pairs the CF64 lanes read (#3768): weighted sequences side by
 *        side, two interleaved, with dp_cmul_cf64()'s product.
 *
 * Sample j of pair p becomes four doubles at l + 4 * (p * n + j): the two
 * real parts, then the two imaginary parts.
 *
 * @param in        first sample of the first sequence
 * @param len       samples per sequence, at most @p n
 * @param np        pairs to gather
 * @param n         samples of room per pair in @p l
 * @param in_stride elements between a sequence's samples in @p in
 * @param in_dist   elements between sequences' first samples in @p in, or 0
 *                  with one pair to read one sequence into both lanes
 * @param w         @p len weights, one per sample position
 * @param l         destination, 4 * n doubles per pair
 */
void dp__fft_gather_w_pair_cf64 (const double _Complex *in, size_t len,
                                 size_t np, size_t n, ptrdiff_t in_stride,
                                 ptrdiff_t in_dist, const double _Complex *w,
                                 double *l);

#endif /* DP_FFT_WGATHER_H */
