set(PORT_MPEG2_ROOT "" CACHE PATH "Optional i686 libmpeg2 installation prefix")
if(PORT_MPEG2_ROOT)
    foreach(file IN ITEMS
        include/mpeg2dec/mpeg2.h
        include/mpeg2dec/mpeg2convert.h
        lib/libmpeg2.a
        lib/libmpeg2convert.a
    )
        if(NOT EXISTS "${PORT_MPEG2_ROOT}/${file}")
            message(WARNING "Missing ${PORT_MPEG2_ROOT}/${file}, disabling MPEG-2 playback")
            set(PORT_MPEG2_ROOT "")
            break()
        endif()
    endforeach()
endif()

# Explicit Linux backends and the shared SDL/OpenGL helpers.
function(select_linux_sources)
    set(native_sources)
    foreach(unit IN ITEMS
        achievements_linux
        audio_linux
        content_linux
        disc_folder_linux
        disc_image_linux
        discord_linux
        mods_folder_linux
        psx_memory_linux
        psx_rng_linux
        root_counter_linux
        runtime_linux
        debug_capture
        rgb24_present
        screenshot
        vblank_thread
        vram_upload
    )
        list(APPEND native_sources "${PORT_DIR}/src/native/${unit}.c")
    endforeach()
    if(PORT_MPEG2_ROOT)
        list(APPEND native_sources "${PORT_DIR}/src/native/mpeg2_linux.c")
    else()
        list(REMOVE_ITEM PORT_SRCS "${PORT_DIR}/src/sr2_movie.c")
        set(PORT_SRCS ${PORT_SRCS} PARENT_SCOPE)
    endif()
    list(APPEND native_sources "${PORT_DIR}/shared/settings_linux.c")
    set(PORT_NATIVE_SRCS ${native_sources} PARENT_SCOPE)
endfunction()

function(require_linux_abi bytes processor)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL bytes OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|i.86)$")
        message(FATAL_ERROR "Expected the ${processor} Linux toolchain")
    endif()
endfunction()

function(configure_linux_sdl_target sdl_root)
    get_filename_component(SDL_ROOT "${sdl_root}" ABSOLUTE)
    # Keep SDL diagnostics independent of the local FetchContent cache path.
    target_compile_options(SDL2-static PRIVATE "-ffile-prefix-map=${SDL_ROOT}=SDL2")
    # SDL 2.30.9 passes its node proxy to pw_node_enum_params. Newer
    # PipeWire headers type that argument as pw_node* instead of void*.
    # Retain the diagnostic on GCC 14+ without disabling PipeWire audio.
    set_property(
        SOURCE "${SDL_ROOT}/src/audio/pipewire/SDL_pipewire.c"
        TARGET_DIRECTORY SDL2-static
        APPEND PROPERTY COMPILE_OPTIONS -Wno-error=incompatible-pointer-types
    )
endfunction()

function(configure_linux_game target)
    # Only the game and overlay sources use the PSX RNG in place of libc's RNG.
    set_property(
        SOURCE ${GAME_SRCS} ${OVERLAY_SRCS}
        APPEND PROPERTY COMPILE_OPTIONS -include "${PORT_DIR}/include/port/psx_rng.h"
    )
    if(PORT_MPEG2_ROOT)
        target_compile_definitions(${target} PRIVATE PORT_MPEG2)
        target_include_directories(${target} PRIVATE "${PORT_MPEG2_ROOT}/include")
        target_link_libraries(${target} PRIVATE
            "${PORT_MPEG2_ROOT}/lib/libmpeg2convert.a"
            "${PORT_MPEG2_ROOT}/lib/libmpeg2.a"
        )
    endif()
    target_link_libraries(${target} PRIVATE PkgConfig::PIPEWIRE PkgConfig::CURL rcheevos)
    set_source_files_properties("${PORT_DIR}/src/pc_main.c" PROPERTIES
        COMPILE_DEFINITIONS "REWRAITHED_VERSION_TEXT=\"${REWRAITHED_VERSION}\""
    )
    target_compile_definitions(${target} PRIVATE $<$<CONFIG:Debug>:_DEBUG>)
    foreach(folder proto/1999-07-14 dreamcast movies sr2 mods lost screenshots)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${folder}")
    endforeach()
    require_linux_abi(4 i686)
    # The game and assembly translations depend on signed integer wrapping
    # and type-punned memory access.
    foreach(_target IN ITEMS ${target} rewraithed_hasm)
        set_property(TARGET ${_target} PROPERTY C_STANDARD 11)
        target_compile_options(${_target} PRIVATE -fno-pie -fwrapv -fno-strict-aliasing)
    endforeach()
    # Shared tentative definitions in the decompilation headers (e.g. gameTrackerX).
    target_compile_options(${target} PRIVATE -fcommon)
    target_compile_definitions(${target} PRIVATE _FILE_OFFSET_BITS=64)
    # Ordering table links hold 24-bit addresses. Link the game at a fixed
    # low base so its static ordering table data fits.
    target_link_options(${target} PRIVATE
        -no-pie
        -Wl,-Ttext-segment=0x00400000
        "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/${target}.map"
    )
    target_link_libraries(${target} PRIVATE rewraithed_hasm psycross SDL2::SDL2-static m)
endfunction()
