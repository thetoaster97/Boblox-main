cmake_minimum_required(VERSION 3.16)
project(rbxclient CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(EMSCRIPTEN)
    set(CMAKE_EXECUTABLE_SUFFIX ".html")
    add_compile_definitions(__EMSCRIPTEN__)
    add_compile_options("-sUSE_SDL=3" "-sUSE_ZLIB=1" "-sUSE_PTHREADS=0")
    add_link_options(
        "-sUSE_SDL=3"
        "-sUSE_ZLIB=1"
        "-sFULL_ES3=1"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-lwebsocket.js"
        "-sASYNCIFY=1"
        "-sALLOW_MEMORY_GROWTH=1"
        "-sFORCE_FILESYSTEM=1"
        "-sSTACK_SIZE=8388608"
        "-sASYNCIFY_STACK_SIZE=4194304"
        "-sINITIAL_MEMORY=268435456"
        "-sERROR_ON_UNDEFINED_SYMBOLS=0"
    )
    # Create dummy/port targets so find_package(CURL/SDL3/OpenGL/ZLIB) succeed cleanly
    if(NOT TARGET CURL::libcurl)
        add_library(CURL::libcurl INTERFACE IMPORTED)
    endif()
    set_target_properties(CURL::libcurl PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/wasm/curl")
    add_library(SDL3::SDL3 INTERFACE IMPORTED)
    add_library(OpenGL::GL INTERFACE IMPORTED)
    add_library(ZLIB::ZLIB INTERFACE IMPORTED)
    set(SDL3_FOUND TRUE)
    set(OPENGL_FOUND TRUE)
    set(ZLIB_FOUND TRUE)
endif()

if(NOT TARGET challenge_core)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../rbx_runtime" rbx_runtime)
endif()

find_library(ZSTD_LIBRARY zstd REQUIRED)
find_path(ZSTD_INCLUDE_DIR zstd.h REQUIRED)

if(NOT TARGET draco::draco)
    set(DRACO_JS_GLUE OFF CACHE BOOL "" FORCE)
    set(DRACO_TESTS OFF CACHE BOOL "" FORCE)
    set(DRACO_TRANSCODER_SUPPORTED OFF CACHE BOOL "" FORCE)
    set(DRACO_BUILD_EXECUTABLES OFF CACHE BOOL "" FORCE)
    set(DRACO_INSTALL OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../third_party/draco"
                     "${CMAKE_BINARY_DIR}/draco")
endif()

if(NOT EMSCRIPTEN)
    find_package(CURL REQUIRED)
endif()
find_package(OpenSSL REQUIRED)

add_library(rbx_solve STATIC
    src/solve/blob.cpp
    src/solve/standardize.cpp
    src/solve/solve.cpp
    src/solve/repl_core.cpp
    src/solve/repl_pv.cpp
    src/solve/repl_attributes.cpp
    src/solve/repl_snapshot.cpp
    src/solve/repl_stream.cpp
    src/solve/client_events.cpp
    src/solve/joindata.cpp
    src/engine/live_runtime.cpp
    src/engine/core_ui.cpp
    src/exec/exec.cpp
    src/send/bridge.cpp
    src/send/entity_batch.cpp
)
target_include_directories(rbx_solve PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${ZSTD_INCLUDE_DIR}"
)
target_link_libraries(rbx_solve PUBLIC
    challenge_core
    "${ZSTD_LIBRARY}"
    CURL::libcurl
    OpenSSL::Crypto
)
target_compile_options(rbx_solve PRIVATE -O2)

if(NOT EMSCRIPTEN)
    add_executable(regress9b tests/regress_main.cpp)
    target_link_libraries(regress9b PRIVATE rbx_solve)
    target_compile_options(regress9b PRIVATE -O2)
endif()

# --- join: HTTPS game join (transport-independent) ---------------------------
find_path(NLOHMANN_JSON_INCLUDE_DIR nlohmann/json.hpp REQUIRED)

add_library(rbx_join STATIC
    src/join/join.cpp
    src/join/target.cpp
)
target_include_directories(rbx_join PUBLIC
    "${NLOHMANN_JSON_INCLUDE_DIR}"
)
target_link_libraries(rbx_join PUBLIC
    rbx_solve
    CURL::libcurl
)
target_compile_options(rbx_join PRIVATE -O2)

# --- transport: RakNet (RUPP + handshake + session crypto) -------------------
option(RBX_RAKNET "build the RakNet transport into roblox" ON)
if(RBX_RAKNET)
    add_library(rbx_raknet STATIC
        src/raknet/raknet.cpp
        src/raknet/protocol.cpp
        src/raknet/rx_stream.cpp
        src/raknet/input.cpp
        src/raknet/ack83.cpp
        src/raknet/session_crypto.cpp
        src/raknet/join_msg.cpp
        src/raknet/join_flow.cpp
        src/raknet/challenge.cpp
        src/raknet/send.cpp
    )
    target_include_directories(rbx_raknet PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${NLOHMANN_JSON_INCLUDE_DIR}"
    )
    target_link_libraries(rbx_raknet PUBLIC rbx_solve OpenSSL::Crypto)
    target_compile_options(rbx_raknet PRIVATE -O2)

    if(NOT EMSCRIPTEN)
        add_executable(join_msg_test tests/join_msg_test.cpp)
        target_link_libraries(join_msg_test PRIVATE rbx_raknet)
        target_compile_options(join_msg_test PRIVATE -O2)
        add_test(NAME join_msg_raknet COMMAND join_msg_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/..")

        add_executable(rx_stream_test tests/rx_stream_test.cpp)
        target_link_libraries(rx_stream_test PRIVATE rbx_raknet)
        target_compile_options(rx_stream_test PRIVATE -O2)
        add_test(NAME raknet_rx_stream COMMAND rx_stream_test)

        add_executable(raknet_protocol_test tests/raknet_protocol_test.cpp)
        target_link_libraries(raknet_protocol_test PRIVATE rbx_raknet)
        target_compile_options(raknet_protocol_test PRIVATE -O2)
        add_test(NAME raknet_protocol COMMAND raknet_protocol_test)
    endif()
endif()

# --- local physics + camera ------------------------------------------------
add_library(rbx_physics STATIC
    src/physics/physics.cpp
)
target_include_directories(rbx_physics PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../rbx_runtime/src"
)
target_link_libraries(rbx_physics PUBLIC Jolt::Jolt challenge_core)
target_compile_options(rbx_physics PRIVATE -O2 -fno-rtti)

add_library(rbx_camera STATIC
    src/camera/camera_controller.cpp
)
target_include_directories(rbx_camera PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../rbx_runtime/src"
)
target_link_libraries(rbx_camera PUBLIC rbx_physics challenge_core)
target_compile_options(rbx_camera PRIVATE -O2)

add_library(rbx_local_player STATIC
    src/engine/local_player.cpp
)
target_include_directories(rbx_local_player PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../rbx_runtime/src"
)
target_link_libraries(rbx_local_player PUBLIC rbx_physics rbx_camera challenge_core)
target_compile_options(rbx_local_player PRIVATE -O2)

# --- viewer & audio ----------------------------------------------------------
option(RBX_VIEWER "build the SDL3 headful viewer when SDL3 is present" ON)
if(NOT EMSCRIPTEN)
    find_package(SDL3 QUIET)
    find_package(OpenGL QUIET)
    find_package(ZLIB QUIET)
endif()

if(SDL3_FOUND AND NOT EMSCRIPTEN)
    add_library(rbx_audio STATIC
        src/audio/audio.cpp
        src/audio/audio_assets.cpp
        "${CMAKE_SOURCE_DIR}/third_party/stb/stb_vorbis.c"
    )
    target_link_libraries(rbx_audio PUBLIC SDL3::SDL3 CURL::libcurl)
    target_include_directories(rbx_audio PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/../rbx_runtime/src"
    )
    target_include_directories(rbx_audio PRIVATE
        "${CMAKE_SOURCE_DIR}/third_party/stb"
        "${CMAKE_SOURCE_DIR}/third_party/minimp3"
    )
    set_source_files_properties("${CMAKE_SOURCE_DIR}/third_party/stb/stb_vorbis.c"
        PROPERTIES COMPILE_OPTIONS "-O2")
else()
    add_library(rbx_audio STATIC src/audio/audio_stub.cpp
        src/audio/audio_assets.cpp)
    target_include_directories(rbx_audio PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
endif()

set(RBX_VIEW_HEADFUL OFF)
if(RBX_VIEWER AND SDL3_FOUND AND OPENGL_FOUND AND ZLIB_FOUND)
    set(RBX_VIEW_HEADFUL ON)
endif()

if(RBX_VIEW_HEADFUL)
    add_library(rbx_view STATIC
        src/view/view_collect.cpp
        src/view/mesh_asset.cpp
        src/view/view_session.cpp
        src/view/view_sdl.cpp
        src/view/gui_renderer.cpp
        "${CMAKE_SOURCE_DIR}/third_party/nanovg/src/nanovg.c"
    )
    target_link_libraries(rbx_view PUBLIC SDL3::SDL3 OpenGL::GL ZLIB::ZLIB
                                           CURL::libcurl draco::draco)
    target_include_directories(rbx_view PRIVATE
        "${CMAKE_SOURCE_DIR}/third_party/nanovg/src"
        "${CMAKE_SOURCE_DIR}/third_party/stb"
    )
    set_source_files_properties("${CMAKE_SOURCE_DIR}/third_party/nanovg/src/nanovg.c"
        PROPERTIES COMPILE_OPTIONS "-O2")
    if(NOT EMSCRIPTEN)
        add_executable(mesh_preview tools/mesh_preview.cpp)
        target_link_libraries(mesh_preview PRIVATE rbx_view)
    endif()
else()
    add_library(rbx_view STATIC
        src/view/view_collect.cpp
        src/view/mesh_asset.cpp
        src/view/view_session.cpp
        src/view/view_stub.cpp
    )
endif()

target_include_directories(rbx_view PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../rbx_runtime/src"
)
target_link_libraries(rbx_view PUBLIC
    rbx_solve
    challenge_core
    draco::draco
)
if(ZLIB_FOUND)
    target_link_libraries(rbx_view PUBLIC ZLIB::ZLIB)
endif()

# --- transport: RbxTransport (QUIC via ngtcp2) -------------------------------
option(RBX_TRANSPORT "build the archived RbxTransport/QUIC stack" OFF)

# --- the client: one binary, transport chosen at run time --------------------
if(NOT RBX_RAKNET AND NOT RBX_TRANSPORT)
    message(FATAL_ERROR "no transport selected: enable RBX_RAKNET and/or RBX_TRANSPORT")
endif()

add_executable(roblox apps/roblox_main.cpp)
target_compile_options(roblox PRIVATE -O2)
target_link_libraries(roblox PRIVATE rbx_join rbx_view rbx_audio rbx_local_player
                                      rbx_physics rbx_camera)
if(RBX_RAKNET)
    target_sources(roblox PRIVATE apps/raknet_main.cpp)
    target_link_libraries(roblox PRIVATE rbx_raknet)
    target_compile_definitions(roblox PRIVATE RBX_HAVE_RAKNET=1)
endif()
if(RBX_TRANSPORT)
    target_sources(roblox PRIVATE apps/play_main.cpp)
    target_link_libraries(roblox PRIVATE rbx_session)
    target_compile_definitions(roblox PRIVATE RBX_HAVE_TRANSPORT=1)
endif()
