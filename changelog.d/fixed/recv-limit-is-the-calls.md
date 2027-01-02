- **In Python, `recv()` without a limit waits without end**, as its text says. It
    kept the limit of the call before: after `recv(timeout_ms=100)`, a bare
    `recv()` also gave up after 0.1 s. This holds for `Subscriber`, `Pull`,
    `Requester` and `Replier`. **What to do:** if your program sets a limit once and
    then calls `recv()` bare, pass `timeout_ms` to every call that shall have one
    ([#4344](https://github.com/doppler-dsp/doppler/issues/4344)).
