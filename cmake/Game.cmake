# The game: soul-re's decompiled sources compiled unmodified, plus the PC layer
# in port/. Nothing in soul-re is edited; all PC differences come from
#   - port/include/port/prefix.h  (force-included into every game file)
#   - port/overrides.txt          (functions replaced by PC versions)
#   - port/fixups.cmake           (the few textual fixes MSVC needs)
#   - port/src                    (PC implementations of the replaced pieces)
#
# Included once per game version, with
#   GAME_VERSION  JLY14 (the July 14 prototype) or RETAIL (the US release)
#   GAME_TARGET   the executable to make
# soul-re builds both from one tree: <file>-JLY14.c is the prototype's copy of
# <file>.c, and VERSION_JLY14 / VERSION_RETAIL select struct layouts in its
# headers. port/overrides.txt and port/fixups.cmake name the plain <file>.c;
# for the prototype they apply to <file>-JLY14.c where there is one.
#
# Every soul-re source is copied to build/fixed-<version>/ (patched where
# overrides or fixups apply) and compiled from there. That directory is
# searched before soul-re/src, so a patched copy also wins when the file is
# #included by another one, and the two versions never share a source path.

string(TOLOWER "${GAME_VERSION}" GAME_VERSION_LOWER)

if(GAME_VERSION STREQUAL "JLY14")
    set(GAME_SPLAT_CONFIG "${SOULRE_DIR}/config/splat/SLUS_007.08.yaml")
elseif(GAME_VERSION STREQUAL "RETAIL")
    set(GAME_SPLAT_CONFIG "${SOULRE_DIR}/config/splat/SLUS_007.08.retail.yaml")
else()
    message(FATAL_ERROR "GAME_VERSION must be JLY14 or RETAIL, not '${GAME_VERSION}'")
endif()

# The soul-re file this version compiles for <file> (as named in port/*).
function(game_version_file out file)
    set(_r "${file}")
    if(GAME_VERSION STREQUAL "JLY14" AND NOT file MATCHES "-JLY14\\.c$")
        string(REGEX REPLACE "\\.c$" "-JLY14.c" _j "${file}")
        if(EXISTS "${SOULRE_DIR}/src/${_j}")
            set(_r "${_j}")
        endif()
    endif()
    set(${out} "${_r}" PARENT_SCOPE)
endfunction()

# --- main executable sources, taken from soul-re's splat config ------------
# Every Game/<name> segment of the version's splat config (code or data) that
# has a src/Game/<name>.c is linked into the PSX executable, so the PC build
# takes exactly those. Files #included by others (RAZIEL/*, G2/ANM*) and the
# loose HASM.c are not segments and are skipped automatically.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GAME_SPLAT_CONFIG}")
file(STRINGS "${GAME_SPLAT_CONFIG}" _segment_lines REGEX "- \\[0x[0-9A-Fa-f]+, *[._a-z]+, *Game/")
set(GAME_FILES "")
foreach(_line IN LISTS _segment_lines)
    string(REGEX REPLACE ".*, *[._a-z]+, *(Game/[^] ,]+).*" "\\1" _seg "${_line}")
    if(EXISTS "${SOULRE_DIR}/src/${_seg}.c")
        list(APPEND GAME_FILES "${_seg}.c")
    endif()
endforeach()
list(REMOVE_DUPLICATES GAME_FILES)

# --- patched copies ---------------------------------------------------------
set(GAME_FIXED_DIR "${CMAKE_CURRENT_BINARY_DIR}/fixed-${GAME_VERSION_LOWER}")
set(_patched_files "")
file(GLOB_RECURSE _stale_pending "${GAME_FIXED_DIR}/*.pending")
if(_stale_pending)
    file(REMOVE ${_stale_pending})
endif()

# Loads the current text of a soul-re file (patched so far, or original).
macro(_game_patch_load file)
    set(_src "${SOULRE_DIR}/src/${file}")
    set(_dst "${GAME_FIXED_DIR}/${file}")
    if(EXISTS "${_dst}.pending")
        file(READ "${_dst}.pending" _text)
    else()
        file(READ "${_src}" _text)
    endif()
endmacro()

