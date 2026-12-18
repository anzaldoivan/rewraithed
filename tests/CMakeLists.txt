# Compile the same tests against each architecture's own SDL and libc.
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
if(NOT TARGET settings)
    add_library(settings STATIC
        "${PORT_DIR}/shared/settings.c" "${PORT_DIR}/shared/settings_linux.c"
        "${PORT_DIR}/shared/mod_list.c" "${PORT_DIR}/src/native/disc_folder_linux.c")
    target_include_directories(settings PUBLIC "${PORT_DIR}/shared")
    target_link_libraries(settings PUBLIC SDL2-static)
endif()

function(port_test name source)
    add_executable(test_${name} "${source}" ${ARGN})
    set_property(TARGET test_${name} PROPERTY C_STANDARD 11)
    target_compile_options(test_${name} PRIVATE -UNDEBUG)
    target_include_directories(test_${name} PRIVATE "${PORT_DIR}/include")
    target_link_libraries(test_${name} PRIVATE settings)
    add_test(NAME ${name} COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_${name}>)
    set_tests_properties(${name} PROPERTIES ENVIRONMENT SDL_VIDEODRIVER=dummy)
endfunction()

port_test(settings shared/settings.c)
port_test(memory native/memory.c "${PORT_DIR}/src/native/psx_memory_linux.c")

# Recompile the selected game sources with a trap on unhandled zero divisors.
function(game_regression name game_target source modules)
    get_target_property(game_sources ${game_target} SOURCES)
    set(test_sources "")
    foreach(module IN LISTS modules)
        foreach(path IN LISTS game_sources)
            if(path MATCHES "/${module}(-JLY14)?[.]c$")
                list(APPEND test_sources "${path}")
                get_source_file_property(options "${path}" TARGET_DIRECTORY ${game_target} COMPILE_OPTIONS)
                if(options)
                    set_source_files_properties("${path}" PROPERTIES COMPILE_OPTIONS "${options}")
                endif()
            endif()
        endforeach()
    endforeach()
    set(test_target test_${name})
    add_executable(${test_target} "${source}" ${test_sources} ${ARGN})
    target_sources(${test_target} PRIVATE "${PORT_DIR}/src/native/psx_rng_linux.c")
    set_property(TARGET ${test_target} PROPERTY C_STANDARD 11)
    target_include_directories(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},INCLUDE_DIRECTORIES>")
    target_compile_definitions(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_DEFINITIONS>")
    target_compile_options(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_OPTIONS>"
        -UNDEBUG -ffunction-sections -fdata-sections
        -fsanitize=integer-divide-by-zero -fsanitize-undefined-trap-on-error)
    target_link_options(${test_target} PRIVATE -Wl,--gc-sections -no-pie)
    target_link_libraries(${test_target} PRIVATE psycross)
    add_test(NAME ${name} COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:${test_target}>)
    set_tests_properties(${name} PROPERTIES TIMEOUT 10)
endfunction()

if(TARGET rewraithed-jly14)
    set_source_files_properties(
        "${PORT_DIR}/src/native/psx_rng_linux.c"
        "${PORT_DIR}/src/native/runtime_linux.c"
        PROPERTIES COMPILE_DEFINITIONS PORT_NATIVE
    )
    set_property(SOURCE native/rng_contract.c native/rng_contract_peer.c native/melchiah.c
        APPEND PROPERTY COMPILE_OPTIONS -include "${PORT_DIR}/include/port/psx_rng.h")
    foreach(variant IN ITEMS retail jly14)
        set(game_target rewraithed)
        if(variant STREQUAL "jly14")
            set(game_target rewraithed-jly14)
        endif()
        game_regression(melchiah_${variant} ${game_target} native/melchiah.c "skinbos;MONAPI;MATH3D;STATE;runtime_linux")
        game_regression(rng_${variant} ${game_target} native/rng_contract.c "skinbos"
            native/rng_contract_peer.c native/rng_contract_host.c)
        game_regression(arithmetic_${variant} ${game_target} native/arithmetic.c "SOUL")
        game_regression(audio_sequencer_${variant} ${game_target} native/audio_arithmetic.c
            "AADLIB;AADSEQEV;AADSQCMD;AADSFX;AADVOICE;MATH3D" "${PORT_DIR}/src/spu.c")
    endforeach()
endif()
