# Gesture recognition runs

Measured with `gesture_eval` (six shapes x straight / tilted / far, 50 frames each, raw per-frame result before the app's 4-of-5 smoothing). One person, webcam, CPU. Full tables: `gesture_eval.md` (before) and `gesture_eval_after.md` (after).

| Run | Pinch rule | Correct frames | Fist read as pinch | Pinch read as fist | Fist, far away |
|---|---|---|---|---|---|
| Before | thumb on index tip and index tip far from wrist (reach > 1.05) | 796/900 (88.4%) | 36/150 | 32/150 | 18% |
| After | thumb on index tip and index finger half-extended (tip to knuckle > 0.48 palm) | 850/860 (98.8%)* | 0/142 | 2/142 | 88% (misses were "no hand") |

\* 40 frames at the start of rounds 1-5 had no hand in view yet (camera warming up / hand not raised) and are left out; with them, 94%.

How the new rule was chosen: a separate run of only fist and pinch (`gesture_eval_fist_pinch_frames.csv`, 300 frames) recorded five hand measurements. Index tip to index knuckle separated the two best: fist at most 0.45, pinch at least 0.52 (times palm size); the threshold 0.48 is halfway. On that run the old rule read 11 of 149 fist frames as a pinch, the new one 1. The OK-sign rule was not changed.

Why it mattered: a fist read as a pinch is the first shape of the browser sequences, so a disarm attempt (fist) followed by an open palm could have run pinch -> open palm = Alt+Tab.

Caveats: one person, different sessions (lighting and hand position vary between runs), 50 frames per round. Time per frame also varied between sessions (palm detector 34 ms in the first run, 56 ms in the last), so the timings depend on what else the laptop was doing.

## Hand tracking (speed-up)

The palm detector (the slow model) used to run on every frame. Now, once a hand is found, the next frame only runs the landmark model, on a box made from the last frame's landmarks; the detector runs again only when the hand is lost. `gesture_eval --every-frame` runs the old way for comparison. Full tables: `gesture_eval_tracking.md`.

| Run | Both models, per frame (median) | Detector ran on | Correct frames | Fist | Pinch | OK sign |
|---|---|---|---|---|---|---|
| Detector every frame (`gesture_eval_after.md`) | about 88 ms (56 + 32) | 100% of frames | 850/860 (98.8%) | 91% | 92% | 100% |
| Tracking (`gesture_eval_tracking.md`) | 15.8 ms | 8% of frames | 800/900 (89%) | 71% | 68% | 92% |

About 5x less model time per frame. Accuracy fell, almost all of it in three rounds:
- tilted fist (30%): correct for 15 frames, then read as an open palm for the rest of the round with the detector never re-run. This looks like the tracker drifting: each frame starts from the last frame's landmarks, so one wrong frame can stay wrong.
- far pinch (22%) and far OK sign (76%): about 120 cm away, further than the app is used.
- this session had bright light and a mirror behind the hand, a harder background than the earlier runs.

Straight-on, open palm, peace and point stayed at 100%. Accepted for now. If drift shows up in use, the planned fix is to re-run the detector every 5th frame (estimated about 22 ms per frame).
