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
