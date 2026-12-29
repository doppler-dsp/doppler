#!/usr/bin/env python3
"""A message in BCH codewords, damaged and read back.

The default code of ``doppler.coding.Bch`` takes 56 bits and sends 64. Every
codeword of a random message gets one bit error at a random place, and the
message comes back. With two errors in a codeword the decoder refuses it.
"""

import numpy as np

from doppler.coding import Bch, Hamming

rng = np.random.default_rng()

code = Bch()  # CCSDS 231.0-B-4: (63,56), sent as 64 bits
message = rng.integers(0, 256, 98, dtype=np.uint8)  # 14 codewords of 7 octets
info = np.unpackbits(message).reshape(-1, code.k)
sent = np.array([code.encode(row) for row in info])
print(f"{message.size} octets in {len(sent)} codewords of {code.length} bits")

got = sent.copy()
hit = rng.integers(0, code.n, len(got))
got[np.arange(len(got)), hit] ^= 1  # one error in every codeword
results = [code.decode(word) for word in got]  # corrected in place
assert results == [1] * len(sent)
assert (np.packbits(got[:, : code.k]) == message).all()
print("one bit wrong in each codeword: all corrected, the message is right")

a, b = rng.choice(code.n, 2, replace=False)
word = sent[0].copy()
word[[a, b]] ^= 1
assert code.decode(word) == -1
print(f"bits {min(a, b)} and {max(a, b)} of one codeword wrong: refused")

# A Hamming code needs only its number of parity bits.
hamming = Hamming(parity=4)
word = hamming.encode(rng.integers(0, 2, hamming.k, dtype=np.uint8))
word[4] ^= 1
assert hamming.decode(word) == 1
print(f"Hamming ({hamming.n},{hamming.k}): one bit corrected")
