# Parameter `FastMode`
Default Value: `false`

Fast mode for a high density of readings:

- The wait time before the picture is 0.6 s, independent of `WaitBeforeTakingPicture`.
- The alignment transforms only the ROIs instead of the whole image. The ROIs are identical to normal mode, but the image shown under `/img_tmp/alg.jpg` is only aligned inside the ROIs.
- No automatic preview image. On the Overview page, the image with the ROIs is only made after a click on **Load image**, in the next round.

Together with [`Continuous`](Continuous.md), the next round starts right after the previous one.

!!! Note
    Check on the Overview page (**Load image**) that the picture is still sharp and evenly lit with the shorter wait time.
