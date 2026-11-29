- **The sweep spot-check timing gate reads each row against its run's
    speed.** A runner that runs the whole sweep slower is no longer read
    as a regression in its smallest rows. `check_validation_times`
    divides each row's ratio by the run's median ratio, and the run's
    speed is printed. `validate_mpsk_receiver_ber`'s entry is raised to
    the cost it has had since its pull-in transient rows were added
    (#3447).
