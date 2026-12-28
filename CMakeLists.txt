cmake_minimum_required(VERSION 3.21)
project(jill-recomp LANGUAGES C CXX)

option(JILL_BUILD_SDL "Build the SDL2 application" ON)
option(JILL_BUILD_TESTS "Build host-side tests" ON)
option(JILL_FETCH_SDL "Download SDL2 when no system package is found" ON)
option(JILL_SANITIZE "Build with address and undefined-behavior sanitizers" OFF)
set(JILL_VERSION "" CACHE STRING "Version reported by the executables")
set(JILL_SDL2_STUB_LIB "" CACHE FILEPATH "AArch64 SDL2 link-only stub (PortMaster)")
set(JILL_SDL2_HEADERS "" CACHE PATH "SDL2 headers for the PortMaster stub")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT JILL_VERSION)
    set(JILL_VERSION "dev") # only releases, which have a number, look for updates
endif()

if(JILL_SANITIZE)
    if(MSVC)
        add_compile_options(/fsanitize=address /Zi)
        add_link_options(/INCREMENTAL:NO /DEBUG)
    else()
        add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -g)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

find_package(Threads REQUIRED)

add_library(jill_core STATIC
    src/core/archive.cpp
    src/core/binary_reader.cpp
    src/core/data.cpp
    src/core/exe_image.cpp
    src/core/formats.cpp
    src/core/json.cpp
    src/core/release.cpp
    src/core/self_update.cpp
    src/core/sha256.cpp
    src/core/update_checker.cpp
)
target_link_libraries(jill_core PUBLIC Threads::Threads)
target_include_directories(jill_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(jill_core PUBLIC cxx_std_20)
target_compile_definitions(jill_core PUBLIC JILL_VERSION="${JILL_VERSION}")

add_library(jill_game STATIC
    src/engine/screen.cpp
    src/engine/smoother.cpp
    src/game/board.cpp
    src/game/episode.cpp
    src/game/launcher.cpp
    src/game/menus.cpp
    src/game/objects.cpp
    src/game/play.cpp
    src/game/player.cpp
    src/game/speaker_macro.cpp
)
target_link_libraries(jill_game PUBLIC jill_core)

add_library(jill_audio STATIC
    src/audio/cmf.cpp
    src/audio/mixer.cpp
    src/audio/speaker.cpp
    third_party/nuked-opl3/opl3.c
)
target_include_directories(jill_audio PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src" PRIVATE third_party/nuked-opl3)
target_compile_features(jill_audio PUBLIC cxx_std_20)

add_executable(jill-data tools/native/jill_data.cpp)
target_link_libraries(jill-data PRIVATE jill_core)

function(jill_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

jill_enable_warnings(jill_core)
jill_enable_warnings(jill_audio)
jill_enable_warnings(jill_game)
jill_enable_warnings(jill-data)
# The vendored emulator keeps its own warnings.
if(NOT MSVC)
    set_source_files_properties(third_party/nuked-opl3/opl3.c PROPERTIES COMPILE_OPTIONS "-w")
endif()

if(JILL_BUILD_SDL)
    if(JILL_SDL2_STUB_LIB)
        if(NOT JILL_SDL2_HEADERS)
            message(FATAL_ERROR "JILL_SDL2_HEADERS is required with JILL_SDL2_STUB_LIB")
        endif()
        add_library(jill_sdl2 SHARED IMPORTED GLOBAL)
        set_target_properties(jill_sdl2 PROPERTIES
            IMPORTED_LOCATION "${JILL_SDL2_STUB_LIB}"
            IMPORTED_SONAME "libSDL2-2.0.so.0"
            INTERFACE_INCLUDE_DIRECTORIES "${JILL_SDL2_HEADERS}"
        )
        set(JILL_SDL2_TARGET jill_sdl2)
    else()
        find_package(SDL2 CONFIG QUIET)
        if(TARGET SDL2::SDL2)
            set(JILL_SDL2_TARGET SDL2::SDL2)
        elseif(TARGET SDL2::SDL2-static)
            set(JILL_SDL2_TARGET SDL2::SDL2-static)
        elseif(JILL_FETCH_SDL)
            include(FetchContent)
            set(SDL_SHARED OFF CACHE BOOL "" FORCE)
            set(SDL_STATIC ON CACHE BOOL "" FORCE)
            set(SDL_TEST OFF CACHE BOOL "" FORCE)
            FetchContent_Declare(SDL2
                DOWNLOAD_EXTRACT_TIMESTAMP TRUE
                URL
                    https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz
                    https://www.libsdl.org/release/SDL2-2.32.10.tar.gz
                URL_HASH SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
            )
            FetchContent_MakeAvailable(SDL2)
            if(TARGET SDL2::SDL2-static)
                set(JILL_SDL2_TARGET SDL2::SDL2-static)
            else()
                set(JILL_SDL2_TARGET SDL2::SDL2)
            endif()
        else()
            message(FATAL_ERROR "SDL2 was not found and JILL_FETCH_SDL is OFF")
        endif()
    endif()

    add_executable(jill-recomp
        src/platform/application.cpp
        src/platform/http_get.cpp
        src/platform/main.cpp
        src/platform/process.cpp
        src/platform/sdl_host.cpp
    )
    target_link_libraries(jill-recomp PRIVATE jill_audio jill_game ${JILL_SDL2_TARGET} ${CMAKE_DL_LIBS})
    if(WIN32)
        target_link_libraries(jill-recomp PRIVATE winhttp)
    endif()
    if(TARGET SDL2::SDL2main)
        target_link_libraries(jill-recomp PRIVATE SDL2::SDL2main)
    endif()
    jill_enable_warnings(jill-recomp)
endif()

foreach(target jill-data jill-recomp)
    if(TARGET ${target})
        set_target_properties(${target} PROPERTIES
            SKIP_BUILD_RPATH TRUE
            BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH ""
        )
    endif()
endforeach()

include(GNUInstallDirs)
install(TARGETS jill-data RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(TARGET jill-recomp)
    install(TARGETS jill-recomp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
install(FILES README.md LICENSE THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(FILES licenses/SDL2.txt licenses/NUKED-OPL3-LICENSE.txt DESTINATION ${CMAKE_INSTALL_DOCDIR}/licenses)

if(JILL_BUILD_TESTS)
    enable_testing()

    function(jill_add_test name source)
        add_executable(jill-${name}-tests ${source})
        target_link_libraries(jill-${name}-tests PRIVATE jill_audio jill_game)
        jill_enable_warnings(jill-${name}-tests)
        add_test(NAME ${name} COMMAND jill-${name}-tests ${ARGN})
        # Tests that need the user's game files return 77 when there are none.
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77)
    endfunction()

    jill_add_test(sha256 tests/sha256_tests.cpp)
    jill_add_test(data tests/data_tests.cpp)
    jill_add_test(binary-reader tests/binary_reader_tests.cpp)
    jill_add_test(formats tests/formats_tests.cpp)
    jill_add_test(smoother tests/smoother_tests.cpp)
    jill_add_test(update tests/update_tests.cpp)
    jill_add_test(assets tests/asset_tests.cpp "${CMAKE_CURRENT_SOURCE_DIR}/data")
    jill_add_test(demos tests/demo_tests.cpp "${CMAKE_CURRENT_SOURCE_DIR}/data")
    jill_add_test(audio tests/audio_tests.cpp "${CMAKE_CURRENT_SOURCE_DIR}/data")
    jill_add_test(session tests/session_tests.cpp "${CMAKE_CURRENT_SOURCE_DIR}/data")
    jill_add_test(monkey tests/monkey_tests.cpp "${CMAKE_CURRENT_SOURCE_DIR}/data")

    find_package(Python3 3.10 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        add_test(NAME portmaster COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_portmaster.py")
    endif()

    if(TARGET jill-recomp)
        add_test(NAME sdl-smoke COMMAND jill-recomp --smoke-test --frames 2)
        add_executable(jill-sdl-host-tests tests/sdl_host_tests.cpp src/platform/sdl_host.cpp)
        target_link_libraries(jill-sdl-host-tests PRIVATE jill_audio jill_game ${JILL_SDL2_TARGET})
        jill_enable_warnings(jill-sdl-host-tests)
        add_test(NAME sdl-host COMMAND jill-sdl-host-tests)
        set_tests_properties(sdl-smoke sdl-host PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
    endif()
endif()
