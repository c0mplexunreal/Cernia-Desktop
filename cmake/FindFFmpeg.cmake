if(DEFINED FFMPEG_ROOT AND NOT "${FFMPEG_ROOT}" STREQUAL "")
    set(_ffmpeg_root "${FFMPEG_ROOT}")
elseif(DEFINED ENV{FFMPEG_ROOT} AND NOT "$ENV{FFMPEG_ROOT}" STREQUAL "")
    set(_ffmpeg_root "$ENV{FFMPEG_ROOT}")
else()
    message(FATAL_ERROR "FFMPEG_ROOT is not set. Set FFMPEG_ROOT in your environment or CMakeUserPresets.json to a shared FFmpeg dev directory containing include/, lib/ and bin/.")
endif()

file(TO_CMAKE_PATH "${_ffmpeg_root}" _ffmpeg_root)

find_path(FFMPEG_INCLUDE_DIR
    NAMES libavformat/avformat.h
    PATHS "${_ffmpeg_root}/include"
    NO_DEFAULT_PATH
)

if(NOT FFMPEG_INCLUDE_DIR)
    message(FATAL_ERROR "Could not find libavformat/avformat.h under ${_ffmpeg_root}/include.")
endif()

set(_ffmpeg_components avformat avcodec avutil swscale swresample)
foreach(_comp IN LISTS _ffmpeg_components)
    find_library(FFMPEG_${_comp}_LIBRARY
        NAMES ${_comp}
        PATHS "${_ffmpeg_root}/lib"
        NO_DEFAULT_PATH
    )
    if(NOT FFMPEG_${_comp}_LIBRARY)
        message(FATAL_ERROR "Missing FFmpeg import library ${_comp}.lib under ${_ffmpeg_root}/lib.")
    endif()

    if(NOT TARGET FFmpeg::${_comp})
        add_library(FFmpeg::${_comp} UNKNOWN IMPORTED)
        set_target_properties(FFmpeg::${_comp} PROPERTIES
            IMPORTED_LOCATION "${FFMPEG_${_comp}_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
        )
    endif()
endforeach()

file(GLOB FFMPEG_RUNTIME_DLLS "${_ffmpeg_root}/bin/*.dll")
if(NOT FFMPEG_RUNTIME_DLLS)
    message(FATAL_ERROR "No runtime DLLs found under ${_ffmpeg_root}/bin. A shared FFmpeg dev build is required.")
endif()

foreach(_comp IN LISTS _ffmpeg_components)
    file(GLOB _comp_dll "${_ffmpeg_root}/bin/${_comp}-*.dll")
    if(NOT _comp_dll)
        message(FATAL_ERROR "Missing runtime DLL matching ${_comp}-*.dll under ${_ffmpeg_root}/bin.")
    endif()
endforeach()

set(FFmpeg_FOUND TRUE)

