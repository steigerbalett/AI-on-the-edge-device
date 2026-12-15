# Parameter `LeakMaxRate`
Default Value: `0.002`

Largest flow (unit of the value per minute, the rate of the number) that counts as leak flow. Default `0.002` = 2 l/min for a meter in m³.

The leak source only shows that the meter moves, regular consumption moves it as well. A leak is therefore only reported if at least half of `LeakTime` the meter moved at a flow up to this value. Long regular consumption (garden, washing machine) has a larger flow and does not count, a tap opened while a leak runs does not reset the detection either.

Rounds without a valid value (no rate) do not count as leak flow.

With `LeakMode = pixel` the flow check can be switched off (`LeakIgnoreFlow`).

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.LeakMaxRate`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