macro(_game_patch_store file)
    file(WRITE "${GAME_FIXED_DIR}/${file}.pending" "${_text}")
    set(_patched_files ${_patched_files} "${file}" PARENT_SCOPE)
endmacro()

# port/fixups.cmake: game_fixup(<file> [REQUIRED] FIND <text> REPLACE <text>)
# A file named with -JLY14 applies to the prototype only.
function(game_fixup file)
    if(GAME_VERSION STREQUAL "RETAIL" AND file MATCHES "-JLY14\\.c$")
        return()
    endif()
    game_version_file(file "${file}")
    # PARSE_ARGV keeps ';' inside FIND/REPLACE text intact.
    cmake_parse_arguments(PARSE_ARGV 1 FX "REQUIRED" "FIND;REPLACE" "")
    _game_patch_load("${file}")
    string(FIND "${_text}" "${FX_FIND}" _pos)
    if(_pos EQUAL -1)
        if(FX_REQUIRED)
            message(FATAL_ERROR "Required fixup no longer applies to ${file} (${GAME_VERSION}): ${FX_FIND}")
        endif()
        message(WARNING "fixup no longer applies to ${file} (${GAME_VERSION}): ${FX_FIND}")
        return()
    endif()
    if(FX_REQUIRED)
        string(LENGTH "${FX_FIND}" _length)
        math(EXPR _next "${_pos} + ${_length}")
        string(SUBSTRING "${_text}" ${_next} -1 _tail)
        string(FIND "${_tail}" "${FX_FIND}" _duplicate)
        if(NOT _duplicate EQUAL -1)
            message(FATAL_ERROR "Required fixup matches multiple sites in ${file} (${GAME_VERSION}): ${FX_FIND}")
        endif()
    endif()
    string(REPLACE "${FX_FIND}" "${FX_REPLACE}" _text "${_text}")
    _game_patch_store("${file}")
endfunction()

# Renames only the definition of <func> to <func>_psx. Prototypes and call
# sites keep the original name, so they reach the PC version in port/src.
# A definition is a line starting at column 0 with "<type> <func>(" and no ';'.
# A prototype of the original name is left in its place, so later references
# in the same file still compile when no header declares it.
function(game_rename_definition file func)
    _game_patch_load("${file}")
    set(_re "\n([A-Za-z_][^\n;={}]*[ *])${func}([ \t]*\\([^\n;{]*\\))([ \t]*\n?[ \t]*{)")
    string(REGEX MATCHALL "${_re}" _hits "${_text}")
    list(LENGTH _hits _n)
    if(NOT _n EQUAL 1)
        message(WARNING "overrides.txt: expected one definition of ${func} in ${file} (${GAME_VERSION}), found ${_n}")
        return()
    endif()
    string(REGEX REPLACE "${_re}" "\n\\1${func}\\2;\n\\1${func}_psx\\2\\3" _text "${_text}")
    _game_patch_store("${file}")
endfunction()

# port/fixups.cmake: psycross_fixup(<file under PsyCross/src> FIND .. REPLACE ..)
# Same idea for PsyCross: patched copies in build/fixed-psycross, used by
# cmake/PsyCross.cmake in place of the submodule's files. PsyCross is shared
# by both versions, so these apply on the first pass only.
set(PSYCROSS_FIXED_DIR "${CMAKE_CURRENT_BINARY_DIR}/fixed-psycross")
if(NOT DEFINED _psycross_patched)
    set(_psycross_first_pass TRUE)
    set(_psycross_patched "")
    file(REMOVE_RECURSE "${PSYCROSS_FIXED_DIR}")
else()
    set(_psycross_first_pass FALSE)
endif()

function(psycross_fixup file)
    if(NOT _psycross_first_pass)
        return()
    endif()
    cmake_parse_arguments(PARSE_ARGV 1 FX "" "FIND;REPLACE" "")
    set(_src "${PSYCROSS_DIR}/src/${file}")
    set(_dst "${PSYCROSS_FIXED_DIR}/${file}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_src}")
    if(EXISTS "${_dst}")
        file(READ "${_dst}" _text)
    else()
        file(READ "${_src}" _text)
    endif()
    string(FIND "${_text}" "${FX_FIND}" _pos)
    if(_pos EQUAL -1)
        message(WARNING "PsyCross fixup no longer applies to ${file} (fixed upstream?): ${FX_FIND}")
        return()
    endif()
    string(REPLACE "${FX_FIND}" "${FX_REPLACE}" _text "${_text}")
    file(WRITE "${_dst}" "${_text}")
    set(_psycross_patched ${_psycross_patched} "${file}" PARENT_SCOPE)
