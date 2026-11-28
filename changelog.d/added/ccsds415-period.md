- **One 415.1-B-1 stimulus period, assembled in one call.**
    `dp_ccsds_415_period()` (`doppler/ccsds/ccsds_415_frame.h`) returns the
    gap, the acquisition and start sequences and one TC frame around a given
    data field, or its length alone; the rpm-consumer example sends its
    stimulus through it, and the certification's realistic draw is built on
    it ([#3359](https://github.com/doppler-dsp/doppler/issues/3359)).
