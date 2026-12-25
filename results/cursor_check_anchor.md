# Cursor steering test: anchor

Measured 2026-12-25 15:58 with `cursor_check` on a 1920 x 1200 px screen (30 cm wide). Settings: anchor after 0.30 s of point, dead zone 0.12 palm sizes, full speed 1.00 screen widths/s at 0.80 palm sizes, curve 2.0. Dots are 1.5 cm across; a dot is done when the cursor stops on it for 0.5 s.

Hold still: 3.0 s with the anchor set (74 frames). Fingertip distance from the anchor, in palm sizes: median 0.048, 95% of frames under 0.061, largest 0.062. With a dead zone of 0.12, the cursor would have moved in 0% of these frames and crept 0.0 cm in all.

| dot | where | start distance | first on it | done | overshoots | anchors | short gaps | path / straight line |
|---|---|---|---|---|---|---|---|---|
| 1 | 20%, 20% | 10.7 cm | 4.52 s | 5.28 s | 0 | 1 | 0 | 1.01 |
| 2 | 80%, 80% | 21.5 cm | 5.01 s | 7.20 s | 1 | 1 | 0 | 1.10 |
| 3 | 80%, 20% | 11.1 cm | 5.06 s | 5.83 s | 0 | 1 | 0 | 1.04 |
| 4 | 20%, 80% | 21.4 cm | 8.88 s | 9.68 s | 0 | 1 | 0 | 1.20 |
| 5 | 50%, 20% | 14.5 cm | 5.41 s | 6.53 s | 0 | 2 | 0 | 1.01 |
| 6 | 50%, 80% | 11.0 cm | 4.89 s | 5.86 s | 0 | 1 | 0 | 1.06 |
| 7 | 20%, 50% | 10.8 cm | 6.53 s | 7.20 s | 0 | 1 | 0 | 0.99 |
| 8 | 80%, 50% | 18.0 cm | 4.55 s | 7.27 s | 2 | 1 | 0 | 1.20 |
| 9 | 50%, 50% | 9.7 cm | 9.68 s | 10.49 s | 0 | 1 | 0 | 2.63 |

**Median over 9 dots: first on the dot after 5.06 s, done after 7.20 s, 0 overshoots, 1 anchors, path 1.06 x the straight line.**

During the test: hand seen in 99% of frames, point shape in 85%. Camera 23.0 frames/s, hand models 34.2 ms per frame (median).

Overshoots: times the cursor left the dot after first reaching it. Anchors: how many times the point shape was set again for that dot. Short gaps: the point shape was missed for under 0.15 s and steering went on with the same anchor.
