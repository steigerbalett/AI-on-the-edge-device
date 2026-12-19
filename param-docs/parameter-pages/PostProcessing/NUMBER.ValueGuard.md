# Parameter `<NUMBER>.ValueGuard`
Default Value: `true`

Self-healing value check (idea from the fork of Grrzzz). Only active together with
[`<NUMBER>.MaxRateValue`](NUMBER.MaxRateValue.md).

The max. rate check alone has a gap: a misreading that is larger than the real value but still below the max. rate is
taken over as previous value. Every correct reading after it is rejected as "Neg. Rate" until the meter has caught up,
which can take hours or days.

- **Hold:** an increase much larger than the recent flow (3 times the largest rate or trend of the last 20 readings, at least a quarter of the
  step the max. rate allows) is not taken over at once. The next two readings must confirm it (they must not fall
  back). Until then the previous value stays, status "Large step held, awaiting confirmation". A large flow that really
  starts is only delayed by two rounds, nothing is lost.
- **Rollback:** if such a step was taken over anyway and the following 5 readings stay consistently below it (but not
  below the value before the step), the step was the misreading: the readings are taken over again.

`false`: only the max. rate and negative rate checks, as before.

See also [`<NUMBER>.AcceptAfterRejects`](NUMBER.AcceptAfterRejects.md): many rejected readings in a row that agree are taken over.

!!! Note
    Setting the previous value (page "Set Previous Value", REST, MQTT) resets the value guard.
