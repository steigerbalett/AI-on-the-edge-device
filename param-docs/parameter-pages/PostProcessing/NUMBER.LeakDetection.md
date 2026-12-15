# Parameter `LeakDetection`
Default Value: `false`

Warns about a probable leak (dripping tap, running toilet, leaking pipe). A leak is reported if

1. the leak source ROI has been moving continuously for `LeakTime` hours, without a standstill of at least `LeakStillTime` minutes, and
2. at least half of this time the meter moved at a small flow (rate of the value up to `LeakMaxRate`).

Normal consumption has pauses (e.g. at night), a leak does not. Long regular consumption without pauses (garden, washing) has a large flow and is not reported, see `LeakMaxRate`.

A suspected leak is reported:

- MQTT: topic `<MainTopic>/<NUMBER>/leak` (`true` / `false`) and the field `leak` in the topic `json`
- Home Assistant Discovery: binary sensor "Leak" (device class `moisture`)
- REST API `/json` (`leak`, `leak_moving_hours`), Webhook (`leak`), log file (warning) and the Overview page

The leak state starts again after a reboot. A change of the Home Assistant entity needs a reboot (it is announced when MQTT connects).

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.LeakDetection`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
