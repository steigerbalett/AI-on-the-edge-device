# Parameter `SynchronizeToClock`
Default Value: `false`

Expert parameter.

`true`: the rounds start at the multiples of [`ClockIntervalSeconds`](ClockIntervalSeconds.md) on the clock, e.g. with
60 seconds always at hh:mm:00, with 900 seconds at :00, :15, :30 and :45. The readings have the same distance and fit
to minute or hour values (rate, leak times, Home Assistant statistics). A slot that was missed because a round took
longer is skipped. [`Interval`](Interval.md) is not used then.

`false`: the next round starts [`Interval`](Interval.md) after the start of the last round.

As long as the time is not set (no NTP server reached yet), the rounds start `ClockIntervalSeconds` after the last start.
[`TimeOffsetSeconds`](TimeOffsetSeconds.md) shifts the slots.
Ignored with [`FastMode`](FastMode.md) and [`Continuous`](Continuous.md).
