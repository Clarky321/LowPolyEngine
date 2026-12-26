# Test tiers (docs/TESTING_AND_CI.md):
#   unit         headless, no SDL video, no GPU
#   integration  headless; SDL with its "dummy" video driver, no display or GPU
#   rendering    label "gpu": real window + OpenGL 4.5; excluded from the default test presets
find_package(Catch2 3 REQUIRED CONFIG)
include(Catch)

set(lpe_case_filter)
if(NOT LPE_BUILD_LEGACY_TESTS)
    set(lpe_case_filter TEST_SPEC "~[legacy]")
endif()

add_executable(lpe_unit_tests
    unit/editor/console_log_test.cpp
    unit/editor/console_panel_test.cpp
    unit/editor/document_commands_test.cpp
    unit/editor/document_dependencies_test.cpp
    unit/editor/document_history_test.cpp
    unit/editor/editor_options_test.cpp
    unit/editor/euler_angles_test.cpp
    unit/editor/hierarchy_panel_test.cpp
    unit/editor/hierarchy_rows_test.cpp
    unit/editor/inspector_fields_test.cpp
    unit/editor/inspector_panel_test.cpp
    unit/editor/selection_test.cpp
    unit/editor/picking_test.cpp
    unit/editor/viewport_input_test.cpp
    unit/project/project_dependencies_test.cpp
    unit/project/project_document_test.cpp
    unit/project/project_save_failures_test.cpp
    unit/project/project_test.cpp
    unit/project/save_journal_test.cpp
    unit/project/test_projects_test.cpp
    unit/ui/raven_configuration_test.cpp
    unit/ui/raven_null_backend_test.cpp
    unit/ui/shell_layout_test.cpp
)
if(LPE_BUILD_LEGACY_TESTS)
    target_sources(lpe_unit_tests PRIVATE
        unit/assets/asset_id_test.cpp
        unit/assets/asset_manifest_test.cpp
        unit/assets/asset_path_test.cpp
        unit/assets/asset_registry_test.cpp
        unit/camera/camera_test.cpp
        unit/camera/free_fly_controller_test.cpp
        unit/core/atomic_write_test.cpp
        unit/core/document_migration_test.cpp
        unit/core/filesystem_test.cpp
        unit/core/frame_clock_test.cpp
        unit/core/image_test.cpp
        unit/core/log_listener_test.cpp
        unit/core/log_test.cpp
        unit/core/png_decode_test.cpp
        unit/core/result_test.cpp
        unit/core/smoke_test.cpp
        unit/core/utf8_test.cpp
        unit/core/uuid_test.cpp
        unit/debug/text_mesh_test.cpp
        unit/geometry/face_normal_test.cpp
        unit/geometry/mesh_data_test.cpp
        unit/geometry/obj_import_test.cpp
        unit/geometry/primitives_test.cpp
        unit/platform/input_state_test.cpp
        unit/platform/window_desc_test.cpp
        unit/render/handle_pool_test.cpp
        unit/render/light_test.cpp
        unit/render/material_test.cpp
        unit/sandbox/island_preview_assets_test.cpp
        unit/scene/asset_references_test.cpp
        unit/scene/components_test.cpp
        unit/scene/parent_component_test.cpp
        unit/scene/prefab_document_test.cpp
        unit/scene/prefab_test.cpp
        unit/scene/public_headers_test.cpp
        unit/scene/scene_components_test.cpp
        unit/scene/scene_document_test.cpp
        unit/scene/scene_test.cpp
        unit/scripting/lua_vm_test.cpp
        unit/scripting/script_runtime_test.cpp
        unit/sandbox/worldgen_panel_test.cpp
        ${PROJECT_SOURCE_DIR}/sandbox/island-preview/WorldGenPanel.cpp
        unit/world/mesh_assets_test.cpp
        unit/world/scene_draws_test.cpp
        unit/world/sky_test.cpp
        unit/world/world_view_test.cpp
        unit/worldgen/archipelago_test.cpp
        unit/worldgen/clouds_test.cpp
        unit/worldgen/island_layout_test.cpp
        unit/worldgen/island_mesh_test.cpp
        unit/worldgen/island_palette_test.cpp
        unit/worldgen/island_shape_test.cpp
        unit/worldgen/island_water_test.cpp
        unit/worldgen/noise_test.cpp
        unit/worldgen/random_test.cpp
        unit/worldgen/settings_fields_test.cpp
        unit/worldgen/settings_file_test.cpp
        unit/worldgen/world_corpus_test.cpp
        unit/worldgen/world_gen_settings_test.cpp
    )
endif()
# The internal Lua VM (engine/src/scripting/lua/) is tested directly, so the
# unit tests see Lua's headers; the engine's public headers never include them.
if(LPE_BUILD_LEGACY_TESTS)
    find_package(lua REQUIRED CONFIG)
    target_link_libraries(lpe_unit_tests PRIVATE lua::lua)
    target_include_directories(lpe_unit_tests PRIVATE "${PROJECT_SOURCE_DIR}/sandbox/island-preview")
