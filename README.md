# Hand-Gestures-Control

Offline hand-gesture and voice control for Windows, written in C++. Everything runs on the CPU, with no cloud services.

> **Status.** The **hand-gesture app** and the **voice engine** each work and are measured. A combined program, `vision`, puts them in one window with the voice on its own thread. It is written but **not yet tested on real hardware**. See [Roadmap](#roadmap).

## What it does

**Gestures.** A webcam tracks one hand and recognises six hand shapes. Short sequences of shapes trigger actions: media keys, tabs, screenshot, scrolling.

**Voice.** A microphone feeds [whisper.cpp](https://github.com/ggml-org/whisper.cpp) (`base.en`, CPU only). Saying "Hey Vision, set volume to 30" runs the command. A filter makes sure a command only runs when the match is clear, so ordinary speech does nothing.

## Programs

| Program | What it is | Starts |
|---|---|---|
| `gesture` | The hand-gesture app (camera window) | **Live**: it presses real keys from the first frame |
| `vision` | Gestures and voice in one program: camera window with a voice panel, voice on its own thread | **Live**. Start with `--dry-run`, or press `L` in the window, to switch to dry run |
| `vision_cli` | Hands-free voice control in a console: wake phrase, then command | Dry run |
| `stt_cli` | Voice test tool: speak or type a sentence and see how it is decided | Dry run |
| `accuracy_test` | Measures voice accuracy, wrong commands and false triggers; writes a CSV | Never runs commands |

The voice-only programs (`vision_cli`, `stt_cli`) are dry-run unless you pass `--live`. In dry run they print what they *would* do and press nothing.

## Hand gestures

Six shapes: **O** open palm, **F** fist, **P** peace sign, **I** pointing, **C** pinch (thumb and index, other fingers down), **K** OK sign.

- **Arm:** hold an open palm for 1 second. **Disarm:** hold a fist for 1 second.
- No single gesture triggers anything. Hold a shape for 0.3 s to enter it, then enter a second one within 1.5 s.
- A bad sequence is cancelled and says so on screen.

| Sequence | Action | Sequence | Action |
|---|---|---|---|
| P then O | Play / pause | C then I | Next tab |
| P then I | Next track | C then F | Previous tab |
| P then F | Previous track | C then O | Alt+Tab |
| P then C | Volume up | C then P | Back |
| P then K | Volume down | C then K | Refresh |
| O then K | Show desktop | O then I | Screenshot |
| O then C | Esc | O then P | Scroll mode |

**Scroll mode:** point to scroll up, pinch to scroll down (hold to keep scrolling), open palm to leave. The speed is fixed at 10 wheel ticks per second.

**Quit:** `Esc` or `q` in the window, or `Ctrl+Alt+Q` from anywhere.

> The gesture app **starts live**. To start in dry run, set `liveKeys = 0` near the top of `main()` in `main.cpp` and rebuild.

## Voice commands

Say "Hey Vision" followed by a command, or say "Hey Vision", wait for the beep, then the command.

- **Sound and media:** set volume to *N* (0-100, e.g. "set volume to 30", "volume 30 percent", "volume to thirty"), volume down, mute, play / pause, next song, previous song
- **Windows and browser:** show desktop, take a screenshot, next tab, previous tab, close tab, scroll up, scroll down
- **Apps:** open Chrome, Edge, Firefox, VS Code, Notepad, Calculator, File Explorer, Settings, Task Manager
- **Websites** (default browser): open YouTube, open GitHub, open Gmail
- **Risky:** lock computer. It asks first, and only runs after you say "yes".

### How a command gets accepted

```
microphone -> speech detector -> whisper.cpp -> wake phrase -> command router -> action
```

1. **Speech detector.** Cuts the audio into utterances using the room-noise level measured for 2 seconds at start.
2. **Whisper.** Transcribes each utterance on the CPU. A short list of the commands is given to whisper as context, which makes it mishear them less.
3. **Wake phrase.** The text must start with "Hey Vision", with tolerance for common mishearings such as "hi vision" or "division".
4. **Command router.** Cleans the text ("can you", "please", "the" are dropped) and compares it with every known phrase. A command runs only if all of these hold:
   - match score is at least **0.90**
   - the best command beats the runner-up by at least **0.05**
   - whisper's confidence in its own words is at least **0.30**
   - whisper's "this was not speech" probability is at most **0.60**
5. **Action.** Key presses and mouse wheel through `SendInput`, apps through `ShellExecute`.

## Measured results

`accuracy_test` on 17 commands (2 repetitions each, 34 trials) and 6 ordinary sentences (2 each, 12 trials). One speaker, `base.en`, 4 threads, CPU.

| Run | Setup | Correct | Wrong command | Missed | False triggers |
|---|---|---|---|---|---|
| 1 | Said "Hey Vision, ...", first version of the filter | 12/34 (35%) | 0 | 22 | 0/12 |
| 2 | Command only, filter fixed | 21/34 (62%) | 0 | 13 | 0/12 |
| 3 | Same as 2, plus the command list given to whisper (`--prompt`) | **31/34 (91%)** | **0** | 3 | **0/12** |

- **Speed.** Whisper takes a median of about 1.3 s per utterance. In `vision_cli`, the time from the end of speech to the decision is about **2.1 to 2.5 s**, which includes a 0.5 s wait for silence.
- **How much to trust these numbers.** The test set is small. 31 of 34 is consistent with a true rate anywhere from roughly 77% to 97%, and zero wrong commands in 34 trials only shows the rate is probably below 10%. Runs 2 and 3 were done in one session, so a practice effect is possible. The microphone was not recorded for these runs.
- Reproduce with: `accuracy_test.exe models\ggml-base.en.bin 4 --prompt --hard --reps 5 --out results.csv` (`--hard` adds sentences that contain command words but are not commands, plus silence trials).

## Known limitations

- The wake phrase is sometimes mangled by whisper (for example "heavy" for "Hey Vision") and then ignored.
- Single short words ("mute", "yes", "no") are the least reliable; longer phrases work better.
- About 2 s of delay is noticeable for voice control. Whisper on the CPU is the cost.
- Only fixed phrases work. "gonna play some music" is rejected.
- The gesture side and the voice side each have their own key-sending code. This is planned to be merged into one shared layer.
- With the combined program, the hand models and whisper share the CPU. Camera frame time while whisper runs has not been measured yet; `vision` prints it when you quit.

## Build

**Requirements:** Windows 10/11, Visual Studio Build Tools (MSVC), CMake 3.16 or newer, Git, and [vcpkg](https://github.com/microsoft/vcpkg) with OpenCV (for example `vcpkg install opencv:x64-windows`).

**First time:** run `powershell -ExecutionPolicy Bypass -File scripts\setup.ps1`. It downloads `miniaudio.h` and the whisper model if they are missing and tells you which `.onnx` files to add.

**Files you need in place**
- `models/palm_detection_mediapipe_2023feb.onnx` and `models/handpose_estimation_mediapipe_2023feb.onnx`, from the [OpenCV Zoo](https://github.com/opencv/opencv_zoo) (MediaPipe palm detection and hand pose).
- `models/ggml-base.en.bin` (about 147 MB, not stored in git):
  ```
  Invoke-WebRequest -Uri "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en.bin" -OutFile "models\ggml-base.en.bin"
  ```
- `third_party/miniaudio.h` is included in the repo.
- whisper.cpp is downloaded automatically by CMake the first time you configure (needs internet and Git).

**Configure and build** (use your own vcpkg path)
```
cmake -B build -DCMAKE_TOOLCHAIN_FILE=C:/dev/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Release
```
Always build and run the **Release** configuration. Debug is many times slower, especially whisper. The programs end up in `build\Release\`.

**Run**
```
.\build\Release\gesture.exe
.\build\Release\vision.exe
.\build\Release\vision_cli.exe models\ggml-base.en.bin 4 --fast
.\build\Release\stt_cli.exe models\ggml-base.en.bin
.\build\Release\accuracy_test.exe models\ggml-base.en.bin 4 --prompt --reps 2
```
Options for `vision` and `vision_cli`: `--live` (commands really run; `vision` starts live anyway, `--dry-run` turns that off), `--fast` (faster whisper window), `--no-prompt`, `--vad X` (speech threshold), `--log file.csv` (event log; contains your transcripts, so it is not committed).

## Project layout

```
CMakeLists.txt
main.cpp                 gesture app: camera loop
app/
  vision.cpp               combined program: gestures + voice (untested)
gesture/
  hand_tracker.h           palm detector + 21 hand landmarks (OpenCV DNN, header-only)
  gestures.h/.cpp          finger logic and the six shapes
  sequence_engine.h/.cpp   arming, sequences, scroll mode, key sending
  gesture_pipeline.h/.cpp  one camera frame in, gesture state and on-screen display out
src/                     voice engine
  audio_capture.*          microphone capture (miniaudio)
  stt.*                    whisper.cpp wrapper
  utterance_detector.*     cuts the audio stream into utterances
  command_router.*         text cleanup, matching, safety checks
  voice_session.*          wake phrase, command and confirmation logic
  voice_worker.*           the whole voice side on its own thread
  default_commands.*       the command list
  actions.*                key presses, opening apps
tools/                   vision_cli, stt_cli, accuracy_test
scripts/setup.ps1        downloads miniaudio.h and the whisper model
results/                 accuracy runs (summary and raw CSVs)
docs/PROJECT_NOTES.md    design notes, decisions and next steps
third_party/miniaudio.h
models/                  .onnx models in git; whisper model downloaded
```

## Roadmap

1. Test the combined `vision` program and measure how the hand models and whisper share the CPU.
2. Merge the two copies of the key-sending code into one shared layer.
3. Spoken replies.
4. An optional small local language model for free-form phrasing.
5. Gaze mode: gaze picks a rough screen region, the cursor snaps to the nearest clickable element using UI Automation, and a pinch or a spoken "click" does the click.
6. A proper app interface.

## Credits

- Hand detection and landmark models: MediaPipe, via the [OpenCV Zoo](https://github.com/opencv/opencv_zoo).
- Speech recognition: [whisper.cpp](https://github.com/ggml-org/whisper.cpp). Audio capture: [miniaudio](https://github.com/mackron/miniaudio).
- Developed with assistance from Claude.
