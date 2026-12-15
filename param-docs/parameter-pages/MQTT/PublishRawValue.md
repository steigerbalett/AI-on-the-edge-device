# Parameter `PublishRawValue`
Default Value: `false`

Send the raw value of every number (topic `<MainTopic>/<NUMBER>/raw`, the field `raw` in the topic `json` and the Home Assistant entity "Raw Value").

The raw value is the reading before the post-processing. It can contain `N` for an unreadable digit (e.g. `00N51.18`) or a misread value that the post-processing rejects. Home Assistant then logs an error for the "Raw Value" sensor or records a wrong value in its statistics.

With `false` (default, also if the parameter is missing in config.ini):

- the topic `raw` is no longer sent, a retained raw value is deleted on the broker once
- the field `raw` is removed from the topic `json`
- with Homeassistant Discovery, the "Raw Value" entity is removed in Home Assistant

See also the other `Publish...` parameters (expert) to choose which topics are sent.

The raw value stays visible on the web UI and in the REST API (`/json`, `/value?all=true&type=raw`).

!!! Note
    A change of this parameter needs a reboot.
