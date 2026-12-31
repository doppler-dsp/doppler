- **A request that nobody replies to says so.** `Requester.recv()` raised
    "Receive error"; it now names the address and what to do: start the
    `Replier` first, then send again. In C that is a code of its own,
    `DP_ERR_NO_REPLIER`. A send whose server is gone says that too, instead of
    "Insufficient Buffer"
    ([#4269](https://github.com/doppler-dsp/doppler/issues/4269)).
