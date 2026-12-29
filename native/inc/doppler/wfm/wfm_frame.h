/**
 * @file wfm_frame.h
 * @brief A frame's BIT layout, described once and read from both ends.
 *
 * One struct saying what a frame contains, used by the generator that builds
 * it and by the measurer that scores it. The DSSS assembler already stated the
 * reason it must be shared — it is "assembled in one place so TX and RX can
 * never drift" — and this generalises that from one waveform to all of them:
 * `dp_wfm_dsss_desc_chips()` assembles a description and spreads it, rather
 * than carrying a second copy of the layout.
 *
 * ## It describes BITS
 *
 * Not chips, not samples, not levels. Spreading, pulse shaping, oversampling,
 * carrier and SNR layer above and stay `wfm_synth`'s job. That boundary is
 * what lets one descriptor serve an unspread BPSK stream and a two-code DSSS
 * burst alike.
 *
 * ## Every field is a sequence, and the generators already exist
 *
 * The preamble, the sync word and the payload are all `dp_wfm_seq_t`, so "a
 * Gold sync" is a configuration rather than a feature, and `dp_pn_create()` /
 * `dp_gold_create()` stay the only implementations of those sequences.
 *
 * **The generated kinds are the ones that matter.** A literal array is what a
 * caller with real data has; a PN or Gold descriptor is a handful of numbers a
 * receiver can REGENERATE, which is what makes a long-record BER practical —
 * truth for a million-symbol run without a million-symbol array, and a capture
 * reproducible from its metadata alone.
 *
 * ## The CRC is the one we already have
 *
 * `dp_crc16_ccitt()`, over the payload only, MSB-first — the
 * `DP_WFM_STAGE_CRC16` stage, and the `crc` flag of `dp_wfm_frame_fixed()`. A
 * second CRC would be a wire-format decision and nothing is asking for one.
 *
 * @see docs/design/rx-test.md section 7
 */
#ifndef DP_WFM_FRAME_H
#define DP_WFM_FRAME_H

#include <stddef.h>
#include <stdint.h>

#include "doppler/pn/pn_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /** @brief Bits of CRC-16-CCITT, when a frame carries one. */
#define DP_WFM_FRAME_CRC_BITS 16u

  /** @brief Where a run of bits comes from. */
  typedef enum
  {
    DP_WFM_SEQ_LITERAL = 0, /**< a 0/1 array the caller owns */
    DP_WFM_SEQ_PN = 1, /**< dp_pn_create()   — m-sequence, one LFSR         */
    DP_WFM_SEQ_GOLD = 2, /**< dp_gold_create() — two LFSRs, a Gold family */
    DP_WFM_SEQ_DOTTED
    = 3,                /**< alternating 1010…; a line at Rs/2 to settle on */
    DP_WFM_SEQ_DATA = 4 /**< `data:LEN`: LEN bits per frame from the
frame's
                          data source; it has no bits of its own      */
  } dp_wfm_seq_kind_t;

  /**
   * @brief A run of bits, however it is produced.
   *
   * @p len is always the OUTPUT length in bits. For the generated kinds it is
   * independent of the register width — `dp_pn_create()`'s `length` argument is
   * the register width (period `2^n - 1`), while `dp_pn_generate(state, n, …)`
   * decides how many bits come out. Conflating the two is easy and costly, so
   * they are named apart here: @p reg_bits against @p len.
   */
  typedef struct
  {
    /** Which generator produces the bits (@ref dp_wfm_seq_kind_t); decides
        which of the members below are read. */
    dp_wfm_seq_kind_t kind;
    size_t         len; /**< output bits; 0 means the field is absent      */

    const uint8_t *bits; /**< LITERAL only; NULL otherwise                 */

    /* PN: dp_pn_create (poly, seed, reg_bits, lfsr) */
    uint64_t poly; /**< 0 selects `dp_pn_mls_poly(reg_bits)` — the same
                        "default" `wfm_synth`'s `--pn-poly` means. A literal
                        0 reaching dp_pn_create() is a register with no
                        feedback: it emits the seed and then zeros, which is
                        a CONSTANT field that still looks like a field.    */
    uint64_t seed;     /**< 0 selects 1; an all-zero register is a fixed point */
    uint32_t reg_bits; /**< register width 1..64; period 2^reg_bits - 1    */
    int      lfsr; /**< DP_PN_GALOIS (0) or DP_PN_FIBONACCI (1)              */

    /* GOLD: dp_gold_create (taps_a, seed_a, taps_b, seed_b, reg_bits) */
    /** GOLD only: feedback taps of register A, a @p reg_bits wide mask. */
    uint64_t taps_a, seed_a, taps_b, seed_b;
    /** @var dp_wfm_seq_t::seed_a
        GOLD only: register A's seed; 0 selects 1, since an all-zero
        register is a fixed point. */
    /** @var dp_wfm_seq_t::taps_b
        GOLD only: feedback taps of register B, a @p reg_bits wide mask. */
    /** @var dp_wfm_seq_t::seed_b
        GOLD only: register B's seed; 0 selects 1, as for @c seed_a. */
  } dp_wfm_seq_t;

  /** @brief Bytes a field's name may use, NUL included. */
#define DP_WFM_FRAME_NAME_MAX 16
  /**
   * @brief Fields one description may carry.
   *
   * Raised from 8 against a measurement rather than a feeling: the deepest
   * description doppler builds today is SIX fields (ASM, preamble, sync,
   * payload, CRC, R-S parity) and FIVE stages, so 8 left room for two more
   * fields — and a user frame that adds a header and a tail to that shape
   * reaches the old ceiling exactly. The descriptor is a POD carried by
   * value, so the cost is bytes on a stack frame: 1136 -> 2152, which is
   * still a comfortable local.
   */
#define DP_WFM_FRAME_MAX_FIELDS 16
  /** @brief Stages one description may carry. */
#define DP_WFM_FRAME_MAX_STAGES 8

  /**
   * @brief Bits one Field may hold, `LEN * REPS`; the grammar refuses more.
   *
   * Derived, not picked. The longest frame a shipped stage accepts is the
   * CCSDS Reed-Solomon codeblock at its deepest interleaving, 255 symbols x
   * 8 bits x depth 8 = 16320 bits. The margin is 16, the smallest power of
   * two that still admits a Field one whole period of the default CCSDS
   * randomiser long (131071 bits; 8 x 16320 falls 511 short). A Field is a
   * finite run of a frame, so a longer one is a STREAM, which is a data
   * source's job, not a Field's. The bound is checked at parse, before any
   * allocation sized by the caller's number. `ccsds_tm/desc.c` re-derives
   * it from the R-S constants at compile time, so it cannot drift.
   */
