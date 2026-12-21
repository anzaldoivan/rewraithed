add_executable(test_memory native/memory.c "${PORT_DIR}/src/native/psx_memory_win32.c" "${LINUX_DIR}/src/startup.c")
target_compile_options(test_memory PRIVATE -UNDEBUG)
target_include_directories(test_memory PRIVATE "${PORT_DIR}/include")
target_link_libraries(test_memory PRIVATE winhttp)
add_test(NAME memory COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_memory>)

add_test(NAME launcher COMMAND "${CMAKE_BINARY_DIR}/launcher/test_launcher")
set_tests_properties(launcher PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;SDL_VIDEODRIVER=dummy")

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
    target_sources(${test_target} PRIVATE "${LINUX_DIR}/src/psx_rng.c")
    set_property(TARGET ${test_target} PROPERTY C_STANDARD 11)
    target_include_directories(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},INCLUDE_DIRECTORIES>")
    target_compile_definitions(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_DEFINITIONS>")
    target_compile_options(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_OPTIONS>"
        -UNDEBUG -ffunction-sections -fdata-sections)
    if(NOT ARGN MATCHES "startup")
        target_compile_options(${test_target} PRIVATE
            -fsanitize=integer-divide-by-zero -fsanitize-undefined-trap-on-error)
    endif()
    target_link_options(${test_target} PRIVATE -Wl,--gc-sections -no-pie)
    target_link_libraries(${test_target} PRIVATE psycross winhttp)
    add_test(NAME ${name} COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:${test_target}>)
    set_tests_properties(${name} PROPERTIES TIMEOUT 10)
endfunction()

if(TARGET rewraithed-jly14)
    set_source_files_properties(
        "${LINUX_DIR}/src/psx_rng.c"
        "${LINUX_DIR}/src/startup.c"
        PROPERTIES COMPILE_DEFINITIONS "PORT_NATIVE;_GNU_SOURCE"
    )
    set_source_files_properties(native/rng_contract_host.c PROPERTIES COMPILE_DEFINITIONS PORT_NATIVE)   # libc's rand
    foreach(variant IN ITEMS retail jly14)
        set(game_target rewraithed)
        if(variant STREQUAL "jly14")
            set(game_target rewraithed-jly14)
        endif()
        game_regression(melchiah_${variant} ${game_target} native/melchiah.c "skinbos;MONAPI;MATH3D;STATE")
        game_regression(rng_${variant} ${game_target} native/rng_contract.c "skinbos"
            native/rng_contract_peer.c native/rng_contract_host.c)
        game_regression(spirit_glyph_${variant} ${game_target}
            "${PORT_DIR}/tests/glyphs/spirit_glyph.c" "uncut_spirit;GLYPH;FX;MONLIB;MONSTER;HUMAN;SOUL;ANIMG2;ANMG2ILF;MATH3D;STATE;POOLMMG2")
        target_link_options(test_spirit_glyph_${variant} PRIVATE -Wl,--wrap=_FX_BuildSplinters)
        game_regression(arithmetic_${variant} ${game_target} native/arithmetic.c "SOUL"
            "${LINUX_DIR}/src/startup.c")
        game_regression(audio_sequencer_${variant} ${game_target} native/audio_arithmetic.c
            "AADLIB;AADSEQEV;AADSQCMD;AADSFX;AADVOICE;MATH3D" "${PORT_DIR}/src/spu.c"
            "${LINUX_DIR}/src/startup.c")
    endforeach()
endif()
