# Swipe check (redesign step 1)

2026-12-28 17:14, recorded live.
Detector: travel 1.80 palm sizes, window 0.45 s, open palm share 0.50, sideways/up-down 2.0, straight 0.80, a move back is a return unless 1.0 palm sizes past the start (within 3.0 s).

| round | asked | left | right | result | frames without a hand | fps |
|---|---|---|---|---|---|---|
| swipe LEFT x10 | 10 | 0 | 0 | 0 of 10 caught | 82% | 15 |
| swipe RIGHT x10 | 10 | 0 | 0 | 0 of 10 caught | 86% | 16 |
| everyday movement | 0 | 3 | 0 | 3 false | 26% | 27 |
| pointing around | 0 | 0 | 1 | 1 false | 58% | 27 |
| open palm still, then slow | 0 | 0 | 0 | 0 false | 69% | 23 |

**Caught: 0%** (0 of 20), the wrong way: 0. **False swipes: 4** in 70 s of no-swipe movement (3.4 a minute).
