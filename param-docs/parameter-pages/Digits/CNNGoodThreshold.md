# Parameter `CNNGoodThreshold`
Default Value: `0.5`

!!! Warning
    This is an **Expert Parameter**! Only change it if you understand what it does!

Threshold above which the classification should be to accept the value (only meaningful for digits).
The fit is the probability of the recognized class plus its more likely neighbour class. Below the threshold the digit becomes `N`
and is calculated from the previous value, the readable digits and the trend (`PreValueUse` must be enabled).

!!! Note
    Used by the `dig-cont` and `dig-class100` models (`dig-class11` has its own `N` class). `0` disables it.
