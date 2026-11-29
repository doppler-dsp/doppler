- **`Resampler` takes a second bank and returns the paired output.**
    `Resampler(rate, bank=..., dbank=...)` attaches an optional second bank
    of the first's shape. `execute_ctrl_pair(x, ctrl)` returns
    `(y, dy, arm)`: the output, the second bank's value read at the same
    arm over the same delay line, and that arm's index. This is what the
    derivative-bank timing detector reads (ratesync-timing.md §9.1).
