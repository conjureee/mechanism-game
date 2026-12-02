cmake_minimum_required(VERSION 3.25)
project(Mechanizm VERSION 3.21 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(cmake/Dependencies.cmake)

# Flagi tylko dla naszych celów, zależności kompilują się po swojemu.
function(mechanizm_target_flags target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive-)
  endif()
endfunction()

# --- symulacja: bez SDL i OpenGL ---
add_library(mechanizm_sim STATIC
  src/sim/Materials.cpp
  src/sim/thermal/Thermal.cpp
  src/sim/mech/MeshConstraint.cpp
  src/sim/mech/PhysicsWorld.cpp
  src/sim/world/Simulation.cpp
  src/sim/world/Semiconductors.cpp
  src/sim/world/Magnetics.cpp
  src/sim/world/Analog.cpp
  src/sim/circuit/DenseLu.cpp
  src/sim/circuit/Circuit.cpp)
target_include_directories(mechanizm_sim PUBLIC src)
target_link_libraries(mechanizm_sim PUBLIC Jolt)
mechanizm_target_flags(mechanizm_sim)

# --- warstwa gry: części, poziomy, rozwiązania ---
add_library(mechanizm_game STATIC
  src/game/PartCatalog.cpp
  src/game/LevelIo.cpp
  src/game/Validate.cpp
  src/game/Assembly.cpp
  src/game/Goal.cpp
  src/game/Runner.cpp
  src/game/Snap.cpp
  src/game/Machine.cpp
  src/game/Progress.cpp
  src/game/History.cpp
  src/game/Board.cpp
  src/game/Sandbox.cpp
  src/game/Guide.cpp
  src/game/Help.cpp)
target_link_libraries(mechanizm_game PUBLIC mechanizm_sim nlohmann_json::nlohmann_json)
mechanizm_target_flags(mechanizm_game)


# --- gra: okno, renderer, edytor części ---
add_executable(mechanizm
  src/app/main.cpp
  src/app/App.cpp
  src/app/AppGuide.cpp
  src/app/AppInput.cpp
  src/app/AppOverlay.cpp
  src/render/GlLoader.cpp
  src/render/Camera2D.cpp
  src/render/Renderer2D.cpp
  src/render/SceneRenderer.cpp
  src/render/ScenePackage.cpp
  src/render/ScenePart.cpp
  src/render/Visuals.cpp
  src/render/Thumbnails.cpp
  src/app/Editor.cpp
  src/ui/Panels.cpp
  src/ui/PanelGuide.cpp
  src/ui/PanelInspector.cpp
  src/ui/PanelPalette.cpp
  src/ui/Theme.cpp
  src/ui/Plots.cpp
  src/ui/Screens.cpp)
target_link_libraries(mechanizm PRIVATE mechanizm_game imgui SDL3::SDL3 opengl32)
target_compile_definitions(mechanizm PRIVATE MECHANIZM_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
mechanizm_target_flags(mechanizm)
