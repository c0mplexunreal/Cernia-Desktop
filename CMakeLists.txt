cmake_minimum_required(VERSION 3.24)
project(CerniaWindows VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(DEFINED QT6_DIR AND NOT "${QT6_DIR}" STREQUAL "")
    list(PREPEND CMAKE_PREFIX_PATH "${QT6_DIR}")
elseif(DEFINED ENV{QT6_DIR} AND NOT "$ENV{QT6_DIR}" STREQUAL "")
    list(PREPEND CMAKE_PREFIX_PATH "$ENV{QT6_DIR}")
elseif(DEFINED ENV{QTDIR} AND NOT "$ENV{QTDIR}" STREQUAL "")
    list(PREPEND CMAKE_PREFIX_PATH "$ENV{QTDIR}")
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick QuickControls2 Qml QuickDialogs2 Svg Network)
qt_standard_project_setup(REQUIRES 6.5)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindFFmpeg.cmake")

add_library(cernia_core STATIC
    src/media/MediaProbe.h
    src/media/MediaProbe.cpp
    src/media/EncoderDetector.h
    src/media/EncoderDetector.cpp
    src/media/HardwareProbe.h
    src/media/HardwareProbe.cpp
    src/media/FrameDecoder.h
    src/media/FrameDecoder.cpp
    src/media/FilmstripWorker.h
    src/media/FilmstripWorker.cpp
    src/media/AudioMixerEngine.h
    src/media/AudioMixerEngine.cpp
    src/media/ThumbnailWorker.h
    src/media/ThumbnailWorker.cpp
    src/media/WaveformWorker.h
    src/media/WaveformWorker.cpp
    src/media/TextRenderer.h
    src/media/TextRenderer.cpp
    src/media/ParallelRows.h
    src/media/EffectCatalogInternal.h
    src/media/EffectCatalog.cpp
    src/media/EffectKernelsA.cpp
    src/media/EffectKernelsB.cpp
    src/media/LayerEffectProcessor.h
    src/media/LayerEffectProcessor.cpp
    src/project/ProjectStore.h
    src/project/ProjectStore.cpp
    src/timeline/LiveTrackFlags.h
    src/timeline/KeyframeTrack.h
    src/timeline/TimelineModel.h
    src/timeline/TimelineModel.cpp
    src/render/IVideoRenderer.h
    src/render/D3DRenderStub.h
    src/render/D3DRenderStub.cpp
    src/render/GpuEffectEngine.h
    src/render/GpuEffectEngine.cpp
    src/audio/IAudioOutput.h
    src/audio/WasapiAudioOutput.h
    src/audio/WasapiAudioOutput.cpp
    src/app/MediaToolsController.h
    src/app/MediaToolsController.cpp
    src/export/ExportTypes.h
    src/export/ExportCompositor.h
    src/export/ExportCompositor.cpp
    src/export/ExportMediaIO.h
    src/export/ExportMediaIO.cpp
    src/export/ExportEngine.h
    src/export/ExportEngine.cpp
)

