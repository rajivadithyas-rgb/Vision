# Cursor steering test: normal

Measured 2026-12-25 15:45 with `cursor_check` on a 1920 x 1200 px screen (30 cm wide). Settings: anchor after 0.30 s of point, dead zone 0.12 palm sizes, full speed 1.00 screen widths/s at 0.80 palm sizes, curve 2.0. Dots are 1.5 cm across; a dot is done when the cursor stops on it for 0.5 s.

Hold still: 3.1 s with the anchor set (92 frames). Fingertip distance from the anchor, in palm sizes: median 0.122, 95% of frames under 0.187, largest 0.191. With a dead zone of 0.12, the cursor would have moved in 54% of these frames and crept 0.2 cm in all.

| dot | where | start distance | first on it | done | overshoots | anchors | short gaps | path / straight line |
|---|---|---|---|---|---|---|---|---|
| 1 | 20%, 20% | 10.7 cm | 4.10 s | 7.67 s | 1 | 0 | 0 | 2.24 |
| 2 | 80%, 80% | 21.1 cm | 3.05 s | 5.81 s | 1 | 2 | 1 | 1.13 |
| 3 | 80%, 20% | 11.6 cm | 4.45 s | 5.06 s | 0 | 1 | 0 | 1.06 |
| 4 | 20%, 80% | 21.2 cm | 3.83 s | 5.02 s | 0 | 1 | 0 | 1.07 |
| 5 | 50%, 20% | 14.4 cm | 5.47 s | 11.39 s | 3 | 5 | 0 | 1.56 |
| 6 | 50%, 80% | 11.5 cm | 4.32 s | 7.28 s | 1 | 2 | 0 | 1.28 |
| 7 | 20%, 50% | 10.6 cm | 4.72 s | 5.65 s | 0 | 2 | 1 | 1.04 |
| 8 | 80%, 50% | 17.7 cm | 2.91 s | 3.50 s | 0 | 1 | 0 | 1.03 |
| 9 | 50%, 50% | 9.6 cm | 4.32 s | 13.07 s | 2 | 2 | 0 | 3.56 |

**Median over 9 dots: first on the dot after 4.32 s, done after 5.81 s, 1 overshoots, 2 anchors, path 1.13 x the straight line.**

During the test: hand seen in 100% of frames, point shape in 82%. Camera 27.7 frames/s, hand models 18.9 ms per frame (median).

Overshoots: times the cursor left the dot after first reaching it. Anchors: how many times the point shape was set again for that dot. Short gaps: the point shape was missed for under 0.15 s and steering went on with the same anchor.
