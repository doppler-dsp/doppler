---
description: "the standard bytes interface for bit-exact checkpoint/resume"
---

# State Serialization — the standard bytes interface

This is the internals doc — the envelope, the cursor helpers, and the CI
gate. For the practitioner's path (the basic pattern, composed receivers,
elastic pod hand-off) see the
[Checkpoint & Resume guide](../guide/state-serialization.md).

Every stateful doppler object can hand its running state to a fresh instance and
resume **bit-for-bit** — across a thread, a process, or a pod. A decimator
serialized at sample 1100 and restored into a brand-new decimator produces the
exact same next sample it would have produced uninterrupted. This is the
*elastic* face: scale a pipeline out, checkpoint it, migrate it, and the DSP
doesn't notice.

The design rests on one distinction:

> **Serialization is module-specific; the bytes interface is not.**

Only `lo` knows it holds a phase; only `fir` knows it holds a delay line; only
`acq` knows it holds a sample ring and a non-coherent surface. *What* to pack is
the module's business. But the envelope around those bytes — the type tag, the
version, the validation, the language faces — is identical for every object, and
is owned **once**, centrally, in [`native/inc/doppler/dp_state.h`](../c-api/index.md).

______________________________________________________________________

## The two layers

| Layer                           | Owns                                                                       | Where                                                                                                   |
| ------------------------------- | -------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| **Bytes interface** (universal) | the envelope, cursors, validation, the ABI contract, the Python/test faces | `native/inc/doppler/dp_state.h`, `native/inc/doppler/dp_state_pyhelp.h`, `native/tests/dp_state_test.h` |
| **Serialization** (per-module)  | which fields to pack, in what order                                        | each `native/src/<obj>/<obj>_core.c`                                                                    |

A module's `get_state`/`set_state` stamps the standard header (one call), then
packs or unpacks **its own** fields through the cursor helpers. The build system
asks `jm` to generate the *Python binding* for this triplet, never the C bodies
— `jm` can't see the runtime, config-dependent sizes (`num_taps`, ring capacity)
that live only in `create()`.

______________________________________________________________________

## The ABI triplet

Every serializable C object exposes exactly three functions (sibling to
`reset`), plus the optional pure-transducer `run`:

<!-- docs-snippet: skip=API signature sketch (design spec), not a compilable usage example -->

```c
size_t obj_state_bytes(const obj_state_t *s);          /* serialized size      */
void   obj_get_state  (const obj_state_t *s, void *blob); /* serialize          */
int    obj_set_state  (obj_state_t *s, const void *blob); /* restore: DP_OK / DP_ERR_INVALID */
```

`set_state` **always** opens with `dp_state_validate()`, so a blob from a
different object, a different format version, a foreign endianness, or a
different configuration is *rejected* (`DP_ERR_INVALID`) — never silently
reinterpreted. This closed a real latent bug: before the standard, leaf objects
had no envelope and accepted any blob of the right length, corrupting state.

______________________________________________________________________

## The envelope

Every blob begins with a 16-byte self-describing header:

<!-- docs-snippet: skip=struct layout illustration (design spec), not a compilable usage example -->

```c
typedef struct
{
  uint32_t magic;   /* per-object FourCC type tag, e.g. DP_FOURCC('A','C','Q','R') */
  uint16_t version; /* per-object blob format version                             */
  uint8_t  endian;  /* DP_STATE_ENDIAN at serialize time                          */
  uint8_t  flags;   /* reserved; 0                                                */
  uint32_t bytes;   /* total blob size; equals obj_state_bytes()                  */
  uint32_t _pad;    /* reserved; 0                                                */
} dp_state_hdr_t;
```

16 bytes keeps a following `double`/`uint64_t` naturally 8-aligned. The `magic`
**is** the type identity (a human-readable FourCC in a hex dump); `bytes` is the
one size invariant, and it agrees with the Python exact-size gate.

### Layout

```
leaf:        [ dp_state_hdr_t ] [ module payload ]
composition: [ dp_state_hdr_t ] [ extra? ] [ child blob ] [ child blob ] ...
             state_bytes = sizeof(hdr) + sizeof(extra) + Σ child_state_bytes
```

