- **The CI toolchain image's pin hashes each base's own inputs.** Each base
    has its own `CI_IMAGE_SOURCE_HASH_<key>`, over the `bootstrap.toml` groups
    that base installs, so a group one base alone installs moves that base's
    hash and no other. The re-vendored tooling migrates the existing pin with
    `make ci-image-migrate`: no image is rebuilt, and the packager's pin is
    unchanged.