endfunction()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PORT_DIR}/fixups.cmake")
include("${PORT_DIR}/fixups.cmake")
list(REMOVE_DUPLICATES _psycross_patched)

# Inline MIPS assembly compiles to nothing (port/include/port/prefix.h), so a
# macro built on it silently does nothing. Each one in soul-re must have a C
# version in port/include/port/hasm_inline.h or be known to be harmless.
if(_psycross_first_pass)
    set(_asm_macros_harmless
        _break          # debugger breakpoint
        STACK_SET       # main loop on the scratchpad stack
        STACK_RESTORE
    )
    file(READ "${PORT_DIR}/include/port/hasm_inline.h" _asm_ported)
    file(GLOB_RECURSE _asm_scan "${SOULRE_DIR}/include/Game/*.h" "${SOULRE_DIR}/include/Libs/SDK.h" "${SOULRE_DIR}/src/Game/*.c")
    foreach(_f IN LISTS _asm_scan)
        file(STRINGS "${_f}" _defs REGEX "^[ \t]*#[ \t]*define[ \t]+[A-Za-z_0-9]+\\(.*(__asm__|asm)[ \t]*\\(")
        foreach(_d IN LISTS _defs)
            string(REGEX REPLACE "^[ \t]*#[ \t]*define[ \t]+([A-Za-z_0-9]+).*" "\\1" _name "${_d}")
            if(NOT _name IN_LIST _asm_macros_harmless AND NOT _asm_ported MATCHES "#define ${_name}\\(")
                file(RELATIVE_PATH _rel "${SOULRE_DIR}" "${_f}")
                message(WARNING "rewraithed: inline-asm macro ${_name} (soul-re/${_rel}) has no C version in port/include/port/hasm_inline.h")
            endif()
        endforeach()
    endforeach()
endif()

# --- port/overrides.txt -----------------------------------------------------
#   <file under soul-re/src>  <function>... [-D<define>...]
# Functions: the decomp's definition becomes <function>_psx and port/src (or
# the C runtime) provides <function>. -D entries add defines for that file.
# A file listed alone is dropped from the build.
set(GAME_OVERRIDES_FILE "${PORT_DIR}/overrides.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GAME_OVERRIDES_FILE}")
file(STRINGS "${GAME_OVERRIDES_FILE}" _override_lines REGEX "^[^#]")
set(_dropped_files "")
set(_file_defines "")
foreach(_line IN LISTS _override_lines)
    string(STRIP "${_line}" _line)
    if(_line STREQUAL "")
        continue()
    endif()
    string(REGEX REPLACE "[ \t]+" ";" _parts "${_line}")
    list(GET _parts 0 _file)
    if(NOT EXISTS "${SOULRE_DIR}/src/${_file}")
        message(WARNING "overrides.txt: ${_file} no longer exists in soul-re")
        continue()
    endif()
    game_version_file(_file "${_file}")
    list(LENGTH _parts _n)
    if(_n EQUAL 1)
        list(APPEND _dropped_files "${_file}")
        continue()
    endif()
    list(SUBLIST _parts 1 -1 _items)
    foreach(_item IN LISTS _items)
        if(_item MATCHES "^-D(.+)$")
            list(APPEND _file_defines "${_file}|${CMAKE_MATCH_1}")
        else()
            game_rename_definition("${_file}" "${_item}")
        endif()
    endforeach()
endforeach()

# --- port/asm_functions.txt -------------------------------------------------
#   <file under soul-re/src>  <function>:<args>[:ret]  [<callee>:<args> ...]
# The decomp's definition is renamed and the original compiled function,
# from splat's asm/nonmatchings, is recompiled in its place (cmake/Hasm.cmake
# turns GAME_ASM_FUNCTIONS into generated sources). The prototype's
# assembly is in soul-re/asm, the release's in soul-re/retail/asm.
if(GAME_VERSION STREQUAL "RETAIL")
    set(_asm_root "${SOULRE_DIR}/retail/asm")
