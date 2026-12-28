# Source fixups: literal text replacements applied to copies of soul-re files
# at configure time (soul-re itself is never modified).
#
# Only for these cases:
#   - constructs the PC compiler cannot accept at all (GNU C extensions);
#   - hard-coded PSX memory-map constants inside functions that cannot be
#     replaced through overrides.txt (their file-static state is not
#     reachable from port/src);
#   - reads through NULL that are harmless on PSX (address 0 is RAM holding
#     zeros) but fault on PC;
#   - one-line hooks for the PC options of the launcher (FPS limit, preload,
#     renderer settings), each calling into port/src or port/psycross.
# Compiler fixups are candidates for matching-neutral upstream changes in
# soul-re; once upstream no longer contains FIND, configure warns and the
# entry can be deleted.
#
#   game_fixup(<file under soul-re/src>  FIND <text>  REPLACE <text>)

# GNU C: arithmetic on void* (byte offset).
game_fixup(Game/PHYSOBS.c
    FIND    "(BreakOffData *)(instance->extraData + 4)"
    REPLACE "(BreakOffData *)((char *)instance->extraData + 4)")

game_fixup(Game/PSX/MAIN.c
    FIND    "gameTrackerX.reqDisp = gameTrackerX.disp + ("
    REPLACE "gameTrackerX.reqDisp = (char *)gameTrackerX.disp + (")

# GNU C / C23: case label at the end of a compound statement.
game_fixup(Game/PSX/MAIN.c
    FIND    "            case 5:\n            }"
    REPLACE "            case 5:\n                break;\n            }")

# Memory map: the heap runs from overlayAddress to the end of the 2 MB of PSX
# RAM. On PC overlayAddress points at a static buffer (port/src/memory.c).
game_fixup(Game/MEMPACK.c
    FIND    "newMemTracker.totalMemory = (0x80000000 + (0x200000 - (0x100000 / 256))) - (intptr_t)overlayAddress;"
    REPLACE "newMemTracker.totalMemory = port_heap_size;")

# FPS limit (launcher setting): other than at the PSX's 30, the measured
# frame time may go under 33 ms, a plane shift keeps the measured time
# too, and the two-vblank display wait gives way to port_frame_limit().
# During gameplay frameRate24fps is set and 9 ms are taken off every frame
# time, so that at 30 FPS frames of up to 42 ms (24 FPS) still count as
# 33 ms. At 60 FPS that took 9 of every 16.7 ms and the game ran at under
# half speed; the 9 ms only apply at 30 FPS.
game_fixup(Game/GAMELOOP.c
    FIND    "            if ((gameTrackerX.frameRateLock == 1) && (gameTrackerX.frameRate24fps != 0))"
    REPLACE "            if ((gameTrackerX.frameRateLock == 1) && (gameTrackerX.frameRate24fps != 0) && port_fps_locked())")

game_fixup(Game/GAMELOOP.c
    FIND    "            if ((last < (unsigned int)lockRate) || (gameTrackerX.gameData.asmData.MorphTime != 1000))"
    REPLACE "            if ((last < port_min_frame_ms(lockRate)) || ((gameTrackerX.gameData.asmData.MorphTime != 1000) && port_fps_locked()))")

game_fixup(Game/GAMELOOP.c
    FIND    "    if (gameTracker->vblFrames <= (unsigned long)gameTracker->frameRateLock)\n    {\n        while (CheckVolatile(gameTracker->reqDisp) != 0)"
    REPLACE "    port_frame_limit();\n\n    if (port_fps_locked() && !port_vsync_paced() && (gameTracker->vblFrames <= (unsigned long)gameTracker->frameRateLock))\n    {\n        while (CheckVolatile(gameTracker->reqDisp) != 0)")

# NULL read: GAMELOOP_GetMainRenderUnit found no loaded unit for the
# camera (a cinematic's spline outside every unit) or for the focus, and
# the frame read its level (pulling huba10's lever toward huba12, -uncut).
# The frame takes Raziel's unit, else any loaded one, and the log says
# what was missing (port_main_render_unit, port/src/cutscene_hooks.c).
game_fixup(Game/GAMELOOP.c
    FIND    "        mainStreamUnit = GAMELOOP_GetMainRenderUnit();\n"
    REPLACE "        mainStreamUnit = GAMELOOP_GetMainRenderUnit();\n\n        if (mainStreamUnit == NULL)\n        {\n            extern StreamUnit *port_main_render_unit(void);\n\n            mainStreamUnit = port_main_render_unit();\n        }\n")

# The mist and the sky of a level that has them, the sky over the fill with the fog's colour.
game_fixup(Game/GAMELOOP.c
    FIND    "        blkfill = (BLK_FILL *)gameTrackerX.primPool->nextPrim;\n\n        *blkfill = clearRect"
    REPLACE "        {\n            extern void port_mist_draw(unsigned long **table);\n            extern void port_sky_draw(unsigned long **table);\n\n            port_mist_draw(drawot);\n            port_sky_draw(drawot);\n        }\n\n        blkfill = (BLK_FILL *)gameTrackerX.primPool->nextPrim;\n\n        *blkfill = clearRect")

# In a level with a sky (port/src/skybox.c), a doorway shows it too, not the fog's colour.
game_fixup(Game/STREAM.c
    FIND    "    (void)primPool;\n\n    polyg4 = (POLY_G4 *)gameTrackerX.primPool->nextPrim;\n"
    REPLACE "    (void)primPool;\n\n    {\n        extern int port_sky_here(void);\n\n        if (port_sky_here())\n        {\n            return;\n        }\n    }\n\n    polyg4 = (POLY_G4 *)gameTrackerX.primPool->nextPrim;\n")

# Preload Chunks (launcher setting): the units next to the one entered are
# loaded right away instead of in the background.
game_fixup(Game/STREAM.c
    FIND    "                STREAM_LoadLevel(text, stream, 1);\n            }\n        }\n    }\n}\n"
    REPLACE "                STREAM_LoadLevel(text, stream, 1);\n            }\n        }\n    }\n\n    port_preload_wait();\n}\n")

# At a room change the texture block of the new room comes first, also when the
# room itself is loaded already. port_block_first and port_block_wait
# (port/src/load_hooks.c) do this only with -uncut or with earlier areas. The
# wait reads the queue, so its head is not static. It comes after the game drops
# the rooms that it does not need. One that the drive still reads must not come
# in.
game_fixup(Game/GAMELOOP.c
    FIND    "        STREAM_DumpLoadingObjects();\n\n        STREAM_LoadMainVram(gameTracker, baseAreaName, streamUnit);\n"
    REPLACE "        STREAM_DumpLoadingObjects();\n\n        port_block_first();\n\n        STREAM_LoadMainVram(gameTracker, baseAreaName, streamUnit);\n\n        STREAM_NextLoadAsNormal();\n")
game_fixup(Game/GAMELOOP.c
    FIND    "    PreloadAllConnectedUnits(streamUnit, &offset);\n"
    REPLACE "    PreloadAllConnectedUnits(streamUnit, &offset);\n\n    port_block_wait();\n")
game_fixup(Game/STRMLOAD.c
    FIND    "static LoadQueueEntry *loadHead;\n"
    REPLACE "LoadQueueEntry *loadHead;\n")

# NULL read: blinking menu items (flashStart) pass NULL text on "off" frames.
game_fixup(Game/MENU/MENU.c
    FIND    "    texLen = strlen(text);"
    REPLACE "    if (text == NULL) text = \"\";\n\n    texLen = strlen(text);")

# NULL read: Zephon's back half picks its autoface point from its segment
# matrices already in its init, before the instance has any.
game_fixup(Overlays/walbosb/walbosb.c
    FIND    "                    MON_SphereWorldPos(&instance->matrix[hPrim->segment], hSphere, &pos);"
    REPLACE "                    if (instance->matrix == NULL) break;\n\n                    MON_SphereWorldPos(&instance->matrix[hPrim->segment], hSphere, &pos);")

# NULL read: Rahab's damage effect copies the hit location before checking
# that there is a hit.
game_fixup(Overlays/alukabss/alukabss.c
    FIND    "    localloc = data->location;\n"
    REPLACE "    if (data != NULL)\n    {\n        localloc = data->location;\n    }\n")

# NULL read: a monster that dies without a hit message (seen while Raziel
# swims in city19) is knocked back with no hit data; on PSX that reads
# zeros, i.e. no knockback.
game_fixup(Game/MONSTER/MONLIB.c
    FIND    "    d = data->knockBackDistance;\n    t = data->knockBackDuration;\n"
    REPLACE "    d = (data != NULL) ? data->knockBackDistance : 0;\n    t = (data != NULL) ? data->knockBackDuration : 0;\n")

# NULL read: Kain, removed with pillars1 when Raziel leaves it, drops what he
# holds, and the dropped object, never drawn, has no segment matrices yet;
# on PSX the reads hit low RAM and the realignment does nothing.
game_fixup(Game/PHYSOBS.c
    FIND    "    model = instance->object->modelList[instance->currentModel];\n\n    startFlg = 0;\n"
    REPLACE "    model = instance->object->modelList[instance->currentModel];\n\n    if (instance->matrix == NULL)\n    {\n        return 0;\n    }\n\n    startFlg = 0;\n")

# 60 FPS: a scripted walk (StateHandlerMoveToPosition) ends once Raziel is
# closer to his mark than twice his step for the frame. At 60 FPS the step
# is half as long, so the mark has to be reached twice as closely, and when
# it lies a little off his line (train3's glide lesson) he could not get
# there: steering by a fixed fraction each frame, he circled it, the walk
# never ended and the scene played on with him turning in place. The test
# uses a 30 FPS step (timeMult is the frame's length, 4096 at 30 FPS), so
# the walk ends where it does on PSX.
game_fixup(Game/RAZIEL/PUPPET.c
    FIND    "        motion = razApplyMotion(In, CurrentSection) * 2;\n"
    REPLACE "        motion = razApplyMotion(In, CurrentSection) * 2;\n\n        {\n            extern int port_fps_locked(void);\n\n            if (!port_fps_locked() && (gameTrackerX.timeMult > 0) && (gameTrackerX.timeMult < 4096))\n            {\n                motion = (motion * 4096) / gameTrackerX.timeMult;\n            }\n        }\n")

# The opening to the next area is filled with a fog colour (GetFogColor) between
# this area's and the next one's. The background is this area's rounded to the
# middle of a 5-bit step, except at dawn and dusk and while shifting realms,
# and GetFogColor has it before the rounding: a shape up to 4 shades off the
# background, that came and went where the game starts rounding the result
# (out5). The PSX's screen shows no difference. Rounded first
# (port/src/fog_color.c), it starts from the background's own colour.
game_fixup(Game/GAMELOOP.c
    FIND    "            depthQBackColor = (depthQBackColor & 0xFFF8F8F8) | 0x40404;\n"
    REPLACE "            depthQBackColor = (depthQBackColor & 0xFFF8F8F8) | 0x40404;\n\n            {\n                extern int port_fog_rounded;\n\n                port_fog_rounded = 1;\n            }\n")

game_fixup(Game/GAMELOOP.c
    FIND    "    depthQBackColor = currentUnit->FogColor;\n\n    {\n        int tod;\n"
    REPLACE "    depthQBackColor = currentUnit->FogColor;\n\n    {\n        extern int port_fog_rounded;\n\n        port_fog_rounded = 0;\n    }\n\n    {\n        int tod;\n")

game_fixup(Game/STREAM.c
    FIND    "    gte_ldv3(&portal->t1[0], &portal->t1[1], &portal->t1[2]);\n"
    REPLACE "    {\n        extern long port_fog_round(long color);\n        extern int port_fog_rounded;\n\n        MainColor = port_fog_round(MainColor);\n        LevelColor = port_fog_round(LevelColor);\n\n        if (!port_fog_rounded && (MainColor == LevelColor))\n        {\n            return LevelColor & 0xFFFFFF;\n        }\n    }\n\n    gte_ldv3(&portal->t1[0], &portal->t1[1], &portal->t1[2]);\n")

# With the fog's colour under 5 on every channel the game draws no fog
# (CheckForNoBlend): the terrain only darkens, to black. The background was
# 4,4,4 after the rounding, so distant walls and openings showed as darker
# shapes (city11). It is black there, as on the PSX's screen.
game_fixup(Game/GAMELOOP.c
    FIND    "    depthQFogStart = level->fogNear;\n    depthQFogFar = level->fogFar;\n\n    if (CheckForNoBlend("
    REPLACE "    {\n        extern long port_fog_round(long color);\n\n        depthQBackColor = port_fog_round(depthQBackColor);\n    }\n\n    depthQFogStart = level->fogNear;\n    depthQFogFar = level->fogFar;\n\n    if (CheckForNoBlend(")

# GetFogColor rounds its result too, always: while the background is not
# rounded, the opening jumped from step to step on its own (out4's square
# flashing during a shift of realms).
game_fixup(Game/STREAM.c
    FIND    "    if (interp >= 4091)\n    {\n        Color &= 0xFFF8F8F8;\n"
    REPLACE "    extern int port_fog_rounded;\n\n    if ((interp >= 4091) && port_fog_rounded)\n    {\n        Color &= 0xFFF8F8F8;\n")

# Polygons without a texture are drawn with a white one, through the table that
# makes 5-bit colours 8-bit (31 is 248): all of them came out 3% darker than
# their colour. The fog over the opening to the next area, and over distant
# walls, stood out from the background, which is cleared to the colour itself
# (out4's square). The vertices' "color multiplier" is 1 for these, 2 for
# textured ones.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\"\t\tv_color.xyz *= a_texcoord.z;\\n\"\\\n"
    REPLACE "\t\"\t\tv_color.xyz *= (a_texcoord.z < 1.5) ? 255.0 / 248.0 : a_texcoord.z;\\n\"\\\n")

# Every shader's colour lookup table (s_rgLut) is set to texture unit 0 when
# it is made, and to unit 1, where the table is, only when GR_SetTexture binds
# a new texture with that shader in use. The 4-bit one is usually in use then;
# the 8-bit one is switched to with the VRAM texture already bound, so it kept
# unit 0 and looked its colours up in VRAM: 8-bit textures came out as
# garbage (the Lost Levels' cobbles, orange and black). Unit 1 from the start.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\tglUniform1iv(glGetUniformLocation(program, \"s_rgLut\"), 1, &sampler);\n"
    REPLACE "\t{\n\t\tGLint lutUnit = 1;\n\t\tglUniform1iv(glGetUniformLocation(program, \"s_rgLut\"), 1, &lutUnit);\n\t}\n")

# Dangling pointer: Raziel's save data (abilities, plane, health, mana) is
# filled in a local of RazielQuery and handed back by address, read by the
# saver after the function returns. On PSX that stack area is still intact
# when it is copied; on PC an optimised build reuses it, and saves get
# garbage (the Reaver, a mana max of 44476, no shifting back).
game_fixup(Game/RAZIEL/RAZIEL-JLY14.c
    FIND    "    unsigned long ability;\n    PlayerSaveData data;\n"
    REPLACE "    unsigned long ability;\n    static PlayerSaveData data;\n")

# NULL read: a monster first sensing an ally instance that has no extra
# data (seen on the water path between city19 and city9); on PSX the flag
# test reads zero there.
game_fixup(Game/MONSTER/MONSENSE-JLY14.c
    FIND    "            if (((Object *)sensed->extraData)->oflags & 0x100000)"
    REPLACE "            if ((sensed->extraData != NULL) && (((Object *)sensed->extraData)->oflags & 0x100000))")
if(GAME_VERSION STREQUAL "RETAIL")
    game_fixup(Game/MONSTER/MONSENSE.c
        FIND    "            if ((whatAmI & 0xA) && (((Object *)sensed->extraData)->oflags & 0x100000))"
        REPLACE "            if ((whatAmI & 0xA) && (sensed->extraData != NULL) && (((Object *)sensed->extraData)->oflags & 0x100000))")
endif()

# NULL read: with the autoface camera (R1) on, a portal whose unit is not
# loaded has no toStreamUnit (seen among Dumahim); on PSX the unit ID read
# there does not match, so nothing is drawn through it.
game_fixup(Game/GAMELOOP.c
    FIND    "                    streamID = streamPortal2->toStreamUnit->StreamUnitID;\n"
    REPLACE "                    if (streamPortal2->toStreamUnit == NULL)\n                    {\n                        continue;\n                    }\n\n                    streamID = streamPortal2->toStreamUnit->StreamUnitID;\n")

# NULL read: a monster heading back to its post or last valid position
# (e.g. after being thrown into water by the Force Glyph) has no target,
# but the pursue code still reads its distance; on PSX that reads zero.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "        if (target->distance < (range + MON_GetAnim(instance, mv->subAttr->animList, 2)->distance)) "
    REPLACE "        if (((target != NULL) ? target->distance : 0) < (range + MON_GetAnim(instance, mv->subAttr->animList, 2)->distance)) ")

# Nor has it to have an enemy, as when it lost sight of the last one.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "            if (mv->enemy->distance < mv->subAttr->combatAttributes->combatRange)\n"
    REPLACE "            if ((mv->enemy != NULL) && (mv->enemy->distance < mv->subAttr->combatAttributes->combatRange))\n")
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "            if (mv->subAttr->combatAttributes->combatRange < mv->enemy->distance)\n"
    REPLACE "            if ((mv->enemy == NULL) || (mv->subAttr->combatAttributes->combatRange < mv->enemy->distance))\n")

# Spectral death effect: the displayed page is copied and drawn over itself
# while the underworld loads. The port puts the frame being shown into VRAM
# first and keeps it in the window between steps (port/src/gpu_hooks.c).
game_fixup(Game/UNDRWRLD.c
    FIND    "    rect.h = 240;\n\n    MoveImage(&rect, 0, (UNDRWRLD_GetDispPage() ^ 1) << 8);"
    REPLACE "    rect.h = 240;\n\n    port_store_shown_frame(rect.x, rect.y, rect.w, rect.h);\n    port_draw_over_shown(1);\n\n    MoveImage(&rect, 0, (UNDRWRLD_GetDispPage() ^ 1) << 8);")

# The effect runs only while the underworld loads, which takes far less
# time than from the PSX's CD: it keeps going for a minimum time.
game_fixup(Game/UNDRWRLD.c
    FIND    "    streamUnit = STREAM_LoadLevel(baseAreaName, NULL, 0);\n\n    while (STREAM_PollLoadQueue() != 0)\n    {\n        UW_time = UNDERWORLD_RotateScreenStep(UW_time);\n    }\n"
    REPLACE "    streamUnit = STREAM_LoadLevel(baseAreaName, NULL, 0);\n\n    while ((STREAM_PollLoadQueue() != 0) || port_draw_over_shown_hold())\n    {\n        UW_time = UNDERWORLD_RotateScreenStep(UW_time);\n    }\n")

game_fixup(Game/UNDRWRLD.c
    FIND    "    UNDERWORLD_LoadLevel(\"under1\", &gameTrackerX);\n"
    REPLACE "    UNDERWORLD_LoadLevel(\"under1\", &gameTrackerX);\n\n    port_draw_over_shown(0);\n")

# Interrupt handlers run on the port's vblank thread, at the same time as
# the game, while on PSX they interrupt it. The game clears drawTimerReturn
# outside critical sections, so the handler could see a pointer set and then
# use it after the game cleared it (seen in a cathy area). It reads it once.
game_fixup(Game/PSX/MAIN.c
    FIND    "    if (gameTrackerX.drawTimerReturn != NULL)\n    {\n        *gameTrackerX.drawTimerReturn = TIMER_TimeDiff(gameTrackerX.usecsStartDraw);\n"
    REPLACE "    long *drawTimerReturn = gameTrackerX.drawTimerReturn;\n\n    if (drawTimerReturn != NULL)\n    {\n        *drawTimerReturn = TIMER_TimeDiff(gameTrackerX.usecsStartDraw);\n")

# When a frame is late, the game and the vblank handler can both show it. The
# game crashed if the handler was first, and a frame shown two times can be
# off-screen. The one that takes reqDisp shows it.
game_fixup(Game/PSX/MAIN.c
    FIND    "    if ((gameTrackerX.reqDisp != NULL) && (gameTrackerX.vblFrames > (unsigned long)gameTrackerX.frameRateLock))\n    {\n        PutDispEnv(gameTrackerX.reqDisp);\n\n        gameTrackerX.reqDisp = NULL;\n\n        gameTrackerX.vblFrames = 0;\n    }\n"
    REPLACE "    if (gameTrackerX.vblFrames > (unsigned long)gameTrackerX.frameRateLock)\n    {\n        extern void *SDL_AtomicSetPtr(void **a, void *v);\n        void *reqDisp = SDL_AtomicSetPtr(&gameTrackerX.reqDisp, NULL);\n\n        if (reqDisp != NULL)\n        {\n            PutDispEnv(reqDisp);\n\n            gameTrackerX.vblFrames = 0;\n        }\n    }\n")

game_fixup(Game/GAMELOOP.c
    FIND    "    else if (gameTracker->reqDisp != NULL)\n    {\n        PutDispEnv(gameTracker->reqDisp);\n\n        gameTracker->reqDisp = NULL;\n\n        gameTracker->vblFrames = 0;\n    }\n"
    REPLACE "    else\n    {\n        extern void *SDL_AtomicSetPtr(void **a, void *v);\n        void *reqDisp = SDL_AtomicSetPtr(&gameTracker->reqDisp, NULL);\n\n        if (reqDisp != NULL)\n        {\n            PutDispEnv(reqDisp);\n\n            gameTracker->vblFrames = 0;\n        }\n    }\n")

# Glyph menu: glyphs on the left half of the ring were sized from an
# uninitialised local; the original loads 4096 in both branches (on PC the
# stack garbage made them too small, e.g. the Force glyph).
game_fixup(Game/GLYPH.c
    FIND    "            scale_modify = temp + (AngleDiff(rot, 3072) << 1); // bug in the original code?"
    REPLACE "            temp = 4096;\n\n            scale_modify = temp + (AngleDiff(rot, 3072) << 1);")

# Texels past a polygon's bottom edge: at scales such as 4.5x (240 lines
# shown 1080 high) some polygon edges fall exactly on a row of pixel
# centres. OpenGL draws such a row on the bottom edge (in window
# coordinates its lower edge), where the texture coordinate equals the
# exclusive end the PSX never samples: a thin line from the next texture
# row appeared under letters of the menus. Pixels are sampled a hundredth
# of a pixel up, inside the polygon, which only changes those on an edge.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\"\t\tvec2 rg = samplePSX(P);\\n\"\\\n"
    REPLACE "\t\"\t\tvec2 rg = samplePSX(P + 0.01 * dFdy(P));\\n\"\\\n")

# NULL read: a damaged monster's blood and spark effects read a segment
# position from its matrices, which it may not have that frame (the Tomb
# Guardian while Raziel shifted back to the material realm); on PSX that
# reads low RAM. Skip the effects without matrices.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    mv = (MonsterVars *)instance->extraData;\n\n    if (data == NULL)\n    {\n        MonsterAttributes *ma;\n"
    REPLACE "    mv = (MonsterVars *)instance->extraData;\n\n    if ((data == NULL) && (instance->matrix == NULL))\n    {\n        return;\n    }\n\n    if (data == NULL)\n    {\n        MonsterAttributes *ma;\n")

