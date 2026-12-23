# Gesture recognition: confusion matrix

Measured 2026-12-23 21:01 with `gesture_eval`, 50 frames per round, raw per-frame result (before the app's 4-of-5 smoothing). Rows: the shape made. Columns: what was recognised.

## All conditions

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 94% |  |  |  |  |  |  | 6% | **94%** (150 frames) |
| FIST |  | 91% |  |  |  |  |  | 9% | **91%** (150 frames) |
| PEACE |  |  | 96% |  |  |  |  | 4% | **96%** (150 frames) |
| POINT |  |  |  | 94% |  |  |  | 6% | **94%** (150 frames) |
| PINCH |  | 1% | 1% | 1% | 92% |  |  | 5% | **92%** (150 frames) |
| OK SIGN |  |  |  |  |  | 100% |  |  | **100%** (150 frames) |

Overall: **94%** of 900 frames correct.

## straight (palm facing the camera, about 50 cm away)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 82% |  |  |  |  |  |  | 18% | **82%** (50 frames) |
| FIST |  | 84% |  |  |  |  |  | 16% | **84%** (50 frames) |
| PEACE |  |  | 88% |  |  |  |  | 12% | **88%** (50 frames) |
| POINT |  |  |  | 82% |  |  |  | 18% | **82%** (50 frames) |
| PINCH |  |  | 2% | 2% | 80% |  |  | 16% | **80%** (50 frames) |
| OK SIGN |  |  |  |  |  | 100% |  |  | **100%** (50 frames) |

## tilted (turn or tilt your hand about 30-45 degrees)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (50 frames) |
| FIST |  | 100% |  |  |  |  |  |  | **100%** (50 frames) |
| PEACE |  |  | 100% |  |  |  |  |  | **100%** (50 frames) |
| POINT |  |  |  | 100% |  |  |  |  | **100%** (50 frames) |
| PINCH |  |  |  |  | 100% |  |  |  | **100%** (50 frames) |
| OK SIGN |  |  |  |  |  | 100% |  |  | **100%** (50 frames) |

## far (about an arm's length away or more)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (50 frames) |
| FIST |  | 88% |  |  |  |  |  | 12% | **88%** (50 frames) |
| PEACE |  |  | 100% |  |  |  |  |  | **100%** (50 frames) |
| POINT |  |  |  | 100% |  |  |  |  | **100%** (50 frames) |
| PINCH |  | 4% |  |  | 96% |  |  |  | **96%** (50 frames) |
| OK SIGN |  |  |  |  |  | 100% |  |  | **100%** (50 frames) |

## Time per frame (median)

- palm detector: 56.0 ms (runs on every frame)
- hand landmarks: 32.2 ms (frames with a hand)
