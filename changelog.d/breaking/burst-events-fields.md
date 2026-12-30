- **The rows of `DsssBurstReceiver.events()` have five more fields**:
    `checked`, `units`, `ok`, `corrected` and `symbols`. Code that writes the
    row type out, or reads each field's name from the receiver as well, has to
    pick the fields it wants by name
    ([#4226](https://github.com/doppler-dsp/doppler/issues/4226)).
