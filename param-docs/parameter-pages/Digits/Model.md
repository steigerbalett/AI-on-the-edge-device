# Parameter `Model`
Default Value: `/config/dig-class100-0182-s2_q.tflite` (See [/config/config.ini](https://github.com/jomjol/AI-on-the-edge-device/blob/master/sd-card/config/config.ini))

Path to CNN model file for image recognition. See [here](../Choosing-the-Model) for details. 

Models included in the firmware package (only the newest of every type):

| Model | Operations per ROI | Result |
|---|---|---|
| `dig-class100-0182-s2_q` (default) | 5.1 M | digit with tenths (drum position) |
| `dig-cont_0900_s3_q` | 16 M (about 3x slower) | digit with drum position |
| `dig-class11_2000_s2_q` | 2.5 M | digit 0-9 or `N`, no drum position |
