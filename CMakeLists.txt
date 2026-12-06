cmake_minimum_required(VERSION 3.31)
project(EditroomWindows VERSION 1.2.6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
enable_testing()

set(EDITROOM_FFMPEG "${CMAKE_SOURCE_DIR}/dependencies/ffmpeg/ffmpeg-master-latest-win64-lgpl-shared" CACHE PATH "LGPL FFmpeg shared build")

add_library(editroom_core STATIC
    src/core/Types.cpp
    src/core/Project.cpp
    src/core/ColorMath.cpp
    src/core/Captions.cpp
    src/persist/RoomDocument.cpp
    src/schedule/TimelineSchedule.cpp
    src/render/CpuCompositor.cpp
    src/audio/AudioMath.cpp
    src/audio/Mixer.cpp
    src/analysis/Analysis.cpp
    src/magic/LocalMagic.cpp
)
target_include_directories(editroom_core PUBLIC "${CMAKE_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}")

add_executable(editroom_tests tests/test_main.cpp)
target_link_libraries(editroom_tests PRIVATE editroom_core)
add_test(NAME room_roundtrip COMMAND editroom_tests room_roundtrip)
add_test(NAME room_defaults COMMAND editroom_tests room_defaults)
add_test(NAME edits_split COMMAND editroom_tests edits)
add_test(NAME edits_overwrite COMMAND editroom_tests edits)
add_test(NAME edits_link COMMAND editroom_tests edits)
add_test(NAME edits_undo COMMAND editroom_tests edits)
add_test(NAME grade_pixels COMMAND editroom_tests grade)
add_test(NAME speed_ramp COMMAND editroom_tests speed)
add_test(NAME lut_cube COMMAND editroom_tests lut)
add_test(NAME fade_curve COMMAND editroom_tests fade)
add_test(NAME compose_solid COMMAND editroom_tests compose)
add_test(NAME compose_stack COMMAND editroom_tests compose)
add_test(NAME compose_fit COMMAND editroom_tests compose)
add_test(NAME loudness_sine COMMAND editroom_tests loud)
add_test(NAME waveform_peak COMMAND editroom_tests wave)
add_test(NAME local_title COMMAND editroom_tests local_title)
add_test(NAME local_noop COMMAND editroom_tests local)
add_test(NAME caption_layout COMMAND editroom_tests caption)
add_test(NAME tempo_clicks COMMAND editroom_tests tempo)

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

add_executable(Editroom WIN32
    src/main.cpp
    src/ui/AppSettings.cpp
    src/ui/Theme.cpp
    src/ui/Icons.cpp
    src/ui/DisclosureHeader.cpp
    src/ui/PopupStyler.cpp
    src/ui/EditorDoc.cpp
    src/ui/EditOps.cpp
    src/ui/MediaServices.cpp
    src/ui/AudioEngine.cpp
    src/ui/PreviewWidget.cpp
    src/ui/TimelineWidget.cpp
    src/ui/TimelinePanel.cpp
    src/ui/ViewerPanel.cpp
    src/ui/RenderWorker.cpp
    src/ui/LibraryPanel.cpp
    src/ui/InspectorPanel.cpp
    src/ui/TabStrip.cpp
    src/ui/ExportQueue.cpp
    src/ui/ExportDialog.cpp
    src/ui/Dialogs.cpp
    src/magic/ClaudeBackend.cpp
    src/ui/ClaudeCli.cpp
    src/ui/MainWindow.cpp
    src/ui/MainMenus.cpp
    src/present/GpuCompositor.cpp
    src/audio/WasapiOutput.cpp
    src/play/Playback.cpp
    src/media/Decoder.cpp
    src/media/Encoder.cpp
    src/mcp/McpServer.cpp
    src/export/ExportJob.cpp
    src/app/Services.cpp
    resources/editroom.rc
    resources/editroom.qrc
)
target_link_libraries(Editroom PRIVATE editroom_core Qt6::Widgets d3d11 dxgi d3dcompiler ole32 uuid winmm avrt ws2_32 winhttp shell32)
target_include_directories(Editroom PRIVATE "${EDITROOM_FFMPEG}/include")
target_link_directories(Editroom PRIVATE "${EDITROOM_FFMPEG}/lib")
target_link_libraries(Editroom PRIVATE avcodec avformat avutil swscale swresample)
target_compile_definitions(Editroom PRIVATE EDITROOM_HAS_FFMPEG=1)

add_custom_command(TARGET Editroom POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${EDITROOM_FFMPEG}/bin" "$<TARGET_FILE_DIR:Editroom>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/shaders/Composite.hlsl" "$<TARGET_FILE_DIR:Editroom>/Composite.hlsl"
    COMMAND "${CMAKE_SOURCE_DIR}/dependencies/qt/bin/windeployqt.exe" --no-translations "$<TARGET_FILE:Editroom>")

add_executable(editroom_media_tests tests/test_media.cpp
    src/media/Decoder.cpp src/media/Encoder.cpp src/present/GpuCompositor.cpp src/play/Playback.cpp)
target_link_libraries(editroom_media_tests PRIVATE editroom_core d3d11 dxgi d3dcompiler ole32)
target_include_directories(editroom_media_tests PRIVATE "${EDITROOM_FFMPEG}/include" "${CMAKE_SOURCE_DIR}/src")
target_link_directories(editroom_media_tests PRIVATE "${EDITROOM_FFMPEG}/lib")
target_link_libraries(editroom_media_tests PRIVATE avcodec avformat avutil swscale swresample)
target_compile_definitions(editroom_media_tests PRIVATE EDITROOM_HAS_FFMPEG=1)
add_custom_command(TARGET editroom_media_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${EDITROOM_FFMPEG}/bin" "$<TARGET_FILE_DIR:editroom_media_tests>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/shaders/Composite.hlsl" "$<TARGET_FILE_DIR:editroom_media_tests>/Composite.hlsl")
add_test(NAME decode_color_bars COMMAND editroom_media_tests decode_color_bars)
add_test(NAME decode_wav COMMAND editroom_media_tests decode_wav)
add_test(NAME export_solid COMMAND editroom_media_tests export_solid)
add_test(NAME play_offline COMMAND editroom_media_tests play_offline)
add_test(NAME play_no_readback COMMAND editroom_media_tests play_no_readback)
add_test(NAME grade_gpu_sample COMMAND editroom_media_tests grade_gpu_sample)
