# Parameter `SkipUnchangedLastROIs`
Default Value: `2`

Only with [`SkipUnchangedROIs`](SkipUnchangedROIs.md) (beta): number of ROIs at the end of every number that may keep their
result when their image did not change. Default 2 (the two finest pointers). `0` = all ROIs.

The front digits and pointers change seldom. If such a ROI is wrongly taken as unchanged, the value is wrong by a whole
unit until the ROI is evaluated again ("sticking"), so they are always evaluated by the neural network. The last ROIs
move often: a missed change there is small and corrected in the next rounds.

The log line `Round timing` shows `front` for ROIs that are always evaluated.
