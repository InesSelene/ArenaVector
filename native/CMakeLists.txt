# Arena Vector nativo: motor propio en C++20 para Android de gama baja (armeabi-v7a y arm64-v8a) + PC para pruebas.
cmake_minimum_required(VERSION 3.22)
project(arenavector LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(ARENA_BUILD_TESTS "Compilar las pruebas (ctest)" ON)

# --- Dependencias de terceros (versiones fijadas) ---
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
FetchContent_Declare(cgltf GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git GIT_TAG v1.15 GIT_SHALLOW TRUE)
FetchContent_Declare(nlohmann_json GIT_REPOSITORY https://github.com/nlohmann/json.git GIT_TAG v3.11.3 GIT_SHALLOW TRUE)
# stb no tiene etiquetas: se fija el commit.
FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG 21866938dc8288aec83f31bb02e655a0d3847cd7)
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(cgltf nlohmann_json)
FetchContent_MakeAvailable(stb) # stb_easy_font.h (texto del HUD) en todas las plataformas; stb_image_write (captura PNG) solo en PC

# --- Herramienta de fuentes (solo escritorio, no se compila por defecto): cmake --build build-native --target fontbake
if(NOT ANDROID)
  add_executable(fontbake EXCLUDE_FROM_ALL ../tools/fontbake/fontbake.cpp)
  target_include_directories(fontbake SYSTEM PRIVATE ${stb_SOURCE_DIR})
endif()

# --- Opciones de compilación: pequeño y rápido en móvil ---
add_compile_options(-Wall -Wextra -Wno-unused-parameter -ffunction-sections -fdata-sections)
if(ANDROID)
  add_compile_options($<$<CONFIG:Release>:-Os> $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
  # max-page-size=16384: compatible con dispositivos de páginas de 16 KB
  add_link_options(-Wl,--gc-sections -Wl,--strip-all -Wl,--exclude-libs,ALL -Wl,-z,max-page-size=16384)
else()
  add_compile_options($<$<CONFIG:Release>:-O2>)
  add_link_options(-Wl,--gc-sections)
endif()

# --- Núcleo (sin OpenGL): matemáticas, carga glTF/JSON, colisión, controlador ---
add_library(arena_core STATIC
  engine/assets.cpp
  engine/gltf_loader.cpp
  engine/model.cpp
  engine/data.cpp
  engine/mapkit.cpp
  engine/lightdata.cpp
  engine/weapon.cpp
  engine/audio.cpp
  engine/diag.cpp
  engine/collision.cpp
  engine/controller.cpp)
target_include_directories(arena_core PUBLIC engine ${cgltf_SOURCE_DIR})
target_include_directories(arena_core SYSTEM PRIVATE third_party/minimp3)  # minimp3 (CC0): decodificador de MP3 de una cabecera
target_link_libraries(arena_core PUBLIC nlohmann_json::nlohmann_json)
if(ANDROID)
  target_compile_definitions(arena_core PUBLIC ARENA_ANDROID=1)
  target_link_libraries(arena_core PUBLIC log)
endif()

# --- Red Wi-Fi (sockets POSIX, protocolo de plugins/lan): sin OpenGL ni SDL ---
add_library(arena_net STATIC net/lan.cpp net/inet.cpp)
target_include_directories(arena_net PUBLIC net)
target_link_libraries(arena_net PUBLIC nlohmann_json::nlohmann_json)

# --- Render (GLES 3.0 / GL 3.3 core) ---
add_library(arena_render STATIC engine/renderer.cpp engine/ui.cpp engine/gpu.cpp)
target_link_libraries(arena_render PUBLIC arena_core)
target_include_directories(arena_render SYSTEM PRIVATE ${stb_SOURCE_DIR}) # stb_image (texturas PNG y cielo)
if(NOT ANDROID)
  find_package(OpenGL REQUIRED)
  find_package(SDL2 REQUIRED)
  target_link_libraries(arena_render PUBLIC OpenGL::GL SDL2::SDL2) # SDL2: cabecera SDL_opengl.h
endif()
if(ANDROID)
  target_compile_definitions(arena_render PUBLIC ARENA_ANDROID=1)
  target_link_libraries(arena_render PUBLIC GLESv3 EGL)
endif()

# --- Juego (independiente de la plataforma) ---
add_library(arena_game STATIC game/game.cpp game/game_bots.cpp game/game_grenade.cpp game/game_sound.cpp game/soldier_rig.cpp game/settings.cpp game/menu.cpp game/menu_custom.cpp game/game_net.cpp game/game_match.cpp game/menu_net.cpp game/attachments.cpp game/loadout.cpp game/nav.cpp game/viewmodel.cpp game/fx.cpp game/hud.cpp game/touch_layout.cpp game/touch_input.cpp game/menu_touch.cpp game/ambience.cpp game/weather.cpp)
target_include_directories(arena_game PUBLIC game)
target_include_directories(arena_game SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_link_libraries(arena_game PUBLIC arena_render arena_net)

if(ANDROID)
  # NativeActivity: libarenavector.so (lib_name del manifiesto)
  add_library(arenavector SHARED platform/android/main.cpp platform/android/audio_device.cpp)
  target_include_directories(arenavector PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
  # android_native_app_glue se compila dentro de la biblioteca
  target_sources(arenavector PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
  target_link_libraries(arenavector PRIVATE arena_game android log OpenSLES dl)
  # Asegura que ANativeActivity_onCreate (android_native_app_glue.c) llegue a la biblioteca final
  set_target_properties(arenavector PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")
else()
  find_package(SDL2 REQUIRED)
  add_executable(arena_pc platform/pc/main.cpp platform/pc/audio_device.cpp)
  target_include_directories(arena_pc PRIVATE ${stb_SOURCE_DIR})
  target_compile_definitions(arena_pc PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
  target_link_libraries(arena_pc PRIVATE arena_game SDL2::SDL2)
  # Horneado de la luz de los mapas (solo PC): arena_bake kepler foundry glacier garden zenith
  find_package(Threads REQUIRED)
  add_executable(arena_bake bake/bake.cpp)
  target_include_directories(arena_bake SYSTEM PRIVATE ${stb_SOURCE_DIR})
  target_compile_definitions(arena_bake PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
  target_link_libraries(arena_bake PRIVATE arena_core Threads::Threads)
  if(ARENA_BUILD_TESTS)
    enable_testing()
    add_executable(arena_tests tests/test_data.cpp)
    target_compile_definitions(arena_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_tests PRIVATE arena_core)
    add_test(NAME datos_y_colision COMMAND arena_tests)
    add_executable(arena_weapon_tests tests/test_weapons.cpp)
    target_compile_definitions(arena_weapon_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_weapon_tests PRIVATE arena_game)
    add_test(NAME armas_y_disparo COMMAND arena_weapon_tests)
    add_executable(arena_bot_tests tests/test_bots.cpp)
    target_compile_definitions(arena_bot_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_bot_tests PRIVATE arena_game)
    add_test(NAME bots_y_reglas COMMAND arena_bot_tests)
    add_executable(arena_mobility_tests tests/test_bot_mobility.cpp)
    target_compile_definitions(arena_mobility_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_mobility_tests PRIVATE arena_game)
    add_test(NAME bots_movilidad COMMAND arena_mobility_tests)
    add_executable(arena_model_tests tests/test_models.cpp)
    target_compile_definitions(arena_model_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_model_tests PRIVATE arena_game)
    add_test(NAME modelos_glb COMMAND arena_model_tests)
    add_executable(arena_custom_tests tests/test_custom.cpp)
    target_compile_definitions(arena_custom_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_custom_tests PRIVATE arena_game)
    add_test(NAME personalizacion_armero COMMAND arena_custom_tests)
    add_executable(arena_audio_tests tests/test_audio.cpp)
    target_compile_definitions(arena_audio_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_audio_tests PRIVATE arena_game)
    add_test(NAME audio COMMAND arena_audio_tests)
    add_executable(arena_net_tests tests/test_net.cpp)
    target_compile_definitions(arena_net_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_net_tests PRIVATE arena_game)
    add_test(NAME red_lan COMMAND arena_net_tests)
    add_executable(arena_netfuzz_tests tests/test_netfuzz.cpp)
    target_compile_definitions(arena_netfuzz_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_netfuzz_tests PRIVATE arena_game)
    foreach(P anfitrion cliente baliza)
      add_test(NAME red_basura_${P} COMMAND arena_netfuzz_tests ${P})
    endforeach()
    add_executable(arena_light_tests tests/test_light.cpp)
    target_compile_definitions(arena_light_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_light_tests PRIVATE arena_core)
    add_test(NAME luz_horneada COMMAND arena_light_tests)
    add_executable(arena_gpu_tests tests/test_gpu.cpp)
    target_link_libraries(arena_gpu_tests PRIVATE arena_render)
    add_test(NAME compatibilidad_gpu COMMAND arena_gpu_tests)
    add_executable(arena_team_tests tests/test_teams.cpp)
    target_compile_definitions(arena_team_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_team_tests PRIVATE arena_game)
    add_test(NAME equipos_reglas COMMAND arena_team_tests reglas)
    add_test(NAME equipos_red COMMAND arena_team_tests red)
    foreach(M kepler foundry glacier garden zenith)
      add_test(NAME equipos_partida_${M} COMMAND arena_team_tests sim ${M})
    endforeach()
    add_executable(arena_netfeel_tests tests/test_netfeel.cpp)
    target_compile_definitions(arena_netfeel_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_netfeel_tests PRIVATE arena_game)
    foreach(P suave perdida juego reglas)
      add_test(NAME red_calidad_${P} COMMAND arena_netfeel_tests ${P})
    endforeach()
    add_executable(arena_touch_tests tests/test_touch.cpp)
    target_compile_definitions(arena_touch_tests PRIVATE ARENA_DATA_DIR="${CMAKE_SOURCE_DIR}/../data")
    target_link_libraries(arena_touch_tests PRIVATE arena_game)
    add_test(NAME controles_tactiles COMMAND arena_touch_tests)
    add_executable(arena_inet_tests tests/test_inet.cpp)
    target_link_libraries(arena_inet_tests PRIVATE arena_net pthread)
    add_test(NAME red_internet COMMAND arena_inet_tests)
  endif()
endif()
