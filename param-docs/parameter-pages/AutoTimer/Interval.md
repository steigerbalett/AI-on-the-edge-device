# Parameter `Interval`
Default Value: `0.5`

Unit: Minutes (decimal values are allowed, e.g. `0.5` = 30 seconds, minimum `0.1`)

Interval in which the Flow (Digitization Round) is run.
It will run immediately on startup and then the next time after the given interval.
If a round takes longer than this interval, the next round gets postponed until the current round completes.

If the flow gets started by a MQTT message or the REST API call, the interval automatically gets reset.

!!! Note
    If you want the flow to be disabled, set an interval which is high enough (eg. 1440 = 24h).

With [`FastMode`](FastMode.md) and [`Continuous`](Continuous.md) enabled, the interval is ignored and the rounds run back to back.
