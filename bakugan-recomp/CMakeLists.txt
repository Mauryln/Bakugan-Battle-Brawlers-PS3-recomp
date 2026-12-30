cmake_minimum_required(VERSION 3.23)
project(BakuganRecomp
    VERSION 1.5.3.5
    LANGUAGES C CXX
    DESCRIPTION "Bakugan: Battle Brawlers (BLES00758) native port - ps3recomp"
)

# ---------------------------------------------------------------------------
# Standards
# ---------------------------------------------------------------------------
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# Prefer MSVC link.exe over lld-link on x64 Windows so Release binaries carry a
# genuine Microsoft Rich header alongside full CFG/ASLR metadata, avoiding
# static ML false positives on unsigned builds.
if(WIN32 AND MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_LINKER MATCHES "lld-link")
    set(_msvc_tools_dir "")
    if(DEFINED ENV{VCToolsInstallDir} AND EXISTS "$ENV{VCToolsInstallDir}/bin/Hostx64/x64/link.exe")
        file(TO_CMAKE_PATH "$ENV{VCToolsInstallDir}" _msvc_tools_dir)
    else()
        set(_msvc_glob_dirs)
        file(TO_CMAKE_PATH "${CMAKE_CXX_COMPILER}" _cxx_compiler_cmake)
        if(_cxx_compiler_cmake MATCHES "(.*/VC/Tools)/Llvm/")
            file(GLOB _msvc_glob_dirs LIST_DIRECTORIES true "${CMAKE_MATCH_1}/MSVC/*")
        endif()
        if(NOT _msvc_glob_dirs)
            file(GLOB _msvc_glob_dirs LIST_DIRECTORIES true
                "C:/Program Files/Microsoft Visual Studio/*/*/VC/Tools/MSVC/*"
                "C:/Program Files (x86)/Microsoft Visual Studio/*/*/VC/Tools/MSVC/*")
        endif()
        if(_msvc_glob_dirs)
            list(SORT _msvc_glob_dirs COMPARE NATURAL ORDER DESCENDING)
            foreach(_cand IN LISTS _msvc_glob_dirs)
                if(EXISTS "${_cand}/bin/Hostx64/x64/link.exe" AND EXISTS "${_cand}/lib/x64")
                    set(_msvc_tools_dir "${_cand}")
                    break()
                endif()
            endforeach()
        endif()
    endif()

    if(_msvc_tools_dir)
        set(_msvc_link "${_msvc_tools_dir}/bin/Hostx64/x64/link.exe")
        set(CMAKE_LINKER "${_msvc_link}" CACHE FILEPATH "Linker" FORCE)
        set(CMAKE_LINKER "${_msvc_link}")
        set(CMAKE_C_COMPILER_LINKER "${_msvc_link}")
        set(CMAKE_CXX_COMPILER_LINKER "${_msvc_link}")
        message(STATUS "MSVC linker:     ${CMAKE_LINKER}")
        if("$ENV{LIB}" STREQUAL "")
            link_directories("${_msvc_tools_dir}/lib/x64")
            set(_win_sdk_lib "")
            file(TO_CMAKE_PATH "${CMAKE_RC_COMPILER}" _rc_compiler_cmake)
            if(_rc_compiler_cmake MATCHES "(.*/Windows Kits/10)/bin/([^/]+)/x64/rc\\.exe$")
                set(_sdk_cand "${CMAKE_MATCH_1}/Lib/${CMAKE_MATCH_2}")
                if(EXISTS "${_sdk_cand}/um/x64" AND EXISTS "${_sdk_cand}/ucrt/x64")
                    set(_win_sdk_lib "${_sdk_cand}")
                endif()
            endif()
            if(NOT _win_sdk_lib)
                file(GLOB _sdk_lib_dirs LIST_DIRECTORIES true
                    "C:/Program Files (x86)/Windows Kits/10/Lib/*"
                    "C:/Program Files/Windows Kits/10/Lib/*")
                if(_sdk_lib_dirs)
                    list(SORT _sdk_lib_dirs COMPARE NATURAL ORDER DESCENDING)
                    foreach(_cand IN LISTS _sdk_lib_dirs)
                        if(EXISTS "${_cand}/um/x64" AND EXISTS "${_cand}/ucrt/x64")
                            set(_win_sdk_lib "${_cand}")
                            break()
                        endif()
                    endforeach()
                endif()
            endif()
            if(_win_sdk_lib)
                link_directories("${_win_sdk_lib}/um/x64" "${_win_sdk_lib}/ucrt/x64")
            endif()
        endif()
    endif()
endif()

# Prefer Ninja if available
if(NOT CMAKE_GENERATOR MATCHES "Ninja" AND NOT DEFINED ENV{CMAKE_GENERATOR})
    message(STATUS "Tip: use -G Ninja for faster builds")
endif()

