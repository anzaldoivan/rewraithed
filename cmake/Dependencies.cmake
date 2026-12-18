# Third-party libraries fetched at configure time and linked statically.
set(FETCHCONTENT_QUIET OFF)
configure_static_sdl()

# --- OpenAL Soft ------------------------------------------------------------
set(LIBTYPE STATIC CACHE STRING "" FORCE)
set(ALSOFT_UTILS        OFF CACHE BOOL "" FORCE)
set(ALSOFT_EXAMPLES     OFF CACHE BOOL "" FORCE)
set(ALSOFT_TESTS        OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL      OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL_CONFIG    OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL_HRTF_DATA OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL_AMBDEC_PRESETS OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL_EXAMPLES  OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL_UTILS     OFF CACHE BOOL "" FORCE)
FetchContent_Declare(openal
    URL https://github.com/kcat/openal-soft/archive/refs/tags/1.24.1.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# --- pl_mpeg (MIT): MPEG-1 video of the Dreamcast movies (port/src/dc_movies.c)
FetchContent_Declare(pl_mpeg
    URL https://github.com/phoboslab/pl_mpeg/archive/c871f2be022ece7ef4f64230b4fb8e1fb9eb6023.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(ALSOFT_EMBED_HRTF_DATA OFF CACHE BOOL "")
endif()
FetchContent_MakeAvailable(SDL2 openal pl_mpeg)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
    pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl)
    configure_linux_sdl_target("${sdl2_SOURCE_DIR}")
endif()
