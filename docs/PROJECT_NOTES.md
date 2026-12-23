# Vision project notes

Design notes, decisions, current state and next steps. Written December 2026 after one long working session. It is also written so that it can be pasted into a new chat to bring an assistant up to speed.

## 1. The project in short

**Vision** is an offline, hands-free control system for Windows, written in C++. Inputs: hand gestures (webcam), voice (microphone, wake phrase "Hey Vision"), and later eye gaze. They feed a command router that triggers actions (key presses, mouse wheel, opening apps) and, later, spoken replies.

**The user's goals:** useful to them day to day, fully offline, and strong on a CV: clean modules, measured accuracy and latency, a demo video. They like innovative projects that make daily life easier. They study computer science at IITM; their real love is physics and maths. They solve about 1600-rated coding problems and are comfortable with C++ but are new to CMake and Windows APIs, so they want exact commands and step-by-step instructions.

**Environment**
- Windows laptop, 32 GB RAM, Intel integrated graphics (OpenGL 4.3). No usable GPU compute, so everything runs on the CPU.
- VS Code, CMake, MSVC, vcpkg (installed at `C:/dev/vcpkg`, OpenCV 4.14). Native C++ only; they do not want Python.
- GitHub account `rajivadithyas-rgb`, repo `Hand-Gestures-Control`. The newest work lives on a branch called `vision`. `main` still holds the original gesture-only version (intended tag: `v1-gestures`).
- PowerShell is the terminal. Long commands pasted across several lines have broken before: give commands on one line each.

## 2. Architecture

```
inputs: microphone | webcam gestures | (later) gaze
          -> command router (matching, safety checks)
          -> actions: SendInput, ShellExecute, (later) UI Automation, spoken replies
```

**Voice path:** miniaudio (16 kHz mono) -> energy-based speech detector -> whisper.cpp `base.en` on CPU -> wake phrase -> command router -> action.

**Planned gaze mode:** gaze picks a rough screen region, the cursor snaps to the nearest clickable element using UI Automation, and a pinch gesture or a spoken "click" does the click. A webcam alone gives only rough gaze (several degrees of error), which is why the snap step exists; calibration and smoothing will be needed.

## 3. Build order and status

1. Wake word plus rule-based voice commands: **done** (working, measured).
2. Spoken replies plus an optional small local language model: **not started**.
3. Merge the gesture model: **code written, not yet tested** (see section 4).
4. Gaze mode: **not started**.
5. Polish, an app/frontend, and a demo video: **later**. The user said the frontend comes after the raw code works.

## 4. What exists

