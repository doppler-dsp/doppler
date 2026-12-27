---
description: "zero-cost scalar taps (loop stress, AGC gain) for running pipelines"
---

# Telemetry — zero-cost scalar taps for running pipelines

Doppler's loops already *compute* every diagnostic worth watching — the
symbol-sync timing error, the Costas lock metric, the DLL code phase, the AGC
gain — as named fields in their state structs, refreshed every event. What was
missing is a way to watch them **as time series from a live pipeline** without
perturbing the signal path. `dp_tlm` (`native/inc/doppler/dp_tlm/dp_tlm_core.h`) is
that tap: a probe registry plus a lock-free record ring, designed around one
budget:

> **Detached: one predicted-not-taken branch per event. Attached: one 16-byte
> ring write per record. Never a lock, never an allocation, never a stall.**

What it must stay, whatever is added:

- **Nearly free.** Nobody watching costs that one branch, and an object nobody
    watches carries nothing for it but a pointer. Compiled out, it costs nothing.
- **Any object.** A probe is a name and a number, and an event is a name an
    object chooses. The library holds no list of either.
- **Read-only.** A probe reads a field and writes only to the ring. The output and
    the saved state are the same with it and without.
- **On events or on a cadence, in input samples.** Both are placed on the input's
    own count, and a cadence is a number of input samples.

<a id="designed-and-not-built-yet"></a>

