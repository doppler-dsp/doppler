- **`jrx get-doppler` finds the latest release without GitHub's API**, which
    refuses an address after 60 requests an hour, so a shared one often got
    `curl: (22) ... 403` and nothing else. A failed lookup, download or
    extraction now says why and what to do next, and leaves the
    previous install in place
    ([#3548](https://github.com/doppler-dsp/doppler/issues/3548)).
