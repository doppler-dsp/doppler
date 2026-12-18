---
description: "streaming one-dimensional non-maximum suppression for detection: the definition with NaN blocking, the per-sample floor, the monotonic-deque algorithm and its cost, the C surface, the Python surface, the batch picker driver, and where burst separation holds"
---

# Detection: streaming 1-D non-maximum suppression

**Scope:** the object that turns a stream of power samples into one peak per
burst. It is the 1-D, streaming member of the `detection` family, and it is
the first phase of the [lifecycle](../dev/contributing/adding-algorithms.md)
for it. Thresholds stay in [Detection Sizing](detection.md). The object takes
the floor as an argument and does not compute it.

## 1. Use cases

- **Burst separation.** A burst detector thresholds a power stream, and one
    burst produces a run of samples above threshold. The caller wants one event
    per burst, at the burst's strongest sample.
- **Peak picking on a stream.** A spectrum or trace consumed block by block
    needs local maxima without holding the whole trace. The batch picker
    `dp_find_peaks_f32` is the block case of the same rule (§6).

## 2. The definition

Let `x[i]` be the sample at absolute index `i`, `floor` a float, and
`W >= 0` the half-width in samples. A sample `c` is a **peak** iff all of:

1. `x[c] > floor`;
1. no sample in `[c-W, c+W]` is NaN;
1. `x[c] > x[j]` for every `j` in `[c-W, c-1]` that is above the floor;
1. `x[c] >= x[j]` for every `j` in `[c+1, c+W]` that is above the floor.

Conditions 3 and 4 are the tie rule: a plateau of equal maxima emits its
**first** sample only. Check with `W = 1`: in `[5, 7, 7, 7, 3]` the first `7`
has left `5 < 7` and right `7 >= 7`, so it is a peak; the later `7`s fail
condition 3 against their equal left neighbour.

**NaN.** Every comparison with NaN is false, so a centre with a NaN in its
window cannot be shown to be the maximum, and condition 2 says exactly that.
A NaN is never a peak, by condition 1. This is the IEEE reading of the
comparisons, and it is the rule the existing picker applies (§6). It is not a
special case added for this object.

**Floor.** Below-floor samples are not compared, which is exact: for a centre
above the floor, a below-floor neighbour satisfies conditions 3 and 4 anyway,
so ignoring it changes nothing. §5 states this.

### 2.1 Where the greedy alternative differs

Greedy suppression takes the first unsuppressed maximum and then blinds the
next `W` samples. It is rejected, because it double-triggers on a shoulder.
Take `W = 2`, floor `-inf`:

```text
index:  0  1  2  3  4  5  6
x:      0  8  5  0  4  0  0
```

Conditions 3 and 4 give `{(1, 8)}`: the `5` at index 2 beats the `4` at index
4\. Greedy gives `{(1, 8), (4, 4)}`, because the suppressed `5` no longer
blocks the `4`. The `4` is a shoulder of the same burst.

## 3. Latency

`c` is confirmed only once `W` samples after it have arrived, so every peak is
emitted `W` samples late. The definition needs that look-ahead, and it is
accepted. `flush()` confirms the trailing centres, with the missing
right-side samples treated as absent.

## 4. Algorithm and cost

The object keeps a **monotonic deque** `D` of `(index, value)` pairs, holding
only samples above the floor, with values non-increasing from front to back.
Rescanning the `2W+1` window per sample costs `O(W)` per sample and buys
nothing, since both use `O(W)` memory.

Per sample `x` at index `t`:

```text
if x is NaN:      last_nan = t                       (no push)
elif x > floor:   pop back while back.value < x;     (equal values stay)
                  append (t, x)
else:             nothing                            (below floor)

if at least W+1 samples have arrived:
    c = t - W
    pop front while front.index < c - W              (expired)
    emit c iff front.index == c
          and (no NaN has index >= c - W)            (condition 2)
```

Why `front.index == c` is exactly conditions 3 and 4. An entry is in `D` only
if every later value up to `t` is no larger, which gives condition 4. An
earlier entry in `D` ahead of `c` has a value at least `x[c]`, which fails
condition 3, and an earlier sample in the window that is not in `D` was
popped by a larger one that is also earlier, so the chain ends at an entry
ahead of `c`.

**Cost.** Amortized `O(1)` per sample. One call can pop up to `2W+1` entries,
so the worst single sample is `O(W)`. A below-floor sample costs one compare
and an index advance. A NaN costs one store.

**Memory.** `12 * (2W+1)` bytes for the deque (a `uint64_t` index and a
`float` value per slot), plus a fixed header and `last_nan`. Allocated at
`create`, never grown.

