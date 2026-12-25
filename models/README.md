# models

None of the model files are stored in git. Run `scripts\setup.ps1` from the project root to download them:

| File | What for | Source |
|---|---|---|
| `palm_detection_mediapipe_2023feb.onnx` | hand detection | [OpenCV Zoo](https://github.com/opencv/opencv_zoo/tree/main/models/palm_detection_mediapipe), Apache 2.0 |
| `handpose_estimation_mediapipe_2023feb.onnx` | 21 hand landmarks | [OpenCV Zoo](https://github.com/opencv/opencv_zoo/tree/main/models/handpose_estimation_mediapipe), Apache 2.0 |
| `face_detection_yunet_2023mar.onnx` | face, eyes, nose and mouth (head pointing) | [OpenCV Zoo](https://github.com/opencv/opencv_zoo/tree/main/models/face_detection_yunet), Apache 2.0 |
| `face_landmark.tflite` | 468 face points in 3D: head turn and nod (head pointing) | [MediaPipe](https://github.com/google-ai-edge/mediapipe) (Google), Apache 2.0 |
| `ggml-base.en.bin` | speech recognition (whisper `base.en`, about 147 MB) | [whisper.cpp models on Hugging Face](https://huggingface.co/ggerganov/whisper.cpp) |