# NULL read: the spectral realm stops a Hunter in the middle of his flame and
# takes his matrices. Back in the material realm he runs one frame before he has
# new ones. On PSX that reads low RAM. The flame waits for that frame.
game_fixup(Overlays/hunter/hunter.c
    FIND    "        mat = weaponInst->matrix;\n"
    REPLACE "        mat = weaponInst->matrix;\n\n        if (mat == NULL)\n        {\n            return 0;\n        }\n")

# Warp gate destinations: on the PSX (checked on DuckStation) Right steps
# forward through the destinations and Left back. The decompiled handler,
# like the disassembly, calls IncrementIndex on pad bit 0x4 (Left in the
# port's input, which walks Raziel left correctly), so the port went the
# other way. Where the original's input differs has not been found; the
# calls are swapped to match the console.
game_fixup(Game/RAZIEL/PUPPET-JLY14.c
    FIND    "                if ((*PadData & 0x4))\n                {\n                    WARPGATE_IncrementIndex();\n                }\n\n                if ((*PadData & 0x8))\n                {\n                    WARPGATE_DecrementIndex();\n                }"
    REPLACE "                if ((*PadData & 0x4))\n                {\n                    WARPGATE_DecrementIndex();\n                }\n\n                if ((*PadData & 0x8))\n                {\n                    WARPGATE_IncrementIndex();\n                }")

# NULL read: STREAM_NoMonsters (the roninbss fight) unloads monsters with
# STREAM_DumpMonster, which frees the object but leaves its tracker marked
# used; the next cleanup reads the NULL object's flags. On PSX that reads
# zero and the tracker is then freed; a NULL object counts as flags 0.
game_fixup(Game/STREAM.c
    FIND    "            if ((!(object->oflags & 0x2000000)) && (STREAM_IsObjectInAnyUnit(tracker) == 0) && (STREAM_IsAnInstanceUsingObject(object) == 0))"
    REPLACE "            if (((object == NULL) || (!(object->oflags & 0x2000000))) && (STREAM_IsObjectInAnyUnit(tracker) == 0) && (STREAM_IsAnInstanceUsingObject(object) == 0))")

# STREAM_DumpMonster frees a monster but left its tracker marked used with
# no object, so the next time the monster was introduced (looked up by
# name) its NULL object was used (INSTANCE_IntroduceInstance, roninbss).
# The tracker is freed with the object, so the monster is loaded again.
game_fixup(Game/STREAM-JLY14.c
    FIND    "    MEMPACK_Free((char *)object);\n\n    dumpee->object = NULL;\n}\n"
    REPLACE "    MEMPACK_Free((char *)object);\n\n    dumpee->object = NULL;\n\n    dumpee->objectStatus = OBJECTTRACKER_UNUSED;\n}\n")

# Dangling pointer: Raziel.Senses.Portal (the warp gate Raziel stands near)
# outlived its instance when the level was left (debug-menu warp to aluka6),
# and the next frame set an animation on the freed portal through its freed
# object. On PSX the stale read is harmless; the pointer is now forgotten
# when the instance is removed.
game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "static Player Raziel;\n"
    REPLACE "static Player Raziel;\n\nvoid RAZIEL_ForgetInstance(Instance *instance)\n{\n    if (Raziel.Senses.Portal == instance)\n    {\n        Raziel.Senses.Portal = NULL;\n    }\n}\n")

game_fixup(Game/INSTANCE.c
    FIND    "    EVENT_RemoveInstanceFromInstanceList(instance);\n"
    REPLACE "    EVENT_RemoveInstanceFromInstanceList(instance);\n\n    {\n        extern void RAZIEL_ForgetInstance(Instance *instance);\n\n        RAZIEL_ForgetInstance(instance);\n    }\n")

# NULL read: a playing periodic sound whose channel number is out of range
# gets no channel from SndGetSfxChannel, and unlike the other callers this
# one read its handle without checking (Sunlight Glyph room). On PSX that
# reads zero, handle 0 = "not playing", and the sound is turned off.
game_fixup(Game/SOUND.c
    FIND    "    case 2:\n        channel = SndGetSfxChannel(soundInst->channel);\n\n        if (SndIsPlayingOrRequested(channel->handle) == 0)\n        {\n            setPeriodicSoundStateOff(soundInst, sound);"
    REPLACE "    case 2:\n        channel = SndGetSfxChannel(soundInst->channel);\n\n        if ((channel == NULL) || (SndIsPlayingOrRequested(channel->handle) == 0))\n        {\n            setPeriodicSoundStateOff(soundInst, sound);")

# -uncut: huba12 (the Fire Forge) takes aluka47's music, "al". Leaving
# the forge, "al" restarts its aluka section, and ends for a change of music
# only 32 beats (about 19 s) into it: aluka music in huba11 and huba10.
# Retail's forge only leads to "al" areas. A change away from "al" fades
# it out and loads the new music, as a plane shift does
# (port_uncut_music_change, port/src/uncut_content.c).
# port_music_quick (port/src/music_change.c) shortens each change, as an option.
game_fixup(Game/SOUND.c
    FIND    "    Level *level;\n\n    switch (musicInfo.state)\n    {\n    case MUSIC_STATE_IDLE:\n"
    REPLACE "    Level *level;\n\n    {\n        extern void port_uncut_music_wait(int state);\n        extern void port_music_quick(void);\n\n        port_uncut_music_wait(musicInfo.state);\n        port_music_quick();\n    }\n\n    switch (musicInfo.state)\n    {\n    case MUSIC_STATE_IDLE:\n")
game_fixup(Game/SOUND.c
    FIND    "                                sprintf(sndFileName, \"\\\\kain2\\\\music\\\\%s\\\\%s.snd\", musicName, musicName);\n\n                                if (LOAD_DoesFileExist(sndFileName) != 0)\n                                {\n                                    strcpy(musicInfo.currentMusicName, musicName);\n                                    strcpy(sndFileName,"
    REPLACE "                                sprintf(sndFileName, \"\\\\kain2\\\\music\\\\%s\\\\%s.snd\", musicName, musicName);\n\n                                if ((LOAD_DoesFileExist(sndFileName) != 0) && port_uncut_music_change(musicInfo.currentMusicName, musicName))\n                                {\n                                    musicInfo.state = MUSIC_STATE_MAIN_MUSIC_FADEING_OUT;\n                                    musicInfo.nextState = MUSIC_STATE_PLANE_SHIFT_FADEOUT_DONE;\n\n                                    aadStartMusicMasterVolFade(0, -3, musicFadeoutReturnFunc);\n                                }\n                                else if (LOAD_DoesFileExist(sndFileName) != 0)\n                                {\n                                    strcpy(musicInfo.currentMusicName, musicName);\n                                    strcpy(sndFileName,")
game_fixup(Game/SOUND.c
    FIND    "void SOUND_ProcessMusicLoad()\n{\n"
    REPLACE "extern int port_uncut_music_change(const char *from, const char *to);\n\nvoid SOUND_ProcessMusicLoad()\n{\n")

# The menu's Speech slider: the mixer got a new level only when a line
# started. A line that the menu paused went on at its old level. Send the
# level at once, as the Music and Sound sliders do.
game_fixup(Game/SOUND.c
    FIND    "    gameTrackerX.sound.gVoiceVol = newVolume;\n"
    REPLACE "    gameTrackerX.sound.gVoiceVol = newVolume;\n\n    {\n        SpuCommonAttr attr;\n\n        attr.mask = SPU_COMMON_CDVOLL | SPU_COMMON_CDVOLR;\n        attr.cd.volume.left = attr.cd.volume.right = (short)(newVolume << 8);\n\n        SpuSetCommonAttr(&attr);\n    }\n")

# The music's flags of rooms, glyphs and bosses change together with what the
# control track keeps of them (port_music_set, port/src/music_change.c).
game_fixup(Game/SOUND.c
    FIND    "    aadSetUserVariable(variable, value);\n"
    REPLACE "    extern void port_music_set(int variable, int value);\n\n    port_music_set(variable, value);\n")

# The next area's music waits, loaded, for the end of the transition. Raziel can be
# in another area by then, and port_music_hold loads that one's music.
game_fixup(Game/SOUND.c
    FIND    "    case MUSIC_STATE_NEW_MAIN_MUSIC_LOADED:\n"
    REPLACE "    case MUSIC_STATE_NEW_MAIN_MUSIC_LOADED:\n    {\n        extern int port_music_hold(void);\n\n        if (port_music_hold())\n        {\n            break;\n        }\n    }\n\n")

# The next game gets none of the music's variables, its realm and its waiting changes
# (port_music_forget, port/src/music_change.c).
game_fixup(Game/SOUND.c
    FIND    "    aadFreeDynamicSoundBank(1);\n\n    musicInfo.state = MUSIC_STATE_IDLE;\n\n    aadStartMusicMasterVolFade(gameTrackerX.sound.gMusicVol, 1, NULL);\n"
    REPLACE "    aadFreeDynamicSoundBank(1);\n\n    musicInfo.state = MUSIC_STATE_IDLE;\n\n    aadStartMusicMasterVolFade(gameTrackerX.sound.gMusicVol, 1, NULL);\n\n    {\n        extern void port_music_forget(void);\n\n        port_music_forget();\n    }\n")

# Debug menu "MUSIC ON": the prototype moved it to the main menu but only
# its (now empty) sound menu ever applied it, so it did nothing. Apply it
# when the debug menu (game mode 4, not the pause menu) closes.
game_fixup(Game/DEBUG.c
    FIND    "    currentMenu[DEBUG_MenuCountLength(currentMenu)].lower = debugMenuChoice;\n\n    if (gameTrackerX.sound.gMusicOn == 0)\n"
    REPLACE "    currentMenu[DEBUG_MenuCountLength(currentMenu)].lower = debugMenuChoice;\n\n    if (gameTrackerX.gameMode == 4)\n    {\n        gameTrackerX.sound.gMusicOn = (gameTrackerX.debugFlags2 & 0x1000) != 0;\n    }\n\n    if (gameTrackerX.sound.gMusicOn == 0)\n")

# --- PsyCross ----------------------------------------------------------------
# psycross_fixup(<file under PsyCross/src> FIND <text> REPLACE <text>)
# Behaviour PsyCross does not reproduce from the PSX hardware.

# Joystick (launcher setting, port/src/pc_main.c): off, the controller is
# not read. The game runs the pad in digital mode, where PsyCross gives the
# left stick only as analog values the game does not read: past half way it
# also presses the d-pad direction.
psycross_fixup(pad/PsyX_pad.cpp
    FIND    "void PsyX_Pad_UpdateGameControllerInput(SDL_GameController* cont, LPPADRAW pad)\n{\n"
    REPLACE "extern \"C\" { int g_port_joystick = 1; }\n\nvoid PsyX_Pad_UpdateGameControllerInput(SDL_GameController* cont, LPPADRAW pad)\n{\n\tif (!g_port_joystick)\n\t\tcont = NULL;\n\n")

psycross_fixup(pad/PsyX_pad.cpp
    FIND    "\trightY = GetControllerButtonState(cont, mapping.gc_axis_right_y);\n"
    REPLACE "\trightY = GetControllerButtonState(cont, mapping.gc_axis_right_y);\n\n\tif (leftX < -16384) ret &= ~0x80;\n\tif (leftX > 16384) ret &= ~0x20;\n\tif (leftY < -16384) ret &= ~0x10;\n\tif (leftY > 16384) ret &= ~0x40;\n")

# VRAM copies (MoveImage, DR_MOVE packets): the GPU wraps coordinates and
# never writes outside its 1024x512 VRAM; clip instead of overrunning memory.
psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_CopyVRAM(unsigned short* src, int x, int y, int w, int h, int dst_x, int dst_y)\n{\n\tvram_need_update = 1;\n"
    REPLACE "void GR_CopyVRAM(unsigned short* src, int x, int y, int w, int h, int dst_x, int dst_y)\n{\n\tvram_need_update = 1;\n\n\tdst_x &= VRAM_WIDTH - 1;\n\tdst_y &= VRAM_HEIGHT - 1;\n\tif (!src)\n\t{\n\t\tx &= VRAM_WIDTH - 1;\n\t\ty &= VRAM_HEIGHT - 1;\n\t\tif (x + w > VRAM_WIDTH) w = VRAM_WIDTH - x;\n\t\tif (y + h > VRAM_HEIGHT) h = VRAM_HEIGHT - y;\n\t}\n\tif (dst_x + w > VRAM_WIDTH) w = VRAM_WIDTH - dst_x;\n\tif (dst_y + h > VRAM_HEIGHT) h = VRAM_HEIGHT - dst_y;\n\tif (w <= 0 || h <= 0)\n\t\treturn;\n")

# Frame readback at the display area: the debug menu's VIEW VRAM moves the
# display around VRAM and lets it go 32 pixels past either edge, where the
# readback asserts. Skip the readback while the area is not inside VRAM.
psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_StoreFrameBuffer(int x, int y, int w, int h)\n{\n#if USE_OPENGL\n"
    REPLACE "void GR_StoreFrameBuffer(int x, int y, int w, int h)\n{\n\tif (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > VRAM_WIDTH || y + h > VRAM_HEIGHT)\n\t\treturn;\n\n#if USE_OPENGL\n")

# GPU packets: the hardware reads the tag, then `len` command words back to
# back, each sized by its own opcode. PsyCross assumes one tag per command,
# but Soul Reaver packs several commands per packet (e.g. a texture-page word
# before a polygon, or two POLY_G4 in one packet). Walk the packet as a
# command stream instead; each command is handed to ParsePrimitive through a
# "tag" pointer one word before it.
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\t\t\twhile (currentPacket < endPacket)\n\t\t\t\t{\n\t\t\t\t\tprimLength = ParsePrimitive(reinterpret_cast<P_TAG*>(currentPacket));\n\t\t\t\t\tcurrentPacket += (primLength + P_LEN) * sizeof(u_int);\n\t\t\t\t}\n"
    REPLACE "\t\t\t\twhile (currentPacket + P_LEN * sizeof(u_int) < endPacket)\n\t\t\t\t{\n\t\t\t\t\tprimLength = ParsePrimitive(reinterpret_cast<P_TAG*>(currentPacket));\n\t\t\t\t\tif (primLength <= 0)\n\t\t\t\t\t\tprimLength = 1;\n\t\t\t\t\tcurrentPacket += primLength * sizeof(u_int);\n\t\t\t\t}\n\t\t\t\tcurrentPacket += P_LEN * sizeof(u_int);\n")

# Ordering-table links are 24-bit: decode them like the PSX (port/memory_map.h).
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "basePacket = reinterpret_cast<uintptr_t>(nextPrim(basePacket))"
    REPLACE "basePacket = ((reinterpret_cast<P_TAG*>(basePacket)->addr < 0x400000u) ? (reinterpret_cast<P_TAG*>(basePacket)->addr | 0x80000000u) : reinterpret_cast<P_TAG*>(basePacket)->addr)")

# ...which makes each E1-E6 environment word its own one-word command.
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tfor (int i = 0; i < polyTag->len; ++i)\n\t{\n\t\tconst u_int code = codePtr[i];"
    REPLACE "\tfor (int i = 0; i < 1; ++i)\n\t{\n\t\tconst u_int code = codePtr[i];")

# PsyCross renders off-screen (into a texture) whenever the current draw
# environment has dfe = 0. On PSX that bit only says whether drawing may
# touch the displayed area; Soul Reaver clears it in some texture-page
# commands (e.g. the fade-out quad), which here sent the rest of the frame
# off-screen. Keep dfe as set by PutDrawEnv; ignore it in E1 commands.
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\t\tactiveDrawEnv.dfe = (code >> 10) & 1;\n"
    REPLACE "\t\t\t/* dfe bit ignored: see rewraithed port/fixups.cmake */\n")

# Opcodes 0x00-0x02 by the hardware's sizes: 0x00 NOP and 0x01 cache flush
# are one word (a DR_MOVE is a flush followed by an 0x80 copy command),
# 0x02 is a 3-word VRAM fill. 0x80 is the VRAM-to-VRAM copy.
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\tconst int primSubType = polyTag->code & 0x0F;\n\t\tif (primSubType == 0x0)\n\t\t{\n\t\t\tprimLength = 3;\n\t\t}\n\t\telse if (primSubType == 0x1)\n\t\t{\n\t\t\tDR_MOVE* drmove = (DR_MOVE*)polyTag;\n\n\t\t\tconst int y = drmove->code[3] >> 0x10 & 0xFFFF;\n\t\t\tconst int x = drmove->code[3] & 0xFFFF;\n\n\t\t\tRECT16 rect;\n\t\t\t*(uint*)&rect.x = *(uint*)&drmove->code[2];\n\t\t\t*(uint*)&rect.w = *(uint*)&drmove->code[4];\n\n\t\t\tMoveImage(&rect, x, y);\n\t\t\tprimLength = 5;\n\t\t}\n\t\tbreak;\n\t}"
    REPLACE "\t\tconst int primSubType = polyTag->code & 0x0F;\n\t\tconst u_int* cmd = (const u_int*)polyTag + P_LEN;\n\t\tif (primSubType == 0x2)\n\t\t{\n\t\t\tRECT16 rect;\n\t\t\t*(uint*)&rect.x = cmd[1];\n\t\t\t*(uint*)&rect.w = cmd[2];\n\t\t\tClearImage(&rect, cmd[0] & 0xFF, (cmd[0] >> 8) & 0xFF, (cmd[0] >> 16) & 0xFF);\n\t\t\tprimLength = 3;\n\t\t}\n\t\telse\n\t\t{\n\t\t\tprimLength = 1;\n\t\t}\n\t\tbreak;\n\t}\n\tcase 0x80:\n\t{\n\t\tconst u_int* cmd = (const u_int*)polyTag + P_LEN;\n\t\tRECT16 rect;\n\t\t*(uint*)&rect.x = cmd[1];\n\t\t*(uint*)&rect.w = cmd[3];\n\t\tMoveImage(&rect, cmd[2] & 0xFFFF, cmd[2] >> 16);\n\t\tprimLength = 4;\n\t\tbreak;\n\t}")

# Renderer options (launcher settings), implemented in port/psycross:
# a view rectangle instead of the whole window (pillarboxing), readback
# from it that also works with a multisampled window, the texture filter
# overridable per draw, and dithering that can be switched off.
psycross_fixup(render/PsyX_render.cpp
    FIND    "int g_cfg_bilinearFiltering = 0;\n"
    REPLACE "int g_cfg_bilinearFiltering = 0;\nextern \"C\" {\nextern int g_cfg_dithering;\nvoid PsyX_PortSetView(void);\nvoid PsyX_PortScissor(float x, float y, float w, float h);\nvoid PsyX_PortClear(void);\nvoid PsyX_PortBeforeSwap(void);\nvoid PsyX_PortAfterSwap(void);\nvoid PsyX_PortBlitFromWindow(int x, int y, int w, int h);\nint PsyX_PortTextureFilter(void);\n}\n")

# Frame readback into VRAM (pictures the game renders and reuses as
# textures, e.g. a warp gate's view of its destination): the pixels come
# back as RGBA bytes, but the conversion took the first byte as blue, so
# red and blue were swapped (the gate showed orange).
psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\t\tu_char b = ((c >> 3) & 0x1F);\n\t\t\tu_char g = ((c >> 11) & 0x1F);\n\t\t\tu_char r = ((c >> 19) & 0x1F);"
    REPLACE "\t\t\tu_char r = ((c >> 3) & 0x1F);\n\t\t\tu_char g = ((c >> 11) & 0x1F);\n\t\t\tu_char b = ((c >> 19) & 0x1F);")

# Blend mode 3 (background + 1/4 foreground) is drawn with the constant
# alpha as the source factor, but switching blending on set it to 0.5, so
# such polygons were twice as bright (e.g. a dying Sluagh).
psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\t\tglBlendColor(0.25f, 0.25f, 0.25f, 0.5f);"
    REPLACE "\t\t\tglBlendColor(0.25f, 0.25f, 0.25f, 0.25f);")

# Dithering in PSX pixels: PsyCross applied the 4x4 dither pattern per
# window pixel. Pictures the game renders and reuses at PSX resolution (the
# warp gate's view of its destination) then sampled that fine pattern into
# a coarse checker. The pattern is now scaled to PSX pixels (ditherScale:
# window pixels per PSX pixel when drawing on screen, 1 off screen), as on
# the console and like DuckStation's default "scaled dithering".
psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\t\"\t\tivec2 dc = ivec2(fract(gl_FragCoord.xy / 4.0) * 4.0);\\n\"\\\n"
    REPLACE "\t\t\"\t\tivec2 dc = ivec2(mod(floor(gl_FragCoord.xy / max(ditherScale, 1.0)), 4.0));\\n\"\\\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\t\"\tvec4 dither(vec4 color) {\\n\"\\\n\t\t\"\t\tivec2 dc"
    REPLACE "\t\t\"\tuniform float ditherScale;\\n\"\\\n\t\t\"\tvec4 dither(vec4 color) {\\n\"\\\n\t\t\"\t\tivec2 dc")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tGR_SetBlendMode(split.blendMode);\n\n\tGR_DrawTriangles(split.startVertex, split.numVerts / 3);"
    REPLACE "\tGR_SetBlendMode(split.blendMode);\n\n\tPsyX_PortSetDitherScale(drawOnScreen);\n\tGR_DrawTriangles(split.startVertex, split.numVerts / 3);")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "static void AddSplit(bool semiTrans, bool textured)\n{"
    REPLACE "extern \"C\" void PsyX_PortSetDitherScale(int onScreen);\n\nstatic void AddSplit(bool semiTrans, bool textured)\n{")

# Screenshot key (F12): PsyCross saved one upside-down SCREENSHOT.BMP in
# the working folder, read after the frame was shown. The port takes it
# from the next frame before it is shown (port/psycross/psyx_port.cpp) and
# saves numbered PNGs in "screenshots" next to the exe.
psycross_fixup(PsyX_main.cpp
    FIND    "void PsyX_TakeScreenshot()\n{"
    REPLACE "extern \"C\" void PsyX_PortRequestScreenshot(void);\n\nvoid PsyX_TakeScreenshot()\n{")

psycross_fixup(PsyX_main.cpp
    FIND    "\t\t\tPsyX_TakeScreenshot();\n"
    REPLACE "\t\t\tPsyX_PortRequestScreenshot();\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "#if defined(RENDERER_OGL) || defined(RENDERER_OGLES)\n\tSDL_GL_SwapWindow(g_window);"
    REPLACE "#if defined(RENDERER_OGL) || defined(RENDERER_OGLES)\n\tPsyX_PortBeforeSwap();\n\tSDL_GL_SwapWindow(g_window);\n\tPsyX_PortAfterSwap();")

# The background fill clears only the view, so the bars stay black.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\tglClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);\n\tglClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);"
    REPLACE "\tglClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);\n\tPsyX_PortClear();")