target_include_directories(cernia_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(cernia_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(cernia_core PRIVATE /utf-8 /W4)
target_link_libraries(cernia_core PUBLIC
    Qt6::Core
    Qt6::Gui
    FFmpeg::avformat
    FFmpeg::avcodec
    FFmpeg::avutil
    FFmpeg::swscale
    FFmpeg::swresample
    d3d11
    d3dcompiler
    dxgi
    dwmapi
    ole32
    uuid
    avrt
)

qt_add_executable(cernia WIN32
    src/app/main.cpp
    src/app/AppController.h
    src/app/AppController.cpp
    src/app/AppControllerProject.cpp
    src/app/AppControllerInspector.cpp
    src/app/ExportController.h
    src/app/ExportController.cpp
    src/render/VideoPreviewItem.h
    src/render/VideoPreviewItem.cpp
    src/render/EffectPreviewImageProvider.h
    src/render/EffectPreviewImageProvider.cpp
    src/render/WaveformItem.h
    src/render/WaveformItem.cpp
    src/render/ThumbnailImageProvider.h
    src/render/ThumbnailImageProvider.cpp
    src/render/FilmstripImageProvider.h
    src/render/FilmstripImageProvider.cpp
    resources/cernia.rc
)

qt_add_qml_module(cernia
    URI Cernia
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/theme/Theme.qml
        qml/components/AppButton.qml
        qml/components/AppSlider.qml
        qml/components/SequenceSettingsDialog.qml
        qml/components/SettingsDialog.qml
        qml/components/HardwareCheckDialog.qml
        qml/components/ShortcutsDialog.qml
        qml/components/MediaToolsDialog.qml
        qml/components/LayerInfoDialog.qml
        qml/components/MediaBinPanel.qml
        qml/components/ExportDialog.qml
        qml/components/ProjectHubView.qml
        qml/components/StatusBadge.qml
        qml/components/PanelFrame.qml
        qml/components/InfoRow.qml
        qml/components/DropOverlay.qml
        qml/components/ScrubBar.qml
        qml/components/ZoomScrollBar.qml
        qml/components/TimelineView.qml
        qml/components/PreviewTransformOverlay.qml
        qml/components/VectorDrawOverlay.qml
        qml/components/ColorPickerPopover.qml
        qml/components/EasingCurvePopover.qml
        qml/components/RotationDial.qml
        qml/components/JogRuler.qml
        qml/components/EffectBrowserDialog.qml
        qml/components/inspector/FillTab.qml
        qml/components/inspector/BorderTab.qml
        qml/components/inspector/BlendTab.qml
        qml/components/inspector/MoveTab.qml
        qml/components/inspector/EditTab.qml
        qml/components/inspector/EffectsTab.qml
        qml/components/inspector/SpeedTab.qml
        qml/components/inspector/ShapesTab.qml
        qml/components/inspector/TextTab.qml
        qml/components/inspector/RigTab.qml
    RESOURCES
        qml/theme/qmldir
        resources/icons/cernia_logo.svg
        resources/icons/cernia.ico
        resources/icons/ic_import.svg
        resources/icons/ic_export.svg
        resources/icons/ic_play.svg
        resources/icons/ic_pause.svg
        resources/icons/ic_jump_start.svg
        resources/icons/ic_jump_end.svg
        resources/icons/ic_plus.svg
        resources/icons/ic_minus.svg
        resources/icons/ic_close.svg
        resources/icons/ic_trash.svg
        resources/icons/ic_clear.svg
        resources/icons/ic_panel_bottom.svg
        resources/icons/ic_eye.svg
        resources/icons/ic_eye_off.svg
        resources/icons/ic_volume.svg
        resources/icons/ic_volume_off.svg
        resources/icons/ic_expand.svg
        resources/icons/ic_split.svg
        resources/icons/ic_cursor.svg
        resources/icons/ic_razor.svg
        resources/icons/ic_undo.svg
        resources/icons/ic_redo.svg
        resources/icons/ic_help.svg
        resources/icons/ic_reset.svg
        resources/icons/ic_magnet.svg
        resources/icons/ic_bookmark.svg
        resources/icons/ic_media.svg
        resources/icons/ic_sliders.svg
        resources/icons/ic_settings.svg
        resources/icons/ic_panel_right.svg
        resources/icons/ic_home.svg
        resources/icons/ic_save.svg
        resources/icons/ic_folder_open.svg
        resources/icons/ic_search.svg
        resources/icons/ic_more.svg
        resources/icons/ic_copy.svg
        resources/icons/ic_paste.svg
        resources/icons/ic_arrow_left.svg
        resources/icons/ic_chevron_up.svg
        resources/icons/ic_chevron_down.svg
        resources/icons/ic_shape_rect.svg
        resources/icons/ic_shape_rounded.svg
        resources/icons/ic_shape_circle.svg
        resources/icons/ic_shape_triangle.svg
        resources/icons/ic_shape_star.svg
        resources/icons/ic_edit.svg
        resources/icons/ic_alert.svg
        resources/icons/ic_fill.svg
        resources/icons/ic_border.svg
        resources/icons/ic_blend.svg
        resources/icons/ic_move.svg
        resources/icons/ic_shape.svg
        resources/icons/ic_fx.svg
        resources/icons/ic_lock.svg
        resources/icons/ic_unlock.svg
        resources/icons/ic_keyframe.svg
        resources/icons/ic_curve.svg
        resources/icons/ic_reverse.svg
        resources/icons/ic_bounce.svg
        resources/icons/ic_steps.svg
        resources/icons/ic_text.svg
        resources/icons/ic_video.svg
        resources/icons/ic_link.svg
        resources/icons/ic_null.svg
        resources/icons/ic_camera.svg
        resources/icons/ic_rotate.svg
        resources/icons/ic_scale.svg
        resources/icons/ic_pivot.svg
        resources/icons/ic_flip_h.svg
        resources/icons/ic_flip_v.svg
        resources/icons/ic_fit.svg
        resources/icons/ic_turtle.svg
        resources/icons/ic_rabbit.svg
        resources/icons/ic_speed.svg
        resources/icons/ic_skew.svg
        resources/icons/ic_fill_empty.svg
        resources/icons/ic_fill_solid.svg
        resources/icons/ic_fill_gradient.svg
        resources/icons/ic_fill_media.svg
        resources/icons/ic_stroke_square.svg
        resources/icons/ic_stroke_round.svg
        resources/icons/ic_stroke_offset.svg
        resources/icons/ic_shadow.svg
        resources/icons/ic_grid.svg
        resources/icons/ic_list.svg
        resources/icons/ic_folder.svg
        resources/icons/ic_info.svg
        resources/icons/ic_rig.svg
        resources/icons/ic_track_fwd.svg
        resources/icons/ic_track_bwd.svg
        resources/icons/ic_ripple.svg
        resources/icons/ic_rolling.svg
        resources/icons/ic_rate_stretch.svg
        resources/icons/ic_slip.svg
        resources/icons/ic_pen.svg
        resources/icons/ic_brush.svg
        resources/icons/ic_hand.svg
        resources/icons/ic_zoom.svg
        resources/icons/ic_popout.svg
        resources/icons/fx_cat_color_light.svg
        resources/icons/fx_cat_drawing_edge.svg
        resources/icons/fx_cat_blur.svg
        resources/icons/fx_cat_distortion.svg
        resources/icons/fx_cat_procedural.svg
        resources/icons/fx_cat_3d.svg
        resources/icons/fx_cat_move_transform.svg
        resources/icons/fx_cat_repeat.svg
        resources/icons/fx_cat_matte_mask.svg
        resources/icons/fx_cat_opacity.svg
        resources/icons/fx_cat_text.svg
        resources/icons/fx_cat_other.svg
)

target_compile_definitions(cernia PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(cernia PRIVATE /utf-8 /W4)
target_link_libraries(cernia PRIVATE
    cernia_core
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Qml
    Qt6::QuickDialogs2
    Qt6::Svg
    Qt6::Network
)

add_custom_command(TARGET cernia POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${FFMPEG_RUNTIME_DLLS}
        "$<TARGET_FILE_DIR:cernia>"
    VERBATIM
)

get_target_property(_qt_qmake_exe Qt6::qmake IMPORTED_LOCATION)
if(_qt_qmake_exe)
    get_filename_component(_qt_bin_dir "${_qt_qmake_exe}" DIRECTORY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")
endif()

if(WINDEPLOYQT_EXECUTABLE)
    add_custom_command(TARGET cernia POST_BUILD
        COMMAND "${WINDEPLOYQT_EXECUTABLE}"
            --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml"
            --no-translations
            --no-opengl-sw
            --no-compiler-runtime
            "$<TARGET_FILE:cernia>"
        VERBATIM
    )
endif()

enable_testing()
add_executable(media_smoke_test
    tests/media_smoke_test.cpp
    src/render/ThumbnailImageProvider.h
    src/render/ThumbnailImageProvider.cpp
    src/render/FilmstripImageProvider.h
    src/render/FilmstripImageProvider.cpp
    src/render/EffectPreviewImageProvider.h
    src/render/EffectPreviewImageProvider.cpp
)
target_compile_options(media_smoke_test PRIVATE /utf-8 /W4)
target_link_libraries(media_smoke_test PRIVATE cernia_core Qt6::Gui Qt6::Quick)
add_custom_command(TARGET media_smoke_test POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${FFMPEG_RUNTIME_DLLS}
        "$<TARGET_FILE:Qt6::Core>"
        "$<TARGET_FILE:Qt6::Gui>"
        "$<TARGET_FILE:Qt6::Quick>"
        "$<TARGET_FILE_DIR:media_smoke_test>"
    VERBATIM
)
if(_qt_bin_dir)
    add_custom_command(TARGET media_smoke_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:media_smoke_test>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_qt_bin_dir}/../plugins/platforms/qoffscreen$<$<CONFIG:Debug>:d>.dll"
            "$<TARGET_FILE_DIR:media_smoke_test>/platforms"
        VERBATIM
    )
endif()
add_test(NAME media_smoke_test COMMAND media_smoke_test)
