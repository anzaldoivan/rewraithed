# The Linux side of the build: settings the common files read, then (linux_targets, once
# the games exist) port/linux in place of the Windows libraries.
option(BUILD_TESTING "Build the Linux regression tests" OFF)
if(BUILD_TESTING)
    enable_testing()
endif()
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(LINUX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/port/linux")
set(SDL_LIBSAMPLERATE OFF CACHE BOOL "" FORCE)
set(ALSOFT_EMBED_HRTF_DATA OFF CACHE BOOL "")

# PulseAudio for SDL, with the 64-bit package's headers: the 32-bit one can make
# Ubuntu 24.04 remove its Python.
find_library(PULSE_LIB NAMES pulse libpulse.so.0)
find_path(PULSE_INCLUDE pulse/pulseaudio.h)
if(PULSE_LIB AND PULSE_INCLUDE)
    file(WRITE "${CMAKE_BINARY_DIR}/pkgconfig/libpulse.pc" "Name: libpulse\nDescription: PulseAudio\nVersion: 16\n")
    set(ENV{PKG_CONFIG_PATH} "${CMAKE_BINARY_DIR}/pkgconfig")
endif()

# libmpeg2 (GPL): the Soul Reaver 2 intro, which Windows decodes itself
include(FetchContent)
FetchContent_Declare(mpeg2
    URL https://download.videolan.org/contrib/libmpeg2/libmpeg2-0.5.1.tar.gz
        https://deb.debian.org/debian/pool/main/m/mpeg2dec/mpeg2dec_0.5.1.orig.tar.gz
    URL_HASH SHA256=dee22e893cb5fc2b2b6ebd60b88478ab8556cb3b93f9a0d7ce8f3b61851871d4
)
FetchContent_MakeAvailable(mpeg2)
file(WRITE "${CMAKE_BINARY_DIR}/mpeg2/config.h" "#define ATTRIBUTE_ALIGNED_MAX 64\n")
set(_mpeg2 "${mpeg2_SOURCE_DIR}/libmpeg2")
add_library(mpeg2 STATIC ${_mpeg2}/alloc.c ${_mpeg2}/cpu_accel.c ${_mpeg2}/cpu_state.c ${_mpeg2}/decode.c
    ${_mpeg2}/header.c ${_mpeg2}/idct.c ${_mpeg2}/motion_comp.c ${_mpeg2}/slice.c ${_mpeg2}/convert/rgb.c)
target_include_directories(mpeg2 PUBLIC "${mpeg2_SOURCE_DIR}/include" PRIVATE "${CMAKE_BINARY_DIR}/mpeg2" "${_mpeg2}")

# Windows' own libraries, by the names Game.cmake links
add_library(winhttp STATIC "${LINUX_DIR}/src/win32.c" "${LINUX_DIR}/src/winhttp.c")
target_include_directories(winhttp PUBLIC "${LINUX_DIR}/win32")
target_compile_definitions(winhttp PRIVATE _FILE_OFFSET_BITS=64)
target_link_libraries(winhttp PRIVATE SDL2::SDL2-static)
add_library(mfplat STATIC "${LINUX_DIR}/src/mpeg2_decoder.c")
target_link_libraries(mfplat PRIVATE mpeg2)
add_library(mfuuid INTERFACE)
add_library(ole32 INTERFACE)

function(linux_targets)
    # SDL 2.30.9 passes its node proxy to pw_node_enum_params, which newer PipeWire types.
    set_property(SOURCE "${sdl2_SOURCE_DIR}/src/audio/pipewire/SDL_pipewire.c" TARGET_DIRECTORY SDL2-static
        APPEND PROPERTY COMPILE_OPTIONS -Wno-error=incompatible-pointer-types)
    # Media Foundation and WASAPI
    set_source_files_properties("${PORT_DIR}/src/native/mpeg2_decoder.c" "${PORT_DIR}/src/native/wasapi_exclusive.cpp"
        PROPERTIES HEADER_FILE_ONLY TRUE)
    set(sources "${LINUX_DIR}/src/startup.c" "${LINUX_DIR}/src/psx_rng.c")
    set_source_files_properties(${sources} PROPERTIES COMPILE_DEFINITIONS "PORT_NATIVE;_GNU_SOURCE")
    # PsyCross uses static_assert, a keyword only from GCC 15's default C standard on.
    target_compile_options(psycross PRIVATE "$<$<COMPILE_LANGUAGE:C>:SHELL:-include assert.h>")
    set_property(TARGET rewraithed_hasm PROPERTY C_STANDARD 11)
    target_compile_options(rewraithed_hasm PRIVATE -fno-pie -fwrapv -fno-strict-aliasing)
    foreach(game IN ITEMS rewraithed rewraithed-jly14)
        target_sources(${game} PRIVATE ${sources})
        set_property(TARGET ${game} PROPERTY C_STANDARD 11)
        target_include_directories(${game} PRIVATE "${LINUX_DIR}/include")
        target_compile_definitions(${game} PRIVATE _FILE_OFFSET_BITS=64 $<$<CONFIG:Debug>:_DEBUG>)
        # linux_crt.h goes ahead of prefix.h. The decompiled code needs wrapping integers,
        # type-punned memory, common symbols and, as MSVC allows, undeclared functions.
        get_target_property(options ${game} COMPILE_OPTIONS)
        set_property(TARGET ${game} PROPERTY COMPILE_OPTIONS
            "SHELL:-include '${LINUX_DIR}/include/port/linux_crt.h'" ${options}
            -fno-pie -fwrapv -fno-strict-aliasing -fcommon
            $<$<COMPILE_LANGUAGE:C>:-Wno-error=implicit-function-declaration>
            $<$<COMPILE_LANGUAGE:C>:-Wno-error=int-conversion>)
        # Ordering-table links are 24-bit: static data stays below 16 MB (ot_limit.ld checks).
        target_link_options(${game} PRIVATE -no-pie -Wl,-Ttext-segment=0x00100000)
        target_link_libraries(${game} PRIVATE "${LINUX_DIR}/ot_limit.ld")
        # 32-bit libraries in the AppImage (tools/make_release.sh)
        set_property(TARGET ${game} PROPERTY BUILD_RPATH "$ORIGIN/../lib32")
    endforeach()

    # The launcher, 64-bit with the system's Qt, as a build of its own next to the games
    include(ExternalProject)
    ExternalProject_Add(rewraithed-launcher
        SOURCE_DIR "${LINUX_DIR}/launcher"
        BINARY_DIR "${CMAKE_BINARY_DIR}/launcher"
        CMAKE_ARGS -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE} -DREWRAITHED_VERSION=${REWRAITHED_VERSION}
            -DFETCHCONTENT_SOURCE_DIR_SDL2=${sdl2_SOURCE_DIR} -DOUTPUT_DIR=${CMAKE_BINARY_DIR}
            -DBUILD_TESTING=${BUILD_TESTING}
        BUILD_ALWAYS TRUE
        INSTALL_COMMAND ""
    )
    if(BUILD_TESTING)
        add_subdirectory(port/tests)
    endif()
endfunction()
