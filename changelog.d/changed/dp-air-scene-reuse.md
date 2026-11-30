- **`test_dp_air`'s unrendered first-chip cases build 44 scenes instead of
    1,320.** Each of the 22 cases moves one scene's start time and checks its
    last start against a new scene. Every start time and sample is kept (#3504).
