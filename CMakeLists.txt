cmake_minimum_required(VERSION 3.20)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" OSU_PLAYER_VERSION)
string(STRIP "${OSU_PLAYER_VERSION}" OSU_PLAYER_VERSION)
project(osu_music_player VERSION ${OSU_PLAYER_VERSION} LANGUAGES CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

option(OSU_PLAYER_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(osu_player_set_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
            -Wshadow
        )
    endif()
endfunction()

function(osu_player_enable_sanitizers target)
    if(OSU_PLAYER_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil libswresample)
pkg_check_modules(JSON_C REQUIRED IMPORTED_TARGET json-c)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(NCURSESW REQUIRED IMPORTED_TARGET ncursesw)
pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl>=7.85)
pkg_check_modules(CRYPTO REQUIRED IMPORTED_TARGET libcrypto)
find_package(Threads REQUIRED)

add_library(osu_player_core
    src/library.cpp
    src/library_loader.cpp
    src/storage_path.cpp
    src/track.cpp
    src/player_controller.cpp
    src/playback_events.cpp
    src/discord_presence.cpp
    src/lastfm_client.cpp
    src/lastfm_queue.cpp
    src/lastfm_presence.cpp
    src/library_view.cpp
    src/terminal_text.cpp
    src/library_refresh.cpp
    src/settings.cpp
    src/collections.cpp
    src/collections_file.cpp
    src/collections_model.cpp
    src/browser_overlay.cpp
    src/overlay_config.cpp
)

target_include_directories(osu_player_core PUBLIC include)
target_compile_definitions(osu_player_core PUBLIC OSU_PLAYER_VERSION="${PROJECT_VERSION}")
target_link_libraries(osu_player_core PRIVATE PkgConfig::JSON_C PkgConfig::CURL PkgConfig::CRYPTO Threads::Threads)
osu_player_set_warnings(osu_player_core)
osu_player_enable_sanitizers(osu_player_core)

add_library(osu_player_audio
    src/audio_player.cpp
    src/audio_probe.cpp
)
target_include_directories(osu_player_audio PUBLIC include)
target_link_libraries(osu_player_audio PRIVATE PkgConfig::FFMPEG PkgConfig::SDL2)
osu_player_set_warnings(osu_player_audio)
osu_player_enable_sanitizers(osu_player_audio)

add_executable(osu-player src/main.cpp src/play_command.cpp src/tui_command.cpp src/tui_panels.cpp)

target_link_libraries(osu-player PRIVATE osu_player_core osu_player_audio PkgConfig::NCURSESW PkgConfig::FFMPEG)
osu_player_set_warnings(osu-player)
osu_player_enable_sanitizers(osu-player)

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(storage-path-tests tests/storage_path_test.cpp)
    target_link_libraries(storage-path-tests PRIVATE osu_player_core)
    osu_player_set_warnings(storage-path-tests)
    osu_player_enable_sanitizers(storage-path-tests)
    add_test(NAME storage-path COMMAND storage-path-tests)

    add_executable(library-tests tests/library_test.cpp)
    target_link_libraries(library-tests PRIVATE osu_player_core)
    osu_player_set_warnings(library-tests)
    osu_player_enable_sanitizers(library-tests)
    add_test(NAME library COMMAND library-tests)

    add_executable(collections-tests tests/collections_test.cpp)
    target_link_libraries(collections-tests PRIVATE osu_player_core)
    osu_player_set_warnings(collections-tests)
    osu_player_enable_sanitizers(collections-tests)
    add_test(NAME collections COMMAND collections-tests)

    add_executable(browser-overlay-tests tests/browser_overlay_test.cpp)
    target_link_libraries(browser-overlay-tests PRIVATE osu_player_core)
    osu_player_set_warnings(browser-overlay-tests)
    osu_player_enable_sanitizers(browser-overlay-tests)
    add_test(NAME browser-overlay COMMAND browser-overlay-tests)

    add_executable(player-controller-tests tests/player_controller_test.cpp)
    target_link_libraries(player-controller-tests PRIVATE osu_player_core)
    osu_player_set_warnings(player-controller-tests)
    osu_player_enable_sanitizers(player-controller-tests)
    add_test(NAME player-controller COMMAND player-controller-tests)

    add_executable(playback-events-tests tests/playback_events_test.cpp)
    target_link_libraries(playback-events-tests PRIVATE osu_player_core)
    osu_player_set_warnings(playback-events-tests)
    osu_player_enable_sanitizers(playback-events-tests)
    add_test(NAME playback-events COMMAND playback-events-tests)

    add_executable(discord-presence-tests tests/discord_presence_test.cpp)
    target_link_libraries(discord-presence-tests PRIVATE osu_player_core PkgConfig::JSON_C)
    osu_player_set_warnings(discord-presence-tests)
    osu_player_enable_sanitizers(discord-presence-tests)
    add_test(NAME discord-presence COMMAND discord-presence-tests)

    add_executable(lastfm-tests tests/lastfm_test.cpp)
    target_link_libraries(lastfm-tests PRIVATE osu_player_core)
    osu_player_set_warnings(lastfm-tests)
    osu_player_enable_sanitizers(lastfm-tests)
    add_test(NAME lastfm COMMAND lastfm-tests)

    add_executable(lastfm-scrobble-tests tests/lastfm_scrobble_test.cpp)
    target_link_libraries(lastfm-scrobble-tests PRIVATE osu_player_core)
    osu_player_set_warnings(lastfm-scrobble-tests)
    osu_player_enable_sanitizers(lastfm-scrobble-tests)
    add_test(NAME lastfm-scrobble COMMAND lastfm-scrobble-tests)
    add_test(NAME discord-ipc COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/discord_integration.py
        --test-binary $<TARGET_FILE:discord-presence-tests> --player-binary $<TARGET_FILE:osu-player>)

    add_executable(tui-model-tests tests/tui_model_test.cpp src/tui_panels.cpp)
    target_link_libraries(tui-model-tests PRIVATE osu_player_core PkgConfig::NCURSESW)
    osu_player_set_warnings(tui-model-tests)
    osu_player_enable_sanitizers(tui-model-tests)
    add_test(NAME tui-model COMMAND tui-model-tests)
    add_test(NAME tui COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/tui_integration.py --player-binary $<TARGET_FILE:osu-player>)
    add_test(NAME collections-ui COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/collections_integration.py --player-binary $<TARGET_FILE:osu-player>)
    add_test(NAME duplicates-ui COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/duplicates_integration.py --player-binary $<TARGET_FILE:osu-player>)
    add_test(NAME overlay COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/overlay_integration.py --player-binary $<TARGET_FILE:osu-player>)
    set_tests_properties(overlay browser-overlay PROPERTIES RESOURCE_LOCK obs_overlay_port)
    add_test(NAME refresh COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/refresh_integration.py --player-binary $<TARGET_FILE:osu-player>)

    add_executable(audio-player-tests tests/audio_player_test.cpp)
    target_link_libraries(audio-player-tests PRIVATE osu_player_audio Threads::Threads)
    osu_player_set_warnings(audio-player-tests)
    osu_player_enable_sanitizers(audio-player-tests)
    add_test(NAME audio COMMAND Python3::Interpreter
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/audio_integration.py
        --test-binary $<TARGET_FILE:audio-player-tests>
        --player-binary $<TARGET_FILE:osu-player>)
    add_test(NAME indexer-verification COMMAND Python3::Interpreter
        -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests -p "test_*.py")
endif()
