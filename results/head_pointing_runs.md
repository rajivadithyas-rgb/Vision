# Head pointing runs (gaze mode)

Measured with `face_check`: keep still looking at the middle of the screen (100 frames), point the nose at each corner (40 frames each, the first 10 not used), then look around (150 frames). One person, laptop webcam 640x480, CPU, bright room with light behind. Raw readings, before calibration or smoothing. Only numbers are saved, no images.

"Raw pointer shake" is the still-step standard deviation divided by how far the reading moves from one side of the screen to the other, times the screen size (1920 x 1200 px, 30 cm wide).

| Run | Reading | Face found | Model time per frame | Left to right | Top to bottom | Raw pointer shake |
|---|---|---|---|---|---|---|
| `face_check_yunet_only.md` | YuNet 5 points: nose offset from face centre / eye distance | 100% of 410 | 10 ms | moves 0.357 | moves 0.026 | 105 px across, **451 px** up-down |
| `face_check_normal.md` | MediaPipe 468 points in 3D: head turn and nod in degrees | 100% of 410 | 13 + 8 ms | 49 degrees | 31 degrees | **15 px across, 21 px up-down** (0.2-0.3 cm) |

What was learned:
- YuNet finds the face reliably, even with a bright background (face 93-137 brightness against 160-191 for the whole image), and its nose point follows turning left/right.
- Its nose point barely follows nodding: in the first run the top-to-bottom change (0.026) was about the size of the shake when still (0.010), with clear nods. Five rough points do not carry enough up-down information.
- MediaPipe's 468-point face model, run on the face YuNet found (cut out 1.5x larger, eyes levelled), gives 3D points; turn and nod come from cheek-to-cheek and chin-to-forehead vectors. Both directions now move many times more than the shake.
- So gaze mode uses YuNet to find the face and the 468-point model to measure the head angles. Calibration (next step) maps the angles to the screen; nod came out with up as positive, which calibration takes care of.

## Pointing at the screen (step 2)

Measured with `pointing_eval`: calibrate on 5 dots (middle and corners at 10%/90%; each dot records 0.8 s once the head is still, and a dot that does not fit the other four is shown again), then 9 test dots in a 3x3 grid at 15%/50%/85%. The real mouse never moves. Error: average distance from the dot while holding. Shake: spread around the ring's own average. Both after smoothing (One Euro filter, min cutoff 1 Hz, beta 0.005).

| Run | Test protocol | Fine control | Error (median) | Shake (median) | Time to reach |
|---|---|---|---|---|---|
| `pointing_eval_timed.md` | 1.5 s per calibration dot (too short; fixed), 2.5 s to reach each test dot, then 1 s hold | off | 1.4 cm | 1.1 cm | 1.69 s |
| `pointing_eval_precision_off.md` | each test dot waits until the ring is within 1.5 cm, then 1 s hold; repeated camera images skipped | off | **1.3 cm** | **0.8 cm** | 1.66 s |
| `pointing_eval_precision_on.md` | same | 0.4 | 1.4 cm | 1.2 cm | 1.47 s |

What was learned:
- The first calibration recorded each dot while the head was still moving towards it (it gave 1.5 s per dot); the ring then ended up off by more than the screen. Recording only once the head is still fixed it.
- Holding the head on a point wobbles by 1-2 degrees, and one degree moves the ring about 0.8 cm (this person turned about 15 degrees each way to reach the corners). Smoothing cannot remove that without lag: replaying the run with 12 smoothing settings changed the shake by at most 0.2 cm. It is real movement, not sensor noise.
- "Fine control" (slow head movements move the ring only 40% of the way) made it worse: the raw head movement while holding grew from 0.9 to 1.4 cm, because a ring that reacts less makes you push further and overshoot. It stays available as `--precision` but is off.
- About a third of the camera images were repeats (about 20 new images per second in this light); feeding them to the filter made the ring jerk, so they are skipped.
- Bottom-row dots were the weakest (nodding down is the harder direction).

Result: about 1.3 cm error and 0.8 cm shake on a 30 cm screen. Not enough for exact pixels, enough to pick the nearest button, which is how gaze mode clicks (next step: snap to the nearest clickable element, keep the highlight there until the nose clearly moves away, numbers when several are close).

## Snapping to what can be clicked (step 3)

Measured with `snap_check`: Windows UI Automation lists the buttons, links, tabs, menu items, list items and boxes of the window under the pointer (on its own thread, about twice a second); the pick is the nearest one, a blue outline goes around it, and crowded ones get numbers. Nothing is clicked. Names of buttons are never saved. About 40-50 s of pointing at things in the Claude app and Explorer each run.

| Run | Snapping rules | Pick changes per minute | Flicked back within 1 s | Something picked |
|---|---|---|---|---|
| `snap_check_mouse_first.md` (mouse, for comparison) | first version | 96 | 2 | 69% |
| `snap_check_head_first.md` | first version: reach 2 cm, keep 1.5 cm; only switching between two things waited (0.25 s) | 231 | 38 | 65% |
| `snap_check_head_dwell.md` | every change waits 0.3 s; reach 2.5 cm, keep 2 cm; snapping uses the pointer averaged over 0.15 s | 58 | 7 | 66% |
| `snap_check_head_grace.md` | also: a pick missing from one listing is kept 0.6 s, and recognised by place (60% overlap) if its name changed | **36** | **0** | **77%** |

What was learned:
- With the head's ~1 cm wobble, any change that happens at once flickers: leaving a button or picking one up from empty space happened instantly in the first version, so the pick went button, nothing, button many times a second.
- After the wait was made the same for every change, the main cause left was the picked button dropping out of a fresh listing (24 of 52 changes): some apps rename or resize a button on hover, or a listing misses it. Keeping it for a moment and matching by place fixed that (5 of 25).
- Listing a window took about 50 ms in the Claude app (about 100 clickable things) and 27 ms in Explorer (about 21), off the pointing thread.
- Not measured yet: Firefox pages (often hundreds of links) and Settings.
