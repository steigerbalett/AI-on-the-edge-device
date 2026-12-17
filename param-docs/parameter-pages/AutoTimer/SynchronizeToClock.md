# Parameter `SynchronizeToClock`
Default Value: `true`

`true`: the rounds start at the multiples of the [`Interval`](Interval.md) on the clock, e.g. with 60 seconds always at
hh:mm:00, with 15 minutes at :00, :15, :30 and :45. The readings have the same distance and fit to minute or hour
values (rate, leak times, Home Assistant statistics). A slot that was missed because a round took longer is skipped.

`false`: the next round starts the interval after the start of the last round (behaviour of older versions).

As long as the time is not set (no NTP server reached yet), the rounds use the interval after the last start.
[`TimeOffsetSeconds`](TimeOffsetSeconds.md) shifts the slots.
Ignored with [`FastMode`](FastMode.md) and [`Continuous`](Continuous.md).
