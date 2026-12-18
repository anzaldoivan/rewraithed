set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network Concurrent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ARCHIVE REQUIRED IMPORTED_TARGET libarchive)
require_linux_abi(8 x86_64)
configure_static_sdl()
FetchContent_MakeAvailable(SDL2)
configure_linux_sdl_target("${sdl2_SOURCE_DIR}")

add_library(settings STATIC
    ${PORT_SHARED_SRCS}
    "${PORT_DIR}/shared/settings_linux.c"
    "${PORT_DIR}/src/native/disc_folder_linux.c"
    "${PORT_DIR}/src/native/content_linux.c"
    "${PORT_DIR}/src/native/archive_linux.c"
)
target_compile_definitions(settings PRIVATE _FILE_OFFSET_BITS=64)
if(PORT_MPEG2_ROOT)
    target_compile_definitions(settings PRIVATE PORT_MPEG2)
endif()
target_include_directories(settings PUBLIC "${PORT_DIR}/shared" "${PORT_DIR}/launcher")
target_link_libraries(settings PUBLIC SDL2-static PRIVATE PkgConfig::ARCHIVE)
target_compile_options(settings PRIVATE -include "${PORT_DIR}/include/port/linux_crt.h")

add_executable(rewraithed-launcher
    main.cpp
    MainWindow.cpp
    MainWindow.h
    MainWindow.ui
    Content.cpp
)
set_target_properties(rewraithed-launcher PROPERTIES
    AUTOMOC ON
    AUTOUIC ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
target_include_directories(rewraithed-launcher PRIVATE "${sdl2_SOURCE_DIR}/src/events")
target_compile_definitions(rewraithed-launcher PRIVATE REWRAITHED_VERSION="${REWRAITHED_VERSION}")
target_link_libraries(rewraithed-launcher PRIVATE settings Qt6::Widgets Qt6::Network Qt6::Concurrent)
qt_add_resources(rewraithed-launcher launcher_art
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}/art"
    FILES "${PROJECT_SOURCE_DIR}/art/rewraithed-launcher.ico"
)