else()
    set(_asm_root "${SOULRE_DIR}/asm")
endif()
set(GAME_ASM_FUNCTIONS_FILE "${PORT_DIR}/asm_functions.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GAME_ASM_FUNCTIONS_FILE}")
file(STRINGS "${GAME_ASM_FUNCTIONS_FILE}" _asmfn_lines REGEX "^[^#]")
set(GAME_ASM_FUNCTIONS "")
foreach(_line IN LISTS _asmfn_lines)
    string(STRIP "${_line}" _line)
    if(_line STREQUAL "")
        continue()
    endif()
    string(REGEX REPLACE "[ \t]+" ";" _parts "${_line}")
    list(GET _parts 0 _file)
    list(GET _parts 1 _entry)
    game_version_file(_file "${_file}")
    string(REGEX REPLACE ":.*" "" _func "${_entry}")
    string(REGEX REPLACE "\\.c$" "" _stem "${_file}")
    set(_asm "${_asm_root}/nonmatchings/${_stem}/${_func}.s")
    if(NOT EXISTS "${_asm}")
        message(WARNING "asm_functions.txt: ${_asm} not found (run splat in soul-re); keeping the decomp's C for ${_func}")
        continue()
    endif()
    game_rename_definition("${_file}" "${_func}")
    # one generated file per function: name|asm|entry|callees...
    string(REPLACE ";" "|" _spec "${_func};${_asm};${_parts}")
    list(APPEND GAME_ASM_FUNCTIONS "${_spec}")
endforeach()

# Every soul-re source goes to the fixed directory: the patched text where
# there is one, else a plain copy. Files are only rewritten when they change,
# so reconfiguring does not rebuild the whole game.
list(REMOVE_DUPLICATES _patched_files)
file(GLOB_RECURSE _soulre_srcs RELATIVE "${SOULRE_DIR}/src" CONFIGURE_DEPENDS
    "${SOULRE_DIR}/src/Game/*.c" "${SOULRE_DIR}/src/Overlays/*.c")
foreach(_file IN LISTS _soulre_srcs)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SOULRE_DIR}/src/${_file}")
    if("${_file}" IN_LIST _patched_files)
        file(COPY_FILE "${GAME_FIXED_DIR}/${_file}.pending" "${GAME_FIXED_DIR}/${_file}" ONLY_IF_DIFFERENT)
        file(REMOVE "${GAME_FIXED_DIR}/${_file}.pending")
    else()
        get_filename_component(_dir "${GAME_FIXED_DIR}/${_file}" DIRECTORY)
        file(MAKE_DIRECTORY "${_dir}")
        file(COPY_FILE "${SOULRE_DIR}/src/${_file}" "${GAME_FIXED_DIR}/${_file}" ONLY_IF_DIFFERENT)
    endif()
endforeach()

# Path compiled for a soul-re file.
function(game_source_path out file)
    set(${out} "${GAME_FIXED_DIR}/${file}" PARENT_SCOPE)
endfunction()

set(GAME_SRCS "")
foreach(_file IN LISTS GAME_FILES)
    if(NOT _file IN_LIST _dropped_files)
        game_source_path(_path "${_file}")
        list(APPEND GAME_SRCS "${_path}")
    endif()
endforeach()
list(LENGTH GAME_SRCS _n_game)
list(LENGTH _patched_files _n_patched)
message(STATUS "rewraithed (${GAME_VERSION}): ${_n_game} game source files from soul-re (${_n_patched} patched)")

# --- overlays (port/overlays.txt) -------------------------------------------
# Listed overlays are linked statically; build/overlay_registry-<version>.c
# maps each overlay name to its C function table (the "const <table type> X ="
# in its sources), which port/src/relmod.c installs when the game loads the
# .drm.
#
# On PSX every overlay is loaded at 0x88000000, so their address-named
# symbols (func_88xxxxxx, D_88xxxxxx, jtbl_88xxxxxx) repeat from one overlay
# to the next. Each overlay's sources are compiled with a generated header
# (build/overlays-<version>/<name>.h, force-included) that renames those
# symbols to ovl_<name>_<symbol>. The same goes for functions that several
# overlays each carry a copy of (e.g. FX_StartInstanceBurrow).
set(GAME_OVERLAYS_FILE "${PORT_DIR}/overlays.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GAME_OVERLAYS_FILE}")
file(STRINGS "${GAME_OVERLAYS_FILE}" _overlay_lines REGEX "^[^#]")