#define DP_WFM_FIELD_MAX_BITS 261120

  /**
   * @brief A run of bits inside the assembled frame, `[first, first + n)`.
   *
   * A stage that did not run reports `n == 0`, and its @p first is then zero
   * as well; @p first is meaningful only for a stage that ran.
   */
  typedef struct
  {
    size_t first; /**< first frame-bit index the stage covers */
    size_t n;     /**< bits covered, or 0 if the stage did not run */
  } dp_wfm_frame_span_t;

  /**
   * @brief One field of a frame — a run of bits that appears on the wire.
   *
   * Either the caller supplies the bits (@p seq, any @ref dp_wfm_seq_kind_t)
   * or a stage produces them (@p derived_by non-zero: a CRC trailer, a block
   * of Reed-Solomon check symbols). Both are fields, because both are on the
   * wire, and making the second one a field is what removes the need for a
   * stage to expand the field it covers.
   */
  typedef struct
  {
    /** What this field is called, `""` when the caller did not say.
     *
     * OPTIONAL, and everything keeps working without it: a field is still
     * addressed by index, and a zero-initialised description is still a
     * valid one. What a name buys is the other direction — a receiver
     * slicing a capture asks for `"payload"` rather than for field 2, and a
     * stage's cover reads as a pair of names rather than a pair of offsets
     * into a list the reader has to hold in their head.
     *
     * That is not a cosmetic difference. `derived_by`, `first_field` and
     * `n_fields` are all INDICES into this array, which is precisely why a
     * frame's every parameter has to be passed positionally, and why
     * `dp_frame_create()` takes 38 arguments.
     *
     * A fixed array rather than a pointer, so the description stays a POD
     * that can be copied, compared and stack-allocated — the property the
     * whole representation depends on. */
    char name[DP_WFM_FRAME_NAME_MAX];

    dp_wfm_seq_t seq;  /**< the bits, when the caller supplies them        */
    size_t    reps; /**< repetitions of @p seq, verbatim; 0 means one   */
    size_t    bits; /**< derived only: length in bits, sized by its stage */
    /** 0 when the caller supplies this field; otherwise the index of the
        producing stage, plus one. The `+1` is so a zero-initialised field is
        a caller-supplied one rather than silently the output of stage 0. */
    unsigned derived_by;

    /** A COUNT field says how long a run of other fields is, as a frame's
        own length field does: `count_fields` fields from index
        `count_first`, in units of `count_unit` bits (0 reads as 1), plus
        `count_offset`. `count_fields` 0 means the field is not a count. It
        has @p bits and no sequence, and is not a stage's output: it is
        filled before any stage runs, so a CRC may cover it. Set by
        @ref dp_wfm_frame_set_count. */
    unsigned count_first;
    unsigned count_fields; /**< fields counted; 0 = not a count      */
    unsigned count_unit;   /**< bits a unit; 0 reads as 1            */
    int      count_offset; /**< added to the units: -1 for "minus 1" */

    /** Non-zero on the field a receiver finds the frame by, when the caller
        names it; see @ref dp_wfm_frame_set_marker. */
    unsigned marker;
    /** Non-zero on a field that holds the described bits in every frame;
        see @ref dp_wfm_frame_set_fixed. */
    unsigned fixed;
  } dp_wfm_field_t;

  /**
   * @brief Stage kinds doppler itself names.
   *
   * **A stage's kind is an open `uint32_t`, not this enumeration.** These are
   * the values doppler has allocated; a caller allocates its own from
   * @ref DP_WFM_STAGE_USER upward and supplies the kernel through
   * @ref dp_wfm_frame_ops_t. That is the difference between a description a
   * caller can extend and a fixed menu — and a closed enum here would make
   * "a mission that is not CCSDS" a pull request against this header rather
   * than a configuration, which is the opposite of the point.
   *
   * The value is only ever a lookup key. Nothing in this component switches
   * on it exhaustively, so an unrecognised kind is not undefined behaviour:
   * it finds no kernel and the assembly is REFUSED, which is the honest
   * answer and is the same one a declared-but-unsupplied stage already gets.
   */
  typedef enum
  {
    DP_WFM_STAGE_CRC16     = 0, /**< dp_crc16_ccitt over the covered input  */
    DP_WFM_STAGE_RS        = 1, /**< a Reed-Solomon code, interleaved       */
    DP_WFM_STAGE_RANDOMISE = 2, /**< XOR a pseudo-random sequence, in place */
    DP_WFM_STAGE_CONV      = 3, /**< a convolutional code                   */
    /** A block interleaver: permute in place, length unchanged. Applied
        AFTER the outer code, so a burst spreads ACROSS codewords rather
        than inside one. @c depth is the row count and @c unit_bits the
        unit; the column count is derived from the span it covers, because
        a stage's cover is what says how much there is to permute. */
    DP_WFM_STAGE_INTERLEAVE = 4,
    /** A BCH code over whole codewords, in place. */
    DP_WFM_STAGE_BCH = 5,

    /**
     * @brief First kind reserved for callers; doppler never allocates here.
     *
     * A caller's own stage takes `DP_WFM_STAGE_USER + n`. The guarantee is
     * one-directional and that is what makes it useful: doppler promises not
     * to allocate at or above this value, so a kind chosen today cannot
     * collide with a built-in added later. Below it is doppler's to grow.
     */
    DP_WFM_STAGE_USER = 0x1000u
  } dp_wfm_stage_kind_t;

  /**
   * @brief One transform, and — the whole point — the fields it covers.
   *
   * **@p n_fields is load-bearing, not a refinement.** `ccsds_tm_frame.h`
   * states the failure this prevents: *"any chain of optional transforms
   * applied to 'the frame' is right at three stage boundaries and wrong at
   * the fourth, and wrong in the direction that still encodes, still decodes
   * against itself, and syncs to nothing."* A stage that inherited "whatever
   * ran before me" would be that chain. CCSDS is the case that proves it —
   * the marker is covered by the inner code and by neither the outer code nor
   * the randomiser — and any frame with a sync word has the same shape.
   *
   * The cover is what the stage OCCUPIES on the wire, so for a code it is the
   * information *and* the check symbols it derives. What the stage reads is
   * the cover minus the fields it derives, which is why both are one
   * declaration rather than two that can disagree.
   */
  typedef struct
  {
    /** The stage's kind: a @ref dp_wfm_stage_kind_t value, or a caller's own
        from @ref DP_WFM_STAGE_USER up. Open on purpose — see the enum. */
    uint32_t kind;
    unsigned first_field; /**< first field covered                */
    unsigned         n_fields;    /**< fields covered; 0 = does not run   */
    unsigned         depth;       /**< RS / INTERLEAVE: interleaving depth */

    /** INTERLEAVE: bits per interleaved unit; 0 reads as 1. Not folded into
        @c depth, because the two are independent — depth 8 over octets and
        depth 8 over bits are different permutations of the same span, and
        only one of them protects an octet-oriented outer code. */
    unsigned unit_bits;

    /** A stage that consumes the assembled frame and emits a DIFFERENT
        stream sets these: the output is `n * emit_num / emit_den` bits.
        `emit_num == 0` means the stage stays inside the frame. Only the
        inner code does the former today, and it is exactly why
        @ref dp_wfm_frame_desc_layout_t reports @p frame_bits and @p out_bits
        as two numbers rather than one.

        An emitting stage **covers the WHOLE frame and comes last: no stage
        that runs may follow it, a second emitting one included**. Both are
        properties of @ref dp_wfm_frame_assemble rather than rules invented
        for their own sake: it hands @p emit the whole assembled frame and
        requires exactly `out_bits` back, so a cover narrower than the frame
        describes something no kernel is ever asked to do, and once the
        stream is written the frame is gone, so a later stage has nothing to
        work on.
        @ref dp_wfm_frame_desc_layout refuses both — see there for why that is
        the right place to say so. A stage that rewrites part of the frame
        in place is what a partial cover is FOR; that stage sets
        `emit_num = 0` and an @c in_unit kernel. */
    unsigned emit_num, emit_den;
    /** @var dp_wfm_stage_t::emit_den
        Denominator of an emitting stage's output ratio: the stage emits
        `n * emit_num / emit_den` bits for an `n`-bit frame. Read only when
        @c emit_num is non-zero. */
  } dp_wfm_stage_t;

  /**
   * @brief A frame as a description: what is on the wire, and what covers it.
   *
   * Two lists, ordered independently, because order and coverage are
   * independent axes: @p field is ordered by POSITION on the wire and
   * @p stage by APPLICATION. In a CCSDS CADU the marker is inserted third and
   * covered by the stage applied fourth, which a single ordered list cannot
   * say.
   *
   * A standard's framing is a CONFIGURATION of this, in the same way
   * `dp_CCSDS_TM_CONV` configures `dp_conv_code_t` and `dp_CCSDS_TM_RS` configures
   * `dp_rs_code_t`. The common frame is the first such configuration and is
   * built by @ref dp_wfm_frame_fixed.
   *
   * @see docs/design/frame-description.md
   */
  typedef struct
  {
    /** The fields in wire order; entries `[0, n_fields)` are in use. */
    dp_wfm_field_t field[DP_WFM_FRAME_MAX_FIELDS];
    /** Fields in use, 0 to @ref DP_WFM_FRAME_MAX_FIELDS; written by
        @ref dp_wfm_frame_add_field and @ref dp_wfm_frame_add_derived. */
    unsigned    n_fields;
    /** The stages in application order; entries `[0, n_stages)` are in
        use. */
    dp_wfm_stage_t stage[DP_WFM_FRAME_MAX_STAGES];
    /** Stages in use, 0 to @ref DP_WFM_FRAME_MAX_STAGES; written by
        @ref dp_wfm_frame_add_stage and @ref dp_wfm_frame_add_stage_at. */
    unsigned    n_stages;
  } dp_wfm_frame_desc_t;

  /** @brief Where every field and every stage landed. */
  typedef struct
  {
    size_t   field_off[DP_WFM_FRAME_MAX_FIELDS];  /**< bit offset per field  */
    size_t   field_bits[DP_WFM_FRAME_MAX_FIELDS]; /**< bits per field        */
    /** Entries of @p field_off and @p field_bits in use: the description's
        field count. */
    unsigned n_fields;

    dp_wfm_frame_span_t stage[DP_WFM_FRAME_MAX_STAGES]; /**< what each stage covers   */
    /** Entries of @p stage in use: the description's stage count. */
    unsigned   n_stages;

    size_t frame_bits; /**< the assembled frame, every field end to end   */
    size_t out_bits;   /**< what leaves the last stage that emits a new
                            stream; equals @p frame_bits when none does   */
  } dp_wfm_frame_desc_layout_t;

  /**
   * @brief What undoing one stage found.
   *
   * One shape for every checking stage, because a caller doing frame
   * accounting wants to compare them rather than learn a struct per code. A
   * CRC reports one unit that is either good or not; an interleaved outer
   * code reports one unit per codeword, with the repair work it did. A stage
   * that only masks or rearranges bits, a randomizer or an interleaver, is
   * undone and reports 0 units, because it can find nothing wrong.
   *
   * @p corrected and @p symbols are the honest measure of how hard the link
   * is running: `ok == units` with a rising @p symbols is a margin being
   * spent, and it is spent before it is lost.
   */
  typedef struct
  {
    unsigned units;     /**< things checked: codewords, or 1 for a CRC;
                             0 when the stage cannot find an error        */
    unsigned ok;        /**< how many are good AFTERWARDS — clean or fixed */
    unsigned corrected; /**< how many needed and received repair           */
    /** Units that are good from the start of the span up to the first bad
        one, so a receiver knows whether the bits it needs first are right
        when a later unit failed. @ref dp_wfm_frame_check sets it to
        @p units when all are good. When one is not, it is what the kernel
        says: 0 from one whose units do not follow each other in the span,
        as interleaved codewords do not. */
    unsigned leading;
    unsigned symbols;   /**< symbol errors repaired across the span        */
    int      checked;   /**< 0 when the receiver does not reverse this
                             stage here; its counts are then meaningless  */
  } dp_wfm_frame_stage_rx_t;

  /**
   * @brief What @ref dp_wfm_frame_check found, stage by stage.
   *
   * Indexed the same as the description's stages, so a caller reads the
   * result beside the declaration that produced it.
   */
  typedef struct
  {
    /** One result per stage, indexed as the description's @c stage. */
    dp_wfm_frame_stage_rx_t stage[DP_WFM_FRAME_MAX_STAGES];
    /** Entries of @p stage in use: the description's stage count. */
    unsigned             n_stages;
    unsigned             checked; /**< stages actually reversed here       */
  } dp_wfm_frame_rx_t;

  /**
   * @brief How one kind of stage actually transforms bits.
   *
   * The description is pure data and names a stage by @ref
   * dp_wfm_stage_kind_t; this is where the arithmetic for that kind comes
   * from. The split is a LAYERING requirement, not a taste: `ccsds_tm` must
   * depend on this file to describe a CADU, so this file must not call
   * `ccsds_tm`'s kernels, or the two components form a cycle. The kernels
   * arrive as a table instead, from whichever component owns them.
   *
   * It is also what makes the description open. A caller with a stage doppler
   * has never heard of supplies its own entry rather than waiting for an enum
   * to grow.
   *
   * Exactly one of the two is set. @p in_unit rewrites the stage's span where
   * it lies; @p emit consumes the assembled frame and produces a different
   * stream.
   *
   * **A stage's derived field is the LAST field of its cover**, which is what
   * lets one in-place signature serve a CRC, an outer code and a randomiser
   * alike: the op receives the whole span, reads the information at its head
   * and writes the check symbols into its tail. @ref dp_wfm_frame_desc_layout
   * refuses a description that breaks it.
   */
  typedef struct
  {
    /** The kind this entry implements; matched against @ref dp_wfm_stage_t's.
        */
    uint32_t kind;

    /** Rewrite @p n bits at @p bits, in place. Returns 0 on success. */
    int (*in_unit) (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
                    void *user);

    /** Consume @p n bits at @p in and write the new stream to @p out.
        Returns the bits written, or 0 on refusal. @p out may overlap @p in:
        the frame is assembled in the TAIL of the caller's buffer and the
        stream is written from its head, so an implementation must read each
        input bit before writing the output bits that displace it — which is
        the order any expanding code writes in anyway. */
    size_t (*emit) (const dp_wfm_stage_t *st, const uint8_t *in, size_t n,
                    uint8_t *out, size_t max_out, void *user);

    /** Undo the stage over its span on the RECEIVE side, correcting @p bits
        in place and reporting what was found. Returns 0 on success, -1 if
        the span is the wrong shape for this stage.

        A stage with no @p undo is not an error — it is a stage the receiver
        does not reverse HERE. The inner code is the case: it is streaming
        and emits its decisions `depth` bits late, so it is undone before
        frame synchronisation and a frame checker never sees channel symbols.
        @ref dp_wfm_frame_check reports such a stage as not-checked rather than
        as passed, which are different answers.

        A kernel that verified nothing sets @c checked and leaves @c units at
        0. It must never report a unit it could not have found bad: a frame
        of nothing but such stages would then pass on noise. */
    int (*undo) (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
                 dp_wfm_frame_stage_rx_t *rx, void *user);
  } dp_wfm_stage_op_t;

  /**
   * @brief The kernels an assembly runs, and whatever state they carry.
   *
   * Looked up by kind, and EXTENDS the built-ins rather than replacing them —
   * so a table supplying an outer code does not have to restate the CRC. A
   * stage whose kind is in neither table is a **refusal**, never a silent
   * skip: a stage that quietly did not run produces a frame that still
   * assembles, still decodes against itself, and syncs to nothing.
   */
  typedef struct
  {
    const dp_wfm_stage_op_t *op;   /**< table, looked up by kind         */
    unsigned              n_op; /**< entries in @p op                 */
    void                 *user; /**< handed to every op it calls      */
  } dp_wfm_frame_ops_t;

  /**
   * @brief Index of the field called @p name, or -1.
   *
   * The lookup the whole naming idea rests on, and it is deliberately the
   * ONLY one: names resolve to indices here and nowhere else, so every
   * existing index-taking entry point keeps working unchanged and there is
   * one place a rename can be wrong.
   *
   * An empty or NULL @p name finds nothing rather than matching the first
   * unnamed field — an unnamed field is anonymous, not named `""`, and
   * matching it would make an unnamed description answer questions about
   * fields it does not have.
   *
   * @param d     the description.
   * @param name  the field name, NUL-terminated.
   * @return the field's index, or -1 if @p d or @p name is NULL, @p name is
   *         empty, or no field carries it.
   */
  int dp_wfm_frame_field_index (const dp_wfm_frame_desc_t *d,
                                const char                *name);

  /**
   * @brief Append a named field. Returns its index, or -1.
   *
   * The building half of the description, and the reason a name is worth
   * carrying: a caller says what a field IS rather than counting positions,
   * and the stage that covers it says so by name too.
   *
   * @param d     the description; appended in wire order.
   * @param name  the field's name, or NULL/"" to leave it anonymous.
   * @param seq   where the bits come from; copied by value, so the LITERAL
   *              kind still borrows the caller's array and the caller still
   *              owns it for as long as @p d is used.
   * @param reps  repetitions of @p seq, verbatim; 0 means one.
   * @return the new field's index, or -1 if @p d or @p seq is NULL, the
   *         description is full, or @p name is already taken. It also refuses
   *         a field whose bits, `seq->len * max(reps, 1)`, do not fit a
   *         size_t: such a value has no size to hold it (#3321). Nothing
   *         tighter is applied here. The Field TEXT grammar's bound
   *         (@ref DP_WFM_FIELD_MAX_BITS) is for text; a frame is as long as
   *         the layout can sum, and the layout refuses a wrap.
   */
  int dp_wfm_frame_add_field (dp_wfm_frame_desc_t *d, const char *name,
                           const dp_wfm_seq_t *seq, size_t reps);

  /**
   * @brief Append a named DERIVED field — one a stage will fill. Returns its
   * index, or -1.
   *
   * A field with a declared length and no source: a CRC trailer, a block of
   * R-S check symbols. Its producer is wired by @ref dp_wfm_frame_add_stage,
   * not named here, because a stage does not exist yet when the field it
   * derives is appended — fields are ordered by POSITION and stages by
   * APPLICATION, and this is where those two orders meet.
   *
   * @param d     the description.
   * @param name  the field's name, or NULL/"" for anonymous.
   * @param bits  its length, which its stage decides and the caller states.
   * @return the new field's index, or -1 on NULL, a full description, a
   *         zero @p bits, or a name already taken. A width is not bounded
   *         here: the layout refuses a description whose sums wrap (#3321).
   */
  int dp_wfm_frame_add_derived (dp_wfm_frame_desc_t *d, const char *name,
                             size_t bits);

  /**
   * @brief Append a stage covering `[first .. last]` BY NAME. Returns its
   * index, or -1.
   *
   * The cover is the whole point of the representation and this is the form
   * that reads: `add_stage(d, DP_WFM_STAGE_CRC16, "payload", "crc")` says what
   * three integers used to.
   *
   * **It wires a derived field's producer for you**, and that is applying an
   * invariant rather than adding one: @ref dp_wfm_frame_desc_layout already
   * refuses a description whose derived field is not the LAST of its
   * producing stage's cover, so a field with a declared length and no source
   * sitting at the end of this cover has exactly one possible producer. It
   * is wired here so a caller cannot state it a second, different way.
   *
   * @param d      the description.
   * @param kind   a @ref dp_wfm_stage_kind_t value, or a caller's own from
   *               @ref DP_WFM_STAGE_USER up.
   * @param first  name of the first field covered.
   * @param last   name of the last field covered; may equal @p first.
   * @return the new stage's index, or -1 on NULL, a full description, a name
   *         neither field carries, or @p last before @p first.
   */
  int dp_wfm_frame_add_stage (dp_wfm_frame_desc_t *d, uint32_t kind,
                           const char *first, const char *last);

  /**
   * @brief Append a stage covering `n_fields` fields from index `first`.
   * Returns its index, or -1.
   *
   * The index form of @ref dp_wfm_frame_add_stage, which resolves its two
   * names and calls this. Both wire a derived field's producer the same way,
   * by the one rule stated there, so a caller counting fields and a caller
   * naming them build the same description.
   *
   * @param d         the description.
   * @param kind      a @ref dp_wfm_stage_kind_t value, or a caller's own.
   * @param first     index of the first field covered.
   * @param n_fields  fields covered; 0 means the stage does not run.
   * @return the new stage's index, or -1 on NULL or a full description. A
   *         cover past the fields is not refused here: the layout judges it.
   */
  int dp_wfm_frame_add_stage_at (dp_wfm_frame_desc_t *d, uint32_t kind,
                                 unsigned first, unsigned n_fields);

  /**
   * @brief Make a field the count of others: a length in the frame itself.
   *
   * The field was appended with @ref dp_wfm_frame_add_derived, which gives
   * its width; this says what it counts. It is a call of its own because
   * the counted fields usually come after it. Its value is
   * `bits of [first .. last] / unit_bits + offset`, sent most significant
   * bit first, and is worked out at each assembly.
   *
   * @param d          the description.
   * @param name       the field that holds the count.
   * @param first      name of the first field counted.
   * @param last       name of the last field counted; may equal @p first. The
   *                   run may include @p name.
   * @param unit_bits  bits in one unit: 8 counts octets; 0 reads as 1.
   * @param offset     added to the units: -1 for a length sent minus one.
   * @return 0, or -1 on NULL, a name no field carries, @p last before
   *         @p first, or a @p name that has bits of its own or that a stage
   *         fills. Whether the count fits is the layout's to judge
   *         (@ref dp_wfm_frame_desc_layout), once every field is there.
   *
   * @see docs/design/frame-description.md
   *
   * @code
   * const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 24 };
   * dp_wfm_frame_desc_t d    = { 0 };
   * dp_wfm_frame_add_derived (&d, "length", 8);
   * dp_wfm_frame_add_field (&d, "data", &data, 1);
   * if (dp_wfm_frame_set_count (&d, "length", "length", "data", 8, -1) != 0)
   *   return 1;
   * uint8_t payload[24] = { 0 }, frame[32];
   * dp_wfm_frame_assemble_data (&d, NULL, payload, frame, 32);
   * // four octets, minus one: frame starts 0 0 0 0 0 0 1 1
   * if (frame[5] != 0 || frame[6] != 1 || frame[7] != 1)
   *   return 1;
   * @endcode
   */
  int dp_wfm_frame_set_count (dp_wfm_frame_desc_t *d, const char *name,
                              const char *first, const char *last,
                              unsigned unit_bits, int offset);

  /**
   * @brief Name the field a receiver finds the frame by.
   *
   * dp_wfm_frame_desc_marker() works the marker out where a stage tells it:
   * the last given field ahead of what the stages cover. Without a stage a
   * header's given bits look like a marker too, and the caller names the one
   * to look for. Naming a second field moves the mark.
   *
   * @param d     the description.
   * @param name  a field whose bits are given: a literal, or a generated
   *              sequence that is not the alternating run.
   * @return 0, or -1 with @p d unchanged: no field of that name, or one whose
   *         bits are not given (data, a count, a field a stage fills), or an
   *         alternating run, which looks the same two bits later. A marker
   *         that a stage covers, or that stands behind a field whose bits
   *         vary, is refused by dp_wfm_frame_desc_marker(), once every field
   *         and stage is there.
   *
   * @code
   * static const uint8_t word[8] = { 1, 1, 1, 0, 1, 0, 1, 1 };
   * static const uint8_t id[4]   = { 0, 1, 1, 0 };
   * const dp_wfm_seq_t w = { .kind = DP_WFM_SEQ_LITERAL, .bits = word,
   *                          .len = 8 };
   * const dp_wfm_seq_t i = { .kind = DP_WFM_SEQ_LITERAL, .bits = id,
   *                          .len = 4 };
   * const dp_wfm_seq_t p = { .kind = DP_WFM_SEQ_DATA, .len = 24 };
   * dp_wfm_frame_desc_t d = { 0 };
   * dp_wfm_frame_add_field (&d, "sync", &w, 1);
   * dp_wfm_frame_add_field (&d, "id", &i, 1);
   * dp_wfm_frame_add_field (&d, "data", &p, 1);
   * size_t n, off, gap;
   * // no stage says where the marker ends: refused until it is named
   * if (dp_wfm_frame_desc_marker (&d, NULL, 0, &n, &off, &gap, NULL) == 0)
   *   return 1;
   * if (dp_wfm_frame_set_marker (&d, "sync") != 0
   *     || dp_wfm_frame_desc_marker (&d, NULL, 0, &n, &off, &gap, NULL) != 0
   *     || n != 8)
   *   return 1;
   * @endcode
   */
  int dp_wfm_frame_set_marker (dp_wfm_frame_desc_t *d, const char *name);

  /**
   * @brief Say that a field holds the described bits in every frame.
   *
   * For a receiver: a start with other bits there is no frame. A version or
   * a spare field is such a field; an identifier or a sequence number is not,
   * although a description gives bits for it as well, because the next frame
   * has others. Nothing is checked unless it is said here.
   *
   * It changes nothing that is sent.
   *
   * @param d     the description.
   * @param name  a field whose bits are given.
   * @return 0, or -1 with @p d unchanged: no field of that name, or one whose
   *         bits are not given (data, a count, a field a stage fills).
   */
  int dp_wfm_frame_set_fixed (dp_wfm_frame_desc_t *d, const char *name);

  /**
   * @brief Give the data field the length a received count says.
   *
   * The receive side of @ref dp_wfm_frame_set_count. A receiver reads the
   * count field from a frame's first bits and calls this; the layout of
   * @p d is then that frame's.
   *
   * @param d      the description; its data field's length is changed.
   * @param count  the count field's value, as received.
   * @param why    on refusal, receives a static sentence; may be NULL.
   * @return 0, or -1 with @p why set and @p d unchanged: no count field, or
   *         a count no frame of this description can have (shorter than the
   *         fields that are always there, or wider than the field). A
   *         receiver takes that as a false marker.
   */
  int dp_wfm_frame_desc_resize (dp_wfm_frame_desc_t *d, uint64_t count,
                                const char **why);

  /**
   * @brief Bits of the longest frame a description can stand for.
   *
   * With a count field, the frame whose count is the largest the field
   * holds; without one, the one length it has. A receiver sizes its buffer
   * from this.
   *
   * @param d  the description.
   * @return the frame's bits before any emitting stage, or 0 if @p d does
   *         not lay out or no frame has the largest count.
   */
  size_t dp_wfm_frame_desc_max_bits (const dp_wfm_frame_desc_t *d);

  /**
   * @brief The bits of the shortest frame the description can have.
   *
   * The other end of dp_wfm_frame_desc_max_bits(): with a count field, the
   * layout at the smallest count that leaves the data field a bit or more.
   * Once a receiver holds this many, the count is in, whatever it says.
   *
   * @param d  the description; unchanged.
   * @return the length in bits, or 0 when @p d does not lay out or no count
   *         its field can hold is a frame.
   */
  size_t dp_wfm_frame_desc_min_bits (const dp_wfm_frame_desc_t *d);

  /**
   * @brief The data field: the one whose bits come from a data source.
   *
   * @param d     the description.
   * @param bits  receives the bits it takes for one frame, `LEN * REPS`:
   *              how much data one dp_wfm_frame_assemble_data() reads. 0
   *              without a data field; may be NULL.
   * @return the field's index, or -1 without one.
   */
  int dp_wfm_frame_desc_data_field (const dp_wfm_frame_desc_t *d,
                                    size_t *bits);

  /**
   * @brief The gap a frame opens with, in bits.
   *
   * A first field of literal zeros that no stage covers. A covered field of
   * zeros is no gap, because a randomizer or a code sends something else.
   * The field's name plays no part, so in a description with no stage at all
   * a header that starts with zeros counts as a gap: nothing in such a
   * description tells the two apart.
   *
   * @param d  the description.
   * @return the gap's length, or 0 without one or if @p d does not lay out.
   *
   * @see docs/design/async-receiver-frame.md, what a receiver uses it for.
   */
  size_t dp_wfm_frame_desc_gap (const dp_wfm_frame_desc_t *d);

  /**
   * @brief The marker a receiver finds a frame by, and the gap ahead of it.
   *
   * The marker is the field @ref dp_wfm_frame_set_marker named, or else the
   * last field of given bits ahead of the first field that a stage covers or
   * whose bits are not known in advance. For the CCSDS 415.1-B-1 period it is
   * the start sequence. With several such fields and no stage behind them,
   * nothing says which it is, and it has to be named. A dotted field is
   * never the marker: an alternating run looks the same two symbols later,
   * and inverted one symbol later, so it gives neither place nor sign.
   *
   * The gap is dp_wfm_frame_desc_gap()'s; it may be absent, and it is never
   * the marker.
   *
   * @param d       the description.
   * @param marker  receives the marker's bits, one per byte; NULL only
   *                sizes.
   * @param max     capacity of @p marker.
   * @param len     receives the marker's length in bits.
   * @param off     receives the marker's first bit in the frame.
   * @param gap     receives the gap's length in bits, 0 without one.
   * @param why     on refusal, receives a static sentence naming the fix;
   *                may be NULL.
   * @return 0, or -1 with @p why set and @p len, @p off and @p gap
   *         unwritten: the description does not lay out, the named field
   *         does not qualify, several do and none is named, or none does
   *         (a convolutional code covers the whole frame, so with one there
   *         is no marker on the wire), a generated field does not generate,
   *         or @p max is too small.
   *
   * @see docs/design/frame-description.md, the model, and
   *      docs/design/async-receiver-frame.md, the receiver that uses it.
   */
  int dp_wfm_frame_desc_marker (const dp_wfm_frame_desc_t *d, uint8_t *marker,
                                size_t max, size_t *len, size_t *off,
                                size_t *gap, const char **why);

  /**
   * @brief Write @p s's bits, whatever produces them. Returns the count.
   *
   * The one place a `dp_wfm_seq_t` becomes bits. A descriptor materialises its
   * own fields through this, and a consumer that takes a RAW ARRAY rather
   * than a description -- the DSSS chip builder is the one in this tree --
   * calls it to expand a generated sequence into a buffer first. Without
   * that, `bits` is NULL for every generated kind and the array consumer
   * reads through it.
   *
   * @param s        the sequence; a LITERAL copies, the generated kinds run
   *                 their generator.
   * @param out      receives @p s->len bits, one per byte.
   * @param max_out  capacity; 0 is returned if @p s->len exceeds it.
   * @return bits written, or 0 if the sequence is unbuildable (a LITERAL
   *         with no array, a length past @p max_out, a generator that
   *         refused its own parameters) or has no bits of its own
   *         (@ref DP_WFM_SEQ_DATA, whose bits are its data source's).
   */
  size_t dp_wfm_seq_bits (const dp_wfm_seq_t *s, uint8_t *out, size_t max_out);

  /**
   * @brief The PN generator a @ref DP_WFM_SEQ_PN sequence names, at its first
   * bit. NULL if it names none.
   *
   * The ONE resolution of a PN sequence's defaults: a zero `poly` is the
   * maximal-length polynomial for its register (and a register that has none
   * is refused), and a zero `seed` is 1. @ref dp_wfm_seq_bits renders a
   * field through it, and a `pn:0` data source keeps one running across
   * frames, so a stream's chunk `k` is bits `[k LEN, (k+1) LEN)` of the very
   * sequence its Field names.
   *
   * @param s  a sequence of kind @ref DP_WFM_SEQ_PN; any other kind is NULL.
   * @return a generator the caller frees with `dp_pn_destroy()`, or NULL.
   *
   * @code
   * dp_wfm_seq_t      q = { .kind = DP_WFM_SEQ_PN, .len = 31, .reg_bits = 5 };
   * dp_pn_state_t *p = dp_wfm_seq_pn_create (&q);
   * uint8_t        b[31];
   * dp_pn_generate (p, 31, b, 31);   // one period of the 5-bit m-sequence
   * dp_pn_destroy (p);
   * @endcode
   */
  dp_pn_state_t *dp_wfm_seq_pn_create (const dp_wfm_seq_t *s);

  /**
   * @brief Write a field's bits: its sequence once, then repeated. Returns
   * the count.
   *
   * The one place a field's REPETITION is expanded, used by
   * @ref dp_wfm_frame_assemble for every caller-supplied field and by
   * @ref dp_wfm_field_bits for a field given as text. A repetition is the
   * same bits again, never fresh ones: a generated field that drew new bits
   * per repetition would not be a periodic acquisition target, and coherent
   * integration across the repetitions would be void.
   *
   * @param f        the field; `reps == 0` means one. A DERIVED field has no
   *                 source of its own and is refused.
   * @param out      receives `f->seq.len * reps` bits, one per byte.
   * @param max_out  capacity of @p out in bits.
   * @return bits written, or 0 if the field is derived, empty, larger than
   *         @p max_out, a data field (its bits are its data source's), or
   *         its sequence cannot be built. On 0, @p out may
   *         have been partly written.
   *
   * @code
   * dp_wfm_field_t f;
   * uint8_t    *owned;
   * uint8_t     b[124];
   * dp_wfm_field_parse ("pn:31:5*4", &f, &owned, NULL);
   * dp_wfm_field_render (&f, b, sizeof b);   // 124: one period, then 3 copies
   * free (owned);   // NULL for a generated field; a literal's bits otherwise
   * @endcode
   */
  size_t dp_wfm_field_render (const dp_wfm_field_t *f, uint8_t *out,
                              size_t max_out);

  /**
   * @brief Read one Field from its text form.
   *
   * The ONLY reader of the grammar every text face shares — the CLI, a JSON
   * scene and `field_bits()` in Python all call this, and none restates it
   * (docs/design/frame-description.md §F.1):
   *
   * @code{.unparsed}
   * field  := seq [ "*" REPS ]                       REPS >= 1
   * seq    := bin | hex | pn | gold | dotted
   * bin    := [01]+
   * hex    := "0x" [0-9A-Fa-f]+                       4 bits a digit, MSB first
   * pn     := "pn:" LEN ":" REG [":" SEED [":" POLY]] [":" LFSR]
   * gold   := "gold:" LEN ":" REG ":" TA ":" SA ":" TB ":" SB
   * dotted := "dotted:" LEN
   * LFSR   := "galois" | "fibonacci"                  default galois
   * @endcode
   *
   * A number is decimal, or hex after `0x`, and must be consumed WHOLE:
   * `12abc`, `-1`, ` 5` and an empty field (`pn::10`) are refused, not read
   * as far as they go. A leading `0` is decimal, never octal. `LEN` is the
   * output length and must be > 0; `REG` is the register width, 1..64. A
   * `pn` with no `POLY` means the maximal-length polynomial for its
   * register, so a register that has none (width 1) is refused unless a
   * `POLY` is given.
   * `LEN * REPS` is at most @ref DP_WFM_FIELD_MAX_BITS, and the refusal names
   * that number: a longer run is a stream, not a Field.
   * A `0`/`1` string with any other character in it is refused rather than
   * filtered, because a typo that quietly shortens a sync word syncs to
   * nothing and fails nowhere.
   *
   * `data:LEN` parses to a @ref DP_WFM_SEQ_DATA field: LEN bits per frame,
   * drawn from the frame's data source, so the description knows its
   * length and never its bits. `LEN` must be > 0 and nothing may follow
   * it (docs/design/payload-data-source.md).
   *
   * @param spec   NUL-terminated text.
   * @param field  receives the field: `name` empty, `derived_by` 0, `reps`
   *               as written (1 when absent). Untouched on refusal.
   * @param owned  receives the allocated bit array of a LITERAL field, which
   *               `field->seq.bits` points into and the caller must `free()`;
   *               NULL for a generated kind. Untouched on refusal.
   * @param why    optional; receives a STATIC sentence naming the cause of a
   *               refusal, NULL on success. Never freed.
   * @return @ref DP_OK, or @ref DP_ERR_INVALID for text outside the
   *         grammar. A literal's storage is at most four times the spec's
   *         length, so it is allocated with the abort-on-OOM helper.
   *
   * @code
   * dp_wfm_field_t f;
   * uint8_t    *owned;
   * const char *why;
   * if (dp_wfm_field_parse ("pn:31:5*4", &f, &owned, &why) != DP_OK)
   *   fprintf (stderr, "error: %s\n", why);
   * // f.seq.kind == DP_WFM_SEQ_PN, f.seq.len == 31, f.seq.reg_bits == 5,
   * // f.reps == 4, owned == NULL
   * @endcode
   */
  int dp_wfm_field_parse (const char *spec, dp_wfm_field_t *field,
                          uint8_t **owned, const char **why);

  /**
   * @brief Read an unsigned integer the way a Field's numbers are read.
   *
   * THE number reader of the Field grammar, public so that a caller reading
   * integers from text -- wfmgen's numeric flags -- applies the same rule
   * rather than a second one (doppler#1611): decimal, or hex after `0x`
   * (`0X`), consumed WHOLE. A sign, a space, a trailing character, an empty
   * token, a bare `0x` and a value past `UINT64_MAX` are refused, and a
   * leading `0` is decimal, never octal.
   *
   * @param p  the text; need not be NUL-terminated.
   * @param n  its length in bytes.
   * @param v  receives the value; untouched on refusal.
   * @return 0, or -1 for text outside the rule.
   *
   * @code
   * uint64_t v;
   * int ok  = dp_wfm_parse_u64 ("0x10", 4, &v); // 0, v == 16
   * int dec = dp_wfm_parse_u64 ("010", 3, &v);  // 0, v == 10, not octal
   * int bad = dp_wfm_parse_u64 ("4x", 2, &v);   // -1, v unchanged
   * @endcode
   */
  int dp_wfm_parse_u64 (const char *p, size_t n, uint64_t *v);

  /**
   * @brief Write a field's canonical text form. Returns its length.
   *
   * The ONLY writer of the grammar, and the inverse of
   * @ref dp_wfm_field_parse. Parsing what this writes gives back the same
   * field, for every field it accepts. The form is canonical, so two equal
   * fields print identically:
   *
   * - a literal prints as `0x…` hex when its length is a multiple of 4, and
   *   as `0`/`1` digits otherwise;
   * - a generator prints only what differs from its defaults — a zero seed
   *   or poly is omitted unless a later number needs its position, and
   *   `galois` is never written;
   * - `*REPS` appears only when `reps > 1`.
   *
   * @param field  the field. A derived field has no text form and is
   *               refused.
   * @param buf    receives the text and a NUL; may be NULL to size it.
   * @param cap    capacity of @p buf in bytes, NUL included.
   * @return the length WITHOUT the NUL, whether or not it fit — so a
   *         `buf == NULL` call sizes the buffer — or 0 for a field with no
   *         text form. Nothing is written unless all of it fits.
   *
   * @code
   * char s[64];
   * dp_wfm_field_format (&f, s, sizeof s);   // "pn:31:5*4"
   * @endcode
   */
  size_t dp_wfm_field_format (const dp_wfm_field_t *field, char *buf,
                              size_t cap);

  /**
   * @brief A Field's bits, straight from its text form. Returns the count.
   *
   * @ref dp_wfm_field_parse, then @ref dp_wfm_field_render, with the
   * literal's storage released before returning — the one door from the text
   * a person writes to the bits every object takes. With @p out NULL it only
   * SIZES: it returns how many bits the field is, which is what a caller
   * allocates before the second call.
   *
   * @param spec     NUL-terminated text, as @ref dp_wfm_field_parse reads it.
   * @param out      receives the bits, one per byte; NULL to size.
   * @param max_out  capacity of @p out in bits; ignored when @p out is NULL.
   * @param why      optional; as @ref dp_wfm_field_parse, plus "the output
   *                 is smaller than the field" and, for `data:LEN`, that
   *                 its bits come from the frame's data source.
   * @return the field's length in bits (repetitions included), or 0 on a
   *         refusal. A Field is never empty, so 0 is unambiguous. **Every
   *         text the grammar accepts renders, except `data:LEN`**, which
   *         has no bits of its own and is refused, sizing or rendering: the
   *         parser refuses what a generator could not build (a 1-bit
   *         register with no POLY, a number wider than REG), so the sizing
   *         call's answer is what the rendering call writes, given room.
   *
   * @code
   * uint8_t b[124];
   * size_t  n = dp_wfm_field_bits ("pn:31:5*4", NULL, 0, NULL);   // 124
   * dp_wfm_field_bits ("pn:31:5*4", b, n, NULL);
   * @endcode
   */
  size_t dp_wfm_field_bits (const char *spec, uint8_t *out, size_t max_out,
                            const char **why);

  /**
   * @brief Materialise a description: run every field, then every stage.
   *
   * Fields are written in wire order, then each stage is applied over the span
   * @ref dp_wfm_frame_desc_layout gave it — over that span and no other, which
   * is the whole content of the coverage table a standard's framing turns
   * out to be.
   *
   * @param d        the description.
   * @param ops      kernels for the stage kinds beyond the built-in CRC;
   *                 may be `NULL` when there are none.
   * @param out      receives the unpacked output, one bit per byte.
   * @param max_out  capacity of @p out in bits; must be at least the
   *                 layout's `out_bits`.
   * @return The bits written, or 0 if the description is refused, a stage
   *         has no kernel or one that does not match its declared rate
   *         (@c emit_num and @c emit_den are set exactly when the kernel has
   *         an @c emit), a field cannot be built, or @p max_out is too
   *         small — in which case @p out is untouched.
   */
  size_t dp_wfm_frame_assemble (const dp_wfm_frame_desc_t *d,
                             const dp_wfm_frame_ops_t *ops, uint8_t *out,
                             size_t max_out);

  /**
   * @brief @ref dp_wfm_frame_assemble, with a data field's bits supplied.
   *
   * A @ref DP_WFM_SEQ_DATA field has no bits of its own: they are one chunk of
   * the frame's data source, drawn per frame (wfm/wfm_data.h). This writes
   * @p data at the data field's offset and then runs every stage, so a
   * stage covering the payload -- a CRC, an outer code -- covers THIS
   * frame's chunk. @ref dp_wfm_frame_assemble is this with @p data NULL.
   *
   * @param d        the description; at most one data field (the layout
   *                 refuses two).
   * @param ops      as @ref dp_wfm_frame_assemble.
   * @param data     the data field's bits, `LEN * REPS` of them, one per
   *                 byte, as `dp_wfm_data_next()` writes them; ignored when
   *                 @p d has no data field, and required when it has one.
   * @param out      as @ref dp_wfm_frame_assemble.
   * @param max_out  as @ref dp_wfm_frame_assemble.
   * @return the bits written, or 0 as @ref dp_wfm_frame_assemble, and also
   *         when @p d has a data field and @p data is NULL.
   *
   * @code
   * const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 24 };
   * dp_wfm_frame_desc_t d;
   * dp_wfm_frame_fixed (&d, NULL, 0, NULL, &data, 1); // [data:24 | crc16]
   * uint8_t chunk[24] = { 1, 0, 1, 1 }, frame[40];
   * // the chunk at the data field's offset, then a CRC-16 over it
   * if (dp_wfm_frame_assemble_data (&d, NULL, chunk, frame, sizeof frame)
   *         != 40
   *     || frame[0] != 1 || frame[1] != 0)
   *   return 1;
   * // with no chunk, the data field is refused, as by dp_wfm_frame_assemble
   * if (dp_wfm_frame_assemble_data (&d, NULL, NULL, frame, sizeof frame) != 0)
   *   return 1;
   * @endcode
   */
  size_t dp_wfm_frame_assemble_data (const dp_wfm_frame_desc_t *d,
                                     const dp_wfm_frame_ops_t *ops,
                                     const uint8_t *data, uint8_t *out,
                                     size_t max_out);

  /**
   * @brief Derive every field offset, every stage span and both lengths.
   *
   * The one operation both shipped framers already have, widened: this is
   * the common frame's arithmetic and `dp_ccsds_tm_frame_layout()`'s, with
   * the field and stage lists supplied rather than fixed.
   *
   * A derived field whose producing stage covers no caller-supplied bits is
   * dropped to zero length — which is the general form of the rule
   * the common frame has always applied, that a CRC over an empty
   * payload protects nothing and is not emitted.
   *
   * An EMITTING stage (@c emit_num set) is refused unless it covers the
   * whole frame and is the last stage that runs. Refusing here is the
   * point: such a description used to lay out perfectly and then be
   * unassemblable for ever, because `out_bits` was computed from the cover
   * while @ref dp_wfm_frame_assemble hands the kernel the whole frame. The
   * caller got a 0 from `assemble` and no way to learn that the geometry,
   * not the data, was wrong. Geometry is decided here, so it is refused
   * here.
   *
   * A field that declares @c bits but supplies no sequence is DERIVED, and
   * one that names no producing stage (@c derived_by zero) is refused for
   * the same reason. It used to lay out at zero length: the frame came out
   * short, the stage that should have filled the field ran over a cover
   * whose tail no longer existed, and the caller got a record rather than an
   * error. Every reader funnels through here, so refusing at this one point
   * covers the scene JSON and the CLI as well as the builder — which cannot
   * reach the state at all, since @ref dp_wfm_frame_add_stage wires the
   * producer from the cover it is given.
   *
   * A frame draws from ONE data source, so it carries at most one
   * @ref DP_WFM_SEQ_DATA field; a second is refused. The data field's length
   * counts like any other, so a frame's geometry is known before its data
   * is.
   *
   * A COUNT field (@ref dp_wfm_frame_set_count) is refused when it cannot
   * say what it counts: the counted bits are not a whole number of units, or
   * the value is negative or does not fit the field. A frame has at most
   * one, of 1 to 64 bits.
   *
   * @param d    the description.
   * @param out  receives the layout.
   * @return 0, or -1 if @p d or @p out is NULL, a count or a cover runs
   *         past its array, a derived field names no producing stage, an
   *         emitting stage covers less than the whole frame or has a
   *         running stage after it, the frame has two data fields, an
   *         emitting stage
   *         shrinks the frame (its output is shorter than the frame, which
   *         assembly cannot place, #3328), a count field cannot hold its
   *         count or is not the only one, or a size wraps: a
   *         field's bits, a stage's span, the frame's bits or its emitted
   *         bits does not fit a size_t (#3321). A description refused here
   *         is never assembled, so no caller sizes a buffer from a wrapped
   *         frame.
   */
  int dp_wfm_frame_desc_layout (const dp_wfm_frame_desc_t  *d,
                             dp_wfm_frame_desc_layout_t *out);

  /**
   * @brief Describe the common frame: `[preamble x reps | sync | payload | crc]`.
   *
   * The one fixed layout every face reaches without writing a description
   * of its own — `wfmgen`'s `--acq-code`, `--sync` and `--crc`, a scene's
   * keys of the same names, the `Frame` object and the receiver harnesses.
   * It is built through the general by-name builder, so what comes back is
   * an ordinary description with fields called `"preamble"`, `"sync"`,
   * `"payload"` and `"crc"`, and there is no second layout behind it.
   *
   * A field is present when its sequence has a LENGTH, never merely a
   * pointer, and the preamble additionally needs @p reps: a length with no
   * bits reaches @ref dp_wfm_frame_assemble and is refused there, rather
   * than being dropped here and assembling a frame quietly missing it. The
   * payload is always a field, even an empty one, so that a CRC always has
   * something to cover — and a CRC over an empty payload lays out as a
   * stage that did not run, because a trailer over nothing protects
   * nothing.
   *
   * The sequences are BORROWED, as everywhere in a description: they must
   * outlive @p d.
   *
   * @param d         receives the description; overwritten.
   * @param preamble  preamble sequence; NULL or zero-length for none.
   * @param reps      preamble repetitions; 0 means no preamble.
   * @param sync      sync-word sequence; NULL or zero-length for none.
   * @param payload   payload sequence; NULL for an empty payload.
   * @param crc       non-zero: a CRC-16-CCITT trailer over the payload.
   * @return 0, or -1 if @p d is NULL.
   *
   * @code
   * // Barker-13 sync over a 16-bit payload, with a CRC-16 trailer.
   * static const uint8_t b13[13] = {1,1,1,1,1,0,0,1,1,0,1,0,1};
   * static const uint8_t pay[16] = {0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1};
   * dp_wfm_seq_t sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = b13, .len = 13 };
   * dp_wfm_seq_t data = { .kind = DP_WFM_SEQ_LITERAL, .bits = pay, .len = 16 };
   * dp_wfm_frame_desc_t d;
   * dp_wfm_frame_desc_layout_t l;
   * dp_wfm_frame_fixed (&d, NULL, 0, &sync, &data, 1);
   * dp_wfm_frame_desc_layout (&d, &l);   // l.frame_bits == 13 + 16 + 16
   * @endcode
   */
  int dp_wfm_frame_fixed (dp_wfm_frame_desc_t *d, const dp_wfm_seq_t *preamble,
                          size_t reps, const dp_wfm_seq_t *sync,
                          const dp_wfm_seq_t *payload, int crc);

  /**
   * @brief Chip count of a DSSS burst built from a description.
   *
   * `acq_len * acq_reps + out_bits * data_len`, where `out_bits` is what
   * leaves the description's last emitting stage — so an inner code that
   * doubles the frame doubles the burst, and nothing here restates the
   * arithmetic the layout already did.
   *
   * @param d         the description of everything that gets SPREAD.
   * @param acq_len   preamble code length in chips (0 = no preamble).
   * @param acq_reps  preamble repetitions.
   * @param data_len  spreading-code length, i.e. chips per frame bit.
   * @return burst chips, or 0 if the description is refused, or it has bits
   *         and @p data_len is 0, or there is nothing to transmit, or the
   *         chip count does not fit a size_t (every product and sum is
   *         checked, #3321).
   */
  size_t dp_wfm_dsss_desc_nchips (const dp_wfm_frame_desc_t *d, size_t acq_len,
                               size_t acq_reps, size_t data_len);

  /**
   * @brief Build a two-code DSSS burst from a description: assemble, spread.
   *
   *     [ acq_code x acq_reps | dp_wfm_frame_assemble(d) (+) data_code ]
   *
   * The only spreader: a common DSSS burst is this with a description from
   * @ref dp_wfm_frame_fixed, and a coded one is this with a coded one.
   *
   * **The preamble is not a field of @p d, by design.** It is unmodulated,
   * unspread and uncoded, because it is the coherent pull-in target a
   * receiver correlates raw chips against; a stage covering "the whole
   * frame" therefore covers everything that is spread and not the preamble.
   * That is the one place a DSSS burst's description differs from any other
   * source's, and it is why this function takes the preamble separately.
   *
   * A stage whose kernel @p ops does not supply makes the assembly fail and
   * the burst is REFUSED — never transmitted with the stage quietly missing,
   * which would produce a waveform that decodes against itself and syncs to
   * nothing.
   *
   * @param d         description of the spread frame.
   * @param ops       kernels beyond the built-in CRC; may be NULL.
   * @param acq_code  preamble chips (0/1); NULL when there is no preamble.
   * @param acq_len   preamble length in chips.
   * @param acq_reps  preamble repetitions.
   * @param data_code spreading code (0/1), length @p data_len.
   * @param data_len  chips per frame bit.
   * @param out       receives the burst, one chip per byte.
   * @param max_out   capacity of @p out; must be at least
   *                  @ref dp_wfm_dsss_desc_nchips.
   * @return chips written, or 0 if the geometry is refused, a stage has no
   *         kernel, or @p max_out is too small.
   */
  size_t dp_wfm_dsss_desc_chips (const dp_wfm_frame_desc_t *d,
                              const dp_wfm_frame_ops_t *ops,
                              const uint8_t *acq_code, size_t acq_len,
                              size_t acq_reps, const uint8_t *data_code,
                              size_t data_len, uint8_t *out, size_t max_out);

  /**
   * @brief A DSSS burst over a data chunk: assemble, spread.
   *
   * This is to @ref dp_wfm_dsss_desc_chips what @ref
   * dp_wfm_frame_assemble_data is to @ref dp_wfm_frame_assemble -- the same
   * burst as @ref dp_wfm_dsss_desc_chips, with the description's
   * `data:LEN` field filled from @p data rather than refused. A data source
   * on a dsss source builds one burst per chunk through this, at each burst
   * boundary (payload-data-source.md). @ref dp_wfm_dsss_desc_chips is this
   * with @p data NULL, so there is one spreader.
   *
   * @param d         description of the spread frame.
   * @param ops       kernels beyond the built-in CRC; may be NULL.
   * @param data      the `data:LEN` field's bits (0/1), one per byte, as
   *                  many as the layout gives the field; NULL when the
   *                  description has no data field.
   * @param acq_code  preamble chips (0/1); NULL when there is no preamble.
   * @param acq_len   preamble length in chips.
   * @param acq_reps  preamble repetitions.
   * @param data_code spreading code (0/1), length @p data_len.
   * @param data_len  chips per frame bit.
   * @param out       receives the burst, one chip per byte.
   * @param max_out   capacity of @p out; must be at least
   *                  @ref dp_wfm_dsss_desc_nchips.
   * @return chips written, or 0 if the geometry is refused, a stage has no
   *         kernel, a data field has no @p data, or @p max_out is too small.
   *
   * @code
   * #include <doppler/wfm/wfm_frame.h>
   *
   * int
   * main (void)
   * {
   *   dp_wfm_frame_desc_t d;
   *   const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 2 };
   *   dp_wfm_frame_fixed (&d, NULL, 0, NULL, &data, 0); // [data:2]
   *   const uint8_t chunk[2] = { 0, 1 }, code[3] = { 1, 1, 0 };
   *   uint8_t       out[6];
   *   // each data bit spreads the code: 0 sends it, 1 inverts it
   *   if (dp_wfm_dsss_desc_chips_data (&d, NULL, chunk, NULL, 0, 0, code, 3,
   *                                    out, sizeof out)
   *           != 6
   *       || out[0] != 1 || out[2] != 0 || out[3] != 0 || out[5] != 1)
   *     return 1;
   *   // with no chunk, the data field is refused
   *   return dp_wfm_dsss_desc_chips_data (&d, NULL, NULL, NULL, 0, 0, code, 3,
   *                                       out, sizeof out)
   *          != 0;
   * }
   * @endcode
   */
  size_t dp_wfm_dsss_desc_chips_data (
      const dp_wfm_frame_desc_t *d, const dp_wfm_frame_ops_t *ops,
      const uint8_t *data, const uint8_t *acq_code, size_t acq_len,
      size_t acq_reps, const uint8_t *data_code, size_t data_len, uint8_t *out,
      size_t max_out);

  /**
   * @brief Undo a description's stages over a received frame, and report.
   *
   * The receive mirror of @ref dp_wfm_frame_assemble, reading the same
   * description — so the two cannot disagree about which stage covered what,
   * which is the failure the whole representation exists to prevent. Stages
   * are reversed in the OPPOSITE order to the one they were applied in, each
   * over the span the layout gives it.
   *
   * **This is what makes a truth-free frame error rate possible on a coded
   * link, and it is a strictly better detector than a CRC.** A CRC says one
   * bit: right or wrong. An outer code says *how much repair it took* —
   * `ok == units` with a rising @c symbols is margin being spent, visible
   * before it is lost. A caller wanting only good frames compares @c ok with
   * @c units; one doing accounting reads the rest.
   *
   * It begins AFTER the inner code and after frame synchronisation, for the
   * reason `ccsds_tm_frame.h` gives at length: a Viterbi is streaming and
   * emits its decisions `depth` bits late, so the bits of one frame are not a
   * function of that frame's symbols alone, and the marker that says where a
   * frame starts is only readable once the inner code is undone. A stage with
   * no @c undo kernel is reported as **not checked**, never as passed.
   *
   * @param d        the description the bits are laid out by.
   * @param ops      kernels for the stage kinds beyond the built-in CRC;
   *                 may be `NULL`.
   * @param bits     the layout's `frame_bits` received bits, one per byte,
   *                 CORRECTED IN PLACE by any stage that repairs.
   * @param rx       receives the per-stage outcome; may be `NULL`.
   * @return 1 when every stage that was checked came out good, 0 when one did
   *         not, or -1 if the description is refused. **A description with
   *         nothing that verifies returns -1**, not 1, and a randomizer or an
   *         interleaver verifies nothing: its stage is undone and reports 0
   *         units. "Carries no check" and "the check passed" are different
   *         answers, and an FER that conflated them would score every
   *         unprotected frame as perfect.
   */
  int dp_wfm_frame_check (const dp_wfm_frame_desc_t *d, const dp_wfm_frame_ops_t *ops,
                       uint8_t *bits, dp_wfm_frame_rx_t *rx);

  /**
   * @brief One frame's counts, summed over its stages.
   *
   * @p units, @p ok, @p corrected and @p symbols are the sums over the
   * stages, and @p checked is how many stages were undone. @p leading is 0:
   * the units of different stages do not follow each other.
   *
   * @param rx  what @ref dp_wfm_frame_check wrote; must be non-NULL.
   * @return the sums.
   */
  dp_wfm_frame_stage_rx_t dp_wfm_frame_rx_total (const dp_wfm_frame_rx_t *rx);

  /**
   * @brief Check a received frame's CRC against any description that has one.
   *
   * **This is what makes a truth-free frame error rate possible.** It needs
   * the description and the received bits and no payload truth at all — so
   * it works on a real capture, and unlike a self-referenced EVM or a blind
   * M2M4 it still catches a false lock, because a rotated constellation
   * fails the check rather than looking clean. What the CRC protects is everything its stage covers except the
   * trailer that stage derived — read back from the same rule the assembler
   * writes by, so the two cannot disagree about where the trailer is.
   *
   * @param d        the description the bits are laid out by.
   * @param rx_bits  received bits, the layout's `frame_bits` of them.
   * @return 1 pass, 0 fail, -1 if the description carries no CRC stage (or on
   *         NULL). The three are distinct on purpose: an FER that read
   *         "carries no check" as "the check failed" would count every
   *         unprotected frame as an error.
   */
  int dp_wfm_frame_desc_crc_ok (const dp_wfm_frame_desc_t *d,
                             const uint8_t          *rx_bits);

  /**
   * @brief A named field's RECEIVED value: the receive mirror of
   *        @ref dp_wfm_frame_add_field, beside the check.
   *
   * The description already locates every field
   * (@ref dp_wfm_frame_field_index, @ref dp_wfm_frame_desc_layout); this
   * reads one out of @p rx_bits as an unsigned integer, MOST significant
   * bit first, the order the assembler writes a field in. So a field reads
   * back as the integer whose bits it was given, and a caller reading a
   * header field needs no parser of its own (docs/design/
   * frame-description.md, "RB. Reading a field back").
   *
   * A DERIVED field (a CRC trailer) reads as received, not recomputed: the
   * verdict on it is @ref dp_wfm_frame_desc_crc_ok's. The read checks
   * nothing, so a header is readable on a frame whose CRC failed. Read
   * after @ref dp_wfm_frame_check for the repaired value.
   *
   * @param d        the description @p rx_bits is laid out by.
   * @param rx_bits  received bits in the FRAME's layout, one per byte (the
   *                 LSB is read): the bits @ref dp_wfm_frame_check and
   *                 @ref dp_wfm_frame_desc_crc_ok read, after any emitting
   *                 stage (a convolutional code) is undone. A caller holding
   *                 a coded frame's channel symbols decodes first, as for
   *                 the check.
   * @param rx_len   bits in @p rx_bits; at least the layout's
   *                 `frame_bits`.
   * @param name     the field's name.
   * @param value    receives the value.
   * @param why      on refusal, receives a static sentence naming the fix;
   *                 may be NULL.
   * @return 0, or -1 with @p why set and @p value untouched: a NULL
   *         argument, no field of that name, a field longer than 64 bits
   *         (read it with @ref dp_wfm_frame_desc_field_bits), or @p rx_len
   *         shorter than the frame.
   *
   * @code
   * const uint8_t    sync_bits[3] = { 1, 0, 1 };
   * const dp_wfm_seq_t  sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_bits,
   *                           .len = 3 };
   * const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
   * dp_wfm_frame_desc_t d;
   * dp_wfm_frame_fixed (&d, NULL, 0, &sync, &data, 1); // sync|payload|crc
   * uint8_t          payload[8] = { 1, 0, 1, 0, 0, 1, 0, 1 }, rx[27];
   * dp_wfm_frame_assemble_data (&d, NULL, payload, rx, sizeof rx);
   * uint64_t v = 0;
   * dp_wfm_frame_desc_field (&d, rx, sizeof rx, "payload", &v, NULL);
   * // v == 0xA5
   * @endcode
   */
  int dp_wfm_frame_desc_field (const dp_wfm_frame_desc_t *d,
                               const uint8_t *rx_bits, size_t rx_len,
                               const char *name, uint64_t *value,
                               const char **why);

  /**
   * @brief A named field's received bits, for a field of any length.
   *
   * As @ref dp_wfm_frame_desc_field, with the bits copied out rather than
   * packed: one per byte, in wire order.
   *
   * @param d        the description @p rx_bits is laid out by.
   * @param rx_bits  received bits, one per byte.
   * @param rx_len   bits in @p rx_bits; at least the layout's
   *                 `frame_bits`.
   * @param name     the field's name.
   * @param out      receives at most @p max bits; NULL with @p max 0 only
   *                 sizes.
   * @param max      capacity of @p out.
   * @param why      on refusal, receives a static sentence naming the fix;
   *                 may be NULL.
   * @return the field's length in bits (which may exceed @p max: a larger
   *         buffer reads it whole), or 0 with @p why set on the refusals
   *         @ref dp_wfm_frame_desc_field names, bar the 64-bit limit.
   *
   * @code
   * const uint8_t    sync_bits[3] = { 1, 0, 1 };
   * const dp_wfm_seq_t  sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_bits,
   *                           .len = 3 };
   * const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
   * dp_wfm_frame_desc_t d;
   * dp_wfm_frame_fixed (&d, NULL, 0, &sync, &data, 1); // sync|payload|crc
   * uint8_t          payload[8] = { 1, 0, 1, 0, 0, 1, 0, 1 }, rx[27];
   * dp_wfm_frame_assemble_data (&d, NULL, payload, rx, sizeof rx);
   * uint8_t crc[16];
   * size_t  n = dp_wfm_frame_desc_field_bits (&d, rx, sizeof rx, "crc",
   *                                           crc, sizeof crc, NULL);
   * // n == 16; crc holds the trailer's bits as received
   * @endcode
   */
  size_t dp_wfm_frame_desc_field_bits (const dp_wfm_frame_desc_t *d,
                                       const uint8_t *rx_bits, size_t rx_len,
                                       const char *name, uint8_t *out,
                                       size_t max, const char **why);

  /**
   * @brief What a receiver is told by a frame description: its sync word and
   *        its length.
   *
   * A receiver that demodulates a frame must know the bits to correlate for
   * (the sync word) and how many symbols the frame occupies. Both are in the
   * description the transmitter spread, so both are read from it here, by the
   * layout the transmitter's assembler uses, rather than restated by each
   * caller from the field lengths it happens to remember.
   *
   * **The sync word is field 0.** That holds for `dp_wfm_frame_fixed()`
   * without a preamble and for a CCSDS CADU, whose fields have no names.
   * Field 0 is refused when it is empty, derived or a data field (the
   * receiver needs bits it knows), when any stage covers it (a stage that
   * rewrites the sync word on the wire leaves the receiver correlating
   * against bits nobody sent), or when it is named `preamble` (a DSSS
   * preamble is sent unspread and is not a field of the spread frame).
   *
   * **A description with an emitting stage is refused** (`out_bits` differs
   * from `frame_bits`, as a convolutional code makes it): the code covers the
   * sync word, so frame synchronisation would have to run after the Viterbi.
   *
   * @param d          the description.
   * @param sync       receives field 0's bits, one per byte.
   * @param sync_max   capacity of @p sync.
   * @param sync_len   receives field 0's length in bits.
   * @param frame_syms receives the frame's length in symbols, one per bit,
   *                   counted from the sync word on and sync included.
   * @param why        on refusal, receives a static sentence naming the fix;
   *                   may be `NULL`.
   * @return 0, or -1 with @p why set. Nothing is written on refusal.
   *
   * @code
   * const uint8_t    bits[3] = { 1, 0, 1 };
   * const dp_wfm_seq_t  sync    = { .kind = DP_WFM_SEQ_LITERAL, .bits = bits,
   *                              .len = 3 };
   * const dp_wfm_seq_t  data    = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
   * dp_wfm_frame_desc_t d;
   * dp_wfm_frame_fixed (&d, NULL, 0, &sync, &data, 1); // sync|data:8|crc16
   * uint8_t      w[3];
   * size_t       n = 0, frame = 0;
   * const char  *why = NULL;
   * if (dp_wfm_frame_desc_rx (&d, w, sizeof w, &n, &frame, &why) != 0
   *     || n != 3 || frame != 3 + 8 + 16 || w[0] != 1 || w[1] != 0)
   *   return 1;
   * @endcode
   */
  int dp_wfm_frame_desc_rx (const dp_wfm_frame_desc_t *d, uint8_t *sync,
                            size_t sync_max, size_t *sync_len,
                            size_t *frame_syms, const char **why);


#ifdef __cplusplus
}
#endif

#endif /* DP_WFM_FRAME_H */
