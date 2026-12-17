# Parameter `SkipUnchangedROIs`
Default Value: `false` (beta, expert parameter)

Keep the result of a ROI whose image did not change since its last evaluation, instead of running the neural network again.
On an ESP32 a digit network needs up to about 2 s per ROI, and on a meter usually only the last digit or pointer moves, so this
shortens a round a lot. If no ROI changed, the model is not even loaded.

- A ROI counts as unchanged if, after matching brightness, contrast and colour of every channel to the reference (the camera
  changes its exposure from round to round), its pixels deviate on average by at most 4 (of 255)
  and at most 1.5 % of the pixels deviate by more than 40. A moving drum or pointer changes a band of pixels strongly and is
  always evaluated again.
- Every ROI is evaluated again after at most 9 reused rounds, and always after an unusable result (`N`, rejected).
- Covered pointers (ROI option "Pointer covered") are never evaluated, their value is calculated from the next higher pointer.
- The log line `Round timing` (log level INFO) shows per CNN step how many ROIs were reused and the deviation of every ROI
  (`mean/strong per mille`, `new` = no reference yet).
- ROI images of reused ROIs are not saved to `ROIImagesLocation`.

!!! Warning
    Beta. A ROI that is wrongly taken as unchanged keeps its old value for up to 9 rounds ("sticking"). For a seldom
    changing front digit or pointer this costs a whole unit until it is evaluated again. Therefore only the last, fast
    moving ROIs of every number use it ([`SkipUnchangedLastROIs`](SkipUnchangedLastROIs.md)). Switch it off if a value
    seems to stick.