# ---------------------------------------------------------------------------
# The two directories this project is built from
# ---------------------------------------------------------------------------
# PS3RECOMP_DIR is the toolkit checkout: include/, runtime/, libs/, tools/.
# RECOMP_DIR is where the lifter's output for THIS game lives. They are
# separate on purpose -- a port keeps its generated code in its own tree and
# points at whatever toolkit checkout it is building against:
#
#   cmake -B build -G Ninja \
#         -DPS3RECOMP_DIR=/path/to/ps3recomp \
#         -DRECOMP_DIR=/path/to/my_game/recompiled
#
if(NOT DEFINED PS3RECOMP_DIR)
    # Default: the toolkit checkout beside this project (../ps3recomp-src)
    get_filename_component(PS3RECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ps3recomp-src" ABSOLUTE)
endif()
get_filename_component(PS3RECOMP_DIR "${PS3RECOMP_DIR}" ABSOLUTE)

set(RECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/recompiled" CACHE PATH
    "Directory holding the lifter's output: ppu_recomp.h and the lifted sources")
get_filename_component(RECOMP_DIR "${RECOMP_DIR}" ABSOLUTE)

message(STATUS "ps3recomp SDK:   ${PS3RECOMP_DIR}")
message(STATUS "Lifted output:   ${RECOMP_DIR}")

if(NOT EXISTS "${RECOMP_DIR}/ppu_recomp.h")
    message(FATAL_ERROR
        "No ppu_recomp.h in ${RECOMP_DIR}.\n"
        "That header and the lifted sources beside it are what "
        "tools/ppu_lifter.py writes. Run the lifter, drop its output there, "
        "or point -DRECOMP_DIR= at wherever it already is.")
endif()

# The lifted translation units. A game's lift is hundreds of generated files,
# so they are globbed rather than listed; re-run CMake after a fresh lift.
file(GLOB RECOMP_SOURCES CONFIGURE_DEPENDS
    "${RECOMP_DIR}/*.c"
    "${RECOMP_DIR}/*.cpp"
)
if(NOT RECOMP_SOURCES)
    message(FATAL_ERROR
        "${RECOMP_DIR} has a ppu_recomp.h but no .c or .cpp beside it. The "
        "lifted functions and the function table live in those; without them "
        "there is nothing to run.")
endif()
list(LENGTH RECOMP_SOURCES RECOMP_SOURCE_COUNT)
message(STATUS "Lifted sources:  ${RECOMP_SOURCE_COUNT} file(s)")

# ---------------------------------------------------------------------------
# ps3recomp runtime library
# ---------------------------------------------------------------------------
# Built from source as a subdirectory rather than imported as a prebuilt
# archive. A static library carries none of its own link requirements, so an
# imported one arrives without SDL2, pthreads, the Metal frameworks or the
# Winsock/XInput imports -- the link then fails on every platform for a
# different reason. add_subdirectory hands all of that over with the target.
add_subdirectory("${PS3RECOMP_DIR}" "${CMAKE_BINARY_DIR}/ps3recomp_sdk"
                 EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------------------
# The HLE NID table
# ---------------------------------------------------------------------------
# Maps each firmware import NID onto the handler in the runtime that answers
# it. A port may keep a hand-curated one beside its lift; otherwise generate
# the canonical every-module table, which is what the toolkit's own boot
# harness uses.
if(EXISTS "${RECOMP_DIR}/ppu_hle_nids.cpp")
    set(HLE_NID_TABLE "${RECOMP_DIR}/ppu_hle_nids.cpp")
    message(STATUS "HLE NID table:   ${HLE_NID_TABLE}")
else()
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(HLE_NID_TABLE "${CMAKE_CURRENT_BINARY_DIR}/ppu_hle_nids.cpp")
    # The generator discovers handlers from library definitions. Rebuild when
    # an existing module changes, and reconfigure when a new module is added.
    file(GLOB_RECURSE HLE_NID_SOURCES CONFIGURE_DEPENDS
        "${PS3RECOMP_DIR}/libs/*.c")
    # A removed input cannot make the output older than a remaining dependency.
    # Track the list itself so deletions also remove stale handler references.
    set(HLE_NID_SOURCE_LIST "${CMAKE_CURRENT_BINARY_DIR}/hle_nid_sources.txt")
    file(GENERATE OUTPUT "${HLE_NID_SOURCE_LIST}" CONTENT "${HLE_NID_SOURCES}\n")
    add_custom_command(
        OUTPUT "${HLE_NID_TABLE}"
        COMMAND "${Python3_EXECUTABLE}"
                "${PS3RECOMP_DIR}/tools/gen_hle_nids.py"
                --out "${HLE_NID_TABLE}" --all
        DEPENDS "${PS3RECOMP_DIR}/tools/gen_hle_nids.py"
                "${PS3RECOMP_DIR}/tools/nid_database.py"
                ${HLE_NID_SOURCES} "${HLE_NID_SOURCE_LIST}"
        COMMENT "Generating the HLE NID -> handler table")
    message(STATUS "HLE NID table:   generated (every module)")
endif()

# ---------------------------------------------------------------------------
# The game executable
# ---------------------------------------------------------------------------
# The PPU boot scaffold is compiled here rather than taken from the runtime
# library: every one of these files #includes the lifter's per-game
# ppu_recomp.h, so they can only be built against a particular lift.
set(PS3RECOMP_SCAFFOLD
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_loader.cpp"
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_hle.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/d00_fs_bridge.cpp"
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_sysprx.cpp"
)

# ---------------------------------------------------------------------------
# Lifted SPU images (optional)
# ---------------------------------------------------------------------------
# A title that runs SPU work gets its images lifted into <SPU_DIR>/<image>/ by
# tools/spu_lifter.py, with a registration TU generated by
# tools/build_spu_workloads.py. cellSpurs dispatches them by content
# fingerprint, so the generated table is keyed to the images THIS build ships:
# a table generated from another release registers signatures that can never
# match, which is worse than shipping none. Both the table and the job-module
# registry self-register from constructors and are therefore optional -- a tree
# that has not lifted its SPU images yet configures and links without them.
set(SPU_DIR "${CMAKE_CURRENT_SOURCE_DIR}/spu" CACHE PATH
    "Directory holding the lifted SPU images (<SPU_DIR>/<image>/spu_recomp.c)")
option(PORT_ENABLE_SPU "Compile and register the title's lifted SPU images" ON)

set(PORT_SPU_INPUTS "" CACHE STRING
    "Input files to scan for all embedded SPU ELF programs (semicolon-separated decrypted ELF/PRX/data paths)")
set(SPU_SOURCES "")
if(PORT_ENABLE_SPU AND PORT_SPU_INPUTS)
    include("${PS3RECOMP_DIR}/cmake/PS3RecompSPU.cmake")
    ps3recomp_generate_spu("${CMAKE_CURRENT_BINARY_DIR}/generated_spu" ${PORT_SPU_INPUTS})
    list(APPEND SPU_SOURCES ${SPU_GENERATED_SOURCES}
         "${PS3RECOMP_DIR}/runtime/spu/spu_dispatch_mt.c")
elseif(PORT_ENABLE_SPU)
    file(GLOB SPU_LIFTED CONFIGURE_DEPENDS "${SPU_DIR}/*/spu_recomp.c")
    if(SPU_LIFTED)
        list(LENGTH SPU_LIFTED SPU_IMAGE_COUNT)
        message(STATUS "Lifted SPU:      ${SPU_IMAGE_COUNT} image(s)")
        # The musttail indirect-branch fast path. Excluded from the runtime
        # library on purpose (see the SDK root CMakeLists): it must be built
        # here, by clang, or the tail call degrades to a plain call and a guest
        # loop that branches indirectly walks the thread stack off its guard
        # page a few thousand iterations in.
        list(APPEND SPU_SOURCES ${SPU_LIFTED}
             "${PS3RECOMP_DIR}/runtime/spu/spu_dispatch_mt.c")
        # Generated beside the lift; each is present only once its generator
        # has been run, so each is included only if it is actually here.
        foreach(gen IN ITEMS spu_workloads.c spu_audio_overlays.c jobmods_register.c taskset_policy_bytes.c)
            if(EXISTS "${SPU_DIR}/${gen}")
                list(APPEND SPU_SOURCES "${SPU_DIR}/${gen}")
            else()
                message(STATUS "  (no ${gen} -- not registered)")
            endif()
        endforeach()
    else()
        message(STATUS "Lifted SPU:      none found in ${SPU_DIR}")
    endif()
endif()

add_executable(${PROJECT_NAME}
    main.cpp
    stubs.cpp
    savedata_overlay.cpp
    scene_state.cpp
    challenge_mode.cpp
    game_plugins.cpp
    native_char/d3d12_char_renderer.cpp
    native_char/d3d12_probe_renderer.cpp
    native_char/gltf_loader.cpp
    native_char/mc_bridge.cpp
    native_char/modular_character.cpp
    native_char/skeleton_retarget.cpp
    ${PS3RECOMP_SCAFFOLD}
    ${HLE_NID_TABLE}
    ${RECOMP_SOURCES}
    ${SPU_SOURCES}
)
if(WIN32)
    include(native_char/scene_backend.cmake)
    # Build independently of the host. All GLB, skinning and rendering state
    # stays on the DLL side of the versioned FemC interface.
    add_library(BakuganFemC MODULE EXCLUDE_FROM_ALL
        plugins/female_mc/runtime.cpp plugins/female_mc/femc.rc
        native_char/modular_character.cpp native_char/gltf_loader.cpp
        native_char/skeleton_retarget.cpp native_char/d3d12_char_renderer.cpp)
    set_target_properties(BakuganFemC PROPERTIES PREFIX "")
    target_include_directories(BakuganFemC PRIVATE plugins/female_mc native_char)
    target_compile_definitions(BakuganFemC PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(BakuganFemC PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/guard:cf>")
    target_link_libraries(BakuganFemC PRIVATE d3d12 dxgi d3dcompiler)
    set_source_files_properties(plugins/female_mc/femc.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/female_mc/character.hlsl")
    target_link_options(BakuganFemC PRIVATE /RELEASE /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF)
    add_executable(CharacterPreview EXCLUDE_FROM_ALL
        native_char/character_preview_main.cpp native_char/modular_character.cpp
        native_char/gltf_loader.cpp native_char/d3d12_char_renderer.cpp)
    target_compile_definitions(CharacterPreview PRIVATE NATIVE_CHAR_PREVIEW_ONLY=1 NOMINMAX)
    target_compile_features(CharacterPreview PRIVATE cxx_std_20)
    target_link_libraries(CharacterPreview PRIVATE d3d12 dxgi d3dcompiler)
    # Stage local female_mc assets only for the standalone CharacterPreview tool,
    # never into the main BakuganRecomp build/release output.
    add_custom_target(female_mc_assets
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/../assets/female_mc"
            "$<TARGET_FILE_DIR:CharacterPreview>/assets/female_mc"
        VERBATIM)
    add_dependencies(CharacterPreview female_mc_assets)
endif()

# Region of the lifted game. EU = BLES00758 (default), US = BLUS30356. The two
# discs are the same build with a 0x70-byte layout delta; the port layer maps
# the addresses at compile time (see docs/NTSCU_BLUS30356.md).
set(BAKUGAN_REGION "EU" CACHE STRING
    "Region of the lifted game: EU (BLES00758) or US (BLUS30356)")
set_property(CACHE BAKUGAN_REGION PROPERTY STRINGS EU US)
string(TOUPPER "${BAKUGAN_REGION}" BAKUGAN_REGION)
if(BAKUGAN_REGION STREQUAL "US")
    target_compile_definitions(${PROJECT_NAME} PRIVATE BAKUGAN_NTSCU=1)
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "BakuganRecomp-US")
elseif(BAKUGAN_REGION STREQUAL "EU")
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "BakuganRecomp")
else()
    message(FATAL_ERROR "BAKUGAN_REGION must be EU or US, got '${BAKUGAN_REGION}'")
endif()
message(STATUS "Game region:     ${BAKUGAN_REGION}")

# Direct calls bypass the PPU dispatch table. Generate private probe variants
# in the build tree, never changing the original lifts or their offline calls.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(manual_generator "${CMAKE_CURRENT_SOURCE_DIR}/../tools/generate_manual_probes.py")
set(manual_probes "${CMAKE_CURRENT_BINARY_DIR}/manual_probes.cpp")
add_custom_command(OUTPUT "${manual_probes}"
    COMMAND "${Python3_EXECUTABLE}" "${manual_generator}" "${RECOMP_DIR}"
            "${manual_probes}" "${BAKUGAN_REGION}"
    DEPENDS "${manual_generator}" ${RECOMP_SOURCES}
    VERBATIM)
target_sources(${PROJECT_NAME} PRIVATE "${manual_probes}")
set_property(SOURCE "${manual_probes}" APPEND PROPERTY INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}")

# The lifted SPU sources use bare #include "spu_context.h". Scope that include
# directory (and their flags) to those TUs alone: adding it to the whole target
# changes the compile command of every lifted PPU TU, and those are large enough
# that the needless rebuild is measured in tens of minutes.
#   SPU_USE_DISPATCH_MT -- route SPU_IB_DISPATCH through the musttail path.
#   -O2                 -- the SPU sources are small and decode-hot, so they get
#                          full optimization regardless of the per-config
#                          default. The last -O on the line wins. (The target
#                          itself is not pinned to -O1: build.ninja carries
#                          /O2 for the lifted PPU TUs too.)
if(SPU_SOURCES)
    set_source_files_properties(${SPU_SOURCES} PROPERTIES
        INCLUDE_DIRECTORIES "${PS3RECOMP_DIR}/runtime/spu"
        COMPILE_DEFINITIONS SPU_USE_DISPATCH_MT)
    if(NOT MSVC OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        set_source_files_properties(${SPU_SOURCES} PROPERTIES COMPILE_OPTIONS "-O2")
    endif()
endif()

option(PORT_SPU_SSE41 "Use SSE4.1 SPU helpers on Windows x64 (requires SSE4.1 CPU)" ON)
option(PORT_SPU_AVX2 "Use exact vector SPU floating point (requires AVX2 CPU)" ON)
if(PORT_SPU_SSE41 AND SPU_SOURCES AND WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8
   AND MSVC AND CMAKE_C_COMPILER_ID MATCHES "Clang" AND NOT CMAKE_SYSTEM_PROCESSOR MATCHES "ARM|arm")
    # Enable the toolkit's tested SIMD shuffle path in generated SPU code.
    # Keep this source-scoped so the large PPU lift does not rebuild.
    set_property(SOURCE ${SPU_SOURCES} APPEND PROPERTY COMPILE_OPTIONS "/clang:-msse4.1")
    set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_DEFINITIONS BAKUGAN_SPU_SSE41=1)
    if(PORT_SPU_AVX2)
        set_property(SOURCE ${SPU_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
            "/clang:-mavx2" "/clang:-ffp-contract=off")
        set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_DEFINITIONS BAKUGAN_SPU_AVX2=1)
    endif()
    # MultiStream audio kernel and DSP overlays benefit from hardware SSE float32 without impacting SPURS gameplay tasks.
    foreach(_spu_src IN LISTS SPU_SOURCES)
        if(_spu_src MATCHES "(spu_0000_at_0063C400|audio_pcm|audio_mix)[/\\\\]spu_recomp\\.c$")
            set_property(SOURCE "${_spu_src}" APPEND PROPERTY COMPILE_DEFINITIONS SPU_FAST_FLOAT=1)
        endif()
    endforeach()
endif()

# Keep version information even when there is no locally generated icon.
if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app.rc")
    target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/app.rc")
    set(_app_rc_deps)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/bakugan.ico")
        list(APPEND _app_rc_deps "${CMAKE_CURRENT_SOURCE_DIR}/assets/bakugan.ico")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app.manifest")
        list(APPEND _app_rc_deps "${CMAKE_CURRENT_SOURCE_DIR}/app.manifest")
    endif()
    if(_app_rc_deps)
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/app.rc"
            PROPERTIES OBJECT_DEPENDS "${_app_rc_deps}")
    endif()
    # GUI subsystem: no console window. main() is kept as the entry point.
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_options(${PROJECT_NAME} PRIVATE /ENTRY:mainCRTStartup)
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    "${RECOMP_DIR}"                            # the generated ppu_recomp.h
    "${PS3RECOMP_DIR}/include"
    "${PS3RECOMP_DIR}/runtime/ppu"
    "${PS3RECOMP_DIR}/runtime/spu"
    "${PS3RECOMP_DIR}/runtime/memory"
    "${PS3RECOMP_DIR}/runtime/syscalls"
    "${PS3RECOMP_DIR}/runtime/platform"        # win32_compat.h and friends
    "${PS3RECOMP_DIR}/libs/system"
    "${PS3RECOMP_DIR}/libs/video"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    ps3recomp_runtime
)

set_property(SOURCE stubs.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${PS3RECOMP_DIR}/libs/input")

# The runtime is C++, and on Apple also Objective-C. Letting CMake infer the
# link language from the generated C would leave the C++ standard library out.
set_target_properties(${PROJECT_NAME} PROPERTIES LINKER_LANGUAGE CXX)

# Windows system import libraries. dbghelp symbolizes crash-handler addresses
# against the PDB, user32 and gdi32 are what the backend's window and its GDI
# present are made of, and winmm is timeBeginPeriod. None of the four names
# anything a POSIX linker can find; the D3D12 backend's own imports come in
# through the #pragma comment(lib) in libs/video/rsx_d3d12_backend.c.
if(WIN32)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    include(FetchContent)
    FetchContent_Declare(recomp_achievements
        URL https://codeload.github.com/elripalda/RecompAchievements/tar.gz/ba51afdb16f59bd6bb3a7171a39c9b7ef2ae96f6
        URL_HASH SHA256=bd41354c79eddff9b3aaae96958799b4709735a59e9cde07be0dbeb8cc067cc4
        SOURCE_SUBDIR sdk)
    FetchContent_MakeAvailable(recomp_achievements)
    # Only the bridge includes the SDK. Keep the lifted compile commands stable.
    set_source_files_properties(trophy_integration.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${recomp_achievements_SOURCE_DIR}/sdk/include;${PS3RECOMP_DIR}/libs/network"
        COMPILE_DEFINITIONS "BAKUGAN_VERSION=\"${PROJECT_VERSION}\"")
    target_sources(${PROJECT_NAME} PRIVATE trophy_integration.cpp)
    add_dependencies(${PROJECT_NAME} rl_achievements)
    target_link_libraries(${PROJECT_NAME} PRIVATE "$<TARGET_LINKER_FILE:rl_achievements>")
    install(FILES "${recomp_achievements_SOURCE_DIR}/LICENSE"
        DESTINATION bin/licenses RENAME RecompAchievements.txt)
    install(FILES "${recomp_achievements_SOURCE_DIR}/sdk/third_party/cjson/LICENSE"
        DESTINATION bin/licenses RENAME cJSON.txt)
    install(FILES "${recomp_achievements_SOURCE_DIR}/sdk/third_party/rcheevos/LICENSE"
        DESTINATION bin/licenses RENAME rcheevos.txt)

    add_subdirectory(third_party/FidelityFX)
    target_link_libraries(${PROJECT_NAME} PRIVATE bakugan_fidelityfx)
    find_path(BAKUGAN_DXC_REDIST_DIR NAMES dxcompiler.dll
        HINTS "$ENV{WindowsSdkDir}/Redist/D3D/x64"
              "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/Redist/D3D/x64"
        NO_DEFAULT_PATH)
    if(BAKUGAN_DXC_REDIST_DIR AND EXISTS "${BAKUGAN_DXC_REDIST_DIR}/dxil.dll")
        set(_dxc_dlls "${BAKUGAN_DXC_REDIST_DIR}/dxcompiler.dll" "${BAKUGAN_DXC_REDIST_DIR}/dxil.dll")
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_dxc_dlls} "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            VERBATIM)
        install(FILES ${_dxc_dlls} DESTINATION bin)
    endif()
    target_sources(${PROJECT_NAME} PRIVATE video_decoder.cpp movie_audio.cpp movie_video.cpp sail_video.cpp output_upscale.cpp)
    configure_file(output_upscale.hlsl "${CMAKE_CURRENT_BINARY_DIR}/shaders/present.hlsl" COPYONLY)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        d3d12 dxgi d3dcompiler
        mfplat mfreadwrite mfuuid ole32
        dbghelp
        user32
        gdi32
        winmm
    )

    include(cmake/SDL3.cmake)
    add_library(OnlineInputIPC STATIC online_input_ipc.cpp)
    target_include_directories(OnlineInputIPC PRIVATE "${PS3RECOMP_DIR}/include")
    target_link_libraries(OnlineInputIPC PRIVATE bcrypt advapi32 user32)
    add_library(InputProfileClient STATIC input_profile_client.cpp gamepad_devices.cpp player_config.cpp)
    target_include_directories(InputProfileClient PUBLIC "${BAKUGAN_SDL3_ROOT}/include")
    target_link_libraries(InputProfileClient PUBLIC "${BAKUGAN_SDL3_LIBRARY}" user32)
    add_library(OnlineLobby STATIC online_lobby.cpp online_firebase.cpp)
    target_link_libraries(OnlineLobby PRIVATE bcrypt winhttp ws2_32 shell32)
    add_executable(OnlineLobbyTest EXCLUDE_FROM_ALL ../tools/tests/online_lobby_test.cpp)
    target_link_libraries(OnlineLobbyTest PRIVATE OnlineLobby)
    target_sources(${PROJECT_NAME} PRIVATE bakugan_ui_assets.cpp)
    target_link_libraries(${PROJECT_NAME} PRIVATE gdiplus)
    # Camera and portrait requests bypass the dispatch table. Redirect only the
    # calling translation units, keeping the stock loaders in unit 000.
    set_property(SOURCE "${RECOMP_DIR}/ppu_recomp_002.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS func_00034838=extra_portrait_load)
    set_property(SOURCE "${RECOMP_DIR}/ppu_recomp_003.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS func_0004D508=extra_camera_load)
    option(BAKUGAN_ENABLE_LAN_BUILD "Include experimental online multiplayer in game executable" OFF)
    set(BAKUGAN_LAN_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../bakugan-ipc-upstream/moonlight-qt/libs/windows"
        CACHE PATH "Moonlight Qt v25 x64 development dependencies for the private LAN lab")
    if(BAKUGAN_ENABLE_LAN_BUILD AND EXISTS "${BAKUGAN_LAN_SDK}/include/x64/openssl/ssl.h")
        add_library(BakuganInput SHARED lan_input_adapter.cpp lan_audio.cpp)
        target_include_directories(BakuganInput PRIVATE "${PS3RECOMP_DIR}/include")
        target_link_libraries(BakuganInput PRIVATE InputProfileClient OnlineInputIPC mmdevapi ole32)
        add_library(OnlineLan STATIC online_lan.cpp)
        target_include_directories(OnlineLan PRIVATE "${BAKUGAN_LAN_SDK}/include/x64" "${PS3RECOMP_DIR}/include")
        target_link_libraries(OnlineLan PRIVATE OnlineLobby OnlineInputIPC ws2_32 advapi32 user32
            "${BAKUGAN_LAN_SDK}/lib/x64/libssl.lib" "${BAKUGAN_LAN_SDK}/lib/x64/libcrypto.lib")
        add_executable(BakuganLan lan_join.cpp)
        target_link_libraries(BakuganLan PRIVATE InputProfileClient)
        target_sources(${PROJECT_NAME} PRIVATE online_overlay.cpp)
        set_property(SOURCE input_bridge.cpp savedata_overlay.cpp stubs.cpp bakugan_ui_assets.cpp online_overlay.cpp
            APPEND PROPERTY COMPILE_DEFINITIONS BAKUGAN_LAN_BUILD)
        target_compile_definitions(OnlineLobbyTest PRIVATE BAKUGAN_LAN_BUILD)
        add_executable(OnlineOverlayTest EXCLUDE_FROM_ALL
            ../tools/tests/online_overlay_test.cpp online_overlay.cpp bakugan_ui_assets.cpp)
        target_include_directories(OnlineOverlayTest PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}" "${PS3RECOMP_DIR}/include" "${PS3RECOMP_DIR}/libs/codec")
        target_link_libraries(OnlineOverlayTest PRIVATE OnlineLobby InputProfileClient gdiplus user32)
        target_compile_definitions(OnlineOverlayTest PRIVATE BAKUGAN_LAN_BUILD)
        foreach(target ${PROJECT_NAME} BakuganLan OnlineLobbyTest)
            target_link_libraries(${target} PRIVATE OnlineLan delayimp)
            target_link_options(${target} PRIVATE /DELAYLOAD:libcrypto-3-x64.dll /DELAYLOAD:libssl-3-x64.dll)
            add_dependencies(${target} BakuganInput)
        endforeach()
        target_include_directories(BakuganLan PRIVATE "${PS3RECOMP_DIR}/include")
        target_include_directories(OnlineLobbyTest PRIVATE "${PS3RECOMP_DIR}/include")
        foreach(dep libssl-3-x64 libcrypto-3-x64)
            configure_file("${BAKUGAN_LAN_SDK}/lib/x64/${dep}.dll" "${CMAKE_CURRENT_BINARY_DIR}/${dep}.dll" COPYONLY)
        endforeach()
    endif()
    add_executable(OnlinePadSim online_pad_sim.cpp)
    target_link_libraries(OnlinePadSim PRIVATE InputProfileClient)
    bakugan_copy_sdl3(OnlinePadSim)
    add_executable(OnlineInputTest EXCLUDE_FROM_ALL ../tools/tests/online_input_test.cpp)
    foreach(target OnlinePadSim OnlineInputTest)
        target_include_directories(${target} PRIVATE "${PS3RECOMP_DIR}/include")
        target_link_libraries(${target} PRIVATE OnlineInputIPC)
    endforeach()
    add_dependencies(OnlineInputTest OnlinePadSim)
    if(BAKUGAN_ENABLE_LAN_BUILD)
        add_dependencies(${PROJECT_NAME} OnlinePadSim)
        target_link_libraries(${PROJECT_NAME} PRIVATE OnlineInputIPC)
    else()
        set_property(SOURCE input_bridge.cpp APPEND PROPERTY COMPILE_DEFINITIONS BAKUGAN_NO_ONLINE_IPC)
    endif()
    target_sources(${PROJECT_NAME} PRIVATE input_bridge.cpp input_context.cpp input_profile_client.cpp player_config.cpp gamepad_devices.cpp)
    # Keep SDL headers scoped: changing every lifted PPU compile command would
    # trigger a large rebuild even though the lifts do not use host input.
    set_source_files_properties(input_bridge.cpp input_context.cpp input_profile_client.cpp player_config.cpp gamepad_devices.cpp
        PROPERTIES INCLUDE_DIRECTORIES "${BAKUGAN_SDL3_ROOT}/include")
    target_link_libraries(${PROJECT_NAME} PRIVATE "${BAKUGAN_SDL3_LIBRARY}")
    target_link_options(${PROJECT_NAME} PRIVATE
        /DEBUG:NONE /RELEASE /OPT:REF /OPT:NOICF /FILEALIGN:4096 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /CETCOMPAT /TSAWARE /MANIFEST:NO
        /VERSION:${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
    bakugan_copy_sdl3(${PROJECT_NAME})
    add_executable(BakuganLauncher WIN32 launcher.cpp launcher_theme.cpp launcher_plugins.cpp player_config.cpp gamepad_devices.cpp)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/launcher.rc")
        target_sources(BakuganLauncher PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/launcher.rc")
        set(_launcher_rc_deps)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/bakugan.ico")
            list(APPEND _launcher_rc_deps "${CMAKE_CURRENT_SOURCE_DIR}/assets/bakugan.ico")
        endif()
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/launcher.manifest")
            list(APPEND _launcher_rc_deps "${CMAKE_CURRENT_SOURCE_DIR}/launcher.manifest")
        endif()
        if(_launcher_rc_deps)
            set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/launcher.rc"
                PROPERTIES OBJECT_DEPENDS "${_launcher_rc_deps}")
        endif()
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app.rc")
        target_sources(BakuganLauncher PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/app.rc")
    endif()
    target_compile_definitions(BakuganLauncher PRIVATE
        BAKUGAN_LAUNCHER_BUILD=1
        "BAKUGAN_VERSION=\"${PROJECT_VERSION}\"")
    target_include_directories(BakuganLauncher PRIVATE "${BAKUGAN_SDL3_ROOT}/include")
    target_link_libraries(BakuganLauncher PRIVATE
        user32 comdlg32 gdi32 gdiplus comctl32 shell32 ole32 winhttp bcrypt "${BAKUGAN_SDL3_LIBRARY}")
    add_library(BakuganArena SHARED
        plugins/arena_continua/plugin.cpp
        plugins/arena_continua/arena_motion.cpp
        plugins/arena_continua/arena_overlay.cpp
        plugins/arena_continua/arena_runtime.cpp
        plugins/arena_continua/arena.rc)
    target_include_directories(BakuganArena PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(BakuganArena PRIVATE /utf-8)
    set_target_properties(BakuganArena PROPERTIES PREFIX "" OUTPUT_NAME "BakuganArena"
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    target_link_options(BakuganArena PRIVATE /RELEASE /OPT:REF /OPT:ICF /FILEALIGN:4096 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /VERSION:${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
    add_library(BakuganThemes SHARED plugins/themes/themes_plugin.cpp plugins/themes/themes.rc)
    target_include_directories(BakuganThemes PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(BakuganThemes PRIVATE "BAKUGAN_VERSION=\"${PROJECT_VERSION}\"")
    target_compile_options(BakuganThemes PRIVATE /utf-8)
    set_target_properties(BakuganThemes PROPERTIES PREFIX "" OUTPUT_NAME "BakuganThemes"
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    target_link_options(BakuganThemes PRIVATE /RELEASE /OPT:REF /OPT:NOICF /FILEALIGN:4096 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF)
    add_executable(ArenaMotionTest EXCLUDE_FROM_ALL
        ../tools/tests/arena_motion_test.cpp plugins/arena_continua/arena_motion.cpp
        plugins/arena_continua/arena_overlay.cpp)
    target_include_directories(ArenaMotionTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(ArenaMotionTest PRIVATE /utf-8)
    add_executable(ModCatalogTest EXCLUDE_FROM_ALL ../tools/tests/mod_catalog_test.cpp)
    target_include_directories(ModCatalogTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    add_executable(SavedataValidationTest EXCLUDE_FROM_ALL ../tools/tests/savedata_validation_test.cpp)
    target_include_directories(SavedataValidationTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(SavedataValidationTest PRIVATE /utf-8)
    add_executable(D00CoexistenceTest EXCLUDE_FROM_ALL
        ../tools/tests/d00_coexistence_test.cpp game_plugins.cpp)
    target_include_directories(D00CoexistenceTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(D00CoexistenceTest PRIVATE /utf-8)
    target_compile_definitions(D00CoexistenceTest PRIVATE
        "BAKUGAN_TEST_ARENA_DLL=\"${CMAKE_CURRENT_BINARY_DIR}/BakuganArena.dll\"")
    add_library(BakuganTestLocale SHARED ../tools/tests/fixtures/launcher_test_locale.cpp)
    target_include_directories(BakuganTestLocale PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    set_target_properties(BakuganTestLocale PROPERTIES PREFIX "" OUTPUT_NAME "BakuganTestLocale")
    add_executable(LauncherPluginsTest EXCLUDE_FROM_ALL
        ../tools/tests/launcher_plugins_test.cpp launcher_plugins.cpp)
    target_include_directories(LauncherPluginsTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(LauncherPluginsTest PRIVATE
        "BAKUGAN_TEST_THEMES_DLL=\"${CMAKE_CURRENT_BINARY_DIR}/BakuganThemes.dll\""
        "BAKUGAN_TEST_LOCALE_DLL=\"${CMAKE_CURRENT_BINARY_DIR}/BakuganTestLocale.dll\"")
    add_dependencies(LauncherPluginsTest BakuganThemes BakuganTestLocale)
    target_link_options(BakuganLauncher PRIVATE
        /DEBUG:NONE /RELEASE /OPT:REF /OPT:NOICF /FILEALIGN:512 /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /GUARD:CF /MANIFEST:NO
        /VERSION:${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
    bakugan_copy_sdl3(BakuganLauncher)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # Emit full CFG target tables with zero runtime overhead in lifted PPU/SPU loops
        # so Windows OS/CRT CFG callbacks stay valid without breaking musttail dispatch.
        target_compile_options(${PROJECT_NAME} PRIVATE /guard:cf,nochecks)
        target_compile_options(ps3recomp_runtime PRIVATE /guard:cf,nochecks)
        target_compile_options(bakugan_fidelityfx PRIVATE /guard:cf,nochecks)
        target_compile_options(BakuganLauncher PRIVATE /O2 /guard:cf)
        target_compile_options(BakuganArena PRIVATE /guard:cf)
        target_compile_options(BakuganThemes PRIVATE /guard:cf)
    elseif(MSVC)
        target_compile_options(${PROJECT_NAME} PRIVATE /guard:cf)
        target_compile_options(ps3recomp_runtime PRIVATE /guard:cf)
        target_compile_options(bakugan_fidelityfx PRIVATE /guard:cf)
        target_compile_options(BakuganLauncher PRIVATE /O2 /guard:cf)
        target_compile_options(BakuganArena PRIVATE /guard:cf)
        target_compile_options(BakuganThemes PRIVATE /guard:cf)
    endif()
    # Launcher sources and their embedded UTF-8 literals are UTF-8 without BOM.
    target_compile_options(BakuganLauncher PRIVATE /utf-8)
    target_compile_options(ModCatalogTest PRIVATE /utf-8)
    target_compile_options(BakuganTestLocale PRIVATE /utf-8)
    target_compile_options(LauncherPluginsTest PRIVATE /utf-8)
    set_property(TARGET BakuganLauncher PROPERTY MSVC_RUNTIME_LIBRARY
        "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    add_custom_target(bakugan_launcher_assets
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/assets/launcher"
                "$<TARGET_FILE_DIR:BakuganLauncher>/assets/launcher"
        VERBATIM)
    # Only regenerate local artwork when the supplied source packs and disc are present.
    set(card_sources "${CMAKE_CURRENT_SOURCE_DIR}/../360-data/Cards")
    set(card_disc "${CMAKE_CURRENT_SOURCE_DIR}/../game/PS3_GAME/USRDIR")
    if(EXISTS "${card_sources}/anime_cards" AND EXISTS "${card_sources}/hd_anime_card_back_design"
       AND EXISTS "${card_disc}/D00.ARC" AND EXISTS "${card_disc}/D00.BIN")
        set(card_tools "${CMAKE_CURRENT_SOURCE_DIR}/../tools")
        file(GLOB card_pngs CONFIGURE_DEPENDS "${card_sources}/*/tex1_*.png"
            "${card_sources}/hd_anime_card_back_design/front desing.png")
        add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/anime_cards.stamp"
            COMMAND "${Python3_EXECUTABLE}" "${card_tools}/build_anime_cards.py"
            COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_CURRENT_BINARY_DIR}/anime_cards.stamp"
            DEPENDS "${card_tools}/build_anime_cards.py" "${card_tools}/build_button_prompts.py"
                    "${card_disc}/D00.ARC" "${card_disc}/D00.BIN" ${card_pngs}
            VERBATIM)
        add_custom_target(bakugan_card_assets DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/anime_cards.stamp")
        add_dependencies(bakugan_launcher_assets bakugan_card_assets)
    endif()
    add_dependencies(BakuganLauncher bakugan_launcher_assets)
    install(DIRECTORY assets/launcher DESTINATION bin/assets)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/button_prompts")
        add_custom_target(bakugan_button_prompt_assets
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                    "${CMAKE_CURRENT_SOURCE_DIR}/assets/button_prompts"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets/button_prompts"
            VERBATIM)
        add_dependencies(${PROJECT_NAME} bakugan_button_prompt_assets)
        install(DIRECTORY assets/button_prompts DESTINATION bin/assets)
    endif()
    install(TARGETS BakuganLauncher RUNTIME DESTINATION bin)
    install(FILES "${BAKUGAN_SDL3_ROOT}/lib/x64/SDL3.dll" DESTINATION bin)
    install(FILES "${BAKUGAN_SDL3_ROOT}/LICENSE.txt" DESTINATION bin/licenses RENAME SDL3.txt)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/shaders/present.hlsl" DESTINATION bin/shaders)
    add_executable(ManualLabTest EXCLUDE_FROM_ALL ../tools/tests/manual_lab_test.cpp
        "${PS3RECOMP_DIR}/libs/system/cellSaveData.c")
    target_include_directories(ManualLabTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
        "${PS3RECOMP_DIR}/libs/system" "${PS3RECOMP_DIR}/include")
    if(BAKUGAN_REGION STREQUAL "US")
        target_compile_definitions(ManualLabTest PRIVATE BAKUGAN_NTSCU=1)
    endif()
    add_executable(PlayerInputTest EXCLUDE_FROM_ALL
        ../tools/tests/player_input_test.cpp input_context.cpp)
    target_include_directories(PlayerInputTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${BAKUGAN_SDL3_ROOT}/include")
    target_link_libraries(PlayerInputTest PRIVATE InputProfileClient user32 gdiplus "${BAKUGAN_SDL3_LIBRARY}")
    bakugan_copy_sdl3(PlayerInputTest)
    add_executable(PlayerPadProviderTest EXCLUDE_FROM_ALL
        ../tools/tests/player_pad_provider_test.cpp input_context.cpp
        "${PS3RECOMP_DIR}/libs/input/cellPad.c")
    target_include_directories(PlayerPadProviderTest PRIVATE
        "${PS3RECOMP_DIR}" "${PS3RECOMP_DIR}/include" "${BAKUGAN_SDL3_ROOT}/include")
    target_link_libraries(PlayerPadProviderTest PRIVATE InputProfileClient OnlineInputIPC user32 Xinput9_1_0 "${BAKUGAN_SDL3_LIBRARY}")
    add_dependencies(PlayerPadProviderTest OnlinePadSim)
    bakugan_copy_sdl3(PlayerPadProviderTest)
    add_executable(MoviePlaybackTest EXCLUDE_FROM_ALL
        ../tools/tests/movie_playback_test.cpp movie_audio.cpp movie_video.cpp video_decoder.cpp)
    target_include_directories(MoviePlaybackTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(MoviePlaybackTest PRIVATE mfplat mfreadwrite mfuuid ole32 winmm)
    add_executable(PlayerTrophyTest EXCLUDE_FROM_ALL
        ../tools/tests/player_trophy_test.cpp trophy_integration.cpp
        "${PS3RECOMP_DIR}/libs/network/sceNpTrophy.c"
        "${PS3RECOMP_DIR}/libs/system/cellSysutil.c")
    target_include_directories(PlayerTrophyTest PRIVATE "${PS3RECOMP_DIR}/include"
        "${PS3RECOMP_DIR}/libs/network" "${PS3RECOMP_DIR}/libs/system")
    target_link_libraries(PlayerTrophyTest PRIVATE rl_achievements)
endif()

# ---------------------------------------------------------------------------
# Compiler-specific flags
# ---------------------------------------------------------------------------
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(${PROJECT_NAME} PRIVATE
        -Wall -Wextra -Wno-unused-parameter
        -fno-strict-aliasing
        # The lift spells PPC arithmetic as signed C arithmetic, which must wrap;
        # without this, clang exploits overflow UB (e.g. folds "x*x < 0" to false).
        -fwrapv
    )
elseif(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE
        /W3 /wd4100 /wd4244 /wd4267
        /Zc:__cplusplus         # report correct __cplusplus value
        # ppu_recomp.h defines PPU_FENCE, the lowering of the guest's
        # sync/lwsync/eieio/isync, and in C that is <stdatomic.h>. The lifter
        # writes C++ by default, but --single-file writes ppu_recomp.c, and a
        # port that took it would not compile without this. The runtime's own
        # build already carries the same flag for the same reason.
        /experimental:c11atomics
    )
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        _CRT_SECURE_NO_WARNINGS
    )
endif()

# The lifted translation units are machine-generated and can run to hundreds of
# thousands of lines each, so they get their own flags:
#
#   - warnings off. They are about generated code and nobody will act on them,
#     and at this volume they bury the diagnostics that matter.
#   - no floating-point contraction. arm64 fuses a multiply and an add by
#     default; a PPC fmadd is spelt as one where the lifter means one.
#   - /bigobj on MSVC. A single lifted file routinely passes the 65,536-section
#     limit of the default object format.
if(MSVC)
    set_source_files_properties(${RECOMP_SOURCES} "${manual_probes}" PROPERTIES
        COMPILE_OPTIONS "/w;/bigobj")
else()
    set_source_files_properties(${RECOMP_SOURCES} "${manual_probes}" PROPERTIES
        COMPILE_OPTIONS "-w;-ffp-contract=off")
endif()

foreach(_recomp_src IN LISTS RECOMP_SOURCES)
    if(BAKUGAN_REGION STREQUAL "EU" AND _recomp_src MATCHES "ppu_recomp_000\\.cpp$")
        set_property(SOURCE "${_recomp_src}" APPEND PROPERTY
            COMPILE_DEFINITIONS "func_0003242C=func_0003242C_orig")
    elseif(_recomp_src MATCHES "ppu_recomp_001\\.cpp$")
        set_property(SOURCE "${_recomp_src}" APPEND PROPERTY
            COMPILE_DEFINITIONS "func_0009575C=func_0009575C_orig" "func_000AFC88=func_000AFC88_orig")
    elseif(_recomp_src MATCHES "ppu_recomp_007\\.cpp$")
        set_property(SOURCE "${_recomp_src}" APPEND PROPERTY
            COMPILE_DEFINITIONS "func_0026D1B0=func_0026D1B0_orig" "func_0026D3B4=func_0026D3B4_orig")
    elseif(_recomp_src MATCHES "ppu_recomp_008\\.cpp$")
        if(BAKUGAN_REGION STREQUAL "EU")
            set_property(SOURCE "${_recomp_src}" APPEND PROPERTY
                COMPILE_DEFINITIONS "func_002BBAE8=func_002BBAE8_orig" "func_002BCF28=func_002BCF28_orig")
        else()
            set_property(SOURCE "${_recomp_src}" APPEND PROPERTY
                COMPILE_DEFINITIONS "func_002BBA78=func_002BBA78_orig" "func_002BCEB8=func_002BCEB8_orig")
        endif()
    endif()
endforeach()

# ---------------------------------------------------------------------------
# Install
# ---------------------------------------------------------------------------
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
