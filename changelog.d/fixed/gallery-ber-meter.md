- The `dsss_receiver_demo` and `mpsk_receiver_demo` examples measure their error
    rates with `ber.BerMeter` (#4051). They tried a range of lags and every
    rotation and kept the fewest errors, which made 8PSK look better than it was
    where its carrier loop slips.
