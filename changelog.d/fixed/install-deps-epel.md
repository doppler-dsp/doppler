- **`make install-deps` works on AlmaLinux 8 and the rest of the RHEL
    family.** `ccache` and `patchelf` are in EPEL there, which is added first
    now, and never on Fedora. The NATS download no longer needs a newer `curl`
    than EL8's, nor the uv pin a Python (#4250).