## 5. Floor

`floor` is a float, and it is a per-sample quantity. Each sample is judged
against the floor in force when it arrived: a write to the floor applies to
samples that arrive after it. An entry is in `D` or it is not, so the deque
needs nothing more.

The floor is exact, not approximate. With `m_i` the floor in force at sample
`i`, the output equals the output of the §2 definition run on the stream in
which every sample with `x[i] <= m_i` is replaced by `-inf`. §10 tests this
against that masked reference, built with the per-sample floor, after a
mid-stream write.

A threshold that changes every sample is therefore handled by the caller
masking with `-inf`, which is the same reference. The default floor `-inf`
means pure NMS.

## 6. The batch picker

`dp_find_peaks_f32` (`native/inc/doppler/spectral/spectral_core.h`) scans `k`
from `1` to `n-2` and keeps `db[k] > min_db`, `db[k] > db[k-1]` and
`db[k] >= db[k+1]`. That is §2 at `W = 1` with `floor = min_db`. Two peer
implementations of one rule are rejected, so the object owns the rule and the
picker becomes a driver over it at `W = 1`. The interpolation and the top-n
sort stay in `spectral`.

**Edges.** The object may also emit index `0`, whose left neighbour is absent,
and index `n-1`, decided by `flush`. The driver drops both. This is exact: a
sample's status depends only on its own neighbours, and an edge peak cannot
suppress its interior neighbour, because `x[0] >= x[1]` leaves `x[1]` unable
to exceed it. For `n < 3` the driver returns nothing.

**NaN.** A NaN within one sample of a centre blocks it, which is condition 2
at `W = 1`. That is the old scan's behaviour: a NaN neighbour makes the
comparison false.

**Ties in the output order.** The old sort is `qsort`, which does not preserve
the order of equal amplitudes. The side-by-side test therefore compares the
entries as a multiset of `(freq_norm, amplitude_db)` pairs, with bit-exact
floats.

## 7. Out of scope

Two-dimensional NMS over a correlation surface belongs to the correlator.
Asymmetric windows are out: the symmetric window keeps the peak independent of
the stream's direction.

## 8. The C surface

```text
typedef struct dp_nms_state dp_nms_state_t;

dp_nms_state_t *dp_nms_create(size_t half_width, float floor);
void dp_nms_destroy(dp_nms_state_t *s);
void dp_nms_reset(dp_nms_state_t *s);

size_t dp_nms_update(dp_nms_state_t *s, const float *x, size_t n,
                         uint64_t *out_idx, float *out_val, size_t max_out);
size_t dp_nms_flush(dp_nms_state_t *s,
                        uint64_t *out_idx, float *out_val, size_t max_out);

size_t dp_nms_update_max_out(const dp_nms_state_t *s, size_t n);
size_t dp_nms_flush_max_out(const dp_nms_state_t *s);

size_t dp_nms_state_bytes(const dp_nms_state_t *s);
void dp_nms_get_state(const dp_nms_state_t *s, void *blob);
int dp_nms_set_state(dp_nms_state_t *s, const void *blob);
```

`reset` takes no index, as every stateful object's `reset` does in this tree,
for example `dp_acc_f32_reset` and `dp_boxcar_reset`. It restarts at index
`0`.

**Element type `float`.** The inputs are power samples, and the comparisons
need no more precision than the values. A `double` would double the deque
and could not change which sample wins.

**Index type `uint64_t`**, an absolute count. Window tests are unsigned
differences, so they are correct modulo `2^64` while `2W+1 << 2^63`. At 1 GS/s
the counter wraps after about 584 years.

**`create`** returns `NULL` if `2W+1` overflows or storage cannot be
allocated. `W = 0` is valid: every sample above the floor is a peak, with no
latency.

**Output bound.** Two peaks are at least `W+1` apart. If `c < c'` with
`c'-c <= W`, then `x[c'] > x[c]` from `c`'s window and `x[c] >= x[c']` from
`c'`'s window, which cannot both hold. So `update` of `n` samples, which decides
`n` centres, emits at most `ceil(n / (W+1))` peaks, and `flush`, which decides
`W` centres, emits at most one for `W >= 1`. These two sizes are the one
public function each: `dp_nms_update_max_out(s, n)` and
`dp_nms_flush_max_out(s)`, which a caller uses to size its buffers and the
Python binding uses for the same purpose.

**Short output is a refusal.** This follows `dp_fft_execute`: if `max_out` is
below the bound, the call returns `SIZE_MAX` with nothing consumed and nothing
written. `SIZE_MAX` means only short output. Zero is a valid result, so the
encoder convention of returning `0` would be ambiguous here.

