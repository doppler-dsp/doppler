from doppler.wfm import Reader

with Reader("recording.blue") as capture:
    for block in capture.stream(follow=True):
        print(len(block), flush=True)
print("The recorder has closed the file.")
