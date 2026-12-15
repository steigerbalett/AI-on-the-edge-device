# Parameter `LeakSource`
Default Value: `auto`

ROI that is watched by the leak detection. `auto` (or empty): the finest ROI of this number (the last analog pointer, without pointers the last digit).

Any digit or analog ROI can be given, also one of another number: `<NUMBER>.<ROI>` (e.g. `main.ana4`) or only the ROI name (e.g. `ana4`). This is useful if the finest pointer is covered or can not be used for the value: define a second number (e.g. `leak`) with only this ROI or with the turning star of the meter as analog ROI and set `LeakSource` to it (e.g. `leak.ana1`).

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.LeakSource`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