# soul-re's sources of overlay <ovl> for this version (paths under src/)
function(game_overlay_files out ovl)
    file(GLOB _all RELATIVE "${SOULRE_DIR}/src" "${SOULRE_DIR}/src/Overlays/${ovl}/*.c")
    set(_r "")
    foreach(_f IN LISTS _all)
        if(_f MATCHES "-JLY14\\.c$")
            if(GAME_VERSION STREQUAL "JLY14")
                list(APPEND _r "${_f}")
            endif()
        else()
            game_version_file(_v "${_f}")
            if(_v STREQUAL _f)
                list(APPEND _r "${_f}")
            endif()
        endif()
    endforeach()
    set(${out} "${_r}" PARENT_SCOPE)
endfunction()

# first pass: functions defined at file scope (a definition starts in column
# 0 and has no ';' on its line) in more than one overlay
set(_ovl_all_defs "")
set(_ovl_shared_defs "")
foreach(_ovl IN LISTS _overlay_lines)
    string(STRIP "${_ovl}" _ovl)
    if(_ovl STREQUAL "")
        continue()
    endif()
    game_overlay_files(_ovl_rel "${_ovl}")
    set(_defs "")
    foreach(_rel IN LISTS _ovl_rel)
        file(STRINGS "${SOULRE_DIR}/src/${_rel}" _lines REGEX "^[A-Za-z_][A-Za-z0-9_ \t*]*[ \t*]([A-Za-z_][A-Za-z0-9_]*)[ \t]*\\([^;]*$")
        foreach(_l IN LISTS _lines)
            if(_l MATCHES "^(static|typedef|extern|if|else|while|for|switch|return)[ \t(]")
                continue()
            endif()
            string(REGEX REPLACE "^[A-Za-z_][A-Za-z0-9_ \t*]*[ \t*]([A-Za-z_][A-Za-z0-9_]*)[ \t]*\\(.*" "\\1" _name "${_l}")
            list(APPEND _defs "${_name}")
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES _defs)
    foreach(_name IN LISTS _defs)
        if("${_name}" IN_LIST _ovl_all_defs)
            list(APPEND _ovl_shared_defs "${_name}")
        else()
            list(APPEND _ovl_all_defs "${_name}")
        endif()
    endforeach()
endforeach()
list(REMOVE_DUPLICATES _ovl_shared_defs)

