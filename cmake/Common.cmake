include(FetchContent)
get_filename_component(PORT_DIR "${CMAKE_CURRENT_LIST_DIR}/../port" ABSOLUTE)

# Plain C readers shared by both games and the Qt launcher.
set(PORT_SHARED_SRCS
    "${PORT_DIR}/shared/settings.c"
    "${PORT_DIR}/shared/dc_disc.c"
    "${PORT_DIR}/shared/proto_disc.c"
    "${PORT_DIR}/shared/proto_areas.c"
    "${PORT_DIR}/shared/proto_convert.c"
    "${PORT_DIR}/shared/pc_disc.c"
    "${PORT_DIR}/shared/mod_list.c"
    "${PORT_DIR}/shared/mod_folders.c"
    "${PORT_DIR}/shared/sr2_disc.c"
    "${PORT_DIR}/shared/lost_levels.c"
)

function(configure_static_sdl)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON  CACHE BOOL "" FORCE)
    set(SDL_TEST   OFF CACHE BOOL "" FORCE)
    if(NOT WIN32)
        # Enable only SDL dependencies that are available to the Linux build ABI.
        set(SDL_LIBSAMPLERATE OFF CACHE BOOL "" FORCE)
    endif()
endfunction()

FetchContent_Declare(SDL2
    URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-2.30.9.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include("${CMAKE_CURRENT_LIST_DIR}/Linux.cmake")
endif()