A composition embeds each child as a **self-contained sub-blob** — the child
carries its own header, so it is independently validatable, and migrating a leaf
(which changes its size) propagates automatically because the parent sums
`child_state_bytes`. For example a `ddcr` blob is
`[hdr][ddcr_extra{rate}][r2c][lo][rc]`, where `r2c`, `lo`, and `rc` are each a
full leaf/sub blob with its own envelope.

______________________________________________________________________

## What goes in the blob — a mutator's value is state

A blob holds everything the next sample depends on that `create()` cannot
rebuild from its own arguments. Four rules decide each field (#2022):

1. **Running state is packed:** a phase, a delay line, an accumulator, an
    RNG, a loop's integrator.
1. **A mutator's value is state.** A value any post-create mutator can change
    travels in the blob. A mutator is a setter, a writable property,
    `configure*`, `retune`, `reconfigure` or `reseed`. `set_state` checks the
    value with that mutator's own predicate, one helper both call. Only the
    config no mutator reaches is restored by `create()`.
1. **Create-time config that sizes the blob, or changes what it means, is a
    reject key:** `sf`, `sps`, a mode, a rate. `set_state` refuses a blob whose
    key differs from the target's. It decodes into a temporary, checks it
    whole, then commits, so a refused blob changes nothing.
1. **A blob that gains a field bumps the object's `*_STATE_VERSION`,** so
    a blob of the old layout is refused rather than read as the new one.
    A version, once released, names that layout for good. An object that
    takes over another's magic steps past every version the magic has
    shipped. `make state-versions-check` reads the headers at every
    release tag and refuses a reused number (#2569).

A mutator whose value **sizes the blob** makes the blob target-sized: it
restores only into a target the same mutator gave the same size.
`BurstDespreader.set_acq()` is the precedent (#2041). Its acq code travels,
and a blob taken with a 127-chip acq code restores only into a despreader
whose acq code is also 127 chips; any other target refuses it before reading
anything.

Never in a blob:

- **Handles to the outside world:** telemetry sinks, event logs, a
    worker pool and its threads, refill callbacks. The thread count a
    caller requested is a mutator's value and travels (rule 2); the target
    builds its own workers from it as its setter would: a request of 0
    becomes the target's own online cores, and an explicit count is taken
    as asked.
- **Data that was sent**, given to an object to compare with. It is the
    caller's, of any size, and is given again after a restore. Until then the
    object says that it has nothing to compare with, and gives no rate. A
    setting never qualifies. The method's manifest entry says
    `caller_data = "<why>"`, and `src/doppler/tests/test_mutator_state.py`
    checks that the data is all that is left out.
- **Addresses:** a pointer `create()` re-establishes.
- **The wall clock.**

**A blob is a function of the object.** Two objects built and fed the same
give byte-identical blobs: no uninitialised padding, and no unused buffer
tail. A blob that varies cannot be judged by a restore (#2052, #2076).

### The gate

`src/doppler/tests/test_mutator_state.py` holds every serializable object to
these rules, with nothing to register.

**What it finds:**

- every public member of the class Python gets, wherever it was bound: a
    writable property, and every method but the lifecycle (`reset`, `close`,
    `destroy`, the state triplet). Nothing is called a reader for its return
    type: a reader is a call the probe sees change nothing;
- each member's signature, from the class's `.pyi` stub. Each defaulted
    parameter is varied on its own, by keyword, since a new defaulted
    keyword is how a setter usually grows;
- every C setter Python cannot call, from the headers.

Two exact rules come from the manifest. A **handle** call (a telemetry sink
or event log, plus labels) passes as `HANDLE`, because a handle is never in a
blob; so does its `_on` form, which an object that composes this one calls. A **stream call** (a non-void `arg_type`, or jm's built-in
`step`/`steps`) takes the object's input, not a value to keep, so its effect
is judged against the uncalled object.

**How it probes each member.** It takes an instance and a feed from this
page's Python matrix (`test_state_serialization.CASES`). It picks values the
member accepts and that change what the object does. It then restores one
value's blob into a default target, a target at the same value, targets at
other values, and targets beside it: a scalar a hair either side, an array
of the same length with other content. Every target that accepts the blob
must then reproduce the source: its readback (every property), its
continuation output and its blob. That gives these verdicts:

| verdict            | meaning                                                                                                                                  |
| ------------------ | ---------------------------------------------------------------------------------------------------------------------------------------- |
| `TRAVELS`          | passes: the default target and one at another value take the blob and match                                                              |
| `KEYED`            | passes: the default target refuses it, and the same-value target takes it and matches                                                    |
| `READS`            | passes: hands back a value, changes nothing in any row, and keeps no value (no required parameter, a stream call, or jm's `<m>_max_out`) |
| `HANDLE`           | passes: attaches a telemetry sink or event log                                                                                           |
| `LOST`             | fails: a target took the blob and then differed                                                                                          |
| `UNPROBED`         | fails: the probe could not show it either way, and the list says why                                                                     |
| `NONDETERMINISTIC` | fails: two identical builds differed                                                                                                     |
| `CRASHES`          | fails: the probe dies by a crash signal, confirmed in a child process                                                                    |

**The list.** Anything that does not pass is listed once in
`scripts/.mutator-state-exempt`, with exactly its verdict and a reason. That
list only shrinks. An entry that now passes, names no mutator, or carries
another verdict is red. `make tests-ssot` refuses a key the merge base did
not hold, and a key that moved into `LOST`, `NONDETERMINISTIC` or `CRASHES`. Two more verdicts appear only there. `C_ONLY` marks a setter
with no Python face (a C-side twin is #2077). `NO_RECIPE` marks a class with
no matrix row (#2078). Each family of known violations has its issue
(#2079–#2084), and its fix deletes its own lines.

______________________________________________________________________

## Cursors

Hand-packing is a few bounds-checked calls on a writer/reader cursor, not raw
pointer arithmetic. The cursors use a **sticky-error** model: an overrun sets
`err` and subsequent operations no-op, so call sites stay flat.

<!-- docs-snippet: skip=excerpt of native/src/lo/lo_core.c, not a standalone program -->

```c
void
dp_lo_get_state (const dp_lo_state_t *state, void *blob)
{
  dp_writer_t w = dp_writer_init (blob, dp_lo_state_bytes (state));
  dp_w_hdr (&w, DP_LO_STATE_MAGIC, DP_LO_STATE_VERSION, dp_lo_state_bytes (state));
  dp_w_u32 (&w, state->phase);     /* pack the module's own fields */
}

int
dp_lo_set_state (dp_lo_state_t *state, const void *blob)
{
  int rc = dp_state_validate (blob, dp_lo_state_bytes (state), DP_LO_STATE_MAGIC,
                              DP_LO_STATE_VERSION);
  if (rc != DP_OK)
    return rc;                      /* wrong object / version / size → reject */
  dp_reader_t r = dp_reader_init (blob, dp_lo_state_bytes (state));
  r.off         = sizeof (dp_state_hdr_t);
  state->phase  = dp_r_u32 (&r);
  return DP_OK;
}
```

LO packs one `u32`, the phase accumulator. Its frequency (`norm_freq`, and
the `phase_inc` derived from it) is not in the blob, although a setter can
change it — an open breach of
[What goes in the blob](#what-goes-in-the-blob-a-mutators-value-is-state),
listed in
`scripts/.mutator-state-exempt` and tracked as
[#2079](https://github.com/doppler-dsp/doppler/issues/2079).

The writer/reader pairs cover `u32`/`u64`/`f64`/`cf32`/`f32`/raw `bytes`, plus
`dp_w_reserve`/`dp_r_reserve` for handing a region to a child's get/set.

## Helper macros — the three serializer shapes

Almost every serializer is one of three shapes, and each has a macro so the
triplet is a few lines, not a hand-rolled envelope. All live in `dp_state.h`.

### POD — `DP_DEFINE_POD_STATE(pfx, STATE_T, MAGIC, VERSION)`

A **pointer-free** struct *is* its own state — snapshot it whole. Defines all
three functions; place it once beside `reset`. Restoring the config fields is a
harmless no-op into an identically-built instance. An embedded **POD child**
(e.g. a `dp_loop_filter_state_t` by value) is captured automatically, so a
composition of by-value POD members is still one `DP_DEFINE_POD_STATE`,
**unless a member has a checked predicate**: then the composition needs the
checked form, with that member's predicate ANDed into its own `OK`.

<!-- docs-snippet: skip=usage excerpt (real macro invocation, but not a standalone compilable program) -->

```c
/* native/src/loop_filter/loop_filter_core.c */
DP_DEFINE_POD_STATE_CHECKED(dp_loop_filter, dp_loop_filter_state_t,
                            DP_LOOP_FILTER_STATE_MAGIC,
                            DP_LOOP_FILTER_STATE_VERSION,
                            dp_loop_filter_state_ok)
```

**Checked POD — `DP_DEFINE_POD_STATE_CHECKED(pfx, STATE_T, MAGIC, VERSION, OK)`.**
Use this when a blob can carry a value that would be dangerous or unreachable
in a live instance. `OK(const STATE_T *)` is a predicate the object writes. The
snapshot is decoded into a temporary, `OK` is asked, and only a snapshot it
accepts is committed; otherwise `set_state` returns `DP_ERR_INVALID` and the
object is untouched. Any state `create()` and the object's own methods can
reach must satisfy `OK`. The all-zero state of an embedding that has not yet
run its init is reachable, so `OK` must accept it, unless that state is
unusable. Then `OK` refuses it, and the embedder must run its init before it
snapshots: symsync refuses `avgs == 0`, because `lock_sum / avgs` is infinite
and declares lock on noise. A composition that is itself held all-zero
asks `dp_loop_filter_embedded_ok` of its loop filter (the all-zero struct, or
`dp_loop_filter_state_ok`), not the bare predicate: a receiver holds its
Costas loops zeroed until it seeds them, and the bare predicate refused every
blob that carried one. One that nothing embeds (symsync, carrier_mpsk,
carrier_nda) asks the bare predicate, because there a zeroed filter is a
forgery that freezes the loop. The unchecked `DP_DEFINE_POD_STATE` is this with an always-true predicate, and is correct
only for an object none of whose values a blob can make dangerous or
unreachable. A ring head is an example of a value that needs `OK`: check it
with `dp_ring_head_ok(head, cap)`. A hand-written set_state does the same by
hand: decode into locals, check, then commit (wfm_synth is the long one).

Test it with `DP_STATE_FORGE_TEST` (`native/tests/dp_state_test.h`): it forges
one field, asserts the envelope still passes, that `set_state` refuses, that
`get_state` is byte-identical afterwards, and that the undoctored blob is the
positive control.

Pin the bound from the other side with `DP_STATE_ACCEPT_TEST`: it writes the
largest legal value (a ring head at `cap - 1`, a count at `dwell - 1`) and
requires the restore to take it, so a bound drawn one too tight goes red.

### Field-wise — `DP_GET_OPEN` / `DP_SET_OPEN`

When the struct owns heap buffers, pack the running fields and every
mutator's value ([What goes in the blob](#what-goes-in-the-blob-a-mutators-value-is-state)),
and let `create()` re-derive the buffers and the config no mutator reaches. `DP_GET_OPEN(MAGIC, VER, BYTES)` stamps
the envelope and opens a writer `_w`; `DP_SET_OPEN(MAGIC, VER, BYTES)` validates
and opens a reader `_r` positioned past the header (early-returns
`DP_ERR_INVALID` on a bad blob). The body is just `dp_w_*`/`dp_r_*` calls. The
function parameters **must** be named `s` (the state) and `blob`.

<!-- docs-snippet: skip=illustrative excerpt (design pattern), not a standalone compilable program -->

```c
size_t dp_delay_state_bytes(const dp_delay_state_t *s)
{ return sizeof(dp_state_hdr_t) + sizeof(uint64_t)
         + 2 * s->capacity * sizeof(double _Complex); }

void dp_delay_get_state(const dp_delay_state_t *s, void *blob)
{
  DP_GET_OPEN(DP_DELAY_STATE_MAGIC, DP_DELAY_STATE_VERSION, dp_delay_state_bytes(s));
  dp_w_u64(&_w, s->head);
  dp_w_bytes(&_w, s->buf, 2 * s->capacity * sizeof(double _Complex));
}

int dp_delay_set_state(dp_delay_state_t *s, const void *blob)
{
  DP_SET_OPEN(DP_DELAY_STATE_MAGIC, DP_DELAY_STATE_VERSION, dp_delay_state_bytes(s));
  /* The head indexes the ring, and the envelope never reads it: check it
     with the ring predicate before anything is written. */
  size_t head = (size_t)dp_r_u64(&_r);
  if (!dp_ring_head_ok(head, s->capacity))
    return DP_ERR_INVALID;
  s->head = head;
  dp_r_bytes(&_r, s->buf, 2 * s->capacity * sizeof(double _Complex));
  return DP_OK;
}
```

> A borrowed/owned **pointer** that `create()` re-establishes (e.g. a code
> table) is config, not state. Don't serialize its *address* — it differs across
> instances and makes the blob non-canonical. Either skip it (field-wise) or, if
> you snapshot the whole struct, NULL it in the serialized copy and preserve the
> live value in `set_state`. See `dp_dll_get_state`.

> **Decode, check, then commit.** `set_state` writes nothing of the object
> until every check that can refuse has passed. Read what the blob claims into
> locals or a temporary, check it whole, and only then assign. `DP_SET_OPEN`
> is no guard for the payload: it checks the envelope (magic, version,
> endianness, and a size computed from THIS instance) and never reads a
> payload field, so a blob with one field forged keeps the size and passes it.
> Every field that sizes or indexes this instance's buffers (a code length, a
> segment count, a ring's geometry) is therefore a reject key. Every running
> field that indexes, or is cast to, an index is held to what a live instance
> can carry. A refused blob then leaves the object byte-identical. A child
> restored to check the parent is handed its own blob back on a mismatch.
> `dp_dll_set_state` is the worked example (#2092): it used to read the whole
> struct in first, and a refusal left it holding the blob's NULLs in place of
> its code and buffers.

> A **wall-clock or other non-deterministic quantity** (a `dp_sample_clock_t`
> anchor, a running sample counter kept only for cross-call bookkeeping) is
> runtime state, not resumable DSP state — never part of the blob. Bit-exact
> resume means "the exact same next *sample*," not "the exact same wall-clock
> reading" — a restored object re-observes or re-derives timing fresh, the same
> way a borrowed pointer is re-established by `create()` rather than carried in
> the blob.
>
> **That rule does not reach a counter that is compared with a child's.** A
> parent count that is diffed against a child's serialized position is in the
> child's timebase whether it is serialized or not. `DsssReceiver` kept such a
> count, `samples_fed`, and subtracted it from its acquisition's hit offset. It
> was left out of the blob as runtime state, and `configure_search_raw()` reset
> the child but not the count, so after a restore or a reconfigure the two
> timebases parted and the hand-off read outside its input (#2042). Read the
> child's own position instead (`dp_correlator_position()`), and keep no parallel
> counter.

### Composition — `DP_W_CHILD` / `DP_R_CHILD`

Nest each serializable child as a self-validating sub-blob. `state_bytes` sums
`<child>_state_bytes(child_ptr)`; `get`/`set` then writes/reads each child via
the reserve cursors. `child_ptr` may be a pointer member or the address of an
embedded-by-value member (`&s->lf`). `DP_R_CHILD` returns `DP_ERR_INVALID` from
the enclosing `set_state` if a child rejects. That refusal is not atomic:
the children restored before the one that refused stay restored, and so do
the composition's own fields if it committed them first
([#2104](https://github.com/doppler-dsp/doppler/issues/2104)).

<!-- docs-snippet: skip=excerpt of native/src/ddc/ddc_core.c, not a standalone program -->

```c
size_t
dp_ddc_state_bytes (const dp_ddc_state_t *s)
{
  return sizeof (dp_state_hdr_t) + sizeof (dp_ddc_extra_t)
         + dp_lo_state_bytes (s->lo) + dp_RateConverter_state_bytes (s->rc);
}

void
dp_ddc_get_state (const dp_ddc_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_DDC_STATE_MAGIC, DP_DDC_STATE_VERSION, dp_ddc_state_bytes (s));
  dp_w_f64 (&_w, s->rc->rate); /* dp_ddc_extra_t */
  DP_W_CHILD (&_w, dp_lo, s->lo);
  DP_W_CHILD (&_w, dp_RateConverter, s->rc);
}

int
dp_ddc_set_state (dp_ddc_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_DDC_STATE_MAGIC, DP_DDC_STATE_VERSION, dp_ddc_state_bytes (s));
  if (dp_r_f64 (&_r) != s->rc->rate) /* dp_ddc_extra_t.rate is the layout key */
    return DP_ERR_INVALID;
  DP_R_CHILD (&_r, dp_lo, s->lo);
  DP_R_CHILD (&_r, dp_RateConverter, s->rc);
  return DP_OK;
}
```

The `[extra]` here is the resampling rate: it sizes the child blob, so a
mismatch is a reject rather than a reinterpretation. Not every composition
uses the macros — `dp_mpsk_receiver_get_state` concatenates its front end's
blob (`dp_ddc_*` or `dp_ddcr_*`) and its loops' blob by hand — but every one
nests self-validating children the same way.

## The `run` transducer

For a single-`execute` object, `DP_DEFINE_RUN(pfx, STATE_T, IN_T, OUT_T)`
generates the identical pure-transducer wrapper
`pfx_run(s, state_in, state_out, in, n_in, out, max_out)`, where `s` is a
`STATE_T *` the caller owns: optionally restore `state_in` into `s`, run one
`execute` on it, optionally emit `state_out`. A restore that is refused
returns 0 without executing. `DP_DEFINE_RUN (dp_ddc, …)` in `ddc_core.c` is
one. (Frame/push shapes
like `acq` keep a hand-written `run`.)

______________________________________________________________________

## The Python face

For a plain object, one manifest flag is the whole story:

```toml
# objects/<obj>.toml
serializable = "true"
```

`jm apply` then generates the Python binding triplet — `state_bytes() -> int`,
`get_state() -> bytes`, `set_state(bytes) -> None` (size-mismatch / rejected-blob
→ `ValueError`, non-`bytes` → `TypeError`) — and the matching `.pyi` stubs, over
the C ABI below the envelope. No hand-binding.

```python
import numpy as np
from doppler.resample import RateConverter

a = RateConverter(0.5)
a.execute(np.ones(2048, dtype=np.complex64))
blob = a.get_state()          # bytes; len(blob) == a.state_bytes()

b = RateConverter(0.5)        # a fresh, identically-built instance
b.set_state(blob)             # resume from a's exact state
```

As of **jm 0.20.0** the flag is the whole story for the two harder kinds too —
no hand-binding anywhere:

- **Sacred fragments.** An object whose `_ext_<obj>.c` fragment is hand-owned
    (no `/* jm:generated */` banner) is not regenerated, so `jm apply`
    **transplants** the triplet into it — injecting the wrappers + `PyMethodDef`
    rows idempotently, leaving every hand-written binding intact (gh-404).
    No serializable object has one today: `DDC` and `RateConverter`, the
    objects this path was built for, now have generated fragments.
- **Handle modules.** A `kind="handle"` module generates the triplet over its
    opaque handle when `serializable = "true"` is set on `[module.<name>]`
    (gh-403). No handle module sets it today: `Ddcr`, once `ddc_fn`'s handle,
    is a module object with its own `objects/ddcr.toml`.

______________________________________________________________________

## Testing

The C and Python faces are tested by **shared harnesses**, so each new
serializable type subscribes to the same invariants rather than re-deriving
them.

- **C** — `DP_STATE_ROUNDTRIP_TEST(pfx, a, b)` in `native/tests/dp_state_test.h`:
    `get_state(a)` → `set_state(b)` is `DP_OK`, then a magic-clobbered blob is
    `DP_ERR_INVALID`. Each `test_<obj>_core.c` also splits a real stream and
    asserts bit-exact resume.
- **Python** — `src/doppler/tests/test_state_serialization.py`, a parametrized
    matrix (`CASES`, one `(make, feed)` row per type, from LO, CIC and FIR
    through the receivers and acquisition engines; `len(CASES)` is the
    current count) asserting bit-exact
    elastic resume across a mid-stream split and the
    self-validating rejects (short / long / clobbered → `ValueError`, non-`bytes`
    → `TypeError`).

______________________________________________________________________

## Portability

Blobs are **native-endian POD** for same-machine / same-architecture resume
(thread, process, pod) — the realistic deployment for elastic scaling. The
`endian` byte is stamped and rejected on mismatch; there is deliberately *no*
cross-endian byte-swap. The format is not promised across doppler versions: a
`version` bump (or any size/layout change) is caught by `dp_state_validate`, so a
stale blob fails loudly instead of corrupting state.

______________________________________________________________________

## Adding a serializable object

When you build a new object with **just-makeit** (see the workflow in
`CLAUDE.md`), serialization is a required step for anything stateful — every
object that carries running state between calls must speak this interface, so the
whole library stays uniformly resumable. The rule of thumb: *if it has a `reset`
that does more than nothing, it needs the triplet.* Stateless objects (pure
converters, FFT plans, by-value analyzers) are exempt.

1. **Write the C triplet** beside `reset` in `<obj>_core.c`, with a per-object
    `DP_<OBJ>_STATE_MAGIC`/`_VERSION` in the header (`#include "doppler/dp_state.h"`).
    Serialize the running state and every mutator's value; `create()` restores
    only the config no mutator reaches, and a key that sizes the blob is checked
    ([What goes in the blob](#what-goes-in-the-blob-a-mutators-value-is-state)). Pick
    the macro for the shape (see [Helper macros](#helper-macros-the-three-serializer-shapes)):

    - **pointer-free POD** → `DP_DEFINE_POD_STATE(...)` (one line); with a
        value a blob can make dangerous or unreachable,
        `DP_DEFINE_POD_STATE_CHECKED(..., OK)`.
    - **owns heap buffers** → field-wise with `DP_GET_OPEN`/`DP_SET_OPEN` + the
        `dp_w_*`/`dp_r_*` cursors; skip pointers (re-derived by `create()`).
    - **composition** → `DP_W_CHILD`/`DP_R_CHILD` over each serializable child.

    Add `DP_DEFINE_RUN(...)` for the pure `<obj>_run` transducer if it's a
    single-`execute` object.

1. **Flip the flag** — `serializable = "true"` in `objects/<obj>.toml`, then
    `jm apply`. As of **jm 0.20.0** the flag is the entire Python story for every
    object kind: jm generates the `state_bytes`/`get_state`/`set_state` binding +
    `.pyi`, rendering it into a generated (`/* jm:generated */`) fragment,
    **transplanting** it into a hand-owned (sacred) `_ext_<obj>.c` fragment when
    one exists (gh-404), and generating it over the handle for a
    `kind="handle"` module (gh-403).

1. **Test both faces** — a C round-trip + reject in `test_<obj>_core.c` (the
    `DP_STATE_ROUNDTRIP_TEST` macro, plus a buffer/field equality check for
    field-wise/composition shapes), and an entry in the parametrized Python
    matrix `src/doppler/tests/test_state_serialization.py`. The matrix `feed`
    returns an array the continuation compare checks bit-for-bit; for an
    output-less object, return `np.frombuffer(o.get_state(), np.uint8)` so the
    post-block **state blob itself** is the resume observable. That row is also
    what [the mutator gate](#the-gate) probes your object's mutators with.

1. **Drop it from the burn-down** — remove `<obj>` from
    `scripts/.serializable-ignore`.

## Enforcement — the gate (it can't rot)

`scripts/check_serializable.py` (wired into the CI `docs` job) makes the stance
**mandatory**: every object in `objects/*.toml` must resolve to exactly one of —

- `serializable = "true"` in its TOML, or
- listed in `scripts/.serializable-stateless` — a reviewed permanent opt-out for
    objects with **no resumable state** (pure converters, FFT plans, by-value
    analyzers). It lives in a sidecar file, not the TOML, because jm's manifest
    dumper only round-trips keys it knows.

An object that declares neither **fails CI** — unless it is still on the
rollout burn-down list `scripts/.serializable-ignore`, which shrinks to empty as
objects are completed. A stale ignore entry (now resolved) also fails, keeping
the list honest. Net effect: a new stateful object cannot ship without making a
conscious, reviewed choice.

That gate decides **whether** an object has a blob. What goes **in** it is
held by the mutator gate: [The gate](#the-gate), under "What goes in the blob".

______________________________________________________________________

## Status

As of **jm 0.20.0**, `serializable = "true"` is the entire Python binding for
every object kind — regenerable, sacred-fragment (jm transplants the triplet,
gh-404), and `kind="handle"` (jm generates it over the handle, gh-403). Every
serializable object's fragment is generated today:

| Type                                                | C triplet | Python ser/des | Binding                 |
| --------------------------------------------------- | --------- | -------------- | ----------------------- |
| `LO`, `CIC`, `FIR`, `Correlator`, generators        | ✅        | ✅             | `jm`-auto from the flag |
| `DDC`, `Ddcr`, `RateConverter`, compositions, loops | ✅        | ✅             | `jm`-auto from the flag |

**The rollout is complete: every stateful object is serializable** (the gate's
burn-down list is empty). A CI gate (`scripts/check_serializable.py`, see
[Enforcement](#enforcement-the-gate-it-cant-rot)) holds the line going forward —
a new object must declare `serializable = "true"` or opt out as stateless.

The coverage spans every stateful family — generators and tracking loops
(a phase, an RNG), filters and resamplers (delay lines, integ/comb
chains), the pointer-free POD set (snapshot whole), the field-wise set
(structs with pointers pack running fields and skip them), compositions
(delegate to their children's triplets), and the
correlator/detector/analyzer family, whose opaque FFT plans and work
buffers are rebuilt by `create()` while ring/pending buffers are
zero-padded to a fixed capacity so blobs stay canonical. The
authoritative per-object roster is the code, not this page: every
`objects/*.toml` either declares `serializable = "true"` or is listed in
`scripts/.serializable-stateless` — the gate fails CI on any object that
does neither.

### The payoff — elastic pod hand-off

The orchestrator cashes it in: `CoarseChannel.get_state`/`set_state` (and the
bank-level `Acquirer.get_state`/`set_state`) compose their children's blobs (DDC
mixer/decimator + the burst `Correlator` or `BurstCapture` search) behind a small Python envelope. So a
running acquirer is the documented `(descriptor, state, block)` triple —
checkpoint a bank mid-stream, rebuild it from its descriptor on another pod,
restore the blob, and the search continues **detection-for-detection identical**
to an uninterrupted run (`test_bank_pod_handoff_resumes_bit_exact`).

### Language faces

The bytes interface is reached from every binding doppler ships, all over the
same C triplet:

- **C** — the ABI itself (`<obj>_state_bytes`/`get_state`/`set_state`).
- **Python** — `serializable = "true"` → jm generates `state_bytes()` /
    `get_state() -> bytes` / `set_state(bytes)` (size/clobber/non-bytes rejects
    raise `ValueError`/`TypeError`).
- **Rust** — `ffi/rust`'s `impl_serializable!` macro exposes `state_bytes()` /
    `get_state() -> Vec<u8>` / `set_state(&[u8]) -> Result<(), StateError>` on
    `Lo`/`Nco`/`Fir`/`AccF32`/`AccCf64`.

The rollout is complete — there is no remaining open work on the standard
itself.
