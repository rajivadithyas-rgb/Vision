# Head pointing test: precision_on

Measured 2026-12-24 15:23 with `pointing_eval` on a 1920 x 1200 px screen (30 cm wide). Calibration: 5 dots (middle and corners at 10%/90%), each recorded for 0.8 s once the head is still. Test: 9 dots in a 3x3 grid at 15%/50%/85%, each dot waits until the ring is within 1.5 cm (at most 6 s), then records 1 s of holding. Calibration fit: the worst of the 5 dots is 158 px from where the fit puts it.

Smoothing: One Euro filter, min cutoff 1.00 Hz, beta 0.0050. Gain 1.00. Precision (share of slow movements kept, 1 = off) 0.40. "Reached": the smoothed ring first within 1.5 cm of the dot.

| dot | where | error raw | error smoothed | shake raw | shake smoothed | reached after | face lost |
|---|---|---|---|---|---|---|---|
| 1 | 50%, 50% | 74 px (1.2 cm) | 62 px (1.0 cm) | 56 px (0.9 cm) | 38 px (0.6 cm) | 0.00 s | 0 of 32 |
| 2 | 15%, 15% | 229 px (3.6 cm) | 225 px (3.5 cm) | 237 px (3.7 cm) | 228 px (3.6 cm) | 1.04 s | 0 of 63 |
| 3 | 85%, 85% | 93 px (1.5 cm) | 91 px (1.4 cm) | 71 px (1.1 cm) | 57 px (0.9 cm) | 1.95 s | 0 of 89 |
| 4 | 85%, 15% | 82 px (1.3 cm) | 76 px (1.2 cm) | 82 px (1.3 cm) | 76 px (1.2 cm) | 1.30 s | 0 of 71 |
| 5 | 15%, 85% | 216 px (3.4 cm) | 211 px (3.3 cm) | 135 px (2.1 cm) | 134 px (2.1 cm) | 1.63 s | 0 of 81 |
| 6 | 50%, 15% | 75 px (1.2 cm) | 61 px (1.0 cm) | 87 px (1.4 cm) | 70 px (1.1 cm) | 1.73 s | 0 of 83 |
| 7 | 50%, 85% | 86 px (1.4 cm) | 82 px (1.3 cm) | 92 px (1.4 cm) | 81 px (1.3 cm) | 1.47 s | 0 of 76 |
| 8 | 15%, 50% | 107 px (1.7 cm) | 99 px (1.6 cm) | 63 px (1.0 cm) | 44 px (0.7 cm) | 1.50 s | 0 of 77 |
| 9 | 85%, 50% | 113 px (1.8 cm) | 102 px (1.6 cm) | 115 px (1.8 cm) | 105 px (1.7 cm) | 0.83 s | 0 of 57 |

**Median over the dots: error 91 px (1.4 cm) smoothed (93 px (1.5 cm) raw), shake 76 px (1.2 cm) smoothed (87 px (1.4 cm) raw), reached after 1.47 s.**

Error is the average distance from the dot while holding: it includes both aim and shake. Shake is the spread around the ring's own average position.
