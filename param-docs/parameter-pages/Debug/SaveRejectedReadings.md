# Parameter `SaveRejectedReadings`
Default Value: `false`

Saves every rejected round (e.g. "Neg. Rate", "Rate too high", "Large step held") on the SD card in
`/log/diagnostics/<yyyymmdd-hhmmss>/` (idea from the fork of philipthamm):

- the aligned image
- the image of every ROI and the input image of the neural network, with the prediction
- the readings of the round, of the previous and of the next accepted round

At most 60 rounds are kept, the oldest are removed. Accepted rounds write nothing. Saving takes some 100 ms in a
rejected round.

The page **Data → Rejected Readings** shows the saved rounds. Enter the correct value of the ROIs and download a
training ZIP (images and `labels.json`), e.g. to find out why a reading was wrong or to train better models.
