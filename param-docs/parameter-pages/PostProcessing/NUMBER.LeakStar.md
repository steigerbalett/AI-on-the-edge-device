# Parameter `LeakStar`
Default Value: `0 0 0 0` (no star ROI)

Star ROI of the leak detection: `x y dx dy` of an area of the aligned image, e.g. around the small turning star (leak indicator) of a water meter. Draw it on the page Settings → **Leak Star ROI**.

The star ROI is only used by the leak detection: no neural network evaluates it and it does not change the value of the number. Every round its image (scaled to 32 x 32 pixels, brightness corrected) is compared with the previous round. A changed image counts as a movement, like `LeakMode = pixel`.

It is the leak source if `LeakSource` is `star`, or `auto` while a star ROI is drawn. Draw it tightly around the star, without digits or pointers, so that only a turning star changes the image.

!!! Note
    If you edit the config file manually, you must prefix this parameter with `<NUMBER>` followed by a dot (eg. `main.LeakStar`). The reason is that this parameter is specific for each `<NUMBER>` (`<NUMBER>` is the name of the number sequence defined in the ROI's).
