# Parameter `PublishLeak`
Default Value: `true`

!!! Warning
    This is an **Expert Parameter**! Only change it if you understand what it does!

Send the binary sensor of the leak detection, only for numbers with `<NUMBER>.LeakDetection = true`: `<MainTopic>/<NUMBER>/leak` is `true` while a leak is suspected, else `false` (Home Assistant binary sensor "Leak", device class moisture). The times of the leak detection are switched separately with `PublishLeakTimes`.

With `false` the topics are no longer sent, values retained before are deleted on the broker once, and with Homeassistant Discovery the entities are removed in Home Assistant. The value of the number (`<MainTopic>/<NUMBER>/value`) is always sent. The web UI and the REST API are not affected.

!!! Note
    A change of this parameter needs a reboot.