> [!IMPORTANT]
> **Designed, and not built yet**
> ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)). This page states the
> whole design. The context, the enables, the counts, the cadence and the table
> are in the code. These parts are not, and each leaves this list with the change
> that builds it:
>
> - **The parts' places**: every object still reports on the `block` enable, so
>     a record's `n` is its block's first sample
>     ([which](../guide/telemetry.md#instrumented-objects)), and a cadence's row
>     holds the last value of a whole block.
> - **`AsyncDsssReceiver`'s enables**, their delays, `.epoch.delay` and
>     `.sym.delay`, `.sym.n`, and
>     [the two functions that carry a part's place](#a-part-places-its-event-its-owner-places-the-part):
>     with them, [the error budget](#the-error-budget) and
>     [what follows an attach or a restore](#after-an-attach-or-a-restore). Today
>     `.epoch.t` and `.sym.t` say where a code period closed and a symbol strobed.
>     They go when the records say it themselves.
> - **The epochs' own records.** Until then the pair `.epoch.n`, `.epoch.t` comes
>     last in its group, and every record since the last pair is that epoch's
>     ([§4.14](async-dsss-receiver.md#414-what-the-receiver-shows-of-itself)).

______________________________________________________________________

## The cost model

An instrumented object holds a `dp_tlm_t *ctx` that is NULL by default. Every
probe site compiles to:

<!-- docs-snippet: skip=illustrative excerpt (state->tlm is undeclared here), not standalone -->

```c
DP_TLM (state->tlm.ctx, state->tlm.id_gain, state->gain_db);
```

| Mode               | Per-event cost                              | How                                                              |
| ------------------ | ------------------------------------------- | ---------------------------------------------------------------- |
| Detached (default) | 1 pointer load + predicted-not-taken branch | `dp_tlm_emit` opens with `if (!t) return;`                       |
| Attached           | event place + 16-byte SPSC write            | VM-mirrored ring (`buffer/buffer.h`), release-store, no locks    |
| Compiled out       | literally zero                              | consumer builds with `-DDP_TLM_DISABLE` → `DP_TLM` is `(void) 0` |

Two properties keep the "next to nothing" claim honest:

- **Probe sites sit at event rate, not sample rate.** The AGC emits per gain
    update (already amortized by `gain_update_period`); a symbol sync emits per
    recovered symbol. No probe lives inside a per-sample inner loop.
- **The producer never waits for the consumer.** `dp_tlmr_write` is the lossy
    SPSC write from `buffer/buffer.h`: on overrun the record is dropped and
    counted (`dp_tlm_dropped`), so a slow — or entirely absent — reader can
    never backpressure the DSP thread.

There is deliberately **no callback mechanism**. The doppler C API is a handle
model with readable state structs and explicit drains; a telemetry callback
would invert that (arbitrary user code running inside a hot loop) for no
gain. The ring *is* the interface.

______________________________________________________________________

## The record

Sixteen bytes, one ring slot, 8-aligned:

<!-- docs-snippet: skip=struct layout illustration (design spec), not a compilable usage example -->

```c
typedef struct
{
  uint64_t n;     /* the event's input sample                   */
  float    value; /* the scalar, narrowed to float              */
  uint16_t probe; /* probe id (index into the context registry) */
  uint16_t flags; /* reserved; 0                                */
} dp_tlm_rec_t;
```

- **`value` is float.** ~7 significant digits is ample for diagnostics
    (timing error, dB gains, lock metrics in `[0, 1]`); a double would double
    ring bandwidth for no plotting benefit. `flags` reserves room for a future
    wide-record class if one is ever needed.
- **`n` is the event's own time**, a whole number of input samples: not the block
    it was computed in, nor when it was computed.
    [The input clock](#the-input-clock) says what an event is and how it is
    placed.
- **There is no per-record sequence number.** The SPSC ring preserves order;
    losses are visible as `dp_tlm_dropped()` (global) reconciled against
    `dp_tlm_emitted(id)` (per probe).

## The registry

Probes are registered at **setup time** — never on the hot path — and named
with dotted paths so a consumer can build a channel map once:

```c
#include <doppler/dp_tlm/dp_tlm_core.h>

int main(void)
{
  dp_tlm_t *tlm = dp_tlm_create (1 << 14);           /* records, pow2 */
  int id = dp_tlm_probe (tlm, "agc.gain_db", 1);     /* decim = 1     */
  (void) id;
  dp_tlm_destroy (tlm);
  return 0;
}
```

- Registration is **idempotent by name**: re-registering returns the same id
    (and updates the decimation), so an object can re-attach after a reset
    without churning ids.
- **Every probe names its enable** when it is registered: the event it is
    sampled on. A capture's sidecar lists it beside the name, so a reader knows
    what the times mean without the source.
- **Decimation is by event number.** `decim = N` keeps an event whose number
    on its enable divides by N. Everything thinned alike therefore keeps the
    same events, also when one probe is silent for a while: a counter in each
    probe would leave it on other events afterwards.
- The table is fixed-capacity (`DP_TLM_MAX_PROBES` = 512 per context,
    `DP_TLM_NAME_MAX` = 32 chars) — room for a composed object and all its
    children on one context (an `AsyncDsssReceiver` registers about thirty),
    and it keeps the context a flat POD with zero hot-path indirection. The
    lossless capture's ring is sized from the probes registered, not from
    the capacity.

______________________________________________________________________

## The input clock

> **Every epoch, partial, symbol and dwell is placed on the input within one
> sample, in the worst case, and converts to the input's own timestamp.**

That is every one of them, not a mean or an rms. An event that cannot be placed
says so and is never guessed. The one enable without the promise is `block`,
whose time is its block's first sample.

It is about where *the receiver's own* event sits: the input sample at which its
code period closed, or its symbol clock strobed. How far that is from the
transmitted signal is the loops' tracking error, which is a different number,
and the one these times exist to measure.

### A sample counter with probe enables

That is the whole design. One counter runs on the input samples. An event is an
enable: when it fires, it latches the counter, and the probes on it are sampled
together, under one event number.

An enable is a name its object chooses. These are the ones `AsyncDsssReceiver` and
its parts will choose ([not built yet](#designed-and-not-built-yet)), and `block`, which every context has. An AGC, a spectrum's frame
or a burst names its own.

| enable  | fires                                      | the time latched         | probes on it                                                                                                    |
| ------- | ------------------------------------------ | ------------------------ | --------------------------------------------------------------------------------------------------------------- |
| epoch   | as a code period closes                    | where it closed          | the code loop, the carrier loop ahead of it, coast, hold, the lifecycle, how full the search and the refine are |
| partial | as one of the refine's sums closes         | where it closed          | the refine's I and Q                                                                                            |
| symbol  | as the symbol NCO strobes                  | where it strobed         | the demodulator, the symbol lock                                                                                |
| dwell   | as the search or the refine decides        | the end of its dwell     | the search, the carrier estimate                                                                                |
| block   | once a block, where nothing finer is known | the block's first sample | an AGC inside a plain `DDC`                                                                                     |

**The enables are the NCOs the loops already run**, read and never written, and
none is added: one at the sample rate would advance by one a sample, which is
the counter.

- **The epoch's is the code NCO's wrap.** The input sample it wraps on is the
    time, and the loop has that sample's index in hand there. A partial's edge is
    latched the same way. It holds only when the edge was crossed on that sample.
    A despreader seeded inside a period closes the partials it is already past
    without crossing them, and those are unplaced.
- **The symbol's is the symbol NCO's strobe.** It is latched the same way, on
    the stream it runs on, and carried to the input by the latches of the
    streams ahead of it: the strobe falls between two outputs of the rate
    converter, each of those between two partials, and each partial's edge is
    latched on the input. Every step reads the phase word the NCO holds, never a
    rate, so nothing builds up however long the receiver tracks.

**The enable and the pipeline are separate.** An enable says when something
fired, on the input's count, and is exact whatever filters lie between. How far
back the filters reach is the pipeline's delay. It is one constant for each
enable, in input samples, worked out from the design when the probe is attached
and listed in the capture's sidecar: 0 for an epoch, and for a symbol what
[the error budget](#the-error-budget) gives. A symbol's center is its time less
that constant.

`.epoch.delay` and `.sym.delay` are the third quantity: from the enable to the
end of the code period whose processing reported it. A lock flag is a statement about
earlier symbols, and the two delays together are by how much. Neither depends on
how the caller cuts the input.

The rules:

- **`n` is the input sample being taken when the enable fired**, and a whole
    number. Nothing finer is kept or promised.

- **The first event on every enable is number 0**, so it is kept at any `decim`.
    The `block` enable is the one exception to thinning by number: its probes can
    report many times in a block, so each counts its own reports.

- **A cadence reads every probe at the same input samples.** A probe can be
    thinned by event number, or be given a cadence of `N` samples. It is then a
    register read at sample 0, `N`, `2N` and so on: the record's `n` is the
    multiple, and its value is the one the probe held there, from its last event
    before it. A probe that is silent, as in a coast, goes on holding. So probes
    on different enables, an epoch's and a symbol's, have records at the same
    samples, which no count of events gives them.

    The value is written at the first event past the multiple, once: one compare
    and one store an event, nothing a sample, and never a loop, so a jump of the
    caller's index costs nothing. The multiples a silent probe passes get no
    record. No record on a cadence means still that value, and the reader fills it
    in. The cadence is set after the attach, by name, so no object has to offer it.
    An event on a multiple counts for it. A probe on the `block` enable reports all
    of a block at its first sample, so its row holds that block's last value. An event without a place does not change
    what is held, and an index that goes back, as when a recording is rewound,
    starts afresh with nothing held.

- **On a cadence a probe has a sampler**: what it reports for the window of `N`
    samples that ends on the multiple.

    | sampler | reports                          | for                                                        |
    | ------- | -------------------------------- | ---------------------------------------------------------- |
    | `last`  | the value held at the multiple   | states, phases, frequency; the default                     |
    | `min`   | the least of the window's events | a lock flag: any drop inside the window shows              |
    | `max`   | the greatest                     | loop stress: a spike inside the window shows               |
    | `mean`  | their average                    | noisy loop errors; not a phase that wraps, and not a state |

    `last` alone would miss what happens between two multiples. It holds through a
    silence, and the others do not: a window without an event has no least value,
    so it has no record and its cell is empty. The mean is over events, not over
    samples. One probe can have several, each a column of its own: `rx.code.e.min`.
    Only a probe on a cadence pays for it, a compare or an add an event. Thinning
    by event number picks and never combines.

- **The counter belongs to the outermost object**, not to the context: two
    objects on one context can stand at different samples. They must share one
    input, since `dp_tlm_set_now()` numbers one stream. An object fed another's
    output at another rate has a context of its own. It is kept in the context
    from the attach on, so an object nobody watches does not carry it.

- **The counter advances by the samples taken**, not by those offered: a call
    that is refused is offered again.

- **A place between two samples of a slower stream needs a fraction on the way.**
    A partial is hundreds of input samples long, and a symbol strobes inside one.
    The fraction is kept while a place is carried and becomes a whole input
    sample once, at the end. The whole part is never held in a double, so a long
    run rounds as a short one.

- **Event numbers count from the attach.** They run on through a release and the
    next signal, and start over at `reset()`, at `set_state()` and at a new
    attach. They are not in the saved state, which does not depend on whether
    anyone is watching; the sample count is what joins two parts of a run.
    `.sym.n` is thus the symbol's index in what the caller received since the
    attach. Symbols a restored receiver still holds from before come out first
    and have no record, so the first new one is numbered after them. As a probe's value a number is a float, so it is reported modulo
    2^24, about 70 minutes of epochs at 2.8 GHz; thinning uses the whole number.
    A hand-over can close one boundary twice, so a number can repeat, and so can
    a time: neither is a key.

- **An event that cannot be placed** carries the reserved `n` of all ones, the
    largest number there is, so a reader that sorts or searches must not see it.
    Every reader that pairs values with input samples leaves such an event out,
    time and value together, so the samples are whole numbers that index the
    input as they are returned. `unplaced` says how many there were. The raw
    records keep them, with the mark. The event keeps its number, and its place
    is never guessed.

- **Records come in the order they were known, not in the order of their
    times.** A symbol's strobe can lie behind epochs already reported, and
    in an earlier block. A reader that needs one order sorts by time.

- **The records do not depend on the block size**, for every enable but
    `block`, which is the block size. So the count of a probe's records is not
    the count of the caller's blocks.

### A table: samples on the left, probes as columns

A capture writes itself as CSV, `write_csv()`:

```text
sample,rx.code.e,rx.car.freq,rx.sym.lock
1000000,0.0123,1.2e-06,0.91
1010000,0.0119,1.3e-06,0.92
1020000,0.0121,1.3e-06,0.92
```

- **On a cadence** a `last` probe has a value in every row, from its first record on
    and whatever its enable. While it is silent it repeats its last value, also
    after a signal is gone: `.state` is the column that tells. A `min`, `max` or
    `mean` has a value where its window had an event.
- **On events of one enable** there is a row for each event, and every probe on
    it has a value.
- **On events of several enables** there is a row for each sample at which one
    fired, and a cell is empty where a probe has no record.

Rows rise in time. An event without a place has no row, and the call says how many
there were. This is what the numbering is for: it needs no matching by the reader.

### A part places its event, its owner places the part

*For the receiver, designed and not built yet: [what the code does today](#designed-and-not-built-yet).*

A loop knows where its event falls on its own input and nothing beyond that. So
it states that place, and whoever composes it has registered one function that
carries a place on the loop's input to the owner's. Composed twice, the two
functions follow one another. A loop used alone has none, and its own input is
the input clock.

In `AsyncDsssReceiver` there are two such functions:

- **the epoch's**: the code loop states the latch in the period it was given,
    and the receiver adds where the period began;
- **the symbol's**: the demodulator states its strobe on its own input, and the
    receiver carries it to the partials and their latched edges.

The converters, the NCO and the LO are used as they are. None of them changes.

### The error budget

*Designed, and not built yet: [what the code does today](#designed-and-not-built-yet).*

One line a step, each with its worst case. Their sum is one sample
at the highest dynamics of 415, on both carriers, at 11 and 12 MSa/s.

| step                            | what is approximate                                             | worst case, samples |
| ------------------------------- | --------------------------------------------------------------- | ------------------- |
| the code wrap                   | nothing: it is the sample the code NCO wrapped on               | 0                   |
| a partial's edge, and inside it | the phase word, and the sample it closed on runs at two rates   | 0.00001, estimated  |
| the symbol's strobe             | the phase words of the symbol NCO and the converter ahead of it | 0.0000003           |
| the whole sample                | the place is cut to the sample it lies in                       | under 1             |

**Nothing builds up.** On the receiver's own two converters, the strobe against
the center of the samples it was made of moved by at most 0.007 samples over 955
seconds at 2.2 GHz and 0.0004 over 750 seconds at 2.8 GHz, with no trend. A map
that divides by the rate moves 1.7 and 1.1 samples there, because a converter
steps by a 32-bit word of its rate.

**The pipeline's delay for a symbol** is not the sum of the converters' group
delays. For converters of one stage, as at 415's rates, with `G1` the rate
converter's in partials and `G2` the demodulator's in its own inputs, it is

`(G1 - 0.5) partials + (G2 - 1) demodulator inputs`

because each figure counts one input that a place read from a phase word does
not, and a partial's latch is its closing edge, half a partial after its center.
It is within a sample of the measured mean on both 415 carriers at 11 and
12 MSa/s.

**Its tolerance is 4 samples**, about 0.001 of a symbol, for one symbol against
the center of the input samples it was made of. A polyphase resampler's
arms do not all have quite the same delay, and the delay is fixed in partials, so
in samples it moves a little with Doppler. That is a property of the filters. It
moves no enable.

**The reference does not use the maps it judges:**

- *the code wrap*: the code phase read after every single input sample, which
    brackets the wrap between two of them;
- *the symbol's strobe*: the NCOs' phase words followed in whole numbers from the
    start of the run, one input sample at a time. The neighboring sample is allowed
    only where the exact place is within the budget of a boundary;
- *the symbol's center*: its time less the constant, against the simulated
    signal's own symbols, without noise. The mean over a scene is held to a limit
    that a probe one input sample out exceeds, so well under one sample; it is
    measured, not chosen. The spread has a limit of its own, because it holds the
    timing loop's own error. The phase words cannot show a wrong constant or a
    strobe placed one partial out; this does;
- *all of them*: the same signal, delayed by a known number of samples. Every event
    moves by that number, also after an hour's worth of samples.

A converter with stages ahead of its resampler keeps its place in other fields,
and its resampler's input is no longer a partial. It gets a constant of its own,
checked the same way.

### After an attach or a restore

*Designed, and not built yet: [what the code does today](#designed-and-not-built-yet).*

The phases an enable is read from are in the receiver's saved state, and the
partials' edges are latched as they pass. So after an attach in mid-track or a
`set_state()`, symbols are unplaced only until the partials they lie between have
been seen, about two code periods, and not until the next seed. From there their
times equal those of a run that was never interrupted.

### From a sample to the caller's timestamp

- **`dp_tlm_set_now()` gives the input index of a block's first sample.** The
    receiver counts from there. A caller that never gives one gets the
    object's own count of samples, or, from an object that keeps none, a count
    from 0 at the attach.
- **A new index that is not where the count stands is a jump**: samples were
    lost, or a recording was entered elsewhere. It holds from that block on,
    and events on samples still held from before keep the earlier numbering.
    Edges are latched on the receiver's own count and the finished time is
    converted: between two edges on either side of a jump, the caller's index
    would put a strobe somewhere in the gap.
- **A block's timestamp belongs to that block.** A sample clock 1 ppm from its
    nominal rate is 11 samples out after one second at 11 MSa/s, so one
    timestamp at the start of a run is not enough. The caller has both numbers
    of a block, the index it gave and the timestamp it owns, and hands the rows
    to the reader. An event converts through the block that holds its sample, over which 1 ppm is 0.004 of a sample at 4,096 samples.
    `dp_sample_clock_track()` corrects the epoch only past a tolerance, so the
    tolerance has to be under a sample as well.
- **The last 64 stretches of numbering are kept**, in place, since a symbol can
    be reported blocks after its strobe. An event from before the oldest is
    unplaced, never placed by its neighbor's numbering. At 415's rates, with
    about 5,500 samples held, that takes a jump every 86 samples.
- **Without timestamps** the time is `t0 + n / fs`, on the clock the caller
    supplied ([below](#the-time-base-belongs-to-the-data-not-the-process)), and
    is as good as the `fs` it was given.

______________________________________________________________________

## Threading

The ring is single-producer / single-consumer, and the contract follows from
that:

- **One context per producer thread.** All objects attached to one `dp_tlm_t`
    must step on the same thread (true of any doppler pipeline). Multiple
    pipelines → multiple contexts.
- `dp_tlm_read` may run concurrently on **one** consumer thread; that
    cross-thread hand-off is what the ring's acquire/release discipline
    provides. It is non-blocking — it returns whatever is available and never
    spins.
- Registration and attach complete **before** the producer starts stepping;
    the probe table is written unlocked at setup.

______________________________________________________________________

## Instrumenting an object

Instrumentation is a four-part, ~15-line pattern. Using the AGC as the
canonical example:

**1. Attachment member** — a small POD tail on the state struct
(`native/inc/doppler/agc/agc_core.h`):

<!-- docs-snippet: skip=struct layout illustration (design spec), not a compilable usage example -->

```c
typedef struct
{
  dp_tlm_t *ctx;      /* NULL = detached                    */
  int32_t   id_gain;  /* probe ids from a successful attach  */
  int32_t   id_level;
} dp_agc_tlm_t;

/* ... member of dp_agc_state_t: */
dp_agc_tlm_t tlm; /* live telemetry attachment; zeroed in blobs */
```

**2. Attach function** — registers the object's probes under a caller prefix
(setup path, in `agc_core.c`). Names are joined by `dp_tlm_name_join()` and
nowhere else, which `make lint-tlm-name-join` enforces:

<!-- docs-snippet: skip=illustrative excerpt from agc_core.c, not standalone (needs the full dp_agc_state_t/agc_core.h context) -->

```c
int
dp_agc_set_telemetry (dp_agc_state_t *state, dp_tlm_t *tlm, const char *prefix,
                      uint32_t decim)
{
  if (!tlm) /* detach: probe sites revert to the single-branch cost */
    {
      state->tlm.ctx = NULL;
      return DP_OK;
    }
  /* Every name is joined BEFORE the first registration, and only by
     dp_tlm_name_join(): it refuses a prefix that would not fit, where a
     bare snprintf truncates it and aliases two probes onto one entry. */
  const char              *p      = prefix ? prefix : "agc";
  static const char *const sfx[2] = { "gain_db", "level_db" };
  char                     name[2][DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 2; i++) /* all names before any registration */
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID; /* overlong prefix: nothing registered */
  int id_gain  = dp_tlm_probe (tlm, name[0], decim);
  int id_level = dp_tlm_probe (tlm, name[1], decim);
  if (id_gain < 0 || id_level < 0)
    return DP_ERR_INVALID; /* full table: fails whole */
  state->tlm.id_gain  = id_gain;
  state->tlm.id_level = id_level;
  state->tlm.ctx      = tlm; /* set last: emit sites gate on ctx */
  return DP_OK;
}
```

**3. Emit sites** — one line at each event, guarded by the macro:

<!-- docs-snippet: skip=illustrative excerpt (state->tlm is undeclared here), not standalone -->

```c
DP_TLM (state->tlm.ctx, state->tlm.id_gain, state->gain_db);
```

The inline `DP_TLM` form is right when the event site is already outside
the per-sample inner loop (the AGC's gain update is amortised by
`gain_update_period`). **When the event fires inside a force-inlined
per-sample step — a symbol sync emitting per recovered symbol — do NOT
put emits (or any call site) in the step body.** Two compiler effects,
both measured at ~20-30% detached slowdown on the 64k-block bench even
though no telemetry code ever executed:

- *Inlined emit bloat*: each `dp_tlm_emit` expansion enlarges the inlined
    step body; several of them spill the register-cached loop state.
- *Extern-call aliasing poison*: any extern call site inside the block
    loop forces the compiler to assume every state field may be clobbered
    per iteration, reloading the NCO/interpolator hot state from memory
    each sample — even when the call is behind a never-taken branch.

The pattern that benchmarks at parity with the untouched baseline
(symsync/mpsk_receiver): an **out-of-line flush function** per object
(`dp_symsync_tlm_flush` — reads the state fields, emits every probe) and an
**attachment check hoisted to block-loop entry**, so the detached loops
contain no call site at all:

<!-- docs-snippet: skip=pseudocode (comment bodies stand in for real code), not compilable -->

```c
if (!state->tlm.ctx)
  { /* pristine specialised loops — the pre-telemetry code, verbatim */ }
else
  { /* instrumented loops: ... if (step (...)) dp_symsync_tlm_flush (state); */ }
```

Hoisting the check is legal because attach/detach is setup-path-only on
the producer thread (the SPSC contract): `tlm.ctx` cannot change inside a
block.

When the block loop is too large to duplicate textually (the DLL carries
two ~40-line correlator variants), the same split is expressed as a
**literal parameter on a forced-inline kernel** — `dll_steps_impl(..., int tlm_on)` called with a literal `0`/`1` from the hoisted branch. The
`tlm_on == 0` instantiation dead-code-eliminates the flush call site
entirely, so it compiles to the pre-telemetry loop verbatim; this is the
same constant-folding mechanism as `dp_symsync_step_ted`'s literal TED
selector.

**4. Serialization** — swap the POD-state macro for the TLM-aware variant and
bump the object's state version (the struct grew):

<!-- docs-snippet: skip=usage excerpt (real macro invocation, but not a standalone compilable program) -->

```c
DP_DEFINE_POD_STATE_TLM (dp_agc, dp_agc_state_t, DP_AGC_STATE_MAGIC,
                         DP_AGC_STATE_VERSION, tlm)
```

### Why `DP_DEFINE_POD_STATE_TLM` exists

The [state-serialization standard](state-serialization.md) snapshots
pointer-free POD structs whole (`DP_DEFINE_POD_STATE`). A telemetry
attachment breaks that premise in both directions: `get_state` would leak a
live heap address into the blob (nondeterministic bytes, useless on restore),
and `set_state` would clobber the *receiving* instance's attachment with the
sender's stale pointer. The TLM variant (`native/inc/doppler/dp_state.h`) fixes both:
the named member is **zeroed in the serialized copy** — so blobs are
deterministic and attachment-independent — and **preserved across restore** —
so a live attachment survives a state hand-off. Telemetry is observation; it
is not part of the DSP state that migrates.

Compositions that embed instrumented children by value (e.g. `mpsk_receiver`
holding a `dp_symsync_state_t`) inherit this automatically through the children's
triplets, and forward their attach with a prefixed name
(`"rx.sync.timing_err"`).

### A composition: forward, keep the request, refuse whole

A receiver built from instrumented loops attaches each one under its own prefix,
one dotted level a child, and adds the probes only the composition can publish.
`AsyncDsssReceiver` is the worked example: `adr_tlm_attach()` and
`dp_async_dsss_receiver_set_telemetry()` in
`native/src/async_dsss_receiver/async_dsss_receiver_core.c`.

- **Forward under a sub-prefix.** `<prefix>.car` goes to its Costas loop,
    `<prefix>.code` to its `Dll`, `<prefix>.demod` to its `MpskReceiver` and
    `<prefix>.acq` to its search, each through the child's own
    `set_telemetry()`. The composition never registers a child's probes itself.
- **Keep the request, not just the ids.** The receiver rebuilds its tracking
    chain on every seed, and the new children come up detached. So it stores
    the attach (context, prefix, decimation) and re-runs it on every rebuild.
    A registered name returns its own id, so each probe stays one series across
    seeds and resets.
- **Refuse whole.** Every name is joined before the first registration, and
    the whole attach runs first against a scratch context. A prefix too long
    for the deepest child's name, or a table without room for every probe, is
    found there and refused before anything registers on the caller's context.
- **Publish what only the composition knows.** Beyond its children, the
    receiver reports its lifecycle (`.state`, `.handover_hz`, `.refused`) once
    per `steps()` call and its symbol-lock decision once per symbol. Its
    `steps()` hands a state change on to itself, so the lifecycle is emitted
    from a wrapper around that recursive body, and a call reports once.
- **Name every probe in the header, and pin the list.** The header's
    `set_telemetry()` doc lists each probe with its cadence and its units, and
    `_test_tlm_names_documented` in `native/tests/async_dsss_receiver/test_async_dsss_receiver_core.c`
    fails when a registered name falls outside that list. A caller reads the
    header, not the source.

The consuming side is the
[lifecycle gallery page](../gallery/async-dsss-receiver-lifecycle.md): a
memory capture, rows read back from the records, and a file capture for
`scripts/plot_capture.py`.

______________________________________________________________________

## Consuming

The v1 consumer face is pull-only: `dp_tlm_read` drains into caller storage,
non-blocking, from any single consumer thread.

<!-- docs-snippet: skip=illustrative excerpt (tlm is undeclared here), not standalone -->

```c
dp_tlm_rec_t recs[512];
size_t n = dp_tlm_read (tlm, 512, recs, 512); /* n wanted, out, max_out */
for (size_t i = 0; i < n; i++)
  printf ("%s @ %llu = %f\n",
          dp_tlm_probe_name (tlm, recs[i].probe),
          (unsigned long long) recs[i].n, (double) recs[i].value);
```

The Python face — `doppler.telemetry.Telemetry`, the `dp_tlm` object of the
jm `telemetry` module (its `_ext` fragment is still hand-owned) — reads the
same ring as a numpy
structured array (`dtype: n u8 | value f4 | probe u2 | flags u2`): one
`read()` returning everything since the last drain, plus the probe-name map
(`probe_names`), per-probe `emitted()` and the `dropped` counter. Its
`_capsule` property exposes the `dp_tlm_t *` that instrumented objects'
jm-generated `set_telemetry` bindings unwrap (they also accept the
`Telemetry` object itself, duck-typed through `_capsule` — jm gh-432).
Every tracking loop is instrumented (see the probe table in
[the Telemetry guide](../guide/telemetry.md)); the AGC was
the first:

```python
import numpy as np

from doppler.agc import AGC
from doppler.telemetry import Telemetry

tlm = Telemetry(1 << 14)
agc = AGC(ref_db=0.0, loop_bw=0.0025, alpha=0.05)
agc.set_telemetry(tlm, "agc", decim=1)

x = np.full(4096, 0.125 + 0j, dtype=np.complex64)
agc.steps(x)

recs = tlm.read()
gain = recs[recs["probe"] == tlm.probe_id("agc.gain_db")]["value"]
assert len(gain) == 4096 // agc.decim  # one record per control update
assert gain[-1] > gain[0]  # quiet input: commanded gain rises
assert tlm.dropped == 0
```

## Egress — NATS `tlm_sink`

Cross-process consumers read the same records over NATS via the
`dp_tlm_sink_*` helper (`stream/tlm_sink.h`) — the exact `wfm_sink`
split: the implementation lives in the **optional `libdoppler_stream`
component** (it publishes through the vendored nats.c), and
`telemetry_core` itself stays dependency-free. Each pump drains the ring
and publishes the records as **`TLM16`** frames (a `dp_header_t` of kind
`DP_KIND_TLM` with `format` 0, `num_samples` counts records, payload is
packed `dp_tlm_rec_t`):

<!-- docs-snippet: skip=illustrative excerpt (tlm undeclared; needs a live NATS server + the optional libdoppler_stream component) -->

```c
dp_tlm_sink_t *sink = dp_tlm_sink_open ("nats://127.0.0.1:4222/tlm");
int n = dp_tlm_sink_pump (sink, tlm);  /* consumer thread, non-blocking */
dp_tlm_sink_close (sink);
```

The pump is a *consumer* of the SPSC ring — run it on the (single)
consumer thread, never the DSP thread — and the path stays lossy
end-to-end by design: ring overruns are counted, a failed publish drops
that batch and returns the error. On the receive side any `dp_sub_*`
reader gets the frames; the Python `Subscriber` decodes a TLM16 frame
directly into the same structured array `Telemetry.read()` returns (and
a Python producer can symmetrically publish `read()` output through
`Publisher(ep, TLM16)`). File dump still falls out of Python for free
(`recs.tofile(...)`).

## v2 — convenience layer (SHIPPED)

v1 was powerful and clunky, structurally rather than sloppily:
`src/doppler/examples/mpsk_telemetry_capture_demo.py` was expert-written and
still spent more lines on telemetry ceremony than on DSP. That demo is the
measuring instrument for this whole section, so it was rewritten around the
shipped surface — every row below is now demonstrated there, not merely
available. The friction, as measured across the three telemetry examples:

| friction                       | where                                                  | cost                                          | status                              |
| ------------------------------ | ------------------------------------------------------ | --------------------------------------------- | ----------------------------------- |
| ring size is a guess           | `Telemetry(1 << 14)` in all three                      | silent drops unless you remember to assert    | **fixed** — computed, not guessed   |
| hand-rolled drain loop         | `set_now` / `steps` / `read` / `concatenate` per block | get the cadence wrong and data is gone        | **fixed** — the capture owns it     |
| capture is not self-describing | `np.save(recs)` / `recs.tobytes()`                     | **probe names live only in the live context** | **fixed** — JSON sidecar            |
| per-probe filtering reinvented | `recs[recs["probe"] == tlm.probe_id(n)]["value"]`      | **three copies**, one per example             | **fixed** — `read_dict()`           |
| id→name inversion by hand      | `{v: k for k, v in probes.items()}`                    | every consumer redoes it                      | **fixed** — keys ARE the names      |
| no time axis                   | plots use `np.arange(v.size)` labelled "symbol index"  | can't plot seconds even though `n` is stamped | **fixed** — `read_dict(index=True)` |

### Losslessness is arithmetic, not scheduling

The first two rows are one problem, and it has an exact answer rather than a
better heuristic. **No probe emits more than once per input sample processed** —
verified across every object with a `*_set_telemetry`, including the
interpolating ones, which are not counterexamples: `ratesync` and
`mpsk_receiver` collapse a multi-output cascade into a single `emitted |=`
strobe, so one input yields at most one flush. Each probe belongs to exactly
one object, so a whole pipeline is just the context-wide probe count:

```text
records emitted while processing N input samples  ≤  probe_count × N
```

**Processed is not the same as pushed.** A receiver works in whole code
periods, so a block of one sample can complete a period held from earlier
blocks, and a hand-over runs samples again that it had kept. An object that
holds samples states the most it holds when it attaches, and the bound counts
them with the block:

```text
records in a block of N  ≤  probe_count × (N + held)
```

That is `dp_tlm_block_bound()`, and it gives the invariant:

> If the ring holds `probe_count × (block + held)` and is drained to empty at every
> block boundary, it **cannot** overflow.

A proof, not a heuristic — no polling interval, no scheduling assumption, no
safety factor. It is also the fastest arrangement available: one `memcpy` per
block on the caller's thread, at the moment the producer is between blocks,
with nothing added to the emit path. And it replaces an unanswerable question
("how big should my ring be?") with one the caller already knows the answer
to — their own block length, literally the step in their `range(0, n, 256)`.

An earlier attempt at this was a background drain thread polling every 200 µs.
It was retired before release, because it cannot make the claim: it trades a
sizing guess for a scheduling guess, and a burst that overruns between two
polls is still gone.

**Losslessness and bounded memory are separate problems, kept separate.** The
sizing above buys the first. The second is bought by handing drained blocks to
a file — the capture ping-pongs two staging buffers so a writer thread drains
one while the producer fills the other. If the writer falls behind, the
*boundary* blocks. That is backpressure; nothing is ever dropped to keep up.

`dp_tlm_set_now()` delegates to an open capture, and callers already put it at
the top of the block loop before stepping — so an existing loop becomes
lossless by opening a capture and changing nothing else. See
`native/inc/doppler/dp_tlm_capture/dp_tlm_capture_core.h`.

The Python surface is the `dp_tlm_capture` object of the jm `telemetry`
module: `Capture` (to a file) and its parent flavor `MemoryCapture` (in
memory), constructed over a `Telemetry` — the jm gaps that blocked it were
[jm#788](https://github.com/just-buildit/just-makeit/issues/788) and
[jm#790](https://github.com/just-buildit/just-makeit/issues/790).

"Not self-describing" was a correctness defect rather than an inconvenience:
the file the example wrote could not be interpreted without the process that
wrote it. A capture now emits a `<path>-meta` JSON sidecar carrying the probe
table, the counters, the time base and the record dtype — so the file is
readable by `np.fromfile` and a JSON parser, with no doppler code at all.

### The time base belongs to the DATA, not the process

The central design point, and the one that is easy to get wrong. A record
carries `n` (sample index) and no time. Time is **derived** from two
quantities the caller supplies:

```text
t(record) = t0 + n / fs
```

- **`fs`** — sample rate; converts index to elapsed seconds.
- **`t0`** — absolute epoch of sample `n == 0`, belonging to *whatever
    produced the samples*.

> **This already exists — do not build a second one.** That pair, and that
> computation, are `dp_sample_clock_t` (`native/inc/doppler/timing/timing_core.h`),
> exposed to Python as `wfm.SampleClock`. Its
> `{ double fs; uint64_t epoch_real_ns; uint64_t n; }` **is** the time base,
> and `dp_sample_clock_stamp_at(c, n)` **is** this formula — documented as
> the wall-clock timestamp of an *"ARBITRARY sample index — past, present,
> or future"*, for the express purpose of letting "a block emitting several
> per-record outputs from one buffered input stamp each at its own
> historical sample offset instead of reusing the whole buffer's single
> arrival time." That is the batch-attribution error described below,
> already solved and shipped on both faces.
>
> **`dp_sample_clock_track(c, observed_timestamp_ns, n_at_observation, tol)`
> is the replay path** — it "adopts or corrects the epoch from ground truth
> the sender already stamped", and "the FIRST call always adopts". Anchoring
> a replayed 2019 capture is a `track()` call, not a new mechanism, and
> `now` never enters.
>
> So telemetry's time base **is a `dp_sample_clock_t`**, carried by
> reference — never re-declared as a private `fs`/`t0` pair. The API is
> `capture(…, clock=sample_clock)`, not `capture(…, fs=…, t0=…)`.
> What was missing was only the *feed*, and both halves now exist:
> `wfm/wfm_time.h` converts a BLUE J1950 `timecode` to Unix seconds so it can
> reach `track()`, and `Reader.t0` with `fs_source`/`t0_source` lets a caller
> tell "adopted" from "never anchored".

`now` is merely one possible `t0`, correct only for a live capture and
**never a silent default**. Processing a 2019 file would otherwise stamp its
telemetry as today — worse than no timestamp, because it looks
authoritative. This is the same error as stamping wall-clock at `read()`
time, which attributes a whole drained batch to the drain instant; neither
is acceptable.

A replay implies a third obligation: the `n` stamped via `set_now` must be
in the **source's** index space. Start reading at sample 1,000,000 and
telemetry must say 1,000,000, or the capture will not line up against the
recording it came from.

Since doppler already parses the source's time base, lift it:

<!-- docs-snippet: skip=proposed v2 API (capture/recording/read_dict do not exist yet), by definition not runnable -->

```python
r = Reader("capture_2019.tmp")
tlm = capture(rx=rx, source=r)      # fs from r.fs, t0 from the BLUE timecode
```

Three honest degradations, each a recorded state in the capture file rather
than a fabricated number:

| condition                             | consequence                         |
| ------------------------------------- | ----------------------------------- |
| `r.fs == 0.0` (raw/CSV carry no rate) | ordinal only, no elapsed seconds    |
| no timecode in the source             | relative seconds, no absolute epoch |
| `set_now` never called (`n == 0`)     | ordinal only                        |

**Prerequisite primitive.** BLUE `timecode` is J1950 seconds. The converter
lives **once**, beside the BLUE code in `wfm` (`wfm/wfm_time.h`): the reader
reports `t0` in Unix seconds and the writer converts back. A SigMF
`core:datetime` reaches the same `t0`. Telemetry consumes epochs and must not
learn what J1950 is.

**Say where the time base came from.** `fs == 0.0` and `t0 == 0.0` are
ambiguous exactly as `fc == 0.0` is, and doppler already solved that once:
`Reader.fc_source` names the metadata the value was read from so a caller
can tell "genuinely zero" from "not found". `fs` and `t0` need the same
disambiguation, so a capture records *where* its time base came from rather
than silently degrading to an ordinal axis.

### Raw and CSV: stop discarding metadata we already hold

`Writer.__init__` took `fs` and `fc` for every file type and then **threw
them away** for raw and CSV — "raw and CSV have nowhere to put them". The
user had already supplied the values; the library silently dropped them and
handed back a file nobody could interpret. That was a footgun, and removing
footguns is the job.

Two additive mechanisms, neither of which invents a format:

**The prerequisite, and how it was resolved.** The audit's framing was "the
ctor already has `fs`, just stop discarding it". That was wrong in one
load-bearing detail: `objects/wfm_writer.toml` gave `fs` a default of
**`1e6`**, so a caller who declared nothing and a caller who declared 1 MHz
arrived identically at `close()`. Writing `core:sample_rate: 1000000` for a
capture whose rate nobody stated is the `t0 = now` fabrication in a new
costume, and no guard fixes it from inside `close()`: skipping when `fs`
equals the default would drop the rate from a real 1 MHz capture.

The decisive fact was not which sentinel to pick, but that **the fabrication
was already shipping** — `dp_wfm_sigmf_meta_json` emitted `core:sample_rate`
unconditionally, so `Writer(file_type="sigmf")` with no `fs` already wrote a
confident `1000000` into a real `.sigmf-meta`, and BLUE wrote the matching
`xdelta`. That turns the question from "break a working API for a nicety"
into "fix one that lies". `fs` is now **required** (see the CHANGELOG entry),
`fs = 0.0` states "not known", and every key that was previously written
unconditionally — `core:sample_rate`, `core:datetime`, and `core:frequency`,
which the BLUE path had always omitted at zero — is now omitted when unstated.

**1 — Auto-write a `.sigmf-meta` sidecar, on by default for raw/CSV.**
doppler already reads one (`Reader` resolves `.sigmf-data` → `.sigmf-meta`
for `core:sample_rate`) and already writes one (`close()` emits it for
`file_type="sigmf"`). Both are reused; `write_sigmf_sidecar()` is now driven
by "does this writer own a path", not by the file type. Only what the
constructor was actually given is written. **`core:datetime` is never filled
from the clock**: for a transcode or a re-write that is wall-clock-as-`t0`,
the exact error this section exists to prevent — it appears only when a `t0`
is supplied.

A sidecar beside a `.raw`/`.csv` is SigMF-*shaped* rather than conformant
(the spec pairs `.sigmf-data`), so it is documented as a sidecar and never
advertised as a SigMF capture. Two consequences of that, both decided by the
fact that nothing conformant will look for the file anyway:

- **The name is APPENDED, not swapped**: `cap.raw` → `cap.raw.sigmf-meta`.
    Swapping would give `cap.raw` and a genuine `cap.sigmf-data` in one
    directory the same sidecar name, so writing one capture would silently
    retype the other. Appending keeps it 1:1 with its data file — which is
    also what would make an exact-name probe safe on the read side, where
    `dp_wfm_reader_create` deliberately refuses to sniff `<base>.sigmf-meta`
    beside an arbitrary file (it hijacked two unrelated files the first time
    that was tried). The derivation lives once, in `dp_wfm_meta_path`.
- **For CSV, `core:datatype` names the value domain** the samples were
    quantised to, not a byte layout — a text file has no byte layout, but the
    `ci16` a CSV writer was constructed with really does decide the range its
    values occupy, and a consumer needs it.

`sidecar=False` opts out (an extra file can break a downstream glob); BLUE
never participates, since its header already carries all three and a second
copy is only somewhere for them to drift; SigMF cannot opt out, because there
the sidecar is half the capture.

**2 — Optional filename metadata, opt-in.**
`filename_add_meta=True` →
`<base>_<t0>secs_<fs>Hz_<tnow>.<suffix>`. It survives what a sidecar does
not — being copied or emailed alone — and is readable at `ls` time by
someone who will never open a JSON file. It is a **label, never the
machine-readable source of truth**: it cannot carry `fc`, datatype,
endianness or annotations, and the sidecar remains authoritative. Four
constraints make it safe:

- **Basic-format UTC, per `just-runit`'s `iso-8601-basic`.** Extended
    ISO 8601 is illegal on Windows and FAT and awkward in shells, and the
    convention already exists rather than needing to be declared here:
    `src/just_runit/datetime.sh` generates "path and file-name-friendly
    characters only", `YYYYMMDDThhmmss[.fff[fff]]Z`. **Milliseconds are the
    floor, not the default seconds** — `tnow` is the uniquifier, and two
    captures written in the same second would collide; that is what the
    helper's `-m`/`-u`/`-n` flags exist for.

    **just-runit is the format specification, not the implementation.**
    doppler formats in C from `clock_gettime(CLOCK_REALTIME)` + `gmtime_r` +
    `strftime`. It must *not* shell out to the helper: that would put file
    naming behind a runtime `bash` + `just-runit` + `date`/`gdate` lookup on
    `PATH` — the same resolution-dependent class of bug as a CWD-sensitive
    formatter command — in a library shipped as a wheel, with a fork/exec per
    file and the Rust bindings inheriting the dependency. The syscall has no
    runtime dependency and hands back the nanoseconds the sub-second field
    needs anyway.

    **The SSOT is the specification, vendored — not either implementation.**
    Two peer implementations of one primitive must not sit side by side, and
    golden vectors held in one repo only *detect* drift in one direction
    rather than preventing it. The obvious fix — have `iso-8601-basic` call
    the C once it is proven — closes a dependency loop: `iso-8601-basic` is
    called from just-runit's `logging.sh` (every log line) and advertised by
    its installer `get-jb.sh`, while doppler's `bootstrap.toml` sources
    its `install-deps` and `just-makeit` scripts from there. doppler →
    just-runit → doppler means a machine running doppler's own
    `install-deps` would need doppler already built in order to log the
    install. A "use the C tool if present, else `date`" fallback is worse
    still: two runtime paths that disagree depending on what is installed.

    What is actually duplicated is not calendar arithmetic — `date` and
    `strftime` both delegate that to the same libc — but three facts: the
    format string `%Y%m%dT%H%M%S`, the truncate-don't-round rule, and the `Z`
    suffix. That is a specification, and the org already has a proven pattern
    for a cross-repo spec that cannot be linked: `standard.mk` is canonical
    at `just-buildit.github.io`, vendored by `curl`, with `standard-check`
    failing the build when a copy drifts. The timestamp spec plus its golden
    vectors take the same route — canonical in just-buildit, vendored into
    both just-runit and doppler, each gating on drift. One truth, no
    dependency edge in either direction, and the Rust bindings inherit it
    without either side calling the other.

    Vectors, generated from
    `iso-8601-basic -d 2026-08-05T04:15:30.123456789Z`:

    | precision | expected                     |
    | --------- | ---------------------------- |
    | seconds   | `20260805T041530Z`           |
    | `-m`      | `20260805T041530.123Z`       |
    | `-u`      | `20260805T041530.123456Z`    |
    | `-n`      | `20260805T041530.123456789Z` |

    **The fraction truncates; it does not round.** `.999888777` at
    millisecond precision is `.999`, verified against the helper. A C
    implementation using `lround (tv_nsec / 1e6)` yields `1.000`, carrying
    into the seconds field and producing a *different timestamp*
    (`…31.000Z`); the integer idiom `tv_nsec / 1000000` is correct. A vector
    at `.999888777` belongs in the test for exactly this reason.

    `CLOCK_REALTIME` can step under NTP, which is acceptable for a
    uniquifier and is not an ordering guarantee — filenames must not be
    relied on to sort chronologically.

- **A documented number grammar.** Fixed-point, no exponent, stated decimal
    places, so `1754366130.123456secs` round-trips instead of decorating.

- **Anchored and parsed right-to-left**, so a base name that itself contains
    `_<digits>Hz` cannot make the suffix ambiguous.

- **Lowest-priority on read, and always reported.** If a reader ever derives
    `fs`/`t0` from a filename it must surface that through `fs_source` /
    `t0_source` — otherwise a hand-renamed file silently overrides real
    metadata, which would be a worse footgun than the one being fixed.

Default **on** for the sidecar (purely additive), **off** for the filename:
rewriting a caller-supplied path can break a downstream glob or a pipeline
expecting an exact name, so it stays a choice. `tnow`'s job here is
uniquifying — it stops two captures in one directory from clobbering each
other — which is its honest role, distinct from both time base and
provenance.

**Wall-clock-at-write is provenance, not a time base.** Three quantities sit
close together and must not merge:

| quantity | meaning                              | role                    |
| -------- | ------------------------------------ | ----------------------- |
| `t0`     | epoch of sample `n == 0`             | **the time base**       |
| `fs`     | sample rate                          | index → elapsed seconds |
| `tnow`   | wall clock when the file was written | **provenance only**     |

A file copied or rewritten last week carries last week's `tnow` while its
samples are years old — the replay error one step removed. If `tnow` is
surfaced it is labelled provenance and never falls back into
`t = t0 + n / fs`.

### Audit — what doppler already has (do not rebuild)

Run before writing any v2 code, after `dp_sample_clock_t` turned up mid-build
as a primitive this document had specified from scratch. Everything below was
searched for and found; the design above is corrected accordingly.

| this design asked for                 | what already exists                                                                                                                            | what it collapses to              |
| ------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------- |
| time base `(fs, t0)`, `t = t0 + n/fs` | `dp_sample_clock_t` + `dp_sample_clock_stamp_at`, exposed as `wfm.SampleClock`                                                                 | pass a clock by reference         |
| anchoring a replayed capture          | `dp_sample_clock_track()`                                                                                                                      | one `track()` call                |
| auto `.sigmf-meta` sidecar            | **`write_sigmf_sidecar()`** (`wfm_writer_core.c`) over the public `dp_wfm_sigmf_meta_json()`; then wired for `sigmf` only, now for raw/CSV too | call it on the raw/CSV close path |
| `fs_source` / `t0_source`             | `dp_wfm_fc_source_t` + `dp_wfm_reader_get_fc_source()`, both faces                                                                             | follow the sibling                |
| a capture record that round-trips     | `--record` JSON, "one canonical, sample-exact schema", `--record` → `--from-file`                                                              | reuse                             |

Genuinely missing, verified absent by search: **J1950 → Unix** (no
`631152000`, no epoch helper anywhere — since added as `wfm/wfm_time.h`); an **ISO 8601 *basic*** formatter
(only extended exists); **grouping records by probe** (the three example
copies are the only implementations); a **threaded recorder** (no pthread in
telemetry — `dp_parallel.h` is the precedent); and a telemetry **file**
container (`dp_header_t` + `dp_pub_send_tlm16` exist for the *wire* only, and
nothing persists the registry or time base).

The container therefore reuses **`dp_header_t` framing + a TLM16 payload**
plus a registry/time-base block, so a file and a NATS frame decode through one
path and the existing Python TLM16 decode is reusable — rather than a second
framing to keep in step forever.

**Adjacent duplication found en route:** three byte-identical `_log()`
helpers (`specan/__main__.py`, `cli/fir.py`, `cli/source.py`) formatting
`%Y-%m-%dT%H:%M:%SZ`, plus a fourth extended-format `strftime` in
`jm_bench.h`. Adding a basic-format helper without consolidating these would
make five spellings of "format a timestamp" in one repo, so the display
helper is consolidated in the same pass.

### The four pieces

**Status.** Three of the four are done, and one dissolved. `read_dict()`
shipped as described. `recording()` was **superseded** before it was built:
the boundary drain below is a proof where a polling thread was a heuristic,
so `Capture`/`MemoryCapture` own the drain instead. `to_file` shipped in a
different shape — raw records plus a `<path>-meta` JSON sidecar rather than
one framed container, which keeps `np.fromfile` working with no reader
library. And **`capture(**objects)` is not being built**: doppler is
C-first, and there is no C face for it to bind. Every instrumented object's
attach takes its own concrete state type (`dp_mpsk_receiver_state_t *`,
`dp_symsync_state_t *`, …) — they share a shape, not a type — so an attach
list would be a `void *` vtable invented to serve a Python sketch, and the
per-object attach is already bound as `rx.set_telemetry(tlm, "rx", 1)`.
The sketch below is kept as the design record that led there.

**1 — `capture(**objects)` — one command to turn everything on.**
`set_telemetry` already registers *all* of an object's probes, forwarding to
children (one attach gets `MpskReceiver`'s 11). The ceremony around it is
what hurts. The keyword name becomes the prefix, so it stays explicit
instead of guessed from a class name:

<!-- docs-snippet: skip=proposed v2 API (capture/recording/read_dict do not exist yet), by definition not runnable -->

```python
tlm = capture(rx=rx, code0=ch, agc=agc)
```

Ring sizing: a generous default plus **strict overrun** — the recorder
raises on the first drop. Deriving a size from a duration hint trades one
guess for two (the event rate depends on symbol rate and decim, which the
caller rarely knows a priori); growing on demand would break the lock-free
SPSC invariant and the fixed-capacity VM mirror. Over-allocating a few MB is
the cheapest of the three.

**2 — `read_dict()` — no struct-array parsing.**
`{probe_name: values}`, or `{name: (t, values)}` with `index=True` when the
x-axis is wanted. This retires the `series()` helper each example currently
rewrites. It lives **in the C extension beside `read()`** — the `Telemetry`
fragment is hand-owned, so that is its normal home, and it keeps
`__init__.py` re-export-only.

**3 — `to_file` — a self-describing TLM16 container, in C.**
Header + probe registry (name↔id) + time base (`fs`, `t0`, epoch kind) +
decim + `dropped` + packed 16-byte records. One implementation shared with
`dp_tlm_sink`, readable from C, with Python `to_file`/`from_file` as thin
bindings. The record itself does **not** change: 16 bytes is structurally
one ring slot (a slot is a pair of `uint64_t`s, asserted at compile time in
`dp_tlm_core.h`), and widening it would cost hot-loop bandwidth and break the
TLM16 wire type.

**4 — `recording()` — the drain stops being the caller's problem.**
`dp_tlm_recorder_*` in `telemetry_core`, a pthread drain loop following
`dp_parallel.h`'s precedent for C-level threading, with the Python
`with tlm.recording() as rec:` as a thin binding. The recorder *is* the
single consumer, so the SPSC contract holds. Strict-on-drop belongs here:
the recorder is the one component positioned to notice an overrun when it
happens rather than at a post-hoc assert.

Together, on the capture demo:

<!-- docs-snippet: skip=proposed v2 API (capture/recording/read_dict do not exist yet), by definition not runnable -->

```python
tlm = capture(rx=rx, fs=fs, t0=t0)           # attach all 11 probes
with tlm.recording() as rec:                 # the drain is the recorder's job
    for i in range(0, iq.size, 256):
        tlm.set_now(i)                       # the pipeline still owns its clock
        rx.steps(iq[i : i + 256])
rec.to_file(path)                            # names + time base travel with it

for ax, (name, (n, v)) in zip(axes, rec.read_dict(index=True).items()):
    ax.plot(n / fs, v)                       # a real time axis, in seconds
```

`set_now` stays explicit on purpose — the pipeline owns its sample clock,
and on replay that line is exactly where the source offset enters.

### Smaller QoL, same wave

- **`set_decim(name, k)`** — per-probe decimation is *already possible* and
    undocumented: `probe()` is idempotent by name and updates the decimation,
    so `.e` can be thinned while `.locked` stays at full rate. This is a name
    for an existing capability, not new machinery.
- **`stats()`** — one call reconciling `dropped` against per-probe
    `emitted`, which is a manual cross-check today.
- **`probe_spec()`** — class-level probe discovery, so what an object *would*
    register is visible without attaching. Feeds tooling and the docs table.

### Deliberately not doing

- **Widening the record** — breaks the 16-byte/one-slot invariant, ring
    bandwidth, and TLM16.
- **Per-record wall clock** — a batch stamped at drain time is a fabricated
    number (see the time-base section).
- **Plotting helpers** — demo-tier; belongs in examples, not the library.
- **Pipeline logic in Python** — the C-first rule is unchanged; every piece
    above is either presentation (`read_dict`) or a thin binding over C.

## Future work (deliberately out of v1)

- **Wide records** (f64 or vector payloads, a record kind of their own) if a use case
    ever outgrows f32 scalars.
- **Per-thread ring aggregation** if a multi-threaded producer pipeline ever
    exists; today's contract (one context per producer thread) covers every
    doppler pipeline.
