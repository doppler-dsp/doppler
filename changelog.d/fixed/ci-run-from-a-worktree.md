- **`make ci-run` gives CI's verdict from a git worktree too.** A
    worktree's `.git` names the repo's git dir by a host path the container
    did not have, so git failed inside it and the leak check misread
    gitignored build files as leaks. The container now mounts that dir.