endif()
target_link_libraries(lpe_unit_tests PRIVATE engine Catch2::Catch2WithMain)
# GPU-free internals of the engine (e.g. render/HandlePool.hpp, the project's
# file operations and save journal) are tested directly.
target_include_directories(lpe_unit_tests PRIVATE "${PROJECT_SOURCE_DIR}/engine/src")
# The committed assets island-preview loads are checked headless too, and the
# committed test projects (tests/projects/, M5.6).
target_compile_definitions(lpe_unit_tests PRIVATE
    LPE_ASSET_DIRECTORY="${PROJECT_SOURCE_DIR}/assets"
    LPE_TEST_PROJECTS_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/projects"
)
# The public header check (M4.2) reads the engine's headers; the project
# module's dependency check (M5.4) also its sources.
target_compile_definitions(lpe_unit_tests PRIVATE
    LPE_ENGINE_INCLUDE_DIRECTORY="${PROJECT_SOURCE_DIR}/engine/include"
    LPE_ENGINE_SOURCE_DIRECTORY="${PROJECT_SOURCE_DIR}/engine/src"
    LPE_EDITOR_SOURCE_DIRECTORY="${PROJECT_SOURCE_DIR}/editor"
)
# Raven (M5.1, ADR 0026) runs headless in tests/unit/ui/: its null backend and
# host platform, no window system, GPU or SDL. The tests check the pin of
# cmake/RavenDependency.cmake against Raven and against the vendored README.
target_link_libraries(lpe_unit_tests PRIVATE raven)
# The editor's code (M5.2, M5.3, M5.5, M5.6): its options, the shell's layout,
# the viewport camera's input, the document, the commands and the selection,
# headless.
target_link_libraries(lpe_unit_tests PRIVATE editor)
target_compile_definitions(lpe_unit_tests PRIVATE
    LPE_RAVEN_VERSION="${LPE_RAVEN_VERSION}"
    LPE_RAVEN_COMMIT="${LPE_RAVEN_COMMIT}"
    LPE_RAVEN_SOURCE_DIRECTORY="${PROJECT_SOURCE_DIR}/third_party/raven"
)
lpe_set_project_warnings(lpe_unit_tests)
catch_discover_tests(lpe_unit_tests)

add_executable(lpe_integration_tests
    integration/application_test.cpp
    integration/raven_ui_test.cpp
)
if(LPE_BUILD_LEGACY_TESTS)
    target_sources(lpe_integration_tests PRIVATE
        integration/asset_project_test.cpp
        integration/input_events_test.cpp
        integration/platform_test.cpp
        integration/prefab_project_test.cpp
        integration/scene_data_model_test.cpp
        integration/scene_document_test.cpp
        integration/script_scene_test.cpp
    )
endif()
# SDL directly: input tests push synthetic events into SDL's queue.
find_package(SDL3 REQUIRED CONFIG)
target_link_libraries(lpe_integration_tests PRIVATE engine SDL3::SDL3 Catch2::Catch2WithMain)
# The Raven UI (M5.2, ADR 0027) is tested through its internals: the SDL3 host
# bridge and the UI's owner (engine/src/), with Raven's null backend.
target_link_libraries(lpe_integration_tests PRIVATE raven)
target_include_directories(lpe_integration_tests PRIVATE "${PROJECT_SOURCE_DIR}/engine/src")
# The asset project (M4.3) and scene document (M4.4) tests copy committed
# assets into temporary projects.
target_compile_definitions(lpe_integration_tests PRIVATE
    LPE_ASSET_DIRECTORY="${PROJECT_SOURCE_DIR}/assets"
)
lpe_set_project_warnings(lpe_integration_tests)
catch_discover_tests(lpe_integration_tests ${lpe_case_filter}
    PROPERTIES
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy"
        LABELS "integration"
)

# lpe-editor's command line (M5.2): every mistake ends with the usage line
# before any window exists, so these run in the headless tier.
function(lpe_add_editor_usage_test name)
    add_test(NAME ${name} COMMAND lpe-editor ${ARGN})
    set_tests_properties(${name} PROPERTIES
        LABELS "integration"
        PASS_REGULAR_EXPRESSION "usage: lpe-editor")
endfunction()
lpe_add_editor_usage_test(lpe_editor_unknown_argument --bogus)
lpe_add_editor_usage_test(lpe_editor_bad_size --size 0x10)
lpe_add_editor_usage_test(lpe_editor_bad_frames --frames 0)
lpe_add_editor_usage_test(lpe_editor_missing_value --size)
lpe_add_editor_usage_test(lpe_editor_two_projects first-project second-project)

add_subdirectory(rendering)