**Flush.** `flush` confirms the trailing centres, then leaves the object open
with an empty window and the index still running. Samples after a flush have
no left neighbours, exactly as at stream start. A second `flush` emits nothing,
since the window is empty. There is no closed state.

## 9. State

The state struct holds the deque, `last_nan`, the next index, a count of
samples seen saturating at `W+1` (so the object knows whether a centre exists
before stream start without leaning on the index), the floor, and `W`.

The floor is a writable property, so it is in the state blob. `W` sizes the
deque and is a reject key. The blob follows the triplet in
[State Serialization](state-serialization.md).

The blob is the header, then `W` and the floor, then the live deque entries
front to back (index, then value), then `next`, `start`, `seen`, `last_nan`
and `has_nan`. Its length depends on the entry count, so `state_bytes` is
asked again after each call. The ring position is not stored: a restored
deque starts at slot `0`.

`set_state` checks every field before it writes any. The entry count must fit
the capacity `2W+1`, and it must be the count the header's size implies. The
window arithmetic is modular: `next - start` is the number of samples since
the window began, and `seen` must equal `min(next - start, W+1)`. Each entry
sits in `[next-1-2W, next-1]` and inside the window, and entries step forward
by at most `2W`. Values do not rise along the deque. A NaN record lies inside
the window. Each of these checks has a test that refuses the blob with the
check removed from the object.

## 10. Tests

Each test names the case it rejects.

- **Block invariance.** Random block sizes give the same peaks, bit for bit.
    Rejects a rule that reads across a block boundary.
- **Resume.** A stream split at every index, saved, restored into a new object
    and continued, emits the peaks of the unsplit stream, bit for bit. Rejects
    a blob that forgets the window, the NaN record, the floor or an entry.
- **State refusals.** A clobbered magic, a blob for another `W`, a count above
    the capacity, a count whose size aliases the valid one (`2^30` entries
    claim the same 32-bit size), entries whose values rise, and a NaN record
    outside the window each give `DP_ERR_INVALID`, and the object is left as
    it was. Rejects each check removed from `set_state`.
- **Floor in the blob.** A floor set before a save is restored, and the
    restored object judges its next samples against it.
- **Brute force.** Random streams agree with an `O(n * W)` reference that
    applies §2 literally.
- **Plateau.** `[5, 7, 7, 7, 3]` at `W = 1` emits one peak, at the first `7`.
    Rejects a rule emitting the last of a plateau.
- **Two-candidate case.** §2.1 at `W = 2` emits `{(1, 8)}`. Rejects greedy.
- **NaN blocks, on each side.** A candidate with a NaN at distance `d` from it
    is blocked for `d <= W`, on both sides. Cases: left and right, distance `1`
    up to `W`, and distance `W+1` (not blocked). Rejects an object that ignores
    NaN, and one that blocks at `W+1` or `W-1`.
- **NaN run.** A run of NaNs of length `W` blocks every candidate in the run's
    reach, and emits nothing from the run.
- **NaN with floor.** With `floor` set, a NaN still blocks an above-floor
    candidate, and the NaN is never a peak.
- **Floor exactness, mid-stream.** Write the floor at a random point in a
    random stream, and compare the output with the §5 masked reference built with
    the per-sample floor, bit for bit. A stream entirely below the floor emits
    nothing. Rejects a floor applied to the whole stream, or applied only at
    `create`.
- **`W = 0`.** Every sample above the floor is a peak, with zero latency.
- **`W` larger than the stream, with flush.** With `n < W`, `flush` emits at
    most one peak, and it is the maximum if that is above the floor.
- **Flush, then continue.** After `flush`, samples have no left neighbours. A
    second `flush` emits nothing. Rejects a closed state, or a window carried over
    the flush.
- **Wrap.** The index is set near `UINT64_MAX` through the state blob. The
    output matches the stream started at `0`, shifted. The test saves
    mid-stream at the wrapped index, after one sample and after four, and
    restores both. Rejects a comparison that is not an unsigned difference,
    and a `start` saved truncated to 32 bits.
- **Refusal.** `max_out` below the bound returns `SIZE_MAX` and consumes
    nothing; a retry with a larger buffer gets the same output.
- **Burst boundary.** Synthetic, §13: the test sweeps `W` on both sides of the
    condition.
- **Picker side by side.** The driver of §6 against the old scan on random,
    constructed, edge-plateau, `min_db`-tie, and NaN inputs (NaN at random
    positions, including adjacent runs). Outputs must match as a multiset, with
    bit-exact floats. The old scan is deleted only after this test is green, in
    a separate commit.
