# models

Files needed here:

| File | What for | In git? |
|---|---|---|
| `palm_detection_mediapipe_2023feb.onnx` | hand detection | yes (small) |
| `handpose_estimation_mediapipe_2023feb.onnx` | 21 hand landmarks | yes (small) |
| `ggml-base.en.bin` | speech recognition (whisper `base.en`, about 147 MB) | no, download it |

The two `.onnx` files come from the OpenCV Zoo (https://github.com/opencv/opencv_zoo).
`scripts\setup.ps1` downloads the whisper model and tells you which files are missing.
