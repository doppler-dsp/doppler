- The AlmaLinux 8 check of the rpm packages runs in CI on a pinned image with
    the toolchain baked in and no network, instead of downloading about 250 MB
    from a mirror on every run (#2803).
