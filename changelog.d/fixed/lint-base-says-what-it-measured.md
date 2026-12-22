- **`issue-link-check` and `changelog-check` say what they measured from,
    and refuse a base the branch's own history proves is old**: each prints
    the ref, its commit and date, and how many commits that makes the
    branch's. When the branch was created on or rebased onto a commit newer
    than the clone's `origin/main`, the gate fails and names the commits it
    would otherwise have judged as the branch's, instead of passing on
    main's own `Closes` lines
    ([#3912](https://github.com/doppler-dsp/doppler/issues/3912)).
