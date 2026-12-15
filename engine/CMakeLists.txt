cmake_minimum_required(VERSION 3.24)

project(AIGEEngine VERSION 0.2.0 LANGUAGES C CXX)

# Linka o runtime do MSVC estaticamente para evitar exigir o Visual C++ Redistributable
# na máquina do usuário ao executar o pacote Windows.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Caminho principal do projeto
get_filename_component(AIGE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

# SDL3
set(SDL3_DIR "${AIGE_ROOT}/deps/SDL3/cmake")
find_package(SDL3 CONFIG REQUIRED)

# Lua 5.4
set(LUA_INCLUDE_DIR "${AIGE_ROOT}/deps/lua54/src")

# Compila Lua junto com a engine para usar o mesmo runtime do MSVC (/MT).
# A biblioteca pré-compilada lua54.lib usa /MD e não pode ser misturada com /MT.
add_library(aige_lua STATIC
    "${LUA_INCLUDE_DIR}/lapi.c"
    "${LUA_INCLUDE_DIR}/lauxlib.c"
    "${LUA_INCLUDE_DIR}/lbaselib.c"
    "${LUA_INCLUDE_DIR}/lcode.c"
    "${LUA_INCLUDE_DIR}/lcorolib.c"
    "${LUA_INCLUDE_DIR}/lctype.c"
    "${LUA_INCLUDE_DIR}/ldblib.c"
    "${LUA_INCLUDE_DIR}/ldebug.c"
    "${LUA_INCLUDE_DIR}/ldo.c"
    "${LUA_INCLUDE_DIR}/ldump.c"
    "${LUA_INCLUDE_DIR}/lfunc.c"
    "${LUA_INCLUDE_DIR}/lgc.c"
    "${LUA_INCLUDE_DIR}/linit.c"
    "${LUA_INCLUDE_DIR}/liolib.c"
    "${LUA_INCLUDE_DIR}/llex.c"
    "${LUA_INCLUDE_DIR}/lmathlib.c"
    "${LUA_INCLUDE_DIR}/lmem.c"
    "${LUA_INCLUDE_DIR}/loadlib.c"
    "${LUA_INCLUDE_DIR}/lobject.c"
    "${LUA_INCLUDE_DIR}/lopcodes.c"
    "${LUA_INCLUDE_DIR}/loslib.c"
    "${LUA_INCLUDE_DIR}/lparser.c"
    "${LUA_INCLUDE_DIR}/lstate.c"
    "${LUA_INCLUDE_DIR}/lstring.c"
    "${LUA_INCLUDE_DIR}/lstrlib.c"
    "${LUA_INCLUDE_DIR}/ltable.c"
    "${LUA_INCLUDE_DIR}/ltablib.c"
    "${LUA_INCLUDE_DIR}/ltm.c"
    "${LUA_INCLUDE_DIR}/lundump.c"
    "${LUA_INCLUDE_DIR}/lutf8lib.c"
    "${LUA_INCLUDE_DIR}/lvm.c"
    "${LUA_INCLUDE_DIR}/lzio.c"
)
target_include_directories(aige_lua PUBLIC "${LUA_INCLUDE_DIR}")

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
    src/renderer/Renderer.cpp
    src/renderer/MeshPicking.cpp
    src/scripting/LuaRuntime.cpp
    src/scripting/ScriptSystem.cpp
    src/editor/Editor.cpp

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
    aige_lua
    aige_glad
    winhttp
)

# Opções de compilação
if(MSVC)
    target_compile_options(aige_runtime PRIVATE /W4 /permissive-)
