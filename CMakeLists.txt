# MkManager: a hub app that gathers and opens MealKit projects, engines, and tools (SDL3 + Dear ImGui, same framework as the MkAudio tool).
# Doesn't link the engine: connects to the engine/editor/tools only through files (mealkit.project, user folder lists, mealkit-tool.txt) and command lines.
#   build.bat                 (Windows: vcvars64 + Ninja, build\windows\bin\MkManager.exe, including tests)
#   cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build/linux && ctest --test-dir build/linux   (build/<os>: windows, linux, macos)
#   cmake --install build --prefix "%LOCALAPPDATA%\MealKit\manager"   (the editor launches this when opened without a project)
cmake_minimum_required(VERSION 3.25)
project(MkManager VERSION 0.18.4 LANGUAGES C CXX)

# Built on its own with clang or GCC: compiles through ccache and links with lld, where they are installed. A host project sets its own.
# Objects fit any folder this repository is checked out to (a git worktree, another machine), so paths are hashed relative to it and no
# precompiled headers are used (SDL's): those hold full paths
if(PROJECT_IS_TOP_LEVEL AND NOT MSVC AND NOT EMSCRIPTEN)
    find_program(MK_CCACHE_PROGRAM ccache)
    if(MK_CCACHE_PROGRAM AND (NOT CMAKE_CXX_COMPILER_LAUNCHER OR CMAKE_CXX_COMPILER_LAUNCHER MATCHES "(^|/)ccache$"))
        execute_process(COMMAND ${MK_CCACHE_PROGRAM} --version OUTPUT_VARIABLE mk_ccache_version ERROR_QUIET)
        if(mk_ccache_version MATCHES "version ([0-9]+\\.[0-9]+)" AND CMAKE_MATCH_1 VERSION_GREATER_EQUAL 4.8) # takes settings as arguments
            set(CMAKE_C_COMPILER_LAUNCHER ${MK_CCACHE_PROGRAM} "base_dir=${CMAKE_SOURCE_DIR}" "hash_dir=false")
            set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_C_COMPILER_LAUNCHER})
            set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
        endif()
    endif()
    find_program(MK_LLD_PROGRAM ld.lld)
    if(MK_LLD_PROGRAM AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        add_link_options(-fuse-ld=lld)
    endif()
endif()

# SDL3 (static, without tests/examples)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/SDL EXCLUDE_FROM_ALL)

set(imgui_dir ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
add_library(mkmanager_imgui STATIC
    ${imgui_dir}/imgui.cpp ${imgui_dir}/imgui_draw.cpp ${imgui_dir}/imgui_tables.cpp ${imgui_dir}/imgui_widgets.cpp
    ${imgui_dir}/backends/imgui_impl_sdl3.cpp ${imgui_dir}/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(mkmanager_imgui PUBLIC ${imgui_dir} ${imgui_dir}/backends)
target_link_libraries(mkmanager_imgui PUBLIC SDL3::SDL3-static)

# Tool contract (MealKit-Contract, copied into third_party/mkcontract with that repo's tools/vendor.ps1): user folder, lists, tool manifests, module list
set(MKCONTRACT_BUILD_TESTS OFF)
add_subdirectory(third_party/mkcontract)

# Tool kit (MkKit, copied into third_party/mkkit with that repo's tools/vendor.ps1): look, widgets, language, window shell
set(MKKIT_IMGUI_TARGET mkmanager_imgui)
set(MKKIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mkkit" CACHE PATH "MkKit sources (a checkout while working on both)")
add_subdirectory(${MKKIT_DIR} ${CMAKE_CURRENT_BINARY_DIR}/mkkit)

# Data layer (no window, used by tests)
add_library(mkmanager_core STATIC src/Catalog.h src/Catalog.cpp src/DesktopEntries.h src/DesktopEntries.cpp src/Strings.h src/Sync.h src/Sync.cpp src/Lfs.h src/Lfs.cpp src/History.h src/History.cpp src/Share.h src/Share.cpp src/Get.h src/Get.cpp src/GitProgress.h src/GitProgress.cpp src/Records.h src/Records.cpp src/GitState.h src/GitState.cpp src/DiskUse.h src/DiskUse.cpp src/Exports.h src/Exports.cpp src/SelfUpdate.h src/SelfUpdate.cpp src/Support.h src/Support.cpp)
target_include_directories(mkmanager_core PUBLIC src)
target_link_libraries(mkmanager_core PUBLIC mkcontract mkkit_strings mkkit_jobs)
target_compile_features(mkmanager_core PUBLIC cxx_std_20)

add_executable(MkManager WIN32 src/main.cpp src/App.h src/AppShared.h src/App.cpp src/AppProjects.cpp src/AppTools.cpp src/AppMods.cpp src/AppNewProject.cpp src/AppSettings.cpp src/Job.h src/Job.cpp src/Sync.h src/SyncGlue.h src/SyncGlue.cpp src/AppSync.cpp src/AppJobs.cpp src/AppReleases.cpp src/AppEngineChange.cpp src/AppProjectTools.cpp src/AppExport.cpp src/AppSupport.cpp src/ImageFile.h src/ImageFile.cpp)
target_link_libraries(MkManager PRIVATE mkmanager_core mkmanager_imgui mkkit_sdl_app SDL3::SDL3-static)
target_compile_definitions(MkManager PRIVATE MKMANAGER_VERSION="${PROJECT_VERSION}")

foreach(target mkmanager_core MkManager)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endforeach()
if(MSVC)
    target_compile_options(mkmanager_imgui PRIVATE /utf-8)
endif()

set_target_properties(MkManager PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
foreach(config Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER ${config} upper)
    set_target_properties(MkManager PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${upper} ${CMAKE_BINARY_DIR}/bin)
endforeach()

enable_testing()
add_executable(mkmanager_tests tests/CatalogTests.cpp src/Job.h src/Job.cpp)
target_link_libraries(mkmanager_tests PRIVATE mkmanager_core SDL3::SDL3-static)
target_compile_definitions(mkmanager_tests PRIVATE MKMANAGER_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
    target_compile_options(mkmanager_tests PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(mkmanager_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME mkmanager_tests COMMAND mkmanager_tests)
# The window against approved pictures (MkKit cmake/Golden.cmake). No release index: the pictures don't depend on the network
if(NOT CMAKE_CROSSCOMPILING) # RunGolden starts the program itself, past Wine
    include(${MKKIT_DIR}/cmake/Golden.cmake)
    mkkit_golden_test(mkmanager_golden_support MkManager ${CMAKE_CURRENT_SOURCE_DIR}/tests/window/support.png ARGS --support --frames 30)
    mkkit_golden_test(mkmanager_golden_support_light MkManager ${CMAKE_CURRENT_SOURCE_DIR}/tests/window/support_light.png ARGS --support --theme light --frames 30)
endif()
# install.ps1 with the PowerShell the Manager runs it with (macOS has no packages to install)
if(WIN32)
    add_test(NAME mkmanager_install_test COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/install_test.ps1)
    add_test(NAME mkmanager_install_versions_test COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/install_versions_test.ps1)
elseif(NOT APPLE)
    find_program(MKMANAGER_PWSH pwsh)
    if(MKMANAGER_PWSH)
        add_test(NAME mkmanager_install_test COMMAND ${MKMANAGER_PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/install_test.ps1)
        add_test(NAME mkmanager_install_versions_test COMMAND ${MKMANAGER_PWSH} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/install_versions_test.ps1)
    endif()
endif()

install(TARGETS MkManager RUNTIME DESTINATION .)
# Icon font (engine docs/TOOL_DESIGN.md section 2): read from beside the executable, so it is copied there and installed with it
add_custom_command(TARGET MkManager POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fluent-icons/FluentSystemIcons-Regular.ttf $<TARGET_FILE_DIR:MkManager>)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fluent-icons/FluentSystemIcons-Regular.ttf DESTINATION .)
# UI font (Pretendard), read from beside the icon font
add_custom_command(TARGET MkManager POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/pretendard/Pretendard-Regular.ttf
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/pretendard/Pretendard-SemiBold.ttf $<TARGET_FILE_DIR:MkManager>)
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/pretendard/Pretendard-Regular.ttf
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/pretendard/Pretendard-SemiBold.ttf DESTINATION .)
# Engine installer the [Engines] tab runs (beside the exe in the build too, so build\<os>\bin works the same)
add_custom_command(TARGET MkManager POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_CURRENT_SOURCE_DIR}/scripts/install.ps1 $<TARGET_FILE_DIR:MkManager>)
install(FILES scripts/install.ps1 DESTINATION .)
# Language files, read from beside the executable. Korean is in the program too: a Manager up to 0.11 updates this one with a
# list of files that has no strings folder
mkkit_app_strings(MkManager strings)
mkkit_embed_file(MkManager strings/ko.txt kKoreanText)
mkkit_embed_file(MkManager ${MKKIT_DIR}/strings/ko.txt kKoreanKitText)
if(UNIX AND NOT APPLE)
    add_custom_command(TARGET MkManager POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/res/MkManager.png $<TARGET_FILE_DIR:MkManager>)
    install(FILES res/MkManager.png DESTINATION .) # Icon= of the .desktop entry (install.ps1 shortcuts)
endif()

if(WIN32)
    target_sources(MkManager PRIVATE res/MkManager.rc) # app icon (engine docs/TOOL_DESIGN.md section 5)
    # rc.exe reports no dependencies: without this a regenerated icon never reaches the exe
    set_source_files_properties(res/MkManager.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/MkManager.ico")
endif()

# Licenses of everything linked or bundled (tools/gen_notices.ps1 writes the file): beside the program, so every package has it
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt ${CMAKE_BINARY_DIR}/bin/THIRD_PARTY_NOTICES.txt COPYONLY)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt DESTINATION .)
find_program(MK_POWERSHELL NAMES pwsh powershell)
if(MK_POWERSHELL) # fails when a dependency has no license entry or the file is out of date
    add_test(NAME mkmanager_notices COMMAND ${MK_POWERSHELL} -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_notices.ps1 -Check)
else()
    message(STATUS "No PowerShell: the mkmanager_notices test is left out")
endif()
