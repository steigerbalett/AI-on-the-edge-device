# Parameter `LeakMode`
Default Value: `value`

How a movement of the leak source ROI is detected:

- `value`: the reading of the ROI changed by at least 0.2 (a digit of a `dig-class11` model by 1) since the last detected movement. Good for the finest analog pointer or a continuously turning last digit.
- `pixel`: the image of the ROI differs from the image of the previous round (after matching brightness and contrast, camera noise does not count). Good for the turning star (flow indicator) of a water meter, it moves already at a very small flow. The ROI does not need to be readable. The star only shows *that* water flows, not how much: the amount comes from the value of the number (`LeakMaxRate`), so the number itself must be read correctly.

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.LeakMode`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
