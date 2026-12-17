# Parameter `Interval`
Default Value: `0.5` (30 seconds)

Unit: in `config.ini` minutes (decimal values are allowed, e.g. `0.5` = 30 seconds, minimum `0.1` = 6 seconds).
The configuration page shows and takes the interval in **seconds** and converts it.

Interval in which the Flow (Digitization Round) is run: the next round starts the given interval after the start of
the last round. It will run immediately on startup.
If a round takes longer than this interval, the next round gets postponed until the current round completes.

Not used with [`SynchronizeToClock`](SynchronizeToClock.md) (expert): then [`ClockIntervalSeconds`](ClockIntervalSeconds.md)
is used and the field is greyed out on the configuration page.

If the flow gets started by a MQTT message or the REST API call, the interval automatically gets reset.

!!! Note
    If you want the flow to be disabled, set an interval which is high enough (eg. 1440 = 24h).

With [`FastMode`](FastMode.md) and [`Continuous`](Continuous.md) enabled, the interval is ignored and the rounds run back to back.