psycross_fixup(render/PsyX_render.cpp
    FIND    "GR_SetViewPort(0, 0, g_windowWidth, g_windowHeight);"
    REPLACE "PsyX_PortSetView();")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\tconst float flipOffset = g_windowHeight - clipRectH * (float)g_windowHeight;\n\tconst float crx = clipRectX * (float)g_windowWidth;\n\tconst float cry = clipRectY * (float)g_windowHeight;\n\tconst float crw = clipRectW * (float)g_windowWidth;\n\tconst float crh = clipRectH * (float)g_windowHeight;\n\n\tglScissor(crx, flipOffset - cry, crw, crh);"
    REPLACE "\tPsyX_PortScissor(clipRectX, clipRectY, clipRectW, clipRectH);")

psycross_fixup(render/PsyX_render.cpp
    FIND    "glBlitFramebuffer(0, 0, g_windowWidth, g_windowHeight, x, y + h, x + w, y, GL_COLOR_BUFFER_BIT, GL_NEAREST);"
    REPLACE "PsyX_PortBlitFromWindow(x, y, w, h);")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\tif (g_lastBoundTexture == texture) {\n\t\treturn;\n\t}"
    REPLACE "\tstatic int portLastFilter = -1;\n\n\tif (g_lastBoundTexture == texture && portLastFilter == PsyX_PortTextureFilter()) {\n\t\treturn;\n\t}\n\n\tportLastFilter = PsyX_PortTextureFilter();")

psycross_fixup(render/PsyX_render.cpp
    FIND    "glUniform1i(bilinearFilterLoc, g_cfg_bilinearFiltering);"
    REPLACE "glUniform1i(bilinearFilterLoc, PsyX_PortTextureFilter());")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\tstrcat(extra_fs_defines, \"#define FRAGMENT\\n\");"
    REPLACE "\tstrcat(extra_fs_defines, \"#define FRAGMENT\\n\");\n\tif (!g_cfg_dithering)\n\t{\n\t\tstrcat(extra_fs_defines, \"#define NO_DITHERING\\n\");\n\t}")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\t\"\tvec4 dither(vec4 color) {\\n\"\\\n"
    REPLACE "\t\t\"\tvec4 dither(vec4 color) {\\n\"\\\n\t\t\"#ifdef NO_DITHERING\\n\"\\\n\t\t\"\t\treturn color;\\n\"\\\n\t\t\"#endif\\n\"\\\n")

# The Software renderer (port/psycross/software.cpp, the launcher's Renderer
# option): it takes the lists of primitives before PsyCross makes polygons for
# OpenGL of them, and there is no OpenGL at all, so what PsyCross does with it
# is left out. PsyCross's VRAM is the picture itself.
psycross_fixup(render/PsyX_render.cpp
    FIND    "int PsyX_PortTextureFilter(void);\n}\n"
    REPLACE "int PsyX_PortTextureFilter(void);\n}\n#include \"port/software.h\"\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "#if USE_OPENGL\n\tSDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 1);\n"
    REPLACE "\tif (g_port_software)\n\t\treturn port_software_create_window(windowName, fullscreen);\n\n#if USE_OPENGL\n\tSDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 1);\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\tSDL_memset(vram, 0, VRAM_WIDTH * VRAM_HEIGHT * sizeof(unsigned short));\n"
    REPLACE "\tSDL_memset(vram, 0, VRAM_WIDTH * VRAM_HEIGHT * sizeof(unsigned short));\n\n\tif (g_port_software)\n\t\treturn 1;\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_Shutdown()\n{\n"
    REPLACE "void GR_Shutdown()\n{\n\tif (g_port_software)\n\t{\n\t\treturn;\n\t}\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_UpdateSwapIntervalState(int swapInterval)\n{\n"
    REPLACE "void GR_UpdateSwapIntervalState(int swapInterval)\n{\n\tif (g_port_software)\n\t{\n\t\tport_software_swap_interval(swapInterval);\n\t\treturn;\n\t}\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_BeginScene()\n{\n"
    REPLACE "void GR_BeginScene()\n{\n\tif (g_port_software)\n\t{\n\t\tport_software_begin();\n\t\treturn;\n\t}\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_EndScene()\n{\n"
    REPLACE "void GR_EndScene()\n{\n\tif (g_port_software)\n\t{\n\t\treturn;\n\t}\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_ClearVRAM(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b)\n{\n"
    REPLACE "void GR_ClearVRAM(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b)\n{\n\tif (g_port_software)\n\t{\n\t\tport_software_fill(x, y, w, h, r, g, b);\n\t\treturn;\n\t}\n\n")

# the fill above, at the time the game asks for it, is all there is to clear
psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_Clear(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b)\n{\n"
    REPLACE "void GR_Clear(int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b)\n{\n\tif (g_port_software)\n\t{\n\t\treturn;\n\t}\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_ReadFramebufferDataToVRAM()\n{\n"
    REPLACE "void GR_ReadFramebufferDataToVRAM()\n{\n\tif (g_port_software)\n\t{\n\t\treturn;\n\t}\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_StoreFrameBuffer(int x, int y, int w, int h)\n{\n"
    REPLACE "void GR_StoreFrameBuffer(int x, int y, int w, int h)\n{\n\tif (g_port_software)\n\t{\n\t\tport_software_show_vram(x, y, w, h);\n\t\treturn;\n\t}\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_UpdateVRAM()\n{\n"
    REPLACE "void GR_UpdateVRAM()\n{\n\tif (g_port_software)\n\t{\n\t\treturn;\n\t}\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\tSDL_memcpy(dst, src, w * sizeof(short));\n"
    REPLACE "\t\tSDL_memcpy(dst, src, w * sizeof(short));\n\n\t\tif (g_port_software && stride == VRAM_WIDTH && src >= vram && src < vram + VRAM_WIDTH * VRAM_HEIGHT)\n\t\t\tport_software_moved(dst, w);\n\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\tPsyX_PortBeforeSwap();\n\tSDL_GL_SwapWindow(g_window);\n"
    REPLACE "\tPsyX_PortBeforeSwap();\n\n\tif (g_port_software)\n\t\tport_software_swap();\n\telse\n\t\tSDL_GL_SwapWindow(g_window);\n\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "void ParsePrimitivesLinkedList(u_long* p, int singlePrimitive)\n{\n\tif (!p)\n\t\treturn;\n"
    REPLACE "#include \"port/software.h\"\n\nvoid ParsePrimitivesLinkedList(u_long* p, int singlePrimitive)\n{\n\tif (!p)\n\t\treturn;\n\n\tif (g_port_software)\n\t{\n\t\tport_software_draw((unsigned int*)p, singlePrimitive);\n\t\treturn;\n\t}\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t// next code ideally should be called before EndScene\n"
    REPLACE "\t// the Software renderer collects none\n\tif (g_splitIndex == 0 && g_vertexIndex == 0)\n\t{\n\t\tClearSplits();\n\t\treturn;\n\t}\n\n\t// next code ideally should be called before EndScene\n")

# The Direct3D 11 renderer (port/psycross/direct3d.cpp, the launcher's Renderer
# option): the same OpenGL renderer, with ANGLE's OpenGL ES 3.0.
psycross_fixup(render/PsyX_render.cpp
    FIND    "#include \"port/software.h\"\n"
    REPLACE "#include \"port/software.h\"\n#include \"port/direct3d.h\"\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\tint major_version = 3;\n\tint minor_version = 3;\n\tint profile = SDL_GL_CONTEXT_PROFILE_CORE;\n"
    REPLACE "\tif (g_port_direct3d)\n\t{\n\t\tif (!SDL_GL_CreateContext(g_window))\n\t\t\tport_direct3d_failed();\n\n\t\treturn 1;\n\t}\n\n\tint major_version = 3;\n\tint minor_version = 3;\n\tint profile = SDL_GL_CONTEXT_PROFILE_CORE;\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\tGLenum err = gladLoadGL();\n"
    REPLACE "\tGLenum err = g_port_direct3d ? port_direct3d_load() : gladLoadGL();\n")

# GNU C: zero-length array object.
game_fixup(Game/DEBUG.c
    FIND    "DebugMenuLine debugSoundMenu[0];"
    REPLACE "DebugMenuLine debugSoundMenu[1];")

# PGXP (port/psycross/pgxp.cpp). port_pgxp_project gets each vertex that the
# GTE projects. port_pgxp_vertex gets each polygon corner.
psycross_fixup(gte/PsyX_GTE.cpp
    FIND    "\treturn h_over_sz3;\n"
    REPLACE "\tvoid port_pgxp_project(int vx, int vy, int vz);\n\tport_pgxp_project(VX(idx), VY(idx), VZ(idx));\n\n\treturn h_over_sz3;\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "inline void ApplyVertexPGXP(GrVertex* v, VERTTYPE* p, float ofsX, float ofsY, ushort gteidx, int lookupOfs)\n{\n"
    REPLACE "#include \"port/pgxp.h\"\n#include \"port/textures.h\"\n\ninline void ApplyVertexPGXP(GrVertex* v, VERTTYPE* p, float ofsX, float ofsY, ushort gteidx, int lookupOfs)\n{\n\tport_pgxp_vertex(&v->_p0, p, ofsX, ofsY);\n")

# PGXP: the terrain's near clip makes corners without the GTE, and swaps the
# last two of a quad. port_pgxp_clip and port_pgxp_swap follow them.
game_fixup(Game/DRAW.c
    FIND    "            ((short *)ptr)[3] = y;\n            }\n"
    REPLACE "            ((short *)ptr)[3] = y;\n            }\n\n            port_pgxp_clip(&ptr[1], n, &vertex0->vx, &vertex1->vx, &vertex2->vx);\n            port_depth_terrain(&ptr[1], 160);\n")

game_fixup(Game/DRAW.c
    FIND    "            gte_stsz(&zval);\n"
    REPLACE "            gte_stsz(&zval);\n            port_depth_terrain(&ptr[1], zval);\n")

game_fixup(Game/DRAW.c
    FIND    "        *(long *)&prim->x3 = temp2;\n"
    REPLACE "        *(long *)&prim->x3 = temp2;\n        port_pgxp_swap(&prim->x2, &prim->x3);\n")

# PGXP: port_pgxp_pass decides the passes over the polygons. There is one with
# PGXP off. With it on, the edges of the opaque polygons come first, but not of
# those that read the draw buffer (port/psycross/pgxp.cpp).
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tfor (int i = 1; i <= g_splitIndex; i++)\n\t\tDrawSplit(g_splits[i]);\n"
    REPLACE "\tint draw;\n\n\tfor (int pass = 0; (draw = port_pgxp_pass(pass, g_vertexBuffer, g_vertexIndex)) != 0; pass++)\n\t{\n\t\tbool fades = false;\n\n\t\tfor (int i = 1; i <= g_splitIndex; i++)\n\t\t{\n\t\t\tif (g_splits[i].portFade && !fades && (draw != PORT_PGXP_OPAQUE))\n\t\t\t{\n\t\t\t\t// the depths of a model that fades, before any of it\n\t\t\t\tfades = true;\n\t\t\t\tport_depth_only(1);\n\n\t\t\t\tfor (int j = i; j <= g_splitIndex; j++)\n\t\t\t\t{\n\t\t\t\t\tif (g_splits[j].portFade)\n\t\t\t\t\t\tDrawSplit(g_splits[j]);\n\t\t\t\t}\n\n\t\t\t\tport_depth_only(0);\n\t\t\t}\n\n\t\t\tif ((draw != PORT_PGXP_OPAQUE) || ((g_splits[i].blendMode == BM_NONE) && (g_splits[i].portDepth != PORT_DEPTH_MODEL) && !g_splits[i].portReads))\n\t\t\t\tDrawSplit(g_splits[i]);\n\t\t}\n\t}\n")

# PGXP: a slot for each shader input. The linker gives an input without one
# any free number, and the vertex buffer then feeds the wrong slot.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\tglBindAttribLocation(program, a_color, \"a_color\");\n"
    REPLACE "\tglBindAttribLocation(program, a_color, \"a_color\");\n\tglBindAttribLocation(program, a_extra, \"a_extra\");\n\tglBindAttribLocation(program, a_zw, \"a_zw\");\n")

# PGXP: the texture page and palette are the same at all corners. Perspective
# interpolation gives them a rounding error, so they do not interpolate.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\tvarying vec4 v_page_clut;\n"
    REPLACE "\tflat varying vec4 v_page_clut;\n")

# PGXP: `a_zw` is the exact position times the depth, then the depth. A depth of
# 0 is no exact position.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\"\tgl_Position = Projection * vec4(a_position.xy, 0.0, 1.0);\\n\""
    REPLACE "\"\tgl_Position = Projection * (a_zw.z > 0.0 ? vec4(a_zw.xy, 0.0, a_zw.z) : vec4(a_position.xy, 0.0, 1.0));\\n\"\\\n\t\t\"\tif (a_zw.w > 1.0) gl_Position.z = (1.0 - 128.0 / a_zw.w) * gl_Position.w;\\n\"")

# The depth buffer, for the polygons that have depths (port/psycross/pgxp.cpp): the
# Dreamcast models', and the terrain of a mod's level. They are batches of their own. All others neither test nor
# write it. A slot of `a_zw` that is off reads 1 in w, so depths are above 1.
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\tAddSplit(semiTrans, false);\n\n\t\tGrVertex* firstVertex = &g_vertexBuffer[g_vertexIndex];\n\t\tMakeVertexTriangle("
    REPLACE "\t\tAddSplit(semiTrans, false, &poly->x0);\n\n\t\tGrVertex* firstVertex = &g_vertexBuffer[g_vertexIndex];\n\t\tMakeVertexTriangle(")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\tAddSplit(semiTrans, true);\n\n\t\tGrVertex* firstVertex = &g_vertexBuffer[g_vertexIndex];\n\t\tMakeVertexTriangle("
    REPLACE "\t\tAddSplit(semiTrans, true, &poly->x0);\n\n\t\tGrVertex* firstVertex = &g_vertexBuffer[g_vertexIndex];\n\t\tMakeVertexTriangle(")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\t\tAddSplit(semiTrans, true);\n\n\t\t\tGrVertex* firstVertex = &g_vertexBuffer[g_vertexIndex];\n\t\t\tMakeVertexTriangle("
    REPLACE "\t\t\tAddSplit(semiTrans, true, &poly->x0);\n\n\t\t\tGrVertex* firstVertex = &g_vertexBuffer[g_vertexIndex];\n\t\t\tMakeVertexTriangle(")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\tAddSplit(semiTrans, true);\n\n\t\tGrVertex* firstVertex = &g_vertexBuffer[g_vertexIndex];\n\t\tMakeVertexQuad("
    REPLACE "\t\tAddSplit(semiTrans, true, &poly->x0);\n\n\t\tGrVertex* firstVertex = &g_vertexBuffer[g_vertexIndex];\n\t\tMakeVertexQuad(")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tGR_DrawTriangles(split.startVertex, split.numVerts / 3);\n"
    REPLACE "\tport_depth_test(split.portDepth);\n\n\tif (split.portFade)\n\t\tport_depth_begin_fade(split.portFade);\n\n\tGR_DrawTriangles(split.startVertex, split.numVerts / 3);\n\n\tif (split.portFade)\n\t\tport_depth_end_fade();\n\n\tport_depth_test(0);\n")

psycross_fixup(render/PsyX_render.cpp
    FIND    "\tSDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 1);\n"
    REPLACE "\tSDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 1);\n\tSDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);\n")

# Alternate keys, the mouse and the debug menu key (port/psycross), on top
# of the keyboard.
psycross_fixup(pad/PsyX_pad.cpp
    FIND    "u_short PsyX_Pad_UpdateKeyboardInput()\n{"
    REPLACE "extern \"C\" u_short PsyX_PortExtraButtons(void);\n\nu_short PsyX_Pad_UpdateKeyboardInput()\n{")

psycross_fixup(pad/PsyX_pad.cpp
    FIND    "\tif (g_sdlKeyboardState[mapping.kc_start])//START\n\t\tret &= ~0x8;\n\n\treturn ret;"
    REPLACE "\tif (g_sdlKeyboardState[mapping.kc_start])//START\n\t\tret &= ~0x8;\n\n\tret &= PsyX_PortExtraButtons();\n\n\treturn ret;")

# Keyboard shortcuts (port/src/input_hooks.c): Enter selects in the menus,
# and Backspace opens the debug menu without pressing Square + Circle.
game_fixup(Game/GAMEPAD.c
    FIND    "void GAMEPAD_Process(GameTracker *gameTracker)\n{\n"
    REPLACE "void port_input_frame(void);\n\nvoid GAMEPAD_Process(GameTracker *gameTracker)\n{\n    port_input_frame();\n\n")

game_fixup(Game/GAMELOOP.c
    FIND    "        if (((controlCommand[1] & 0x60) == 0x60) && (!(controlCommand[0] & 0xF)))"
    REPLACE "        if ((((controlCommand[1] & 0x60) == 0x60) && (!(controlCommand[0] & 0xF))) || port_debug_key_pressed())")

game_fixup(Game/GAMELOOP.c
    FIND    "void GAMELOOP_ChangeMode()\n"
    REPLACE "int port_debug_key_pressed(void);\n\nvoid GAMELOOP_ChangeMode()\n")

# Mouse look (port/src/input_hooks.c): while aiming or looking around, the
# mouse turns Raziel's view as the analog stick does.
game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "void RAZIEL_TurnHead(Instance *instance, short *rotx, short *rotz, GameTracker *gameTracker)\n{\n"
    REPLACE "void port_mouse_look(short *rotx, short *rotz);\n\nvoid RAZIEL_TurnHead(Instance *instance, short *rotx, short *rotz, GameTracker *gameTracker)\n{\n")

game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "        *rotz -= gameTrackerX.controlData[0][3] / 6;\n"
    REPLACE "        *rotz -= gameTrackerX.controlData[0][3] / 6;\n\n        port_mouse_look(rotx, rotz);\n")

game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "        *rotz -= gameTrackerX.controlData[0][3] / 3;\n"
    REPLACE "        *rotz -= gameTrackerX.controlData[0][3] / 3;\n\n        port_mouse_look(rotx, rotz);\n")

# Dreamcast models (port/src/dc_models.c): once Raziel or Kain is loaded,
# the Dreamcast model replaces the PlayStation one. It lives outside the
# game's memory, so the object relocation and the VRAM moves leave it alone.
game_fixup(Game/STREAM.c
    FIND    "    STREAM_PackVRAMObject(objectTracker);\n\n    OBTABLE_InitAnimPointers(objectTracker);\n"
    REPLACE "    STREAM_PackVRAMObject(objectTracker);\n\n    {\n        extern void port_dc_object_loaded(char *name, Object *object);\n\n        port_dc_object_loaded(objectTracker->name, object);\n    }\n\n    OBTABLE_InitAnimPointers(objectTracker);\n")

game_fixup(Game/MEMPACK.c
    FIND    "    for (i = 0; i < object->numModels; i++)\n    {\n        object->modelList[i] = (Model *)OFFSET_DATA(object->modelList[i], offset);\n"
    REPLACE "    for (i = 0; i < object->numModels; i++)\n    {\n        extern int port_dc_is_external_model(Model *model);\n\n        if (port_dc_is_external_model(object->modelList[i]))\n        {\n            continue;\n        }\n\n        object->modelList[i] = (Model *)OFFSET_DATA(object->modelList[i], offset);\n")

# ... nor the instances' animation model pointers (a moved Kain or Raziel
# kept pointing past the port data area: crash on the next frame).
game_fixup(Game/MEMPACK.c
    FIND    "            if (instance->object == oldObject)\n            {\n                instance->anim.modelData = (Model *)OFFSET_DATA(instance->anim.modelData, offset);\n            }\n"
    REPLACE "            extern int port_dc_is_external_model(Model *model);\n\n            if ((instance->object == oldObject) && !port_dc_is_external_model(instance->anim.modelData))\n            {\n                instance->anim.modelData = (Model *)OFFSET_DATA(instance->anim.modelData, offset);\n            }\n")

# ... nor the hit shapes that each instance points to: Kain's then were anywhere in
# memory once his object had moved. By where they are, as F11 changes the model.
game_fixup(Game/STREAM.c
    FIND    "                                instance->hModelList[i].hPrimList[d].data.hsphere = (HSphere *)OFFSET_DATA("
    REPLACE "                                if (!IN_BOUNDS(instance->hModelList[i].hPrimList[d].data.hsphere, oldObject, (intptr_t)oldObject + sizeOfObject))\n                                {\n                                    continue;\n                                }\n\n                                instance->hModelList[i].hPrimList[d].data.hsphere = (HSphere *)OFFSET_DATA(")

game_fixup(Game/VRAM.c
    FIND    "        model = object->modelList[d];\n\n        if (model->startTextures != NULL)\n"
    REPLACE "        model = object->modelList[d];\n\n        {\n            extern int port_dc_is_external_model(Model *model);\n\n            if (port_dc_is_external_model(model))\n            {\n                continue;\n            }\n        }\n\n        if (model->startTextures != NULL)\n")

# The skin under the Dreamcast Raziel's cowl has other face numbers (dc_models.c).
game_fixup(Game/RAZIEL/RAZLIB.c
    FIND    "    temp = (unsigned short *)&cowlList;\n"
    REPLACE "    extern int port_dc_hide_skin(Model *model, int hide);\n\n    if (port_dc_hide_skin(gameTrackerX.playerInstance->object->modelList[gameTrackerX.playerInstance->currentModel], mode))\n    {\n        return;\n    }\n\n    temp = (unsigned short *)&cowlList;\n")

# The Dreamcast Raziel's joints bend with the pose, before it is drawn whole or cut
# by a plane (port_dc_pose, dc_models.c).
game_fixup(Game/PIPE3D.c
    FIND    "    model = object->modelList[instance->currentModel];\n\n    if (matrixPool != NULL)\n    {\n        MVertex *vertexList;\n"
    REPLACE "    model = object->modelList[instance->currentModel];\n\n    if (matrixPool != NULL)\n    {\n        extern void port_dc_pose(Model *model, MATRIX *bones);\n        MVertex *vertexList;\n")

game_fixup(Game/PIPE3D.c
    FIND    "        LIGHT_PresetInstanceLight(instance, 2048, &lm);\n\n        poolVertex = "
    REPLACE "        port_dc_pose(model, matrixPool);\n        LIGHT_PresetInstanceLight(instance, 2048, &lm);\n\n        poolVertex = ")

game_fixup(Game/PIPE3D.c
    FIND    "        LIGHT_PresetInstanceLight(instance, 2048, &lm);\n\n        modelFadeValue = INSTANCE_GetFadeValue(instance);\n\n        PIPE3D_TransformAnimatedSplitInstanceVertices("
    REPLACE "        extern void port_dc_pose(Model *model, MATRIX *bones);\n\n        port_dc_pose(model, matrixPool);\n        LIGHT_PresetInstanceLight(instance, 2048, &lm);\n\n        modelFadeValue = INSTANCE_GetFadeValue(instance);\n\n        PIPE3D_TransformAnimatedSplitInstanceVertices(")

