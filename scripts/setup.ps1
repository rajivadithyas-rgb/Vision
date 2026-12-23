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

foreach ($f in "palm_detection_mediapipe_2023feb.onnx", "handpose_estimation_mediapipe_2023feb.onnx") {
    if (Test-Path "models\$f") { Write-Host "models\${f}: ok" }
    else { Write-Host "MISSING models\$f  (from the OpenCV Zoo: palm_detection_mediapipe and handpose_estimation_mediapipe)" -ForegroundColor Yellow }
}
Write-Host "Done."
