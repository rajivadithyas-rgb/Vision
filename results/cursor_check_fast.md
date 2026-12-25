# Cursor steering test: fast

Measured 2026-12-25 16:00 with `cursor_check` on a 1920 x 1200 px screen (30 cm wide). Settings: anchor after 0.30 s of point, dead zone 0.12 palm sizes, full speed 1.00 screen widths/s at 0.60 palm sizes, curve 1.5. Dots are 1.5 cm across; a dot is done when the cursor stops on it for 0.5 s.

Hold still: 3.1 s with the anchor set (91 frames). Fingertip distance from the anchor, in palm sizes: median 0.052, 95% of frames under 0.113, largest 0.117. With a dead zone of 0.12, the cursor would have moved in 0% of these frames and crept 0.0 cm in all.

| dot | where | start distance | first on it | done | overshoots | anchors | short gaps | path / straight line |
|---|---|---|---|---|---|---|---|---|
| 1 | 20%, 20% | 10.7 cm | 2.63 s | 10.57 s | 4 | 0 | 0 | 5.03 |
| 2 | 80%, 80% | 21.0 cm | 4.00 s | 11.36 s | 2 | 1 | 0 | 2.05 |
| 3 | 80%, 20% | 11.6 cm | 5.27 s | 6.02 s | 0 | 1 | 0 | 1.02 |
| 4 | 20%, 80% | 21.5 cm | 8.74 s | not done | 4 | 3 | 1 | 5.98 |
| 5 | 50%, 20% | 19.6 cm | 5.56 s | 16.51 s | 2 | 1 | 1 | 4.51 |
| 6 | 50%, 80% | 11.6 cm | 4.69 s | 5.55 s | 0 | 1 | 0 | 1.05 |
| 7 | 20%, 50% | 10.8 cm | 7.15 s | 7.85 s | 0 | 1 | 0 | 1.02 |
| 8 | 80%, 50% | 18.0 cm | 4.82 s | 9.06 s | 1 | 2 | 0 | 1.14 |
| 9 | 50%, 50% | 8.9 cm | 4.89 s | 5.74 s | 0 | 1 | 1 | 1.07 |

**Median over 9 dots: first on the dot after 4.89 s, done after 9.06 s, 1 overshoots, 1 anchors, path 1.14 x the straight line (1 dots not done).**

During the test: hand seen in 100% of frames, point shape in 91%. Camera 21.7 frames/s, hand models 37.9 ms per frame (median).

Overshoots: times the cursor left the dot after first reaching it. Anchors: how many times the point shape was set again for that dot. Short gaps: the point shape was missed for under 0.15 s and steering went on with the same anchor.
