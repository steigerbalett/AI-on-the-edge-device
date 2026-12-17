# Parameter `TimeOffsetSeconds`
Default Value: `0`

Unit: seconds

Only with [`SynchronizeToClock`](SynchronizeToClock.md): shifts the clock slots of the rounds, e.g. `10` with an
interval of 60 seconds starts the rounds at hh:mm:10. Useful to spread several devices over the minute.
Values larger than the interval are taken modulo the interval.
