- **A frame description on a continuous DSSS source is sent, not dropped
    (#3083).** `frame=` beside `symbol_rate` was ignored without a word in C,
    Python and scenes, and refused by `wfmgen`. Every face now sends the frames
    one after another, each over the next chunk of the data source. Beside
    `code_only_symbols`/`frame_symbols` it is refused when the description has
    a gap of its own.
