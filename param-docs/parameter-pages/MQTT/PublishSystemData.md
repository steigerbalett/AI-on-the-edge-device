# Parameter `PublishSystemData`
Default Value: `true`

!!! Warning
    This is an **Expert Parameter**! Only change it if you understand what it does!

Send the system values sent every round: `uptime`, `freeMem`, `freeMemInternal`, `largestBlockInternal`, `wifiRSSI`, `CPUtemp` (and their Home Assistant entities). The connection state, MAC, IP, hostname, firmware version and interval are always sent.

With `false` the topics are no longer sent, values retained before are deleted on the broker once, and with Homeassistant Discovery the entities are removed in Home Assistant. The value of the number (`<MainTopic>/<NUMBER>/value`) is always sent. The web UI and the REST API are not affected.

!!! Note
    A change of this parameter needs a reboot.
