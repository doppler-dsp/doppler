- **`FFT.execute_many` on one strided complex float column of 512 points or
    more no longer trails a loop that copies the column itself.** It took up
    to 1.6 times as long on x86-64 (#3951). The bins are unchanged.
