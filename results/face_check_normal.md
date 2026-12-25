# Head pointing check: normal

Measured 2026-12-24 12:19 with `face_check`, raw readings before any smoothing. Face found by YuNet; head angles from MediaPipe's 468-point face model on the face YuNet found.

| step | frames | face found | YuNet time | 468-point model time | face brightness | image brightness |
|---|---|---|---|---|---|---|
| still | 100 | 100% | 15.2 ms | 8.8 ms | 117 | 170 |
| top-left | 40 | 100% | 13.7 ms | 8.0 ms | 114 | 164 |
| top-right | 40 | 100% | 13.3 ms | 7.7 ms | 128 | 181 |
| bottom-right | 40 | 100% | 13.6 ms | 7.7 ms | 111 | 182 |
| bottom-left | 40 | 100% | 12.5 ms | 7.4 ms | 93 | 189 |
| move | 150 | 100% | 13.1 ms | 7.6 ms | 115 | 190 |

Face found in 100.0% of 410 frames.

Brightness is 0 (black) to 255 (white). A face much darker than the image means light from behind.

## Head angles (468-point model)

x: turn left/right, y: nod up/down, in degrees.

- keeping still: shakes by 0.38 (x) and 0.56 (y), standard deviation
- top-left: x -22.33, y 15.10
- top-right: x 19.69, y 16.98
- bottom-right: x 25.61, y -14.41
- bottom-left: x -29.68, y -16.43
- left to right of the screen it moves 48.65; top to bottom -31.45

**Raw pointer shake if the corners are mapped to the screen corners: 15 px across, 21 px up-down** (about 0.2 cm and 0.3 cm on this 30 cm wide screen), one standard deviation, before smoothing. Smoothing (step 2) should cut this several times.

## Nose offset (YuNet, first try)

The nose tip's offset from the middle of the face, divided by the distance between the eyes.

- keeping still: shakes by 0.0094 (x) and 0.0199 (y), standard deviation
- top-left: x -0.4033, y 0.0321
- top-right: x 0.2316, y 0.0233
- bottom-right: x 0.3015, y 0.0209
- bottom-left: x -0.3641, y 0.1546
- left to right of the screen it moves 0.6503; top to bottom 0.0600

**Raw pointer shake if the corners are mapped to the screen corners: 28 px across, 399 px up-down** (about 0.4 cm and 6.2 cm on this 30 cm wide screen), one standard deviation, before smoothing. Smoothing (step 2) should cut this several times.
