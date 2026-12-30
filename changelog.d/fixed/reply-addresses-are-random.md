- **On Windows, processes started together could get each other's replies.** Two
    that opened their first connection in the same millisecond listened at the
    same reply address. A `Requester` could then return the answer meant for the
    other, and a `Push` could report a message as stored that was not. Reply
    addresses now come from the system's random source, one per connection
    ([#4277](https://github.com/doppler-dsp/doppler/issues/4277)).
