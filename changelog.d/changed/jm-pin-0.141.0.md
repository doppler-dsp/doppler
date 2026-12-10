- **just-makeit pin 0.140.0 → 0.141.0.** `make bench`'s Python pass
    launches only the files that hold a benchmark (gh-3044); it still runs
    whole, so a Python `GROUP` or `ROW` selection still reports from a full
    pass (just-buildit/just-makeit#3047). The generated bindings take
    collision-free enum table names (gh-2948), with no change to the
    Python surface.
