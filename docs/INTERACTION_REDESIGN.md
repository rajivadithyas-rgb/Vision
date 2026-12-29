# Vision interaction redesign (28-29 Dec 2026)

Status: **built, all six steps done (29 Dec 2026).** Steps 1-5 were each tried by the user before being committed. The decisions at the end were made by the user on 28 Dec 2026.

## Why

The controls grew one feature at a time. They work, but they do not feel like one system:

- **Gestures are codes.** Peace then point = next tab, point then open palm = Alt+Tab, open palm then
  OK = Esc. Nothing in the shape suggests the action, so they have to be memorised.
- **Many hidden states.** Start-up choice (Gestures / Voice / Both), armed, scroll mode, cursor mode,
  type mode, paused, mic muted, live / dry run.
- **One shape, many meanings.** A fist disarms, scrolls down in scroll mode and drags in cursor mode.
  The OK sign types, clicks, and is part of the Esc and refresh codes.
- **A different exit for every mode.** Scroll mode: open palm. Cursor mode: voice or button. Type mode:
  let go of the OK sign.
- **Invisible timing.** 1 s to arm, 0.3 s per shape, 1.5 s before a code times out.

## Principles

1. **Voice names things, gestures move things.** Anything with a name (open, search, set volume, lock,
   refresh) is said. Gestures are for what is continuous or spatial: pointing, scrolling, dragging,
   and quick next / previous.
2. **Movements, not codes.** A gesture should look like what it does.
3. **One meaning per shape, everywhere.**
4. **One way home.** The same gesture, or "Vision, stop", always returns to the normal state and ends
   whatever is going on (typing, dragging, scrolling).
5. **Few states, always visible.** The panel always shows the state and what each shape does in it.
6. **Measured.** Every new gesture gets a check for how often it is recognised and how often it fires
   by accident, like `gesture_eval` and `cursor_check` before.

## The draft

### States (only two for the hand)

| State | How to get there | What the hand does |
|---|---|---|
| **Off** (normal) | start-up; **fist held 1 s**; "Vision, stop"; no hand seen for about 10 s | nothing: you use the laptop as usual. Voice works as always. |
| **On** | **open palm held 1 s** (as today); "Vision, gestures on" | the gestures below |

Typing is a third state, started and stopped by voice (see below), with the hand off while it runs.

### Gestures while On

| Gesture | Does | Replaces |
|---|---|---|
| **Open palm, swipe left / right** | previous / next tab | PF / PI codes |
| **Point** | the cursor follows the finger (no separate cursor mode) | IP code, cursor mode |
| **OK sign, quick** | click | OK click in cursor mode |
| **OK sign, held and moved** | drag | fist drag |
| **Three fingers, then close to a fist** | minimise the window in front | (new) |
| **Fist, then open to three fingers** | bring back the window just minimised, maximised (otherwise maximise the window in front) | (new) |
| **Open palm, then peace** (as today) | scroll mode: point = up, peace = down, open palm = leave | unchanged |
| **Fist held 1 s** | Off (a fist that is part of three fingers → fist does not count) | disarm |

Play / pause stays voice only (decided 28 Dec 2026).

### Voice

Unchanged: wake word, the phrase list, the local LLM for other wordings, a spoken "yes" for risky
steps. Added, because the codes that did them go away:

- "refresh", "go back", "go forward", "switch window" (Alt+Tab), "escape" / "cancel"
- "gestures on" / "gestures off", "stop" (always back to Off, ends typing)
- "start typing" / "stop typing" (type mode by voice instead of holding the OK sign)

### Start-up and the panel

- **No start-up mode picker.** Vision always starts with both camera and microphone available. The
  panel gets **Camera on/off** and **Mic on/off** buttons, so switching needs no restart (this was asked
  for on 26 Dec).
