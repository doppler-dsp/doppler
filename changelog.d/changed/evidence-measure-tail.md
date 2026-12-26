- **`make evidence-check` refuses a `measure` whose failure is hidden.**
    `<script> measure || true` counted as taking the data again. `measure`
    may now be followed by plain arguments only, so `; true` and a pipe are
    refused as well (#4112).
