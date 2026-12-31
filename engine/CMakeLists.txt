cmake_minimum_required(VERSION 3.20)
project(AIGEEngine VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(AIGE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

# SDL3
set(SDL3_DIR "${AIGE_ROOT}/deps/SDL3/cmake")
find_package(SDL3 CONFIG REQUIRED)

# Lua 5.4
set(LUA_INCLUDE_DIR "${AIGE_ROOT}/deps/lua54/include")
set(LUA_LIBRARY "${AIGE_ROOT}/deps/lua54/lib/lua54.lib")

# GLM (header-only)
set(GLM_INCLUDE_DIR "${AIGE_ROOT}/deps/glm")

# GLAD
add_library(aige_glad STATIC
    external/glad/src/glad.c
)

target_include_directories(aige_glad PUBLIC
    external/glad/include
)

# Executável principal
add_executable(aige_runtime
    src/main.cpp
    src/platform/Window.cpp
    src/core/Log.cpp
    src/project/Project.cpp
    src/project/RecentProjects.cpp
    src/assets/AssetRegistry.cpp
    src/assets/ObjLoader.cpp
    src/assets/ImageLoader.cpp
    src/scene/Scene.cpp
    src/physics/PhysicsWorld.cpp
    src/terrain/Heightfield.cpp
    src/renderer/Renderer.cpp
    src/renderer/MeshPicking.cpp
    src/scripting/LuaRuntime.cpp
    src/scripting/ScriptSystem.cpp
    src/editor/Editor.cpp
    src/ai/ApprovedPlanBatchJournal.cpp
    src/ai/ApprovedPlanBatch.cpp
    src/ai/ApprovedPlanProtocol.cpp
    src/ai/ApprovedPlanFields.cpp
    src/ai/ApprovedPlanAction.cpp
    src/ai/ApprovedPlanExecutor.cpp
    src/ai/ApprovedPlanReceipt.cpp
    src/ai/ApprovedPlanCoordinator.cpp
    src/ai/ApprovedPlanDocument.cpp
    src/ai/ConstructionPlacement.cpp

    # Dear ImGui - núcleo
    external/imgui/imgui.cpp
    external/imgui/imgui_draw.cpp
    external/imgui/imgui_tables.cpp
    external/imgui/imgui_widgets.cpp

    # Integração SDL3 e OpenGL
    external/imgui/backends/imgui_impl_sdl3.cpp
    external/imgui/backends/imgui_impl_opengl3.cpp
)

# Diretórios de cabeçalhos
target_include_directories(aige_runtime PRIVATE
    include
    "${LUA_INCLUDE_DIR}"
    "${GLM_INCLUDE_DIR}"
    external/imgui
    external/imgui/backends
    external/stb
)

# Bibliotecas
target_link_libraries(aige_runtime PRIVATE
    SDL3::SDL3
    "${LUA_LIBRARY}"
    aige_glad
    winhttp
    bcrypt
)

# Opções de compilação
if(MSVC)
    target_compile_options(aige_runtime PRIVATE /W4 /permissive-)
else()
    target_compile_options(aige_runtime PRIVATE -Wall -Wextra -Wpedantic)
endif()

# O runtime nativo carrega o mesmo ICO da identidade visual do Launcher.
# Copiá-lo ao lado do executável permite que SDL/Win32 aplique o ícone
# tanto em builds locais quanto no pacote instalado.
add_custom_command(TARGET aige_runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${AIGE_ROOT}/desktop/build/icon.ico"
    "$<TARGET_FILE_DIR:aige_runtime>/aige-icon.ico"
)

# Copia automaticamente a SDL3.dll para a pasta do executável
add_custom_command(TARGET aige_runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${AIGE_ROOT}/deps/SDL3/lib/x64/SDL3.dll"
    "$<TARGET_FILE_DIR:aige_runtime>"
)

