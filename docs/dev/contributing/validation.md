---
description: "How an object is certified: header claims → C tests proven by sabotage → the generated evidence report and its two gates"
---

# Object Validation

Every object doppler certifies carries its own **evidence**: measurements
taken from the shipped C through its shipped binding, a review that judges
them, and a set of limits a caller may rely on. This page is the process.
Follow it rather than reconstructing it from the last object that went
through.

## Why the evidence layer exists

The campaign started because a report's "Limits" section ended with the
sentence *"Claims a caller may rely on. A failure here is a regression, not
a new finding"* — and nothing executed it. The tree lived at
`src/doppler/tests/validation/`, no make target reached it, no CI job named
it, and `pytest --collect-only` found zero tests inside it. Forty-four
claims across the first two objects were asserted by nobody, and two
regressions went straight through them in one afternoon.

So the rule that shapes everything below: **a claim nothing runs is prose.**
When you add a phase, ask which gate executes it. If the answer is "none",
it is documentation, and it belongs in `docs/design/` where nobody will
mistake it for a guarantee.

## The order is not negotiable

1. **The C header is the SSOT.** Read `native/inc/doppler/<obj>/<obj>_core.h`
    first and enumerate every claim its prose makes.
1. **Map each claim onto `native/tests/<obj>/test_<obj>_core.c`** — pinned,
    pinned only at literals, or absent. The uncovered rows dictate the C
    tests to write. Write them, and **prove each by sabotage** before
    trusting it.
1. **Only then** build the Python validation folder, which characterises,
    plots and asserts.

This was learned rather than designed. **NCO and LO were the first two
objects**, and NCO went Python-first: its header claims were discovered
empirically from outside, which produced evidence in the wrong language for
the gate and cost a rewrite. The question that corrected it — *"did we
start with `nco_core.h` as SSOT, then update/write C tests?"* — is the one
to ask yourself at the start of each object.

The reason is not tidiness. An object's most important surface is often the
one the binding does not expose: resamp's control accumulator,
`dp_resamp_get_ctrl_acc`, is *the* diagnostic for a closed timing loop and has
no Python binding at all. A Python-first audit measures whatever the
binding happens to reach and reports a clean bill of health for the surface
that matters least.

## Step 1 — the claim inventory

Read the header and write down every prose claim, then grep the C test for
it. Three outcomes, and the middle one is the trap:

| verdict                     | meaning                                                                                   |
| --------------------------- | ----------------------------------------------------------------------------------------- |
| **pinned**                  | an assertion genuinely tests the claim                                                    |
| **pinned only at literals** | the test's *comment* claims more than its assertion does — prose wearing a test's clothes |
| **absent**                  | zero mentions                                                                             |

resamp's inventory is the worked example: 16 public entry points against a
593-line test, of which three had **zero** mentions
(`dp_resamp_get_ctrl_acc`, `dp_resamp_dc_gain`, `dp_resamp_destroy(NULL)`) and two
more were literals-only — `set_rate`'s comment promised "preserves phase"
while asserting only that `get_rate()` read back, and `reset`'s promised
"zeroes phase/delay" while asserting only that the rate survived. A reset
that zeroed nothing at all passed that test.

## Step 2 — the C tests, and the sabotage

Write a test for every uncovered claim, then **break the code and watch it
go red**. A test you have not seen fail is not evidence.

Two failure modes to design against:

**Measure against an external truth, not against the other entry point.**
A consistency test (path A equals path B) is structurally blind to any
defect the two paths share. resamp's `eq_ctrl_push` compared the block and
push control paths, swept the deviation across unity on every run, and
passed for the entire period the control accumulator was running the
decimator's recurrence on the interpolator's structure. Prefer truths that
need no timing convention: a resampled pure tone is still a pure tone; the
output count is the integral of the rate regardless of the filter; a
polyphase arm can be *read off the output* by giving arm `p` the single tap
`p + 1`.

**A reject test can pass vacuously.** Assert the precondition too. resamp's
§12 asserts that `mu` stays bit-exactly `0.0` at an exact rate — which an
accessor hard-wired to `0.0` also satisfies. The sabotage that took §10,
§11 and §12's slewing case red left the steady case **green**, and it now
carries its own precondition: steer the same rate off-exact and require
`mu` to move. Same shape as `reset` — a reset test proves nothing if the
state was already zero when it ran.

### Three layers that prove a pin