- **Sabotage.** Flip the tie rule; drop the NaN barrier; drop the expiry step.
    Each must turn the named test red.

## 11. Python surface

The object is the `nms` entry of `objects` in `modules/detection.toml`, beside
`lockdet` and `syncword`. Its methods follow the `RateConverter` declaration:
`nogil = true`, `variable_output = true`, `pass_capacity = true`.

- `NMS(half_width, floor=-inf)`, with `half_width` a non-negative integer.
- `update(x)` takes a 1-D `float32` array of any length and returns
    `(indices, values)`, a `uint64` array and a `float32` array, of exactly the
    emitted length. A non-`float32` input is refused with `TypeError`, as the
    wrong-dtype output buffer is for `Ddcr`.
- `flush()` returns the same pair, with at most one entry.
- `floor`, a read-write float property. A write applies to samples that arrive
    after it (§5).
- `half_width`, a read-only property: the `W` the object was created with.
- `reset()`, and `state_bytes()`, `get_state()`, `set_state(bytes)`, with
    `serializable = "true"`.

**No refusal reaches Python.** The wrapper calls `dp_nms_update_max_out(s, n)`,
allocates the two output arrays at that size, and passes it as `max_out`. The C call therefore cannot be refused. The wrapper trims the
arrays to the returned count.

**Concurrency.** Until the just-makeit pin bump tracked in #3746 lands, a second concurrent caller on one `NMS`
object gets what the generated glue of `RateConverter` and `FFT2D` gives today:
the call enters the kernel with no per-object lock, and `jm_inflight_enter` and
`jm_inflight_leave` only make teardown wait for in-flight calls
(`native/src/resample/resample_ext_RateConverter.c:157-161`,
`native/src/spectral/spectral_ext_fft2d.c:207-211`), so the two calls run at once
and the outcome is whatever the kernel's own state allows, which for this
object is undefined. Item 7 adds `exclusive = true` to `NMS` along with the
other objects. The key comes in a just-makeit release newer than the pinned
one; adopting it is the just-makeit pin bump tracked in #3746.

## 12. Benchmark

The values are filled in by the build, not by this page, and the rows are fixed
here so they cannot be chosen after the fact.

| row   | stream                                    | `W` | floor          | ns/sample | MSa/s |
| ----- | ----------------------------------------- | --- | -------------- | --------- | ----- |
| H0    | exponential noise, peaks rare             | 8   | CFAR threshold | —         | —     |
| H0    | the same stream                           | 0   | CFAR threshold | —         | —     |
| dense | every sample above floor, alternating     | 1   | `-inf`         | —         | —     |
| dense | every sample above floor, rising          | 64  | `-inf`         | —         | —     |
| worst | one sample pops the whole deque, repeated | 64  | `-inf`         | —         | —     |

Measured with the C harness in `native/benchmarks/`, CPU governor pinned to
`performance`. The H0 rows show that noise below the floor costs no more than a
compare and an index advance, which is the "zero overhead under noise" claim.
The dense rows test "lightweight".

## 13. Burst separation

Let a burst be `L` hops long, repeating every `P` hops (`P = L` at 100 % duty).
Two conditions make the object emit one peak per burst.

1. **Separation.** The maxima of two bursts are `P` apart, and each must lie
    outside the other's window, so `W < P`.
1. **Shoulder suppression.** Each spurious maximum on a shoulder must lie within
    `W` of the burst's maximum, so that it is beaten. Call the largest such offset
    `d_r`; then `W >= d_r`.

The window is `d_r <= W <= P-1`. A monotone shoulder has no spurious maxima, so
`d_r = 0` and any `W >= 1` separates it.

**The issue's claim is conditional and not yet shown.** Back-to-back bursts at
up to 100 % duty separate with zero double-triggers on high-SNR shoulders only
if `d_r < L`. At 100 % duty the window `d_r <= W <= L-1` is empty when
`d_r >= L`. Nothing on this page measures `d_r` or `L` on real captures. That
belongs to item 5's design, not item 4's.

**Worked example (synthetic, not measured).** `L = 8`, `P = 8`, shoulder offset
`d_r = 3`: the window is `3 <= W <= 7`. At `W = 2` the shoulder double-triggers;
at `W = 3` one peak per burst; at `W = 8` the smaller burst is lost. The
synthetic test runs these cases.

| quantity                      | value | source       |
| ----------------------------- | ----- | ------------ |
| `L`, burst length (hops)      | —     | not measured |
| `P`, burst period (hops)      | —     | not measured |
| `d_r`, shoulder offset (hops) | —     | not measured |

## 14. Unknowns

- **`L`, `P`, `d_r` on the issue's captures.** Blank until measured, in item 5.
