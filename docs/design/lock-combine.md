---
description: "One lock answer from several lock flags: how the verify counts are sized, and what the answer promises"
---

# One lock answer from several flags

A receiver has several lock flags. A caller wants one answer: everything is
locked. `lock_combine` gives it, and sizes every flag's verify counts so that
the answer holds on a good signal.

**The shortest call is the flags, and it needs no numbers.**

```text
lock = LockCombine()
lock.watch(code, carrier, timing)
if lock.locked: ...                 # any time; lock.down says which are not
```

**A second call, `size()`, is for whoever wants a promise.** In C the same two
steps are `dp_lock_combine()` and `dp_lock_combine_size()`, on an array of
flags.

- **What `size()` promises by default**, over 600 seconds:
    - on a good signal, at most a 1 in 1,000 chance that the answer drops;
    - on noise, at most a 1 in 100 chance that any one flag declares.
- **What comes back** is in the caller's terms: each of those chances with the
    average time between such events, the time to report a loss and the time to
    declare lock.
- **What the caller gives `size()`** is one number a flag: the sample rate of
    what they feed the object.
- **What a flag must bring to be sized** is its own numbers: how often it checks, and how
    often a check is wrong. [§2](#2-what-is-known-about-a-flag) says which
    objects state theirs today, and what is missing for the others.

______________________________________________________________________

## 1. Who calls it

- **A receiver**, for its public `locked`. `AsyncDsssReceiver` is the first:
    five flags, three different check intervals.
- **An application** that runs two or more tracking objects and needs one
    "link is up".

It is not for a finished recording: `dp_ber_lock_all()` finds when every flag
had settled in one, and stays.

## 2. What is known about a flag

A `LockDet` holds two levels and two counts. It does not know what its levels
were sized for ([#3230](https://github.com/doppler-dsp/doppler/issues/3230)),
so it gains three numbers, set by whoever sized it:

| number     | meaning                                               |
| ---------- | ----------------------------------------------------- |
| `interval` | time between checks, in samples into the object       |
| `p_miss`   | chance that one check misses, with the signal present |
| `p_false`  | chance that one check passes, on noise                |

A flag with none of them cannot be sized, and the refusal names the flag and
the next step. It can still be watched. A
guessed rate would size a count that means nothing.

**Samples, not seconds, because that is what an object knows.** A tracking
loop has no sample rate. So each flag is given to `lock_combine` with one more
number, `rate`: how many of its samples make a second. It is always asked for.
A missing one would read samples as seconds and size counts far too short
without a word. A flag built on a `LockDet` directly may count its interval in
anything, seconds included, with the matching `rate` (1 for seconds).

**Which objects can state all three today:**

| flag                                                | interval | `p_false` | `p_miss`                                                               |
| --------------------------------------------------- | -------- | --------- | ---------------------------------------------------------------------- |
| `SymbolSync`                                        | yes      | yes       | yes: sized from a detection chance at a stated Es/N0                   |
| `Dll`                                               | yes      | yes       | no: needs the C/N0 (`dp_det_pd_noncoherent()`)                         |
| `CarrierNda`, `set_block_lock()`                    | yes      | yes       | no: needs the C/N0 (`dp_det_ratio_pd()`)                               |
| `RateSync`                                          | yes      | yes       | no: borrows the counts of `SymbolSync`, not measured on its own strobe |
| `Costas`, `CarrierNda` default, `MpskReceiver` lock | no       | no        | no: a smoothed value checked on every symbol                           |

- **`Dll`, `CarrierNda` and `RateSync` give the interval**, as `lock_interval`.
    It is time between decisions, not the time a decision integrates: with its
    symbol period on, a `Dll` looks once a symbol through a window shorter than
    one.
- **`SymbolSync` states its own**, when its lock is sized.
- **For `Dll` and `CarrierNda` after `set_block_lock()`** the caller states them in one
    call, with the miss chance from the function named in the table at the C/N0
    they design for.
- **The smoothed ones can be watched but not sized** until they decide on
    separate blocks. They are refused, not guessed.
- **`AsyncDsssReceiver` states every one of its flags**, because it knows its
    rate and its design C/N0 ([§6](#6-the-first-user-asyncdsssreceiver)).

**A change that alters the checks makes the numbers stale**, whether or not a
threshold moves: another block length, another symbol period. Whoever makes
the change states them again.

**Every check must be independent of the last one.** The counts rest on it
([Lock Detection §3](lock-detect.md#3-why-independence-is-the-precondition-and-why-it-keeps-failing)).
`lock_combine` cannot see it, so it is part of what a flag states. A flag that
looks at a smoothed value on every symbol cannot state it, and is changed to
decide on separate blocks ([§6](#6-the-first-user-asyncdsssreceiver)).

## 3. Dropping: the sizing

One false drop of any flag drops the answer. With the budget `P` over a span
`T`, and `N` flags:

1. Each flag's share is `dp_det_pfa_cell(P, N)`, so that `N` independent flags
    together meet `P`.
1. Flag `i` makes `M = T x rate / interval` checks in the span. Its target a check is
    `dp_det_pfa_cell(share, M)`.
1. Its count is `n_down = dp_det_verify_count(p_miss, target)`.

What the whole counts really give is then computed, not assumed. A flag drops
falsely once every `dp_det_verify_delay(p_miss, n_down) x interval / rate`
seconds on average. The flags' rates add, and the report gives the answer's drops in two
forms: the **chance** over the span and the **average gap** between drops, in
seconds of good signal.

**Related flags need nothing more.** Flags that move together drop together,
so the answer drops less often than the independent figure says. However they
are related, the chance is never above the sum of the flags' own, which is the
same number at these sizes.

This is the arithmetic, on three flags with made-up rates and intervals
already in seconds. It runs:

```python
from math import exp

from doppler.detection import det_pfa_cell, det_verify_count, det_verify_delay

flags = {  # interval in seconds, p_miss, p_false
    "code": (0.007, 0.01, 1e-3),
    "carrier": (0.011, 0.01, 1e-3),
    "timing": (0.044, 0.01, 1e-3),
}
span, drop, declare = 600.0, 1e-3, 1e-2

share = det_pfa_cell(drop, len(flags))
n_down, n_up, drop_gap, declare_gap, reports = {}, {}, {}, {}, {}
for name, (interval, p_miss, p_false) in flags.items():
    checks = span / interval
    n_down[name] = det_verify_count(p_miss, det_pfa_cell(share, checks))
    n_up[name] = det_verify_count(p_false, det_pfa_cell(declare, checks))
    drop_gap[name] = det_verify_delay(p_miss, n_down[name]) * interval
    declare_gap[name] = det_verify_delay(p_false, n_up[name]) * interval
    reports[name] = det_verify_delay(1 - p_false, n_down[name]) * interval

assert n_down == {"code": 5, "carrier": 5, "timing": 4}
assert n_up == {"code": 3, "carrier": 3, "timing": 3}

# The answer drops when any flag does: the rates add.
gap = 1 / sum(1 / g for g in drop_gap.values())
assert 1 - exp(-span / gap) < drop  # 1.5e-4, one in 4 million seconds
assert all(1 - exp(-span / g) < declare for g in declare_gap.values())
assert min(reports, key=reports.get) == "code"  # 35 ms, the first to report
```

## 4. Declaring: each flag meets its own floor

A false "all locked" needs every flag wrong at once. The design does not use
that to give a flag fewer checks, because the flags are read one by one as
well: a receiver's coast, release and re-acquire act on single flags, and each
is public. So each flag alone keeps its chance of a false declare over the
span to 1 in 100.

**What that gives the answer:**

- **How often.** The answer can rise falsely only when some flag does, so its
    false declares are never more than the flags' added up: at most `N` in 100,
    which is **1 in 20 for five flags**.
- **For how long.** It is falsely up for no more of the time than any single
    flag is.

Both hold however the flags are related, so nothing asks a caller how they
are.

The report gives each flag's chance and average gap, and the same two for the
answer. The answer's are bounds, so its gap reads "at least". These gaps count
only seconds spent on noise, as the drop gap counts only seconds of good
signal.

## 5. Time to report a loss

Two losses, two answers, and both are reported:

- **The signal is gone.** Every flag starts missing, and the first to reach
    its count drops the answer: the shortest `n_down` checks.
- **One thing is lost**, timing say. Only its flag sees it, so the time is
    that flag's own.

**Equal shares of the drop budget, and no option to change them.** Giving one flag nearly the
whole budget lowers its target by a factor `N`, which is worth
`ln N / |ln p_miss|` checks: 0.35 of a check for five flags at 1 %. A share
argument would move a count by one at most, and slow another flag's report.

## 6. The first user: `AsyncDsssReceiver`

`locked` becomes the answer of its five flags
([#4040](https://github.com/doppler-dsp/doppler/issues/4040)), sized from one
budget at 4 dB Es/N0
([#3143](https://github.com/doppler-dsp/doppler/issues/3143)). For that each flag needs independent checks and honest rates:

| flag                 | what changes                                                                                                                                     |
| -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------ |
| code                 | states its real miss rate at the design C/N0, with the receiver's own losses                                                                     |
| pre-despread carrier | a longer block, sized for updates that share samples; its state reads 0 in a coast ([#3505](https://github.com/doppler-dsp/doppler/issues/3505)) |
| timing               | counts only symbols with a transition, the same count the settled-rate hold uses                                                                 |
| symbol phase         | separate blocks of symbols in place of a smoothed value                                                                                          |
| demodulator carrier  | the same                                                                                                                                         |

- **One rule for the three phase flags.** Each decides on a ratio of sums over
    a block, sized by `dp_det_ratio_block_len()`. The pre-despread carrier flag
    already does.
- **The code and symbol flags also drive coast and release.** If the longer
    counts make re-lock or release slower, those keep their own quicker count,
    and only the reported flag takes the longer one.

## 7. Shape

- **No state of its own.** Sizing writes the counts into the flags. The live
    answer is a function of the flags, so there is nothing to serialize.
- **It reuses** `dp_lockdet_*`, `dp_det_pfa_cell()`, `dp_det_verify_count()`
    and `dp_det_verify_delay()`. No probability law is written again.
- **Home:** beside `LockDet`, in `doppler.detection`.
- **Up to 64 flags**, so that `down` is one bit a flag.
- **One report for one flag or many.** `dp_lock_combine_report()` reads back
    what the counts in use give. Called with a single flag it answers for that
    flag alone, so there is no second record.
- **`LockDet` gains the three numbers of
    [§2](#2-what-is-known-about-a-flag)**, in one commit. That moves the state
    version of every object that packs one, directly or in a child: `LockDet`,
    `Costas`, `CarrierNda`, `Dll`, `SymbolSync`, `RateSync` and its loop, the
    MPSK loops, `MpskReceiver` in both forms, `Despreader`, `DsssReceiver`,
    `AsyncDsssReceiver` and its pool.

## 8. The Python face

- **`watch()` takes the objects, up to eight**, and a second call replaces
    them all. Eight are named arguments because the binding keeps one reference
    an argument. A call that adds one flag at a time would need it to keep a
    growing list
    ([just-makeit#3116](https://github.com/just-buildit/just-makeit/issues/3116)).
- **Each watched object stays alive while it is watched.**
- **An object lends its detector.** `Dll`, `Costas`, `CarrierNda`,
    `SymbolSync` and `RateSync` have one lock, so the object itself is given.
    `Despreader` has two and lends each by name. `DsssReceiver` and
    `AsyncDsssReceiver` do not lend: they replace their loops while running, and
    a lent pointer would outlive its loop.
- **`size()` refuses and `report()` reports**, in two calls, because the
    binding can raise a sentence or return a record, not both. Before a
    `size()` every figure of the report is NaN.
- **`set_rates()` takes a flag's number**, because a detector inside another
    object has no Python name to call it on.

**Not known yet:** how soon `AsyncDsssReceiver` reports a real loss at these
counts. The owner accepts about 40 ms; the receiver's change measures it.

## 9. How it is proven

1e-3 in 600 seconds cannot be counted: a hundred drops would take about two
years of signal. So:

- **The arithmetic** is tested against simulated flags whose drops are common,
    at short counts, predicted against counted. The tests fail when a count is
    one short, when only one flag's rate is used for the answer, and when the
    check interval is ignored.
- **Related flags:** two copies of one flag, and two unrelated ones, are the
    two ends whose answers are known. Both must stay inside the budget and the
    floor.
- **The receiver's own rates** are measured by its validator, where drops are
    common, and stated with their intervals.
- **What was counted** is in the validation report,
    `src/doppler/detection/tests/validation/lock_combine/results.md`.
