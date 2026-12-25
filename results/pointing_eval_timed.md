# Head pointing test: normal

Measured 2026-12-24 14:43 with `pointing_eval` on a 1920 x 1200 px screen (30 cm wide). Calibration: 5 dots (middle and corners at 10%/90%), each recorded for 0.8 s once the head is still. Test: 9 dots in a 3x3 grid at 15%/50%/85%, 2.5 s to get there, then 1 s holding. Calibration fit: the worst of the 5 dots is 148 px from where the fit puts it.

Smoothing: One Euro filter, min cutoff 1.00 Hz, beta 0.0050. Gain 1.00. "Reached": the smoothed ring first within 1.5 cm of the dot.

| dot | where | error raw | error smoothed | shake raw | shake smoothed | reached after | face lost |
|---|---|---|---|---|---|---|---|
| 1 | 50%, 50% | 77 px (1.2 cm) | 73 px (1.2 cm) | 79 px (1.2 cm) | 68 px (1.1 cm) | 0.79 s | 0 of 105 |
| 2 | 15%, 15% | 48 px (0.8 cm) | 44 px (0.7 cm) | 57 px (0.9 cm) | 48 px (0.8 cm) | 0.69 s | 0 of 106 |
| 3 | 85%, 85% | 125 px (2.0 cm) | 120 px (1.9 cm) | 71 px (1.1 cm) | 62 px (1.0 cm) | 1.47 s | 0 of 106 |
| 4 | 85%, 15% | 93 px (1.5 cm) | 87 px (1.4 cm) | 97 px (1.5 cm) | 88 px (1.4 cm) | 2.21 s | 0 of 106 |
| 5 | 15%, 85% | 193 px (3.0 cm) | 180 px (2.8 cm) | 193 px (3.0 cm) | 182 px (2.9 cm) | 2.49 s | 0 of 105 |
| 6 | 50%, 15% | 88 px (1.4 cm) | 82 px (1.3 cm) | 68 px (1.1 cm) | 64 px (1.0 cm) | 2.26 s | 0 of 106 |
| 7 | 50%, 85% | 72 px (1.1 cm) | 70 px (1.1 cm) | 76 px (1.2 cm) | 71 px (1.1 cm) | 1.69 s | 0 of 105 |
| 8 | 15%, 50% | 147 px (2.3 cm) | 147 px (2.3 cm) | 143 px (2.3 cm) | 138 px (2.2 cm) | 2.08 s | 0 of 105 |
| 9 | 85%, 50% | 96 px (1.5 cm) | 96 px (1.5 cm) | 99 px (1.6 cm) | 94 px (1.5 cm) | 1.15 s | 0 of 105 |

**Median over the dots: error 87 px (1.4 cm) smoothed (93 px (1.5 cm) raw), shake 71 px (1.1 cm) smoothed (79 px (1.2 cm) raw), reached after 1.69 s.**

Error is the average distance from the dot while holding: it includes both aim and shake. Shake is the spread around the ring's own average position.
