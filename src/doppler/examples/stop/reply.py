from doppler.stream import CF32, Replier

with Replier("nats://127.0.0.1:4222/ask", CF32) as line:
    while True:
        question, header = line.recv()
        line.send(question)