- The panel's state line always reads one of: `Off`, `On: point = cursor · OK = click · swipe = tabs
  · three→fist = minimise · fist = off`, `Scroll mode: point = up · peace = down · palm = leave`, `Typing (say "stop typing")`.

### Removed

All two-shape codes except scroll mode's (PO, PI, PF, PK, IO, IF, OK, OF, IP), cursor mode as a separate
mode, the start-up picker, and type mode by holding the OK sign. Mic mute stays on Ctrl+Alt+M, the panel
button and "Vision, mute mic".

## How it gets built

Each step ends with something the user tries in the app. Riskiest first.

1. **Swipe prototype** (`swipe_check` tool, not in the app): detect open-palm swipes from the hand
   position over time. Measure: swipes caught, and false swipes during ordinary hand movement and
   pointing. Go / no-go for swipes.
   - **First run (28 Dec 2026; its own files were overwritten by the second run, the retuned summary
     `results/swipe_check_retuned.md` is what is left):** every swipe caught, but 5 returns were read
     as swipes the other way (one hand left the view on a swipe and came back 1.1 s later, past the 1 s
     limit), and 1 false swipe in 70 s of no-swipe movement. 31-38% of swipe-round frames had no hand
     (blur, or the hand leaving the view).
   - **Retuned on that recording** (`results/swipe_check_retuned.md`): a move back counts as a return
     unless it ends a palm size past where the swipe started; a swipe must start on an open-palm frame.
     Result: all swipes caught, none the wrong way, still 1 false swipe (a hand opening while it moved).
     The rounds had 13 and 12 swipes by their steady rhythm, not 10. Tuned on one recording only, so a
     second recording is the real check.
   - **Second run (28 Dec 2026, 17:14): not usable.** The hand was seen in only 14-18% of the swipe-round
     frames (82-86% without a hand), and the rounds were not followed (mostly an open palm while
     "pointing around"). Kept as `results/swipe_check_2026-12-28_1714_unusable*`. Since then every run saves
     to its own dated files.
   - **Decision (user, 28 Dec 2026): go.** The first run is good enough; swipes go ahead with the retuned
     rules (travel 1.8 palm sizes, 0.45 s, return rule, start on an open palm).
   - **Light matters (third run, 17:42, round 1 only):** 0 of 10 caught, with the old rules too. The hand
     vanished as each swipe started and came back about 2 s later: in dimmer evening light a fast hand blurs
     and the tracker loses it. A "moving fast, then vanished" rule (`--vanish`) caught only 3 of 10 and added
     a wrong-way swipe in another run, so it is off. Swipes need good light; tabs stay available by voice.
     Ideas not tried: slower swipes with a longer window, a shorter camera exposure.
2. **Three-finger shape and minimise / maximise** in the same tool: tell three fingers apart from open
   palm and peace, and catch the three → fist and fist → three changes. Measured the same way.
   - **First run (28 Dec 2026, `results/three_check_2026-12-28_1803.md`):** the shape is solid: three
     fingers held 99-100% (also tilted), open palm and peace never read as three fingers. Every change
     was caught (20 of 20) and nothing fired in 30 s of everyday movement. But going straight back to
     the starting shape between tries is itself the opposite change: 18 of those were caught too
     (minimise, bring back, minimise, ...).
   - A "fresh start" rule (`--fresh`: the first shape must not come straight from the second) stops that,
     but this recording went straight back and forth, so it cannot show how well it works.
   - **Decision (user, 28 Dec 2026): fresh start.** After a minimise, going straight back to three fingers
     does nothing; open the palm or drop the hand between tries (a rest of 0.6 s without a clear shape
     also starts fresh). Now the default; checked with a short rerun of the change rounds.
   - **Rerun with fresh start (28 Dec 2026, 19:03, `results/three_check_2026-12-28_1903.md`):** every try
     caught, 1 of the other kind in each round, nothing in 30 s of everyday movement. One stray came from
     a hand closing through peace for 2 frames, so a shape now has to last 0.1 s to count (passed through
     otherwise). Replayed (`..._1903_retuned.md`): every try caught (13 and 11: more tries than the 10
     asked, by the recording), **none of the other kind, no false ones.** Go.
3. **One "On" state**: pointer, OK click / drag, swipes, minimise / maximise and scroll mode together in the app; fist = Off
   everywhere. Gesture self-test updated.
   - **Built and tried (28 Dec 2026): the user found the gestures fine.** Scroll mode was not
     obvious, so the On line on the camera picture now says "palm->peace=scroll" too. `gesture/hand_control.h` replaces the
     two-shape codes in the app (`SequenceEngine` stays only for its old self-test until step 6).
     `gesture/window_ops.h` minimises and brings back windows (newest first, up to 20 remembered).
     `tools/hand_control_selftest`: 36 checks on made-up frames, all passing.
   - **Drag moved to the OK sign, click on release** (the user's choice, 28 Dec 2026): a held fist now
     means Off, so it can no longer grab. A quick OK sign (0.12–0.8 s) clicks when it is let go; an OK
     sign held still 0.5 s grabs, moving drags, opening the hand drops. Clicks come about 0.1 s after
     the sign is let go.
   - A fist that starts within 0.8 s of three fingers was a minimise and never turns Off.
   - Until step 4: "Vision, cursor on / off" and the panel's HAND button turn gestures On / Off; type
     mode cannot be started (the OK sign only clicks); refresh, back, Alt+Tab and Esc are not
     available (their voice phrases come in step 4; play / pause already has one); mic mute is Ctrl+Alt+M or the MIC button.
4. **Voice**: the new phrases, "stop", typing by voice.
   - **Built and tried (29 Dec 2026): the user found it works.** New phrases (`src/default_commands.cpp`): refresh / reload,
     go back / back, go forward / forward, switch window / alt tab, escape, gestures on / off (the old
     "cursor on / off" kept), start typing, stop typing, stop. "Vision, stop" ends typing and turns
     gestures Off (which also leaves scroll mode). "next page" / "previous page" were left out: too close
     to next / previous tab.
   - **Typing by voice:** after "Vision, start typing" everything said is typed, no wake word needed,
     until "stop typing" (with or without "Vision") or "Vision, stop". A bare "stop" is typed, since it
     could be dictation. Gestures go Off while typing. While the PC plays sound nothing is typed, but
     "stop typing" is still heard.
   - `tools/voice_phrases_selftest`: 37 checks, all passing; `voice_llm_selftest` still passes.
5. **Panel**: no picker, Camera / Mic buttons, the state line.
   - **Built and tried (29 Dec 2026): the user found it works.** `app/vision.cpp`: the start-up picker is gone; Vision starts
     with camera and microphone on. `--mode voice` starts with the camera off, `--mode gestures` skips
     the speech model (less memory), as before.
   - Buttons: LIVE, MIC (mutes the mic for every app, as before), **CAM** (opens / closes the camera,
     its light goes off; gestures go Off and the pointer is let go), HAND (gestures On / Off), STOP.
     HAND or "Vision, gestures on" opens the camera if it is closed.
   - A band across the top always shows the state: OFF (hold an open palm 1 s), GESTURES ON,
     SCROLL MODE, TYPING (red) or CAMERA OFF. The hints for each state stay on the camera picture.
   - The hand models are always loaded, so CAM works at once. If the camera stops sending pictures,
     Vision carries on with voice and shows CAMERA OFF instead of quitting; no camera at start-up does
     the same. The panel docks again when its height changes.
6. **Remove** the old codes; README, notes and the commands PDF updated; measurements written up.
   - **Done (29 Dec 2026).** Removed `gesture/sequence_engine.*` (the two-shape codes), `tools/gesture_selftest`
     and the OK-sign type hold (`VoiceWorker::setTypeHold` / `typeHeld`); `actions::requestCursorMode` /
     `takeCursorRequest` renamed `requestGestures` / `takeGesturesRequest`. Every target builds and all six
     self-tests pass (hand_control, three, swipe, cursor, voice_phrases, voice_llm).
   - **A slip from step 4, fixed here:** the commands were renamed "Gestures on / off", but the local LLM's
     notes (`src/llm_planner.cpp`) and the expected answers in `tools/llm_sentences*.txt` still said
     "Cursor mode on / off": the LLM got the two gesture commands without their explanation, and `llm_check` would
     have marked right answers wrong. Renamed only;
     the prompt was not tuned on the held-out set. `llm_check` has not been rerun since.
   - README, `docs/PROJECT_NOTES.md` (section 21) and the commands sheet (`docs/commands_sheet.html`, printed to
     `docs/Vision_gestures_and_commands.pdf`) describe the new controls; the swipe and three-finger
     measurements are in the README's Results.

## Decisions (user, 28 Dec 2026)

1. **Swipes:** previous / next **tab** everywhere first. App-aware swipes (slides, tracks) may come later.
2. **Typing:** **by voice**, "start typing" / "stop typing". The OK sign is only click.
3. **Play / pause:** **voice only**. No palm-push gesture.
4. **Auto-off:** **yes**, gestures go Off when no hand is seen for about 10 s.

5. **Scroll mode stays as it is** (open palm then peace; point = up, peace = down, open palm = leave).
   No peace-joystick scrolling. Inside scroll mode, point means up rather than cursor: the one place a
   shape changes meaning, kept on purpose.
6. **New: three fingers ↔ fist.** Closing three fingers into a fist minimises the window in front;
   the reverse maximises. Needs a new "three fingers" shape (index, middle and ring up).

7. **Fist → three fingers brings back the window that was just minimised** (restored and maximised).
   With nothing minimised by Vision, it maximises the window in front. Vision remembers the last
   few windows it minimised, so repeating it brings them back newest first.

Still open:
- Gaze / head pointing stays a stopped experiment (assumed yes).