"Sabotaged, and it went red" written in a commit message or a PR body is a
record that somebody did it once. It cannot be re-run, it does not say
which assertion fired, and it goes stale with the next edit. A pin is
proven by three things a reader can run or read, each derived from the tree
and none kept as a list.

**1. A negative control, in the test.** Beside each assertion, the same
assertion is evaluated on a named wrong case and required to fail. The
wrong case is the nearest thing to the right one that the claim excludes:

| the claim                                 | its control                                                  |
| ----------------------------------------- | ------------------------------------------------------------ |
| a loop follows a ramp within a stated lag | a loop that does not step: the same bound must be violated   |
| a lock declares on signal                 | noise alone at the same settings: it must not declare        |
| a call refuses a bad argument             | the same call with that one argument made good: it must pass |
| a forged blob is refused                  | the same blob with that one field restored: it must restore  |
| two paths agree                           | one path given a known wrong input: they must disagree       |

The control is what turns the two failure modes above into something the
test itself reports. A tolerance wider than the whole effect, a threshold
under the no-signal mean, and a refusal that fires for a different argument
all pass their assertion and fail their control. It runs on every push,
costs one more call, and needs nothing but `DP_CHECK` on the negated
condition. A minimal pair is the rule for refusals: one argument differs
between the refused call and the accepted one, so the refusal is that
argument's.

**2. Refusal-branch coverage, from the coverage run.** A control proves an
assertion can fail. It does not prove that the clause it names is the one
that decided: a forge refused by an earlier clause passes its test and
leaves the later clause untested, and a clause no input reaches cannot be
tested at all. Every branch that returns a refusal must be the deciding
branch of at least one test, and the coverage job's branch data already
says which are. A refusing branch no test takes is either a missing forge
or dead code, and the answer to dead code is to delete it.

