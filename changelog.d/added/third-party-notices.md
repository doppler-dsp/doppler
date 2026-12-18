- **`THIRD_PARTY_NOTICES`** ships in every wheel, the sdist, the C install and
    the vcpkg port. It is generated from `vendor/components.toml`, the one
    declaration of every vendored component's upstream, revision, license,
    local changes and build option, and `make vendor-notices-check` fails when
    the tree and the declaration disagree
    ([#3753](https://github.com/doppler-dsp/doppler/issues/3753)).
