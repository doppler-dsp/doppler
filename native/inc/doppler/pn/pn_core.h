/**
 * @file pn_core.h
 * @brief PN component API.
 *
 * Lifecycle: create -> `[step / steps / reset]*` -> destroy
 *
 * Example:
 * @code
 * dp_pn_state_t *obj = dp_pn_create(96, 1, 7);
 * uint8_t y = dp_pn_step(obj);
 * dp_pn_destroy(obj);
 * @endcode
 */
#ifndef DP_PN_CORE_H
#define DP_PN_CORE_H

#include "doppler/clib_common.h"
#include "doppler/dp_state.h"
#include "doppler/jm_perf.h"
#ifdef __cplusplus
extern "C" {
#endif

/** LFSR realization: Galois (internal XOR) or Fibonacci (external XOR). */
enum { DP_PN_GALOIS = 0, DP_PN_FIBONACCI = 1 };

/**
 * @brief PN state.
 *
 * Allocate with dp_pn_create(). Every field except @c reg is config set
 * by create() and never changed; @c reg is the running register.
 */
typedef struct {
    uint64_t poly;     /**< Galois feedback tap mask, masked to the
                            register (right-shift convention). */
    uint64_t seed;     /**< Initial register value, masked to the register;
                            reloaded by reset(). Never zero. */
    uint64_t reg;      /**< Current LFSR register (running state); its LSB
                            is the next chip. The only serialized field. */
    uint64_t mask;     /**< (1 << length) - 1; all ones when length == 64. */
    int kind;          /**< DP_PN_GALOIS or DP_PN_FIBONACCI; any other lfsr
                            argument to create() becomes DP_PN_GALOIS. */
    uint64_t fib_taps; /**< Fibonacci feedback taps (canonical polynomial
                            derived from @c poly, masked); 0 for Galois. */
    uint32_t topshift; /**< length - 1: the bit the Fibonacci feedback
                            enters at. */
} dp_pn_state_t;

/**
 * @brief Maximal-length-sequence (MLS) primitive polynomial for a register of
 * length @p n, in this module's right-shift Galois convention.
 *
 * The table lives here because the convention is pn's: `poly` is dp_pn_create()'s
 * tap mask, and "which mask makes it maximal-length" is a fact about this
 * LFSR, not about any caller. It is header-only so no component grows a
 * link-line dependency for a lookup.
 *
 * **A zero `poly` is not a polynomial.** dp_pn_create() takes the mask verbatim,
 * so `poly = 0` is a register with no feedback: it shifts out the seed and
 * then emits zeros forever. Every caller that lets a user say "default"
 * therefore resolves it as `poly ? poly : dp_pn_mls_poly (n)` -- wfm_synth's
 * create does, wfm_frame's PN sequence kind does, and dp_pn_create_mls() is
 * that resolution as a constructor (the ``PN`` binding calls it). A caller
 * that forgets gets a constant field that still looks like a field.
 *
 * Returns 0 for lengths outside 2..64 (caller errors). Generated from verified
 * primitive polynomials (period 2^n-1); the n=2..16 values are unchanged.
 *
 * @param n  Register length in bits.
 * @return Galois tap mask giving period 2^n - 1, or 0 when @p n is outside
 *         2..64.
 */
JM_FORCEINLINE uint64_t
dp_pn_mls_poly(uint32_t n)
{
    switch (n) {
    case 2: return 0x3u;
    case 3: return 0x5u;
    case 4: return 0x9u;
    case 5: return 0x12u;
    case 6: return 0x21u;
    case 7: return 0x41u;
    case 8: return 0x8Eu;
    case 9: return 0x108u;
    case 10: return 0x204u;
    case 11: return 0x402u;
    case 12: return 0x829u;
    case 13: return 0x100Du;
    case 14: return 0x2015u;
    case 15: return 0x4001u;
    case 16: return 0x8016u;
    case 17: return 0x10004u;
    case 18: return 0x20013u;
    case 19: return 0x40013u;
    case 20: return 0x80004u;
    case 21: return 0x100002u;
    case 22: return 0x200001u;
    case 23: return 0x400010u;
    case 24: return 0x80000Du;
    case 25: return 0x1000004u;
    case 26: return 0x2000023u;
    case 27: return 0x4000013u;
    case 28: return 0x8000004u;
    case 29: return 0x10000002u;
    case 30: return 0x20000029u;
    case 31: return 0x40000004u;
    case 32: return 0x80000057u;
    case 33: return 0x100000029ull;
    case 34: return 0x200000073ull;
    case 35: return 0x400000002ull;
    case 36: return 0x80000003Bull;
    case 37: return 0x100000001Full;
    case 38: return 0x2000000031ull;
    case 39: return 0x4000000008ull;
    case 40: return 0x800000001Cull;
    case 41: return 0x10000000004ull;
    case 42: return 0x2000000001Full;
    case 43: return 0x4000000002Cull;
    case 44: return 0x80000000032ull;
    case 45: return 0x10000000000Dull;
    case 46: return 0x200000000097ull;
    case 47: return 0x400000000010ull;
    case 48: return 0x80000000005Bull;
    case 49: return 0x1000000000038ull;
    case 50: return 0x200000000000Eull;
    case 51: return 0x4000000000025ull;
    case 52: return 0x8000000000004ull;
    case 53: return 0x10000000000023ull;
    case 54: return 0x2000000000003Eull;
    case 55: return 0x40000000000023ull;
    case 56: return 0x8000000000004Aull;
    case 57: return 0x100000000000016ull;
    case 58: return 0x200000000000031ull;
    case 59: return 0x40000000000003Dull;
    case 60: return 0x800000000000001ull;
    case 61: return 0x1000000000000013ull;
    case 62: return 0x2000000000000034ull;
    case 63: return 0x4000000000000001ull;
    case 64: return 0x800000000000000Dull;
    default: return 0u;
    }
}

/**
 * @brief Non-zero when @p v fits a register of @p n bits: no bit at or above
 * bit @p n.
 *
 * The other half of the convention dp_pn_mls_poly() states. dp_pn_create() and
 * dp_gold_create() MASK a poly, a tap set or a seed to the register, silently,
 * so a value with a bit above it is a different register from the one
 * written: `0x40` on a 5-bit register is no feedback at all, and a seed of 32
 * is the all-zero register. Every caller that takes these numbers from a
 * person refuses what this rejects, rather than letting the mask repair it --
 * the Field grammar (doppler#1624) and a source's `pn_poly` (doppler#1636).
 *
 * @code
 * dp_pn_fits_register (0x12, 5);   // 1: x^5 + x^2 + 1's taps, inside 5 bits
 * dp_pn_fits_register (0x40, 5);   // 0: bit 6, above the register
 * dp_pn_fits_register (~0ull, 64); // 1: a 64-bit register holds every value
 * @endcode
 *
 * @param v  Poly, tap set or seed to test.
 * @param n  Register length in bits; 64 or more accepts every value.
 * @return 1 when @p v has no bit at or above bit @p n, else 0.
 */
JM_FORCEINLINE int
dp_pn_fits_register(uint64_t v, uint32_t n)
{
    return n >= 64u || (v >> n) == 0u;
}

/**
 * @brief The bits of an @p n-bit register: what dp_pn_create() and
 * dp_gold_create() keep of a seed, a poly or a tap set. All ones at 64.
 *
 * A seed is refused when `(seed & dp_pn_register_mask (n)) == 0`, not when
 * `seed == 0`: 128 on a 7-bit register is non-zero and masks to the
 * all-zero register, the fixed point the rule exists to keep out
 * (doppler#1640). A wide seed that masks to non-zero -- 129 to 1 -- is
 * fine, and documented.
 *
 * @param n  Register length in bits.
 * @return `(1 << n) - 1`, or all ones when @p n >= 64.
 */
JM_FORCEINLINE uint64_t
dp_pn_register_mask(uint32_t n)
{
    return n >= 64u ? ~(uint64_t)0 : (((uint64_t)1 << n) - 1u);
}


/**
 * @brief Allocate and initialise a maximal-length-sequence LFSR.
 * The register is seeded from ``seed`` and will produce a pseudo-random
 * binary sequence with period 2^length - 1 for any primitive ``poly``.
 * Both Galois and Fibonacci realizations share the same primitive polynomial
 * and therefore the same period; they differ only in chip ordering/phase.
 *
 * @param poly  Galois feedback tap polynomial (right-shift convention).
 *              The LSB is the tap at position 0 (always 1 for a primitive
 *              poly); bit k=1 means tap at position k. Default 96 (0x60)
 *              is primitive for length=7, giving period 127. The Fibonacci
 *              taps are derived automatically so you only supply one value.
 * @param seed  Initial LFSR register state; must be non-zero WITHIN the
 *              register, `seed & dp_pn_register_mask (length)` -- the all-zero
 *              state is a fixed point, and a seed that masks to it (128 on
 *              7 bits) is refused like 0. Default 1.
 * @param length  Register width in bits, 1..64. The sequence period is
 *              2^length - 1 for a primitive polynomial. Default 7.
 * @param lfsr  Realization: DP_PN_GALOIS (0, default) or DP_PN_FIBONACCI (1).
 *              Any other value selects DP_PN_GALOIS.
 * @return Heap-allocated state, or NULL if @p length is outside 1..64, the
 *         masked @p seed is zero, or allocation fails.
 * @note Caller must call dp_pn_destroy() when done.
 * @code
 * >>> from doppler.wfm import PN
 * >>> import numpy as np
 * >>> p = PN(poly=96, seed=1, length=7)
 * >>> chips = p.generate(127)
 * >>> chips.dtype
 * dtype('uint8')
 * >>> int(chips.sum())   # 64 ones per MLS period (2^(n-1))
 * 64
 * @endcode
 */
dp_pn_state_t *dp_pn_create(uint64_t poly, uint64_t seed, uint32_t length, int lfsr);

/**
 * @brief Allocate and initialise a maximal-length-sequence LFSR.
 * The register is seeded from ``seed`` and will produce a pseudo-random
 * binary sequence with period 2^length - 1 for any primitive ``poly``.
 * Both Galois and Fibonacci realizations share the same primitive polynomial
 * and therefore the same period; they differ only in chip ordering/phase.
 * Leave ``poly`` at 0 and the maximal-length polynomial for ``length`` is
 * used, so ``PN(length=7)`` is the 127-chip m-sequence.
 *
 * @param poly  Galois feedback tap polynomial (right-shift convention).
 *              The LSB is the tap at position 0 (always 1 for a primitive
 *              poly); bit k=1 means tap at position k. 0 (the default)
 *              selects the maximal-length polynomial for ``length``. The
 *              Fibonacci taps are derived automatically so you only supply
 *              one value.
 * @param seed  Initial LFSR register state; must be non-zero WITHIN the
 *              register, `seed & dp_pn_register_mask (length)` -- the all-zero
 *              state is a fixed point, and a seed that masks to it (128 on
 *              7 bits) is refused like 0. Python's default is 1.
 * @param length  Register width in bits, 1..64. The sequence period is
 *              2^length - 1 for a primitive polynomial.
 * @param lfsr  Realization: DP_PN_GALOIS (0, default) or DP_PN_FIBONACCI (1).
 * @return Heap-allocated state, or NULL on a refused argument or allocation
 *         failure.
 * @note Caller must call dp_pn_destroy() when done. A width with no
 *       m-sequence (anything outside 2..64) leaves ``poly`` at 0, which
 *       dp_pn_create() takes verbatim: a register with no feedback.
 * @code
 * >>> from doppler.wfm import PN
 * >>> p = PN(poly=96, seed=1, length=7)
 * >>> chips = p.generate(127)
 * >>> chips.dtype
 * dtype('uint8')
 * >>> int(chips.sum())   # 64 ones per MLS period (2^(n-1))
 * 64
 * >>> int(PN(length=7).generate(127).sum())
 * 64
 * @endcode
 */
dp_pn_state_t *dp_pn_create_mls(uint64_t poly, uint64_t seed, uint32_t length, int lfsr);

/**
 * @brief Destroy a pn instance and release all memory.
 * Idempotent when ``state`` is NULL; safe to call at any point in the
 * lifecycle.  After return the pointer is dangling — do not dereference it.
 *
 * @param state  Pointer to heap-allocated state; may be NULL (no-op).
 * @code
 * >>> from doppler.wfm import PN
 * >>> p = PN(poly=96, seed=1, length=7)
 * >>> p.destroy()   # explicit teardown; no exception
 * @endcode
 */
void dp_pn_destroy(dp_pn_state_t *state);

/**
 * @brief Reset PN to its post-create state.
 * Reloads the LFSR register from the original seed so the sequence restarts
 * from chip 0.  Useful for reproducible captures without re-allocating.
 *
 * @param state  Must be non-NULL.
 * @code
 * >>> from doppler.wfm import PN
 * >>> import numpy as np
 * >>> p = PN(poly=96, seed=1, length=7)
 * >>> a = p.generate(8).copy()
 * >>> p.reset()
 * >>> np.array_equal(a, p.generate(8))
 * True
 * @endcode
 */
void dp_pn_reset(dp_pn_state_t *state);

/* ── Serializable state (standard bytes interface; see dp_state.h) ──────────
 * Only the running LFSR register is serialized; poly / seed / mask / kind /
 * fib_taps / topshift are config restored by the constructor.
 * Envelope: [dp_state_hdr_t][u64 reg]. */
/** @brief State-blob magic for PN (FourCC "PN__"). */
#define DP_PN_STATE_MAGIC DP_FOURCC('P', 'N', '_', '_')
/** @brief State-blob layout version for PN. */
#define DP_PN_STATE_VERSION 1u

/**
 * @brief Serialized-state byte size.
 * @param state  Must be non-NULL (its contents do not affect the size).
 * @return Bytes: the dp_state_hdr_t envelope plus one uint64 register.
 */
size_t dp_pn_state_bytes(const dp_pn_state_t *state);
/**
 * @brief Serialize the LFSR register into @p blob.
 * @param state  Must be non-NULL.
 * @param blob   Caller-owned buffer of at least dp_pn_state_bytes() bytes.
 */
void dp_pn_get_state(const dp_pn_state_t *state, void *blob);
/**
 * @brief Restore the register from a dp_pn_get_state() blob.
 *
 * The poly, length and realization are the receiving instance's own, so
 * restore into an identically built PN.  The register must be what a live
 * one can hold: no bit above the length (the Fibonacci step never masks),
 * and non-zero unless this configuration can reach zero (doppler#2641).
 * Only a Galois @c poly without the x^length term (bit length-1) can: its
 * step is not invertible, so a seed create() accepts may run down to the
 * all-zero register, which then emits zeros forever. Such a PN's own blob
 * restores; every other configuration refuses a zero register.
 *
 * @param state  Must be non-NULL.
 * @param blob   Blob from dp_pn_get_state().
 * @return DP_OK, or DP_ERR_INVALID on a magic, version, endian or size
 *         mismatch, an over-wide register, or a zero register this
 *         configuration cannot reach (@p state untouched).
 */
int dp_pn_set_state(dp_pn_state_t *state, const void *blob);

/**
 * @brief Advance the LFSR one step and return the output chip (0 or 1).
 * Both realizations output the register LSB and then shift right. Galois
 * XORs the tap polynomial on a 1 output bit (internal feedback); Fibonacci
 * computes the parity of all tapped positions and inserts it at the top
 * (external feedback). Same primitive polynomial, same period. Inlined so
 * per-sample modulators (e.g. synth's bpsk/qpsk data source) can pull chips
 * in a tight hot loop without call overhead.
 *
 * @param state  Must be non-NULL.
 * @return Output chip: 0 or 1 (register LSB before the shift).
 */
JM_FORCEINLINE uint8_t
dp_pn_step(dp_pn_state_t *state)
{
    uint8_t bit = (uint8_t)(state->reg & 1u);
    if (state->kind == DP_PN_FIBONACCI) {
        uint64_t fb = (uint64_t)__builtin_parityll(state->reg & state->fib_taps);
        state->reg = (state->reg >> 1) | (fb << state->topshift);
    } else {
        state->reg >>= 1;
        if (bit)
            state->reg ^= state->poly;
        state->reg &= state->mask;
    }
    return bit;
}








/**
 * @brief Output capacity hint for dp_pn_generate(): always 0.
 *
 * The chip count is the caller's @p n, not a function of the state, so
 * there is no state-derived bound; size @p out to @p n.
 *
 * @param state  Unused.
 * @return 0.
 */
size_t dp_pn_generate_max_out(dp_pn_state_t *state);

/**
 * @brief Generate ``n`` chips into ``out`` and advance the LFSR by ``n``
 * positions.  Each element of ``out`` is 0 or 1.  Requesting more than one
 * MLS period is valid — the sequence simply wraps around.  The Python
 * binding returns a zero-copy NumPy uint8 view over a pre-allocated buffer;
 * copy the result before calling generate again if you need a snapshot.
 *
 * @param state  Initialised PN state returned by ``dp_pn_create``.
 * @param n      Number of chips to produce.
 * @param out    Output buffer of at least ``n`` uint8 elements; each element
 *               receives 0 or 1.
 * @param max_out Capacity of @p out in elements. Emission stops there, so the
 *               return value is the number actually written.
 * @return min(n, max_out) chips.
 * @code
 * >>> from doppler.wfm import PN
 * >>> import numpy as np
 * >>> p = PN(poly=96, seed=1, length=7)
 * >>> chips = p.generate(127)
 * >>> chips[:8].tolist()
 * [1, 0, 0, 0, 0, 0, 1, 1]
 * >>> int(chips.sum())   # 64 ones per MLS period
 * 64
 * @endcode
 */
size_t dp_pn_generate(dp_pn_state_t *state, size_t n, uint8_t *out,
                   size_t max_out);
#ifdef __cplusplus
}
#endif

#endif /* PN_CORE_H */
