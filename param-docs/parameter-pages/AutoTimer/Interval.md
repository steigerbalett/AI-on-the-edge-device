# Parameter `Interval`
Default Value: `0.5` (30 seconds)

Unit: in `config.ini` minutes (decimal values are allowed, e.g. `0.5` = 30 seconds, minimum `0.1` = 6 seconds).
The configuration page shows and takes the interval in **seconds** and converts it.

Interval in which the Flow (Digitization Round) is run.
It will run immediately on startup.

- With [`SynchronizeToClock`](SynchronizeToClock.md) (default) the next rounds start at the multiples of the interval on the clock,
  e.g. `60` seconds at every full minute (hh:mm:00), `20` seconds at :00, :20 and :40.
- With `SynchronizeToClock = false` the next round starts the given interval after the start of the last round.

If a round takes longer than this interval, the next round gets postponed until the current round completes (with
`SynchronizeToClock` to the next free slot on the clock).

If the flow gets started by a MQTT message or the REST API call, the interval automatically gets reset.

!!! Note
    If you want the flow to be disabled, set an interval which is high enough (eg. 1440 = 24h).

With [`FastMode`](FastMode.md) and [`Continuous`](Continuous.md) enabled, the interval is ignored and the rounds run back to back.
