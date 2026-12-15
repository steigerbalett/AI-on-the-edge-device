# Parameter `LeakSource`
Default Value: `auto`

ROI that is watched by the leak detection. `auto` (or empty): the star ROI of this number if one is drawn (see `LeakStar`), otherwise the finest ROI of this number (the last analog pointer, without pointers the last digit). `star`: the star ROI (`LeakStar`), its image is compared with the previous round (like `LeakMode = pixel`).

Any digit or analog ROI can be given, also one of another number: `<NUMBER>.<ROI>` (e.g. `main.ana4`) or only the ROI name (e.g. `ana4`). This is useful if the finest pointer is covered or can not be used for the value. For the turning star of the meter use the star ROI (`LeakStar`, Settings → Leak Star ROI) instead of an extra number.

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.LeakSource`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
