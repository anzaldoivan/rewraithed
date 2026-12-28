add_executable(test_memory native/memory.c "${PORT_DIR}/src/native/psx_memory_win32.c" "${LINUX_DIR}/src/startup.c")
target_compile_options(test_memory PRIVATE -UNDEBUG)
target_include_directories(test_memory PRIVATE "${PORT_DIR}/include")
target_link_libraries(test_memory PRIVATE winhttp)
add_test(NAME memory COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_memory>)

add_executable(test_bc7 native/bc7.c "${PORT_DIR}/src/bc7.c")
target_compile_options(test_bc7 PRIVATE -UNDEBUG)
target_include_directories(test_bc7 PRIVATE "${PORT_DIR}/include")
add_test(NAME bc7 COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_bc7>)

add_executable(test_proto_disc native/proto_disc.c "${PORT_DIR}/shared/proto_disc.c" "${PORT_DIR}/shared/proto_areas.c"
    "${PORT_DIR}/shared/proto_convert.c" "${PORT_DIR}/shared/game_folders.c")
target_compile_options(test_proto_disc PRIVATE -UNDEBUG -Wno-format-truncation "SHELL:-include '${LINUX_DIR}/include/port/linux_crt.h'")
target_compile_definitions(test_proto_disc PRIVATE PORT_NATIVE)
target_include_directories(test_proto_disc PRIVATE "${PORT_DIR}/shared" common)
target_link_libraries(test_proto_disc PRIVATE psycross winhttp)
add_test(NAME proto_disc COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_proto_disc>)

add_executable(test_uncut_map_files native/uncut_map_files.c "${PORT_DIR}/src/native/uncut_map_files.c" "${PORT_DIR}/src/native/disc_folder_win32.c"
    "${PORT_DIR}/shared/game_folders.c" "${PORT_DIR}/shared/proto_disc.c")
target_compile_options(test_uncut_map_files PRIVATE -Wno-format-truncation "SHELL:-include '${LINUX_DIR}/include/port/linux_crt.h'")
target_compile_definitions(test_uncut_map_files PRIVATE PORT_NATIVE _GNU_SOURCE PORT_RETAIL=1 VERSION_RETAIL)
target_include_directories(test_uncut_map_files PRIVATE "${PORT_DIR}/src" "${PORT_DIR}/shared" common)
target_link_libraries(test_uncut_map_files PRIVATE psycross winhttp)
add_test(NAME uncut_map_files COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_uncut_map_files>)

include(software.cmake)
set_target_properties(test_software PROPERTIES EXCLUDE_FROM_ALL FALSE)
add_test(NAME software COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:test_software>)

