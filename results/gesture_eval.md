# Gesture recognition: confusion matrix

Measured 2026-12-23 20:53 with `gesture_eval`, 50 frames per round, raw per-frame result (before the app's 4-of-5 smoothing). Rows: the shape made. Columns: what was recognised.

## All conditions

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (150 frames) |
| FIST |  | 73% |  |  | 24% |  |  | 3% | **73%** (150 frames) |
| PEACE |  |  | 98% | 1% |  |  | 1% |  | **98%** (150 frames) |
| POINT |  |  | 5% | 93% | 2% |  |  |  | **93%** (150 frames) |
| PINCH |  | 21% | 1% | 2% | 76% |  |  |  | **76%** (150 frames) |
| OK SIGN | 5% |  |  |  |  | 91% | 5% |  | **91%** (150 frames) |

Overall: **88%** of 900 frames correct.

## straight (palm facing the camera, about 50 cm away)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (50 frames) |
| FIST |  | 100% |  |  |  |  |  |  | **100%** (50 frames) |
| PEACE |  |  | 96% | 4% |  |  |  |  | **96%** (50 frames) |
| POINT |  |  |  | 100% |  |  |  |  | **100%** (50 frames) |
| PINCH |  | 30% |  |  | 70% |  |  |  | **70%** (50 frames) |
| OK SIGN |  |  |  |  |  | 100% |  |  | **100%** (50 frames) |

## tilted (turn or tilt your hand about 30-45 degrees)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (50 frames) |
| FIST |  | 100% |  |  |  |  |  |  | **100%** (50 frames) |
| PEACE |  |  | 100% |  |  |  |  |  | **100%** (50 frames) |
| POINT |  |  | 14% | 80% | 6% |  |  |  | **80%** (50 frames) |
| PINCH |  |  |  |  | 100% |  |  |  | **100%** (50 frames) |
| OK SIGN |  |  |  |  |  | 100% |  |  | **100%** (50 frames) |

## far (about an arm's length away or more)

| made \ seen | O | F | P | I | C | K | unclear | no hand | correct |
|---|---|---|---|---|---|---|---|---|---|
| OPEN PALM | 100% |  |  |  |  |  |  |  | **100%** (50 frames) |
| FIST |  | 18% |  |  | 72% |  |  | 10% | **18%** (50 frames) |
| PEACE |  |  | 98% |  |  |  | 2% |  | **98%** (50 frames) |
| POINT |  |  |  | 100% |  |  |  |  | **100%** (50 frames) |
| PINCH |  | 34% | 2% | 6% | 58% |  |  |  | **58%** (50 frames) |
| OK SIGN | 14% |  |  |  |  | 72% | 14% |  | **72%** (50 frames) |

## Time per frame (median)

- palm detector: 33.8 ms (runs on every frame)
- hand landmarks: 19.6 ms (frames with a hand)
