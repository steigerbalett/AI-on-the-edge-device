# Parameter `PublishChangeAbsolute`
Default Value: `true`

!!! Warning
    This is an **Expert Parameter**! Only change it if you understand what it does!

Send `<MainTopic>/<NUMBER>/rate_per_digitization_round` (change since the last round) and its legacy name `changeabsolut`, and the Home Assistant entity "Change since last Digitization round".

With `false` the topics are no longer sent, values retained before are deleted on the broker once, and with Homeassistant Discovery the entities are removed in Home Assistant. The value of the number (`<MainTopic>/<NUMBER>/value`) is always sent. The web UI and the REST API are not affected.

!!! Note
    A change of this parameter needs a reboot.