# Primitive pools of 64000 words instead of 24000. A model is drawn only
# when numFaces * 12 words are still free in the frame's pool
# (PIPE3D_InstanceTransformAndDraw), and the Dreamcast Raziel needs
# 14664: past the level's own primitives the
# PlayStation pools no longer had that much, and he was not drawn at all.
# The pools stay in the PSX RAM view: ordering table links are 24-bit and only
# lead back into it (PORT_OT_PTR). Normally in the game heap; with
# RetroAchievements on, above the heap, which is then the US release's own
# size (port_prim_base, memory.c).
game_fixup(Game/GAMELOOP.c
    FIND    "    primBase = MEMPACK_Malloc(216600, MEMORY_TYPE_GAME_STATIC);\n"
    REPLACE "    {\n        extern void *port_prim_base(long size);\n\n        primBase = port_prim_base((3072 * 4) + (3072 * 4) + (2 * (12 + (64000 * 4))));\n    }\n")

game_fixup(Game/GAMELOOP.c
    FIND    "    primPool[1] = (PrimPool *)(primBase + ((3072 * 4) + (3072 * 4) + 96012));\n"
    REPLACE "    primPool[1] = (PrimPool *)(primBase + ((3072 * 4) + (3072 * 4) + (12 + (64000 * 4))));\n")

game_fixup(Game/GAMELOOP.c
    FIND    "    primPool[0]->lastPrim = &primPool[0]->prim[23988];\n    primPool[1]->lastPrim = &primPool[1]->prim[23988];\n"
    REPLACE "    primPool[0]->lastPrim = &primPool[0]->prim[63988];\n    primPool[1]->lastPrim = &primPool[1]->prim[63988];\n")

# Primitives whose texture page has bit 15 set are drawn from a texture of
# the port's (port/psycross/psyx_port.cpp), not from VRAM.
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "static void AddSplit(bool semiTrans, bool textured)\n{\n"
    REPLACE "extern \"C\" TextureID PsyX_PortExtTexture(int slot, int *width, int *height);\n\nstatic void AddSplit(bool semiTrans, bool textured)\n{\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tif (textured && overrideTexture != 0)\n\t{\n\t\t// override texture format, zero tpage\n\t\ttexFormat = TF_32_BIT_RGBA;\n\t\ttextureId = overrideTexture;\n\t}\n"
    REPLACE "\tint texWidth = overrideTextureWidth;\n\tint texHeight = overrideTextureHeight;\n\n\tif (textured && overrideTexture != 0)\n\t{\n\t\t// override texture format, zero tpage\n\t\ttexFormat = TF_32_BIT_RGBA;\n\t\ttextureId = overrideTexture;\n\t}\n\telse if (textured && (tpage & 0x8000))\n\t{\n\t\tTextureID ext = PsyX_PortExtTexture(port_page_slot(tpage), &texWidth, &texHeight);\n\n\t\tif (ext != 0)\n\t\t{\n\t\t\ttexFormat = TF_32_BIT_RGBA;\n\t\t\ttextureId = ext;\n\t\t}\n\t}\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tsplit.drawenv.tw.w = overrideTextureWidth;\n\tsplit.drawenv.tw.h = overrideTextureHeight;\n"
    REPLACE "\tsplit.drawenv.tw.w = texWidth;\n\tsplit.drawenv.tw.h = texHeight;\n")

# RGBA textures: a texel with no alpha is not drawn (the Dreamcast textures'
# cut-out parts, like the PSX's black texels). With a CLUT (mist.c), the alpha
# is how solid it is. A mod's terrain is in tiles of one texture (port/textures.h).
# There the last CLUT is for the polygon's own colour, but for the texture's holes.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\t\"\t\tvec2 tc = v_texcoord.xy * texelSize + texelSize * 0.5;\\n\"\\\n\t\"\t\tvec4 color = texture2D(s_texture, tc);\\n\"\\\n"
    REPLACE "\t\"\t\tvec2 tc = (v_texcoord.xy + floor(v_page_clut.xy + 0.5)) * texelSize + texelSize * 0.5;\\n\"\\\n\t\"\t\tvec4 color = texture2D(s_texture, tc);\\n\"\\\n\t\"\t\tif (color.a < 0.5 && (v_page_clut.z < 0.01 || v_page_clut.z > 0.98)) discard;\\n\"\\\n\t\"\t\tif (v_page_clut.z > 0.98) color = vec4(0.5, 0.5, 0.5, 1.0);\\n\"\\\n")
# Font glyphs are never filtered. They are POLY_FT4s cut from the font page
# and drawn among the 3D polygons, so with Filtering set to Bilinear they
# were filtered too, and the filter reads texels past each glyph's edge
# (neighbouring glyphs, the cell borders): seams around every letter.
# drawChar2DPoly marks them with bit 14 of the texture page (unused by the
# GPU), and PsyCross gives them a draw batch of their own, unfiltered.
game_fixup(Game/FONT.c
    FIND    "    textPoly->tpage = fontTracker.font_tpage;\n"
    REPLACE "    textPoly->tpage = fontTracker.font_tpage | 0x4000;\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tconst char*\t\tdebugText;\n};\n"
    REPLACE "\tconst char*\t\tdebugText;\n\n\tint\t\t\t\tportFilter;\t// -1: the setting; 0: unfiltered (font glyphs)\n};\n\nextern \"C\" int g_port_force_filter;\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tint tpage = activeDrawEnv.tpage;\n\tGPUDrawSplit& curSplit = g_splits[g_splitIndex];\n"
    REPLACE "\tint tpage = activeDrawEnv.tpage;\n\tGPUDrawSplit& curSplit = g_splits[g_splitIndex];\n\tconst int portFilter = (textured && (tpage & 0x4000)) ? 0 : -1;\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\tcurSplit.debugText == currentSplitDebugText)\n"
    REPLACE "\t\tcurSplit.debugText == currentSplitDebugText &&\n\t\tcurSplit.portFilter == portFilter)\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tsplit.debugText = currentSplitDebugText;\n"
    REPLACE "\tsplit.debugText = currentSplitDebugText;\n\tsplit.portFilter = portFilter;\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tGR_SetTexture(split.textureId, split.texFormat);\n"
    REPLACE "\t{\n\t\tconst int forced = g_port_force_filter;\n\n\t\tif (split.portFilter >= 0)\n\t\t{\n\t\t\tg_port_force_filter = split.portFilter;\n\t\t}\n\n\t\tGR_SetTexture(split.textureId, split.texFormat);\n\t\tg_port_force_filter = forced;\n\t}\n")

# the marker is not part of the texture page the texels are read from
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "void MakeTexcoordTriangle(GrVertex* vertex, unsigned char* uv0, unsigned char* uv1, unsigned char* uv2, short page, short clut, unsigned char dither)\n{\n"
    REPLACE "void MakeTexcoordTriangle(GrVertex* vertex, unsigned char* uv0, unsigned char* uv1, unsigned char* uv2, short page, short clut, unsigned char dither)\n{\n\tpage = port_page_place(page);\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "void MakeTexcoordQuad(GrVertex* vertex, unsigned char* uv0, unsigned char* uv1, unsigned char* uv2, unsigned char* uv3, short page, short clut, unsigned char dither)\n{\n"
    REPLACE "void MakeTexcoordQuad(GrVertex* vertex, unsigned char* uv0, unsigned char* uv1, unsigned char* uv2, unsigned char* uv3, short page, short clut, unsigned char dither)\n{\n\tpage = port_page_place(page);\n")

# Antialiasing: a pixel only partly covered by a polygon got its texture
# coordinate at the pixel's centre, outside the polygon, so the texture was
# read past its edge (lines and dots between font glyphs). Centroid
# interpolation takes it inside the covered part.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\tvarying vec4 v_texcoord;\n"
    REPLACE "\tcentroid varying vec4 v_texcoord;\n")

# -uncut: possession (port/src/uncut_possession.c). The possessed monster's
# commands go to MON_PossessedMessageHandler, as in the February prototype's
# MON_IdleMessageHandler; the pad becomes those commands once it is read.
game_fixup(Game/MONSTER/MONMSG.c
    FIND    "    id = message->ID;\n\n    mv = (MonsterVars *)instance->extraData;\n\n    switch (id)\n    {\n    case 0x1000002:\n"
    REPLACE "    id = message->ID;\n\n    mv = (MonsterVars *)instance->extraData;\n\n    {\n        extern int port_uncut_monster_message(Instance *instance, Message *message);\n\n        if (port_uncut_monster_message(instance, message))\n        {\n            return;\n        }\n    }\n\n    switch (id)\n    {\n    case 0x1000002:\n")

game_fixup(Game/GAMEPAD.c
    FIND    "    GAMEPAD_Commands((long(*)[5])gameTracker->controlCommand, (long(*)[5])gameTracker->controlData, 1);\n}\n"
    REPLACE "    GAMEPAD_Commands((long(*)[5])gameTracker->controlCommand, (long(*)[5])gameTracker->controlData, 1);\n\n    {\n        extern void port_uncut_frame(GameTracker *gameTracker);\n\n        port_uncut_frame(gameTracker);\n    }\n}\n")

# NULL read: a monster attacking with no target (a controlled one, as with
# -uncut possession) marked that target at the end of the swing.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "        MON_TurnOffWeaponSpheres(instance);\n        enemy->mirConditions |= 0x200;\n"
    REPLACE "        MON_TurnOffWeaponSpheres(instance);\n\n        if (enemy != NULL)\n        {\n            enemy->mirConditions |= 0x200;\n        }\n")

# -uncut: a possessed monster's attack goes where it faces; the attack state
# would turn it to its enemy (Raziel, standing by).
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    if (enemy != NULL && (MON_GetTime(instance) < (unsigned int)mv->generalTimer || !(INSTANCE_Query(enemy->instance, 0xA) & 0x02000000)))\n"
    REPLACE "    if (enemy != NULL && !port_uncut_is_possessed(instance) && (MON_GetTime(instance) < (unsigned int)mv->generalTimer || !(INSTANCE_Query(enemy->instance, 0xA) & 0x02000000)))\n")

game_fixup(Game/MONSTER/MONSTER.c
    FIND    "void MON_AttackEntry(Instance *instance)\n"
    REPLACE "int port_uncut_is_possessed(Instance *instance);\n\nvoid MON_AttackEntry(Instance *instance)\n")

# -uncut: a possessed monster's projectile flies where it faces; the
# projectile state would only fire at its enemy (Raziel) and turn to him.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    missileDef = &ma->missileList[(signed char)mv->subAttr->combatAttributes->missileAttack];\n\n    if (mv->enemy == NULL)\n"
    REPLACE "    missileDef = &ma->missileList[(signed char)mv->subAttr->combatAttributes->missileAttack];\n\n    if ((mv->enemy == NULL) && !port_uncut_is_possessed(instance))\n")

game_fixup(Game/MONSTER/MONSTER.c
    FIND    "            MISSILE_FireAtInstance(instance, missileDef, mv->enemy->instance);\n"
    REPLACE "            if (port_uncut_is_possessed(instance))\n            {\n                extern void port_uncut_fire_missile(Instance *instance, MonsterMissile *missileDef);\n\n                port_uncut_fire_missile(instance, missileDef);\n            }\n            else\n            {\n                MISSILE_FireAtInstance(instance, missileDef, mv->enemy->instance);\n            }\n")

game_fixup(Game/MONSTER/MONSTER.c
    FIND    "        MON_TurnToPosition(instance, &mv->enemy->instance->position, mv->subAttr->speedPivotTurn);\n    }\n\n    MON_DefaultQueueHandler(instance);\n}\n"
    REPLACE "        if (!port_uncut_is_possessed(instance))\n        {\n            MON_TurnToPosition(instance, &mv->enemy->instance->position, mv->subAttr->speedPivotTurn);\n        }\n    }\n\n    MON_DefaultQueueHandler(instance);\n}\n")

# -uncut: a cutscene puppets Raziel (0x4000E); possession ends before it.
game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "            Raziel.returnState = StateHandlerPuppetShow;\n"
    REPLACE "            {\n                extern void port_uncut_cutscene(int on);\n\n                port_uncut_cutscene(1);\n            }\n\n            Raziel.returnState = StateHandlerPuppetShow;\n")

game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "            Raziel.Senses.Flags &= ~0x10;\n\n            ControlFlag &= ~0x20000;\n"
    REPLACE "            {\n                extern void port_uncut_cutscene(int on);\n\n                port_uncut_cutscene(0);\n            }\n\n            Raziel.Senses.Flags &= ~0x10;\n\n            ControlFlag &= ~0x20000;\n")

# -uncut: Raziel's pose with the bolt of his possession and out of his body, and
# no harm to the body.
game_fixup(Game/RAZIEL/HEALTH.c
    FIND    "void ProcessHealth(Instance *instance)\n{\n"
    REPLACE "void ProcessHealth(Instance *instance)\n{\n    extern void port_uncut_raziel_body(Player *player, RazielData *data);\n\n    port_uncut_raziel_body(&Raziel, PlayerData);\n\n")

# -uncut: a force field's pulse and fade keep their speed above 30 FPS.
game_fixup(Game/FX.c
    FIND    "    temp = rcos(field->deg) * field->size_change;\n\n    field->deg = (field->deg + field->deg_change) & 0xFFF;\n"
    REPLACE "    extern int port_uncut_field_ticks(void);\n\n    temp = rcos(field->deg) * field->size_change;\n\n    field->deg = (field->deg + (field->deg_change * port_uncut_field_ticks())) & 0xFFF;\n")

game_fixup(Game/FX.c
    FIND    "field->start_fade - 128;"
    REPLACE "field->start_fade - (128 * port_uncut_field_ticks());")

game_fixup(Game/FX.c
    FIND    "field->end_fade - 512;"
    REPLACE "field->end_fade - (512 * port_uncut_field_ticks());")

# -uncut: the Spirit Glyph (port/src/uncut_spirit.c), glyph 8 of an eight
# glyph menu. Its slot is between the Sunlight and plane shift glyphs. The
# menu takes each slot's glyph from port_uncut_slot_glyph.
game_fixup(Game/GLYPH.c
    FIND    "static short fx_going = 0;\n"
    REPLACE "static short fx_going = 0;\n\n#include \"uncut_spirit.h\"\n")

game_fixup(Game/GLYPH.c
    FIND    "    abilities = INSTANCE_Query(gameTrackerX.playerInstance, queryRazielAbilities) | debugRazielFlags3;\n\n    return (1 << (glyph + 17)) & abilities;\n"
    REPLACE "    if (glyph == 8)\n    {\n        return port_uncut_spirit_ability();\n    }\n\n    abilities = INSTANCE_Query(gameTrackerX.playerInstance, queryRazielAbilities) | debugRazielFlags3;\n\n    return (1 << (glyph + 17)) & abilities;\n")

game_fixup(Game/GLYPH.c
    FIND    "    return glyphtunedata->glyph_costs[glyphNum - 1];\n"
    REPLACE "    if (glyphNum == 8)\n    {\n        return PORT_SPIRIT_COST;\n    }\n\n    return glyphtunedata->glyph_costs[glyphNum - 1];\n")

# The menu draws the glyph of each slot. "n + 1)" is the glyph number in
# four places of the loop. FX_MakeGlyphIcon draws the Spirit Glyph as glyph
# 8 (cell 7).
game_fixup(Game/GLYPH.c
    FIND    "    for (n = 0; n < 7; rot -= 585, n++)\n    {\n"
    REPLACE "    for (n = 0; n < port_uncut_glyphs(); rot -= port_uncut_glyph_step(), n++)\n    {\n        int glyph = port_uncut_slot_glyph(n);\n")
game_fixup(Game/GLYPH.c FIND "n + 1)" REPLACE "glyph)")
game_fixup(Game/GLYPH.c FIND "num = n;" REPLACE "num = (glyph == 8) ? 8 : glyph - 1;")

# The menu turns to the selected glyph's slot, and steps from slot to slot.
game_fixup(Game/GLYPH.c
    FIND    "data->target_glyph_rotation = 3510;"
    REPLACE "data->target_glyph_rotation = port_uncut_glyph_rotation(data->selectedGlyph);")

game_fixup(Game/GLYPH.c
    FIND    "(data->selectedGlyph - 1) * 585;"
    REPLACE "port_uncut_glyph_rotation(data->selectedGlyph);")

game_fixup(Game/GLYPH.c
    FIND    "                    if (--data->selectedGlyph <= 0)\n                    {\n                        data->selectedGlyph = 7;\n                    }\n"
    REPLACE "                    data->selectedGlyph = port_uncut_glyph_turn(data->selectedGlyph, -1);\n")

game_fixup(Game/GLYPH.c
    FIND    "                    data->selectedGlyph++;\n\n                    data->glyph_movement = 1;\n\n                    if (data->selectedGlyph >= 8)\n                    {\n                        data->selectedGlyph = 1;\n                    }\n"
    REPLACE "                    data->glyph_movement = 1;\n\n                    data->selectedGlyph = port_uncut_glyph_turn(data->selectedGlyph, 1);\n")

game_fixup(Game/GLYPH.c
    FIND    "    case 7:\n        message = 0x80007;\n        break;\n    }\n"
    REPLACE "    case 7:\n        message = 0x80007;\n        break;\n    case 8:\n        message = 0x80008;\n        break;\n    }\n")

# The Spirit Glyph's ring (April's Glyph_DoSpell): green, from 10752 away,
# it closes in on Raziel and ends when it reaches him. It posts 0x80008 to
# the monsters and humans it strikes or passes (port_uncut_spirit_broadcast).
game_fixup(Game/GLYPH.c
    FIND    "    case 7:\n        return;\n    }\n"
    REPLACE "    case 7:\n        return;\n    case 8:\n        whatAmIMask = 0xA;\n        Message     = 0x80008;\n        break;\n    }\n")

game_fixup(Game/GLYPH.c
    FIND    "            if (((dist <= radius) && (radius_old < old_dist)) && ("
    REPLACE "            if ((((glyphnum == 8) ? (port_uncut_spirit_broadcast(dist, old_dist, radius, radius_old) != 0) : ((dist <= radius) && (radius_old < old_dist)))) && (")

game_fixup(Game/GLYPH.c
    FIND    "    case 7:\n        break;\n    }\n\n    if (fx_going != 0)\n    {\n"
    REPLACE "    case 7:\n        break;\n    case 8:\n    {\n        Position position = gameTrackerX.playerInstance->position;\n        SVector center = {position.x, position.y, position.z, 0};\n\n        blast_range = PORT_SPIRIT_RADIUS;\n        fx_blastring = FX_DoBlastRing(NULL, &center, &mat, -1, PORT_SPIRIT_RADIUS, PORT_SPIRIT_RADIUS, 7168, 80, 160, 0, 0, 0, 512, 1024, PORT_SPIRIT_COLOR, 0, 0, -99, 0);\n\n        if (fx_blastring != NULL)\n        {\n            port_uncut_spirit_begin();\n            fx_going = 8;\n            fx_radius_old = fx_blastring->radius + 4096;\n        }\n\n        break;\n    }\n    }\n\n    if ((fx_going != 0) && (glyphnum != 8))\n    {\n")

# The ring stays where Raziel cast it. Its radius comes from material time
# (port_uncut_spirit_radius), and it ends when the radius reaches 0.
game_fixup(Game/GLYPH.c
    FIND    "    color_change_radius = glyphtunedata->glyph_range[glyphnum - 1];"
    REPLACE "    color_change_radius = (glyphnum == 8) ? 0 : glyphtunedata->glyph_range[glyphnum - 1];")

game_fixup(Game/GLYPH.c
    FIND    "    range = blast_range >> 12;"
    REPLACE "    Position center = sender->position;\n    if (glyphnum == 8)\n    {\n        center.x = fx_blastring->position.x;\n        center.y = fx_blastring->position.y;\n        center.z = fx_blastring->position.z;\n    }\n\n    range = blast_range >> 12;")

game_fixup(Game/GLYPH.c FIND "sender->position." REPLACE "center.")

game_fixup(Game/GLYPH.c
    FIND    "                INSTANCE_Post(instance, Message, 0);"
    REPLACE "                INSTANCE_Post(instance, Message, (glyphnum == 8) ? port_uncut_spirit_broadcast(dist, old_dist, radius, radius_old) : 0);")

game_fixup(Game/GLYPH.c
    FIND    "        Glyph_Broadcast(instance, fx_going);"
    REPLACE [=[        if (fx_going == 8)
        {
            int radius = port_uncut_spirit_radius();
            if (radius < 0)
            {
                Glyph_EndFX();
                return;
            }
            if (gameTrackerX.timeMult == 0)
            {
                return;
            }
            fx_blastring->radius = radius;
        }

        Glyph_Broadcast(instance, fx_going);]=])

game_fixup(Game/GLYPH.c
    FIND    "        if (fx_blastring->radius > blast_range)"
    REPLACE "        if ((fx_going == 8) ? (fx_blastring->radius == 0) : (fx_blastring->radius > blast_range))")

# A glyph ring has no owning instance (FX_DoBlastRing(NULL, ...)), so a plane
# shift does not fade it. This also covers the other glyphs' rings.
game_fixup(Game/FX.c
    FIND    "    if (gameTrackerX.gameData.asmData.MorphTime != 1000)\n    {\n        unsigned long *colorPtr;"
    REPLACE "    if (blast->instance != NULL && gameTrackerX.gameData.asmData.MorphTime != 1000)\n    {\n        unsigned long *colorPtr;")

# Its icon: the sheet's eighth cell, in April's Spirit Glyph colours.
game_fixup(Game/FX.c
    FIND    "    if (glyphObject == NULL)\n    {\n        return;\n    }\n\n    if (glyphnum == 7)\n"
    REPLACE "    if (glyphObject == NULL)\n    {\n        return;\n    }\n\n    if (glyphnum == 8)\n    {\n        texture = FX_GetTextureObject(glyphObject, 0, 7);\n    }\n    else if (glyphnum == 7)\n")

game_fixup(Game/FX.c
    FIND    "    glyphnum *= 4;\n\n    color_array = glyphtunedata->color_array;\n"
    REPLACE "    if (glyphnum == 8)\n    {\n        static long spirit_colors[4] = {0x2D852F, 0x2D852F, 0x3FE917, 0x3FE917};\n\n        glyphnum = 0;\n\n        color_array = spirit_colors;\n    }\n    else\n    {\n        glyphnum *= 4;\n\n        color_array = glyphtunedata->color_array;\n    }\n")

# The pickup at the altar gives it (port_uncut_spirit_pickup).
game_fixup(Game/RAZIEL/SENSES.c
    FIND    "                    ability_bit = (collectibleProp->collectValue & 0xFF) << 17;\n"
    REPLACE "                    {\n                        extern unsigned long port_uncut_spirit_pickup(Instance *instance, unsigned long ability);\n\n                        ability_bit = port_uncut_spirit_pickup(Ptr->instance, (collectibleProp->collectValue & 0xFF) << 17);\n                    }\n")

