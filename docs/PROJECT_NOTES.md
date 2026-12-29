# Vision project notes

Design notes, decisions, current state and next steps. Last updated 26 December 2026 (local LLM fallback, section 19). Written so it can be given to a new chat or session to bring an assistant up to speed: **read this file first.**

## 1. The project in short

**Vision** is an offline, hands-free control system for Windows, written in C++. Inputs: hand gestures (webcam), voice (microphone, wake word **"Vision"**), and later eye gaze. They feed a command router that triggers actions (key presses, mouse wheel, volume and mic control, opening apps, websites, files and web searches).

**Why it exists:** it started as a gesture app because the user was tired of pressing arrow keys to scroll, then grew as they used it. After seeing an edit of the series *VisionQuest* they wanted a laptop they could control by voice, and combined the two. The name and wake word come from that.

**The user's goals:** useful to them day to day, fully offline, and strong on a CV: clean modules, measured accuracy and latency, a demo video. They are comfortable with C++ but new to CMake and Windows APIs, so they want exact commands and step-by-step instructions.

**Environment**
- Windows laptop, 32 GB RAM, Intel integrated graphics. No usable GPU compute: everything runs on the CPU.
- VS Code, MSVC (Visual Studio 18 Build Tools), vcpkg at `C:/dev/vcpkg` (OpenCV). Native C++ only; **no Python** (Python is not installed either).
- **CMake is not on PATH.** It is the copy bundled with the Build Tools:
  `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`.
  The user was given a one-line command to add it to the user PATH; it may or may not have been run.
- GitHub: `rajivadithyas-rgb/Vision` (the repository was renamed from `Hand-Gestures-Control`; the local remote now points at `Vision.git`). The local folder is still `C:\Users\rajiv\Projects\Hand-Gestures-Control`.
- PowerShell is the terminal. Give commands one per line; multi-line pastes have broken before.

## 2. Repository state (23 Dec 2026)

