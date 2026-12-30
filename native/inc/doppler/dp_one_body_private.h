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
 * @brief Put before a `for`: every sample goes through the same scalar code.
 *
 * A vectorized loop has two bodies, the vector one and the one for the samples
 * left over, and they can round a product differently. Which samples are left
 * over depends on how the caller cut the stream, so the output would too, in
 * its last bit. Clang vectorizes a complex product, also where cexpf() is
 * expanded in place (dp_complex.h, on Windows); on ARM64 its two bodies
 * differ (doppler#4271). It costs a compiler that would not have vectorized
 * the loop nothing, where DP_ONE_BODY costs a call a sample.
 */
#if defined(__clang__)
#define DP_SCALAR_LOOP                                                        \
  _Pragma ("clang loop vectorize(disable) interleave(disable)")
#else
#define DP_SCALAR_LOOP
#endif

/**
 * @brief A running sum of complex samples, added one by one in order.
 *
 * For a sum that is carried from one block to the next. `-ffast-math` lets the
 * compiler add a block's own samples first and the carried sum last, and then
 * the rounding depends on where the blocks begin. After each addition the sum
 * passes through dp_sum_cf32_add() in its register, unseen by the compiler and
 * at no instruction's cost, so each addition is done where it stands.
 *
 *     dp_sum_cf32_t sum = dp_sum_cf32 (state->acc);
 *     for (...)
 *       sum = dp_sum_cf32_add (sum, x[i]);
 *     state->acc = dp_sum_cf32_value (sum);
 *
 * How the sum is held is chosen here, by what the build may use, and no caller
 * knows of it. One register for both parts makes one addition a sample where
 * two registers make two. That is the faster form on AArch64 and with AVX or
 * FMA; without them, on x86-64, two registers are faster. Read on the `steps`
 * row of bench_costas_core (16 samples a symbol, #4202).
 *
 * The two forms, and two builds, need not agree to the bit. A sum that steers
 * an oscillator moves its phase by a rounding, and a sample whose phase lies
 * at the edge of a table entry then reads the neighboring one: at most one
 * entry, 2 pi / 65536 of that sample's level.
 */
#if (defined(__GNUC__) || defined(__clang__))                                 \
    && (defined(__aarch64__)                                                  \
        || (defined(__x86_64__) && (defined(__AVX__) || defined(__FMA__))))
typedef float dp_sum_cf32_t __attribute__ ((vector_size (8)));

/** @brief A sum that starts at @p v. */
static inline dp_sum_cf32_t
dp_sum_cf32 (float _Complex v)
{
  return (dp_sum_cf32_t){ crealf (v), cimagf (v) };
}

/** @brief @p s with @p x added after everything already in it. */
static inline dp_sum_cf32_t
dp_sum_cf32_add (dp_sum_cf32_t s, float _Complex x)
{
  s += (dp_sum_cf32_t){ crealf (x), cimagf (x) };
#if defined(__aarch64__)
  __asm__ ("" : "+w"(s));
#else /* as a double: clang takes no 8-byte vector in an SSE register here */
  double both;
  memcpy (&both, &s, sizeof both);
  __asm__ ("" : "+x"(both));
  memcpy (&s, &both, sizeof s);
#endif
  return s;
}

/** @brief The sum as a complex sample. */
static inline float _Complex
dp_sum_cf32_value (dp_sum_cf32_t s)
{
  return CMPLXF (s[0], s[1]);
}
#else /* two registers, or through memory: the same order, slower */
typedef float _Complex dp_sum_cf32_t;

static inline dp_sum_cf32_t
dp_sum_cf32 (float _Complex v)
{
  return v;
}

static inline dp_sum_cf32_t
dp_sum_cf32_add (dp_sum_cf32_t s, float _Complex x)
{
  s += x;
  float re = crealf (s), im = cimagf (s);
#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__)
  __asm__ ("" : "+x"(re), "+x"(im));
#else
  volatile float vre = re, vim = im;
  re = vre;
  im = vim;
#endif
  return CMPLXF (re, im);
}

static inline float _Complex
dp_sum_cf32_value (dp_sum_cf32_t s)
{
  return s;
}
#endif

#endif /* DP_ONE_BODY_PRIVATE_H */
