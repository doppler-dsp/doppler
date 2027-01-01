- **A request, a reply and `flush()` no longer succeed when the connection broke
    just then.** nats.c reports a success when it could not write its question
    to the server, and that was taken for the server's answer
    ([#4320](https://github.com/doppler-dsp/doppler/issues/4320)).
