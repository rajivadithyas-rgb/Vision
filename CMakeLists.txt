cmake_minimum_required(VERSION 3.16)
project(gesture CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(OpenCV REQUIRED)

# ---- Windows audio controls (speaker volume, mic mute), shared by gestures and voice
add_library(system_audio STATIC src/system_audio.cpp)
target_include_directories(system_audio PUBLIC src)
target_link_libraries(system_audio PUBLIC ole32)

# ---- hand gesture module (hand_tracker.h is header-only)
add_library(gesture_lib STATIC
    gesture/gestures.cpp
    gesture/sequence_engine.cpp
    gesture/gesture_pipeline.cpp)
target_include_directories(gesture_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gesture_lib PUBLIC ${OpenCV_LIBS} user32 system_audio)

# ---- the gesture app: camera loop + on-screen display
# ---- gesture_eval: measures recognition per shape (confusion matrix), never presses keys
add_executable(gesture_eval tools/gesture_eval.cpp)
target_compile_definitions(gesture_eval PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models" RESULTS_DIR="${CMAKE_SOURCE_DIR}/results")
target_link_libraries(gesture_eval PRIVATE gesture_lib)

# ---- face_check: gaze mode step 1, can the webcam follow where the nose points (numbers only)
add_executable(face_check tools/face_check.cpp)
target_include_directories(face_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(face_check PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models" RESULTS_DIR="${CMAKE_SOURCE_DIR}/results")
target_link_libraries(face_check PRIVATE ${OpenCV_LIBS} user32 gdi32)

# ---- pointing_eval: gaze mode step 2, calibrate head pointing and measure it on 9 dots
add_executable(pointing_eval tools/pointing_eval.cpp)
target_include_directories(pointing_eval PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(pointing_eval PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models"
    RESULTS_DIR="${CMAKE_SOURCE_DIR}/results" CALIB_FILE="${CMAKE_SOURCE_DIR}/gaze_calibration.txt")
target_link_libraries(pointing_eval PRIVATE ${OpenCV_LIBS} user32 gdi32)

# ---- snap_check: gaze mode step 3, what would be picked (UI Automation), never clicks
add_executable(snap_check tools/snap_check.cpp)
target_include_directories(snap_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(snap_check PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models"
    RESULTS_DIR="${CMAKE_SOURCE_DIR}/results" CALIB_FILE="${CMAKE_SOURCE_DIR}/gaze_calibration.txt")
target_link_libraries(snap_check PRIVATE ${OpenCV_LIBS} user32 gdi32 ole32 oleaut32 uiautomationcore)

# ---- cursor_check: cursor mode step 1, steer the real cursor with the finger and measure it (never clicks)
add_executable(cursor_check tools/cursor_check.cpp)
target_compile_definitions(cursor_check PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models" RESULTS_DIR="${CMAKE_SOURCE_DIR}/results")
target_link_libraries(cursor_check PRIVATE gesture_lib gdi32 winmm)

# ---- gesture_selftest and cursor_selftest: gesture sequences and cursor drag logic on made-up frames (no camera)
add_executable(gesture_selftest tools/gesture_selftest.cpp)  # the gesture sequences, on made-up frames
target_link_libraries(gesture_selftest PRIVATE gesture_lib)
add_executable(cursor_selftest tools/cursor_selftest.cpp)
target_link_libraries(cursor_selftest PRIVATE gesture_lib gdi32 winmm)

# ---- swipe_check and swipe_selftest: redesign step 1, open-palm swipes (never press keys)
add_executable(swipe_check tools/swipe_check.cpp)
target_compile_definitions(swipe_check PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models" RESULTS_DIR="${CMAKE_SOURCE_DIR}/results")
target_link_libraries(swipe_check PRIVATE gesture_lib)
add_executable(swipe_selftest tools/swipe_selftest.cpp)
target_link_libraries(swipe_selftest PRIVATE gesture_lib)

# ---- three_check and three_selftest: redesign step 2, three fingers <-> fist (never press keys)
add_executable(three_check tools/three_check.cpp)
target_compile_definitions(three_check PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models" RESULTS_DIR="${CMAKE_SOURCE_DIR}/results")
target_link_libraries(three_check PRIVATE gesture_lib)
add_executable(three_selftest tools/three_selftest.cpp)
target_link_libraries(three_selftest PRIVATE gesture_lib)
add_executable(hand_control_selftest tools/hand_control_selftest.cpp)  # the On / Off hand control, on made-up frames
target_link_libraries(hand_control_selftest PRIVATE gesture_lib)

add_executable(gesture main.cpp)
target_compile_definitions(gesture PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models")
target_link_libraries(gesture PRIVATE gesture_lib)

# ---- speech (whisper.cpp)
include(FetchContent)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
FetchContent_Declare(whisper_cpp
    GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
    GIT_TAG v1.7.5          # if this tag is not found, use a newer release tag from GitHub
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(whisper_cpp)

add_library(stt STATIC
    src/audio_capture.cpp
    src/stt.cpp
    src/command_router.cpp
    src/actions.cpp
    src/default_commands.cpp
    src/utterance_detector.cpp
    src/voice_session.cpp
    src/voice_worker.cpp
    src/file_finder.cpp
    src/tts.cpp
    src/dictation.cpp
    src/ollama_client.cpp
    src/llm_planner.cpp)
target_include_directories(stt PUBLIC src third_party)
target_link_libraries(stt PUBLIC whisper user32 shell32 ole32 sapi system_audio winhttp)

add_executable(stt_cli tools/stt_cli.cpp)
target_link_libraries(stt_cli PRIVATE stt)

add_executable(accuracy_test tools/accuracy_test.cpp)
target_link_libraries(accuracy_test PRIVATE stt)

add_executable(vision_cli tools/vision_cli.cpp)
target_link_libraries(vision_cli PRIVATE stt)

# local LLM fallback test (needs Ollama running)
add_executable(llm_check tools/llm_check.cpp)
target_compile_definitions(llm_check PRIVATE TOOLS_DIR="${CMAKE_SOURCE_DIR}/tools" RESULTS_DIR="${CMAKE_SOURCE_DIR}/results")
target_link_libraries(llm_check PRIVATE stt)
add_executable(voice_llm_selftest tools/voice_llm_selftest.cpp)  # the fallback's rules, with a fake LLM
target_link_libraries(voice_llm_selftest PRIVATE stt)
add_executable(voice_phrases_selftest tools/voice_phrases_selftest.cpp)  # the step 4 phrases and "stop typing"
target_link_libraries(voice_phrases_selftest PRIVATE stt)

add_executable(type_check tools/type_check.cpp)  # does type mode put the right characters on screen?
target_link_libraries(type_check PRIVATE stt)

# ---- Vision: gestures + voice in one program
add_executable(vision app/vision.cpp)
target_compile_definitions(vision PRIVATE MODEL_DIR="${CMAKE_SOURCE_DIR}/models")
target_link_libraries(vision PRIVATE stt gesture_lib gdi32 winmm)  # gdi32 + winmm: cursor mode (ring, smooth timer)
