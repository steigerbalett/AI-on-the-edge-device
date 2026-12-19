# Parameter `<NUMBER>.AcceptAfterRejects`
Default Value: `20`

Expert parameter. If this many readings in a row are rejected ("Neg. Rate", "Rate too high", "Large step held") but
agree with each other, the reading is taken over anyway as the new value. `0` = off.

"Agree" means: no reading is lower than the one before (tolerance 2 units of the last decimal place) and none rises
faster than [`<NUMBER>.MaxRateValue`](NUMBER.MaxRateValue.md) (only with `MaxRateType = RateChange`).

So a misread or wrongly set previous value no longer blocks all following readings: with a round every 30 seconds the
value is correct again after 10 minutes. Random misreadings do not agree with each other and are not taken over.

The device keeps the last 20 accepted readings (RAM only). Their trend (median of the slopes between all pairs, robust
against single misreadings) and the largest recent rate decide which step is "large" for the
[`<NUMBER>.ValueGuard`](NUMBER.ValueGuard.md), and the trend is used to interpolate unreadable digits.