**3. Derived mutants, at certification.** The first two layers work from
the test's side. The last works from the library's: change a line (zero a
gain, flip a comparison, skip an update) and require a test to go red. The
mutants are generated from the source by a tool, never written by hand, so
there is no list to keep. It is a one-time run in the sense of
[the spine's rule on sweeps](adding-algorithms.md#no-full-validation-or-characterization-in-ci):
taken when the object is certified and again when it is refreshed, with the
kill count and the commit in the report. A mutant that survives is killed
by a new test or listed in the report as equivalent, with the reason.

**What exists.** Layer 1 is a practice with no gate: nothing refuses a
claim that has no control, and the report's claim table is written by hand.
Layers 2 and 3 are not built.
[gh-847](https://github.com/doppler-dsp/doppler/issues/847) carries all
three: a claim scope in `dp_test.h` whose run emits one line a claim with
its checks and controls, from which the claim table is generated and a
claim with no control is refused; a reading of the coverage job's branch
data for refusing branches; and the mutation run, on an existing tool if
one fits this build. Until then the control is written by the author and
checked in review, and the report's claim table names each claim's control.

## Step 3 — the validation folder

Each certified object owns a folder beside its **module's** tests — the
module, not the object, so `nco` and `lo` are siblings under `source`:

```text
src/doppler/<module>/tests/validation/<object>/
    validate.py     the runner: characterise -> review -> limits
    results.md      the authoritative report, GENERATED, never hand-edited
    *.png           plots it embeds
    data/*.csv      raw sweeps, so any number can be re-derived
```

Shared machinery lives in `src/doppler/tests/`:

- `_validation_common.py` — the `Report` class and the `--check` CLI, so
    the format cannot drift between objects
- `loop_reference.py` — the closed-loop reference every steered object is
    measured against, with the detector as a parameter

Anything a **second** object needs moves into the shared home when that
second caller appears, not in anticipation of one.

### The report's five sections, and the summary that opens it

**Written last, read first: the executive summary.** `results.md` opens
with an unnumbered `## Executive summary` carrying two things — a
**status** line and a short list of **key takeaways**. It is emitted by
`Report.executive(title, takeaways)`, called from `build()` *after*
`limits()`, and it renders into the report's `head` rather than appending
to the body, so its position is a property of `render()` and not of who
called what when.

The split inside it is deliberate:

- **Status is DERIVED** — CERTIFIED when every limit holds, REGRESSED when
    any does not, plus the finding tally and which are still open. A
    hand-written status is the first thing to go stale, and this one cannot:
    it is a function of the same `limits` and `findings` lists the body
    renders.
- **Takeaways are AUTHORED**, because "what matters here" is judgement and
    no counter produces it. Three to six, each something a caller would
    change a decision over: a number to design to, a failure mode to defend
    against, a limit of the evidence. Cite the section that measured it
    (`§2.5`) so a reader can chase any of them down. A list of twelve is the
    body of the report again.

**Nothing in it may be time-varying.** `make validate-check` re-renders and
compares bytes, so a generated date, a duration or a hostname makes every
report permanently stale and sends the reader to a command that changes
nothing.

It is unnumbered on purpose. Numbering it `1.` would renumber every
section below it and invalidate the `§2.x` cross-references in seven
reports, the C tests that cite them and the issues filed against them —
for no gain, since front matter is what an executive summary is.

`scripts/check_validation_reports.py` enforces presence, position and both
parts, against the rendered file.

Then the five numbered sections:

1. **The object** — links to `docs/design/<obj>.md` and the header; does
    **not** restate them. If this section starts writing design rationale,
    that content belongs in `docs/design/`.
1. **Characterisation** — measured behaviour, tables and plots, **no
    verdicts**. Name the C section each part tracks in its heading (resamp
    does: `### 2.4 Decimating: the stopband … (C §17)`) so the two read side
    by side. The report's own numbering stays sequential regardless — it is
    not a mirror of the C file's, because a report section routinely merges
    several C ones, and nco's claim that it *was* a mirror is what let a gap
    at §2.8 sit unnoticed. Claims unreachable from Python are reported as
    **C-ONLY** with the C section that covers them, never silently skipped.
1. **Review** — findings with verdicts: `BY DESIGN`, `GAP`, `CONFIRMED`,
    `FIXED`, `C-ONLY`. Defined below, because two of them are easy to read
    backwards.
1. **Limits** — the envelope a caller may rely on, asserted. **The table is
    emitted for you**, by `Report.summary()`, one row per `R.limit()` call —
    do not write one. Seven of the eleven objects rendered this section as a
    heading, the sentence "Claims a caller may rely on", and nothing else,
    while section 5 beside it closed with `N/N limits hold`; neither gate
    could see it, because the limits test never reads the report and
    `make validate-check` compares a generator against itself.
    `_self_check` now refuses a render whose section 4 has fewer rows than
    the run recorded limits.
1. **Summary.**

### The five verdicts

**A verdict is a judgement about a PROBLEM.** There is deliberately no
verdict meaning "this works" — that is what a limit is for, and recording
a passing result as a finding inflates the count with something already
gated.

| verdict     | means                                                                            | open? |
| ----------- | -------------------------------------------------------------------------------- | ----- |
| `GAP`       | something is missing or unestablished — no evidence, no binding, no fix yet      | YES   |
| `CONFIRMED` | a real defect, reproduced and understood, deliberately not fixed here            | YES   |
| `FIXED`     | a defect this certification found **and corrected**                              | no    |
| `BY DESIGN` | behaviour that reads as a defect and is intended; the report says why            | no    |
| `C-ONLY`    | a claim the Python face cannot reach, certified in C instead — name that section | no    |

`CONFIRMED` is the one that gets misused: it means **a confirmed defect**,
not a confirmed claim. It counts as OPEN, and the count flows into the
executive summary's status line and
[the validation log](validation-log.md)'s `still open` column. Using it for
a positive result — "the header's figure is confirmed correct" — reports a
clean object as carrying open defects, which is the same
finished-work-in-the-backlog problem `issue-link-check` exists to stop. The
mpsk report shipped that way for one commit; RateSync's finding
`locked_not_separate_scaling` (a lock indicator that cannot distinguish an
under-driven loop, left open as gh-661) is the shape `CONFIRMED` is actually
for.

**An open finding must cite the issue tracking it** — `gh-N` or `#N`, in the
finding's own text. This is the repo's carve-out rule applied where carve-outs
are actually recorded: a gap that lives only inside a report is invisible to
everyone not reading that report. agc's finding
`object_no_notion_signal_presence` (59.9 dB applied to a noise floor) and
RateSync's finding `dttl_low_snr_claim_unmeasurable` (the DTTL's low-SNR
claim, unmeasurable by a validator that adds no noise) both sat that way until
gh-750 and gh-751.

It also happens to be the test for the misuse above: **a result that holds
has no issue to cite, because there is nothing to fix.** If you cannot name
one, the finding is not open — and if it is a result rather than a problem,
it is a limit, not a finding at all.

None of this rests on you having read this page. `Report._self_check`
rejects the render, so `make validate`, `make validate-check` and every
module's limits test all enforce it without naming it, and a new object is
covered the moment it exists. The cases are in
`src/doppler/tests/test_validation_report.py`, driven over seeded reports
rather than over the committed ones — content that already complies proves
only the cases that happen to exist.

**Phases in order, and no fixes during characterisation** — findings only.
A fix made while measuring contaminates the measurement it came from.

## The two gates

They answer different questions, and the split is the whole point.

| gate                        | question                             | what runs it                       |
| --------------------------- | ------------------------------------ | ---------------------------------- |
| `test_validation_limits.py` | do the limits still hold?            | `make test-python`, per module     |
| `make validate-check`       | is the committed `results.md` stale? | CI, the `python` job's primary leg |

**The limits gate** lives at
`src/doppler/<module>/tests/test_validation_limits.py`. It runs each
object's own `build(write=False)` and fails on any limit that does not
hold, so the evidence and the gate are the *same code* and cannot disagree
the way a hand-copied assertion would. `write=False` suppresses
`results.md`, the plots and the CSVs — a test must never write into the
repo — while every measurement still executes.

It is a per-module file rather than one tree-wide collector because each
validator imports its own module's objects; a single collector would import
every extension in the tree to run any object's limits.

`make limits-tests-check`, part of `make lint`, fails when a report has no
such test, or has one that does not list the report in its `OBJECTS`, build
it or assert its `failures()`.

**The staleness gate** is `make validate-check`, which re-renders each
report in memory and fails if the committed bytes differ. `make validate`
regenerates. Both discover validators by glob, so **a new object is gated
the moment its folder exists** — there is no registration step to forget.
`make validate` runs the Python validators and then every C harness's full
sweep. To regenerate one object without the C half, run
`make validate-py VALIDATORS=<its validate.py>`, which exits 0.

## Adding an object

- [ ] Enumerate the header's claims; map each onto the C test

- [ ] Write C tests for the uncovered ones, each with its negative control
    in the test; sabotage each and watch it fail

- [ ] Check every refusing branch is the deciding branch of a test

- [ ] Create `src/doppler/<module>/tests/validation/<object>/` with
    `validate.py` and an `__init__.py`

- [ ] Add the module's `test_validation_limits.py` if it is the module's
    first object; otherwise add the object to its `OBJECTS` map

- [ ] `make validate-py VALIDATORS=<its validate.py>` to generate
    `results.md`, plots and CSVs

- [ ] **Update the C test and the Python example to carry whatever the
    validation established** — a new limit, a corrected rule, a number a
    caller has to choose by. A finding that reaches only the report reaches
    nobody: the report is evidence, while `native/tests/<obj>/test_<obj>_core.c`
    is what keeps the property true and `src/doppler/examples/<obj>_demo.py`
    is where a user meets it. Both are already gated (`ctest`, and
    `test_examples.py` runs every example and requires it to self-validate
    with physical asserts), so a rule written into them cannot quietly stop
    being true.

    This is not bookkeeping. The AGC's `4*decim*loop_bw <= 0.05` rule was
    calibrated on one step direction, and it was **the example** — which
    cold-starts into a weak signal, the other direction — that failed its
    own assert and forced the rule 4x tighter before it shipped.

- [ ] **Write the executive summary last** — `R.executive(...)` after
    `limits()`, with three to six takeaways aimed at a caller who will read
    nothing else. Do it at the END, when the object is understood: the
    takeaways are the one part of the report that says which of its
    findings a reader should act on, and they are unwritable before the
    measurements exist. Status comes for free.

- [ ] `make validate-check` and the module's pytest, both green

- [ ] Commit the generated report — it is the deliverable, not a build
    artifact

## Certifying a component with no binding

`conv`, `rs` and `ccsds_tm` have no Python face and are not getting one: a
binding built only to be certified is a binding nobody calls, and the
campaign would then be measuring an artifact of its own process. They are
still certified, on the same terms, with one substitution.

**C measures; Python renders and asserts.**

| piece          | bound object                                   | component with no binding                         |
| -------------- | ---------------------------------------------- | ------------------------------------------------- |
| measurement    | `validate.py`, through the binding             | `native/validation/<obj>_certify.c`, emitting CSV |
| report         | `validate.py` → `results.md`                   | `validate.py` parses the CSV → `results.md`       |
| folder         | `src/doppler/<module>/tests/validation/<obj>/` | `src/doppler/tests/validation/<obj>/`             |
| limits gate    | the module's `test_validation_limits.py`       | `src/doppler/tests/test_validation_limits.py`     |
| staleness gate | `make validate-check`                          | the same, unchanged                               |

Both gates discover by glob, so this needs no registration either. The
report format is the shared `Report`, so it cannot drift between the two
kinds of object — which is the whole reason the C harness does not write
markdown itself.

Three rules that matter more here than for a bound object:

- **The C harness decides nothing.** It sweeps and prints; every threshold
    lives in `limits()`. Two places deciding what an acceptable BER is
    would be two envelopes, and the one nobody runs would be the one that
    is wrong.
- **A missing binary FAILS, it does not skip.** A skipped measurement and a
    passing one are indistinguishable in a log, and the report's entire
    content comes from that binary.
- **`§1`'s claim table is still the deliverable of step 1.** For `conv` it
    is what produced four new C sections and caught a header claim that was
    off by one; the `here` column simply reads `—` for every row the C test
    already closes, and `What Python cannot reach` reads *all of it*.

______________________________________________________________________

## Certifying a TOOL

`wfmgen` is the first subject that is neither a bound object nor an unbound
component: it is an **application**. There is no `wfmgen_core.h`, no binding,
and `wfmgen_core` exports nothing out-of-line, so the SSOT the campaign's
order names — the C header's prose — does not exist to read.

The substitution the owner chose is **the CLI contract plus
`docs/design/<tool>.md`**, measured by running the built binary against the
in-process library render. Everything else is unchanged.

| piece       | bound object                                   | TOOL                                                  |
| ----------- | ---------------------------------------------- | ----------------------------------------------------- |
| SSOT        | `native/inc/doppler/<obj>/<obj>_core.h`        | the CLI contract + `docs/design/<tool>.md`            |
| step 1      | the header's prose claims                      | the design page's **goals**, and the gate each names  |
| measurement | `validate.py`, through the binding             | `native/validation/<tool>_certify.c`, rendering bytes |
| folder      | `src/doppler/<module>/tests/validation/<obj>/` | `src/doppler/tests/validation/<tool>/`                |

Two things specific to a tool, both learned from wfmgen:

- **A design page that annotates its own gates is step 1 nearly done — and
    the annotation is a hypothesis.** `docs/design/wfmgen.md` names the gate
    behind each of its nine goals, which is exactly the claim inventory the
    header would have given. The verdict column is then the result of
    *running* each one. One of wfmgen's nine did not survive that: the
    headline "identical from four APIs" was pinned at two of the four, and
    what stood in for the third was a test that composed one scene twice in
    one process — determinism, not agreement.
- **Compare through the API being certified, never through a shared
    serializer.** wfmgen's C leg builds a `dp_wfm_source_t` struct rather than
    calling `dp_wfm_compose_from_json`, because routing it through JSON would
    put all three legs behind one parser, and step 2's rule applies: a
    consistency test is blind to any defect its paths share.

`check_validation_reports.py` knows about this substitution. Its phase-4 rule
normally requires a C test under `native/tests/` naming the object; when
there is **no `native/inc/doppler/<obj>/` at all** — the fact that distinguishes an
application from a component — it requires `native/validation/<obj>_certify.c`
instead. The branch is deliberately unreachable for an ordinary object, which
must not be allowed to count its own validator as its C pin: that would let
phase 8 satisfy phase 4 with itself.

______________________________________________________________________

## Where a long sweep goes instead — characterization

A validator runs on every push, twice: `test_validation_limits.py` executes
its `build(write=False)`, and `make validate-check` re-renders its report.
Both run **every measurement**. So a validator is the wrong home for a
sweep that needs minutes to say anything — putting one there taxes every
push for an answer nobody asked for on that push.

Those live in **`src/doppler/<module>/tests/characterization/<subject>/`**
as `characterize.py`, run by `make characterize` and by nothing else. The
two categories answer different questions:

|             | **validation**                        | **characterization**                          |
| ----------- | ------------------------------------- | --------------------------------------------- |
| asks        | do the certified limits still hold?   | how does it behave across its whole envelope? |
| runs        | every push (limits + staleness)       | `make characterize`, deliberately             |
| deliverable | `results.md`, a caller may rely on it | the sweep's own findings                      |

The category exists because two DSSS Monte-Carlo sweeps were sitting in
`src/doppler/examples/`, where the smoke gate ran them on every push:
measured, **164.6 s + 117.7 s against ~58 s for the other 65 examples put
together** — 75% of that gate. Shortening them to fit would have spent the
statistical confidence that is their entire point, so they moved.

Each subject keeps a **fast twin** under `tests/` that imports its helpers
and runs a few trials, and that twin is the per-push cover. Be precise
about what it buys: the twin proves the helpers still run, **not** that the
envelope still holds. A regression that moves a pull-in boundary without
breaking an import waits for the next `make characterize` — a window tracked
in [gh-692](https://github.com/doppler-dsp/doppler/issues/692), not accepted
silently.
`make characterization-check` (in `lint`) is the floor — it fails a subject
with no `__main__` block or no twin at all, which are the two ways a sweep
becomes a silent no-op. Full rationale:
`src/doppler/dsss/tests/characterization/__init__.py`.

## Conventions worth knowing

- `results.md` is **generated**. It is excluded from mdformat, and
    `validate.py` rstrips to exactly one trailing newline so the
    end-of-file-fixer and the generator cannot fight each other.
- **The report self-checks as it renders.** `Report.render()` refuses to
    emit a document that contradicts itself: a `§N.M` reference with no such
    section, section-2 numbering with a gap, or a table cell truncated
    mid-reference. All three shipped before the check existed, and
    `make validate-check` stayed green through every one of them — it proves
    `results.md` matches what the generator renders, which says nothing
    about whether what is rendered is coherent. Registration-free: every
    object renders through the same method.
- **Render findings in full.** `R.find()`'s text is the argument for a
    verdict, and the report is where it belongs. Truncating to a first
    sentence (`txt.split(".")[0]`) both hides the reasoning and cuts any
    sentence containing a decimal mid-reference.
- **Cite a finding by its key, never its number.**
    `R.find(key, verdict, text)` numbers findings by position, so a number
    typed into prose re-points the moment a finding before it is dropped:
    #2056 dropped one and left five citations pointing at the wrong finding,
    none caught (#2059). A key says what the finding is
    (`pfa_over_delivered`): snake_case, at most 32 characters, once per
    report. Prose, a table cell, another finding's text and the takeaways
    write `R.ref(key)`, which `render()` resolves to the current number, so a
    citation may come before the finding it names; `render()` refuses a typed
    `F<n>` and a key no `find()` records. A figure is drawn into a PNG that
    `render()` never sees, so a title takes `R.number(key)`, called after
    `review()`, and `cli()` refuses to save a figure whose text still carries
    a `ref`.
- **Outside a report, cite the key or the claim.** A C test's comment, a
    header, a design page, an example and a validator's own comments have no
    render step. They write the word *finding* (or *findings*) and then the
    key in backticks, as in "the correlator report's finding `pfa_over_delivered`" or
    "findings `pfa_over_delivered` and `shaped_pd_optimistic`", or they say
    the claim in words. Only that form is a citation; a backticked name
    anywhere else is code. A key resolves only within its own report, so
    another report's finding is cited by key outside a report and by its
    claim inside one. `make lint-finding-citations`
    (`scripts/check_finding_citations.py`) holds both directions over every
    tracked source and page: no typed `F<n>`, and every cited key is one some
    `validate.py` records, so a renamed or dropped finding cannot leave its
    citations pointing at nothing. A key is unique across every report, so
    an outside citation names exactly one finding, and a validator's own
    `ref()`/`number()` keys must be ones it records: `number()` runs only
    when figures are drawn, which no CI run does. Generated files, released history and
    GitHub's issue titles are skipped; the framework's own files may type a
    number to explain the numbering, and their citations are still resolved.
    Both rules read one declaration, `src/doppler/tests/_finding_keys.py`.
- **Emit `![...](plot.png)` from the section, never from `plots()`.**
    `plots()` runs only when `write=True`, so markdown emitted there is
    absent from the `--check` render — and `make validate-check` is then
    permanently stale with a diff that looks like drift and is really a
    missing section. `plots()` draws files; the section owns the reference.
- A failing **limit** is a regression. A new problem found while
    characterising is a **finding**, and goes in section 3 with a verdict.
- Findings that will not be fixed in the same pass get **filed as issues**
    before the PR merges, not explained in a docstring.
