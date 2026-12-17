# Parameter `ClockIntervalSeconds`
Default Value: `60`

Unit: seconds (minimum 1)

Expert parameter, only with [`SynchronizeToClock`](SynchronizeToClock.md): distance of the rounds on the clock, e.g.
`60` = every minute at hh:mm:00, `20` = at :00, :20 and :40, `900` = every quarter of an hour.
Choose a divisor of 60 (or of 3600) so that the slots stay at the same seconds of every minute (hour).
