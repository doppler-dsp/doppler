- **A new `Subscriber` no longer misses the first frames, without a word.**
    Creating one returned before the server knew of it, and what was sent in
    that moment was lost: 47 of 100 first frames in a test that sends at once. A
    new `Replier` missed first requests the same way. Both now return when the
    server knows them, one round trip later; if it does not answer within 2 s
    that is an error ([#4273](https://github.com/doppler-dsp/doppler/issues/4273)).
