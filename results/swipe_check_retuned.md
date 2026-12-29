# Swipe check (redesign step 1)

2026-12-28 12:07, replayed from results/swipe_check_frames.csv.
Detector: travel 1.80 palm sizes, window 0.45 s, open palm share 0.50, sideways/up-down 2.0, straight 0.80, a move back is a return unless 1.0 palm sizes past the start (within 3.0 s).

| round | asked | left | right | result | frames without a hand | fps |
|---|---|---|---|---|---|---|
| swipe LEFT x10 | 10 | 13 | 0 | 13 of 10 caught (more than asked: extra or a miscount) | 38% | 24 |
| swipe RIGHT x10 | 10 | 0 | 12 | 12 of 10 caught (more than asked: extra or a miscount) | 31% | 24 |
| everyday movement | 0 | 1 | 0 | 1 false | 46% | 16 |
| pointing around | 0 | 0 | 0 | 0 false | 3% | 22 |
| open palm still, then slow | 0 | 0 | 0 | 0 false | 10% | 23 |

**Caught: 100%** (20 of 20), the wrong way: 0. **False swipes: 1** in 70 s of no-swipe movement (0.9 a minute).

