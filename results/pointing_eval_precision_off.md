# Head pointing test: precision_off

Measured 2026-12-24 15:17 with `pointing_eval` on a 1920 x 1200 px screen (30 cm wide). Calibration: 5 dots (middle and corners at 10%/90%), each recorded for 0.8 s once the head is still. Test: 9 dots in a 3x3 grid at 15%/50%/85%, each dot waits until the ring is within 1.5 cm (at most 6 s), then records 1 s of holding. Calibration fit: the worst of the 5 dots is 105 px from where the fit puts it.

Smoothing: One Euro filter, min cutoff 1.00 Hz, beta 0.0050. Gain 1.00. Precision (share of slow movements kept, 1 = off) 1.00. "Reached": the smoothed ring first within 1.5 cm of the dot.

| dot | where | error raw | error smoothed | shake raw | shake smoothed | reached after | face lost |
|---|---|---|---|---|---|---|---|
| 1 | 50%, 50% | 61 px (1.0 cm) | 55 px (0.9 cm) | 56 px (0.9 cm) | 49 px (0.8 cm) | 0.00 s | 0 of 31 |
| 2 | 15%, 15% | 48 px (0.8 cm) | 42 px (0.7 cm) | 53 px (0.8 cm) | 44 px (0.7 cm) | 1.74 s | 0 of 84 |
| 3 | 85%, 85% | 54 px (0.8 cm) | 50 px (0.8 cm) | 57 px (0.9 cm) | 52 px (0.8 cm) | 2.37 s | 0 of 103 |
| 4 | 85%, 15% | 122 px (1.9 cm) | 121 px (1.9 cm) | 52 px (0.8 cm) | 50 px (0.8 cm) | 1.87 s | 0 of 87 |
| 5 | 15%, 85% | 136 px (2.1 cm) | 127 px (2.0 cm) | 151 px (2.4 cm) | 138 px (2.2 cm) | 1.66 s | 0 of 81 |
| 6 | 50%, 15% | 81 px (1.3 cm) | 77 px (1.2 cm) | 58 px (0.9 cm) | 53 px (0.8 cm) | 1.51 s | 0 of 77 |
| 7 | 50%, 85% | 221 px (3.5 cm) | 211 px (3.3 cm) | 147 px (2.3 cm) | 138 px (2.2 cm) | 1.60 s | 0 of 79 |
| 8 | 15%, 50% | 127 px (2.0 cm) | 120 px (1.9 cm) | 104 px (1.6 cm) | 94 px (1.5 cm) | 1.57 s | 0 of 78 |
| 9 | 85%, 50% | 87 px (1.4 cm) | 83 px (1.3 cm) | 79 px (1.2 cm) | 69 px (1.1 cm) | 2.22 s | 0 of 99 |

**Median over the dots: error 83 px (1.3 cm) smoothed (87 px (1.4 cm) raw), shake 53 px (0.8 cm) smoothed (58 px (0.9 cm) raw), reached after 1.66 s.**

Error is the average distance from the dot while holding: it includes both aim and shake. Shake is the spread around the ring's own average position.
