- **An answer that comes late is no longer taken for the next question's.** After one
    answer later than a `Requester`'s time limit, every `recv()` returned the reply to the
    question before, with no error. Now, after a `recv()` that waited and got no answer, a
    new `send()` throws away the answers to everything sent before it
    ([#4342](https://github.com/doppler-dsp/doppler/issues/4342)).
