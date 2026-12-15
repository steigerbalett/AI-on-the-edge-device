# Parameter `PublishRate`
Default Value: `true`

!!! Warning
    This is an **Expert Parameter**! Only change it if you understand what it does!

Send `<MainTopic>/<NUMBER>/rate` (unit per minute) and `rate_per_time_unit` (unit per minute or hour, depending on `MeterType`) and the Home Assistant entity "Rate".

With `false` the topics are no longer sent, values retained before are deleted on the broker once, and with Homeassistant Discovery the entities are removed in Home Assistant. The value of the number (`<MainTopic>/<NUMBER>/value`) is always sent. The web UI and the REST API are not affected.

!!! Note
    A change of this parameter needs a reboot.
