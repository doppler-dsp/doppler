import numpy as np

from doppler.dsss import Ccsds415Pool
from doppler.wfm import Gold

pool = Ccsds415Pool(Gold().generate(1023), n_receivers=10)
samples = np.zeros(1_100_000, np.complex64)  # 0.1 s; yours go here
while True:
    held = pool.push(samples)
    print(held, "signals", flush=True)
