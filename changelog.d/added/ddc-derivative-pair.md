- **`Ddc` and `Ddcr` can build their matched filter on the optimum arms
    and return the derivative pair (C).**
    `dp_ddc_create_matched_scaled()` and `dp_ddcr_create_matched_scaled()`
    take the arm kind. `dp_ddc_execute_ctrl_push_pair()` and
    `dp_ddcr_execute_ctrl_push_pair()` return each output's derivative,
    arm and unit-noise factor, which a derivative-bank timing detector
    reads. `dp_ddc_has_derivative()` and `dp_ddcr_has_derivative()` say
    whether the tables are present. Each call passes through to
    RateConverter's own pair. The Python face is #3450.
