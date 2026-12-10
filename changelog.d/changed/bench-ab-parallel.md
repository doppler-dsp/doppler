- **`make bench-ab PARALLEL=1` runs A and B at the same time and judges
    each pass's B / A ratio.** A and B each run on one physical core of a
    pair of one core class, so a relative time compares two sides at one
    instant; the verdict is the median of the K paired ratios (K at least
    4\) against a 5% floor, with one median per core class. A row that
    declares `threads=<N|all>` is listed unpaired. Each checkout is built
    once, before any timed pass, and the build outputs are checked
    unchanged after the last pass; a run that moves one is refused. The
    sequential mode is unchanged.
