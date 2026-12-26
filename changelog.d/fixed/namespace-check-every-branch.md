- **`make namespace-check` reads every `#if` branch for every kind of name.**
    A type, tag, enum value or variable without the `dp_` / `DP_` prefix was
    not reported when it sat in a branch the build machine does not compile,
    such as Windows'. No such name was in the headers (#4115).
