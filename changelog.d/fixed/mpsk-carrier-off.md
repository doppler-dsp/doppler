- **`MpskReceiver` keeps its gain control when its carrier loop is off.** With
    `bn_carrier = 0` the gain control stopped too, and the timing loop then saw
    the raw input level. It now follows the loops that are on, and
    `settle_time` counts only the timing loop instead of reading infinity. With
    both loops on, nothing changes. [Turning the carrier loop off](https://doppler-dsp.github.io/doppler/guide/tracking-loops/)
    is in the guide (#982).