# Raziel casts it with April's cast animation (port_uncut_spirit_cast), in
# the material realm and out of water only, as the other glyphs.
game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "        case 0x80002:\n"
    REPLACE "        case 0x80008:\n            if (CurrentSection == 0)\n            {\n                extern SAnim *port_uncut_spirit_cast(Instance *player, SAnim *sound, SAnim *sunlight);\n\n                razPrepGlyph();\n\n                Raziel.currentSAnim = port_uncut_spirit_cast(In->CharacterInstance, PlayerData->stringAnimations[4], PlayerData->stringAnimations[6]);\n            }\n\n            In->SectionList[CurrentSection].Data1 = 0;\n            break;\n        case 0x80002:\n")

game_fixup(Game/RAZIEL/RAZIEL-JLY14.c
    FIND    "        ability = Raziel.Abilities & 0x1FC0000;\n"
    REPLACE "        {\n            extern long port_uncut_spirit_ability(void);\n\n            ability = (Raziel.Abilities & 0x1FC0000) | port_uncut_spirit_ability();\n        }\n")
if(GAME_VERSION STREQUAL "RETAIL")
    # the release also ORs in the debug ability flags
    game_fixup(Game/RAZIEL/RAZIEL.c
        FIND    "        ability = (Raziel.Abilities | debugRazielFlags3) & 0x1FC0000;\n"
        REPLACE "        {\n            extern long port_uncut_spirit_ability(void);\n\n            ability = ((Raziel.Abilities | debugRazielFlags3) & 0x1FC0000) | port_uncut_spirit_ability();\n        }\n")
endif()

# The ring strikes a living monster or human, or draws out its soul
# (port_uncut_spirit_hit). A Spirit soul flies to Raziel
# (port_uncut_spirit_soul). The corpse fades and births its mana after the
# soul arrives (port_uncut_spirit_body_cleanup).
game_fixup(Game/MONSTER/MONMSG.c
    FIND    "    case 0x80002:\n        if (instance->petrifyValue == 0)"
    REPLACE "    case 0x80008:\n    {\n        extern void port_uncut_spirit_hit(Instance *instance, long data);\n\n        port_uncut_spirit_hit(instance, message->Data);\n        break;\n    }\n    case 0x80002:\n        if (instance->petrifyValue == 0)")

game_fixup(Game/MONSTER/SOUL.c
    FIND    "    sucker = NULL;\n"
    REPLACE [=[    extern int port_uncut_spirit_soul(Instance *instance);

    if (port_uncut_spirit_soul(instance))
    {
        return;
    }

    sucker = NULL;
]=])

game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    }\n}\n\nvoid MON_Dead("
    REPLACE [=[    }

    {
        extern void port_uncut_spirit_body_cleanup(Instance *instance);
        port_uncut_spirit_body_cleanup(instance);
    }
}

void MON_Dead(]=])

# The Spirit death of the February 4, 1999 prototype (MON_GeneralDeathEntry,
# 0x8008010C): AGONY loops with cause of death 5. MON_GeneralDeath starts
# FALLOVER at the first AGONY loop point, as for a Fire or Sunlight death.
# February waited 3000 time units. July removed this case.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    case 1024:\n"
    REPLACE [=[    case 0x800:
        MON_PlayAnim(instance, MONSTER_ANIM_AGONY, 2);

        mv->causeOfDeath = MONSTER_CAUSEOFDEATH_SPIRIT;

        mv->generalTimer = MON_GetTime(instance);

        instance->xAccl = 0;
        instance->yAccl = 0;

        instance->xVel = 0;
        instance->yVel = 0;
        break;
    case 1024:
]=])

# A swimming Aluka (mvFlags 0x400) dies in its own state. The Spirit death
# loops SWIMAGONY and plays SWIMDEATH at the first loop point, as a Fire or
# Sunlight death in water does.
game_fixup(Overlays/aluka/aluka.c
    FIND    "    case 512:\n"
    REPLACE "    case 0x800:\n        MON_PlayAnimFromList(instance, ma->auxAnimList, ALUKA_ANIM_SWIMAGONY, 2);\n        mv->causeOfDeath = MONSTER_CAUSEOFDEATH_SPIRIT;\n        mv->generalTimer = MON_GetTime(instance);\n        break;\n    case 512:\n")

game_fixup(Overlays/aluka/aluka.c
    FIND    "mv->causeOfDeath == MONSTER_CAUSEOFDEATH_FIRE || mv->causeOfDeath == MONSTER_CAUSEOFDEATH_SUN"
    REPLACE "mv->causeOfDeath == MONSTER_CAUSEOFDEATH_FIRE || mv->causeOfDeath == MONSTER_CAUSEOFDEATH_SUN || mv->causeOfDeath == MONSTER_CAUSEOFDEATH_SPIRIT")

# ALUKA_GeneralDeath drains its queue in water, so the ring's 0x80008 is
# lost there. The Spirit victim screams and gives its soul as on land.
game_fixup(Overlays/aluka/aluka.c
    FIND    "    while (DeMessageQueue(&mv->messageQueue) != NULL);"
    REPLACE [=[    {
        extern void port_uncut_spirit_dying(Instance *instance);
        extern void port_uncut_spirit_hit(Instance *instance, long data);
        Message *message;

        port_uncut_spirit_dying(instance);

        while ((message = DeMessageQueue(&mv->messageQueue)) != NULL)
        {
            if (message->ID == 0x80008)
            {
                port_uncut_spirit_hit(instance, message->Data);
            }
        }
    }]=])

# MON_GeneralDeath drops all messages but 0x100000B. The ring's 0x80008
# draws out the soul of a body in that state.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "            instance->zAccl = -16;\n        }\n"
    REPLACE [=[            instance->zAccl = -16;
        }
        else if (message->ID == 0x80008)
        {
            extern void port_uncut_spirit_hit(Instance *instance, long data);

            port_uncut_spirit_hit(instance, message->Data);
        }
]=])

# A Spirit victim screams as a burning one does (port_uncut_spirit_dying).
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    dead = 0;\n"
    REPLACE "    dead = 0;\n\n    {\n        extern void port_uncut_spirit_dying(Instance *instance);\n\n        port_uncut_spirit_dying(instance);\n    }\n")

# A body saved in GeneralDeath gets a new soul when it loads, unless its
# soul already reached Raziel. MON_Dead then fades it (mvFlags 0x200, which
# July does not set here).
game_fixup(Game/MONSTER/MONLIB.c
    FIND    "    case 16:\n        instance->flags2 &= ~0x40;\n\n        mv->soulID = ~0x80000000;"
    REPLACE [=[    case 16:
        instance->flags2 &= ~0x40;

        {
            extern int port_uncut_spirit_body_collected(Instance *instance);
            if (!port_uncut_spirit_body_collected(instance))
            {
                mv->soulID = ~0x80000000;
            }
            else
            {
                mv->mvFlags |= 0x200;
            }
        }]=])

game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    reanimate = 0;\n"
    REPLACE "    reanimate = 0;\n\n    {\n        extern void port_uncut_spirit_body_cleanup(Instance *instance);\n        port_uncut_spirit_body_cleanup(instance);\n    }\n")

# The debug menu writes a 0 after each row that it draws. The port's lines are
# constants, and Linux does not let the game write to them. The last row has its 0.
game_fixup(Game/DEBUG.c
    FIND    "eol[0] = 0;"
    REPLACE "if (c != 0)\n        {\n            eol[0] = 0;\n        }")

# -uncut: the debug menu's Cut Content page (port/src/uncut_content.c). A
# spare line after the main debug menu's end; with -uncut it becomes the
# menu's last line.
game_fixup(Game/DEBUG-JLY14.c
    FIND    "    {DEBUG_LINE_TYPE_BIT, 0, 0, \"MUSIC ON\", &gameTrackerX.debugFlags2, 0x1000},\n    {DEBUG_LINE_TYPE_ENDLIST, 0, 0, \"\", &gameTrackerX.debugFlags, 0},\n};\n"
    REPLACE "    {DEBUG_LINE_TYPE_BIT, 0, 0, \"MUSIC ON\", &gameTrackerX.debugFlags2, 0x1000},\n    {DEBUG_LINE_TYPE_ENDLIST, 0, 0, \"\", &gameTrackerX.debugFlags, 0},\n    {DEBUG_LINE_TYPE_ENDLIST, 0, 0, \"Cut Content...\", (long *)port_cutContentMenu, 0},\n};\n")

game_fixup(Game/DEBUG-JLY14.c
    FIND    "DebugMenuLine standardMenu[] = {\n"
    REPLACE "extern DebugMenuLine port_cutContentMenu[];\n\nDebugMenuLine standardMenu[] = {\n")

if(GAME_VERSION STREQUAL "RETAIL")
    # The release's debug menu is empty: it gets the July 14 prototype's main
    # menu, whose pages and the actions the release left out are in
    # port/src/debug_menu_retail.c. The spare line after its end is the Cut
    # Content page's, as in the prototype's.
    game_fixup(Game/DEBUG.c
        FIND    "DebugMenuLine standardMenu[] = {\n    {DEBUG_LINE_TYPE_FORMAT, 0, 0, mainFormatString, NULL, 0},\n    {DEBUG_LINE_TYPE_ENDLIST, 0, 0, \"\", &gameTrackerX.debugFlags, 0},\n};\n"
        REPLACE "extern DebugMenuLine port_cutContentMenu[];\nextern DebugMenuLine port_levelSelectMenu[];\nextern DebugMenuLine port_debugRazielMenu[];\nextern DebugMenuLine port_cameraMenu[];\nextern DebugMenuLine port_fogMenu[];\nvoid DEBUG_FillUpHealth(long *var);\nvoid port_debug_fog_load(void);\nvoid port_debug_view_vram(void);\n\nDebugMenuLine standardMenu[] = {\n    {DEBUG_LINE_TYPE_ACTION, 0, 0, \"FILL ER UP\", (long *)DEBUG_FillUpHealth, 0},\n    {DEBUG_LINE_TYPE_BIT, 0, 0, \"keep info between loads\", &gameTrackerX.streamFlags, 0x200000},\n    {DEBUG_LINE_TYPE_MENU, 0, 0, \"LEVELS\", (long *)port_levelSelectMenu, 0},\n    {DEBUG_LINE_TYPE_BIT, 0, 0, \"SHORT SHORT STATS\", &gameTrackerX.debugFlags, 0x04000000},\n    {DEBUG_LINE_TYPE_MENU, 0, 0, \"RAZIEL MENU...\", (long *)port_debugRazielMenu, 0},\n    {DEBUG_LINE_TYPE_MENU, 0, 0, \"CAMERA MENU...\", (long *)port_cameraMenu, 0},\n    {DEBUG_LINE_TYPE_MENU, 0, 0, \"FOG MENU...\", (long *)port_fogMenu, (intptr_t)port_debug_fog_load},\n    {DEBUG_LINE_TYPE_ACTION, 0, 0, \"VIEW VRAM\", (long *)port_debug_view_vram, 0},\n    {DEBUG_LINE_TYPE_BIT, 0, 0, \"Show Warp Gate Info\", &gameTrackerX.debugFlags2, 0x01000000},\n    {DEBUG_LINE_TYPE_BIT, 0, 0, \"Activate All WarpGates\", &gameTrackerX.streamFlags, 0x400000},\n    {DEBUG_LINE_TYPE_BIT, 0, 0, \"MUSIC ON\", &gameTrackerX.debugFlags2, 0x1000},\n    {DEBUG_LINE_TYPE_ENDLIST, 0, 0, \"\", &gameTrackerX.debugFlags, 0},\n    {DEBUG_LINE_TYPE_ENDLIST, 0, 0, \"Cut Content...\", (long *)port_cutContentMenu, 0},\n};\n")
endif()

# A thrown reaver projectile's collision comes on while it is still in
# Raziel's hand (ThrowPhysOb), so it can touch him on its way out, sooner at
# 60 FPS, where its first step is half as long. CollidePhysicalObject passes
# through the thrower, but the hit was posted before that: Raziel bled his
# blue blood (0x400000) on every throw. The hit skips the thrower too.
game_fixup(Game/REAVER.c
    FIND    "    if ((collideInfo->type0 == 1) && (collideInfo->type1 == 1))\n    {\n        switch (type)\n"
    REPLACE "    if ((collideInfo->type0 == 1) && (collideInfo->type1 == 1) &&\n        (!(((PhysObData *)instance->extraData)->Mode & 0x10) || (target != ((PhysObData *)instance->extraData)->throwingInstance)))\n    {\n        switch (type)\n")

# The canyon's doors, when a save has them under the IDs of the room's other
# version: the room's event gives their position (port/src/canyon_doors.c).
game_fixup(Game/INSTANCE.c
    FIND    "savedIntroSpline = SAVE_GetIntroSpline(instance);"
    REPLACE "extern int port_canyon_door(Instance *instance);\n\n                        savedIntroSpline = port_canyon_door(instance) ? NULL : SAVE_GetIntroSpline(instance);")

# A save has an object by its place in the room's list. A room that -uncut
# replaces can have that object at another place, or not at all. A marker at the
# old place has no file, and the game waits for that file without end. So the game
# looks for the object's UniqueID in the list. This is for a save that began in retail.
game_fixup(Game/INSTANCE.c
    FIND    "    intro = &level->introList[savedIntro->introOffset];\n"
    REPLACE "    for (intro = level->introList; (intro < &level->introList[level->numIntros]) && (intro->UniqueID != savedIntro->introUniqueID); intro++)\n    {\n    }\n\n")
game_fixup(Game/INSTANCE.c
    FIND    "    if (INSTANCE_FindWithID(intro->UniqueID) == 0)\n"
    REPLACE "    if ((intro < &level->introList[level->numIntros]) && (INSTANCE_FindWithID(intro->UniqueID) == 0))\n")

# An object that a save has is not made again from its room's list. The game asks for
# its UniqueID only. But -uncut moves some objects to another room, and with a save
# from the old room nothing would make them. So the room that made it counts too. This
# is for a save that began in retail.
game_fixup(Game/SAVEINFO.c
    FIND    "        if ((saveIntro->savedID == SAVED_ID_INSTANCE && saveIntro->introUniqueID == intro->UniqueID)\n        || (saveIntro->savedID == SAVED_ID_INSTANCE_WITH_INTRO && ((SavedIntroWithIntro *)saveIntro)->introUniqueID == intro->UniqueID))\n"
    REPLACE "        if ((saveIntro->savedID == SAVED_ID_INSTANCE && saveIntro->introUniqueID == intro->UniqueID && saveIntro->birthUnitID == currentStreamID)\n        || (saveIntro->savedID == SAVED_ID_INSTANCE_WITH_INTRO && ((SavedIntroWithIntro *)saveIntro)->introUniqueID == intro->UniqueID && ((SavedIntroWithIntro *)saveIntro)->birthUnitID == currentStreamID))\n")

# A save has the water's height in a room, also "none" and "all of it". A room that is
# dry on the disc can be under water with -uncut. So these two count only for a room
# that is still that way, with and without -uncut. This is for a save that began in
# retail.
game_fixup(Game/SAVEINFO.c
    FIND    "        else\n        {\n            streamUnit->level->waterZLevel = savedLevel->waterZ;\n"
    REPLACE "        else if ((savedLevel->waterZ == 32767) == (streamUnit->level->unitFlags & 0x1))\n        {\n            streamUnit->level->waterZLevel = savedLevel->waterZ;\n")

# A room can be unloaded while its water moves (WATERMOVEZ, up to 8 seconds).
# The game keeps it in the list of moving water, writes to the freed room and
# crashes. So the water ends its move when the room's timers go. The game saves
# the room after that, and Raziel finds the water at its new height.
game_fixup(Game/EVENT.c
    FIND    "            EVENT_RemoveTimer(&eventTimerArray[i]);\n        }\n    }\n}\n"
    REPLACE "            EVENT_RemoveTimer(&eventTimerArray[i]);\n        }\n    }\n\n    for (i = 0; i < WATER_MOVES; i++)\n    {\n        WaterLevelProcess *water = &WaterLevelArray[i];\n\n        if ((water->flags & 0x1) && (water->streamUnit == stream))\n        {\n            water->bspTree->localOffset.z = water->zValueTo;\n\n            if ((water->flags & 0x2))\n            {\n                stream->level->waterZLevel = water->oldWaterZ - water->oldGlobalOffset + stream->level->terrain->BSPTreeArray->globalOffset.z + water->zValueTo;\n                stream->level->terrain->UnitChangeFlags |= 0x1;\n            }\n\n            water->flags = 0;\n        }\n    }\n}\n")

# -uncut: undrct1 moves five groups of terrain with its water, and undrct22 two.
# The game has five places for moves, and it drops a move without one, but the
# script counts it. So there are eight places, and a new move of a group takes the
# place of the old one. Without -uncut there are still five and no such rule.
game_fixup(Game/EVENT.c
    FIND    "static WaterLevelProcess WaterLevelArray[5];\n"
    REPLACE "#define WATER_MOVES 8\n\nstatic WaterLevelProcess WaterLevelArray[WATER_MOVES];\n")
game_fixup(Game/EVENT.c
    FIND    "for (i = 5; i > 0; i--, curWater++)\n"
    REPLACE "for (i = WATER_MOVES; i > 0; i--, curWater++)\n")
game_fixup(Game/EVENT.c
    FIND    "WaterLevelProcess *EVENT_GetNextTerrainMove()\n{\n    int i;\n\n    for (i = 0; i < 5; i++)\n"
    REPLACE "WaterLevelProcess *EVENT_GetNextTerrainMove(BSPTree *bspTree)\n{\n    extern int port_has_flag(const char *name);\n    int uncut = port_has_flag(\"-uncut\");\n    int i;\n\n    for (i = 0; uncut && (i < WATER_MOVES); i++)\n    {\n        if ((WaterLevelArray[i].flags & 0x1) && (WaterLevelArray[i].bspTree == bspTree))\n        {\n            return &WaterLevelArray[i];\n        }\n    }\n\n    for (i = 0; i < (uncut ? WATER_MOVES : 5); i++)\n")
game_fixup(Game/EVENT.c
    FIND    "curWater = EVENT_GetNextTerrainMove();\n"
    REPLACE "curWater = EVENT_GetNextTerrainMove(bspTree);\n")

# The game's memset has two arguments in the wrong order. A new game kept the moves
# of the old one, and wrote to rooms that are gone. This fix is also without -uncut.
game_fixup(Game/EVENT.c
    FIND    "    for (i = 0; i < 5; i++)\n    {\n        memset(&WaterLevelArray[i], sizeof(WaterLevelProcess), 0);"
    REPLACE "    for (i = 0; i < WATER_MOVES; i++)\n    {\n        memset(&WaterLevelArray[i], 0, sizeof(WaterLevelProcess));")

# -uncut: the forges' scenes speak only at the first forge Raziel imbues a
# reaver in (port_uncut_forge_voice, uncut_content.c); a skipped voice is -1.
game_fixup(Game/EVENT.c
    FIND    "        case ATTR_VOICEPLAY:\n            if ((number >= 0) && ((gameTrackerX.debugFlags & 0x80000)))\n"
    REPLACE "        case ATTR_VOICEPLAY:\n        {\n            extern long port_uncut_forge_voice(long number);\n\n            number = port_uncut_forge_voice(number);\n        }\n\n            if ((number >= 0) && ((gameTrackerX.debugFlags & 0x80000)))\n")

# -uncut: the elements of the Soul Reaver (port/src/uncut_reaver.c). The power of
# a hit, from the blade (SoulReaverCollide) and from the bolt
# (CollideReaverProjectile), and the colours in place of July's placeholders.
game_fixup(Game/REAVER.c
    FIND    "#include \"Game/PSX/MAIN.h\"\n"
    REPLACE "#include \"Game/PSX/MAIN.h\"\n#include \"uncut_reaver.h\"\n")
game_fixup(Game/REAVER.c
    FIND    "                    type = 32;\n                    break;\n                }\n"
    REPLACE "                    type = 32;\n                    break;\n                }\n\n                type = port_uncut_reaver_power(reaverData->CurrentReaver, type);\n")
game_fixup(Game/REAVER.c
    FIND    "        if (reavType != 0)\n"
    REPLACE "        reavType = port_uncut_reaver_power(type, reavType);\n\n        if (reavType != 0)\n")
game_fixup(Game/REAVER.c
    FIND    "    FX_ReaverBladeInit();\n}\n"
    REPLACE "    port_uncut_reaver_colors(instance);\n\n    FX_ReaverBladeInit();\n}\n")

# What the hit does to a monster (port_uncut_reaver_hit).
game_fixup(Game/MONSTER/MONMSG.c
    FIND    "        damage = 0;\n\n        switch (mv->damageType)\n        {\n        case 0x20:\n"
    REPLACE "        damage = 0;\n\n        extern int port_uncut_reaver_hit(Instance *instance, evMonsterHitData *data, int *fatal, int *damage);\n\n        switch (port_uncut_reaver_hit(instance, data, &fatal, &damage) ? -1 : mv->damageType)\n        {\n        case -1:\n            break;\n        case 0x20:\n")

# A bolt of an element shatters an enemy that is stone, as a blade does.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "#include \"Game/PSX/MAIN.h\"\n"
    REPLACE "#include \"Game/PSX/MAIN.h\"\n#include \"uncut_reaver.h\"\n")
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "        if ((message->ID == 0x100001F) || ((message->ID == 0x1000023) && (message->Data == 0x1000)))\n"
    REPLACE "        if ((message->ID == 0x100001F) || ((message->ID == 0x1000023) && (message->Data == 0x1000)) ||\n            ((message->ID == 0x1000021) && port_uncut_bolt_shatters(instance, (evMonsterHitData *)message->Data)))\n")

# April's death by Sound: the enemy holds its ears for a second
# (port_uncut_sound_death), then it shatters as stone does
# (port_uncut_sound_shatters). Its two tones are loops, so they end with the
# enemy, as the steam of a death in water does (port_uncut_sound_end).
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    default:\n        if (mv->enemy != NULL)\n        {\n            if (MON_SetUpKnockBack("
    REPLACE "    case 0x200:\n        if (port_uncut_sound_death(instance))\n        {\n            break;\n        }\n    default:\n        if (mv->enemy != NULL)\n        {\n            if (MON_SetUpKnockBack(")
game_fixup(Game/MONSTER/MONSTER.c
    FIND    " || mv->causeOfDeath == MONSTER_CAUSEOFDEATH_STONE)\n"
    REPLACE " || mv->causeOfDeath == MONSTER_CAUSEOFDEATH_STONE || port_uncut_sound_shatters(instance))\n")
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    if (mv->causeOfDeath == 6) \n"
    REPLACE "    if ((mv->causeOfDeath == 6) || port_uncut_sound_shatters(instance))\n")
game_fixup(Game/MONSTER/MONLIB.c
    FIND    "    if (mv->causeOfDeath == MONSTER_CAUSEOFDEATH_STONE)\n"
    REPLACE "    extern int port_uncut_sound_shatters(Instance *instance);\n\n    if ((mv->causeOfDeath == MONSTER_CAUSEOFDEATH_STONE) || port_uncut_sound_shatters(instance))\n")
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    if (mv->causeOfDeath == MONSTER_CAUSEOFDEATH_WATER && mv->effect != NULL)\n"
    REPLACE "    port_uncut_sound_end(instance);\n\n    if (mv->causeOfDeath == MONSTER_CAUSEOFDEATH_WATER && mv->effect != NULL)\n")

