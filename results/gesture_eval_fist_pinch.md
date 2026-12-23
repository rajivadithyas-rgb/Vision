# Gesture recognition: confusion matrix

Measured 2026-12-23 20:58 with `gesture_eval`, 50 frames per round, raw per-frame result (before the app's 4-of-5 smoothing). Rows: the shape made. Columns: what was recognised.

## All conditions

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| FIST |  | 92% |  |  | 6% | 1% | 1% | 1% | **92%** (150 frames) |
| PINCH |  |  |  |  | 88% | 3% | 5% | 3% | **88%** (150 frames) |

Overall: **90%** of 300 frames correct.

## straight (palm facing the camera, about 50 cm away)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| FIST |  | 100% |  |  |  |  |  |  | **100%** (50 frames) |
| PINCH |  |  |  |  | 100% |  |  |  | **100%** (50 frames) |

## tilted (turn or tilt your hand about 30-45 degrees)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| FIST |  | 84% |  |  | 12% | 2% | 2% |  | **84%** (50 frames) |
| PINCH |  |  |  |  | 100% |  |  |  | **100%** (50 frames) |

## far (about an arm's length away or more)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| FIST |  | 92% |  |  | 6% |  |  | 2% | **92%** (50 frames) |
| PINCH |  |  |  |  | 64% | 10% | 16% | 10% | **64%** (50 frames) |

## Time per frame (median)

- palm detector: 33.6 ms (runs on every frame)
- hand landmarks: 19.9 ms (frames with a hand)
