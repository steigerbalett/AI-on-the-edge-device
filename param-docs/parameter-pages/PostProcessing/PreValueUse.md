# Parameter `PreValueUse`
Default Value: `true`

Use the previous value (value from previous round) for consistency checks.
This also works through a reboot of the device!

Unreadable digits (`N`, e.g. a digit that is covered or between two numbers) are calculated from the previous value
and the readable digits: the smallest value that is not below the previous value is used, so a carry into the
hidden digit is handled too (previous `123.4598`, read `12N.0012` → `124.0012`).
With `AllowNegativeRates` the value closest to the previous value is used. Up to 3 unreadable digits are calculated.
Without `PreValueUse` a reading with an unreadable digit is discarded.
