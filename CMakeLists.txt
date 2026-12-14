cmake_minimum_required(VERSION 3.20)
project(DungeonCards LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/utf-8 /W4 /MP)   # исходники в UTF-8 (кириллица в строках), параллельная компиляция
else()
  add_compile_options(-Wall -Wextra)
endif()

option(DC_BUILD_GAME "Собрать графическую игру (нужен raylib)" ON)
option(DC_BUILD_TOOLS "Собрать тесты и симулятор баланса" ON)

# --- ядро игры: чистая логика без графики -----------------------------------
add_library(dc_core STATIC
  src/core/Assets.cpp
  src/core/Boss.cpp
  src/core/Meta.cpp
  src/core/Profile.cpp
  src/core/Card.cpp
  src/core/Dungeon.cpp
  src/core/Party.cpp
  src/core/Combat.cpp
  src/core/Run.cpp)
target_include_directories(dc_core PUBLIC src)

# --- графическая игра (raylib) ----------------------------------------------
if(DC_BUILD_GAME)
  find_package(raylib 5.0 QUIET CONFIG)
  if(NOT raylib_FOUND)
    find_package(raylib 5.0 QUIET)
  endif()

  if(raylib_FOUND)
    message(STATUS "DungeonCards: using installed raylib ${raylib_VERSION}")
  else()
    message(STATUS "DungeonCards: installed raylib not found, fetching raylib 5.5")
    include(FetchContent)
    # raylib 5.5 объявляет cmake_minimum_required(VERSION 3.5), а CMake 4 ругается
    # на такие устаревшие требования. Гасим предупреждение только у стороннего кода.
    set(CMAKE_WARN_DEPRECATED OFF CACHE BOOL "" FORCE)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
      GIT_REPOSITORY https://github.com/raysan5/raylib.git
      GIT_TAG 5.5
      GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(raylib)
  endif()

  if(TARGET raylib)
    set(DC_RAYLIB_TARGET raylib)
  elseif(TARGET raylib::raylib)
    set(DC_RAYLIB_TARGET raylib::raylib)
  else()
    message(FATAL_ERROR "raylib was not found and could not be fetched")
  endif()

  # Игровой слой разбит по фичам: screens/ — экраны, ui/ — общая тема и виджеты,
  # dev/ — отладочная панель. source_group сохраняет эту структуру в Visual Studio.
  set(DC_GAME_SOURCES
    src/game/Game.cpp
    src/game/Display.cpp
    src/game/ui/Theme.cpp
    src/game/ui/Widgets.cpp
    src/game/ui/DragDrop.cpp
    src/game/screens/Menu.cpp
    src/game/screens/Meta.cpp
    src/game/screens/HeroSelect.cpp
    src/game/screens/Build.cpp
    src/game/screens/Run.cpp
    src/game/screens/Combat.cpp
    src/game/screens/Inventory.cpp
    src/game/screens/Forge.cpp
    src/game/screens/Shop.cpp
    src/game/screens/Rest.cpp
    src/game/screens/Events.cpp
    src/game/screens/BossReward.cpp
    src/game/dev/DevPanel.cpp)

  add_executable(DungeonCards WIN32 src/main.cpp ${DC_GAME_SOURCES})
  source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/src PREFIX "src" FILES src/main.cpp ${DC_GAME_SOURCES})
  target_link_libraries(DungeonCards PRIVATE dc_core ${DC_RAYLIB_TARGET})
  # На MSVC WIN32-подсистема ищет WinMain; у нас обычный main(), поэтому явно
  # указываем точку входа CRT. Так у игры нет отдельного окна консоли, которое
  # попадало в Alt+Tab и мешало переключиться на другое приложение.
  if(MSVC)
    target_link_options(DungeonCards PRIVATE /ENTRY:mainCRTStartup)
  endif()

  # assets/ рядом с exe (там можно положить font.ttf с кириллицей)
  add_custom_command(TARGET DungeonCards POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:DungeonCards>/assets)
endif()

# --- тесты и симулятор -------------------------------------------------------
if(DC_BUILD_TOOLS)
  enable_testing()
  add_executable(core_tests tests/core_tests.cpp)
  target_link_libraries(core_tests PRIVATE dc_core)
  add_test(NAME core_tests COMMAND core_tests)

  add_executable(list_assets tools/list_assets.cpp)
  target_link_libraries(list_assets PRIVATE dc_core)

  add_executable(balance_sim tools/sim.cpp)
  target_link_libraries(balance_sim PRIVATE dc_core)
endif()