**Programs** (all built with `cmake --build build --config Release`, outputs in `build\Release\`):

| Program | What it does | Tested by the user |
|---|---|---|
| `gesture` | Hand-gesture app (camera window). **Starts live**: `liveKeys = 1` in `main.cpp`. | Yes (before and after the module split) |
| `stt_cli` | Speak or type a sentence, shows how it is decided. Dry run by default. | Yes |
| `accuracy_test` | Measures accuracy, wrong commands, false triggers; writes a CSV. Never runs commands. | Yes |
| `vision_cli` | Hands-free console version: wake phrase, then command. Dry run unless `--live`. Writes `vision_log.csv`. | Yes (dry run) |
| `vision` | Gestures and voice in one program; voice on its own thread; press L in the window to go live. | **No. Written and syntax-checked only, not yet built on Windows.** |

**Source layout**
```
main.cpp                      gesture app camera loop
app/vision.cpp                combined program (untested)
gesture/hand_tracker.h        palm detector + hand landmarks (header-only, OpenCV DNN)
gesture/gestures.*            finger logic, six symbols
gesture/sequence_engine.*     arming, sequences, scroll mode, key sending
gesture/gesture_pipeline.*    one camera frame in, gesture state + on-screen display out (used by main.cpp and vision)
src/audio_capture.*           microphone (miniaudio), streaming mode
src/stt.*                     whisper.cpp wrapper: text, confidence, no-speech, timeout, optional prompt
src/utterance_detector.*      cuts audio into utterances; calibrates on 2 s of room noise
src/command_router.*          normalize text, wake-phrase split, fuzzy match, safety gates
src/voice_session.*           wake -> command -> confirm state machine; no audio or Windows code (testable)
src/voice_worker.*            all of the voice side on one thread (untested on Windows)
src/default_commands.*        the command list
src/actions.*                 SendInput, ShellExecute, beeps; everything is a no-op until setLive(true)
tools/                        stt_cli, accuracy_test, vision_cli
third_party/miniaudio.h
models/                       two MediaPipe .onnx files (OpenCV Zoo); ggml-base.en.bin downloaded, not in git
```

**Repo state:** a working folder was accidentally deleted (only `models/` survived) and rebuilt from the latest project files. Before that, local `vision` and `origin/vision` had each gained one different commit, the push to `main` was rejected because GitHub's `main` had a commit the local one lacked, and `vision_log.csv` (which contains spoken transcripts) had been committed. Cleanup plan: rebuild on top of `origin/vision`, remove `vision_log.csv` from git (`.gitignore` now excludes it), do not push `main`, and tag the original gesture-only version `v1-gestures`. The combined `vision` program (`app/vision.cpp`, `gesture/gesture_pipeline.*`, `src/voice_worker.*`) is written but has **not yet been built or tested on Windows**.

## 5. Key technical details

- **whisper.cpp** v1.7.5 via CMake `FetchContent` (static, CPU only, `use_gpu = false`). Model `models/ggml-base.en.bin`. `small.en` and `tiny.en` are options.
- Whisper always processes a fixed 30 s window, so a short command costs about the same as a long one. `--fast` shrinks that window (`audio_ctx`); it was added but its accuracy effect has **not been measured yet**.
- Decode settings for commands: greedy, no temperature fallback (`temperature_inc = 0`; fallback retries made unclear audio very slow and caused a hang), `max_tokens = 64`, 8 s abort timeout.
- **`--prompt`:** giving whisper the command list as `initial_prompt` raised accuracy from 62% to 91% in testing. In `vision_cli` and the voice worker it is on by default and also includes "Hey Vision." and "yes, no".
- **Router gates** (a command runs only if all hold): match score >= 0.90 (character-level edit-distance similarity), margin over runner-up >= 0.05, whisper token confidence >= 0.30, no-speech probability <= 0.60. The confidence gate was originally 0.50, and it wrongly blocked exact matches (confidence 0.43-0.48 on short clips), so it was lowered.
- **Text cleanup:** lowercase, drop punctuation, drop wake phrase, drop "can you / could you / would you / will you", and filler words (please, um, uh, hmm, kindly, the).
- **Wake phrase:** `splitWake` accepts a hey-like word plus a vision-like word ("hi vision", "okay vision"), or a single vision-like word ("division", "revision"). It misses merged forms such as "heavy".
- **Speech detector:** 20 ms frames, threshold = 3x the 95th percentile of room noise, clamped to 0.010-0.08, 60 ms to start, 500 ms of silence to end, 300 ms lead-in, ignores blips under 0.35 s, cuts at 10 s. Override with `--vad X`.
- **Confirmation:** "lock computer" asks first; a spoken yes/yeah/yep/confirm/do it/sure/ok/okay runs it. Anything else cancels.
- **Cues:** beeps (high on wake, higher on success, low on failure). Audio is drained around a beep so the mic doesn't hear it.
- **Gesture alphabet:** O open palm, F fist, P peace, I point, C pinch, K OK sign. Arm: hold open palm 1 s. Disarm: hold fist 1 s. Hold 0.3 s per symbol; 1.5 s sequence timeout. Sequences: PO play/pause, PI next track, PF previous, PC volume up, PK volume down, CI next tab, CF previous tab, CO Alt+Tab, CP back, CK refresh, OK show desktop, OI screenshot, OC Esc, OP scroll mode (point up, pinch down, open palm exits). Scroll speed is fixed at 10 ticks/s. Copy/paste/undo were deliberately left out so they can't pollute important work.
- The gesture side (`sequence_engine.cpp`) and the voice side (`actions.cpp`) each have their own key-sending code. Removing that duplicate is a planned cleanup.
- Close a running exe before rebuilding it, or Windows can't overwrite it. Always use Release; Debug is many times slower. Clicking inside the console window can freeze output (press Esc).

## 6. Measured results

`accuracy_test`: 17 commands x 2 repetitions (34 trials) plus 6 ordinary sentences x 2 (12 trials). One speaker, `base.en`, 4 threads.

| Run | Setup | Correct | Wrong command | Missed | False triggers |
|---|---|---|---|---|---|
| 1 | "Hey Vision, ..." prefix, early filter (conf gate 0.50) | 12/34 (35%) | 0 | 22 | 0/12 |
| 2 | command only, filter fixed | 21/34 (62%) | 0 | 13 | 0/12 |
| 3 | + `--prompt` | 31/34 (91%) | 0 | 3 | 0/12 |

- Whisper time: median about 1.26-1.34 s per utterance (p95 about 1.3-1.5 s). `vision_cli` reports about 2.1-2.5 s from end of speech to decision (includes the 0.5 s silence wait). Timings were better when the laptop was plugged in.
- Caveats: small sample (31/34 is consistent with roughly 77-97%), one speaker, possible practice effect between runs 2 and 3; aliases were added after run 1. The microphone used was not recorded (the user later said they use a headset with the mic near the mouth).
- **Run 4 was planned but not reported:** `accuracy_test.exe models\ggml-base.en.bin 4 --prompt --hard --reps 5 --out run4_hard.csv`. `--hard` adds sentences containing command words that are not commands, plus silence and desk-tap trials, to check that prompting whisper doesn't make it invent commands from noise.

**Observed in live `vision_cli` use (dry run):** the wake phrase sometimes comes out as "heavy" and is ignored; "mute" was heard as "good night"; "no" as "note"; conversational phrasing ("gonna play some music") scores 0.71 and is rejected. No wrong command has ever run; all failures so far were safe misses.

## 7. Decisions and preferences

- The user said to **stop tuning the voice filters for now** and move on with the raw build; frontend/app polish comes later.
- Safety first: new voice features start in dry run. The old gesture app starts live (kept as it was); to start in dry run, set `liveKeys = 0`.
- No Python. Clean modules, measured numbers and a demo video matter because this is for a CV.
- They paste screenshots of their terminal; send exact one-line commands and ask for the first `error` line when something fails.
- Earlier gesture-app history: they considered a hackathon entry; dropped a "hand as mouse cursor" idea because it wouldn't work well with a webcam; use hand models palm detector + hand landmark ONNX through OpenCV DNN.

## 8. Next steps (suggested order)

1. Build and test `vision` (and re-test `gesture`). Report the exit summary: voice counts, and camera model time per frame with whisper idle vs running. If the camera stutters while whisper runs, try `--threads 3` or `--fast`.
2. Commit it on the `vision` branch; tag `v1-gestures` on `main`.
3. Remove the duplicate key-sending code (move actions into a shared core library; the gesture engine emits through it).
4. Spoken replies (Windows SAPI first, behind an interface so Piper can replace it later).
5. Optional local LLM fallback (llama.cpp, 1-3B, 4-bit) for phrases that do not match: it may only choose from the known command list and must pass the same router gates.
6. Faster/cheaper wake word: consider a keyword spotter (sherpa-onnx has a C++ API; Vosk with a restricted grammar is another option) before whisper, and measure wake detection rate from `vision_log.csv`.
7. Confirmation by gesture (for example a pinch) as an alternative to saying "yes".
8. Gaze mode (largest piece).
9. App/frontend (keep the core free of UI code; `VoiceSession` already reports through callbacks).

## 9. Similar projects found (for reference)

Parts exist elsewhere, but no project found combining all of: offline voice, hand-gesture sequences, and gaze snapping to UI elements, in C++ on Windows. voice-to-claude (Linux dictation with wake word and whisper.cpp), jarvis_dart (sherpa-onnx wake word, whisper.cpp, llama.cpp), Whisper Studio (native Windows C++ dictation), blackvoice (Vosk restricted-grammar wake word), Node (head tracking, blink, voice, cursor magnetism toward UI targets), Project Gameface (Google, head and face control), Talon (mature voice plus eye-tracking system, closed). Positioning for the CV: the integration and the measured engineering, not "first".