set(OVERLAY_SRCS "")
set(_reg_decls "")
set(_reg_entries "")
foreach(_ovl IN LISTS _overlay_lines)
    string(STRIP "${_ovl}" _ovl)
    if(_ovl STREQUAL "")
        continue()
    endif()
    # soul-re's sources (through the fixed directory, like the game's own),
    # plus port/overlays/<name> for overlay data that soul-re leaves to the
    # PSX libraries linked into the overlay
    game_overlay_files(_ovl_rel "${_ovl}")
    set(_ovl_srcs "")
    foreach(_rel IN LISTS _ovl_rel)
        game_source_path(_f "${_rel}")
        list(APPEND _ovl_srcs "${_f}")
    endforeach()
    file(GLOB _ovl_port CONFIGURE_DEPENDS "${PORT_DIR}/overlays/${_ovl}/*.c")
    foreach(_f IN LISTS _ovl_port)
        # a copy per version, which gets that version's renaming header
        get_filename_component(_name "${_f}" NAME)
        set(_copy "${GAME_FIXED_DIR}/port-overlays/${_ovl}/${_name}")
        configure_file("${_f}" "${_copy}" COPYONLY)
        list(APPEND _ovl_srcs "${_copy}")
    endforeach()
    if(NOT _ovl_srcs)
        message(WARNING "overlays.txt: no sources for overlay ${_ovl}")
        continue()
    endif()
    list(APPEND OVERLAY_SRCS ${_ovl_srcs})

    # renaming header for the address-named symbols the overlay uses
    file(GLOB _ovl_hdrs "${SOULRE_DIR}/include/Overlays/${_ovl}/*.h")
    set(_syms "")
    foreach(_f IN LISTS _ovl_srcs _ovl_hdrs)
        file(STRINGS "${_f}" _lines REGEX "(func|D|jtbl)_88[0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]")
        foreach(_l IN LISTS _lines)
            string(REGEX MATCHALL "(func|D|jtbl)_88[0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]" _m "${_l}")
            list(APPEND _syms ${_m})
        endforeach()
        if(_ovl_shared_defs)
            file(READ "${_f}" _t)
            foreach(_name IN LISTS _ovl_shared_defs)
                if(_t MATCHES "[^A-Za-z0-9_]${_name}[ \t]*\\(")
                    list(APPEND _syms "${_name}")
                endif()
            endforeach()
        endif()
    endforeach()
    list(REMOVE_DUPLICATES _syms)
    list(SORT _syms)
    set(_hdr "/* Generated by cmake/Game.cmake: overlay ${_ovl}'s address-named symbols. */\n")
    foreach(_sym IN LISTS _syms)
        string(APPEND _hdr "#define ${_sym} ovl_${_ovl}_${_sym}\n")
    endforeach()
    set(_hdr_path "${CMAKE_CURRENT_BINARY_DIR}/overlays-${GAME_VERSION_LOWER}/${_ovl}.h")
    file(CONFIGURE OUTPUT "${_hdr_path}" CONTENT "${_hdr}" @ONLY)
    if(MSVC)
        set_property(SOURCE ${_ovl_srcs} APPEND PROPERTY COMPILE_OPTIONS "/FI${_hdr_path}")
    else()
        set_property(SOURCE ${_ovl_srcs} APPEND PROPERTY COMPILE_OPTIONS -include "${_hdr_path}")
    endif()

    set(_table "")
    foreach(_f IN LISTS _ovl_srcs)
        file(READ "${_f}" _t)
        string(REGEX MATCH "const[ \t]+(MonsterFunctionTable|mcmenu_table_t|cinema_fn_table_t)[ \t]+([A-Za-z0-9_]+)[ \t]*=" _m "${_t}")
        if(_m)
            set(_type "${CMAKE_MATCH_1}")
            set(_table "${CMAKE_MATCH_2}")
            if("${_table}" IN_LIST _syms)
                set(_table "ovl_${_ovl}_${_table}")
            endif()
            string(APPEND _reg_decls "extern const ${_type} ${_table};\n")
            string(APPEND _reg_entries "    { \"${_ovl}\", &${_table}, sizeof(${_table}) },\n")
            break()
        endif()
    endforeach()
    if(_table STREQUAL "")
        message(WARNING "overlays.txt: overlay ${_ovl} has no C function table yet (${GAME_VERSION})")
    endif()
endforeach()
list(LENGTH OVERLAY_SRCS _n_ovl)
message(STATUS "rewraithed (${GAME_VERSION}): ${_n_ovl} overlay source files")

set(_registry_path "${CMAKE_CURRENT_BINARY_DIR}/overlay_registry-${GAME_VERSION_LOWER}.c")
set(_registry "/* Generated by cmake/Game.cmake from port/overlays.txt. Do not edit. */\n#include \"common.h\"\n#include \"port/overlay.h\"\n\n${_reg_decls}\nconst PortOverlay port_overlays[] = {\n${_reg_entries}    { NULL, NULL, 0 },\n};\n")
file(CONFIGURE OUTPUT "${_registry_path}" CONTENT "${_registry}" @ONLY)
list(APPEND OVERLAY_SRCS "${_registry_path}")

foreach(_entry IN LISTS _file_defines)
    string(REPLACE "|" ";" _entry "${_entry}")
    list(GET _entry 0 _file)
    list(GET _entry 1 _def)
    game_source_path(_path "${_file}")
    set_property(SOURCE "${_path}" APPEND PROPERTY COMPILE_DEFINITIONS "${_def}")
endforeach()

