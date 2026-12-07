- **AsyncDsssReceiver's demodulator times on DTTL from create.** The
    decision-directed detector replaces Gardner, with no handover: the loop
    sits behind the pre-despread carrier loop, so its decisions are good from
    the first symbol. The state blob packs the detector as a reject key, so a
    blob from the other detector is refused (AsyncDsssReceiver v26, MpskReceiver
    v8, RateSync v4).
