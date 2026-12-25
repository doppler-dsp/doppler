---
description: "How doppler's issues are ordered: six tier labels by the harm an issue does, with a live list for each"
---

# Open issues, by the harm they do

Every open issue carries one tier label. The tier says what kind of harm the
issue does, not how old it is or how long it would take. Work starts at tier 0.

| Tier                                                                                                                                                                          | What it means                                                                                                                                     |
| ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------- |
| [tier 0: breaks for a user](https://github.com/doppler-dsp/doppler/issues?q=is%3Aissue%20is%3Aopen%20label%3A%22tier%200%3A%20breaks%20for%20a%20user%22)                     | Someone can reproduce it through an interface they use: a crash, a wrong result, a race, a link failure, or a page or stub that sends them wrong. |
| [tier 1: a gate that does not gate](https://github.com/doppler-dsp/doppler/issues?q=is%3Aissue%20is%3Aopen%20label%3A%22tier%201%3A%20a%20gate%20that%20does%20not%20gate%22) | A check that passes when it should fail, fails when it should pass, or never runs.                                                                |
| [tier 2: a claim nothing measures](https://github.com/doppler-dsp/doppler/issues?q=is%3Aissue%20is%3Aopen%20label%3A%22tier%202%3A%20a%20claim%20nothing%20measures%22)       | A header, report or design page states a number or a behavior that no test or measurement establishes, or that no longer holds.                   |
| [tier 3: measured cost](https://github.com/doppler-dsp/doppler/issues?q=is%3Aissue%20is%3Aopen%20label%3A%22tier%203%3A%20measured%20cost%22)                                 | Time, memory or size lost, with the measurement in the issue.                                                                                     |
| [tier 4: cannot be reached](https://github.com/doppler-dsp/doppler/issues?q=is%3Aissue%20is%3Aopen%20label%3A%22tier%204%3A%20cannot%20be%20reached%22)                       | A capability that a caller cannot get to, or that nothing tells them exists.                                                                      |
| [tier 5: convergence and hygiene](https://github.com/doppler-dsp/doppler/issues?q=is%3Aissue%20is%3Aopen%20label%3A%22tier%205%3A%20convergence%20and%20hygiene%22)           | Duplicates to merge, names, layout, tooling and upkeep.                                                                                           |

Each link is the live list on GitHub. An issue without a tier shows up in
[issues with no tier](https://github.com/doppler-dsp/doppler/issues?q=is%3Aissue%20is%3Aopen%20-label%3A%22tier%200%3A%20breaks%20for%20a%20user%22%20-label%3A%22tier%201%3A%20a%20gate%20that%20does%20not%20gate%22%20-label%3A%22tier%202%3A%20a%20claim%20nothing%20measures%22%20-label%3A%22tier%203%3A%20measured%20cost%22%20-label%3A%22tier%204%3A%20cannot%20be%20reached%22%20-label%3A%22tier%205%3A%20convergence%20and%20hygiene%22), which should be empty.

## Filing an issue

Add the label when you file it:

```sh
gh issue create --label "tier 2: a claim nothing measures"
```

If two tiers fit, use the lower number. When the harm turns out to be
different, change the label, so that an issue always has exactly one.
