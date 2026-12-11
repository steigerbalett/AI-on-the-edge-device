# Parameter `MaxRateType`
Default Value: `RateChange`

Defines if the **Change Rate** is calculated as the difference between the last two readings (`AbsoluteChange` = difference) or
as the difference normalized to the interval (`RateChange` = difference per minute).

`RateChange` is recommended: with `AbsoluteChange` the difference keeps growing while readings are rejected or the device
is offline, and then every following reading is rejected, too. Example water meter in m³: a household draws at most about
20-30 l/min (0.02-0.03 m³/min), so `MaxRateValue = 0.05` with `RateChange` passes real consumption and still rejects a
digit that is misread by one (0.1 m³ within 30 s = 0.2 m³/min).

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.MaxRateType`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
