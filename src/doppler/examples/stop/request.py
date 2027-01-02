import numpy as np

from doppler.stream import CF32, Requester

question = np.zeros(1024, np.complex64)
with Requester("nats://127.0.0.1:4222/ask", CF32) as line:
    while True:
        line.send(question)
        try:
            answer, header = line.recv(timeout_ms=2000)
        except TimeoutError:
            continue  # nobody there yet, or one that died: ask again
        print(len(answer), flush=True)
