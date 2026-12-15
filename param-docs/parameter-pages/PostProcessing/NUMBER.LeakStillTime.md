# Parameter `LeakStillTime`
Default Value: `15`

Minutes without any movement of the leak source that count as standstill and reset the leak detection. It is automatically at least 2.5 times the time between two rounds.

With `LeakMode = value` the source must move by 0.2 within this time to count as moving: at 15 min a flow of about 0.015 units of the ROI per minute is the lower limit. For smaller leaks use a longer time or `LeakMode = pixel` with the turning star.

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.LeakStillTime`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
