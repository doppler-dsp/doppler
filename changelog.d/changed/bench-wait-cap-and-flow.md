- **The release benchmark wait is one hour, and the method has a diagram.**
    Release step 2b's wait loop is 30 polls of 120 s, sized from a measured
    run (the longest of three group runs in the bench image took 27 min
    43 s), where it was 3 h derived from the older five-pass run. The
    benchmarking guide's "A release set, end to end" gains a flow diagram
    from the commit to the tag.
