# Parameter `Continuous`
Default Value: `false`

Only effective together with [`FastMode`](FastMode.md).

The next round starts right after the previous one, so the meter is read as often as possible.
[`Interval`](Interval.md) is ignored, except for the flow watchdog, which still uses it.

!!! Note
    Every round writes the data log and publishes via MQTT. With rounds every few seconds this gives many entries per day on the SD card and in Home Assistant.
