# Gesture recognition: confusion matrix

Measured 2026-12-24 11:23 with `gesture_eval`, 50 frames per round, raw per-frame result (before the app's 4-of-5 smoothing). Rows: the shape made. Columns: what was recognised.

## All conditions

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (150 frames) |
| FIST | 16% | 71% | 3% | 1% |  |  | 5% | 3% | **71%** (150 frames) |
| PEACE |  |  | 100% |  |  |  |  |  | **100%** (150 frames) |
| POINT |  |  |  | 100% |  |  |  |  | **100%** (150 frames) |
| PINCH |  | 25% |  | 4% | 68% |  | 3% |  | **68%** (150 frames) |
| OK SIGN | 3% |  |  | 1% | 1% | 92% | 4% |  | **92%** (150 frames) |

Overall: **89%** of 900 frames correct.

## straight (palm facing the camera, about 50 cm away)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (50 frames) |
| FIST |  | 100% |  |  |  |  |  |  | **100%** (50 frames) |
| PEACE |  |  | 100% |  |  |  |  |  | **100%** (50 frames) |
| POINT |  |  |  | 100% |  |  |  |  | **100%** (50 frames) |
| PINCH |  |  |  |  | 92% |  | 8% |  | **92%** (50 frames) |
| OK SIGN |  |  |  |  |  | 100% |  |  | **100%** (50 frames) |

## tilted (turn or tilt your hand about 30-45 degrees)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (50 frames) |
| FIST | 48% | 30% | 6% |  |  |  | 16% |  | **30%** (50 frames) |
| PEACE |  |  | 100% |  |  |  |  |  | **100%** (50 frames) |
| POINT |  |  |  | 100% |  |  |  |  | **100%** (50 frames) |
| PINCH |  |  |  | 10% | 90% |  |  |  | **90%** (50 frames) |
| OK SIGN |  |  |  |  |  | 100% |  |  | **100%** (50 frames) |

## far (about an arm's length away or more)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (50 frames) |
| FIST |  | 84% | 2% | 4% |  |  |  | 10% | **84%** (50 frames) |
| PEACE |  |  | 100% |  |  |  |  |  | **100%** (50 frames) |
| POINT |  |  |  | 100% |  |  |  |  | **100%** (50 frames) |
| PINCH |  | 76% |  | 2% | 22% |  |  |  | **22%** (50 frames) |
| OK SIGN | 8% |  |  | 2% | 2% | 76% | 12% |  | **76%** (50 frames) |

## Time per frame (median)

- mode: hand tracking (palm detector only when the hand is lost)
- palm detector: 31.3 ms when it runs; it ran on 8% of frames
- hand landmarks: 15.8 ms (frames where it ran)
- both models together: 15.8 ms per frame
