# Parameter `TimeOffsetSeconds`
Default Value: `0`

Unit: seconds

Expert parameter, only with [`SynchronizeToClock`](SynchronizeToClock.md): shifts the clock slots of the rounds, e.g. `10` with a
[`ClockIntervalSeconds`](ClockIntervalSeconds.md) of 60 starts the rounds at hh:mm:10. Useful to spread several devices over the minute.
Values larger than the interval are taken modulo the interval.
