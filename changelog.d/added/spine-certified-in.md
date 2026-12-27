- **`make spine-check` takes a claim certified once for several objects**: a
    commit's `Spine-same: Certify <object>: certified in <report>, <limit>` is
    accepted when the branch changes that report, the report names the object
    and holds the limit, and the limit is new and names the object itself. It
    is refused with what is missing
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