# The Sound Glyph gives the same death to a vampire (port_uncut_sound_glyph).
# The release only stuns it.
game_fixup(Game/MONSTER/MONMSG.c
    FIND    "            MONTABLE_DamageEffectFunc(instance, (intptr_t)&data);\n\n            MON_SwitchState(instance, MONSTER_STATE_STUNNED);\n"
    REPLACE "            MONTABLE_DamageEffectFunc(instance, (intptr_t)&data);\n\n            extern int port_uncut_sound_glyph(Instance *instance);\n\n            MON_SwitchState(instance, port_uncut_sound_glyph(instance) ? MONSTER_STATE_GENERALDEATH : MONSTER_STATE_STUNNED);\n")

# The body of an enemy that the Water Reaver killed stays dead on dry land
# (port_uncut_water_kill). When its soul revives it, the steam ends.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "            if (instance->waterFace == NULL) \n"
    REPLACE "            if ((instance->waterFace == NULL) && !port_uncut_water_kill(instance))\n")
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "            mv->causeOfDeath = 0;\n"
    REPLACE "            port_uncut_water_revives(instance);\n\n            mv->causeOfDeath = 0;\n")

# The game makes a plain hit of each bolt on an Aluka that swims, but an
# amplified one still kills it.
game_fixup(Overlays/aluka/aluka.c
    FIND    "            if ((mv->mvFlags & 0x400) && (mv->damageType != 0x20))\n"
    REPLACE "            extern int port_uncut_reaver_amplified(Instance *target);\n\n            if ((mv->mvFlags & 0x400) && (mv->damageType != 0x20) && !port_uncut_reaver_amplified(instance))\n")

# -uncut: Triangle with the Reaver in the material realm, as in April
# (StateHandlerDecodeHold, func_800997A8). Raziel grabs for an enemy in reach,
# or throws a bolt if none is there. Thus he never asks for the execution
# (0x1000023). The bolt needs the force, as in the release.
game_fixup(Game/RAZIEL/ATTACK.c
    FIND    "    else\n    {\n        if ((Raziel.Senses.EngagedMask & 0x200))\n        {\n            WhoAmI = "
    REPLACE "    else if ((heldInstance != NULL) && (heldInstance == Raziel.soulReaver) && port_has_flag(\"-uncut\"))\n    {\n        if ((Raziel.Senses.EngagedMask & 0x100))\n        {\n            *Message = 0x1000002;\n\n            *Data = (int)INSTANCE_Query(Raziel.Senses.EngagedList[8].instance, queryHitState) < 0;\n        }\n        else\n        {\n            *Message = 0x800010;\n\n            rc = (Raziel.Abilities & 0x4) != 0;\n        }\n    }\n    else\n    {\n        if ((Raziel.Senses.EngagedMask & 0x200))\n        {\n            WhoAmI = ")
game_fixup(Game/RAZIEL/ATTACK.c
    FIND    "int StateHandlerDecodeHold(int *Message, int *Data)\n"
    REPLACE "int port_has_flag(const char *name);\n\nint StateHandlerDecodeHold(int *Message, int *Data)\n")

# While he aims, a grab is a throw too (StateHandlerLookAround). Without the
# force he has no bolt.
if(GAME_VERSION STREQUAL "RETAIL")
    game_fixup(Game/RAZIEL/RAZIEL.c
        FIND    "if ((StateHandlerDecodeHold(&message, &messageData) != 0) && ((unsigned int)message != 0x80000000))"
        REPLACE "if ((StateHandlerDecodeHold(&message, &messageData) != 0) && ((unsigned int)message != 0x80000000) && ((message != 0x1000002) || (Raziel.Senses.heldClass != 0x1000) || (Raziel.Abilities & 0x4)))")
endif()

# -uncut: the script of a forge (RazielPost) and a source (StateHandlerBreakOff)
# give each element. The release knows only Fire.
if(GAME_VERSION STREQUAL "RETAIL")
    game_fixup(Game/RAZIEL/RAZLIB.c
        FIND    "(reaverType == 2) || (reaverType == 6))"
        REPLACE "(reaverType == 2) || (reaverType == 6) || ((reaverType >= 3) && (reaverType <= 8) && port_has_flag(\"-uncut\")))")
endif()

# Raziel reaches a source from the floor (port_uncut_source_reach).
game_fixup(Game/RAZIEL/SENSES.c
    FIND    "INSTANCE_Query(Ptr->instance, queryPhysicalInteractProperties);\n"
    REPLACE "INSTANCE_Query(Ptr->instance, queryPhysicalInteractProperties);\n\n            {\n                extern PhysObInteractProperties *port_uncut_source_reach(PhysObInteractProperties *source);\n\n                interactProp = port_uncut_source_reach(interactProp);\n            }\n")

# -uncut: elements from the world (port/src/uncut_imbue.c). Each frame, after the
# water that puts Fire out: water, rays, boulders and souls. A bell counts when
# the blade or the bolt marks it as struck.
game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "    ProcessSpecialAbilities(instance);\n"
    REPLACE "    ProcessSpecialAbilities(instance);\n\n    {\n        extern void port_uncut_imbue_frame(Instance *player);\n\n        port_uncut_imbue_frame(instance);\n    }\n")
game_fixup(Game/REAVER.c
    FIND    "        inst->flags |= 0x4;\n"
    REPLACE "        inst->flags |= 0x4;\n\n        port_uncut_imbue_strike(inst);\n")

# A broken boulder returns with its room (port_uncut_boulder_returns).
game_fixup(Game/INSTANCE.c
    FIND    "        else if (SAVE_IsIntroDeadDead(intro) != 0)\n"
    REPLACE "        else if ((SAVE_IsIntroDeadDead(intro) != 0) && !port_uncut_boulder_returns(intro))\n")
game_fixup(Game/INSTANCE.c
    FIND    "long INSTANCE_Introduced(Intro *intro, short streamUnitID)\n"
    REPLACE "int port_uncut_boulder_returns(const Intro *intro);\n\nlong INSTANCE_Introduced(Intro *intro, short streamUnitID)\n")

# April's pictures of the Reavers in the pause screen (port_uncut_reaver_hud).
game_fixup(Game/GLYPH.c
    FIND    "    HUD_Update();\n"
    REPLACE "    HUD_Update();\n\n    {\n        extern void port_uncut_reaver_hud(void);\n\n        port_uncut_reaver_hud();\n    }\n")

# Above 30 FPS, effects (torch fire, sparks, blood, glows, the glyph rings)
# ran faster: their primitives age, fade and move once per frame drawn, the
# particles give birth to new ones every frame. They now run in 30-per-
# second ticks of the game clock (gameTrackerX.timeMult), each seen as one
# PSX frame (timeMult 4096, FX_Frames 1), several after a long frame, none
# when no tick is due; they are still drawn every frame. At 30 FPS nothing
# changes.
game_fixup(Game/FX.c
    FIND    "void FX_ProcessList(FXTracker *fxTracker)\n{\n    FX_PRIM *fxPrim;\n"
    REPLACE "static int port_fx_fixed_tick;\n\nstatic void FX_ProcessListOnce(FXTracker *fxTracker);\n\nvoid FX_ProcessList(FXTracker *fxTracker)\n{\n    extern int port_fps_locked(void);\n    unsigned long timeMult;\n    int ticks;\n\n    if (port_fps_locked())\n    {\n        FX_ProcessListOnce(fxTracker);\n        return;\n    }\n\n    FX_TimeCount += gameTrackerX.timeMult;\n\n    ticks = FX_TimeCount / 4096;\n\n    FX_TimeCount -= ticks << 12;\n\n    if (ticks > 4)\n    {\n        ticks = 4;\n    }\n\n    timeMult = gameTrackerX.timeMult;\n\n    gameTrackerX.timeMult = 4096;\n\n    port_fx_fixed_tick = 1;\n\n    while (ticks-- > 0)\n    {\n        FX_ProcessListOnce(fxTracker);\n    }\n\n    port_fx_fixed_tick = 0;\n\n    gameTrackerX.timeMult = timeMult;\n}\n\nstatic void FX_ProcessListOnce(FXTracker *fxTracker)\n{\n    FX_PRIM *fxPrim;\n")

game_fixup(Game/FX.c
    FIND    "    FX_TimeCount += gameTrackerX.timeMult;\n\n    FX_Frames = FX_TimeCount / 4096;\n\n    FX_TimeCount -= FX_Frames << 12;\n"
    REPLACE "    if (port_fx_fixed_tick)\n    {\n        FX_Frames = 1;\n    }\n    else\n    {\n        FX_TimeCount += gameTrackerX.timeMult;\n\n        FX_Frames = FX_TimeCount / 4096;\n\n        FX_TimeCount -= FX_Frames << 12;\n    }\n")

# ... and so did the spiral HUD: its shimmer, glow and changes of shape
# stepped once per frame drawn. They step once per 30-per-second tick.
game_fixup(Game/FX.c
    FIND    "    SPIRAL_COLOR = 0x3AFCFFD3;\n"
    REPLACE "    {\n        extern int port_hud_ticks(void);\n\n        port_spiral_ticks = port_hud_ticks();\n    }\n\n    SPIRAL_COLOR = 0x3AFCFFD3;\n")

game_fixup(Game/FX.c
    FIND    "++cnt > 80"
    REPLACE "(cnt += port_spiral_ticks) > 80")

game_fixup(Game/FX.c
    FIND    "            deg = (deg - 32) & 0xFFF;\n"
    REPLACE "            deg = (deg - (32 * port_spiral_ticks)) & 0xFFF;\n")

game_fixup(Game/FX.c
    FIND    "void FX_Health_Spiral(int number, int current_health, int max_health)\n{\n    int degchange;\n"
    REPLACE "void FX_Health_Spiral(int number, int current_health, int max_health)\n{\n    int degchange;\n\n    if (port_spiral_ticks == 0)\n    {\n        Spiral_Current = current_health;\n\n        Spiral_Max = max_health;\n        return;\n    }\n")

game_fixup(Game/FX.c
    FIND    "static long Spiral_Max = 100000;\n"
    REPLACE "static long Spiral_Max = 100000;\n\nstatic int port_spiral_ticks = 1;  /* the spiral's 30 Hz ticks this frame */\n")

# ... and so did texture animations, which follow the frame count: the
# water and other animated surfaces of the level, objects' animated textures
# (the warp gates' faces), and the wobble of some particles. They follow a
# frame count at 30 per second (port_frame30, gpu_hooks.c).
game_fixup(Game/GAMELOOP.c
    FIND    "    PIPE3D_AnimateTerrainTextures(terrain->aniList, gameTracker->frameCount, gameTracker->primPool, drawot);\n    PIPE3D_AnimateTerrainTextures(level->bgAniList, gameTracker->frameCount, gameTracker->primPool, drawot);\n"
    REPLACE "    {\n        extern unsigned long port_frame30(void);\n\n        PIPE3D_AnimateTerrainTextures(terrain->aniList, port_frame30(), gameTracker->primPool, drawot);\n        PIPE3D_AnimateTerrainTextures(level->bgAniList, port_frame30(), gameTracker->primPool, drawot);\n    }\n")

game_fixup(Game/PIPE3D.c
    FIND    "                    PIPE3D_AnimateTextures(instance->object->modelList[instance->currentModel]->aniTextures, gameTrackerX.frameCount);\n"
    REPLACE "                    {\n                        extern unsigned long port_frame30(void);\n\n                        PIPE3D_AnimateTextures(instance->object->modelList[instance->currentModel]->aniTextures, port_frame30());\n                    }\n")

game_fixup(Game/FX.c
    FIND    "rcos(gameTrackerX.frameCount * "
    REPLACE "rcos(port_frame30() * ")

game_fixup(Game/FX.c
    FIND    "static int port_fx_fixed_tick;\n"
    REPLACE "static int port_fx_fixed_tick;\n\nextern unsigned long port_frame30(void);\n")

# PsyCross turned VSync off while Backspace was held (a debug key of its
# own). Backspace opens the debug menu here, and with VSync pacing the
# frames (port_setup_vsync_pacing) the game would run unthrottled.
psycross_fixup(PsyX_main.cpp
    FIND    "\tif (nKey == SDL_SCANCODE_BACKSPACE)\n\t{\n\t\tif (down)\n\t\t\tg_skipSwapInterval = 1;\n\t\telse\n\t\t\tg_skipSwapInterval = 0;\n\t}\n"
    REPLACE "\t/* Backspace: the port's debug menu key, no longer VSync off */\n")

# A window made at the desktop's size (borderless: a size of 0 x 0) takes
# the size it was given.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\tg_window = SDL_CreateWindow(windowName, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, g_windowWidth, g_windowHeight, windowFlags);\n"
    REPLACE "\tg_window = SDL_CreateWindow(windowName, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, g_windowWidth, g_windowHeight, windowFlags);\n\n\tif (g_window != NULL)\n\t\tSDL_GetWindowSize(g_window, &g_windowWidth, &g_windowHeight);\n")

# ... and so did the levels' vertex animations (VM objects: rippling water,
# pulsing lights and pads, under3's warp gate circles, train8's pool): each
# steps its table once per call, once per frame. They step once per 30-per-
# second tick of game time (port_game_ticks, gpu_hooks.c).
game_fixup(Game/GAMELOOP.c
    FIND    "                    for (d = 0; d < 16; d++)\n                    {\n                        if (StreamTracker.StreamList[d].used == 2)\n                        {\n                            VM_ProcessVMObjectList_S(StreamTracker.StreamList[d].level, &theCamera);\n                        }\n                    }\n"
    REPLACE "                    {\n                        extern int port_game_ticks(long *accumulator);\n                        static long vmTicks;\n                        int ticks = port_game_ticks(&vmTicks);\n\n                        while (ticks-- > 0)\n                        {\n                            for (d = 0; d < 16; d++)\n                            {\n                                if (StreamTracker.StreamList[d].used == 2)\n                                {\n                                    VM_ProcessVMObjectList_S(StreamTracker.StreamList[d].level, &theCamera);\n                                }\n                            }\n                        }\n                    }\n")

# ... and so did the plane shift: its morph moves 20 of 1000 per frame.
game_fixup(Game/GAMELOOP.c
    FIND    "                if (gameTracker->gameData.asmData.MorphTime < 1000)\n                {\n                    MORPH_Continue();\n                }\n"
    REPLACE "                {\n                    extern int port_game_ticks(long *accumulator);\n                    static long morphTicks;\n                    int ticks = (gameTracker->gameData.asmData.MorphTime < 1000) ? port_game_ticks(&morphTicks) : 0;\n\n                    if (gameTracker->gameData.asmData.MorphTime >= 1000)\n                    {\n                        morphTicks = 0;\n                    }\n\n                    while ((ticks-- > 0) && (gameTracker->gameData.asmData.MorphTime < 1000))\n                    {\n                        MORPH_Continue();\n                    }\n                }\n")

# NULL read: walking into a warp gate whose destination is not loaded yet
# read that destination's unit (WarpRoomArray[].streamUnit) before checking
# it. On PSX that reads zeros and the check below returns; it is checked
# first (cathy62, walking into the gate before its destination appeared).
game_fixup(Game/SIGNAL.c
    FIND    "        newStreamID = WarpRoomArray[CurrentWarpNumber].streamUnit->StreamUnitID;\n"
    REPLACE "        if (WarpRoomArray[CurrentWarpNumber].streamUnit == NULL)\n        {\n            return 1;\n        }\n\n        newStreamID = WarpRoomArray[CurrentWarpNumber].streamUnit->StreamUnitID;\n")

# PsyCross's F4 (keyboard to the next controller port: the game then no
# longer answers), F5 and F6 (its own PGXP, not built here) give way to the
# port's video keys, with F7, F8, F9, F10 and F11 (video_hotkeys.c). F10
# saved VRAM.TGA in Debug builds; it does nothing now.
psycross_fixup(PsyX_main.cpp
    FIND    "\t\tcase SDL_SCANCODE_F4:\n\n\t\t\tg_activeKeyboardControllers++;\n\t\t\tg_activeKeyboardControllers = g_activeKeyboardControllers % 4;\n\n\t\t\tif (g_activeKeyboardControllers == 0)\n\t\t\t\tg_activeKeyboardControllers++;\n\n\t\t\teprintwarn(\"Active keyboard controller: %d\\n\", g_activeKeyboardControllers);\n\t\t\tbreak;\n\t\tcase SDL_SCANCODE_F5:\n\t\t\tg_cfg_pgxpTextureCorrection ^= 1;\n\t\t\tbreak;\n\t\tcase SDL_SCANCODE_F6:\n\t\t\tg_cfg_pgxpZBuffer ^= 1;\n\t\t\tbreak;\n"
    REPLACE "\t\tcase SDL_SCANCODE_F4:\n\t\tcase SDL_SCANCODE_F5:\n\t\tcase SDL_SCANCODE_F6:\n\t\tcase SDL_SCANCODE_F7:\n\t\tcase SDL_SCANCODE_F8:\n\t\tcase SDL_SCANCODE_F9:\n\t\tcase SDL_SCANCODE_F10:\n\t\tcase SDL_SCANCODE_F11:\n\t\t\tPsyX_PortVideoHotkey(nKey);\n\t\t\tbreak;\n")

psycross_fixup(PsyX_main.cpp
    FIND    "void PsyX_Sys_DoDebugKeys(int nKey, char down)\n{"
    REPLACE "extern \"C\" void PsyX_PortVideoHotkey(int scancode);\nextern \"C\" void PsyX_PortCycleDisplay(void);\nextern \"C\" void port_osd_note(const char *fmt, ...);\n\nvoid PsyX_Sys_DoDebugKeys(int nKey, char down)\n{")

# NULL read: a falling physical object realigned before its first frame
# had previous segment matrices (instance->oldMatrix). On PSX that reads
# zeros; the current matrix stands in (no movement yet).
game_fixup(Game/PHYSOBS.c
    FIND    "        mat = &instance->oldMatrix[i];\n"
    REPLACE "        mat = (instance->oldMatrix != NULL) ? &instance->oldMatrix[i] : &instance->matrix[i];\n")

# The shaders again, for dithering switched while playing (F9): it is
# compiled into them (NO_DITHERING).
psycross_fixup(render/PsyX_render.cpp
    FIND    "void GR_InitRG8LUT()\n"
    REPLACE "extern \"C\" void PsyX_PortRebuildShaders(void)\n{\n\tglUseProgram(0);\n\tg_PreviousShader = -1;\n\tg_lastBoundTexture = 0;\n\n\tglDeleteProgram(g_gpu_shader_4.shader);\n\tglDeleteProgram(g_gpu_shader_8.shader);\n\tglDeleteProgram(g_gpu_shader_16.shader);\n\tglDeleteProgram(g_gpu_shader_32_rgba.shader);\n\n\tGR_InitialisePSXShaders();\n}\n\nvoid GR_InitRG8LUT()\n")

# 60 FPS: looking around and aiming with the stick or keys turns a fixed
# amount each frame (RAZIEL_TurnHead); scaled to game time (port_game_step,
# gpu_hooks.c). The mouse turns by its own movement (input_hooks.c).
game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "void port_mouse_look(short *rotx, short *rotz);\n"
    REPLACE "void port_mouse_look(short *rotx, short *rotz);\nint port_game_step(int value, long *rest);\nstatic long port_look_rest[2];\n")

game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "        *rotx += gameTrackerX.controlData[0][4] / 8;\n        *rotz -= gameTrackerX.controlData[0][3] / 6;\n"
    REPLACE "        *rotx += port_game_step(gameTrackerX.controlData[0][4] / 8, &port_look_rest[0]);\n        *rotz -= port_game_step(gameTrackerX.controlData[0][3] / 6, &port_look_rest[1]);\n")

game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "        *rotx += gameTrackerX.controlData[0][4] / 4;\n        *rotz -= gameTrackerX.controlData[0][3] / 3;\n"
    REPLACE "        *rotx += port_game_step(gameTrackerX.controlData[0][4] / 4, &port_look_rest[0]);\n        *rotz -= port_game_step(gameTrackerX.controlData[0][3] / 3, &port_look_rest[1]);\n")

# 60 FPS: the Soul Reaver spins, grows and changes size a step each frame
# (_SoulReaverAnimate); stepped on 30-per-second ticks of game time instead
# (port_game_ticks), and its lightning keeps one random shape between
# ticks (port_reaver_seed), as the arm's rings flickered twice as fast.
game_fixup(Game/REAVER.c
    FIND    "    FX_SetReaverInstance(instance);\n\n    data->ReaverDeg += 256 + (rand() & 31);\n"
    REPLACE "    FX_SetReaverInstance(instance);\n\n    {\n    extern int port_game_ticks(long *accumulator);\n    extern unsigned int port_reaver_seed;\n    static long reaverTicks;\n    int ticks = port_game_ticks(&reaverTicks);\n\n    if (ticks > 0)\n    {\n        port_reaver_seed = rand();\n    }\n\n    while (ticks-- > 0)\n    {\n    data->ReaverDeg += 256 + (rand() & 31);\n")

game_fixup(Game/REAVER.c
    FIND    "    if (((unsigned char)data->ReaverOn == 1) && (data->ReaverScale > 0))\n"
    REPLACE "    }\n    }\n\n    if (((unsigned char)data->ReaverOn == 1) && (data->ReaverScale > 0))\n")

# ... and that step also sets the colours. A new reaver can be drawn before its
# first step, and the high byte of an unset colour changes the quads of its
# glow into other GPU commands (FX_SoulReaverBlade). One of them moved a part of
# video memory over the room's textures after "Load game".
game_fixup(Game/REAVER.c
    FIND    "        data->ReaverDeg = 0;\n"
    REPLACE "        data->ReaverDeg = 0;\n        data->ReaverBladeColor = 0;\n        data->ReaverBladeGlowColor = 0;\n        data->ReaverGlowColor = 0;\n")

game_fixup(Game/FX.c
    FIND    "        FX_SoulReaverWinding(FX_reaver_instance, primPool, ot, wcTransform);\n        FX_SoulReaverBlade(FX_reaver_instance, ot);\n"
    REPLACE "        extern unsigned int port_reaver_seed;\n        unsigned int next = rand();\n\n        srand(port_reaver_seed);\n        FX_SoulReaverWinding(FX_reaver_instance, primPool, ot, wcTransform);\n        FX_SoulReaverBlade(FX_reaver_instance, ot);\n        srand(next);\n"
)

# "Disable Cutscene Letterboxing" (port_no_letterbox, main_hooks.c): the
# black bars over the top and bottom 30 lines while a cutscene plays
# (GlobalSave->flags 0x1), and their fade in and out (wipe type 11), are
# left out; the game still sets and clears the flag.
game_fixup(Game/GAMELOOP.c
    FIND    "void GAMELOOP_HandleScreenWipes(unsigned long **drawot)\n{\n"
    REPLACE "int port_no_letterbox(void);\n\nvoid GAMELOOP_HandleScreenWipes(unsigned long **drawot)\n{\n")

