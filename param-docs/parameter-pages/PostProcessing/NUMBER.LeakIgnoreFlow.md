# Parameter `LeakIgnoreFlow`
Default Value: `auto`

Only for `LeakMode = pixel`: star rule without flow check. If enabled, a star that turns for `LeakTime` without a standstill of `LeakStillTime` is reported as leak, the flow (`LeakMaxRate`) is not checked. Long regular consumption without a pause (garden, washing) is then reported as leak as well.

- `auto` (default): enabled if the number has no 4th analog ROI. The value is then too coarse to tell a leak from regular consumption by its flow.
- `true`: always star rule without flow check
- `false`: always with flow check

The config page shows the result of `auto` as checkbox. Saving writes `true` or `false`.

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.LeakIgnoreFlow`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
