# Vision

Offline hand-gesture and voice control for Windows, written in C++. Everything runs on the CPU, with no cloud services.

Say **"Vision, set volume to 30"**, **"Vision, search YouTube for lofi music"** or **"Vision, open file report"**, or switch tabs with a swipe of your hand. Gestures and voice run together, from a small control panel that stays out of the way.

## Why I built it

It started with scrolling. I was tired of reaching for the arrow keys, so I built a webcam gesture app to scroll and control media hands-free, and kept adding gestures as I used it. Then, after watching an edit of the series *VisionQuest*, I wanted a laptop I could simply talk to, so I added offline voice control and combined the two into one program, named after the series. Most of the work since has gone into making it **reliable**: measuring accuracy and building guards so it does not run a command you did not give.

## What it does

**Gestures.** A webcam tracks one hand (MediaPipe palm detection and hand landmarks, run with OpenCV DNN) and recognises six hand shapes. Hold an open palm to turn gestures **On**: then one finger steers the mouse cursor, the OK sign clicks and drags, open-palm swipes switch tabs, three fingers closed to a fist minimises a window, and open palm then peace scrolls. A fist held 1 s turns them **Off**.

**Voice.** The microphone feeds [whisper.cpp](https://github.com/ggml-org/whisper.cpp) (`base.en`, CPU only). Commands start with the wake word **"Vision"**. A command only runs when the match is clear; ordinary speech, and sound from videos or music, does nothing. Requests in your own words ("Vision, I need to do some maths") go to an optional **local LLM** (Ollama), which may only choose Vision's own commands.

**Control panel.** A small always-on-top panel in the bottom-right corner shows the camera, what Vision heard and what it did. A band across its top always says the state: **OFF**, **GESTURES ON**, **SCROLL MODE**, **TYPING** or **CAMERA OFF**. Its buttons are **LIVE / DRY RUN**, **MIC**, **CAM**, **HAND** and **STOP**. It never takes the keyboard focus, so key presses from gestures and voice always reach the window you are using.

## Running it

```
.\build\Release\vision.exe
```

It starts with the camera and the microphone both on, and gestures Off. The **CAM** button closes and reopens the camera (its light goes off) without a restart; **HAND** turns gestures On and Off; **MIC** mutes the microphone for every app. `--mode voice` starts with the camera off; `--mode gestures` does not load the speech model at all (less memory).

- It starts **live** (commands really run). Use `--dry-run`, or the LIVE button, to only show what would happen.
- **Ctrl+Alt+Q** quits from anywhere; **Ctrl+Alt+M** mutes or unmutes the microphone from anywhere.
- Vision answers out loud only when it needs you: a question before a risky command ("Lock computer?") or a short error ("Didn't catch that", "File not found"). Otherwise it beeps. `--quiet` switches to beeps only.
- Whisper uses a short audio window by default (since 27 Dec 2026): about 1-1.4 s per command instead of 3-4.6 s, but whisper repeats the command more often ("vision, open notepad, vision, open notepad, ..."; the loop guard keeps one copy). `--no-fast` brings the full window back.
- Scroll mode scrolls 4 wheel notches a second (it was 10: too fast). `--scroll-speed N` sets 1-20.
- If [Ollama](https://ollama.com) is running, the local LLM fallback turns on by itself (see below). `--no-llm` turns it off.

## Voice commands

Say "Vision" and the command in one go, or say "Vision", wait for the beep, then say the command.

| Group | Examples |
|---|---|
| Volume and media | set volume to 30 (0-100, also "volume 30 percent", "volume to thirty"), volume down, mute, play / pause, next song, previous song |
| Windows and browser | show desktop, take a screenshot, next tab, previous tab, close tab, scroll up, scroll down, refresh, go back, go forward, switch window (Alt+Tab), escape |
| Apps | open Chrome, Edge, Firefox, VS Code, Notepad, Calculator, File Explorer, Settings, Task Manager |
| Websites | open YouTube, open GitHub, open Gmail |
| Web search (Firefox) | search for black holes, google relativity, look up C++ vectors, search YouTube for lofi music, search GitHub for whisper cpp |
| Files | open file report, run file setup: looks in Desktop, Documents and Downloads. Programs and scripts ask for a spoken "yes" first. |
| Microphone | mute mic (unmute with Ctrl+Alt+M or the MIC button) |
| Gestures | gestures on, gestures off (opens the camera if it is closed) |
| Typing | start typing, stop typing (see Type mode below) |
| Vision itself | pause listening, resume listening, stop (ends typing and turns gestures Off) |
| Asks first | lock computer (runs only after you say "yes"; then Vision closes itself, so nothing keeps listening or watching while you are away. Start it again after you unlock) |

## Say it your own way: the local LLM fallback

The phrases above run instantly. Anything else said after "Vision" goes to a small language model running on the laptop through [Ollama](https://ollama.com) (`qwen2.5-coder:7b`), which turns it into Vision's own commands:

| You say | Vision runs |
|---|---|
| "Vision, I need to do some maths" | Open Calculator |
| "Vision, make it a bit louder" (volume at 40%) | Set volume 50 |
| "Vision, open notepad and write hello world" | Open Notepad, then types "hello world" |
| "Vision, go three tabs to the right" | Next tab, 3 times |
| "Vision, lock it up, I'm leaving" | asks "Lock computer?" and waits for "yes" |
| "Vision, what time is it" | nothing (says "Didn't catch that.") |

- **It can only use Vision's commands.** The model's answer is forced into a fixed JSON shape whose command names are an exact list, at most 3 steps. It cannot invent an action, run a program of its choice or reach the internet; risky commands still need a spoken "yes".
- **It is a fallback.** A listed phrase never goes to the model. Unclear speech, speech without the wake word, and anything heard while the PC was playing sound never do either.
- **Offline.** Ollama runs the model on this machine; Vision talks to it at `127.0.0.1` only.
- **Setup:** install Ollama, run `ollama pull qwen2.5-coder:7b` (4.7 GB), and keep the Ollama app running. Vision finds it at start and loads the model in the background (about 20-30 s; the panel shows "(LLM loading)"). The model stays loaded (4.8 GB of memory) while Vision runs and is freed when Vision closes. Without Ollama, voice works as before.
- Each request takes about **1.5 s** on this laptop's CPU (3 s for several steps). See Results for accuracy.

## Hand gestures

Six shapes: **open palm**, **fist**, **peace sign**, **pointing**, **OK sign** and **three fingers** (index, middle and ring up). They are told apart by which fingers are up. (A pinch was a shape until 27 Dec 2026; it was dropped because a loose fist was often read as a pinch.)

The controls were redesigned in December 2026 (plan and measurements: [docs/INTERACTION_REDESIGN.md](docs/INTERACTION_REDESIGN.md)). The old version used two-shape codes ("peace then open palm = play / pause") that were hard to remember; now there is one **On** state where each gesture does what it looks like.

- **On:** hold an open palm for 1 second (or say "Vision, gestures on", or press HAND). **Off:** hold a fist for 1 second, say "Vision, gestures off" or "Vision, stop", or show no hand for 10 seconds.

| While On | Does |
|---|---|
| Point | moves the mouse cursor (see Cursor below) |
| OK sign, quick | left click, when you let go |
| OK sign held still 0.5 s | grab: move to drag, open the hand to drop |
| Open palm swiped right / left | next / previous tab |
| Three fingers closed into a fist | minimises the window in front |
| Fist opened into three fingers | brings back the window just minimised, maximised (newest first); with none, maximises the window in front |
| Open palm, then peace | scroll mode: point scrolls up, peace scrolls down, open palm leaves |

- After a minimise, open your palm or drop your hand before the next try: going straight back from fist to three fingers does nothing, so trying twice never undoes itself.
- A fist that comes from three fingers is a minimise, never Off.
- Things voice does better (play / pause, volume, tracks, refresh, back, Alt+Tab, Esc, screenshot) have no gesture.
- Swipes need good light: in dim evening light a fast hand blurs and the tracker loses it (see Results). Tabs also work by voice.

## Cursor: the finger as a mouse

Whenever gestures are On (and not in scroll mode), the pointing finger steers the cursor.

- **Steer:** make the point shape and hold it still for a moment. Where your fingertip is then becomes the anchor (a grey ring follows the cursor; it turns blue). Move your finger away from that spot and the cursor moves that way, faster the further you go, like a joystick. Small wobbles near the anchor do nothing.
- **Stop:** let go of the point shape (or move back to the anchor). The cursor stops at once.
- **Click:** make the **OK sign** and let go: one left click, about 0.1 s after you let go. It never clicks while the cursor is moving.
- **Drag:** make the OK sign and hold it still for half a second: the left button goes down. Move your hand to drag; open your hand to drop.
- In dry run the ring shows what would happen, but the cursor does not move and nothing is clicked.

Distances are measured in palm sizes, so it works the same near the camera and further away. The cursor moves on its own thread about 200 times a second, smoothly between camera frames. Measured with `cursor_check` (see Results).

## Type mode: dictation by voice

Say **"Vision, start typing"** (or "Vision, dictate"). From then on Vision **types what you say** into the window you are using, with no wake word needed, and a red **TYPING** band shows on the panel. Gestures go Off while you type.

- Stop with **"stop typing"** (with or without "Vision") or **"Vision, stop"**. A bare "stop" is typed, since it could be part of what you are dictating.
- Whisper's own capitals and punctuation are kept ("Hello, how are you?"), and a space is added between pieces.
- Say **"new line"** to press Enter (Vision never presses Enter otherwise, so nothing is run by accident in a terminal) and **"delete that"** to erase the last piece.
- Nothing is typed while the PC is playing sound, so a video's voice cannot end up in your document; "stop typing" is still heard then. Silence that whisper turns into "Thank you." or "[BLANK_AUDIO]", and repetition loops, are skipped too.

## How it avoids wrong commands

```
microphone -> speech detector -> whisper.cpp -> wake word -> guards -> command router -> action
```

1. **Speech detector.** Calibrates on 2 s of room noise, then cuts the audio into utterances.
2. **Whisper,** given the list of commands as context, which makes it mishear them far less (see results).
3. **Command router.** Cleans the text ("can you", "please" and similar are dropped) and compares it with every known phrase by edit distance. A command runs only if the best match scores at least **0.90**, beats the runner-up by **0.05**, whisper's confidence is at least **0.30** and its no-speech estimate is at most **0.60**. When the words were clear but no phrase matches, the local LLM fallback may be asked, under the same guards below.
4. **Guards against sound that is not you:**
   - **Speaker guard.** Vision measures the PC's own audio output. If a video or song was playing while it heard a command, it becomes strict: the wake word must be exactly "Vision" and the match near-perfect (0.97).
   - **Whisper loop guard.** Whisper sometimes repeats itself ("vision, next tab, vision, next tab, ..."). Its output is capped to what fits the clip, and a repeating transcript is cut to one copy and judged strictly.
   - **Repeat guard.** The same command is not run twice within 1.5 s.
   - **Confirmation.** Locking the computer and running programs need a spoken "yes". Vision asks with a short spoken question that never contains a confirm word itself, and it ignores the microphone while it is speaking, so it cannot answer its own question.

## Results

`accuracy_test` on 17 commands (2 repetitions each, 34 trials) and 6 ordinary sentences (2 each, 12 trials). One speaker, `base.en`, 4 threads, CPU.

| Run | Setup | Correct | Wrong command | Missed | False triggers |
|---|---|---|---|---|---|
| 1 | With a wake-phrase prefix, early filter | 12/34 (35%) | 0 | 22 | 0/12 |
| 2 | Command only, filter fixed | 21/34 (62%) | 0 | 13 | 0/12 |
| 3 | Same as 2, plus the command list given to whisper | **31/34 (91%)** | **0** | 3 | **0/12** |

- **How much to trust these numbers.** The test set is small: 31 of 34 is consistent with a true rate anywhere from about 77% to 97%, and zero wrong commands in 34 trials only shows the rate is probably below 10%. One speaker; runs 2 and 3 were done in one session. A larger evaluation (more speakers, background audio, `--fast` vs normal) is planned.
- **Speed.** Whisper takes about 1.3 s per command on its own, and 2-4 s while the hand models share the CPU. With the short window (now the default) it took 0.9-1.4 s in the 27 Dec 2026 run, but whisper repeated itself on 9 of 11 commands; the loop guard caught them, and 3 were lost because a repeat is judged strictly. Still to be tuned.
- **Gestures.** Measured with `gesture_eval` (six shapes, straight / tilted / far): 88% of frames correct at first, with fists far away often read as a pinch. A new pinch rule chosen from measured hand distances raised it to **98.8%**, and fist-read-as-pinch from 36 of 150 frames to 0 (see `results/gesture_runs.md`).
- **Hand tracking.** The slow palm detector now runs only when the hand is lost; in between, the hand is followed from the last frame's landmarks. Model time per frame went from about 88 ms to **16 ms**, with the detector running on 8% of frames. In that run (bright light and a mirror behind the hand) accuracy was 89%, lower than the 98.8% run, mostly a tilted fist drifting to "open palm" and rounds at about 120 cm (see `results/gesture_runs.md`).
- **Swipes** (redesign step 1). Measured with `swipe_check`: every swipe caught and none read the wrong way after one retune (a move back counts as a return unless it ends a palm size past where the swipe started), 1 false swipe in 70 s of ordinary movement. In dim evening light it caught 0 of 10, because a fast hand blurs and the tracker loses it. Tuned on one recording, so treat it as a first check. See `results/swipe_check_*`.
- **Three fingers <-> fist** (redesign step 2). Measured with `three_check`: three fingers held 99-100% of frames (also tilted), and open palm and peace were never read as three fingers. With the "fresh start" rule, replayed with the final settings, every try was caught (13 and 11 tries), none fired the opposite action and nothing fired in 30 s of everyday movement. See `results/three_check_*`.
- **Cursor.** Measured with `cursor_check` on 1.5 cm dots: the first version crept when the finger was meant to be still (54% of frames), because the anchor was set while the finger was still rising into place; waiting until the fingertip settles fixed it (0%). Clicking (then with a pinch) hit **9 of 9** dots, 0.3 cm from the centre, with **0 accidental clicks** in 20 s of steering, but took about 10 s per click, mostly slow travel; a faster speed setting overshot and was rejected. The OK sign replaced the pinch afterwards; click on release and the OK-sign drag (redesign step 3) were tried by hand, not measured. See `results/cursor_runs.md`.
- **Gaze mode (experiment, stopped).** Pointing at the screen by turning the head, then snapping to the nearest button, was built and measured in three steps but not added to the app. The face was found in 100% of frames; head angles come from MediaPipe's 468-point face model, because the simpler YuNet points barely followed nodding. Pointing error was about **1.3 cm** with 0.8 cm wobble on a 30 cm screen; smoothing could not remove the wobble, since it is real head movement. Snapping to UI Automation elements needed several rounds of rules before the highlight stopped flickering (231 changes a minute down to 36, flicker-backs 38 to 0). It worked, but did not feel reliable enough to use every day, so it was stopped before clicking was added. Details and every run: `results/head_pointing_runs.md`.
- **Local LLM fallback.** Measured with `llm_check` on sentences worded differently from Vision's phrases, typed (not spoken), phrase matcher first and the LLM only for what it leaves:

  | Sentence set | Phrase matcher alone | Phrase matcher, then LLM | Ran something it should not |
  |---|---|---|---|
  | 72 sentences, used to tune the prompt | 16 (22%) | 67 (93%) | 1 |
  | **43 new sentences, written before tuning and never tuned on** | 13 (30%) | **36 (84%)** | 1 |

  The 84% is the honest number; the 93% is on the set the prompt was tuned on. Three models were compared: `qwen3:1.7b` got 57%, `qwen3:4b` was as accurate as `qwen2.5-coder:7b` but 2-3 times slower (it writes its JSON with spaces and line breaks, twice the tokens). The two wrong actions were comments taken as requests ("I like this song" pressed play / pause). See `results/llm_check_*.md`.
- **Known limits.** Single short words ("mute", "yes") are the least reliable. Without the local LLM, only listed phrasings work: "gonna play some music" is rejected. With it, a comment about what is playing can still press play / pause, and a sentence that starts like a listed search ("search YouTube for cats and turn it up") is taken by the phrase matcher whole. The speaker guard measures what the PC plays, not what the microphone hears, so with headphones it is stricter than it needs to be.

## Build

**Requirements:** Windows 10/11, Visual Studio Build Tools (MSVC), CMake 3.16 or newer (the copy included with the Build Tools works), Git, and [vcpkg](https://github.com/microsoft/vcpkg) with OpenCV (`vcpkg install opencv:x64-windows`).

**Optional:** [Ollama](https://ollama.com) with `qwen2.5-coder:7b`, for the local LLM fallback. Nothing extra is needed to build: Vision talks to Ollama over HTTP with WinHTTP, part of Windows.

**First time:** run `powershell -ExecutionPolicy Bypass -File scripts\setup.ps1`. It downloads `miniaudio.h`, the whisper model and the two hand models if they are missing (and the two face models, used only by the gaze experiment).

**Files you need in place**
- `models/palm_detection_mediapipe_2023feb.onnx` and `models/handpose_estimation_mediapipe_2023feb.onnx` (about 4 MB each, not stored in git; `setup.ps1` downloads them): MediaPipe palm detection and hand landmarks from the [OpenCV Zoo](https://github.com/opencv/opencv_zoo), under the Apache 2.0 licence.
- `models/ggml-base.en.bin` (about 147 MB, not stored in git):
  ```
  Invoke-WebRequest -Uri "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en.bin" -OutFile "models\ggml-base.en.bin"
  ```
- whisper.cpp is downloaded by CMake the first time you configure.

**Configure and build** (use your own vcpkg path)
```
cmake -B build -DCMAKE_TOOLCHAIN_FILE=C:/dev/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Release
```
Always use the **Release** configuration; Debug is many times slower. Close a running program before rebuilding it.

**Other programs** in `build\Release\`:

| Program | What it is |
|---|---|
| `gesture` | Gestures only, with a full-size camera window (starts live) |
| `vision_cli` | Voice only, in a console (dry run unless `--live`) |
| `stt_cli` | Speak or type a sentence and see exactly how it is decided (dry run) |
| `accuracy_test` | Measures accuracy, wrong commands and false triggers; writes a CSV; never runs commands |
| `gesture_eval` | Measures hand-shape recognition: asks for each shape straight on, tilted and far away, and writes a confusion matrix to `results/gesture_eval.md`; never presses keys |
| `cursor_check` | Measures the cursor: steering onto dots, and with `--click` clicking (caught by an invisible test window, so nothing else is clicked) |
| `swipe_check`, `three_check` | Measure swipes and three fingers <-> fist in rounds (with ordinary movement that must not fire); every run saves its own dated files in `results/`; never press keys |
| `hand_control_selftest`, `swipe_selftest`, `three_selftest`, `cursor_selftest` | Check the gesture logic (On / Off, swipes, minimise / bring back, click and drag) on made-up frames, no camera |
| `voice_phrases_selftest` | Checks the voice phrases and the "stop typing" rules, in dry run |
| `type_check` | Checks that type mode puts the right characters on screen, in a small text window of its own; stops if another window comes to the front |
| `llm_check` | Measures the local LLM fallback on test sentences (`tools/llm_sentences*.txt`) against the phrase matcher; `--model` to compare models. Needs Ollama; never runs commands |
| `voice_llm_selftest` | Checks the fallback's rules (when the LLM is asked, "yes" for risky steps, strict mode, repeat guard) with a fake LLM; `--real` also uses the real model, in dry run |
| `face_check`, `pointing_eval`, `snap_check` | The gaze-mode experiment: is the face found, how well head pointing hits dots on screen, and what it would snap to. They never click or move the mouse, and save only numbers |

`vision` writes `vision_log.csv`: every utterance, what was heard, the decision, timings, and whether the PC was playing sound. It contains what you said, so it is not committed.

## Project layout

```
app/vision.cpp             main program: control panel, camera loop
main.cpp                   gestures-only app with a full-size camera window
gesture/
  hand_tracker.h           palm detector + 21 hand landmarks (OpenCV DNN)
  gestures.*               finger logic and the six shapes
  hand_control.h           On / Off, scroll mode, and which gesture fires (pure logic, timed by the caller)
  swipe_detector.h         open-palm swipes
  three_fist.h             three fingers <-> fist changes, with the fresh-start rule
  window_ops.h             minimise and bring back windows (newest first)
  gesture_pipeline.*       one camera frame in, gesture state and on-screen display out
src/
  audio_capture.*          microphone capture (miniaudio)
  utterance_detector.*     cuts the audio stream into utterances
  stt.*                    whisper.cpp wrapper
  command_router.*         text cleanup, fixed / number / text commands, matching, gates, loop detection
  voice_session.*          wake word, pause, confirmation, strict mode, repeat guard
  voice_worker.*           the whole voice side on its own thread, plus the speaker meter
  default_commands.*       the command list
  actions.*                key presses, opening apps, files and URLs
  system_audio.*           speaker volume, mic mute, output meter (Windows Core Audio)
  file_finder.*            finds a file by its spoken name
  tts.*                    spoken replies (Windows voice, SAPI)
  dictation.*              type mode: what to type, "new line", "delete that", phantom-text filter
  ollama_client.*          talks to a local Ollama server (WinHTTP)
  llm_planner.*            local LLM fallback: prompt and JSON schema from the command list, checks the answer
  json_lite.h              small JSON parser
cursor/                    the cursor: steering, smooth cursor mover, OK-sign click and drag
gaze/                      gaze-mode experiment (not used by the app): face points, head angles,
                           calibration and smoothing, on-screen markers, UI Automation snapping
tools/                     the other programs above (measuring tools and self-tests), the LLM test
                           sentences, and the gaze tools
scripts/setup.ps1          downloads miniaudio.h, the whisper model, and the hand and face models
results/                   measured runs (voice, gestures, cursor, local LLM, gaze experiment)
docs/PROJECT_NOTES.md      design notes, decisions and next steps
docs/INTERACTION_REDESIGN.md  the December 2026 controls redesign: decisions, steps and measurements
models/                    all models downloaded by setup.ps1 (not in git)
```

## Roadmap

1. Demo video.
2. Unit tests for the router and voice session, run automatically on GitHub.
3. A larger evaluation: more speakers, background audio, `--fast` vs normal, latency.
4. One shared key-sending layer for gestures and voice.
5. Spoken replies, and a faster dedicated wake-word detector.
6. ~~Gaze mode~~: tried as an experiment and stopped (see Results).

The original gesture-only version is tagged [`v1-gestures`](../../tree/v1-gestures).

## Credits

- Hand detection and landmark models: MediaPipe, via the [OpenCV Zoo](https://github.com/opencv/opencv_zoo).
- Speech recognition: [whisper.cpp](https://github.com/ggml-org/whisper.cpp). Audio capture: [miniaudio](https://github.com/mackron/miniaudio).
- Local LLM: [Ollama](https://ollama.com) running Qwen2.5-Coder 7B (Apache 2.0).
- Developed with assistance from Claude.
