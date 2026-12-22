- **The section-citation gate no longer reads a stray `[` as a link**: a
    half-open interval such as `[-2^-53, 0)` opened a label that ran to an
    unrelated link further down the page, and the gate reported a correct
    citation as pointing at that link's page. The commit hook's docs
    invariants now run the gate too, so a commit that fails it no longer
    reaches a push
    ([#3276](https://github.com/doppler-dsp/doppler/issues/3276)).