- Branch **`vision`** holds all current work and is pushed: `b500421` (checkpoint) -> `636cabf` (combined app, set volume, new commands) -> `24da8bf` (modes, side panel, mic mute, search, open-file, echo guards) -> notes and README updates.
- **`main`** now matches `vision`: `vision` was merged into it (`0f64fd7`) and pushed. The tag `v1-gestures` (on `03a3c86`) keeps the original gesture-only version. Keep working on `vision` and merge into `main` when a piece is finished.
- Local branch `backup/local-vision-787ed01` keeps an old local commit that only added the whisper model and a log; nothing in it is needed, so it can be deleted.
- **The README is up to date** (rewritten 23 Dec 2026: modes, panel, all commands, gestures, guards, results, build, layout, roadmap, why it was built). Update it when features change.
- Not in git, on purpose: `models/ggml-base.en.bin` (148 MB, over GitHub's limit), the two hand models `models/*.onnx` (removed from git on 23 Dec 2026: Apache 2.0 needs a copy of the licence when redistributed, so they are downloaded from the OpenCV Zoo instead; they stay in older commits, which Apache 2.0 allows), `vision_log.csv` (contains spoken transcripts), `build/`. `scripts/setup.ps1` downloads all models; the hand models need GitHub's LFS media URL (`media.githubusercontent.com/media/...`), because the raw URL returns only a pointer file.

## 3. Architecture

```
inputs: webcam gestures | microphone | (later) gaze
          -> command router (matching, safety gates)
          -> actions: SendInput, ShellExecute, Core Audio (volume, mic mute)
```

**Voice path:** miniaudio (16 kHz mono) -> energy-based speech detector -> whisper.cpp `base.en` on CPU -> voice session (wake word, pause, confirmation, echo guards) -> command router -> action.

**Threads in `vision.exe`:** main thread = camera loop + panel UI; voice worker thread = mic, detector, whisper, session; meter thread = samples the PC's output level every 20 ms (for the speaker guard).

## 4. Programs

All built with `cmake --build build --config Release` (outputs in `build\Release\`). Close a running exe before rebuilding it, or the link step fails with LNK1104.

| Program | What it does | Starts |
|---|---|---|
| `vision` | Main app. Starts with camera and mic on (no mode picker since 29 Dec 2026); `--mode voice` starts with the camera off, `--mode gestures` loads no speech model. Shows a small panel docked bottom-right. | **Live** (`--dry-run` to start dry) |
| `gesture` | Gestures only, with a full-size camera window. | Live |
| `vision_cli` | Voice only, in a console. | Dry run (`--live`) |
| `stt_cli` | Speak **or type** a sentence (`t`) and see how it is decided. Used for testing matching without a microphone. | Dry run |
| `accuracy_test` | Measures accuracy, wrong commands, false triggers; writes a CSV. Never runs commands. | - |

`vision` options: `--mode`, `--dry-run`, `--fast` (shorter whisper window: much faster, more repetition loops), `--no-prompt`, `--vad X`, `--threads N`, `--log file.csv`.

**The panel** (`app/vision.cpp`): camera image scaled to 400 px wide, a state band across the top (OFF, GESTURES ON, SCROLL MODE, TYPING, CAMERA OFF), voice status lines, and five buttons: **LIVE / DRY RUN**, **MIC ON / OFF**, **CAM ON / OFF** (closes the camera, its light goes off), **HAND ON / OFF**, **STOP**. It is always on top and uses `WS_EX_NOACTIVATE`, so it never takes the keyboard focus: keys from gestures and voice go to the window the user was using. (Before this, keys went to the camera window whenever it had focus, which is why gestures "only worked when the cursor was on the right tab".) Because it never has focus, its keyboard shortcuts (L, Esc) no longer work; use the buttons. Global keys: **Ctrl+Alt+Q** quit, **Ctrl+Alt+M** mic mute toggle (works in dry run too).

## 5. Voice commands

Say **"Vision"** then the command, in one go or with a pause (Vision beeps and waits up to 8 s).

| Group | Commands (main phrases) |
|---|---|
| Volume, media | **set volume to N** (0-100: "volume 30 percent", "volume to thirty"), volume down, mute (speakers), play / pause, next song, previous song |
| Windows, browser | show desktop, take a screenshot (Win+PrtSc, saved to Pictures\Screenshots), next tab / previous tab (Ctrl+PageDown / PageUp), close tab, scroll up / down, refresh, go back, go forward, switch window (Alt+Tab), escape |
| Apps | open/launch/start Chrome, Edge, Firefox, VS Code, Notepad, Calculator, File Explorer, Settings, Task Manager |
| Websites | open YouTube, open GitHub, open Gmail (default browser) |
| Search (always Firefox) | "search for X", "google X", "look up X", "search in Firefox for X" (Google); "search YouTube for X"; "search GitHub for X" |
| Files | "open file X", "open this file X", "run file X", "run program X": Desktop, Documents, Downloads, up to 3 folders deep. Programs/scripts/installers/shortcuts ask for a spoken **yes** first. |
| Mic | "mute mic" (every app; no voice unmute because Vision can't hear while muted) |
| Gestures, typing | "gestures on" / "gestures off" ("cursor on / off" kept), "start typing" / "stop typing", "stop" (ends typing, gestures Off) |
| Vision itself | "pause listening" / "resume listening" (no wake word needed to resume) |
| Risky | lock computer (asks for "yes"; Vision then closes itself, since 29 Dec 2026) |

Volume up by voice was removed (replaced by set volume) at the user's request; volume down was kept.

## 6. Gestures

**Since the redesign (28-29 Dec 2026, section 21):** shapes O open palm, F fist, P peace, I point, K OK sign, T three fingers (`classifyWithThree`). One On state (`gesture/hand_control.h`): open palm 1 s = On, fist 1 s = Off (never right after three fingers), no hand 10 s = Off. While On: point = cursor, quick OK = click on release, OK held still 0.5 s = drag, open-palm swipe = next / previous tab, three -> fist = minimise, fist -> three = bring back (maximised, newest first), open palm then peace = scroll mode (point up, peace down, open palm leaves). Refresh, back, Alt+Tab, Esc, play / pause and typing moved to voice. The two-shape codes and `SequenceEngine` were removed in step 6.

The old scheme, kept for the record (pinch C dropped on 27 Dec 2026: a loose fist was read as a pinch; `classify()` now returns None for a pinch, so it never counts as a fist either). Arm: hold open palm 1 s. Disarm: hold fist 1 s (only when no sequence is half-entered). Hold 0.3 s per symbol; 1.5 s sequence timeout.

Sequences (27-28 Dec 2026, removed): PO play/pause, PI next tab (Ctrl+PageDown), PF previous tab (Ctrl+PageUp), PK refresh, IO Alt+Tab, IF back, OK Esc, **OF mic mute on/off**, OP scroll mode (point up, **peace down** (the user's choice: they scroll down a lot; the peace that opened it only scrolls after the hand changes shape), open palm exits), IP cursor mode. Removed by the user as covered by voice: next / previous track, volume up / down, show desktop, screenshot. Copy/paste/undo are deliberately left out. Cursor mode drags with a held **fist** (tracked at the middle finger base, landmark 9), no longer a pinch. Planned: O then I = snip (PrtSc) for the AI panel.

## 7. Key technical details

**whisper.cpp:** v1.7.5 via CMake `FetchContent`, static, CPU only. Greedy decoding, no temperature fallback (fallback made unclear audio very slow), 8 s abort timeout. **Token cap scales with clip length** (about 6 tokens per second + 8, between 12 and 64), which stops repetition loops early. The command list is given as `initial_prompt`, starting "Vision. Voice commands: ..." and ending with "pause listening, resume listening, yes, no". Number commands appear in it with "50" in place of the number.

**Router gates** (`src/command_router.*`), all must hold: match score >= 0.90 (character edit-distance similarity), margin over the runner-up >= 0.05, whisper confidence >= 0.30, no-speech probability <= 0.60.

**Three kinds of command:**
- Fixed phrases: the whole cleaned sentence is compared with each phrase.
- **Number commands:** phrases contain the word `num` ("set volume to num"). The spoken number (digits, "30%", "thirty", "twenty five", "a hundred") is replaced by `num` before comparing, then range-checked (`minNumber`/`maxNumber`).
- **Text commands:** phrases are prefixes ("search for"); the first words are compared with the prefix and the rest is passed to `resolveText`, which returns a `TextAction` (label, run, optional confirm, or a reason to refuse). Text commands are only considered if no fixed command scores >= 0.90 (so "open file explorer" stays Explorer). Prefixes are listed longest first.

**Text cleanup:** lowercase, drop punctuation, drop a leading wake word, drop "can/could/would/will you", drop fillers (please, um, uh, hmm, kindly, the).

**Wake word:** "vision" as the first word, or with similarity >= 0.7 ("division", "version"), or one short word before a vision-like word ("a vision", "hey vision"). Only counts at the start of an utterance.

**Echo and misfire guards** (`src/voice_session.*`, `src/voice_worker.*`):
- **Speaker guard (strict mode):** a meter thread reads the PC's output peak (Core Audio `IAudioMeterInformation`) every 20 ms. If output was above 0.02 for at least 60 ms while the utterance was spoken (generous window; Vision's own beeps are excluded), the utterance is judged strictly: the wake word must be exactly "vision" and the match score >= 0.97. It measures what the PC sends to the speakers or headset, not what the mic hears, so with a headset it is stricter than needed (safe direction, chosen by the user). Threshold 0.02 is untuned.
- **Repeat guard:** the same command (same label, e.g. "Set volume 30") is ignored if it ran less than 1.5 s earlier (timed by speech end, not decision time).
- **Whisper loop guard:** if the transcript ends in a phrase repeated over and over (at least two more words after the first copy; the last copy may be cut off), only the first copy is kept and it is judged in strict mode. Log outcome prefix `loop_`. Example: "vision, rewistab, vision, rewistab, ..." -> "vision rewistab" -> rejected.

**Other:**
- Speech detector: 20 ms frames, threshold 3x the 95th percentile of 2 s of room noise (clamped 0.010-0.08), 60 ms to start, 500 ms silence to end, 300 ms lead-in, ignores blips under 0.35 s, cuts at 10 s.
- Confirmation words: yes, yeah, yep, confirm, do it, sure, ok, okay. Anything else cancels.
- Beeps: high on wake, higher on success, low on failure; the mic audio around a beep is drained.
- `src/system_audio.*` (shared by gestures and voice): speaker volume, mic mute get/set/toggle, `OutputMeter`. Uses COM; links `ole32`.
- `src/file_finder.*`: scans Desktop/Documents/Downloads via `SHGetKnownFolderPath` (OneDrive-redirected folders work), skips hidden folders, `node_modules`, `.git`, `build`, stops after 20000 entries; needs score >= 0.80 and a 0.05 lead over the next file.
- `vision_log.csv` columns: t_ms, heard, confidence, no_speech, whisper_ms, response_ms, wake_phrase, outcome, model, fast, prompt, **speaker_audio**. Outcomes include `ran:`, `strict_ran:`, `loop_...`, `ignored_repeat:`, `ignored_unclear_wake_strict`, `paused`, `resumed`.
- The gesture side (`gesture_pipeline.cpp`) and the voice side (`actions.cpp`) still each have their own key-sending code (both now send scan codes). Merging them is a planned cleanup.

## 8. Measured and observed results

`accuracy_test` (earlier session): 17 commands x 2 (34 trials) plus 6 ordinary sentences x 2 (12 trials), one speaker, `base.en`, 4 threads.

| Run | Setup | Correct | Wrong command | Missed | False triggers |
|---|---|---|---|---|---|
| 1 | "Hey Vision, ..." prefix, early filter (conf gate 0.50) | 12/34 (35%) | 0 | 22 | 0/12 |
| 2 | command only, filter fixed | 21/34 (62%) | 0 | 13 | 0/12 |
| 3 | + command list as prompt | 31/34 (91%) | 0 | 3 | 0/12 |

Caveats: small sample (31/34 is consistent with about 77-97%), one speaker, possible practice effect. The `accuracy_test` phrase list has changed since (set volume, open YouTube, open VS Code), so new runs are not directly comparable. The planned harder run (`--hard --reps 5`) has still not been done.

Observed in `vision.exe` this session (from `vision_log.csv`):
- Without `--fast`, with the camera running: whisper took 1.8-4.3 s per utterance, growing during the session (CPU shared with the hand models). With `--fast`: 0.2-0.55 s.
- `--fast` produced whisper **repetition loops** ("vision, vision, vision, ..." x32). Now guarded (section 7). How often loops happen with and without `--fast` has not been measured.
- Wake word misheard as "here's your" and "have a gentle" (with the old "Hey Vision"); the wake word is now just "Vision".
- Commands that ran correctly by voice: open GitHub, set volume 30/70, screenshot, next/previous tab, search for youtube.
- Not yet verified by the user: whether the speaker guard switches on during video playback (check `speaker_audio` in the log), the camera time per frame with whisper idle vs running (printed on exit).

All matching and session changes were checked with typed sentences in `stt_cli` and a small throwaway test program that compiles `command_router.cpp` + `voice_session.cpp` alone (they have no Windows dependencies). Turning that into a real unit-test target is a next step.

## 9. Decisions and preferences

- **Ask before changing behaviour when a request is ambiguous** (the user asked for this). Offer clear options.
- `vision.exe` starts **live**; the user prefers it. Risky commands still need a spoken "yes".
- Mic: O->F gesture and Ctrl+Alt+M toggle the **Windows mic** (every app). Pausing Vision itself is voice only.
- Search always opens in **Firefox** with Google (plus YouTube/GitHub variants). Files: documents open directly, programs ask first.
- Echo guard: **stricter while audio plays, not blocked**.
- No Python. Clean modules, measured numbers and a demo video matter because this is for a CV.
- The user pastes screenshots of the terminal and the app; give exact one-line commands and ask for the first `error` line when something fails.

## 10. Next steps (order agreed on 23 Dec 2026)

Done: README rewritten, `vision` merged into `main` (both pushed), `v1-gestures` tag in place.

1. **Spoken replies: implemented and tried** (section 13). **Type mode: implemented** (section 14), not yet tried by voice.
2. **Gesture redesign** (see section 12).
3. Merge the duplicate key-sending code into one shared layer.
4. Faster wake word: a small keyword spotter before whisper (sherpa-onnx has a C++ API).
5. Optional local LLM fallback for free phrasing (llama.cpp, 1-3B, 4-bit), limited to the known commands and the same gates.
6. ~~Gaze mode~~: built as an experiment and stopped on 24 Dec 2026 (section 17).
7. **Cursor mode: done** (section 18). Possible later: a speed boost for long moves, dragging.

**Later (postponed by the user):**
- **Demo video** (60-90 s): gestures scrolling, voice commands, search, open file, mic mute, the guard rejecting a video's voice.
- **Unit tests + CI:** a test target for the router (numbers, text commands, loop collapse, wake word) and the session (pause, confirm, strict, repeat), run on GitHub Actions.
- **Bigger evaluation:** 200+ trials, 2-3 speakers, quiet vs video playing, normal vs `--fast`; accuracy, wrong commands, false triggers, latency, loop rate. Tune the speaker threshold from `speaker_audio` in the log.
- Check whether the whisper prompt (command list) is over whisper's ~224-token limit; whisper.cpp keeps only the end, so "Vision." at its start may be cut. The user chose to leave it for now.

## 11. Similar projects (for positioning)

Parts exist elsewhere, but none found combining offline voice, hand-gesture sequences and gaze snapping to UI elements, in C++ on Windows: voice-to-claude, jarvis_dart, Whisper Studio, blackvoice, Node, Project Gameface (Google), Talon. Positioning for the CV: the integration, the safety guards and the measured engineering, not "first".

## 12. Gesture redesign plan (23 Dec 2026; replaced by the redesign in section 21)

**Problem:** the six shapes were chosen to stay distinct from any camera angle, which made the two-shape codes reliable but arbitrary ("P then O = play/pause"). Fifteen codes are hard to remember, and frequent actions take about 2 s.

**Finding from the user's own earlier tests: free motion gestures (swipes, relative dragging) do not work on this hardware.** The hand is first detected partway through a movement at the available frame rate, so the "start position" is wherever it happened to be spotted and relative distances come out wrong. Holding a shape is reliable; moving fast is not.

**Plan:**
1. **Measure first:** record each shape about 50 times at different angles and distances and build a confusion matrix (shape made vs shape seen). Suspected confusions: pinch vs OK, point vs peace. Gives a before/after number for the CV.
2. **Logical codes:** first shape picks the group (peace = media, pinch = browser, open palm = system), the second follows one rule in every group (point = next, fist = back/previous, OK = toggle). Learn 3 groups and 3 rules instead of 15 codes.
3. **Screen zones instead of motion:** for scroll (and maybe volume), use where the hand is now, not how it moved: point held in the top third scrolls up, bottom third down, middle stops. Independent of where the hand was first seen.
4. If relative movement is tried again: set the anchor only after the shape has been stable for about 0.3 s, and use it only for slow drags, not swipes.
5. Check whether `gesture/hand_tracker.h` runs the palm detector on every frame. MediaPipe normally runs it only when the hand is lost and tracks from the previous frame's landmarks in between, which is much faster. A higher frame rate might make motion gestures workable later.
6. Move rare actions (show desktop, refresh, Esc, screenshot) to voice. Keep arming (open palm) and fist-to-disarm. Keep the old codes as a fallback setting until the new set is proven.

## 13. Spoken replies (implemented 23 Dec 2026)

Decided with the user; implement exactly this.

- **Voice:** Windows SAPI (built in, offline). Keep it behind a small interface so Piper could replace it later, but do not build Piper now.
- **When Vision speaks:** only for **confirmations and errors**. Nothing after successful commands, nothing on request (no "what time is it").
- **Short and sweet:** a few words. Examples: "Lock the computer?", "Run setup?", "Didn't catch that", "File not found", "Cancelled".
- **Beeps:** a spoken sentence **replaces** the beep where there is one (confirmation asked, failure, cancelled). Events with no sentence keep their beeps (wake: high beep; success: higher beep).
- **Never say a confirm word in a reply** (yes, yeah, yep, confirm, do it, sure, ok, okay): "Lock the computer?", not "Say yes to confirm". Otherwise the mic could hear Vision's own "yes" and confirm by itself.
- **While waiting for a confirmation, ignore what the mic hears during Vision's own speech** (drain or drop that audio), as a second safety in case whisper mishears part of the reply as "yes".
- **Self-hearing guard otherwise:** the wake-word rule is enough. Replies never contain "Vision", so they cannot trigger commands. The user judged this sufficient for this project.
- **Speaker guard:** Vision's own speech must **not** count as "PC playing audio". Exclude its speaking intervals from `speakerActive()` the same way beep intervals are excluded (`beeps_` in `voice_worker`), so a command right after a reply is not judged strictly.
- **Interrupting:** not needed (replies are a few words).
- **Turning it off:** a `--quiet` option that goes back to beeps only. No voice command or panel button for now.
- **As built:** `src/tts.*` (`Speaker` interface, `makeWindowsSpeaker()`), SAPI rate 2. Replies are spoken **synchronously on the voice thread**, the same way as beeps (`ownSound` in `voice_worker.cpp`): audio heard before is kept, audio heard while Vision speaks is thrown away (in every state, which covers the confirmation guard), and the interval is excluded from the speaker guard. The panel never waits. `VoiceSession` sets `lastReply` (helpers `confirmQuestion`, `errorReply`); the worker speaks it instead of the beep. `vision_cli` does the same. COM on the voice thread is single-threaded (best for ShellExecute).
- **Measured:** a reply takes 1.3-2.5 s in total; about 0.4 s of that is before the first word (the sound device opening) and only ~0.1 s after the last word, so a "yes" said after hearing the question is not lost.
- **Replies:** "Lock computer?", "Run setup.exe?" (documents open without asking); "Cancelled."; "Didn't catch that."; "File not found."; "Two files match. Say more of the name."; "Search for what?"; "Which number?"; "Number out of range.". Pause/resume and success keep their beeps.

## 14. Type mode (implemented 23 Dec 2026; the OK-sign hold was replaced by "start typing" / "stop typing" on 29 Dec, section 21)

Decided with the user: **hold the OK sign to type** (push-to-talk style, Both mode only), editing words **"new line"** and **"delete that"**, and **nothing is typed while the PC plays sound**.

- **Gesture:** `SequenceEngine::typing()` is true while armed, not in scroll mode, and the OK sign is held for at least 0.3 s **starting with no sequence half-entered** (`typeValid_`). An OK sign that completes P-K / C-K / O-K does not type. A lone OK sign is no longer an "invalid sequence".
- **Voice side:** `app/vision.cpp` calls `VoiceWorker::setTypeHold()` every camera frame. The worker keeps hold intervals and treats an utterance as dictation if it overlaps a hold at all (same generous window as the speaker guard). Dictation skips the session (no wake word), turns the whisper prompt off for that clip, and gives no beeps or spoken replies (they would cut into dictation). Skipped when paused or when the PC was playing sound.
- **Decisions:** `src/dictation.*` (no Windows code, testable). Keeps whisper's capitals and punctuation, adds a space between pieces, "new line"/"next line" = Enter, "delete that"/"delete this" = Backspace over the last piece (one level; counts UTF-16 units, so an emoji is 2). Skips: high no-speech, bracketed notes ("[BLANK_AUDIO]", "(music)"), "you", "thanks for watching", "thank you" only when confidence < 0.6, and repetition loops.
- **Typing:** `actions::typeText` sends Unicode characters (`KEYEVENTF_UNICODE`), so it works with any keyboard layout. No-op in dry run (the panel shows what would be typed).
- **Tested** with typed sentences (dictation decisions) and a simulated gesture stream (hold alone types, P-K does not, disarmed does not). Not yet tried by the user by voice.
- **Known limits:** a command said right after letting go, while whisper is still busy, can still count as dictation (generous window). Long dictation is cut into pieces at 10 s or at pauses; each piece is typed when whisper finishes it (about 1-3 s later, faster with `--fast`).
- **First voice test by the user (23 Dec 2026):** accurate words, but slow (each piece 2-4 s with the camera running) and every pause became a full stop plus capital ("speaking. through the moment"), because each piece was transcribed on its own. Changes made after it:
  - whisper gets the **text typed so far** (last ~200 characters, `Dictation::context()`) as its prompt, so it knows the sentence continues;
  - dictation pieces always use the **fast window** (`--fast` setting) whatever the command setting; loops are skipped anyway;
  - while a piece is being transcribed (`VoiceWorker::busyTyping()`), the hand models run on **every 3rd frame**, giving whisper more CPU;
  - **filler words** ("uh", "um", "hmm", ...) are dropped, keeping the sentence's capital.
  - Truly word-by-word live typing was judged too slow on this CPU next to the camera (it would need re-transcribing a sliding window every ~0.5 s).
- **Second voice test (23 Dec 2026), from `vision_log.csv`:** whisper 0.22-0.73 s per piece, typed 0.7-1.2 s after a pause (was 2-4 s). New problems: whisper copied the "..." style from the context and ended every piece with "..."; loops became frequent (4 skipped pieces, and "Yes... Yes..." slipped through: two copies is below the loop guard's limit). The 64-token cap was not cutting real sentences (longest piece ~14 tokens); only loops hit it. User decisions and changes:
  - a pause written as "..." (or "…") becomes a **comma**; the next piece starts lowercase after a comma, except "I", "I'm", "I'll", "I'd", "I've" (a name at the start of a piece is lowercased too: known trade-off);
  - a loop is **typed once** with its original spelling (no longer skipped); in dictation, two copies count as a loop only when the first ends in "..." so "no, no" and "bora bora" are typed as said.

## 15. Gesture measurement tool (built 23 Dec 2026, step 1 of the redesign in section 12)

- `tools/gesture_eval.cpp` -> `build\Release\gesture_eval.exe`. Uses the same palm detector, landmark model and `classify()` as the app, but records the **raw per-frame** result (before the 4-of-5 smoothing). Never presses keys; saves no images.
- 18 rounds: the six shapes x three conditions (straight on ~50 cm, tilted 30-45 degrees, far ~arm's length). Per round: make the shape, SPACE, hold while it records 50 frames (`--frames N`). R redoes the last round, S skips, Esc stops and saves what is done.
- Output: `results/gesture_eval.md` (confusion matrix overall and per condition, overall accuracy, median palm-detector and landmark times) and `results/gesture_eval_frames.csv` (one row per frame). Columns include "unclear" (hand found, no shape matched) and "no hand".
- Already known from reading the code: `GesturePipeline::process` runs the **palm detector on every frame**; the tool's timings show how much tracking from the previous frame could save.
- First real run was lost: results were written relative to the folder the tool was started from, only at the very end, and closing the window with X did not save. Fixed: always writes to the project's `results/` (compiled-in path, folder created if missing), saves after **every finished round**, the X button = Esc, and the console waits for Enter at the end. `--selftest` writes made-up frames to check the tables (checked: correct).
- Status: the user has to run a full measurement again.
- **Results and fix (23 Dec 2026):** see `results/gesture_runs.md`. First full run: 88% correct; the real weakness was **fist vs pinch** (fist far away 18%, mostly read as pinch), not pinch vs OK as guessed. A fist/pinch-only run with measurements showed index tip-to-knuckle distance separates them (fist <= 0.45, pinch >= 0.52 palm sizes). `classify()` now calls it a pinch only if thumb touches index tip **and** that distance > 0.48 (`kPinchIndexExt`); the OK-sign rule is unchanged. After: 98.8% of frames correct (excluding start-of-round frames with no hand), fist read as pinch 36/150 -> 0/142. Timing: palm detector 34-56 ms + landmarks 20-32 ms per frame, so tracking between frames (instead of detecting every frame) is the next speed-up (done, section 16).

## 16. Hand tracking between frames (24 Dec 2026)

- `HandTracker` in `gesture/hand_tracker.h`, used by both the app (`GesturePipeline`) and `gesture_eval`. Once a hand is found, the next frame runs only the landmark model, on a palm box made from the last frame's landmarks (the 7 palm points: wrist, four finger bases, thumb base and joint; the box size learned from the detector's own box). The palm detector runs again only when the landmark model loses the hand, in the same frame.
- `gesture_eval --every-frame` keeps the old behaviour for comparison; the eval now reports how often the detector ran and the total model time.
- Measured (`results/gesture_eval_tracking.md`): models 88 ms -> 15.8 ms per frame, detector on 8% of frames. Accuracy 89% in that session (bright light and a mirror behind; the 98.8% run had a plainer background). Most of the loss: a tilted fist read as "open palm" for 33 frames with no re-detection (looks like the tracker drifting onto a wrong hand shape), and rounds at about 120 cm, further than the app is used. Accepted for now. If drift shows up in use: re-run the detector every 5th frame (estimated about 22 ms per frame).

## 17. Gaze mode experiment (24 Dec 2026, stopped)

Goal: point at the screen by turning the head (nose pointing, chosen over eye gaze, which a webcam gets wrong by 3-5 degrees), snap to the nearest clickable thing, click by voice or pinch. Built and measured in three steps on the `vision` branch; **not wired into the app**. Stopped by the user after step 3: it worked, but needed a lot of tuning and did not feel reliable enough. Step 4 (clicking) was never built. Code kept as an experiment: `gaze/` and the tools `face_check`, `pointing_eval`, `snap_check`. All runs are in `results/head_pointing_runs.md`.

1. **Face and head angles** (`face_check`). YuNet (OpenCV Zoo) found the face in 100% of frames, even with a bright background. This OpenCV build has no `objdetect`, so YuNet's outputs are decoded by hand (`gaze/face_detector.h`). Its 5 points followed turning but barely followed nodding (top-to-bottom of the screen changed the reading by about its own noise). Switched to MediaPipe's 468-point face model (`face_landmark.tflite`, read with OpenCV's TFLite importer, `gaze/face_mesh.h`): turn and nod in degrees from 3D cheek-to-cheek and chin-to-forehead vectors. Raw noise 0.4-0.6 degrees. YuNet 13 ms + face model 8 ms per frame.
2. **Pointing** (`pointing_eval`, `gaze/head_pointer.h`, `gaze/overlay.h`). 5-dot least-squares calibration (each dot records once the head is still; a dot that does not fit the other four is shown again), One Euro smoothing, a click-through ring over every window. Result: 1.3 cm error, 0.8 cm wobble, 1.7 s to reach a dot (30 cm screen). The wobble is real head movement (about 1 degree = 0.8 cm with this calibration): 12 smoothing settings changed it by at most 0.2 cm, and "fine control" (slow movements scaled to 40%) made it worse (people push further and overshoot). The first calibration failed because it gave 1.5 s per dot and recorded the head while it was still moving.
3. **Snapping** (`snap_check`, `gaze/ui_targets.h`, `gaze/snapper.h`). UI Automation lists buttons, links, tabs, menu items, list items and boxes in the window under the pointer, on its own thread (27-50 ms per listing). Nearest within 2.5 cm, sticky within 2 cm, every change must hold 0.3 s, snapping uses the pointer averaged over 0.15 s, a pick missing from one listing is kept 0.6 s and matched by place. Head runs: 231 pick changes a minute and 38 flicker-backs at first, 36 and 0 at the end. Not tested: Firefox pages, Settings, the number badges' usefulness.

Lessons: the hard part was not detection but steadiness; every rule that acted instantly flickered under a ~1 cm wobble. Measuring each step (and keeping the raw angles so runs could be replayed with other settings) is what showed which fixes helped and which did not.

## 18. Cursor mode (25 Dec 2026; no longer a separate mode since 28 Dec, section 21)

The user's idea, after gaze mode was stopped: steer the mouse cursor with one finger. Built in four steps on `vision`; runs in `results/cursor_runs.md`.

- **How it works.** Hold point still: once the shape has been held 0.3 s **and** the fingertip has stayed within 0.05 palm sizes for 0.2 s, that spot is the anchor. The offset of the fingertip from the anchor, in palm sizes (wrist to middle-finger base), sets the cursor's speed and direction: nothing inside 0.12 (dead zone), then rising with the square of the distance to 1 screen width per second at 0.8. Point lost for under 0.15 s keeps the anchor (a missed frame); longer, and steering ends. The fingertip is smoothed with the One Euro filter (now `gesture/one_euro.h`, shared with the gaze code).
- **Moving the cursor.** `cursor/cursor_mover.h`: its own thread, about 200 updates a second with `SetCursorPos`, easing into speed changes over 50 ms, stopping at once when steering ends, and stopping by itself if the camera loop has not set a speed for 0.25 s. A real mouse movement takes over. A ring follows the cursor (grey waiting, blue steering).
- **Clicking.** `cursor/click_gesture.h`: the OK sign held on every frame for 0.15 s = one left click (`SendInput`), then the hand must leave the sign for 0.25 s; never while the cursor moves. It was a pinch first; the user switched to the OK sign as easier to make (not measured yet with the OK sign).
- **In the app.** On: point then peace (sequence `IP`, while armed), "Vision, cursor on" (also "cursor mode"), the CURSOR button. Off: "Vision, cursor off", the button. While on, `GesturePipeline::process(..., paused)` keeps tracking the hand but feeds the sequence engine "no hand", so no other gesture (including type mode and the mic toggle) can fire. Voice reaches the camera loop through `actions::requestCursorMode` (an atomic). Dry run: the ring shows, nothing moves or clicks. In voice-only mode the commands only print that the camera is needed.
- **Decisions from the runs.** The first run's creep (54% of still frames) came from the anchor being set while the finger was still rising into place; the settle check fixed it. A faster curve (full speed at 0.6, curve 1.5) overshot and the user found the slower one more controllable, so the slower one stays. Typed checks in `stt_cli`: "cursor on" / "cursor off" match with margin 0.20 between them.
- **Known limits.** Slow: about 7 s to steer onto a 1.5 cm target and 10 s per click, mostly travel at ~250 px/s because the finger stays near the anchor. A speed boost that builds while the finger stays out was discussed and set aside. No right click, double click or dragging yet. Tried by the user in `vision.exe` on 25 Dec 2026.

## 19. Local LLM fallback for voice (26 Dec 2026)

The user asked to connect voice to a local LLM "to control the laptop in a much better way". Agreed scope: **fallback only** (listed phrases still run instantly; the LLM sees only what does not match), **existing actions only** (chains allowed, risky ones still need a spoken yes), **voice only** for now (not gestures). The user already had Ollama, so it is used; no Python, no extra C++ library.

- **How it works.** `src/ollama_client.*` calls Ollama's `/api/chat` at 127.0.0.1:11434 with WinHTTP (temperature 0, seed 1, `think: false`). `src/llm_planner.*` builds the system prompt from the command router itself (each command's name, what it needs, a one-line description for the ones the model mixed up, up to 3 example phrases) and a JSON schema whose `command` field is an **enum of the command names** plus "Type text", at most 3 steps, with optional number / text / times. The answer is checked again in code (unknown command, missing number or text, number clamped), an Open step put before a search or Open file is dropped, and `prepare()` resolves files and searches and sets `confirm` if any step is risky. `src/json_lite.h` is a small JSON parser.
- **In the voice path** (`VoiceSession::tryLlm`): only when the router's reason is "no command matches well enough" or "ambiguous", never in strict mode (PC playing sound, or a whisper loop), never for low confidence or without the wake word. Risky plans go to AwaitingConfirm like router matches; the repeat guard uses the plan's label. Outcomes in `vision_log.csv` start with `llm_`. The model is told the current volume (`sysaudio::speakerVolume`).
- **Startup and memory** (`VoiceWorker::llmStart`, own thread): checks `/api/version`; if Ollama runs, loads the model with a warm-up request and `keep_alive -1m` (stays loaded while Vision runs, the user's choice), and `stop()` unloads it (`keep_alive 0`). Until it is ready, unmatched sentences get "Still loading. Try again in a moment." and the panel shows "(LLM loading)". In the user's first live test the model took over 30 s to load while whisper also started, and three sentences said in that time were rejected as "Didn't catch that", which looked like a failure; that is why the loading message exists. `--no-llm` turns it off.
- **Choosing a model** (`llm_check`, `results/llm_check_*.md`). Phrase matcher then LLM, on 72 typed sentences: qwen3:1.7b 57%; qwen3:4b 82%, 1 false action, but 2.4-4.1 s per sentence (it writes spaced, multi-line JSON: about 21 tokens a reply against 11; asking it for one-line JSON did not work and broke a multi-step answer); **qwen2.5-coder:7b** 81%, 1.6 s, 4.8 GB, chosen by the user for speed. (Qwen2.5-3B was avoided: research-only licence. The 7B and Qwen3 models are Apache 2.0.)
- **Tuning and the honest score.** The prompt was tuned on the 72-sentence set: describing the reply shape with examples (most first answers were empty), paraphrase examples not in the test set, then command descriptions and rules for comments, searches and "too loud". 81% -> 89% -> 93% (with the Open-step fix). A **held-out set of 43 sentences** (`tools/llm_sentences_holdout.txt`) was written before those fixes and never tuned on: **84%** (phrase matcher alone 30%), 1 false action. Quote 84%, not 93%.
- **Known limits.** Comments about what is playing can press play / pause ("I like this song", "this video is funny"). A sentence that starts like a listed search ("search youtube for cat videos and turn it up") is taken whole by the phrase matcher and never reaches the LLM. Typed sentences only: not yet measured with speech. About 1.5 s per request, 3 s for several steps, on top of whisper. Tried by the user in the console build (voice, dry run) on 26 Dec 2026.
- **Possible next steps.** Gestures through the LLM (set aside for now); let the matcher hand over sentences that continue past a search prefix with "and"; a spoken test set.

## 20. Typing by pasting, speed, LLM start-up, fewer gestures (27 Dec 2026)

- **The bug.** In the user's type-mode test, long pieces came out in Notepad as rows of dots or question marks ("so many dots?" became `?????????????`), while the log had the right words. Every character had become the piece's last one. Reproduced with `tools/type_check --notepad --burn 14` (types into its own Notepad file while 14 threads fill the CPU): not in a plain Win32 text box, even a slow one, only in Windows 11 Notepad under load. Unicode "packet" keys are mixed up there when the app falls behind; real key presses lost Shift instead ("i'm", "dots/", "9b0").
- **The fix** (`actions::typeText`): paste. The piece goes on the clipboard by delayed rendering, so Windows asks Vision for the text when the app pastes: Ctrl is held until then (a busy app may check it late), then the user's clipboard (every memory format) is put back unless something else replaced it meanwhile. The piece is marked to stay out of clipboard history and cloud clipboard. Key presses remain as a fallback when the clipboard cannot be opened. Two Notepad runs under full load matched exactly (468 characters), clipboard put back.
- **Speed.** A 5-minute run on 26 Dec measured Vision at about 47% of the CPU (14 logical cores), 540-570 MB; the model held 4.9 GB. Commands took 5-6.6 s. The hand models now run on every 3rd frame while whisper works on a command (not in cursor mode): 3.0-4.6 s. Then the short window became the default for commands: 0.9-1.4 s, but whisper repeated itself on 9 of 11 commands and 3 were lost (a loop is judged strictly, and the LLM is never asked in strict mode). Next: a middle-sized window, or a clean repeat judged normally.
- **LLM start-up.** On 26 Dec the warm-up took about 60 s while whisper and the camera started, and the 60 s limit switched the fallback off for the whole run. Now: 3 minutes per try, 3 tries 20 s apart, and quitting cancels a load in progress (`OllamaClient::cancel` closes the WinHTTP request; `voice_llm_selftest --cancel`: stopped 0.02 s after cancel) and still frees the model.
- **Gestures trimmed** by the user: next / previous track, volume up / down, show desktop and screenshot (voice does them), and the pinch shape (a loose fist was read as a pinch). Its jobs moved to shapes told apart by which fingers are up (section 6); drag uses a fist; scroll-down was a fist, then peace at the user's request. Not yet tried with the camera.
- **Removed models:** qwen3:4b and qwen3:1.7b (3.9 GB), only used for the comparison.

## 21. Controls redesign (28-29 Dec 2026)

The user found the two-shape codes unintuitive ("before i just winged it"), so the controls were planned again from scratch. Full plan, the user's decisions and every measurement: `docs/INTERACTION_REDESIGN.md`. Built in six steps, each tried by the user before it was committed:

1. **Swipes** (`gesture/swipe_detector.h`, `swipe_check`): open-palm swipes switch tabs. Every swipe caught and none the wrong way after one retune, 1 false swipe in 70 s; 0 of 10 in dim evening light (a fast hand blurs). Go, with tabs also by voice.
2. **Three fingers <-> fist** (`gesture/three_fist.h`, `three_check`): three fingers held 99-100% of frames; with the "fresh start" rule (after a minimise, open the palm or drop the hand first) every try caught, none of the other kind, nothing in 30 s of everyday movement.
3. **One On state** (`gesture/hand_control.h`, `gesture/window_ops.h`, `hand_control_selftest`: 36 checks): pointer, OK click on release, OK held = drag, swipes, minimise / bring back and scroll mode together; fist 1 s = Off.
4. **Voice phrases and typing by voice** (`voice_phrases_selftest`: 37 checks): refresh, go back, go forward, switch window, escape, gestures on / off, stop; "start typing" types everything until "stop typing" or "Vision, stop", and "stop typing" is heard even while the PC plays sound.
5. **Panel:** no start-up picker, CAM and HAND buttons, a state band that is always shown; a lost camera no longer quits Vision.
6. **Cleanup:** `SequenceEngine`, `gesture_selftest` and the OK-sign type hold removed; the cursor request renamed `actions::requestGestures`; the local LLM's notes and test sentences renamed "Cursor mode on / off" to "Gestures on / off" (a slip from step 4: the commands had been renamed but the LLM's notes had not); README, notes and the commands sheet updated.

Not measured: click on release and the OK-sign drag (tried by hand), and the whole On state with the camera over a long session.
