cmake_minimum_required(VERSION 3.24)

project(AIGEEngine VERSION 0.2.0 LANGUAGES C CXX)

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

# Copia automaticamente a SDL3.dll para a pasta do executável
add_custom_command(TARGET aige_runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${AIGE_ROOT}/deps/SDL3/lib/x64/SDL3.dll"
    "$<TARGET_FILE_DIR:aige_runtime>"
)

# O runtime nativo carrega o mesmo ICO da identidade visual do Launcher.
# Copiá-lo ao lado do executável permite que o Windows aplique o ícone
# tanto em builds locais quanto no pacote instalado.
add_custom_command(TARGET aige_runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${AIGE_ROOT}/desktop/build/icon.ico"
    "$<TARGET_FILE_DIR:aige_runtime>/aige-icon.ico"
)

# Testes automatizados
include(CTest)
if(BUILD_TESTING)
    add_executable(aige_construction_placement_tests
        tests/ConstructionPlacementTests.cpp
        src/ai/ConstructionPlacement.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_construction_placement_tests PRIVATE include "${GLM_INCLUDE_DIR}")

    add_executable(aige_approved_plan_protocol_tests
        tests/ApprovedPlanProtocolTests.cpp
        src/ai/ApprovedPlanBatch.cpp
    src/ai/ApprovedPlanProtocol.cpp
        src/ai/ApprovedPlanFields.cpp
    )
    target_include_directories(aige_approved_plan_protocol_tests PRIVATE include)

    add_executable(aige_approved_plan_action_tests
        tests/ApprovedPlanActionTests.cpp
        src/ai/ApprovedPlanAction.cpp
        src/ai/ApprovedPlanFields.cpp
    )
    target_include_directories(aige_approved_plan_action_tests PRIVATE include "${GLM_INCLUDE_DIR}")

    add_executable(aige_approved_plan_document_tests
        tests/ApprovedPlanDocumentTests.cpp
        src/ai/ApprovedPlanDocument.cpp
        src/ai/ApprovedPlanBatch.cpp
    src/ai/ApprovedPlanProtocol.cpp
        src/ai/ApprovedPlanFields.cpp
        src/ai/ApprovedPlanAction.cpp
        src/ai/ApprovedPlanExecutor.cpp
        src/ai/ConstructionPlacement.cpp
        src/scene/Scene.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_approved_plan_document_tests PRIVATE include "${GLM_INCLUDE_DIR}")
    target_compile_definitions(aige_approved_plan_document_tests PRIVATE AIGE_REPO_ROOT="${AIGE_ROOT}")

    add_executable(aige_approved_plan_executor_tests
        tests/ApprovedPlanExecutorTests.cpp
        src/ai/ApprovedPlanExecutor.cpp
        src/ai/ConstructionPlacement.cpp
        src/scene/Scene.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_approved_plan_executor_tests PRIVATE include "${GLM_INCLUDE_DIR}")

    add_executable(aige_approved_plan_pipeline_tests
        tests/ApprovedPlanPipelineTests.cpp
        src/ai/ApprovedPlanDocument.cpp
        src/ai/ApprovedPlanBatch.cpp
    src/ai/ApprovedPlanProtocol.cpp
        src/ai/ApprovedPlanFields.cpp
        src/ai/ApprovedPlanAction.cpp
        src/ai/ApprovedPlanExecutor.cpp
        src/ai/ConstructionPlacement.cpp
        src/scene/Scene.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_approved_plan_pipeline_tests PRIVATE include "${GLM_INCLUDE_DIR}")

    add_executable(aige_approved_plan_fields_tests
        tests/ApprovedPlanFieldsTests.cpp
        src/ai/ApprovedPlanFields.cpp
    )
    target_include_directories(aige_approved_plan_fields_tests PRIVATE include)

    add_executable(aige_approved_plan_receipt_tests
        tests/ApprovedPlanReceiptTests.cpp
        src/ai/ApprovedPlanReceipt.cpp
        src/ai/ApprovedPlanCoordinator.cpp
        src/ai/ApprovedPlanDocument.cpp
        src/ai/ApprovedPlanBatch.cpp
    src/ai/ApprovedPlanProtocol.cpp
        src/ai/ApprovedPlanFields.cpp
        src/ai/ApprovedPlanAction.cpp
        src/ai/ApprovedPlanExecutor.cpp
        src/ai/ConstructionPlacement.cpp
        src/scene/Scene.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_approved_plan_receipt_tests PRIVATE include "${GLM_INCLUDE_DIR}")
    target_compile_definitions(aige_approved_plan_receipt_tests PRIVATE AIGE_REPO_ROOT="${AIGE_ROOT}")
    target_link_libraries(aige_approved_plan_receipt_tests PRIVATE bcrypt)

    add_executable(aige_approved_plan_receipt_integrity_tests
        tests/ApprovedPlanReceiptIntegrityTests.cpp
        src/ai/ApprovedPlanReceipt.cpp
        src/ai/ApprovedPlanCoordinator.cpp
        src/ai/ApprovedPlanDocument.cpp
        src/ai/ApprovedPlanBatch.cpp
    src/ai/ApprovedPlanProtocol.cpp
        src/ai/ApprovedPlanFields.cpp
        src/ai/ApprovedPlanAction.cpp
        src/ai/ApprovedPlanExecutor.cpp
        src/ai/ConstructionPlacement.cpp
        src/scene/Scene.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_approved_plan_receipt_integrity_tests PRIVATE include "${GLM_INCLUDE_DIR}")
    target_compile_definitions(aige_approved_plan_receipt_integrity_tests PRIVATE AIGE_REPO_ROOT="${AIGE_ROOT}")
    target_link_libraries(aige_approved_plan_receipt_integrity_tests PRIVATE bcrypt)

    add_executable(aige_approved_plan_batch_journal_tests
        tests/ApprovedPlanBatchJournalTests.cpp
        src/ai/ApprovedPlanBatch.cpp
        src/ai/ApprovedPlanBatchJournal.cpp
    )
    target_include_directories(aige_approved_plan_batch_journal_tests PRIVATE include)

    add_executable(aige_scene_tests
        tests/SceneTests.cpp
        src/scene/Scene.cpp
    )
    target_include_directories(aige_scene_tests PRIVATE
        include
        "${GLM_INCLUDE_DIR}"
    )

    add_executable(aige_heightfield_tests
        tests/HeightfieldTests.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_heightfield_tests PRIVATE include "${GLM_INCLUDE_DIR}")

    add_executable(aige_physics_tests
        tests/PhysicsWorldTests.cpp
        src/physics/PhysicsWorld.cpp
        src/scene/Scene.cpp
        src/terrain/Heightfield.cpp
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

    # Loads and executes the actual project passed by the orchestrator without opening the editor UI.
    add_executable(aige_project_validation_runner
        tests/ProjectValidationRunner.cpp
        src/project/Project.cpp
        src/scripting/ScriptSystem.cpp
        src/scripting/LuaRuntime.cpp
        src/physics/PhysicsWorld.cpp
        src/scene/Scene.cpp
        src/assets/ObjLoader.cpp
        src/assets/ImageLoader.cpp
        src/core/Log.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_project_validation_runner PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
        external/stb
    )
    target_link_libraries(aige_project_validation_runner PRIVATE "${LUA_LIBRARY}")
    target_compile_definitions(aige_project_validation_runner PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")

    add_executable(aige_script_system_tests
        tests/ScriptSystemTests.cpp
        src/scripting/ScriptSystem.cpp
        src/scripting/LuaRuntime.cpp
        src/physics/PhysicsWorld.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_script_system_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_compile_definitions(aige_script_system_tests PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")
    target_link_libraries(aige_script_system_tests PRIVATE "${LUA_LIBRARY}")

    add_executable(aige_playable_project_integration_tests
        tests/PlayableProjectIntegrationTests.cpp
        src/project/Project.cpp
        src/ai/ApprovedPlanDocument.cpp
        src/ai/ApprovedPlanBatch.cpp
    src/ai/ApprovedPlanProtocol.cpp
        src/ai/ApprovedPlanFields.cpp
        src/ai/ApprovedPlanAction.cpp
        src/ai/ApprovedPlanExecutor.cpp
        src/ai/ConstructionPlacement.cpp
        src/ai/ApprovedPlanReceipt.cpp
        src/ai/ApprovedPlanCoordinator.cpp
        src/assets/ObjLoader.cpp
        src/scripting/ScriptSystem.cpp
        src/scripting/LuaRuntime.cpp
        src/physics/PhysicsWorld.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_playable_project_integration_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_link_libraries(aige_playable_project_integration_tests PRIVATE "${LUA_LIBRARY}" bcrypt)
    target_compile_definitions(aige_playable_project_integration_tests PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")

    add_executable(aige_melee_combat_script_tests
        tests/MeleeCombatScriptTests.cpp
        src/scripting/LuaRuntime.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
        src/physics/PhysicsWorld.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_melee_combat_script_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_link_libraries(aige_melee_combat_script_tests PRIVATE "${LUA_LIBRARY}")
    target_compile_definitions(aige_melee_combat_script_tests PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")

    add_executable(aige_enemy_chase_script_tests
        tests/EnemyChaseScriptTests.cpp
        src/scripting/LuaRuntime.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
        src/physics/PhysicsWorld.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_enemy_chase_script_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_link_libraries(aige_enemy_chase_script_tests PRIVATE "${LUA_LIBRARY}")
    target_compile_definitions(aige_enemy_chase_script_tests PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")

    add_executable(aige_lua_runtime_tests
        tests/LuaRuntimeTests.cpp
        src/scripting/LuaRuntime.cpp
        src/physics/PhysicsWorld.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
        src/terrain/Heightfield.cpp
    )

    add_executable(aige_crafting_script_tests
        tests/CraftingScriptTests.cpp
        src/scripting/LuaRuntime.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
        src/physics/PhysicsWorld.cpp
        src/terrain/Heightfield.cpp
    )

    add_executable(aige_consumables_script_tests
        tests/ConsumablesScriptTests.cpp
        src/scripting/LuaRuntime.cpp
        src/scene/Scene.cpp
        src/core/Log.cpp
        src/physics/PhysicsWorld.cpp
        src/terrain/Heightfield.cpp
    )
    target_include_directories(aige_consumables_script_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_link_libraries(aige_consumables_script_tests PRIVATE "${LUA_LIBRARY}")
    target_compile_definitions(aige_consumables_script_tests PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")
    target_include_directories(aige_crafting_script_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_link_libraries(aige_crafting_script_tests PRIVATE "${LUA_LIBRARY}")
    target_compile_definitions(aige_crafting_script_tests PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")
    target_include_directories(aige_lua_runtime_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
    )
    target_link_libraries(aige_lua_runtime_tests PRIVATE "${LUA_LIBRARY}")
    target_compile_definitions(aige_lua_runtime_tests PRIVATE AIGE_SOURCE_DIR="${AIGE_ROOT}")
    target_include_directories(aige_asset_registry_tests PRIVATE include)
    target_include_directories(aige_obj_loader_tests PRIVATE include)
    target_include_directories(aige_image_loader_tests PRIVATE include external/stb)
    target_include_directories(aige_recent_projects_tests PRIVATE include)
    target_include_directories(aige_project_tests PRIVATE
        include
    )

    if(MSVC)
        target_compile_options(aige_approved_plan_batch_journal_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_construction_placement_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_heightfield_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_scene_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_project_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_physics_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_recent_projects_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_asset_registry_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_obj_loader_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_mesh_picking_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_image_loader_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_lua_runtime_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_crafting_script_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_consumables_script_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_melee_combat_script_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_enemy_chase_script_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_project_validation_runner PRIVATE /W4 /permissive-)
        target_compile_options(aige_script_system_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_playable_project_integration_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_approved_plan_fields_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_approved_plan_action_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_approved_plan_executor_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_approved_plan_pipeline_tests PRIVATE /W4 /permissive-)
        target_compile_options(aige_approved_plan_document_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(aige_approved_plan_batch_journal_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_construction_placement_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_heightfield_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_scene_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_project_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_physics_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_recent_projects_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_asset_registry_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_obj_loader_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_mesh_picking_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_image_loader_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_lua_runtime_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_crafting_script_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_consumables_script_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_melee_combat_script_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_enemy_chase_script_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_project_validation_runner PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_script_system_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_playable_project_integration_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_approved_plan_fields_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_approved_plan_action_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_approved_plan_executor_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_approved_plan_pipeline_tests PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(aige_approved_plan_document_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME aige_approved_plan_batch_journal_tests COMMAND aige_approved_plan_batch_journal_tests)
    add_test(NAME aige_construction_placement_tests COMMAND aige_construction_placement_tests)
    add_test(NAME aige_heightfield_tests COMMAND aige_heightfield_tests)
    add_test(NAME aige_scene_tests COMMAND aige_scene_tests)
    add_test(NAME aige_project_tests COMMAND aige_project_tests)
    add_test(NAME aige_physics_tests COMMAND aige_physics_tests)
    add_test(NAME aige_recent_projects_tests COMMAND aige_recent_projects_tests)
    add_test(NAME aige_asset_registry_tests COMMAND aige_asset_registry_tests)
    add_test(NAME aige_obj_loader_tests COMMAND aige_obj_loader_tests)
    add_test(NAME aige_mesh_picking_tests COMMAND aige_mesh_picking_tests)
    add_test(NAME aige_image_loader_tests COMMAND aige_image_loader_tests)
    add_test(NAME aige_lua_runtime_tests COMMAND aige_lua_runtime_tests)
    add_test(NAME aige_crafting_script_tests COMMAND aige_crafting_script_tests)
    add_test(NAME aige_consumables_script_tests COMMAND aige_consumables_script_tests)
    add_test(NAME aige_melee_combat_script_tests COMMAND aige_melee_combat_script_tests)
    add_test(NAME aige_enemy_chase_script_tests COMMAND aige_enemy_chase_script_tests)
    add_test(NAME aige_script_system_tests COMMAND aige_script_system_tests)
    add_dependencies(aige_playable_project_integration_tests aige_project_validation_runner)
    add_test(NAME aige_playable_project_integration_tests
        COMMAND aige_playable_project_integration_tests
            $<TARGET_FILE:aige_project_validation_runner>
    )
    add_test(NAME aige_approved_plan_protocol_tests COMMAND aige_approved_plan_protocol_tests)
    add_test(NAME aige_approved_plan_fields_tests COMMAND aige_approved_plan_fields_tests)
    add_test(NAME aige_approved_plan_receipt_tests COMMAND aige_approved_plan_receipt_tests)
    add_test(NAME aige_approved_plan_receipt_integrity_tests COMMAND aige_approved_plan_receipt_integrity_tests)
    add_test(NAME aige_approved_plan_action_tests COMMAND aige_approved_plan_action_tests)
    add_test(NAME aige_approved_plan_executor_tests COMMAND aige_approved_plan_executor_tests)
    add_test(NAME aige_approved_plan_pipeline_tests COMMAND aige_approved_plan_pipeline_tests)
    add_test(NAME aige_approved_plan_document_tests COMMAND aige_approved_plan_document_tests)

    add_executable(aige_project_validation_runner_contract_tests
        tests/ProjectValidationRunnerContractTests.cpp
    )
    add_test(NAME aige_project_validation_runner_contract_tests
        COMMAND aige_project_validation_runner_contract_tests
            $<TARGET_FILE:aige_project_validation_runner>
    )
    # Exercise the actual desktop Editor project-open and approved-plan frame path
    # with an SDL3 OpenGL context and a rendered ImGui frame.
    add_executable(aige_editor_approved_plan_handoff_tests
        tests/EditorApprovedPlanHandoffTests.cpp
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
        external/imgui/imgui.cpp
        external/imgui/imgui_draw.cpp
        external/imgui/imgui_tables.cpp
        external/imgui/imgui_widgets.cpp
        external/imgui/backends/imgui_impl_sdl3.cpp
        external/imgui/backends/imgui_impl_opengl3.cpp
    )
    target_include_directories(aige_editor_approved_plan_handoff_tests PRIVATE
        include
        "${LUA_INCLUDE_DIR}"
        "${GLM_INCLUDE_DIR}"
        external/glad/include
        external/imgui
        external/imgui/backends
        external/stb
    )
    target_link_libraries(aige_editor_approved_plan_handoff_tests PRIVATE
        SDL3::SDL3
        "${LUA_LIBRARY}"
        aige_glad
        winhttp
        bcrypt
    )
    target_compile_definitions(aige_editor_approved_plan_handoff_tests PRIVATE
        AIGE_SOURCE_DIR="${AIGE_ROOT}"
    )
    if(MSVC)
        target_compile_options(aige_editor_approved_plan_handoff_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(aige_editor_approved_plan_handoff_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME aige_editor_approved_plan_handoff_tests
        COMMAND aige_editor_approved_plan_handoff_tests
    )
    # Run the production Editor queue consumer headlessly on every CI machine.
    # The separate test above continues to cover an actual SDL3/ImGui rendered frame.
    add_test(NAME aige_editor_approved_plan_headless_handoff_tests
        COMMAND aige_editor_approved_plan_handoff_tests --headless-fixture
    )
    # A hosted Windows runner can create an SDL context while exposing only
    # legacy OpenGL entry points. Treat that environment limitation as skipped,
    # not as a false pass; capable machines still execute the full frame test.
    set_tests_properties(aige_editor_approved_plan_handoff_tests
        PROPERTIES SKIP_RETURN_CODE 77
    )

endif()
