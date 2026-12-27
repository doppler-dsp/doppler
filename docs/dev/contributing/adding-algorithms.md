---
description: "The lifecycle spine: the order of the phases, who owns each, and the four places evidence lives"
---

# Adding an algorithm — the lifecycle

Fifteen pages under `docs/dev/` describe how to do each part of this well.
None of them says what order the parts go in, or which one owns a thing you
are looking for — so this page is the spine, and it owns exactly two things:

- **the order** the phases happen in, and
- **who owns the how** for each of them.

It deliberately contains **no mechanics**. Every step below links to the one
page that owns it, and where a step's home is a make target or a script, it
names that instead. If you find yourself adding a command here, that command
belongs on the page this one links to — a second copy of a procedure is the
thing that goes quietly out of date, and this page exists to make the map
readable, not to become a sixteenth copy of the territory.

<a id="the-lifecycle-at-a-glance"></a>

## The card

One screen. Everything below it on this page is the reference behind a row.

<!-- spine-card:start -->

**The principles.** They are what the phases exist to keep true:

1. **A claim names its evidence.** Every number says what prints it, and
    every claim says what test, validator or benchmark holds it.
1. **A test shows its failing case.** An assertion with no case it rejects
    is a comment.
1. **A page states what is.** The record of how it got there lives beside
    it, not in it.
1. **A constant is derived or measured.** Never fitted, ported or matched.
1. **Test what the use case can produce.** Not what will never happen.
1. **Reuse first, and build what can be reused.** Add new only when nothing
    existing fits, and then as a shared part with its own tests, not inside
    the first object that needs it.
1. **A part answers for itself.** An object never models a part it composes:
    it asks the part, and the answer is tested there.
1. **Build the general object.** An application is a configuration of it:
    the standard's numbers arrive as arguments or a table, never as the
    object's shape. A one-off is the exception, and says why.
1. **It just works with the least input.** Every knob stays, behind that.
1. **A deviation is declared.** Skipping a row is allowed; skipping it
    silently is not.
1. **An unexplained event is instrumented first.** One run with every
    probe captured and plotted, and a probe added where the plots leave a
    gap. Then it is explained, or filed as a non-blocking issue with what
    was measured, and the work moves on.

**The phases.** In this order, for every object:

| #   | phase          | produces                                                   | the how lives in                                                                                                           | proven by                                                               |
| --- | -------------- | ---------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------- |
| 1   | **Why**        | `docs/design/<algo>.md`                                    | this page                                                                                                                  | review only                                                             |
| 2   | **Declare**    | `objects/<obj>.toml`, its `modules/<mod>.toml` entry       | [Adding a Module](adding-a-module.md)                                                                                      | `make drift-check`                                                      |
| 3   | **Implement**  | `native/inc/doppler/<obj>/<obj>_core.h` + `_core.c`        | [Adding a Module](adding-a-module.md), [Error Convention](error-convention.md)                                             | `ctest`                                                                 |
| 4   | **Pin**        | `native/tests/<obj>/test_<obj>_core.c`                     | [Object Validation](validation.md) step 2                                                                                  | `ctest`, `make tests-ssot`                                              |
| 5   | **Bind**       | `.pyi`, `__init__.py`, the `_ext` fragment                 | [Module Layout](module-layout.md), [Docstring Authoring](docstring-authoring.md)                                           | `make drift-check`, `make test-stubs`                                   |
| 6   | **Instrument** | the state triplet, telemetry probes                        | [state serialization](../../design/state-serialization.md), [telemetry](../../design/telemetry.md#instrumenting-an-object) | `check_serializable.py`, the state matrix, the object's probe-list test |
| 7   | **Explore**    | `native/validation/<obj>_*.c`, `tests/characterization/`   | [Object Validation](validation.md)                                                                                         | `make validate-c`, `make characterize`                                  |
| 8   | **Certify**    | `tests/validation/<obj>/results.md`                        | [Object Validation](validation.md)                                                                                         | `make validate-check`, `test_validation_limits.py`                      |
| 9   | **User story** | API entry, guide section, examples, gallery, benchmarks    | [Docstring Authoring](docstring-authoring.md), [Doc Examples](doc-examples.md)                                             | `make user-docs-check`, `make test-stubs`, `make test-examples-c`       |
| 10  | **Land**       | `changelog.d/<section>/<slug>.md`, issues for what is left | [Release](../release.md)                                                                                                   | `make changelog-check`, `make issue-link-check`                         |

<!-- spine-card:end -->

**The card, per object.** `make spine-check` prints this table for each
object the branch touches, every row present, unchanged, missing, skipped or not
applicable, with the file or the gate that says so; `SPINE_FLAGS=--all`
prints every object. It runs on `make lint`, CI appends it to the job
summary, and an author pastes it at the top of a pull request body. The
rows are read from the table above, and each is answered by the gate that
owns it. The same target holds the copy of the principles in `CLAUDE.md`
to this page; `make format` rewrites that copy.

**Declaring a deviation.** A branch that leaves a row out says so in a
commit message, one line a row:

```text
Spine-skip: <phase> <object>: <reason> (#<issue>)
```

`<phase>` is the row's name or number; the reason and the issue that owns
the work are mandatory, and a line that does not parse fails. The same
commit adds the gap to `scripts/.spine-gaps`
(`<object> <phase>/<item>: <reason> (#<issue>)`), which is what holds it
once the branch has merged. That list holds every gap in the tree and only
shrinks: a line with no `Spine-skip` behind it is refused, and so is a
line whose gap has closed. A row left out in silence fails
`make spine-check`.

**A new object lands with its report, design page and guide.** For an object
`main` does not have, each of the three has to be on the branch: no
`Spine-skip`, `scripts/.spine-gaps` line or `docs/.user-docs-exempt` line
excuses one. The report is the Certify row's validation report. The other
rows are as above, so a sweep that is not ready may be declared. There is one
exception: an object with no public Python class owes no guide page. A renamed
object is not new when the old one goes on the same branch and git sees the
rename in the manifest or the public header.

A new object may be certified in a report that has a shared name, as `rs` and
`conv` are. Name its class or its header (`<obj>_core`) in backticks in that
report, in the same branch, and declare the gap with a `Spine-skip` and its
line. This stands in until a report declares the objects it covers
([#3989](https://github.com/doppler-dsp/doppler/issues/3989)). Naming is not
certifying: the reviewer checks that the report really measures the object.

**A change answers for what describes it.** What a branch changes in an
object's C decides which of its files must change with it:

| the branch changed                                | it also changes, or declares                                                                         |
| ------------------------------------------------- | ---------------------------------------------------------------------------------------------------- |
| the public header, in code or in its comments     | a design page (Why) and a guide page (User story)                                                    |
| what the public header claims                     | the report or its data (Certify)                                                                     |
| the C source or a header, in code (not a comment) | the characterization or `native/validation/` harness (Explore), and the report or its data (Certify) |

What was left alone and is still true is declared in a commit:

```text
Spine-same: <phase> <object>: <reason>
```

For Explore and Certify the reason is evidence: the committed command you
ran (a make target or a validator) and the commit it ran at, so a reviewer
can run it again. One line for Certify answers Explore too. The gate checks
that a reason is there; the reviewer reads whether it holds. There is no
issue, because nothing is owed; work owed later is a `Spine-skip`.

**A new claim is not excused by a held gap.** A claim is a sentence in a
public header that a caller can rely on and a test could show false: a value
or a bound, what is returned or refused, ownership, thread safety, an order, a
default. A signature or a constant counts too. A header change that may hold
one asks Certify, whether the object has a report or `scripts/.spine-gaps`
says it has none, and asks for the design page or the guide page an object has
never had. A held C example, figure, benchmark or sweep stays held. If the
change promises nothing new, say so:

```text
Spine-same: Certify <object>: no new claim, <why>
```

The reason has to start with `no new claim` and then say why. A line that names
the command run for a code change says nothing about the header, so it does not
answer; it may stand beside one that does. That one line answers the missing
pages too. A page that exists and was left alone keeps its own line.

One claim, the same for several objects and measured once, is certified in one
report for all of them: that a telemetry record is on its event's input sample
is one. Each object then says where:

```text
Spine-same: Certify <object>: certified in <report>, <the limit's name>
```

`<report>` is the report's directory name, and the limit's name is its claim
as section 4 of that report has it. The gate accepts the line only if the
branch changes that report, the report names the object's class or header in
backticks, the limit is there, and the limit's own text names the object: one
about another object certifies nothing here. The limit has to be new on the
branch: one `main` already had measured the object as it was. A later object
therefore brings a limit of its own to the report. It answers Certify alone:
Explore and the pages keep their own lines, and an object with no report of its
own keeps its line in `scripts/.spine-gaps`. Do not use it for a claim about
one object: that one belongs in the object's own report.

Any other claim that is new has no such line. It brings a C test seen to fail
and a limit in the report. Until that evidence is ready, leave the sentence out of
the header: a `Spine-skip` does not answer a row asked for a claim. The gate
drops what structure alone can tell is no claim (examples, `@see` paragraphs,
issue links, comments that say a field or a `static` function is internal) and
does not read English, so it cannot tell a new claim from a reworded one: the
reviewer judges the sentence. A promise made only in an example, or straight
under an `@see`, is not seen.

Explore characterizes: sweeps, trials and timings say how the object behaves.
Certify validates: a changed claim needs a C test seen to fail and a limit in
the report, as [Object Validation](validation.md) sets out. Regenerated data
alone changes the report's files, so the gate accepts it, and it is not a
certification.

Benchmarks are shown as *unchanged* and do not fail. A reflowed comment or an
`#include` is no change. A change of behavior that leaves the header as it was
asks for evidence and for no page: whether a page needs it is for the author
and the reviewer.

CI runs the merge-guarding set; the per-phase targets above are how you
find out sooner. (`make gates` reproduces that set locally, and is only for
debugging a CI red: [How We Work](../workflow.md#2-prove-it-locally-then-push).)

______________________________________________________________________

> [!WARNING]
> **Use the existing, proven tools.**
>
> Every phase below has shipped helpers for the things a harness is
> tempted to build: assertions and the epilogue (`dp_test.h`), noise
> and random bits (`dp_rng_test.h`, `awgn`), stimulus (`dp_tx_test.h`,
> `dp_dsss_test.h`, and the waveform generator itself, `wfm_synth` /
> `wfm_compose`), verdicts (`dp_sym_test.h`, `dp_ber_test.h`,
> `BerMeter`), the receiver instrument (`dp_rx_test.h`), the state round
> trip (`dp_state_test.h`), and the bench scaffold (`dp_bench.h`). **A
> harness renders nothing and asserts through `dp_test.h`.** The full
> table, by phase, is
> [What each place already gives you](#what-each-place-already-gives-you);
> read it before the first line of any test, validator or bench.

<a id="no-full-validation-or-characterization-in-ci"></a>

> [!CAUTION]
> **NO FULL VALIDATION OR CHARACTERIZATION IN CI.**
>
> A full sweep and a characterization are **one-time** work: you run them
> when the algorithm is created, and again when it is refreshed. They do
> not belong on a push.
>
> Their output is not a gate — it is the **design input for one**. Read the
> envelope the sweep measured, find the point that would move first if the
> algorithm regressed, and write a **fast** test that pins *that*. A
> hundred Monte-Carlo trials establishing a threshold is a finding; the
> gate is one seeded case a few milliseconds long asserting the threshold
> still holds.
>
> A count from a seeded case is asserted exactly only when it depends on
> the inputs alone, as a recorded corpus's does
> ([#3838](https://github.com/doppler-dsp/doppler/issues/3838)); one that
> passes through float arithmetic can move with the architecture
> ([#3847](https://github.com/doppler-dsp/doppler/issues/3847)) and is
> asserted against an interval.
>
> Phases 7 and 8 name the two homes that keep this true —
> `make validate-c` and `make characterize` are run **on purpose**, by a
> person, never by a job — and the `--check` subset is what CI sees.
>
> **Why this is a `danger` and not a preference.** It has gone wrong twice,
> in both directions:
>
> - the 34 `sweep` validators were **94.3%** of the instrumented ctest CPU
>     (4615.7 s of 4893.6 s) and one of them alone was 1261.7 s of a 1266.0 s
>     leg, so no amount of `-j` helped; excluding them cost **nine lines of
>     29738** in the coverage report ([#1292](https://github.com/doppler-dsp/doppler/issues/1292));
> - and the same work then came back through the other door, because the
>     per-module limits tests re-run each validator's `build(write=False)`
>     from Python — **28 minutes** of a 42-minute coverage job, the single
>     longest pole in the whole of CI
>     ([#1370](https://github.com/doppler-dsp/doppler/issues/1370)).
>
> If a limit is worth gating, it is worth a fast test that names it. If it
> can only be shown by a sweep, it is a **finding for the report**, not a
> gate — say so in the report and move on.

## Who each page is for

A feature is finished when a user can **find it, follow it and try it**.
Five kinds of page carry it, and only one of them is ours:

| page    | answers               | lives in                                              | read by                 |
| ------- | --------------------- | ----------------------------------------------------- | ----------------------- |
| guide   | "how do I use it?"    | `docs/guide/`                                         | users                   |
| gallery | "show me it working"  | `docs/gallery/`, its figure drawn by a tested example | users                   |
| example | "let me try it"       | `src/doppler/examples/` and `native/examples/`        | users                   |
| API     | "look it up"          | the generated reference, from the header's Doxygen    | users                   |
| design  | "why is it this way?" | `docs/design/`                                        | us; power users welcome |

**A design page is not a user doc.** It records why the object is what it
is, the use cases it was shaped by and the decisions behind it, and a power
user who wants to dig in is welcome there. A user meets the feature through
the other four. Phase 9 owes all four for every public class; a design page
satisfies none of them.

This is a rule because the opposite happened: #2683's `DelayDoppler`
shipped with two design pages, two examples and an API entry, and
no guide or gallery page. The design pages counted as its guide, and the
owner had to use site search to find it.

## Start with why

Before any code, write `docs/design/<algo>.md`. It is for us: the record of
why, which the user story in phase 9 draws on but never replaces.

- **the use cases** — who calls this, with what, and what they do with the
    answer;
- **the design goals, and the unknowns** — say plainly which numbers you do
    not know yet. The unknowns are what the characterization later measures,
    and writing them down first is what stops a sweep being designed to
    confirm a decision already made;
- **a Python prototype to de-risk** — throwaway, in a scratch directory, to
    find out whether the idea works at all. It is not the implementation and
    it is not committed; see [Repository Map](repository-map.md) for why the
    algorithm lands in C exactly once;
- **a sketch of the implementation plan** — the object's shape, its state,
    and which existing primitive it composes rather than re-implements;
- **the general object, and the application as its configuration** — name
    the widest thing this is an instance of (a modulator, a correlator, a
    loop filter) and build that. The application's numbers (a standard's
    lengths, rates, polynomials, tables) are what a caller passes or a
    preset supplies, so the next application is a new configuration and
    not a new object. Where a one-off is the right call, the page says
    what the general form would cost and why it is not built.

**This phase has no gate**, and a design doc is enforced by review alone —
which is precisely why it goes first: it is the cheapest place to be wrong.
The design page is also what section 1 of the eventual validation report links
to, rather than restating.

**The design page states what *is*.** A dated record, where one is worth
keeping, goes on a companion, `docs/design/<algo>-measurements.md`, with
section numbers shared between the two so a `§12.17` cited in an issue or a
code comment is the same entry on both. It quotes numbers and the commands
that print them, never the files of a run
([Four places evidence lives](#four-places-evidence-lives)). A design page that carries its own history stops stating
anything: a reader has to replay it to find out what is true today.

It is not, however, the *only* ungated phase — phase 4's sabotage is the
other, and that one is a gap rather than a design.

______________________________________________________________________

## The phases, and what is decided in each

### 2 — Declare, and why the header is still the spec

The interface is declared in a manifest and `jm apply` scaffolds from it —
the C stub, the binding, the CMake, the stubs, the test and benchmark
skeletons. That makes the manifest the thing you edit and the generated
files the things you do not.

It does **not** make the manifest the specification. **The C header is the
SSOT**: it is where the contract is written in prose a caller reads, and it
is what the certification later audits claim by claim. The manifest declares
a shape; the header states what the object promises.

### 3 — Implement, C first

One algorithm, one implementation, in C. Wrappers are glue and never
re-implement logic — and that rule holds *inside* C too: two modules must not
grow private copies of the same primitive.

**New logic goes where the next object can use it.** Ask whose question it
is. "Has the timing rate settled?" is the timing loop's, "how often is this
estimate wrong?" is the estimator's, "how long until the next lock look?" is
the detector's; the receiver that needed them first only asks. A receiver
that works the answer out from the part's fields, or writes one of its
constants down again, is right until the part changes and then wrong without
a word: the receiver's own copy of the estimator's 50 dB window was one
([#4098](https://github.com/doppler-dsp/doppler/issues/4098)). Where a call
would cost speed, the shared part is a force-inlined function in its header,
as `dp_carrier_nda_block_step()` is, and `make bench-ab` shows nothing was
lost.

The header you write here is a deliverable, not a comment. Its Doxygen
becomes the Python docstring on both faces, so writing it well is cheaper
than fixing it twice — [Docstring Authoring](docstring-authoring.md) is the
home for that.

**Its `@code` blocks are tests.** A `>>>` block is the binding's example:
`jm` flows it into the `.pyi` as an `Examples` section and `make test-stubs`
executes it. A block written in C is compiled `-Werror` against
`libdoppler.a` and run by `make test-snippets` (`test_c_header_code.py`;
a fragment with no `main` is wrapped in one). Either way an example that
drifts fails a gate rather than misleading a reader quietly. Write them
against a real run — pin the expected output by running the thing, never by
reasoning about what it should print. That is phase 9's first deliverable and
it is cheapest to write here, while the behaviour is in front of you.

### 4 — Pin, and prove the pin

Write the C tests, then **break the implementation and watch each one go
red**. A test you have not seen fail is not evidence. [Object
Validation](validation.md) owns this rule and its two failure modes
(consistency tests that are blind to a shared defect; reject tests that pass
vacuously).

**A pin is proven in three layers, and a count in a PR body is none of
them.** Each answers a different way a test passes without testing, and
[Object Validation](validation.md#three-layers-that-prove-a-pin) owns the
how:

| layer                       | proves                                                  | runs                             |
| --------------------------- | ------------------------------------------------------- | -------------------------------- |
| a **negative control**      | the assertion can fail: it is red on a named wrong case | in the test, every push          |
| **refusal-branch coverage** | every refusing branch decides at least one test         | read from the coverage job's run |
| **derived mutants**         | a changed line of the library turns a test red          | on purpose, at certification     |

The first is written with the test, in the same file, and is part of the
claim: an assertion with no case it rejects is a comment. The other two are
read from a run, never from a list somebody keeps.

**The control is yours to write today; nothing yet refuses a claim without
one.** `ctest` proves a test passes, and no gate proves it can fail: the
gates for all three layers are
[gh-847](https://github.com/doppler-dsp/doppler/issues/847). The cost of
their absence is measured. Six tests in an already-certified object passed
against a receiver whose carrier discriminator did nothing at all
([gh-843](https://github.com/doppler-dsp/doppler/issues/843)). An audit on
2026-11-17 found a ramp test whose tolerance was twice the whole excursion,
a lock threshold below the statistic's no-signal mean, three reject tests
refused for a reason other than the one they named, and a forged blob that
never reached the clause it was written for, in objects whose pull requests
reported their pins as sabotaged.

**A guard can pass because it never ran.** The blob test for
`rate_hypotheses` (the count is a reject key) was first written as "if the two
engines' sizes agree, expect `DP_ERR_INVALID`" -- and they never agreed, so the
assertion was skipped and the sabotage that dropped the key read **green**. It
was found only because every guard of that change was sabotaged once. Build the
case so the precondition is a `DP_REQUIRE` (here, an N = 1 engine against an
N = 2 one, which land on the same depth), never an `if` around the assertion.
A Bash chain whose hook-blocked tail takes its first half with it did the same
thing to a different edit; read the file, not the green.

**A guard can pass because the sabotage does not reach it.** The capture test
for the engine's own rates ran at a noise level far under the burst, so the
engine sized itself to D = 1 and detected with or without its de-chirp; zeroing
the de-chirp phasors read **green**. Moving the noise to the design C/N0 made
the engine run deep and its rates decide the detection (57 of 60 bursts placed
against 6 of 60 without them). A sabotage that stays green says the test is
vacuous, not that the code is safe: change the stimulus until it goes red. The
clamp test had the converse trap: at a rate of 1e30 the `size_t` cast wraps to
a small number and the unclamped code looked fine; at 1e3 it asks for hundreds
of gigabytes and dies, which is what a guard should do.

**A guard whose premise is a float overflow is build-dependent.** The NaN-pick
guard first reached a NaN statistic by feeding samples whose power overflows
`float`. In the Release build it did; in every Debug build (the sanitizers,
coverage, macOS, Windows) the constant genuinely detected, and CI went red on
one assertion. Pin the rule, not the overflow: the pick is a one-line
`static inline` in a private header (`correlator_private.h`, the `correlator_private.h`
pattern: nothing exported, nothing promised to a caller) and the test calls it
with NaN, infinity and finite values on every build.

Do this *before* the Python face exists. A test written through the binding
measures whatever the binding happens to expose, and the surfaces that matter
most are routinely the ones with no binding at all.

### 5 — Bind, by declaring it

The Python face is declared, not written. `objects/<obj>.toml` says what the
binding exposes, and `make jm-apply` renders it: the `_ext` fragment, the
`.pyi` and the `__init__.py` re-exports. Three things follow.

- **A behaviour is a manifest key, not a hand patch.** Releasing the GIL, an
    output buffer that grows on demand, a second constructor over the same
    core, the state triplet and an enum decoded to its name are each a key:
    `nogil`, `variable_output`, `[[<obj>.views]]`, `serializable`, `enum`.
    An adopted fragment carries `fragment = "generated"`, and from then on a
    hand edit turns `make drift-check` red. A behaviour `jm` cannot render yet
    is a `jm` issue, not an edit.
- **The binding has no prose of its own.** Its docstrings are the header's
    Doxygen on both faces (phase 3), so a wrong docstring is fixed in the
    header and re-rendered, and `make test-stubs` runs every `>>>` example in
    the stubs.
- **A borrowed handle is the binding's to keep alive.** A C object that
    borrows a caller's context, a telemetry context say, writes through it for
    as long as it is attached. Declaring that argument as a capsule with
    `retain = true` makes the Python object hold a reference to it for exactly
    that long, so a caller cannot free it underneath the C side.

`objects/async_dsss_receiver.toml` shows all of it in one manifest:
`set_telemetry` takes a retained `doppler.telemetry.dp_tlm` capsule and turns
a refusal into a `ValueError` (`status_return`); the `lifecycle` property
decodes the C state through `enum = "async_dsss_rx_state"`; `serializable`
generates the state triplet; and `fragment = "generated"` hands the fragment
to `jm`.

The how is [Adding a Module](adding-a-module.md) (declare, apply, the public
surface, the Python tests), [Module Layout](module-layout.md) (what each
generated file may contain) and [Docstring Authoring](docstring-authoring.md).

### 6 — Instrument

Two things every stateful object owes its callers, and both are easy to
retrofit badly and hard to retrofit late:

- **the state triplet** — `state_bytes` / `get_state` / `set_state`, so the
    object can be checkpointed and resumed. Required for anything carrying
    running state;
- **telemetry probes** — the internals a caller cannot otherwise see.

The rule worth knowing here is that a *published* diagnostic and a *useful*
one are not the same thing: an object can publish two views of its own state
that are secretly the same view. Check what a composing receiver would
actually need to debug you.

**Telemetry is a `set_telemetry (state, tlm, prefix, decim)` you write
once.** A leaf registers its probes under the caller's prefix, joining every
name through `dp_tlm_name_join()` before the first registration, and emits at
event rate (a gain update, a symbol, a code period), never more than once an
input sample, which is the bound a lossless capture is sized from.
A composition forwards the attach to each child under a dotted sub-prefix,
keeps the request so a rebuilt child is attached again, refuses the whole
attach when one name does not fit, and adds the probes only it knows. The
pattern, with the AGC as the leaf and `AsyncDsssReceiver` as the composition,
is [Telemetry: instrumenting an object](../../design/telemetry.md#instrumenting-an-object).
What to decide here:

- **Pair a decision with the statistic it thresholds.** `.locked` next to
    `.lock` lets a reader see where the rule fired without re-deriving the
    threshold; a lifecycle state next to the loops says which stage a symptom
    belongs to.
- **Say the units and the cadence in the header, probe by probe.** A probe
    in cycles a sample is read as Hz unless the header says otherwise, and a
    probe reported once a call reads as one a symbol unless the header says
    which.
- **Pin the list.** Every name the attach registers belongs in the header's
    `set_telemetry()` doc, and a C test that walks the registry against that
    list keeps the two together (`_test_tlm_names_documented` in
    `test_async_dsss_receiver_core.c`). No repository-wide gate does this yet
    ([#2478](https://github.com/doppler-dsp/doppler/issues/2478)).

The consumer's side, a capture read back into rows and drawn with
`scripts/plot_capture.py`, is the
[lifecycle gallery page](../../gallery/async-dsss-receiver-lifecycle.md) and
[the Python telemetry API](../../guide/telemetry.md).

**A create-time count that changes what a surface means is a reject key, and
a constructor argument.** `rate_hypotheses` (the burst engine's Doppler-rate
search, [burst-capture §11.5](../../design/burst-capture.md)) sizes the grid and
decides which surface a blob describes, so the blob carries it and refuses a
blob with another (acq state v6). `rate_hypotheses = 0` asks the engine to
choose it: the fewest hypotheses whose residual no longer limits the depth the
sizer would pick (burst-capture §11.5). What is stored and compared is the
CHOSEN count, read back through the same property, so a blob still names
exactly one grid; the choice is made once, at create, from the sizer's own
functions, never restated. It is an argument and not a setter on purpose: a
setter is a mutator the
[#2022 gate](../../design/state-serialization.md) probes, a view with no row in
the serialization matrix cannot be probed, and a
mid-stream re-size has to reset everything the engine composes.

**A new running field is a blob version bump**, and the field you forgot to
pack is found by the mid-stream split test, not by the round trip: a split
that resumes from `get_state` / `set_state` and must match the unsplit run
bit-for-bit fails the moment a field that shapes the output is missing from
the blob. `acq`'s raw block was found that way (`test_correlator_search.c`); the
round trip alone would have restored everything it packed and said nothing
about what it did not.

### 7 — Explore, before you certify

This is the phase the word "characterization" names, and it is where a
one-time thorough sweep belongs: the whole envelope, enough trials to be
statistically meaningful, minutes of runtime. It answers *how does this
behave*, which is a different question from *what may a caller rely on*.

Two homes, and which one depends on the language of the answer:

- `native/validation/<obj>_*.c` when the surface is C-only — an inlined
    discriminator, a static helper, anything with no binding. Run in full by
    `make validate-c`, and by `ctest` as a fast regression subset.
- `src/doppler/<module>/tests/characterization/<subject>/` when it is a long
    Monte-Carlo sweep over an object that *does* have a binding. Run by
    `make characterize` and by nothing else, deliberately.

A probability the caller will rely on -- a Pd, a Pfa -- is reported **with its
interval**, not as a point, and the sweep's rows include the worst case rather
than only the average. The exemplar is `native/validation/acq_rate_pd.c`: Wilson
95% on every row, a rate placed exactly between two hypotheses next to one drawn
uniformly, a noise-only Pfa row per configuration, and the **same assertions in
`--check` and in the full sweep** (a sweep that asserts nothing fails
`make validate`, [#1566](https://github.com/doppler-dsp/doppler/issues/1566)).
Where an effect is smaller than the interval -- two refinements worth 0.02 of Pd
against a +-0.04 interval -- the trials are seeded, so the effect is measured
**paired**, by ablating it on the identical trials. Then look for the
scenario where it decides the outcome, and guard that deterministically: the
two refinements are held in `test_burst_capture_core.c` by cases a search of
4,536 scenarios under each ablation found, where removing either names the
wrong repetition ([#2219](https://github.com/doppler-dsp/doppler/issues/2219)).
Only when no such scenario exists is the seeded point estimate pinned, as a
regression pin, not a significance test, and the validator says which it is.
A seeded pin can also stay beside exact guards as a broad backstop: the
validator's one now watches for any regression of 0.015-0.04 that its
intervals cannot see, not only the two the tests hold.

Two more habits the same validator shows. **Run the claim on a second
signal**: the compensation was measured on a Zadoff-Chu preamble, but the
downstream preamble is a repeated chirp, so a row swaps the preamble for the
generator's `chirp` (one period of `wfm_synth`, never a hand-written phase) and
asserts the same things -- the capped depth loses, the compensated one beats it
outside the intervals, Pfa is not above the target. **Gate what the contract
claims and print the rest**: the reported rate is right only from a block
wholly inside the preamble and well above the design point, so the +23 dB rows
are asserted (95% of at least 40 such hits) and the design-point rows, which
read 30% to 66%, are printed and not claimed. A row that measures the contract
beats a prose caveat that nothing runs.

**When a run surprises you, look before you count.** An event nothing
explains -- a late lock, one trial far from the rest, a rate that moved -- gets
an instrumented run as its first step, not more statistics on the records that
already exist. Summary rows say when a thing happened; only the probes say
which stage was waiting. The order:

1. **Reproduce it.** Pick one case from the tail and confirm the run prints
    the recorded numbers before reading anything else.
1. **Capture everything.** Attach telemetry and file every record with
    `dp_tlm_capture`; plot every probe on one time axis with
    `scripts/plot_capture.py`, each lock statistic against the threshold read
    from the object's own getter, and the signal's known events marked on the
    axis. A panel left out because it looked dull is the one that was needed.
1. **Add a probe only where the plots leave a gap**, by
    [phase 6](#6-instrument), and say which gap it closes.
1. **Stop.** When the look explains the event, write what was measured and
    what is inferred, and turn the open question into a measurement an issue
    can close on. When a reasonable effort does not explain it and the event
    is rare, file it as a non-blocking issue with the plots' reading, and
    move on. An investigation with no closing condition is not diligence.

One look is of one draw: it says which stage to measure, and it is not itself
the measurement. The 4 dB late syncs of
[#3591](https://github.com/doppler-dsp/doppler/issues/3591) were read as loop
pull-in from their summary rows; one 5 s capture showed the loops locking
0.05 s after they started, and the search under its gate for the 1.78 s before
that.

"Deliberately" is the whole point of both rows: neither runs on a push. What
CI gets from this phase is the `--check` subset and the fast tests you write
*from* what the sweep measured — see
[NO FULL VALIDATION OR CHARACTERIZATION IN CI](#no-full-validation-or-characterization-in-ci)
before you wire anything here into a job.

### 8 — Certify

Now, and only now, the evidence a caller is handed: header claims enumerated,
mapped onto the C tests, then measured, reviewed and asserted.
[Object Validation](validation.md) owns the whole of it, including the
report's five sections, the executive summary that opens it, and the two
gates.

The order matters and is not negotiable — header, then C tests, then the
Python report. Going the other way produces evidence in the wrong language
for the gate, and has cost a rewrite before.

**An algorithm with no Python face is still certified, and does not grow a
binding to become so.** `conv` was the first: a binding built only to be
measured is one nobody calls, and the campaign would then be certifying an
artifact of its own process. The substitution is one line long — a C harness
under `native/validation/` measures and emits, and a validator under
`src/doppler/tests/validation/<obj>/` renders and asserts through the same
`Report` — so the report format, both gates and the five sections are
unchanged. [Object Validation](validation.md#certifying-a-component-with-no-binding)
has the table.

**The report's harness call is the C harness's regression subset** — the
`--check --emit` run that `ctest` also makes — and that one run is what the
limits gate, the staleness gate and `results.md` all see, so the evidence and
the gate cannot disagree. The population sweep is `make validate-c`'s and
the record page's, refreshed on purpose. This is a cost decision, measured:
20 s of ten emitters was 3.3 min on twenty cores, against CI Python jobs of
4–7 min each; a validator runs twice on every push.

> [!WARNING]
> **A limits test must be fast, and that is a design constraint.**
>
> "A validator runs twice on every push" is the budget that sentence is
> spending — so what runs there is the **subset**, never the sweep. The
> per-module `test_validation_limits.py` calls each object's
> `build(write=False)`, which executes every measurement that run records:
> keep those measurements at the `--check` scale, or the limits test
> becomes the sweep wearing a gate's name. It already did —
> [#1370](https://github.com/doppler-dsp/doppler/issues/1370) is 28 minutes
> of a 42-minute job, entered exactly this way, after
> [#1292](https://github.com/doppler-dsp/doppler/issues/1292) had removed
> the same cost from the C side.
>
> Certify with the full envelope. **Gate on the point it identified.**

### 9 — The user story, and carry it back

A finding that reaches only the report reaches nobody, and an object nobody
can find is an object nobody uses. This phase is where the feature becomes
something a user can **find, follow and try** — the four user pages of
[Who each page is for](#who-each-page-is-for) — plus the benchmark that
backs its speed claims. Every row is owed for **every public class**:

| you owe                                  | it lives in                                             | kept true by                                         |
| ---------------------------------------- | ------------------------------------------------------- | ---------------------------------------------------- |
| an **API entry** a caller can work from  | the header's Doxygen, rendered in the Python reference  | `check_surface.py`, `make test-stubs`                |
| a **section in a guide**                 | `docs/guide/`                                           | `make user-docs-check`, `make test-snippets`         |
| a **runnable example**, C **and** Python | `src/doppler/examples/`, `native/examples/`             | `make user-docs-check`, `make test-examples-python`  |
| a **gallery decision**, in writing       | `GALLERY_SCRIPTS`, or `src/doppler/examples/.no-figure` | `make user-docs-check`, `make gallery-scripts-check` |
| a **benchmark**, C **and** Python        | `native/benchmarks/`, `src/doppler/<mod>/benchmarks/`   | `make bench`, `make bench-compare`                   |

`make user-docs-check` enumerates the public classes from each package's
`__all__`, so a new class is held to this the moment it exists. Gaps that
predate the rule are listed in `docs/.user-docs-exempt`, which only shrinks.

**An API entry a caller can work from.** The class renders in the generated
Python reference by being in its package's `__all__` (`check_surface.py`
holds that), and its docstrings, written once in the header, answer what a caller has to know without reading the C: the
[caller checklist](docstring-authoring.md#caller-checklist) (array axes,
shapes, ownership, the state a call touches, and its refusals in the face's
own words). [Docstring Authoring](docstring-authoring.md) owns how; each
`@code` block is a test, and is the first example a user copies.

**A section in a guide, always.** A guide is where a user learns to *use* the
class: what it is for, the one call that does the job, and the decisions a
caller has to make (which mode, which grid, how to set a threshold). The only
judgement is whether the class gets a page of its own or a section in its
module's guide. A **composition** of objects earns a page on findability
alone: a caller who wants to track a population of emitters does not know to
look for a pool whose docstring is split across the objects it composes. A
guide includes tested code rather than retyping it — a `--8<--` region of the
example — and links the API entry and the gallery page.

**A gallery decision, in writing.** A gallery page shows the feature working,
with a figure that shows something a number cannot, drawn by the example
itself. Every example is either in `GALLERY_SCRIPTS` (its figure committed,
its page under `docs/gallery/`) or named in `src/doppler/examples/.no-figure`
with the reason it has nothing to draw. Skipping the page is allowed; doing
so silently is not.

**Check it as a user, on the built site.** Before landing, open the built
docs cold: reach the class from the nav or the API page in two clicks,
follow its guide section, and run its example. "It is obvious from the code"
has never once been true for the person reading it six months later.

**A benchmark is a claim, and an unmeasured claim is a guess.** `jm apply`
scaffolds both files for you, so the deliverable is filling them in, not
creating them. Doing it now is also the only cheap moment: a number nobody
took before the algorithm was tuned cannot be recovered afterwards.

**Both examples are DISCOVERED, and both are owed.** `src/doppler/examples/*.py`
is globbed and `native/examples/*.c` is too, so a new example is gated the
moment it exists; opting one out costs an entry in `.examples-skip` or
`C_EXAMPLE_SKIPS` with a **mandatory reason**, and an entry naming a deleted
script fails a meta-test. The C side used to iterate a hand-written list
instead, which left four of thirteen programs compiling, shipping and
executed by nothing ([gh-863](https://github.com/doppler-dsp/doppler/issues/863),
since fixed) — so discovery is not a convenience here, it is what makes
forgetting survivable.

**C *and* Python, not either.** This asked for one of the two until 2026-08-26,
and one is not enough: the two faces fail differently. A C example is where a
caller sees the lifecycle it must actually manage — create, feed, drain,
destroy, and who owns the buffer — none of which the Python binding exposes
because it does that work for you. A Python example is where the *result* is
legible: a plot, an assertion against a reference, a number a reader can
check. An object with only the C one ships an algorithm nobody can see the
output of; with only the Python one it ships an API nobody can call from C
without reading the header and guessing.

Then carry the findings back. Whatever the certification established — a new
limit, a corrected rule, a number a caller has to choose by — goes into the C
test and into one of the artifacts above, because those are the two things
that keep it true and put it in front of someone.

### 10 — Land it

A user story that nobody links to is still unfindable. The nav finds a new
guide or gallery page by itself: each section directory's `.nav.yml` ends in
a glob, so there is no list to add it to. The landing PR gives the page its
one-line `description:` front matter and links it from the pages a reader
arrives through. The changelog entry links the guide, not the design page:
it is the first place a user hears of the feature.

The CHANGELOG entry lands with the change, not at release time, and it is a
**fragment**, `changelog.d/<section>/<slug>.md` — one file per entry, so two
PRs never touch the same line ([Release](../release.md) owns the format and
the assembly). A commit must also say what it closes, `Closes #N`, or say
that it closes nothing, `No-issue:`; `make issue-link-check` refuses the
silence between the two, because silence is how fixed work stays open in the
backlog. It reads only the branch's OWN commits: one that is a base commit
under a new hash (the same author, date and subject), which is what an
`--amend` after a hook-blocked commit produces, fails outright rather than
lending the branch that commit's declaration. Anything found and deliberately not fixed gets **filed as an issue
before the PR merges**, never explained in a docstring — a carve-out written
into a comment is invisible to everyone who did not already know to look for
it.

______________________________________________________________________

## Four places evidence lives

The single most confusing thing about this repo for a newcomer, and it is
worth memorising:

| where                                  | answers                             | scope                    | run by                                              |
| -------------------------------------- | ----------------------------------- | ------------------------ | --------------------------------------------------- |
| `native/tests/<obj>/test_<obj>_core.c` | does this claim still hold?         | one assertion per claim  | `ctest`, every push                                 |
| `native/validation/<obj>_*.c`          | how does the C-only surface behave? | full sweep, C-only reach | `make validate-c`; `ctest` runs a subset            |
| `tests/validation/<obj>/`              | what may a caller rely on?          | the certified envelope   | `make validate-check` + the limits test, every push |
| `tests/characterization/<subj>/`       | how does it behave everywhere?      | minutes of Monte Carlo   | `make characterize`, deliberately                   |

The split between rows three and four is a cost decision: a validator runs
twice on every push, so a sweep that needs minutes to say anything taxes
every push for an answer nobody asked for on that push.

**Evidence is a command that runs, not a folder of one run's output.** It is
a committed command, its seeds, and a claim it can turn red. A page quotes
the number, the command and the commit. Raw rows, shards, captures and logs
stay in `build/`: a folder named for a commit says what one build printed
once, and nothing goes red when the library stops printing it.

`make evidence-check` holds every `*-measurements/` folder under `docs/` to
this. A new file there is refused unless a script in its own folder names it,
and the Makefile runs that script both ways: `<script> measure`, which takes
the data again, and `<script> --check` in `DOCS_CHECK_PRE_CMDS`, which
`make lint` runs. The files that were there before the rule are listed in
`scripts/.measurement-files`, which only shrinks
([#4112](https://github.com/doppler-dsp/doppler/issues/4112)).

## What each place already gives you

The family of shared helpers exists so that no harness renders its own
waveform, rolls its own noise, or invents its own assertion — and it is
easy to miss, because each member lives beside the tests that use it
rather than on a page. A measurement built on a private copy of any of
these is not wrong at first; it is wrong the day the shipped one is fixed
and the copy is not
([`native/tests/README.md`](https://github.com/doppler-dsp/doppler/blob/main/native/tests/README.md)
is the family's own page and the authority on the C side). The table is
by phase: reach for the row before writing a line of the thing it names.

| phase                 | you need                                                                                                                                      | it already exists as                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  |
| --------------------- | --------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 3–4, C tests          | assertions, counters, the pass/fail epilogue                                                                                                  | `dp_test.h` — `DP_CHECK`, `DP_CHECK_NEAR`, `DP_REQUIRE`, `DP_TEST_END` (fails a test that asserted nothing)                                                                                                                                                                                                                                                                                                                                                                                                                           |
|                       | random bits and Gaussian noise                                                                                                                | `dp_rng_test.h` — the one generator, the one Box-Muller; never a private `cgauss`                                                                                                                                                                                                                                                                                                                                                                                                                                                     |
|                       | a shaped symbol stream (RRC/RC/NRZ, real-valued sps, carrier, timing offset)                                                                  | `dp_tx_test.h` — `dp_tx_cfg_t`, `dp_tx_make`                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          |
|                       | a code-spread BPSK capture, fixed Doppler or a ramp                                                                                           | `dp_dsss_test.h` — `dp_dsss_capture`, `dp_dsss_ramp_capture`                                                                                                                                                                                                                                                                                                                                                                                                                                                                          |
|                       | a framed stimulus                                                                                                                             | `dp_frame_test.h` — the named frame set, one description each                                                                                                                                                                                                                                                                                                                                                                                                                                                                         |
|                       | an RRC-BPSK-on-carrier fixture and its EVM                                                                                                    | `dp_mf_test.h`                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
|                       | "is this a real lock" without truth data                                                                                                      | `dp_sym_test.h` — `dp_test_evm_db_hard`, `dp_test_m2m4_snr_db`                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
|                       | an error rate with alignment, settling and a confidence interval                                                                              | `dp_ber_test.h` — the instrument; a hand `min` over lags is a genie                                                                                                                                                                                                                                                                                                                                                                                                                                                                   |
|                       | a whole receiver measured at an operating point                                                                                               | `dp_rx_test.h` + an adapter — [Measuring a Receiver](measuring-a-receiver.md), not a new harness                                                                                                                                                                                                                                                                                                                                                                                                                                      |
|                       | the state round trip and the clobbered-blob reject                                                                                            | `dp_state_test.h` — `DP_STATE_ROUNDTRIP_TEST`                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         |
| 3–4, 7, any C         | **a waveform**: tone, PN, BPSK/QPSK, chirp, a bit pattern, a DSSS burst or a continuous asynchronous DSSS stream with data                    | `wfm_synth` (`dp_wfm_synth_create` + `set_dsss_cont` / `set_dsss` / `set_bits` / `set_symbols`), the generator wfmgen itself renders with; `dp_wfm_synth_noise_steps` for the noise a gap carries                                                                                                                                                                                                                                                                                                                                     |
|                       | a scene: sources summed, segments in time, ranged fields, repeats, Doppler per source                                                         | `wfm_compose` (`dp_wfm_compose_create` / `_from_json`) — but it rebuilds a source at a segment boundary, so a fade of a *continuing* emitter is a scalar on one synth's stream, not a segment                                                                                                                                                                                                                                                                                                                                         |
|                       | a swept carrier: a chirp about a stated center, no time-base dilation                                                                         | `wfm_synth` `dp_wfm_synth_prod` (Python `doppler.wfm.rotate`, a chirp about a stated `center`); C tests use `dp_swept_test.h` — `dp_swept_rotate`                                                                                                                                                                                                                                                                                                                                                                                     |
|                       | noise at a stated SNR or C/N0                                                                                                                 | `awgn` with `dp_awgn_amplitude_for_snr` (the one answer to "per rail or total"), `dp_wfm_snr_over_fs` for the mode conversion                                                                                                                                                                                                                                                                                                                                                                                                         |
|                       | Doppler as physics: time-base dilation plus carrier, one parameter                                                                            | `doppler_channel` — not a frequency offset                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            |
|                       | a spreading code                                                                                                                              | `gold` (CCSDS #365 is the header's example), `pn`                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     |
| 7, validation harness | a probability with a confidence interval, the worst case beside the average, Pfa from noise only, the same claim on a repeated-chirp preamble | `native/validation/acq_rate_pd.c` -- the interval is `dp_wilson()` in `dp_stats_test.h`, hoisted when `async_dsss_near_far.c` became its second user ([#2219](https://github.com/doppler-dsp/doppler/issues/2219)); its chirp preamble is rendered by `wfm_synth`, not by hand                                                                                                                                                                                                                                                        |
| 5, benches            | timing, min over rounds, the settle once per process, the JSON                                                                                | `jm_bench.h` + `dp_bench.h`; interleave configurations — [Benchmarking](benchmarking.md)                                                                                                                                                                                                                                                                                                                                                                                                                                              |
| 7, validation harness | everything in the C-test rows, plus a `--check` spot check registered in CTest                                                                | the exemplar is `native/validation/lockdet_verify.c`: a probability measured with the shipped `awgn`, because a private sigma moves a rate without failing anything                                                                                                                                                                                                                                                                                                                                                                   |
|                       | a lifecycle soak: a population arriving and leaving over minutes, the heap watched, the cost budgeted                                         | [the old pool's soak](https://github.com/doppler-dsp/doppler/blob/35d8049a2/native/validation/async_dsss_pool_soak.c), deleted with the pool, was the shape: `--check` (the regression subset), `--emit` (CSV for the report), `--duration`, `--budget`. Two heap lessons it paid for: presize the harness's own records before the baseline is taken, or their doublings read as the object growing; and glibc's tcache counts as in use, so the process re-execs with `glibc.malloc.tcache_count=0` before the count means anything |
| 8, Python report      | the report, its five sections, the limits and the staleness gate                                                                              | `src/doppler/tests/_validation_common.py` — `Report`; [Object Validation](validation.md)                                                                                                                                                                                                                                                                                                                                                                                                                                              |
|                       | an error rate through the binding                                                                                                             | `doppler.ber.BerMeter` / `FrameMeter` — they can refuse (`align_ok`, slips); a hand SER cannot                                                                                                                                                                                                                                                                                                                                                                                                                                        |
|                       | a waveform through the binding                                                                                                                | `doppler.wfm` — `Synth`, `compose`, `Gold`, `PN`, `SampleClock`, `wfm_awgn_amplitude`                                                                                                                                                                                                                                                                                                                                                                                                                                                 |
|                       | detection sizing: thresholds, dwell, Pd, verify counts                                                                                        | `doppler.detection` — `det_threshold*`, `det_pd*`, `det_n_noncoh`, `det_verify_count`                                                                                                                                                                                                                                                                                                                                                                                                                                                 |
| 7, characterization   | a long Monte-Carlo with a fast twin                                                                                                           | `src/doppler/dsss/tests/characterization/` — copy a subject's shape; `make characterization-check` fails one without a `__main__` or a twin                                                                                                                                                                                                                                                                                                                                                                                           |

Two rules the table implies, stated so they are not inferred:

- **A harness renders nothing.** If the signal under test is a waveform
    this library can generate, the harness calls the generator. The first
    pass of the continuous async-DSSS validators
    ([`async-dsss-receiver-measurements.md`](../../design/async-dsss-receiver-measurements.md)
    §12)
    built its emitter from chips by hand and derived its own noise sigma;
    the shipped path gave the same numbers to within trial spread, and the
    hand-rolled one was deleted — not because it was wrong that day, but
    because nothing would have told anyone when it became wrong.
- **A harness asserts through `dp_test.h`.** `DP_CHECK` counts, reports
    with file and line, and `DP_TEST_END` refuses a run that checked
    nothing. A `printf("FAIL ...")` and a return code do neither.

______________________________________________________________________

## One word, three meanings

**"Characterize" means three different things in this repository**, and
nothing until now said so:

1. *classify the algorithm's I/O shape* — can one sample be processed
    independently with small fixed state? — which is what picks the `jm`
    preset ([Adding a Module](adding-a-module.md), its step 0);
1. *phase 1 of a validation report* — measure behaviour, tables and plots,
    no verdicts ([Object Validation](validation.md));
1. *the long-sweep category* — `tests/characterization/`, `make  characterize`, phase 7 above.

Sense 1 is unrelated to the other two and merely shares a name. When writing,
prefer "classify the object's shape" for the first and reserve
"characterization" for senses 2 and 3.

______________________________________________________________________

## What this page does not own

Nothing on this list is described here, and adding a description of one to
this page is the failure mode to watch for:

- how to run `jm`, what the manifest keys mean, what `jm apply` regenerates —
    [Adding a Module](adding-a-module.md)
- where files go and what `.pyi` / `__init__.py` may contain —
    [Module Layout](module-layout.md)
- how to write the header Doxygen so the docstrings come out right —
    [Docstring Authoring](docstring-authoring.md)
- how errors cross the C ABI — [Error Convention](error-convention.md)
- what is generated under `docs/` and what is hand-owned —
    [Docs Conventions](docs-conventions.md)
- how snippets and examples are discovered and tested —
    [Doc Examples](doc-examples.md)
- how to benchmark, and how to compare two snapshots honestly —
    [Benchmarking](benchmarking.md)
- which objects are certified today — [Validation Log](validation-log.md)