else()
    target_compile_options(aige_runtime PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Copia automaticamente a SDL3.dll para a pasta do executável
add_custom_command(TARGET aige_runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${AIGE_ROOT}/deps/SDL3/lib/x64/SDL3.dll"
    "$<TARGET_FILE_DIR:aige_runtime>"
)

# Testes automatizados
include(CTest)
if(BUILD_TESTING)
    add_executable(aige_scene_tests
        tests/SceneTests.cpp
        src/scene/Scene.cpp
    )
    target_include_directories(aige_scene_tests PRIVATE
        include
        "${GLM_INCLUDE_DIR}"
    )

    add_executable(aige_physics_tests
        tests/PhysicsWorldTests.cpp
        src/physics/PhysicsWorld.cpp
        src/scene/Scene.cpp
    )
    target_include_directories(aige_physics_tests PRIVATE
        include
        "${GLM_INCLUDE_DIR}"
    )

    add_executable(aige_project_tests
        tests/ProjectTests.cpp
        src/project/Project.cpp
    )

    add_executable(aige_recent_projects_tests
        tests/RecentProjectsTests.cpp
        src/project/RecentProjects.cpp
    )

    add_executable(aige_asset_registry_tests
        tests/AssetRegistryTests.cpp
        src/assets/AssetRegistry.cpp
    )

    add_executable(aige_mesh_picking_tests
        tests/MeshPickingTests.cpp
        src/renderer/MeshPicking.cpp
    )
    target_include_directories(aige_mesh_picking_tests PRIVATE
        include
        "${GLM_INCLUDE_DIR}"
    )

    add_executable(aige_obj_loader_tests
        tests/ObjLoaderTests.cpp
        src/assets/ObjLoader.cpp
    )

    add_executable(aige_image_loader_tests
        tests/ImageLoaderTests.cpp
        src/assets/ImageLoader.cpp
    )

    add_executable(aige_script_system_tests
        tests/ScriptSystemTests.cpp
        src/scripting/ScriptSystem.cpp
        src/scripting/LuaRuntime.cpp
        src/physics/PhysicsWorld.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
    )
    target_include_directories(aige_script_system_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_link_libraries(aige_script_system_tests PRIVATE aige_lua)

    add_executable(aige_lua_runtime_tests
        tests/LuaRuntimeTests.cpp
        src/scripting/LuaRuntime.cpp
        src/physics/PhysicsWorld.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
    )
    target_include_directories(aige_lua_runtime_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_link_libraries(aige_lua_runtime_tests PRIVATE aige_lua)
    target_compile_definitions(aige_lua_runtime_tests PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")
    target_include_directories(aige_asset_registry_tests PRIVATE include)
    target_include_directories(aige_obj_loader_tests PRIVATE include)
    target_include_directories(aige_image_loader_tests PRIVATE include external/stb)
    target_include_directories(aige_recent_projects_tests PRIVATE include)
    target_include_directories(aige_project_tests PRIVATE
        include
    )

    if(MSVC)
        target_compile_options(aige_scene_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_project_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_physics_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_recent_projects_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_asset_registry_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_obj_loader_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_mesh_picking_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_image_loader_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_lua_runtime_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_script_system_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(aige_scene_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_project_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_physics_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_recent_projects_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_asset_registry_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_obj_loader_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_mesh_picking_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_image_loader_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_lua_runtime_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_script_system_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME aige_scene_tests COMMAND aige_scene_tests)
    add_test(NAME aige_project_tests COMMAND aige_project_tests)
    add_test(NAME aige_physics_tests COMMAND aige_physics_tests)
    add_test(NAME aige_recent_projects_tests COMMAND aige_recent_projects_tests)
    add_test(NAME aige_asset_registry_tests COMMAND aige_asset_registry_tests)
    add_test(NAME aige_obj_loader_tests COMMAND aige_obj_loader_tests)
    add_test(NAME aige_mesh_picking_tests COMMAND aige_mesh_picking_tests)
    add_test(NAME aige_image_loader_tests COMMAND aige_image_loader_tests)
    add_test(NAME aige_lua_runtime_tests COMMAND aige_lua_runtime_tests)
    add_test(NAME aige_script_system_tests COMMAND aige_script_system_tests)
endif()
