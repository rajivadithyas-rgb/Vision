# One-time setup: downloads the files that are not stored in git.
# Run from the project root:
#   powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force third_party, models | Out-Null

if (-not (Test-Path "third_party\miniaudio.h")) {
    Write-Host "Downloading miniaudio.h ..."
    Invoke-WebRequest -Uri "https://raw.githubusercontent.com/mackron/miniaudio/master/miniaudio.h" -OutFile "third_party\miniaudio.h"
} else { Write-Host "third_party\miniaudio.h: ok" }

if (-not (Test-Path "models\ggml-base.en.bin")) {
    Write-Host "Downloading ggml-base.en.bin (about 147 MB, this takes a while) ..."
    Invoke-WebRequest -Uri "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en.bin" -OutFile "models\ggml-base.en.bin"
} else { Write-Host "models\ggml-base.en.bin: ok" }

# Hand models: MediaPipe palm detection and hand landmarks from the OpenCV Zoo (Apache 2.0 licence,
# https://github.com/opencv/opencv_zoo). The Zoo stores them with Git LFS, so the media URL is
# needed: the plain raw URL only returns a small pointer file.
$zoo = "https://media.githubusercontent.com/media/opencv/opencv_zoo/main/models"
$hand = @{
    "palm_detection_mediapipe_2023feb.onnx"      = "palm_detection_mediapipe"
    "handpose_estimation_mediapipe_2023feb.onnx" = "handpose_estimation_mediapipe"
    # face detector with eye, nose and mouth points, for head pointing (gaze mode)
    "face_detection_yunet_2023mar.onnx"          = "face_detection_yunet"
}
foreach ($f in $hand.Keys) {
    if (Test-Path "models\$f") { Write-Host "models\${f}: ok"; continue }
    Write-Host "Downloading $f (under 4 MB) ..."
    Invoke-WebRequest -Uri "$zoo/$($hand[$f])/$f" -OutFile "models\$f"
    if ((Get-Item "models\$f").Length -lt 100000) {
        Remove-Item "models\$f"
        throw "models\$f downloaded but is too small (got a pointer file, not the model). Download it by hand from https://github.com/opencv/opencv_zoo/tree/main/models/$($hand[$f])"
    }
}
# Face points in 3D for head pointing (gaze mode): Google's MediaPipe face landmark model (Apache 2.0,
# https://github.com/google-ai-edge/mediapipe), read by OpenCV as a TFLite file.
if (-not (Test-Path "models\face_landmark.tflite")) {
    Write-Host "Downloading face_landmark.tflite (about 1.2 MB) ..."
    Invoke-WebRequest -Uri "https://storage.googleapis.com/mediapipe-assets/face_landmark.tflite" -OutFile "models\face_landmark.tflite"
} else { Write-Host "models\face_landmark.tflite: ok" }
Write-Host "Done."