# --- per-file char signedness, taken from soul-re's Makefile ---------------
# Files built with -funsigned-char on PSX get /J here, so the list follows
# the decomp automatically.
file(STRINGS "${SOULRE_DIR}/Makefile" _unsigned_lines REGEX "^\\$\\(BUILD_DIR\\)/src/.*\\.c\\.o.*: CFLAGS \\+= -funsigned-char")
foreach(_line IN LISTS _unsigned_lines)
    string(REGEX MATCHALL "src/[^ :]+\\.c\\.o" _objs "${_line}")
    foreach(_obj IN LISTS _objs)
        string(REGEX REPLACE "^src/(.*\\.c)\\.o$" "\\1" _file "${_obj}")
        game_source_path(_path "${_file}")
        if(MSVC)
            set_property(SOURCE "${_path}" APPEND PROPERTY COMPILE_OPTIONS /J)
        else()
            set_property(SOURCE "${_path}" APPEND PROPERTY COMPILE_OPTIONS -funsigned-char)
        endif()
    endforeach()
endforeach()

# --- original compiled functions (port/asm_functions.txt) --------------------
set(GAME_ASM_OUTPUTS "")
foreach(_spec IN LISTS GAME_ASM_FUNCTIONS)
    string(REPLACE "|" ";" _spec "${_spec}")
    list(GET _spec 0 _func)
    list(GET _spec 1 _asm)
    # remaining items: the asm_functions.txt line (file, entry, callees...)
    list(SUBLIST _spec 3 -1 _rest)
    list(GET _rest 0 _entry)
    list(SUBLIST _rest 1 -1 _callees)
    set(_gen "${CMAKE_CURRENT_BINARY_DIR}/generated/${GAME_VERSION_LOWER}")
    set(_out "${_gen}/asmfn_${_func}.c")
    set(_args --gte "${SOULRE_DIR}/include/gte_macros.s" --out "${_out}" --entry "${_entry}")
    foreach(_c IN LISTS _callees)
        list(APPEND _args --extern "${_c}")
    endforeach()
    add_custom_command(
        OUTPUT "${_out}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_gen}"
        COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/hasm2c.py" ${_args} "${_asm}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/hasm2c.py" "${_asm}" "${SOULRE_DIR}/include/gte_macros.s"
        COMMENT "Recompiling the original ${_func} (${GAME_VERSION})"
        VERBATIM
    )
    set_source_files_properties("${_out}" PROPERTIES COMPILE_DEFINITIONS PORT_NATIVE GENERATED TRUE)
    list(APPEND GAME_ASM_OUTPUTS "${_out}")
endforeach()

# --- port sources -------------------------------------------------------------
# Compiled into both versions (the game's structs differ between them).
file(GLOB_RECURSE PORT_SRCS CONFIGURE_DEPENDS "${PORT_DIR}/src/*.c" "${PORT_DIR}/src/*.cpp")

# port/src/native: plain host code (OS headers etc.) that must not see the
# game prefix, e.g. because <windows.h> has its own RECT.
file(GLOB_RECURSE PORT_NATIVE_SRCS CONFIGURE_DEPENDS "${PORT_DIR}/src/native/*.c" "${PORT_DIR}/src/native/*.cpp")

# Split the recursive glob so each build can select its own native sources.
list(REMOVE_ITEM PORT_SRCS ${PORT_NATIVE_SRCS})
if(WIN32)
    list(FILTER PORT_NATIVE_SRCS EXCLUDE REGEX "_linux[.]c$")
else()
    select_linux_sources()
endif()
list(APPEND PORT_SRCS ${PORT_NATIVE_SRCS} ${PORT_SHARED_SRCS})
list(APPEND PORT_NATIVE_SRCS ${PORT_SHARED_SRCS})

if(_psycross_first_pass)
    set_source_files_properties(${PORT_NATIVE_SRCS} PROPERTIES COMPILE_DEFINITIONS PORT_NATIVE)
    if(WIN32)
        set(discord_source discord_rpc.c)
        set(achievements_source achievements_win32.c)
    else()
        set(discord_source discord_linux.c)
        set(achievements_source achievements_linux.c)
    endif()

    set_property(
        SOURCE "${PORT_DIR}/src/native/${discord_source}"
        APPEND PROPERTY COMPILE_DEFINITIONS
        "REWRAITHED_DISCORD_APP_ID=\"${REWRAITHED_DISCORD_APP_ID}\""
        "REWRAITHED_VERSION_TEXT=\"${REWRAITHED_VERSION}\""
    )
    set_property(
        SOURCE "${PORT_DIR}/src/native/${achievements_source}"
        APPEND PROPERTY COMPILE_DEFINITIONS "REWRAITHED_VERSION_TEXT=\"${REWRAITHED_VERSION}\""
    )
    set_property(
        SOURCE "${PORT_DIR}/src/native/${achievements_source}"
        APPEND PROPERTY INCLUDE_DIRECTORIES "${RCHEEVOS_DIR}/src"
    )