add_test(NAME publish_release COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/ci/publish_release.sh")
add_test(NAME update COMMAND "${CMAKE_BINARY_DIR}/launcher/test_update")
add_test(NAME launcher COMMAND "${CMAKE_BINARY_DIR}/launcher/test_launcher")
set_tests_properties(launcher PROPERTIES TIMEOUT 30 ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;SDL_VIDEODRIVER=dummy;LD_LIBRARY_PATH=${CMAKE_BINARY_DIR}/launcher/test_curl")

# game_regression(<name> <source> "<game modules>" [SOURCES <file>...] [WRAP <function>...] [HASM] [PARTIAL] [RETAIL])
# Recompile the selected modules of each game with a trap on unhandled zero divisors.
# HASM: link the game's assembly and its C versions. PARTIAL: the modules name functions of others, which the test does not call.
# RETAIL: no July test, as -uncut needs the retail game. daylight, warp_gates and room_change have one, as they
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
        # Ubuntu's gcc sets _FORTIFY_SOURCE. The checked functions of <unistd.h> get their names from __asm__, which
        # port/prefix.h removes, so a test that includes this header does not link.
        target_compile_options(${test_target} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_OPTIONS>"
            -UNDEBUG -U_FORTIFY_SOURCE -ffunction-sections -fdata-sections)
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
            target_link_libraries(${test_target} PRIVATE hasm_${variant})
        endif()
        target_link_libraries(${test_target} PRIVATE psycross winhttp)
        add_test(NAME ${name}_${variant} COMMAND ${PORT_TEST_RUNNER} $<TARGET_FILE:${test_target}>)
        set_tests_properties(${name}_${variant} PROPERTIES TIMEOUT 10)
    endforeach()
endfunction()

if(TARGET rewraithed-jly14)
    # the C versions of the game's assembly, for the tests with HASM
    foreach(variant IN ITEMS retail jly14)
        set(game_target rewraithed)
        if(variant STREQUAL "jly14")
            set(game_target rewraithed-jly14)
        endif()
        add_library(hasm_${variant} STATIC "${PORT_DIR}/src/hasm/hasm_math.c" "${PORT_DIR}/src/hasm/hasm_quat.c"
            "${PORT_DIR}/src/hasm/hasm_collide.c" "${PORT_DIR}/src/hasm/hasm_bsp.c" "${PORT_DIR}/src/hasm/hasm_vm.c"
            "${PORT_DIR}/src/hasm/hasm_transform.c" "${PORT_DIR}/src/hasm/hasm_draw_model.c"
            "${PORT_DIR}/src/hasm/hasm_terrain.c" "${PORT_DIR}/src/hasm/hasm_polygon.c"
            "${PORT_DIR}/src/hasm/hasm_split_model.c" common/no_sines.c)
        set_property(TARGET hasm_${variant} PROPERTY C_STANDARD 11)
        target_include_directories(hasm_${variant} PRIVATE "$<TARGET_PROPERTY:${game_target},INCLUDE_DIRECTORIES>")
        target_compile_definitions(hasm_${variant} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_DEFINITIONS>")
        target_compile_options(hasm_${variant} PRIVATE "$<TARGET_PROPERTY:${game_target},COMPILE_OPTIONS>"
            -ffunction-sections -fdata-sections)
    endforeach()

    set_source_files_properties(
        "${LINUX_DIR}/src/psx_rng.c"
        "${LINUX_DIR}/src/startup.c"
        "${PORT_DIR}/shared/game_folders.c"
        "${PORT_DIR}/shared/lost_levels.c"
        "${PORT_DIR}/shared/proto_disc.c"
        "${PORT_DIR}/src/native/disc_folder_win32.c"
        "${PORT_DIR}/src/native/mods_folder_win32.c"
        PROPERTIES COMPILE_DEFINITIONS "PORT_NATIVE;_GNU_SOURCE"
    )
    set_source_files_properties(native/rng_contract_host.c PROPERTIES COMPILE_DEFINITIONS PORT_NATIVE)   # libc's rand
    set_source_files_properties(game/frame_flip.c PROPERTIES COMPILE_DEFINITIONS _GNU_SOURCE)     # a signal's registers
    # these include files of soul-re, which call functions without a prototype
    set_source_files_properties(game/possession_health.c game/reaver_element.c
        PROPERTIES COMPILE_OPTIONS -Wno-implicit-function-declaration)

    # the port's files that make level files
    set(room_modules "uncut_link;uncut_script;uncut_image;lost_levels;game_folders")
    game_regression(kain2_chrono builders/kain2_chrono.c "uncut_kain2;uncut_pillars_story;uncut_script;uncut_image;EVENT;LOAD3D;RESOLVE;SPLINE" RETAIL)
    game_regression(turel_scene builders/turel_scene.c
        "uncut_turel_scene;uncut_turel_water;${room_modules};EVENT;LOAD3D;RESOLVE;SPLINE" RETAIL)
    game_regression(lair_retreat builders/lair_retreat.c
        "uncut_retreat_door;${room_modules};COLLIDE;EVENT;LOAD3D;RESOLVE;SIGNAL;SPLINE" RETAIL PARTIAL)
    game_regression(forges builders/forges.c "uncut_forges;uncut_huba16;${room_modules}" RETAIL)
    # link.c, lair_retreat.c, smokestack.c and oracle_route.c include the file that they test
    game_regression(link builders/link.c "proto_convert;${room_modules}" RETAIL)
    game_regression(smokestack builders/smokestack.c "uncut_morlock_caves;${room_modules}" RETAIL)
    game_regression(lair_light builders/lair_light.c "uncut_lair_light;${room_modules}" RETAIL)
    game_regression(oracle_route builders/oracle_route.c "uncut_morlock_caves;${room_modules}" RETAIL)
    game_regression(morlock_caves builders/morlock_caves.c "uncut_morlock_caves;${room_modules}" RETAIL)
    game_regression(spirit_forge builders/spirit_forge.c "${room_modules}" RETAIL)
    game_regression(sound_forge builders/sound_forge.c "uncut_spirit_forge;${room_modules}" RETAIL)
    game_regression(sound_bell builders/sound_bell.c "uncut_sound_bell;${room_modules}" RETAIL)
    game_regression(stone_forge builders/stone_forge.c "uncut_stone_forge;uncut_spirit_forge;${room_modules}" RETAIL)
    game_regression(sound_way builders/sound_way.c "${room_modules}" RETAIL)
    game_regression(sunlight_way builders/sunlight_way.c "${room_modules}" RETAIL)
    game_regression(force_altar builders/force_altar.c "uncut_pillars_story;${room_modules}" RETAIL)
    game_regression(pillars_way builders/pillars_way.c "${room_modules}" RETAIL)
    game_regression(pillars_story builders/pillars_story.c "uncut_pillars_story;${room_modules};EVENT;LOAD3D;RESOLVE;SIGNAL;SPLINE" RETAIL PARTIAL)
    game_regression(morlock_water builders/morlock_water.c
        "uncut_morlock_water;${room_modules};EVENT;LOAD3D;PIPE3D;RESOLVE;SAVEINFO;SPLINE" RETAIL PARTIAL)
    # undercity.c includes uncut_undercity_rooms.c
    game_regression(undercity builders/undercity.c
        "uncut_undercity;uncut_undercity_water;uncut_routes;${room_modules};proto_convert;CAMERA;COLLIDE;EVENT;INSTANCE;LOAD3D;MATH3D;RESOLVE;SAVEINFO;SIGNAL;SPLINE" RETAIL HASM PARTIAL WRAP lost_levels_sixteen_colours)
    set_tests_properties(undercity_retail PROPERTIES TIMEOUT 30)       # 5 s on a free machine
    game_regression(priestess_story builders/priestess_story.c "uncut_priestess_story;${room_modules};EVENT;LOAD3D;RESOLVE;SPLINE" RETAIL)
    game_regression(priestess_scene builders/priestess_scene.c "uncut_priestess_scene;${room_modules};EVENT;LOAD3D;RESOLVE;VM" RETAIL HASM PARTIAL)
    game_regression(ids builders/ids.c "uncut_ids;uncut_script;uncut_image" RETAIL)
    game_regression(lost_music builders/lost_music.c "uncut_lost_music;uncut_image;LOAD3D;RESOLVE;SOUND;music_change" RETAIL PARTIAL
        WRAP LOAD_DoesFileExist)
    game_regression(spirit_cast_anim builders/spirit_cast_anim.c
        "uncut_spirit_cast;uncut_image;uncut_script;LOAD3D;RESOLVE;ANIMG2;ANMG2ILF;POOLMMG2" RETAIL)
    game_regression(monster_clip builders/monster_clip.c
        "uncut_monster_clip;uncut_spirit_cast;uncut_image;LOAD3D;RESOLVE;MONLIB" RETAIL PARTIAL)

    game_regression(boss_music builders/boss_music.c "uncut_boss_music;AADLIB;AADSEQEV;AADSQCMD" RETAIL PARTIAL)
    game_regression(ramp_clips builders/ramp_clips.c "uncut_ramp_clips;uncut_spirit_cast;uncut_image;LOAD3D;RESOLVE" RETAIL PARTIAL)

    game_regression(reaver_icons builders/reaver_icons.c
        "uncut_reaver_icons;uncut_image;LOAD3D;RESOLVE;VRAM;GLYPH;FX;CAMERA" RETAIL PARTIAL WRAP FX_DrawModel)

    # all builders with the player's own files (REWRAITHED_TEST_FILES), or skipped
    game_regression(disc disc/disc.c
        "uncut_boss_music;uncut_force_altar;uncut_forges;uncut_huba16;uncut_ids;uncut_kain2;uncut_lair_light;uncut_lair_retreat;uncut_lost_music;uncut_monster_clip;uncut_morlock_caves;uncut_morlock_water;uncut_oracle_route;uncut_pillars_story;uncut_pillars_way;uncut_priestess_scene;uncut_priestess_story;uncut_priestess_object;uncut_ramp_clips;uncut_reaver_icons;uncut_retreat_door;uncut_routes;uncut_smokestack;uncut_sound_bell;uncut_sound_forge;uncut_sound_way;uncut_spirit_cast;uncut_spirit_forge;uncut_stone_forge;uncut_sunlight_way;uncut_turel_scene;uncut_turel_water;uncut_undercity;uncut_undercity_rooms;uncut_undercity_water;${room_modules};proto_convert;proto_disc;LOAD3D;RESOLVE;STREAM;warpgate_hooks;world_map;world_map_pictures" RETAIL PARTIAL
        WRAP lost_levels_folder)
    set_tests_properties(disc_retail PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)

    # code that runs in play
    game_regression(turel_boss game/turel_boss.c "uncut_turel;uncut_force;uncut_reaver;MONAPI;MONTABLE;REAVER;MATH3D;STATE;ANIMG2;POOLMMG2" RETAIL
        WRAP MonsterMessage MonsterCollide MonsterQuery MonsterProcess port_psx_rand
            G2EmulationInstanceQueryPassedFrame G2EmulationInstanceSwitchAnimationAlpha
            G2EmulationInstanceSetAnimSpeed G2EmulationInstanceQueryAnimation G2EmulationInstanceQueryFrame)
    game_regression(turel_bolt game/turel_bolt.c "uncut_turel;uncut_force;uncut_reaver;uncut_ramp;COLLIDE;PHYSOBS;PHYSICS;REAVER;MATH3D;STATE" RETAIL HASM PARTIAL
        WRAP G2EmulationInstanceQueryPassedFrame G2EmulationInstanceSetAnimation G2EmulationInstanceSetMode)
    game_regression(force_projectile game/force_projectile.c "uncut_force;uncut_reaver;PHYSOBS;REAVER;EVENT;FX;MATH3D;MONMSG;STATE;roninbss" RETAIL
        PARTIAL)
    game_regression(force_throw game/force_throw.c "uncut_force;PHYSOBS;MONAPI;MONMSG;MONTABLE;MONLIB;MONSTER;PHYSICS;MATH3D;STATE;VM" RETAIL
        HASM PARTIAL WRAP G2EmulationInstancePlayAnimation G2EmulationInstanceSwitchAnimationAlpha G2EmulationInstanceSetAnimSpeed)
    game_regression(turel_evade game/turel_evade.c
        "uncut_turel;uncut_turel_route;MONAPI;MONLIB;MONSTER;MATH3D;PHYSICS;STATE;ANIMG2;INSTNCG2;POOLMMG2;QUATVM;TIMERG2;VM" RETAIL
        HASM PARTIAL)
    game_regression(hunter_flame game/hunter_flame.c "hunter;MATH3D" PARTIAL)
    game_regression(turel_route game/turel_route.c "uncut_turel_route;MATH3D" RETAIL)
    game_regression(spirit_glyph game/spirit_glyph.c
        "uncut_spirit;uncut_imbue;uncut_reaver;uncut_force;GLYPH;FX;COLLIDE;MONLIB;MONSTER;HUMAN;SOUL;ANIMG2;ANMG2ILF;MATH3D;STATE;POOLMMG2;aluka"
        WRAP _FX_BuildSplinters MON_MonsterGlow FX_DoInstanceTwoSegmentGlow)
    game_regression(ramp game/ramp.c "uncut_ramp;PHYSOBS;PHYSICS;COLLIDE;MATH3D;STATE" RETAIL HASM PARTIAL
        WRAP G2EmulationInstancePlayAnimation PHYSICS_CheckLineInWorldMask)
    game_regression(spirit_pickup game/spirit_pickup.c "uncut_spirit;RAZIEL;STATE" RETAIL HASM PARTIAL)
    game_regression(forge_voices game/forge_voices.c "uncut_content" RETAIL PARTIAL)
    game_regression(priestess game/priestess.c "uncut_priestess;uncut_force;HUMAN;MATH3D;MONAPI;MONLIB;MONMSG;MONSTER;MONTABLE;STATE;VM" RETAIL HASM PARTIAL
        WRAP G2EmulationInstanceSwitchAnimationAlpha G2EmulationInstanceSetAnimSpeed G2EmulationInstancePlayAnimation
            G2EmulationInstanceQueryPassedFrame)
    game_regression(possession game/possession.c "uncut_possession;uncut_possession_bolt;uncut_force;uncut_ramp;EVENT;MATH3D;PHYSOBS;VM" RETAIL HASM PARTIAL)
    game_regression(possession_health game/possession_health.c "uncut_possession_bolt" RETAIL PARTIAL)
    game_regression(daylight game/daylight.c
        "uncut_daylight;GAMELOOP;STREAM;MONLIB;RAZIEL;RAZLIB;SOUND;AADLIB;music_change;SAVEINFO;VM;warpgate_hooks" HASM PARTIAL)
    game_regression(warp_gates game/warp_gates.c "warpgate_hooks;STREAM" PARTIAL)
    game_regression(reaver game/reaver.c "REAVER;FX" HASM PARTIAL)
    game_regression(reaver_hold game/reaver_hold.c "" PARTIAL)     # includes ATTACK.c
    game_regression(reaver_element game/reaver_element.c "uncut_content;uncut_imbue;uncut_reaver;uncut_spirit;STATE;MATH3D" RETAIL PARTIAL      # includes RAZIEL.c
        WRAP StateSwitchStateData)
    game_regression(reaver_hits game/reaver_hits.c "uncut_imbue;uncut_reaver;uncut_spirit;uncut_force;REAVER;MONMSG;MONSTER;MONLIB;STATE;aluka" PARTIAL
        WRAP MonsterMessage MON_PlayAnim MON_AnimPlaying MON_SetUpKnockBack)
    game_regression(imbue_ray game/imbue_ray.c "uncut_imbue" RETAIL)
    game_regression(path_camera game/path_camera.c "CAMERA;SPLINE;MATH3D;VM" HASM PARTIAL)
    game_regression(room_change game/room_change.c "load_hooks;GAMELOOP;STRMLOAD" PARTIAL WRAP SDL_GetTicks)
    game_regression(saved_room game/saved_room.c "canyon_doors;uncut_imbue;INSTANCE;SCRIPT;SPLINE;SAVEINFO;MATH3D" HASM PARTIAL)
    game_regression(save_menu game/save_menu.c "memcard;uncut_saves;mcardx;mcardx_table;mcardx_data;game_data;MEMCARD;MENU;SAVEINFO" PARTIAL)
    game_regression(lost_rooms game/lost_rooms.c "mod_files;lost_levels;mods_folder_win32;disc_folder_win32;LOAD3D" PARTIAL
        WRAP CdSearchFile lost_levels_ready LOAD_InitCdLoader_psx LOAD_GetBigFileEntryByHash_psx)
    game_regression(speech_volume game/speech_volume.c "MENUDEFS;SOUND;VOICEXA" SOURCES "${PORT_DIR}/src/spu.c")
    foreach(variant IN ITEMS retail jly14)
        # no fault: with -fsanitize, GCC does not see that putCdCommand gets at most the 4 bytes of its room
        target_compile_options(test_speech_volume_${variant} PRIVATE -Wno-stringop-overflow)
    endforeach()
    game_regression(world_map game/world_map.c "world_map;world_map_pictures;qol;LOAD3D;SAVEINFO;EVENT;MENU;MENUDEFS;MENUUTIL;FONT" PARTIAL
        WRAP menu_print port_world_map_read_pictures)
    game_regression(world_map_pictures game/world_map_pictures.c "world_map_pictures;bc7" RETAIL)
    game_regression(music_change game/music_change.c "music_change;SOUND;AADLIB;AADSEQEV;AADSQCMD;RAZIEL" PARTIAL)
    game_regression(frame_flip game/frame_flip.c "GAMELOOP;MAIN;hasm_system" PARTIAL WRAP PutDispEnv DrawSync)
    game_regression(cutscene_skip game/cutscene_skip.c "cutscene_hooks")
    game_regression(achievements game/achievements.c "achievements;cutscene_hooks;GAMELOOP;STREAM" RETAIL PARTIAL
        WRAP SDL_GetTicks GAMELOOP_DisplayFrame_psx PreloadAllConnectedUnits STREAM_LoadMainVram)
    target_link_libraries(test_achievements_retail PRIVATE rcheevos)
    game_regression(debug_menu game/debug_menu.c "DEBUG" PARTIAL)

    game_regression(melchiah native/melchiah.c "skinbos;MONAPI;MATH3D;STATE")
    game_regression(rng native/rng_contract.c "skinbos" SOURCES native/rng_contract_peer.c native/rng_contract_host.c)
    game_regression(psyq_extra native/psyq_extra.c "psyq_extra")
    game_regression(hasm native/hasm.c "VM;MATH3D" HASM PARTIAL)
    foreach(variant IN ITEMS retail jly14)
        target_link_libraries(test_hasm_${variant} PRIVATE rewraithed_hasm_reference)
        set_tests_properties(hasm_${variant} PROPERTIES TIMEOUT 120)     # millions of comparisons, slow in Debug
    endforeach()
    game_regression(arithmetic native/arithmetic.c "SOUL" SOURCES "${LINUX_DIR}/src/startup.c")
    game_regression(audio_sequencer native/audio_arithmetic.c "AADLIB;AADSEQEV;AADSQCMD;AADSFX;AADVOICE;MATH3D"
        SOURCES "${PORT_DIR}/src/spu.c" "${LINUX_DIR}/src/startup.c")

    # C++, with PsyCross's headers. They conflict with the game's
    add_library(pgxp_test OBJECT native/pgxp.cpp)
    target_compile_options(pgxp_test PRIVATE -UNDEBUG)
    target_include_directories(pgxp_test PRIVATE "${PORT_DIR}/include")
    target_link_libraries(pgxp_test PRIVATE psycross)
    game_regression(pgxp native/pgxp_clip.c "DRAW" SOURCES $<TARGET_OBJECTS:pgxp_test> HASM PARTIAL)
endif()
