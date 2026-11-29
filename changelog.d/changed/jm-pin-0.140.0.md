- **just-makeit pin 0.139.1 → 0.140.0.** Setting any scalar field on a
    `Synth` now drops its generator. If you assign a field after
    `steps()`, the samples restart under the new value, as from a fresh
    synth (gh-2758). `wfm_compose`'s setters wait for a GIL-free call on
    the same object to finish before they apply (gh-2272). An empty 2-D
    array init param now means absent (gh-2945), as in `CarrierAcq`'s
    `psd_template` and the wfm and wlan frame bindings. A manifest that
    lists an object with no table is refused (gh-2927).
