from doppler.wfm import Composer, Segment, Writer

scene = Composer(Segment("tone", fs=1e6, num_samples=65536), continuous=True)
with Writer("recording.blue", 1e6, file_type="blue") as capture:
    for block in scene.stream(realtime=1e6):
        capture.write(block)
