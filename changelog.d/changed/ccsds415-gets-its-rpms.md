- **The C++ 415 project installs what it needs.** `make install-deps` gets
    doppler's two RPMs from the release, the compiler, and Python with
    matplotlib for `make plot`, on Fedora and EL8. With no doppler, or with
    another release series than the project's, the build stops with one message
    that names both versions and what to run.
    ([The project](docs/example-projects/rpm-consumer/ccsds-415.md))
