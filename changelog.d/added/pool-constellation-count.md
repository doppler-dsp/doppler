- **The pool's scene has real orbits.** `scripts/starlink_orbits.py` reduces
    public element sets to two small tables, and
    `validate_async_dsss_pool_constellation` counts from them how often two of
    375 satellites on one code meet in code phase over one station.
    `validate_async_dsss_pool_scene --window` runs a window of them over the
    pool. See `docs/design/pool-constellation-scene.md`.
