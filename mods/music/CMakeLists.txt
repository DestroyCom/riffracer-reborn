cmake_minimum_required(VERSION 3.16)
project(riffracer_reborn_music C CXX)

# 32-bit Windows DLL, loaded by Game.exe as xinput1_3.dll.
# From Linux: cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake && cmake --build build

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(MOD_VERSION "dev" CACHE STRING "Version written to the log file")

add_library(minhook STATIC
  third_party/minhook/src/buffer.c
  third_party/minhook/src/hook.c
  third_party/minhook/src/trampoline.c
  third_party/minhook/src/hde/hde32.c
)
target_include_directories(minhook PUBLIC third_party/minhook/include)

add_library(xinput1_3 SHARED
  src/dllmain.cpp
  src/common.cpp
  src/http.cpp
  src/json.cpp
  src/names.cpp
  src/parse_octane.cpp
  src/parse_query.cpp
  src/network_config.cpp
  src/parse_store.cpp
  src/track_hash.cpp
  src/audio_info.cpp
  src/resample.cpp
  src/jellyfin.cpp
  src/server_source.cpp
  src/youtube_data.cpp
  src/youtube_tools.cpp
  src/youtube_source.cpp
  src/process.cpp
  src/vfs.cpp
  src/http_server.cpp
  src/relay.cpp
  src/web.cpp
  src/web_page.cpp
  src/hooks.cpp
  src/xinput.cpp
  src/xinput1_3.def
)
set_target_properties(xinput1_3 PROPERTIES PREFIX "" OUTPUT_NAME "xinput1_3")
target_compile_definitions(xinput1_3 PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
  _WIN32_WINNT=0x0601 MOD_VERSION="${MOD_VERSION}")
target_link_libraries(xinput1_3 PRIVATE minhook winhttp ws2_32 shell32 ole32 user32 bcrypt)

if(MINGW)
  target_compile_options(xinput1_3 PRIVATE -Wall -Wextra -O2)
  # Single self-contained DLL: no MinGW runtime DLL to ship.
  target_link_options(xinput1_3 PRIVATE -static -static-libgcc -static-libstdc++ -s)
endif()
