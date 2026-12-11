# Parameter `PreValueUse`
Default Value: `true`

Use the previous value (value from previous round) for consistency checks.
This also works through a reboot of the device!

Unreadable digits (`N`, e.g. a digit drum that is between two numbers, or a covered digit) are interpolated from
the readable digits before and after them, the previous value and the trend (rate of the last readings):
- every value 0-9 for the unreadable digit, and -1/+1 for the readable digit directly above it (that digit is read
  without its neighbour and is often already rolled on, e.g. `2N.99` while the meter shows `19.99`)
- only values not below the previous value (minus a small tolerance) are used, a carry into the hidden digit is
  handled too (previous `123.4598`, read `12N.0012` → `124.0012`)
- of these, the value closest to previous value + trend × elapsed time is used (previous `19.97`, read `2N.99` → `19.99`)

With `AllowNegativeRates` the value closest to the expected value is used. Up to 3 unreadable digits are interpolated.
Raising `CNNGoodThreshold` of the digits makes uncertain readings during the 9 → 0 transition count as unreadable, so they are interpolated instead of guessed.
Without `PreValueUse` a reading with an unreadable digit is discarded.
