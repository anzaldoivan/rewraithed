# rewraithed-launcher for Linux: the Windows launcher's sources on port/linux/win32
# (built by cmake/Linux.cmake).
cmake_minimum_required(VERSION 3.24)
project(rewraithed-launcher LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(PORT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(LINUX_DIR "${PORT_DIR}/linux")

include(FetchContent)
find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(SDL_SHARED OFF CACHE BOOL "")
set(SDL_TEST OFF CACHE BOOL "")
set(SDL_AUDIO OFF CACHE BOOL "")
FetchContent_Declare(SDL2)   # the games' copy
FetchContent_MakeAvailable(SDL2)

file(GLOB sources CONFIGURE_DEPENDS "${PORT_DIR}/launcher/*.c" "${PORT_DIR}/shared/*.c")
list(FILTER sources EXCLUDE REGEX "/update[.]c$")   # installs Windows releases
add_library(launcher_qt STATIC ${sources} win32_qt.cpp "${LINUX_DIR}/src/win32.c" "${LINUX_DIR}/src/winhttp.c")
target_include_directories(launcher_qt PUBLIC "${LINUX_DIR}/win32" "${PORT_DIR}/launcher" "${PORT_DIR}/shared" .)
target_compile_definitions(launcher_qt PUBLIC UNICODE _UNICODE REWRAITHED_VERSION=L"${REWRAITHED_VERSION}")
target_compile_options(launcher_qt PRIVATE
    "$<$<COMPILE_LANGUAGE:C>:SHELL:-DPORT_NATIVE -include '${LINUX_DIR}/include/port/linux_crt.h'>")
target_link_libraries(launcher_qt PUBLIC Qt6::Widgets SDL2-static)

add_executable(rewraithed-launcher main.cpp)
set_target_properties(rewraithed-launcher PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}")
target_link_libraries(rewraithed-launcher PRIVATE launcher_qt)
qt_add_resources(rewraithed-launcher launcher_art PREFIX "/" BASE "${PORT_DIR}/../art"
    FILES "${PORT_DIR}/../art/rewraithed-launcher.ico")

if(BUILD_TESTING)
    add_executable(test_launcher ../../tests/launcher/launcher.cpp)
    target_link_libraries(test_launcher PRIVATE launcher_qt)
endif()