game_fixup(Game/GAMELOOP.c
    FIND    "    if ((GlobalSave->flags & 0x1))\n    {\n        DRAW_FlatQuad(&gameTrackerX.wipeColor, 0, 0, 512, 0, 0, 30,"
    REPLACE "    if ((GlobalSave->flags & 0x1) && !port_no_letterbox())\n    {\n        DRAW_FlatQuad(&gameTrackerX.wipeColor, 0, 0, 512, 0, 0, 30,")

game_fixup(Game/GAMELOOP.c
    FIND    "            DRAW_TranslucentQuad(0, 0, 512, 0, 0, 30, 512, 30, (short)temp, (short)temp, (short)temp, 2, primPool, drawot);\n            DRAW_TranslucentQuad(0, 210, 512, 210, 0, 240, 512, 240, (short)temp, (short)temp, (short)temp, 2, primPool, drawot);\n"
    REPLACE "            if (!port_no_letterbox())\n            {\n                DRAW_TranslucentQuad(0, 0, 512, 0, 0, 30, 512, 30, (short)temp, (short)temp, (short)temp, 2, primPool, drawot);\n                DRAW_TranslucentQuad(0, 210, 512, 210, 0, 240, 512, 240, (short)temp, (short)temp, (short)temp, 2, primPool, drawot);\n            }\n")

# The debug menu's key (Square + Circle, or Backspace) while the pause menu
# is up went straight back to running in the middle of the paused frame,
# whose saved display list was then drawn without end: the window froze.
# It does nothing there now (port_debug_key_pressed still runs each frame).
# Nor while Raziel stands in a warp gate choosing a destination (the menu
# opened then crashed the game), nor during an in-engine cutscene (Raziel's
# control taken away and the camera on a cinematic path).
game_fixup(Game/GAMELOOP.c
    FIND    "        if ((((controlCommand[1] & 0x60) == 0x60) && (!(controlCommand[0] & 0xF))) || port_debug_key_pressed())\n"
    REPLACE "        if (((((controlCommand[1] & 0x60) == 0x60) && (!(controlCommand[0] & 0xF))) || port_debug_key_pressed()) && (gameTrackerX.gameMode != 6) && (WARPGATE_IsWarpgateInUse() == 0) && !(((gameTrackerX.gameFlags & 0x10) != 0) && (theCamera.mode == 5)))\n")

# 60 FPS: Constrict. Raziel's path is sampled on 30-per-second game ticks
# (ProcessConstrict, gameFramePassed), and the sample that closes a circle
# sets constrictFlag 0x20 until the next one. Each enemy in the circle then
# steps its constrictAngle once per frame (UpdateEngagementList): at 1 the
# red ribbon starts, at 2 the constrict ends and hits. At 60 FPS 0x20 lasts
# two frames, so the ribbon was deleted the frame after it started, before
# an effects tick gave it any faces: no ribbon and no closing flash. The
# step now waits for a game tick, as at 30 FPS, where one passes every frame.
game_fixup(Game/RAZIEL/SENSES.c
    FIND    "        if ((Raziel.constrictFlag & 0x20))\n        {\n            VECTOR in;\n"
    REPLACE "        if ((Raziel.constrictFlag & 0x20) && (gameTrackerX.gameFramePassed != 0))\n        {\n            VECTOR in;\n")

# 60 FPS: an animation's root motion (how far it moves its instance) came
# frame by frame from G2Anim_GetRootMotionOverInterval, which rounds down
# each part of a key it covers. At 30 FPS a frame is a whole key; at 60
# each key is split in two and the rounding added up, so a pushed block
# fell short and ResetOrientation snapped it onto the grid at the end
# (a jump). Unlocked, each frame's motion is the difference of the motion
# from the start of the animation to now and to the last frame, which adds
# up to the same total as at 30 FPS. Not for interpolated blends.
game_fixup(Game/G2/ANIMG2.c
    FIND    "    if (elapsedTime > storedTime)\n    {\n        G2Anim_GetRootMotionOverInterval(anim, storedTime, elapsedTime, vector);\n    }\n"
    REPLACE "    if (elapsedTime > storedTime)\n    {\n        extern int port_fps_locked(void);\n\n        if (!port_fps_locked() && ((anim->section[0].interpInfo == NULL) || (anim->section[0].interpInfo->stateBlockList == NULL)))\n        {\n            G2SVector3 toNow;\n            G2SVector3 toStored;\n\n            G2Anim_GetRootMotionFromTimeForDuration(anim, 0, elapsedTime, &toNow);\n            G2Anim_GetRootMotionFromTimeForDuration(anim, 0, storedTime, &toStored);\n\n            vector->x = toNow.x - toStored.x;\n            vector->y = toNow.y - toStored.y;\n            vector->z = toNow.z - toStored.z;\n        }\n        else\n        {\n            G2Anim_GetRootMotionOverInterval(anim, storedTime, elapsedTime, vector);\n        }\n    }\n")

# Paused, GAMELOOP_DrawSavedOT redraws the saved frame and flips bit 4 of
# each polygon's texture page with the draw page (the PSX's two display
# buffers sit in different halves of VRAM). A Dreamcast model's texture
# page (bit 15, the port's texture number in the low bits: dc_models.c)
# then named another texture, or none, and VRAM's (the font) was drawn on
# Raziel every other frame. Those pages are left alone.
game_fixup(Game/GAMELOOP.c
    FIND    "            if ((tpage & 0xF) < 8)\n"
    REPLACE "            if (((tpage & 0xF) < 8) && !(tpage & 0x8000))\n")

# Polygons textured from the buffer being drawn (the see-through urn Raziel
# aims to throw is drawn as the picture behind it): on the first such
# polygon, what is collected so far is drawn and the part of the window it
# reads is copied into that buffer's place in VRAM (port/psycross/psyx_port.cpp,
# PsyX_PortReadsDrawBuffer); again for a later one if other polygons were
# collected in between (every polygon is reported, untextured ones as -1).
# These polygons are batches of their own (portReads).
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "static void AddSplit(bool semiTrans, bool textured)\n{\n\tint tpage = activeDrawEnv.tpage;\n"
    REPLACE "extern \"C\" int PsyX_PortReadsDrawBuffer(int tpage, const RECT16 *clip);\nextern \"C\" void PsyX_PortStoreWindowToVRAM(int x, int y, int w, int h);\nvoid DrawAllSplits();\nvoid GR_UpdateVRAM();\n\nstatic void AddSplit(bool semiTrans, bool textured)\n{\n\tconst int portReads = g_DrawPrimMode ? 0 : PsyX_PortReadsDrawBuffer(textured ? activeDrawEnv.tpage : -1, &activeDrawEnv.clip);\n\n\tif (portReads == 2)\n\t{\n\t\tGPUDrawSplit& lastSplit = g_splits[g_splitIndex];\n\t\tlastSplit.numVerts = g_vertexIndex - lastSplit.startVertex;\n\n\t\tDrawAllSplits();\n\t\tPsyX_PortStoreWindowToVRAM(activeDrawEnv.clip.x, activeDrawEnv.clip.y, activeDrawEnv.clip.w, activeDrawEnv.clip.h);\n\t\tGR_UpdateVRAM();\n\t}\n\n\tint tpage = activeDrawEnv.tpage;\n")

# Batches with depths, those that read the draw buffer, and the others, after
# the other changes to AddSplit
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "static void AddSplit(bool semiTrans, bool textured)\n{\n"
    REPLACE "static void AddSplit(bool semiTrans, bool textured, const void* corner = NULL)\n{\n\tconst int portDepth = (corner != NULL) ? port_depth_has(corner) : 0;\n\tconst int portFade = (portDepth && semiTrans) ? port_depth_fade(corner) : 0;\n\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\n\tint\t\t\t\tportFilter;"
    REPLACE "\n\tbool\t\t\tportReads;\t// textured from the draw buffer\n\tint\t\t\t\tportDepth;\t// drawn with the depth buffer\n\tint\t\t\t\tportFade;\t// how much of the picture behind stays, 0: not used\n\tint\t\t\t\tportFilter;")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\t\tcurSplit.portFilter == portFilter)\n"
    REPLACE "\t\tcurSplit.portReads == (portReads != 0) &&\n\t\tcurSplit.portDepth == portDepth &&\n\t\tcurSplit.portFade == portFade &&\n\t\tcurSplit.portFilter == portFilter)\n")

psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "\tsplit.portFilter = portFilter;\n"
    REPLACE "\tsplit.portFilter = portFilter;\n\tsplit.portReads = (portReads != 0);\n\tsplit.portDepth = portDepth;\n\tsplit.portFade = portFade;\n")


# The primitive being added, for the texture coordinates a polygon textured
# from the draw buffer reads: only that part of the window is copied
# (port/psycross/psyx_port.cpp, PsyX_PortReadsDrawBuffer).
psycross_fixup(gpu/PsyX_GPU.cpp
    FIND    "int ParsePrimitive(P_TAG* polyTag)\n{\n\tconst int primType = polyTag->code & 0xF0;\n"
    REPLACE "extern \"C\" void PsyX_PortNotePrim(const void *prim);\n\nint ParsePrimitive(P_TAG* polyTag)\n{\n\tPsyX_PortNotePrim(polyTag);\n\n\tconst int primType = polyTag->code & 0xF0;\n")

# The vertex buffer was rewritten from its start for each batch of a frame
# drawn: while the GPU had not yet drawn the batch before, the driver kept
# the game waiting. A frame is drawn in one batch, but in several when
# polygons read the frame (above): some 140 for the warp gate's rings while
# it changes destination, a slowdown, worse antialiased. The buffer is given
# new storage each time (orphaned), so nothing waits for the last one.
psycross_fixup(render/PsyX_render.cpp
    FIND    "\tglBufferSubData(GL_ARRAY_BUFFER, 0, num_vertices * sizeof(GrVertex), vertices);\n"
    REPLACE "\tglBufferData(GL_ARRAY_BUFFER, sizeof(GrVertex) * MAX_VERTEX_BUFFER_SIZE, NULL, GL_DYNAMIC_DRAW);\n\tglBufferSubData(GL_ARRAY_BUFFER, 0, num_vertices * sizeof(GrVertex), vertices);\n")

# Raziel's shadow is a fan of ten triangles around his feet, each sorted
# by its own average depth. A far one could sort behind the floor polygon
# under it, which was then drawn over it: a triangle missing from the
# shadow while walking. No shadow triangle sorts farther than the shadow's
# centre (its first vertex, under his feet), so the floor never covers
# it; the near ones keep their place in front of his feet.
game_fixup(Game/DRAW.c
    FIND    "            gte_stotz(&otz);\n\n            if ((otz >= 64) && (otz < 3072))\n            {\n                gte_stsxy3(&sg3->x0, &sg3->x1, &sg3->x2);"
    REPLACE "            gte_stotz(&otz);\n\n            {\n                long z0, z1, z2;\n                long centreOtz;\n\n                gte_stsz3(&z0, &z1, &z2);\n\n                if ((z0 + z1 + z2) > 0)\n                {\n                    centreOtz = (otz * 3 * z0) / (z0 + z1 + z2);\n\n                    if (otz > centreOtz)\n                    {\n                        otz = centreOtz;\n                    }\n                }\n            }\n\n            if ((otz >= 64) && (otz < 3072))\n            {\n                gte_stsxy3(&sg3->x0, &sg3->x1, &sg3->x2);")

# QoLs: "Disable respawning enemies in block puzzles" (port/src/qol.c) marks
# the Zephonim (wallcr) of cathy13, cathy59 and cathy60 as not respawning.
game_fixup(Game/MONSTER/MONLIB.c
    FIND    "void MON_ProcessIntro(Instance *instance)\n{\n"
    REPLACE "void port_qol_monster_intro(Instance *instance);\n\nvoid MON_ProcessIntro(Instance *instance)\n{\n")
game_fixup(Game/MONSTER/MONLIB.c
    FIND    "    MonsterAttributes *ma;\n\n    initialBehavior = -1;\n"
    REPLACE "    MonsterAttributes *ma;\n\n    port_qol_monster_intro(instance);\n\n    initialBehavior = -1;\n")

# Alt+Enter (either Alt) cycles the display: Fullscreen, Windowed, Borderless
# (video_hotkeys.c), in place of PsyCross's right Alt+Enter between a window
# and borderless; Start (Enter) is not pressed with it.
psycross_fixup(PsyX_main.cpp
    FIND    "\t\t\t\t\tif (g_altKeyState && event.type == SDL_KEYDOWN)\n\t\t\t\t\t{\n\t\t\t\t\t\tint fullscreen = SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN > 0;\n\n\t\t\t\t\t\tSDL_SetWindowFullscreen(g_window, fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);\n\n\t\t\t\t\t\tSDL_GetWindowSize(g_window, &g_windowWidth, &g_windowHeight);\n\t\t\t\t\t\tGR_ResetDevice();\n\t\t\t\t\t}\n\t\t\t\t\tbreak;\n"
    REPLACE "\t\t\t\t\tif ((SDL_GetModState() & KMOD_ALT) && event.type == SDL_KEYDOWN && !event.key.repeat)\n\t\t\t\t\t{\n\t\t\t\t\t\tPsyX_PortCycleDisplay();\n\t\t\t\t\t}\n\t\t\t\t\tbreak;\n")
psycross_fixup(PsyX_main.cpp
    FIND    "extern void GR_ResetDevice();\n"
    REPLACE "extern void GR_ResetDevice();\nextern \"C\" void PsyX_PortCycleDisplay(void);\n#include \"port/software.h\"\n")
psycross_fixup(pad/PsyX_pad.cpp
    FIND    "\tif (g_sdlKeyboardState[mapping.kc_start])//START\n"
    REPLACE "\tif (g_sdlKeyboardState[mapping.kc_start] && !(SDL_GetModState() & KMOD_ALT))//START\n")

# The note in the upper left corner (osd.c) for PsyCross's own keys that do
# something: F3 always, F12 when screenshots are built in, F1 and F2 in
# Debug builds. Its F10 (VRAM.TGA, Debug builds) is gone.
psycross_fixup(PsyX_main.cpp
    FIND    "\t\t\teprintwarn(\"wireframe mode: %d\\n\", g_dbg_wireframeMode);\n"
    REPLACE "\t\t\tport_osd_note(\"Wireframe: %s\", g_dbg_wireframeMode ? \"on\" : \"off\");\n")
psycross_fixup(PsyX_main.cpp
    FIND    "\t\t\teprintwarn(\"textureless mode: %d\\n\", g_dbg_texturelessMode);\n"
    REPLACE "\t\t\tport_osd_note(\"Textureless: %s\", g_dbg_texturelessMode ? \"on\" : \"off\");\n")
psycross_fixup(PsyX_main.cpp
    FIND    "\t\tcase SDL_SCANCODE_F10:\n\t\t\teprintwarn(\"saving VRAM.TGA\\n\");\n\t\t\tGR_SaveVRAM(\"VRAM.TGA\", 0, 0, VRAM_WIDTH, VRAM_HEIGHT, 1);\n\t\t\tbreak;\n"
    REPLACE "")
psycross_fixup(PsyX_main.cpp
    FIND    "\t\t\teprintwarn(\"Saving screenshot...\\n\");\n"
    REPLACE "\t\t\tport_osd_note(\"Screenshot saved\");\n")
psycross_fixup(PsyX_main.cpp
    FIND    "\t\t\teprintwarn(\"filtering mode: %d\\n\", g_cfg_bilinearFiltering);\n"
    REPLACE "\t\t\tport_osd_note(\"Filtering: %s\", g_port_software ? \"not with the Software renderer\" : g_cfg_bilinearFiltering ? \"Bilinear\" : \"Off\");\n")
game_fixup(Game/FONT.c
    FIND    "void FONT_Flush()\n{\n    long i;\n    FontChar *fontChar;\n\n"
    REPLACE "void port_osd_draw(void);\n\nvoid FONT_Flush()\n{\n    long i;\n    FontChar *fontChar;\n\n    port_osd_draw();\n\n")

# QoLs: "Add health and energy rechargers in Underworld" (port/src/qol.c):
# the rechargers of the modded under1 come in hidden until Kain's scene in
# pillars1 has shown that area's own, and follow that state each frame.
game_fixup(Game/INSTANCE.c
    FIND    "Instance *INSTANCE_IntroduceInstance(Intro *intro, short streamUnitID)\n{\n"
    REPLACE "void port_qol_introduce(Intro *intro, short streamUnitID);\n\nInstance *INSTANCE_IntroduceInstance(Intro *intro, short streamUnitID)\n{\n")
game_fixup(Game/INSTANCE.c
    FIND    "    attachInst = NULL;\n\n    if (INSTANCE_Introduced(intro, streamUnitID) == 0)\n"
    REPLACE "    attachInst = NULL;\n\n    port_qol_introduce(intro, streamUnitID);\n\n    if (INSTANCE_Introduced(intro, streamUnitID) == 0)\n")
game_fixup(Game/GAMELOOP.c
    FIND    "    DEBUG_Draw(gameTracker, drawot);\n"
    REPLACE "    {\n        extern void port_qol_frame(void);\n\n        port_qol_frame();\n    }\n\n    DEBUG_Draw(gameTracker, drawot);\n")


# Earlier areas (port/src/mod_files.c): a prototype's map that the July build
# lacks has no bigfile directory; it gets another map's of its area instead of
# "Could not read directory hash".
game_fixup(Game/LOAD3D.c
    FIND    "int LOAD_ChangeDirectoryByID(int id)\n{"
    REPLACE "int port_earlier_directory(int id, const BigFileDirEntry *list, int count);\n\nint LOAD_ChangeDirectoryByID(int id)\n{")
game_fixup(Game/LOAD3D.c
    FIND    "                if (id == loadStatus.bigFile.subDirList[i].streamUnitID)\n"
    REPLACE "                if ((id == loadStatus.bigFile.subDirList[i].streamUnitID) ||\n                    (i == port_earlier_directory(id, loadStatus.bigFile.subDirList, loadStatus.bigFile.numSubDirs)))\n")

# A fatal error (only drawn on screen, where the game then stops) goes to the
# log too.
game_fixup(Game/DEBUG.c
    FIND    "    vsprintf(msg, fmt, ap);\n    FONT_Print(msg);\n"
    REPLACE "    vsprintf(msg, fmt, ap);\n    printf(\"[rewraithed] fatal error: %s\\n\", msg);\n    fflush(stdout);\n    FONT_Print(msg);\n")

# MulMatrix/MulMatrix2 multiplied into a local matrix and copied all of it
# back, its translation too, which was never set: whatever was on the stack
# replaced the result's translation. PsyQ's write only the rotation. A
# pushed block's root matrix goes through MulMatrix2 (its ADD_WORLDROT
# controller, ANMCTRLR.c), so it took its position from the stack and
# vanished; in the release, whose stack differs, every time.
psycross_fixup(psx/LIBGTE.C
    FIND    "	gte_MulMatrix0(m0, m1, &tmp);\n\n	*m0 = tmp;\n"
    REPLACE "	gte_MulMatrix0(m0, m1, &tmp);\n\n	{ int i; for (i = 0; i < 9; i++) (&m0->m[0][0])[i] = (&tmp.m[0][0])[i]; }\n")

psycross_fixup(psx/LIBGTE.C
    FIND    "	gte_MulMatrix0(m0, m1, &tmp);\n\n	*m1 = tmp;\n"
    REPLACE "	gte_MulMatrix0(m0, m1, &tmp);\n\n	{ int i; for (i = 0; i < 9; i++) (&m1->m[0][0])[i] = (&tmp.m[0][0])[i]; }\n")

# -uncut: the warp gates of the Undercity (undrct23) and Kain's Retreat
# (retreat9), Lost Levels (the launcher's Load Lost Levels converts them), as
# the last destinations, after the Chronoplast's as in the story. The table
# gets them as a 15th and 16th room (no save keeps an index),
# port_warp_count (warpgate_hooks.c) says if they count, and a gate in a
# room the table lacks no longer loops forever looking for it. The header
# still declares the 14-room table: the files that use it get the 16-room
# one through a define.
game_fixup(Game/STREAM.c
    FIND    "WarpRoom WarpRoomArray[14] = {"
    REPLACE "long port_warp_count(void);\n#define WarpRoomArray port_warp_rooms\nWarpRoom port_warp_rooms[16] = {")
game_fixup(Game/STREAM.c
    FIND    "    {\"chrono17\", NULL},\n};"
    REPLACE "    {\"chrono17\", NULL},\n    {\"undrct23\", NULL},\n    {\"retreat9\", NULL},\n};")
game_fixup(Game/STREAM.c
    FIND    "    for (i = 0; i < 14; i++)\n    {\n        if (strcmpi(WarpRoomArray[i].name, name) == 0)"
    REPLACE "    for (i = 0; i < port_warp_count(); i++)\n    {\n        if (strcmpi(WarpRoomArray[i].name, name) == 0)")
game_fixup(Game/STREAM.c
    FIND    "    for (n = 13; n >= 0; n--)\n    {\n        WarpRoomArray[n].streamUnit = NULL;"
    REPLACE "    for (n = 15; n >= 0; n--)\n    {\n        WarpRoomArray[n].streamUnit = NULL;")
game_fixup(Game/STREAM.c
    FIND    "CurrentWarpNumber = (CurrentWarpNumber + 1) % 14;"
    REPLACE "CurrentWarpNumber = (CurrentWarpNumber + 1) % port_warp_count();")
game_fixup(Game/STREAM.c
    FIND    "CurrentWarpNumber = 13;"
    REPLACE "CurrentWarpNumber = port_warp_count() - 1;")
# the room the gate is in, if the table lacks it: none to come back to
game_fixup(Game/STREAM.c
    FIND    "            while (strcmpi(gameTrackerX.baseAreaName, WarpRoomArray[CurrentWarpNumber].name) != 0)\n            {"
    REPLACE "            while ((WARPGATE_GetWarpRoomIndex(gameTrackerX.baseAreaName) >= 0) && (strcmpi(gameTrackerX.baseAreaName, WarpRoomArray[CurrentWarpNumber].name) != 0))\n            {")
game_fixup(Game/COLLIDE.c
    FIND    "StreamUnit *COLLIDE_CameraWithStreamSignals(Camera *camera)\n"
    REPLACE "extern WarpRoom port_warp_rooms[16];\n#define WarpRoomArray port_warp_rooms\n\nStreamUnit *COLLIDE_CameraWithStreamSignals(Camera *camera)\n")
game_fixup(Game/SIGNAL.c
    FIND    "long SIGNAL_HandleStreamLevel(Instance *instance, Signal *signal)\n"
    REPLACE "extern WarpRoom port_warp_rooms[16];\n#define WarpRoomArray port_warp_rooms\n\nlong SIGNAL_HandleStreamLevel(Instance *instance, Signal *signal)\n")
