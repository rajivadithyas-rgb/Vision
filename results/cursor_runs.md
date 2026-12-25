# Cursor mode runs

Cursor mode steers the real cursor with one finger, like a joystick: hold the point shape still for a moment and that spot becomes the anchor; moving the fingertip away from it moves the cursor that way, faster the further out. Letting go of point stops it. Measured with `cursor_check` on a 1920 x 1200 px screen, 30 cm wide. Dots are 1.5 cm across, 9 per run. Only numbers are saved, no images.

## Steering

| Run | Settings | Hold-still creep | Done per dot (median) | Overshoots (total) | Path vs straight line |
|---|---|---|---|---|---|
| `cursor_check_normal.md` | first version: anchor after 0.3 s | 54% of still frames | 5.8 s | 8 | 1.13 |
| `cursor_check_anchor.md` | anchor also waits until the fingertip has settled for 0.2 s | **0%** | 7.2 s | **3** | **1.06** |
| `cursor_check_fast.md` | as `anchor`, full speed reached sooner (0.6 palm sizes, curve 1.5) | 0% | 9.1 s, 1 dot not done | 13 | 1.14 |

Settings kept: dead zone 0.12 palm sizes, full speed 1 screen width per second at 0.8 palm sizes, curve 2 (gentle near the anchor).

What was learned:
- In the first run the anchor was set while the finger was still rising into place (about 70 camera pixels in the last 0.3 s), so it sat about 0.12 palm sizes from where the finger stopped, right at the edge of the dead zone, and the cursor crept. Waiting for the fingertip to settle fixed it (replaying the same run: 54% -> 0%). The real wobble of a still fingertip is about 0.05 palm sizes.
- Faster settings got onto dots sooner but circled around them; the slower one felt more controllable and measured better.
- Still slow: in the `anchor` run about 1.2 s per dot went to setting the anchor and 3-6 s to travelling at about 250 px/s, because the finger is kept near the anchor where speed is low. A speed boost for long moves was discussed and set aside for now.

## Clicking

| Run | Click gesture | Accidental clicks in 20 s of steering | Dots hit | Click from the centre (median) | Cursor slid during the gesture | Time per click (median) |
|---|---|---|---|---|---|---|
| `cursor_check_click_pinch.md` | pinch, held 0.15 s | **0** | **9 of 9** | 0.30 cm | 0.00 cm | 10.3 s |

The clicks were real mouse clicks, caught by an invisible full-screen window from the test so nothing else could be clicked. About 1.4 s of each click went from stopping the cursor to the click; the hand usually went point, fist, pinch. Afterwards the click gesture was changed to the **OK sign**, which felt easier to make; it uses the same rules (held 0.15 s, one click per sign, no click while steering) and has not been measured yet.
