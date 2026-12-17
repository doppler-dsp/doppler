- **`dp_ddc_create()` and `dp_ddcr_create()` take a third argument,
    `compensate`.** A C caller adds `, 0` to keep today's output exactly
    (`dp_ddc_create(f, r)` becomes `dp_ddc_create(f, r, 0)`, and the same
    for `dp_ddcr_create`); `1` flattens a CIC plan's channel (#1571).
    Python is unaffected: `DDC` and `Ddcr` default `compensate=0`.