# The camera crossing a warp gate whose destination isn't loaded (left
# active after leaving the room and coming back; the Lost Levels' Undercity
# gate stands where the camera can cross it): as an inactive gate, not a
# null read.
game_fixup(Game/COLLIDE.c
    FIND    "                        cameraStreamID = WarpRoomArray[number].streamUnit->StreamUnitID;\n"
    REPLACE "                        cameraStreamID = (WarpRoomArray[number].streamUnit != NULL) ? WarpRoomArray[number].streamUnit->StreamUnitID : 0;\n")

# RetroAchievements (port/src/achievements.c): the set reads Raziel and his
# engaged instances, which are static here, and goes off for the session once
# a pause-menu cheat code is entered.
game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "static EngagedInstance EngagedList[15];\n"
    REPLACE "static EngagedInstance EngagedList[15];\n\nvoid *port_ra_raziel(void)\n{\n    return &Raziel;\n}\n\nvoid *port_ra_engaged(void)\n{\n    return EngagedList;\n}\n")

game_fixup(Game/DEBUG.c
    FIND    "            if (cheatTriggered != 0)\n            {\n"
    REPLACE "            if (cheatTriggered != 0)\n            {\n                extern void port_achievements_cheat(void);\n\n                port_achievements_cheat();\n\n"
)

# The set also needs to see Raziel in a room before the room's scripts run. They
# can raise a flag in the frame in which he comes in.
game_fixup(Game/GAMELOOP.c
    FIND    "STREAM_MoveIntoNewStreamUnit();\n"
    REPLACE "STREAM_MoveIntoNewStreamUnit();\n\n                {\n                    extern void port_achievements_frame(void);\n\n                    port_achievements_frame();\n                }\n")

# The world map (port/src/world_map.c): an entry of the pause menu, and the places
# that Raziel has been to.
game_fixup(Game/MENU/MENUDEFS.c
    FIND    "do_save_menu, 0, localstr_get(LOCALSTR_save_game));\n"
    REPLACE "do_save_menu, 0, localstr_get(LOCALSTR_save_game));\n\n        {\n            extern int port_world_map_ready(void);\n            extern int port_world_map_page(void *gt, int index);\n\n            if (port_world_map_ready())\n            {\n                menu_item(((GameTracker *)gt)->menu, do_push_menu, (long)port_world_map_page, \"map\");\n            }\n        }\n\n")

game_fixup(Game/GAMELOOP.c
    FIND    "STREAM_MoveIntoNewStreamUnit();"
    REPLACE "STREAM_MoveIntoNewStreamUnit();\n\n                {\n                    extern void port_world_map_visit(void);\n\n                    port_world_map_visit();\n                }")

# The number of the glyph energy is text, so it would be in front of the map.
game_fixup(Game/GAMELOOP.c
    FIND    "\n        HUD_Draw();"
    REPLACE "\n        extern int port_world_map_covers(void);\n\n        if (!port_world_map_covers())\n        {\n            HUD_Draw();\n        }")

# rewraithed.log: Psy-X opens it again when the window is made ("wb"), which
# cut off what the port had printed before (port_start_logging), and the two
# then overwrote each other's lines. Both append now.
psycross_fixup(PsyX_main.cpp
    FIND    "\tg_logStream = fopen(appLogFilename, \"wb\");\n"
    REPLACE "\tg_logStream = fopen(appLogFilename, \"ab\");\n")

# QoLs: Reaver dynamic lighting (port/src/qol.c). Instance removal
# already clears any light owned by the instance in INSTANCE_ReallyRemoveInstance.
game_fixup(Game/REAVER.c
    FIND    "static short FireReaverFlag;\n"
    REPLACE "void port_qol_reaver_light(Instance *instance);\n\nstatic short FireReaverFlag;\n")
game_fixup(Game/REAVER.c
    FIND    "    _SoulReaverAnimate(instance);"
    REPLACE "    _SoulReaverAnimate(instance);\n    port_qol_reaver_light(instance);")

# Update the separate projectile light after the physical object update.
game_fixup(Game/PHYSOBS.c
    FIND    "            PhysicsMove(instance, &instance->position, gameTracker->timeMult);\n        }\n    }"
    REPLACE "            PhysicsMove(instance, &instance->position, gameTracker->timeMult);\n        }\n    }\n\n    {\n        extern void port_qol_reaver_projectile_light(Instance *instance);\n\n        port_qol_reaver_projectile_light(instance);\n    }")

# Release the projectile light on instance removal or pool reset.
game_fixup(Game/INSTANCE.c
    FIND    "    EVENT_RemoveInstanceFromInstanceList(instance);"
    REPLACE "    extern void port_qol_clear_projectile_light(Instance *instance);\n\n    port_qol_clear_projectile_light(instance);\n    EVENT_RemoveInstanceFromInstanceList(instance);")
game_fixup(Game/INSTANCE.c
    FIND    "void INSTANCE_InitInstanceList(InstanceList *list, InstancePool *pool)\n{\n    long i;\n\n"
    REPLACE "void INSTANCE_InitInstanceList(InstanceList *list, InstancePool *pool)\n{\n    extern void port_qol_clear_projectile_light(Instance *instance);\n    long i;\n\n    port_qol_clear_projectile_light(NULL);\n\n")

# Give impact embers a light through their sprite callbacks, and tint the
# prototype reavers' sprites.
game_fixup(Game/FX.c
    FIND    "            currentParticle->fxprim_process = FX_AttachedParticlePrimProcess;\n        }"
    REPLACE "            currentParticle->fxprim_process = FX_AttachedParticlePrimProcess;\n        }\n\n        {\n            extern void port_qol_bind_reaver_ember(Instance *instance, FXParticle *emitter);\n\n            port_qol_bind_reaver_ember(instance, currentParticle);\n        }")

# Let a nearer projectile or ember light replace the game's nearest light.
game_fixup(Game/LIGHT3D.c
    FIND    "    if (li != NULL)\n    {\n        dist = li->radius - dist;"
    REPLACE "    {\n        extern LightInstance *port_qol_nearest_light(Instance *instance, LightInstance *light, long *distance);\n\n        li = port_qol_nearest_light(instance, li, &dist);\n    }\n\n    if (li != NULL)\n    {\n        dist = li->radius - dist;")

# -uncut: day and night (port/src/uncut_daylight.c). Each hook does nothing
# without -uncut.
#
# The light changes in the loaded units with the clock, and in a unit that
# loads. The plane shift starts from full light, so it needs the light too.
game_fixup(Game/GAMELOOP.c
    FIND    "            GAMELOOP_CalcGameTime();\n"
    REPLACE "            GAMELOOP_CalcGameTime();\n\n            {\n                extern void port_daylight_update(void);\n\n                port_daylight_update();\n            }\n")
game_fixup(Game/STREAM.c
    FIND    "        MORPH_UpdateNormals(level);\n    }\n\n    STREAM_ConnectStream(streamUnit);\n"
    REPLACE "        MORPH_UpdateNormals(level);\n    }\n\n    {\n        extern void port_daylight_load(StreamUnit *unit);\n\n        port_daylight_load(streamUnit);\n    }\n\n    STREAM_ConnectStream(streamUnit);\n")
game_fixup(Game/STREAM.c
    FIND    "                b1 = (mc->morphColor15 >> 7) & 0xF8;\n"
    REPLACE "                b1 = (mc->morphColor15 >> 7) & 0xF8;\n\n                {\n                    extern void port_daylight_tint(Level *level, long *r, long *g, long *b);\n\n                    port_daylight_tint(BaseLevel, &r0, &g0, &b0);\n                }\n")
game_fixup(Game/STREAM.c
    FIND    "            v->b0 = (v->rgb15 >> 7) & 0xF8;\n"
    REPLACE "            v->b0 = (v->rgb15 >> 7) & 0xF8;\n\n            {\n                extern int port_daylight_vertex(Level *level, TVertex *v);\n\n                port_daylight_vertex(BaseLevel, v);\n            }\n")
game_fixup(Game/STREAM.c
    FIND    "            MORPH_DoStep(&StreamTracker.StreamList[i], StreamTracker.StreamList[i].baseAreaName);\n"
    REPLACE "            MORPH_DoStep(&StreamTracker.StreamList[i], StreamTracker.StreamList[i].baseAreaName);\n\n            {\n                extern void port_daylight_shift(Level *level);\n\n                port_daylight_shift(StreamTracker.StreamList[i].level);\n            }\n")

# At dawn and dusk the game does not round the background outdoors. The open
# rooms get the same. Only -uncut sets the unit flag 0x8000.
game_fixup(Game/GAMELOOP.c
    FIND    "(!(level->unitFlags & 0x2)))"
    REPLACE "(!(level->unitFlags & 0x8002)))")

# The sun burns vampires, and keeps them out of its light, by day only.
game_fixup(Game/MONSTER/MONLIB.c
    FIND    "        if ((!(bsp->flags & 0x8)) && (((level->unitFlags & 0x2)) || ((bsp->flags & 0x50))))\n"
    REPLACE "        extern int port_daylight_sun(void);\n\n        if (port_daylight_sun() && (!(bsp->flags & 0x8)) && (((level->unitFlags & 0x2)) || ((bsp->flags & 0x50))))\n")

# The music's extra variable selects the night mix outdoors.
game_fixup(Game/RAZIEL/RAZIEL.c
    FIND    "    RAZIEL_SetInteractiveMusic(SOUND_MODIFIER_EXTRA_MUSIC, level->unitFlags & 0x4000);\n"
    REPLACE "    {\n        extern long port_daylight_music(Level *level);\n\n        RAZIEL_SetInteractiveMusic(SOUND_MODIFIER_EXTRA_MUSIC, port_daylight_music(level));\n    }\n")

# The save keeps the time of day. A new game starts at noon, because its save
# is empty.
game_fixup(Game/SAVEINFO.c
    FIND    "    GlobalSave->currentTime = (unsigned long)gameTrackerX.currentTime;\n"
    REPLACE "    GlobalSave->currentTime = (unsigned long)gameTrackerX.currentTime;\n\n    {\n        extern void port_daylight_save(void);\n\n        port_daylight_save();\n    }\n")
game_fixup(Game/SAVEINFO.c
    FIND    "        gameTrackerX.currentTime = GlobalSave->currentTime;\n"
    REPLACE "        gameTrackerX.currentTime = GlobalSave->currentTime;\n\n        {\n            extern void port_daylight_restore(void);\n\n            port_daylight_restore();\n        }\n")
game_fixup(Game/SAVEINFO.c
    FIND    "    GlobalSave->CurrentBirthID = 8192;\n"
    REPLACE "    GlobalSave->CurrentBirthID = 8192;\n\n    {\n        extern void port_daylight_restore(void);\n\n        port_daylight_restore();\n    }\n")

# -uncut: the menu lists and makes saves with another name, so a save of retail and one
# of -uncut stay apart (port/src/uncut_saves.c).
if(GAME_VERSION STREQUAL "RETAIL")
    game_fixup(Overlays/mcardx/mcardx.c
        FIND    "int func_88002164(char *name)\n{\n\treturn strncmp(D_88005824[localstr_get_language()], name, 12) == 0;\n"
        REPLACE "const char *port_save_id(const char *id);\n\nint func_88002164(char *name)\n{\n\treturn strncmp(port_save_id(D_88005824[localstr_get_language()]), name, 12) == 0;\n")
    game_fixup(Overlays/mcardx/mcardx.c
        FIND    "*(mcardx_id_t *)D_88005824[language];"
        REPLACE "*(mcardx_id_t *)port_save_id(D_88005824[language]);")
endif()

# -uncut: the fights of Turel (port/src/uncut_turel.c) and the Priestess
# (port/src/uncut_priestess.c). The Lost Levels' objects morboss and priests get their
# function tables before the game tests their modules.
game_fixup(Game/MONSTER/MONAPI.c
    FIND    "    if (!(object->oflags2 & 0x10000000))\n    {\n"
    REPLACE "    {\n        extern void port_uncut_turel_bind(Object *object);\n        extern void port_uncut_priestess_bind(Object *object);\n\n        port_uncut_turel_bind(object);\n        port_uncut_priestess_bind(object);\n    }\n\n    if (!(object->oflags2 & 0x10000000))\n    {\n")

# The Priestess' servants have red dots. Those that a wraith brings back have blue ones.
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "        if ((mv->mvFlags & 0x10000200) == 0x10000000)\n        {\n"
    REPLACE "        extern int port_uncut_priestess_servant(Instance *instance);\n        int servant = port_uncut_priestess_servant(instance);\n\n        if (((mv->mvFlags & 0x10000200) == 0x10000000) || (servant != 0))\n        {\n")
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "FX_Dot(&location, &vel, &accel, 0, 0xFF2828, 24, 16, 2);"
    REPLACE "FX_Dot(&location, &vel, &accel, 0, (servant != 0) ? 0x2828FF : 0xFF2828, 24, 16, 2);")

# The Reaver that holds Turel's projectile throws what it hits and breaks a
# pillar, from its blade (SoulReaverCollide) and its bolt
# (CollideReaverProjectile).
game_fixup(Game/REAVER.c
    FIND    "static short FireReaverFlag;\n"
    REPLACE "static short FireReaverFlag;\n\nint port_uncut_turel_reaver(Instance *instance);\n")
game_fixup(Game/REAVER.c
    FIND    "    if ((collideInfo->type0 == 1) && "
    REPLACE "    if ((port_uncut_turel_reaver(instance) == 0) && (collideInfo->type0 == 1) && ")
# It has one use. The bolt that it launches (SoulReaverPost) takes the
# projectile along, and the Reaver is the Material Reaver again.
game_fixup(Game/REAVER.c
    FIND    "                pData->birthInstance->collideFunc = CollideReaverProjectile;\n"
    REPLACE "                pData->birthInstance->collideFunc = CollideReaverProjectile;\n\n                if (reaverData->CurrentReaver == 9)\n                {\n                    reaverData->CurrentReaver = 2;\n                }\n")

# -uncut: the plain and the amplified force (port/src/uncut_force.c). Raziel
# always fires the plain projectile, because the amplified one has no data.
# port_uncut_force_weapon gives its damage and its push.
game_fixup(Game/RAZIEL/RAZLIB.c
    FIND    "    PHYSOB_BirthProjectile(instance, 49, ((char *)&Raziel.Abilities)[1] & 0x1);"
    REPLACE "    extern int port_has_flag(const char *name);\n\n    PHYSOB_BirthProjectile(instance, 49, (((char *)&Raziel.Abilities)[1] & 0x1) && !port_has_flag(\"-uncut\"));")
game_fixup(Game/PHYSOBS.c
    FIND    "        weapon = temp[temp2->joint].weapon;\n"
    REPLACE "        {\n            extern PhysObWeaponAttributes *port_uncut_force_weapon(Instance *instance, PhysObWeaponAttributes *weapon);\n\n            weapon = port_uncut_force_weapon(instance, temp[temp2->joint].weapon);\n        }\n")

# port_uncut_force_throw decides how fast a hit throws the enemy. The message
# carries the speed. The Force Glyph sends none, and keeps retail's.
game_fixup(Game/PHYSOBS.c
    FIND    "(instance->parent == gameTrackerX.playerInstance))\n                    {\n                        INSTANCE_Post(target, 0x80001, 0);\n"
    REPLACE "(instance->parent == gameTrackerX.playerInstance))\n                    {\n                        extern int port_uncut_force_throw(void);\n\n                        INSTANCE_Post(target, 0x80001, port_uncut_force_throw());\n")
game_fixup(Game/MONSTER/MONMSG.c
    FIND    "            MON_LaunchMonster(instance, temp3, 100, 70);\n"
    REPLACE "            extern void port_uncut_force_mark(Instance *instance, int speed);\n\n            MON_LaunchMonster(instance, temp3, (message->Data != 0) ? message->Data : 100, 70);\n\n            port_uncut_force_mark(instance, message->Data);\n")

# port_uncut_force_impact gives the damage of a wall that a thrown enemy hits.
# port_uncut_force_mark marks an enemy that the plain force throws, and that
# enemy takes none. Each other throw removes the mark.
game_fixup(Game/MONSTER/MONLIB.c
    FIND    "    instance->rotation.z = zDirection + 2048;\n"
    REPLACE "    extern void port_uncut_force_mark(Instance *instance, int speed);\n\n    port_uncut_force_mark(instance, 0);\n\n    instance->rotation.z = zDirection + 2048;\n")
game_fixup(Game/MONSTER/MONSTER.c
    FIND    "    MON_TakeDamage(instance, 0x3000, 0x100);\n"
    REPLACE "    extern int port_uncut_force_impact(Instance *instance);\n\n    MON_TakeDamage(instance, port_uncut_force_impact(instance), 0x100);\n")

# Dumah takes the same damage from each hit. port_uncut_force_plain keeps the
# plain force, a hit with no power, out of that rule.
game_fixup(Overlays/roninbss/roninbss.c
    FIND    "        if (vars->hit_timer < time)\n        {\n            ((evMonsterHitData *)data)->power = 4096;\n"
    REPLACE "        extern int port_uncut_force_plain(void);\n\n        if ((vars->hit_timer < time) && ((((evMonsterHitData *)data)->power != 0) || (port_uncut_force_plain() == 0)))\n        {\n            ((evMonsterHitData *)data)->power = 4096;\n")

# port_uncut_force_amplified decides if the terrain gets the mark that a script
# reads as ATTR_AMPLIFIEDFORCED. The retail game always answers 0, and no
# terrain of any level has this flag.
game_fixup(Game/PHYSOBS.c
    FIND    "            COLLIDE_SetBSPTreeFlag(collideInfo, 0x400);\n"
    REPLACE "            extern int port_uncut_force_amplified(void);\n\n            COLLIDE_SetBSPTreeFlag(collideInfo, port_uncut_force_amplified() ? 0x404 : 0x400);\n")
game_fixup(Game/EVENT.c
    FIND    "    case 125:\n        break;\n"
    REPLACE "    case 125:\n        if ((bspTree->flags & 0x4))\n        {\n            value = 1;\n\n            bspTree->flags &= ~0x4;\n        }\n\n        break;\n")

# port_uncut_force_ripples answers 0 for the plain projectile of the force.
game_fixup(Game/FX.c
    FIND    "        if (InitFlag == 0)\n        {\n            FX_StartGenericBlastring("
    REPLACE "        if (InitFlag == 0)\n        {\n            extern int port_uncut_force_ripples(Instance *instance);\n\n            if (port_uncut_force_ripples(instance) == 0)\n            {\n                break;\n            }\n\n            FX_StartGenericBlastring(")

# -uncut: port_uncut_ramp_move (uncut_ramp.c) comes before the game's check of a push
# or a flip (PushPhysOb, FlipPhysOb). It answers for a block of the Undercity with a ramp
# under it or in front of it, or with a low gate in front of it. For all others it
# answers 7, and the game decides.
# port_uncut_ramp_slide moves the block on the ramp. It acts in mode 0x100 only, which
# no code of the game sets.
game_fixup(Game/PHYSOBS.c
    FIND    "            result = PHYSOBS_CheckForValidMove(instance);\n"
    REPLACE "            {\n                extern int port_uncut_ramp_move(Instance *block);\n\n                result = port_uncut_ramp_move(instance);\n            }\n\n            if (result == 7)\n            {\n                result = PHYSOBS_CheckForValidMove(instance);\n            }\n")
game_fixup(Game/PHYSOBS.c
    FIND    "                ExecuteFlip(instance);\n            }\n"
    REPLACE "                ExecuteFlip(instance);\n            }\n\n            {\n                extern void port_uncut_ramp_slide(Instance *block);\n\n                port_uncut_ramp_slide(instance);\n            }\n")

# ... a tilted block (0x200, only uncut_ramp.c sets it) stays so when Raziel lets go of it
game_fixup(Game/PHYSOBS.c
    FIND    "    ResetOrientation(instance);\n\n    Data->Mode = 0x1;\n"
    REPLACE "    ResetOrientation(instance);\n\n    if (!(Data->Mode & 0x200))\n    {\n        Data->Mode = 0x1;\n    }\n")

# ... and Raziel reaches a block on a ramp from one stair lower (port_uncut_ramp_reach).
game_fixup(Game/RAZIEL/SENSES.c
    FIND    "                    if ((Ptr->xyDistance < 525) && ((Ptr->zDelta > -256) && (Ptr->zDelta < 256))"
    REPLACE "                    extern int port_uncut_ramp_reach(Instance *block);\n\n                    if ((Ptr->xyDistance < 525) && ((Ptr->zDelta > -256) && (Ptr->zDelta < port_uncut_ramp_reach(Ptr->instance)))")

# A push block that overlaps what it stands on by a unit was thrown through the
# floor at the end of a shift to the spectral realm (city20, the stacked
# blocks): its distance to the ground, -1, was divided by timeMult, which is
# unsigned, and the result cut to a short. At a steady 30 FPS (timeMult 4096)
# that still gives -1, at 60 FPS a speed of thousands.
game_fixup(Game/PHYSOBS.c
    FIND    "                len = (len << 12) / gameTrackerX.timeMult;"
    REPLACE "                len = (len * 4096) / (long)gameTrackerX.timeMult;")

# Reads of uninitialised locals whose value is never used, there only to make
# the PSX compiler order its code the same way.
game_fixup(Game/COLLIDE.c
    FIND    "    // garbage code for reordering\n    if (intersect != NULL)\n    {\n        temp = -temp;\n    }\n\n"
    REPLACE "")
game_fixup(Game/PHYSICS.c
    FIND    "    // garbage code for reordering\n    if (freeSpot != 0)\n    {\n        temp = -temp;\n    }\n\n"
    REPLACE "")

# COLLIDE_FindCollisionFaceNormal kept a face's normal (6 bytes) in a pointer
# (4 bytes), overwriting the variable next to it.
game_fixup(Game/COLLIDE.c
    FIND    "        SVECTOR *lNormal; \n        Instance *inst1;\n"
    REPLACE "        SVECTOR lNormal;\n        Instance *inst1;\n")

# CAMERA_SetMode gave the address of the pointer to a path's nearest point, not the point.
# So the first turn on a path (modes 2 and 4) had nothing to do with the path. Raziel's
# steering reads that turn.
game_fixup(Game/CAMERA.c
    FIND    "&camera->focusInstance->position, (Position *)&camPos);"
    REPLACE "&camera->focusInstance->position, (Position *)camPos);")

# -objtrace: what a block's ground test finds on each frame of a plane shift, and the
# speed that it gives the block (port/src/obj_trace.c).
game_fixup(Game/PHYSOBS.c
    FIND    "                instance->zVel = -len;\n"
    REPLACE "                instance->zVel = -len;\n\n                {\n                    extern void port_obj_trace_shift(Instance *block, PCollideInfo *ground, int reach);\n\n                    port_obj_trace_shift(instance, &CInfo, (Old.vz - New.vz) - 320);\n                }\n")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include("${PORT_DIR}/linux/fixups.cmake")
elseif(CMAKE_SYSTEM_NAME STREQUAL "WASI")
    include("${PORT_DIR}/macos/fixups.cmake")
endif()