endif()

add_executable(${GAME_TARGET} ${GAME_SRCS} ${OVERLAY_SRCS} ${PORT_SRCS} ${GAME_ASM_OUTPUTS})
target_compile_definitions(${GAME_TARGET} PRIVATE PORT_GAME_LIBGTE=${PORT_GAME_LIBGTE})

# the exe's icon (art/rewraithed.ico, by MsULTIMATEMAX), which SDL also gives the window
if(WIN32)
    target_sources(${GAME_TARGET} PRIVATE "${PORT_DIR}/res/rewraithed.rc")
endif()

# The game looks for the US release's disc image in "disc" next to the exe,
# and the July 14 prototype's in "proto\1999-07-14", where the launcher
# unpacks it (port/src/native/disc_folder_win32.c); create them so they are
# easy to find.
add_custom_command(TARGET ${GAME_TARGET} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${GAME_TARGET}>/disc"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${GAME_TARGET}>/proto"
    VERBATIM
)

target_include_directories(${GAME_TARGET} PRIVATE
    "${PORT_DIR}/include"
    "${PORT_DIR}/shared"
    "${SOULRE_DIR}/include"
    "${GAME_FIXED_DIR}"   # patched copies, for #include "Game/..."
    "${pl_mpeg_SOURCE_DIR}"   # pl_mpeg.h (dc_movies.c)
)

target_compile_definitions(${GAME_TARGET} PRIVATE
    PC_PORT
    VERSION_${GAME_VERSION}   # soul-re's version switch (struct layouts)
    PORT_RETAIL=$<STREQUAL:${GAME_VERSION},RETAIL>
    NON_MATCHING   # use the decomp's C bodies for not-yet-matching functions
    # SKIP_ASM stays undefined: overlays keep their real build in the
    # "#ifndef SKIP_ASM" branch. INCLUDE_ASM still compiles to nothing,
    # because the prefix turns __asm__ into an empty macro.
    USE_PSYQ       # PsyQ-style headers, provided by PsyCross
    _LANGUAGE_C
    SDL_MAIN_HANDLED
)

if(MSVC)
    target_compile_options(${GAME_TARGET} PRIVATE
        "/FI${PORT_DIR}/include/port/prefix.h"
        /W1
        /wd4068  # unknown pragma (GCC pragmas in soul-re headers)
        /wd4005  # macro redefinition (soul-re SDK.h vs PsyCross headers)
        /wd4244 /wd4996 /wd4018 /wd4146 /wd4716 /wd4033 /wd4715
    )
    # Ordering-table links are 24-bit (see port/memory_map.h): the game's
    # static data must stay below 16 MB, so the image keeps a fixed low base,
    # and the PSX-style RAM view at 0x80000000 needs a large-address-aware
    # process.
    target_link_options(${GAME_TARGET} PRIVATE /DYNAMICBASE:NO /FIXED /BASE:0x400000 /LARGEADDRESSAWARE)
    set_target_properties(${GAME_TARGET} PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
else()
    if(NOT WIN32)
        # Load the Linux system and SDL headers before the game prefix masks
        # the compiler keywords used by the decompiled MIPS sources.
        target_compile_options(${GAME_TARGET} PRIVATE "SHELL:-include '${PORT_DIR}/include/port/linux_crt.h'")
    endif()
    target_compile_options(${GAME_TARGET} PRIVATE -include "${PORT_DIR}/include/port/prefix.h")
endif()

if(WIN32)
    target_link_libraries(${GAME_TARGET} PRIVATE
        rewraithed_hasm psycross rcheevos SDL2::SDL2-static
        mfplat mfuuid ole32 winhttp
    )
else()
    configure_linux_game(${GAME_TARGET})
endif()
