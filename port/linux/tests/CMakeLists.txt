add_executable(test_memory native/memory.c "${PORT_DIR}/src/native/psx_memory_win32.c" "${LINUX_DIR}/src/startup.c")
target_compile_options(test_memory PRIVATE -UNDEBUG)
target_include_directories(test_memory PRIVATE "${PORT_DIR}/include")
target_link_libraries(test_memory PRIVATE winhttp)
add_test(NAME memory COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_memory>)

add_executable(test_proto_disc "${PORT_DIR}/tests/proto_disc/proto_disc.c" "${PORT_DIR}/shared/proto_disc.c")
target_compile_options(test_proto_disc PRIVATE -UNDEBUG "SHELL:-include '${LINUX_DIR}/include/port/linux_crt.h'")
target_compile_definitions(test_proto_disc PRIVATE PORT_NATIVE)
target_include_directories(test_proto_disc PRIVATE "${PORT_DIR}/shared")
target_link_libraries(test_proto_disc PRIVATE psycross winhttp)
add_test(NAME proto_disc COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_proto_disc>)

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
        "${PORT_DIR}/shared/lost_levels.c"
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
            "${PORT_DIR}/tests/glyphs/spirit_glyph.c" "uncut_spirit;GLYPH;FX;COLLIDE;MONLIB;MONSTER;HUMAN;SOUL;ANIMG2;ANMG2ILF;MATH3D;STATE;POOLMMG2;aluka")
        target_link_options(test_spirit_glyph_${variant} PRIVATE -Wl,--wrap=_FX_BuildSplinters
            -Wl,--wrap=MON_MonsterGlow -Wl,--wrap=FX_DoInstanceTwoSegmentGlow)
        game_regression(spirit_cast_anim_${variant} ${game_target}
            "${PORT_DIR}/tests/glyphs/spirit_cast_anim.c" "uncut_spirit_cast;uncut_forges;uncut_script;LOAD3D;RESOLVE;ANIMG2;ANMG2ILF;POOLMMG2")
        target_include_directories(test_spirit_cast_anim_${variant} PRIVATE "${PORT_DIR}/src")
        game_regression(kain2_chrono_${variant} ${game_target}
            "${PORT_DIR}/tests/kain2/kain2_chrono.c" "uncut_kain2;uncut_script;uncut_forges;EVENT;LOAD3D;RESOLVE;SPLINE")
        target_include_directories(test_kain2_chrono_${variant} PRIVATE "${PORT_DIR}/src")
        game_regression(turel_scene_${variant} ${game_target}
            "${PORT_DIR}/tests/turel/turel_scene.c" "uncut_turel_scene;uncut_turel_water;uncut_link;lost_levels;uncut_script;uncut_forges;EVENT;LOAD3D;RESOLVE;SPLINE")
        target_include_directories(test_turel_scene_${variant} PRIVATE "${PORT_DIR}/src")
        game_regression(turel_route_${variant} ${game_target}
            "${PORT_DIR}/tests/turel/turel_route.c" "uncut_turel_route;MATH3D")
        game_regression(turel_boss_${variant} ${game_target}
            "${PORT_DIR}/tests/turel/turel_boss.c" "uncut_turel;MONAPI;MONTABLE;REAVER;MATH3D;STATE;ANIMG2;POOLMMG2")
        target_link_options(test_turel_boss_${variant} PRIVATE -Wl,--wrap=MonsterMessage
            -Wl,--wrap=MonsterCollide -Wl,--wrap=MonsterQuery -Wl,--wrap=G2EmulationInstanceQueryPassedFrame
            -Wl,--wrap=G2EmulationInstanceSwitchAnimationAlpha -Wl,--wrap=G2EmulationInstanceSetAnimSpeed
            -Wl,--wrap=G2EmulationInstanceQueryAnimation -Wl,--wrap=G2EmulationInstanceQueryFrame
            -Wl,--wrap=MonsterProcess -Wl,--wrap=port_psx_rand)
        game_regression(turel_evade_${variant} ${game_target}
            "${PORT_DIR}/tests/turel/turel_evade.c" "uncut_turel;uncut_turel_route;MONAPI;MONLIB;MONSTER;MATH3D;PHYSICS;STATE;ANIMG2;INSTNCG2;POOLMMG2;QUATVM;TIMERG2;VM")
        # the shared combat names the game's other states, which this test never runs
        target_link_options(test_turel_evade_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all)
        target_link_libraries(test_turel_evade_${variant} PRIVATE rewraithed_hasm)
        game_regression(turel_bolt_${variant} ${game_target}
            "${PORT_DIR}/tests/turel/turel_bolt.c" "uncut_turel;COLLIDE;PHYSOBS;PHYSICS;REAVER;MATH3D;STATE")
        # the collision and the objects name functions of other modules, which the test does not call
        target_link_options(test_turel_bolt_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all
            -Wl,--wrap=G2EmulationInstanceQueryPassedFrame -Wl,--wrap=G2EmulationInstanceSetAnimation
            -Wl,--wrap=G2EmulationInstanceSetMode)
        target_link_libraries(test_turel_bolt_${variant} PRIVATE rewraithed_hasm)
        game_regression(lair_retreat_${variant} ${game_target}
            "${PORT_DIR}/tests/lair_retreat/lair_retreat.c"
            "uncut_lair_retreat;uncut_link;uncut_script;uncut_forges;lost_levels;COLLIDE;EVENT;LOAD3D;RESOLVE;SIGNAL;SPLINE")
        target_include_directories(test_lair_retreat_${variant} PRIVATE "${PORT_DIR}/src")
        # the modules name functions of others, which the test does not call
        target_link_options(test_lair_retreat_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all)
        game_regression(possession_${variant} ${game_target}
            "${PORT_DIR}/tests/possession/possession.c" "uncut_possession;EVENT;MATH3D;PHYSOBS")
        # the modules name functions of others, which the test does not call
        target_link_options(test_possession_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all)
        game_regression(monster_clip_${variant} ${game_target}
            "${PORT_DIR}/tests/monster_clip/monster_clip.c" "uncut_monster_clip;uncut_spirit_cast;uncut_forges;LOAD3D;RESOLVE;MONLIB")
        target_include_directories(test_monster_clip_${variant} PRIVATE "${PORT_DIR}/src")
        # the modules name functions of others, which the test does not call
        target_link_options(test_monster_clip_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all)
        # link.c, smokestack.c and oracle_route.c include the file that they test
        foreach(route "link|proto_convert" "morlock_caves|uncut_morlock_caves" "smokestack|uncut_morlock_caves" "oracle_route|uncut_morlock_caves"
                "morlock_water|uncut_morlock_water|EVENT|LOAD3D|PIPE3D|RESOLVE|SAVEINFO|SPLINE")
            string(REPLACE "|" ";" route "${route}")
            list(POP_FRONT route name)
            game_regression(${name}_${variant} ${game_target}
                "${PORT_DIR}/tests/${name}/${name}.c" "${route};uncut_link;uncut_script;uncut_forges;lost_levels")
            target_include_directories(test_${name}_${variant} PRIVATE "${PORT_DIR}/src")
            # the modules name functions of others, which the test does not call
            target_link_options(test_${name}_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all)
        endforeach()
        game_regression(lost_music_${variant} ${game_target}
            "${PORT_DIR}/tests/lost_music/lost_music.c" "uncut_lost_music;uncut_forges;LOAD3D;RESOLVE;SOUND")
        target_include_directories(test_lost_music_${variant} PRIVATE "${PORT_DIR}/src")
        # SOUND.c names functions of other modules, which the test does not call
        target_link_options(test_lost_music_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all
            -Wl,--wrap=LOAD_DoesFileExist)
        game_regression(daylight_${variant} ${game_target}
            "${PORT_DIR}/tests/daylight/daylight.c" "uncut_daylight;GAMELOOP;STREAM;MONLIB;RAZIEL;RAZLIB;SOUND;AADLIB;SAVEINFO;VM;warpgate_hooks")
        # the modules name functions of others, which the test does not call
        target_link_options(test_daylight_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all)
        target_link_libraries(test_daylight_${variant} PRIVATE rewraithed_hasm)
        game_regression(warp_gates_${variant} ${game_target}
            "${PORT_DIR}/tests/warpgates/warp_gates.c" "warpgate_hooks;STREAM")
        game_regression(cutscene_skip_${variant} ${game_target}
            "${PORT_DIR}/tests/cutscene_skip/cutscene_skip.c" "cutscene_hooks")
        game_regression(debug_menu_${variant} ${game_target}
            "${PORT_DIR}/tests/debug_menu/debug_menu.c" "DEBUG")
        # the menus name functions of other modules, which the test does not call
        target_link_options(test_debug_menu_${variant} PRIVATE -Wl,--unresolved-symbols=ignore-all)
        game_regression(arithmetic_${variant} ${game_target} native/arithmetic.c "SOUL"
            "${LINUX_DIR}/src/startup.c")
        game_regression(audio_sequencer_${variant} ${game_target} native/audio_arithmetic.c
            "AADLIB;AADSEQEV;AADSQCMD;AADSFX;AADVOICE;MATH3D" "${PORT_DIR}/src/spu.c"
            "${LINUX_DIR}/src/startup.c")
    endforeach()
endif()
