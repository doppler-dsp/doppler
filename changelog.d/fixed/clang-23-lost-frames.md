- **`FrameReader` and the receivers give out every good frame when doppler is
    built with Clang 23.1.** That compiler turned `FrameReader`'s loop into
    wrong code: it dropped up to one good frame in five and counted none of them as
    bad. doppler's build now turns the optimizer pass at fault off. Built with
    gcc or an older Clang it was right, and so were the published packages
    ([#4318](https://github.com/doppler-dsp/doppler/issues/4318)).
