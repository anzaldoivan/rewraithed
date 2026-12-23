add_executable(test_memory native/memory.c "${PORT_DIR}/src/native/psx_memory_win32.c" "${LINUX_DIR}/src/startup.c")
target_compile_options(test_memory PRIVATE -UNDEBUG)
target_include_directories(test_memory PRIVATE "${PORT_DIR}/include")
target_link_libraries(test_memory PRIVATE winhttp)
add_test(NAME memory COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_memory>)

add_executable(test_proto_disc native/proto_disc.c "${PORT_DIR}/shared/proto_disc.c")
target_compile_options(test_proto_disc PRIVATE -UNDEBUG "SHELL:-include '${LINUX_DIR}/include/port/linux_crt.h'")
target_compile_definitions(test_proto_disc PRIVATE PORT_NATIVE)
target_include_directories(test_proto_disc PRIVATE "${PORT_DIR}/shared")
target_link_libraries(test_proto_disc PRIVATE psycross winhttp)
add_test(NAME proto_disc COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_proto_disc>)

add_test(NAME launcher COMMAND "${CMAKE_BINARY_DIR}/launcher/test_launcher")
set_tests_properties(launcher PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;SDL_VIDEODRIVER=dummy")

# game_regression(<name> <source> "<game modules>" [SOURCES <file>...] [WRAP <function>...] [HASM] [PARTIAL] [RETAIL])
# Recompile the selected modules of each game with a trap on unhandled zero divisors.
# HASM: link the game's assembly. PARTIAL: the modules name functions of others, which the test does not call.
# RETAIL: no July test, as -uncut needs the retail game. daylight and warp_gates have one, as they
# also check the game without -uncut, and spirit_glyph for the July files that its fixups change.
function(game_regression name source modules)
    cmake_parse_arguments(PARSE_ARGV 3 arg "HASM;PARTIAL;RETAIL" "" "SOURCES;WRAP")
    set(variants retail jly14)
    if(arg_RETAIL)
        set(variants retail)
    endif()
    foreach(variant IN LISTS variants)
        set(game_target rewraithed)
        if(variant STREQUAL "jly14")
            set(game_target rewraithed-jly14)
        endif()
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
        set(test_target test_${name}_${variant})
        add_executable(${test_target} "${source}" ${test_sources} ${arg_SOURCES} "${LINUX_DIR}/src/psx_rng.c")
        set_property(TARGET ${test_target} PROPERTY C_STANDARD 11)
        target_include_directories(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},INCLUDE_DIRECTORIES>" "${PORT_DIR}/src")
        target_compile_definitions(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_DEFINITIONS>")
        target_compile_options(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_OPTIONS>"
            -UNDEBUG -ffunction-sections -fdata-sections)
        if(NOT arg_SOURCES MATCHES "startup")
            target_compile_options(${test_target} PRIVATE
                -fsanitize=integer-divide-by-zero -fsanitize-undefined-trap-on-error)
        endif()
        target_link_options(${test_target} PRIVATE -Wl,--gc-sections -no-pie)
        foreach(function IN LISTS arg_WRAP)
            target_link_options(${test_target} PRIVATE -Wl,--wrap=${function})
        endforeach()
        if(arg_PARTIAL)
            target_link_options(${test_target} PRIVATE -Wl,--unresolved-symbols=ignore-all)
        endif()
        if(arg_HASM)
            target_link_libraries(${test_target} PRIVATE rewraithed_hasm)
        endif()
        target_link_libraries(${test_target} PRIVATE psycross winhttp)
        add_test(NAME ${name}_${variant} COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:${test_target}>)
        set_tests_properties(${name}_${variant} PROPERTIES TIMEOUT 10)
    endforeach()
endfunction()

if(TARGET rewraithed-jly14)
    set_source_files_properties(
        "${LINUX_DIR}/src/psx_rng.c"
        "${LINUX_DIR}/src/startup.c"
        "${PORT_DIR}/shared/lost_levels.c"
        "${PORT_DIR}/shared/proto_disc.c"
        PROPERTIES COMPILE_DEFINITIONS "PORT_NATIVE;_GNU_SOURCE"
    )
    set_source_files_properties(native/rng_contract_host.c PROPERTIES COMPILE_DEFINITIONS PORT_NATIVE)   # libc's rand

    # the port's files that make level files
    set(room_modules "uncut_link;uncut_script;uncut_image;lost_levels")
    game_regression(kain2_chrono builders/kain2_chrono.c "uncut_kain2;uncut_script;uncut_image;EVENT;LOAD3D;RESOLVE;SPLINE" RETAIL)
    game_regression(turel_scene builders/turel_scene.c
        "uncut_turel_scene;uncut_turel_water;${room_modules};EVENT;LOAD3D;RESOLVE;SPLINE" RETAIL)
    game_regression(lair_retreat builders/lair_retreat.c
        "uncut_lair_retreat;${room_modules};COLLIDE;EVENT;LOAD3D;RESOLVE;SIGNAL;SPLINE" RETAIL PARTIAL)
    game_regression(forges builders/forges.c "uncut_forges;uncut_huba16;${room_modules}" RETAIL)
    # link.c, smokestack.c and oracle_route.c include the file that they test
    game_regression(link builders/link.c "proto_convert;${room_modules}" RETAIL)
    game_regression(smokestack builders/smokestack.c "uncut_morlock_caves;${room_modules}" RETAIL)
    game_regression(oracle_route builders/oracle_route.c "uncut_morlock_caves;${room_modules}" RETAIL)
    game_regression(morlock_caves builders/morlock_caves.c "uncut_morlock_caves;${room_modules}" RETAIL)
    game_regression(morlock_water builders/morlock_water.c
        "uncut_morlock_water;${room_modules};EVENT;LOAD3D;PIPE3D;RESOLVE;SAVEINFO;SPLINE" RETAIL PARTIAL)
    game_regression(lost_music builders/lost_music.c "uncut_lost_music;uncut_image;LOAD3D;RESOLVE;SOUND" RETAIL PARTIAL
        WRAP LOAD_DoesFileExist)
    game_regression(spirit_cast_anim builders/spirit_cast_anim.c
        "uncut_spirit_cast;uncut_image;uncut_script;LOAD3D;RESOLVE;ANIMG2;ANMG2ILF;POOLMMG2" RETAIL)
    game_regression(monster_clip builders/monster_clip.c
        "uncut_monster_clip;uncut_spirit_cast;uncut_image;LOAD3D;RESOLVE;MONLIB" RETAIL)

    # all builders with the player's own files (REWRAITHED_TEST_FILES), or skipped
    game_regression(disc disc/disc.c
        "uncut_forges;uncut_huba16;uncut_kain2;uncut_lair_retreat;uncut_lost_music;uncut_monster_clip;uncut_morlock_caves;uncut_morlock_water;uncut_oracle_route;uncut_routes;uncut_smokestack;uncut_spirit_cast;uncut_turel_scene;uncut_turel_water;${room_modules};proto_convert;proto_disc;LOAD3D;RESOLVE" RETAIL)
    set_tests_properties(disc_retail PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)

    # code that runs in play
    game_regression(turel_boss game/turel_boss.c "uncut_turel;MONAPI;MONTABLE;REAVER;MATH3D;STATE;ANIMG2;POOLMMG2" RETAIL
        WRAP MonsterMessage MonsterCollide MonsterQuery MonsterProcess port_psx_rand
            G2EmulationInstanceQueryPassedFrame G2EmulationInstanceSwitchAnimationAlpha
            G2EmulationInstanceSetAnimSpeed G2EmulationInstanceQueryAnimation G2EmulationInstanceQueryFrame)
    game_regression(turel_bolt game/turel_bolt.c "uncut_turel;COLLIDE;PHYSOBS;PHYSICS;REAVER;MATH3D;STATE" RETAIL HASM PARTIAL
        WRAP G2EmulationInstanceQueryPassedFrame G2EmulationInstanceSetAnimation G2EmulationInstanceSetMode)
    game_regression(turel_evade game/turel_evade.c
        "uncut_turel;uncut_turel_route;MONAPI;MONLIB;MONSTER;MATH3D;PHYSICS;STATE;ANIMG2;INSTNCG2;POOLMMG2;QUATVM;TIMERG2;VM" RETAIL
        HASM PARTIAL)
    game_regression(turel_route game/turel_route.c "uncut_turel_route;MATH3D" RETAIL)
    game_regression(spirit_glyph game/spirit_glyph.c
        "uncut_spirit;GLYPH;FX;COLLIDE;MONLIB;MONSTER;HUMAN;SOUL;ANIMG2;ANMG2ILF;MATH3D;STATE;POOLMMG2;aluka"
        WRAP _FX_BuildSplinters MON_MonsterGlow FX_DoInstanceTwoSegmentGlow)
    game_regression(possession game/possession.c "uncut_possession;EVENT;MATH3D;PHYSOBS" RETAIL PARTIAL)
    game_regression(daylight game/daylight.c
        "uncut_daylight;GAMELOOP;STREAM;MONLIB;RAZIEL;RAZLIB;SOUND;AADLIB;SAVEINFO;VM;warpgate_hooks" HASM PARTIAL)
    game_regression(warp_gates game/warp_gates.c "warpgate_hooks;STREAM")
    game_regression(cutscene_skip game/cutscene_skip.c "cutscene_hooks")
    game_regression(debug_menu game/debug_menu.c "DEBUG" PARTIAL)

    game_regression(melchiah native/melchiah.c "skinbos;MONAPI;MATH3D;STATE")
    game_regression(rng native/rng_contract.c "skinbos" SOURCES native/rng_contract_peer.c native/rng_contract_host.c)
    game_regression(arithmetic native/arithmetic.c "SOUL" SOURCES "${LINUX_DIR}/src/startup.c")
    game_regression(audio_sequencer native/audio_arithmetic.c "AADLIB;AADSEQEV;AADSQCMD;AADSFX;AADVOICE;MATH3D"
        SOURCES "${PORT_DIR}/src/spu.c" "${LINUX_DIR}/src/startup.c")
endif()
