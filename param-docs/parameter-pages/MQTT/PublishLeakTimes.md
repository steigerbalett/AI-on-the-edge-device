# Parameter `PublishLeakTimes`
Default Value: `true`

!!! Warning
    This is an **Expert Parameter**! Only change it if you understand what it does!

Send the times of the leak detection, only for numbers with `<NUMBER>.LeakDetection = true`:

- `<MainTopic>/<NUMBER>/leak_moving_hours`: hours the leak source has been moving without a standstill, 0 = standing still (sensor "Leak Moving Time")
- `<MainTopic>/<NUMBER>/leak_low_flow_hours`: hours of it at a small flow (`LeakMaxRate`), a leak needs at least `LeakTime / 2` (sensor "Leak Low Flow Time")

The leak is reported when `leak_moving_hours` reaches `LeakTime` and `leak_low_flow_hours` reaches `LeakTime / 2`. The binary sensor "Leak" is switched separately with `PublishLeak`.

With `false` the topics are no longer sent, values retained before are deleted on the broker once, and with Homeassistant Discovery the entities are removed in Home Assistant. The value of the number (`<MainTopic>/<NUMBER>/value`) is always sent. The web UI and the REST API are not affected.

!!! Note
    A change of this parameter needs a reboot.
