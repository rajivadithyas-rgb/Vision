# Head pointing check: normal

Measured 2026-12-24 12:02 with `face_check` (YuNet face points, raw reading before any smoothing). The reading is the nose tip's offset from the middle of the face, divided by the distance between the eyes.

| step | frames | face found | model time (median) | face brightness | image brightness |
|---|---|---|---|---|---|
| still | 100 | 100% | 9.7 ms | 131 | 167 |
| top-left | 40 | 100% | 11.2 ms | 129 | 175 |
| top-right | 40 | 100% | 10.7 ms | 129 | 160 |
| bottom-right | 40 | 100% | 10.7 ms | 123 | 160 |
| bottom-left | 40 | 100% | 10.7 ms | 124 | 191 |
| move | 150 | 100% | 9.8 ms | 137 | 175 |

Face found in 100.0% of 410 frames.

Brightness is 0 (black) to 255 (white). A face much darker than the image means light from behind.

## Reading

- keeping still: shakes by 0.0195 (x) and 0.0099 (y), standard deviation
- top-left: x -0.227, y -0.011
- top-right: x 0.141, y 0.036
- bottom-right: x 0.132, y 0.051
- bottom-left: x -0.213, y 0.027
- left to right of the screen: the reading moves 0.357; top to bottom: 0.026

**Raw pointer shake if the corners are mapped to the screen corners: 105 px across, 451 px up-down** (about 1.6 cm and 7.1 cm on this 30 cm wide screen), one standard deviation, before smoothing. Smoothing (step 2) should cut this several times.
