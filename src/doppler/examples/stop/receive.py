from doppler.stream import Subscriber

with Subscriber("nats://127.0.0.1:4222/samples") as source:
    while True:
        try:
            samples, header = source.recv()
        except EOFError:
            break  # the sender has ended, and nothing is missing
        print(len(samples), flush=True)
print("The sender has ended.")
