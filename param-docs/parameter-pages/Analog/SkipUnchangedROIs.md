# Parameter `SkipUnchangedROIs`
Default Value: `true`

Keep the result of a ROI whose image did not change since its last evaluation, instead of running the neural network again.
On an ESP32 a digit network needs up to about 2 s per ROI, and on a meter usually only the last digit or pointer moves, so this
shortens a round a lot. If no ROI changed, the model is not even loaded.

- A ROI counts as unchanged if, after matching brightness, contrast and colour of every channel to the reference (the camera
  changes its exposure from round to round), its pixels deviate on average by at most 4 (of 255)
  and at most 1.5 % of the pixels deviate by more than 40, and no block of 4 x 4 pixels deviates by more than 8. The block
  check notices thin or pale pointers too, a red pointer from about 0.05 digits on.
- Every ROI is compared on its own.
- Every 10th round all ROIs are evaluated again (`full` in the log), and a ROI is always evaluated again after an unusable
  result (`N`, rejected). A wrongly reused ROI is therefore corrected after at most 9 rounds.
- Covered pointers (ROI option "Pointer covered") are never evaluated, their value is calculated from the next higher pointer.
- The log line `Round timing` (log level INFO) shows per CNN step how many ROIs were reused and the deviation of every ROI
  (`mean/strong per mille/largest block`, `new` = no reference yet, `full`, `off` = not evaluated).
- ROI images of reused ROIs are not saved to `ROIImagesLocation`.
