/**
 * @file dp_one_body_private.h
 * @brief One compiled body for a function, whoever calls it.
 *
 * The library builds with `-ffast-math`, so a function that is inlined into
 * two callers, or cloned for one of them, becomes two pieces of machine code
 * whose results can differ in the last bit: each is fused and reordered on its
 * own. Where two callers have to agree to the bit, the function is defined
 * with this:
 *
 * - a loop that runs the same with telemetry attached and without
 *   (docs/design/telemetry.md);
 * - a gain a constructor and a restore both compute (doppler#2103);
 * - a correlator's row, alone or in a batch (doppler#2831).
 *
 * One function can still hold two loops. An argument that is constant through
 * a loop and chooses something in it lets the compiler build the loop once for
 * each value ("unswitching"): GCC 15 did on AArch64 with a loop told whether
 * to stop at an event, and the two rounded differently. Such an argument is
 * `volatile`, so that it is read where it is used. `make lint-one-body` holds
 * both.
 */
#ifndef DP_ONE_BODY_PRIVATE_H
#define DP_ONE_BODY_PRIVATE_H

#include "doppler/clib_common.h"

/** @brief Put before a function's definition: never inlined, never cloned. */
#if defined(_MSC_VER)
#define DP_ONE_BODY __declspec (noinline)
#elif defined(__GNUC__) && !defined(__clang__)
#define DP_ONE_BODY __attribute__ ((noinline, noclone))
#else
#define DP_ONE_BODY __attribute__ ((noinline))
#endif

/**
 * @brief A value as computed, which nothing after it is reordered with.
 *
 * For a running sum that is carried from one block to the next:
 * `sum = dp_in_order_cf32 (sum + x)`. `-ffast-math` lets the compiler add a
 * block's samples together first and the carried sum last, and then the
 * rounding depends on where the blocks begin. The value passes through here in its
 * registers, unseen by the compiler and at no instruction's cost, so each
 * addition is done where it stands.
 *
 * @param v The value.
 * @return @p v, to the bit.
 */
static inline float _Complex
dp_in_order_cf32 (float _Complex v)
{
  float re = crealf (v), im = cimagf (v);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__)
  __asm__ ("" : "+x"(re), "+x"(im));
#elif (defined(__GNUC__) || defined(__clang__)) && defined(__aarch64__)
  __asm__ ("" : "+w"(re), "+w"(im));
#else /* through memory: the same result, slower */
  volatile float vre = re, vim = im;
  re = vre;
  im = vim;
#endif
  return CMPLXF (re, im);
}

#endif /* DP_ONE_BODY_PRIVATE_H */
