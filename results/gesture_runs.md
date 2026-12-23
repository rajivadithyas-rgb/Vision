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
