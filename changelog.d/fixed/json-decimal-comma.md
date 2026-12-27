- **JSON files read back in a program whose locale writes a decimal comma.** A
    scene, a SigMF sidecar or a telemetry capture's sidecar with a fraction in it
    was refused there, because the reader stopped at the point
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
