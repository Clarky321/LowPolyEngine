# The engine starts as one static library with internal folders per domain
# (docs/PROJECT_STRUCTURE.md). Split it only when boundaries justify it.
find_package(SDL3 REQUIRED CONFIG)
find_package(glm REQUIRED CONFIG)
find_package(nlohmann_json REQUIRED CONFIG)
find_package(imgui REQUIRED CONFIG)
find_package(EnTT REQUIRED CONFIG)
find_package(lua REQUIRED CONFIG)

# World generation (src/worldgen/) must give the same float results with every
# compiler (ADR 0003): GCC and Clang may otherwise contract a * b + c into a
# fused multiply-add on CPUs that have one. MSVC's default /fp:precise does not
# contract. Every worldgen source belongs in this list.
set(worldgen_sources
    src/worldgen/Archipelago.cpp
    src/worldgen/Clouds.cpp
    src/worldgen/IslandLayout.cpp
    src/worldgen/IslandMesh.cpp
    src/worldgen/IslandPalette.cpp
    src/worldgen/IslandShape.cpp
    src/worldgen/IslandWater.cpp
    src/worldgen/Noise.cpp
    src/worldgen/Random.cpp
    src/worldgen/SettingsFile.cpp
    src/worldgen/WorldGenPanel.cpp
    src/worldgen/WorldGenSettings.cpp
)
set_source_files_properties(${worldgen_sources} PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:GNU,Clang>:-ffp-contract=off>"
)

# Raven's reference UI shaders, embedded from the vendored copy for the
# engine's Raven backend (src/render/opengl/RavenShaderSources.hpp, ADR 0027):
# the program reads no shader of Raven's at run time.
set(raven_shaders "${PROJECT_SOURCE_DIR}/third_party/raven/src/render/vulkan/shaders")
set(raven_shader_sources "${CMAKE_CURRENT_BINARY_DIR}/generated/RavenShaderSources.cpp")
lpe_embed_files("${raven_shader_sources}" engine::render::opengl::raven_shaders
    uiVert "${raven_shaders}/ui.vert"
    uiFrag "${raven_shaders}/ui.frag"
)

add_library(engine STATIC
    src/app/Application.cpp
    src/assets/AssetManifest.cpp
    src/assets/AssetPath.cpp
    src/assets/AssetRegistry.cpp
    src/assets/AssetType.cpp
    src/camera/Camera.cpp
    src/camera/FreeFlyController.cpp
    src/core/FileSystem.cpp
    src/core/FrameClock.cpp
    src/core/Image.cpp
    src/core/JsonSupport.cpp
    src/core/Log.cpp
    src/core/Utf8.cpp
    src/core/Uuid.cpp
    src/core/Version.cpp
    src/debug/DebugUi.cpp
    src/debug/TextMesh.cpp
    src/geometry/FaceNormal.cpp
    src/geometry/MeshData.cpp
    src/geometry/ObjImport.cpp
    src/geometry/Primitives.cpp
    src/platform/Input.cpp
    src/platform/WindowDesc.cpp
    src/platform/sdl3/Sdl3GlContext.cpp
    src/platform/sdl3/Sdl3ImGui.cpp
    src/platform/sdl3/Sdl3Input.cpp
    src/platform/sdl3/Sdl3Platform.cpp
    src/platform/sdl3/Sdl3RavenHost.cpp
    src/platform/sdl3/Sdl3Window.cpp
    src/render/Lighting.cpp
    src/render/Material.cpp
    src/render/opengl/GlDiagnostics.cpp
    src/render/opengl/GlImGui.cpp
    src/render/opengl/GlMesh.cpp
    src/render/opengl/GlRavenBackend.cpp
    src/render/opengl/GlRenderer.cpp
    src/render/opengl/GlShaderProgram.cpp
    src/render/opengl/GlTexture.cpp
    src/scene/AssetReferences.cpp
    src/scene/ComponentJson.cpp
    src/scene/Components.cpp
    src/scene/EntityComponents.cpp
    src/scene/Prefab.cpp
    src/scene/PrefabDocument.cpp
    src/scene/Scene.cpp
    src/scene/SceneDocument.cpp
    src/project/Project.cpp
    src/project/ProjectDocument.cpp
    src/project/ProjectFiles.cpp
    src/project/SaveJournal.cpp
    src/scripting/lua/LuaVm.cpp
    src/scripting/lua/ScriptRuntime.cpp
    src/ui/RavenUi.cpp
    src/world/MeshAssets.cpp
    src/world/SceneDraws.cpp
    src/world/SceneView.cpp
    src/world/Sky.cpp
    src/world/WorldScene.cpp
    src/world/WorldView.cpp
    ${raven_shader_sources}
    ${worldgen_sources}
)

target_include_directories(engine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_features(engine PUBLIC cxx_std_20)

# PRIVATE: SDL is used only in src/platform/sdl3/, GLAD only in
# src/render/opengl/, stb_image and stb_image_write only in src/core/Image.cpp,
# nlohmann_json only in src/core/JsonSupport.hpp and the document sources that
# include it (src/worldgen/SettingsFile.cpp, src/assets/AssetManifest.cpp,
# src/scene/ComponentJson.cpp, SceneDocument.cpp and PrefabDocument.cpp,
# src/project/ProjectDocument.cpp and SaveJournal.cpp), the Dear ImGui backends only in
# src/platform/sdl3/Sdl3ImGui.cpp and src/render/opengl/GlImGui.cpp, EnTT only
# in src/scene/, Lua only in src/scripting/lua/, Raven only in src/ui/ (its
# owner), src/platform/sdl3/Sdl3RavenHost.cpp (the host bridge) and
# src/render/opengl/GlRavenBackend.cpp (the backend) (ADR 0002, 0004, 0005,
# 0006, 0008, 0018, 0021, 0022, 0023, 0024, 0027, 0028).
# Public headers include none of them; consumers only get them as link
# dependencies.
target_link_libraries(engine PRIVATE
    EnTT::EnTT
    SDL3::SDL3
    glad
    imgui_backends
    lua::lua
    nlohmann_json::nlohmann_json
    raven
    stb_image
    stb_image_write
)

# PUBLIC: engine/core/Math.hpp aliases GLM types in public headers (ADR 0007);
# programs build their debug UI windows with the Dear ImGui API (imgui.h) that
# engine/debug/DebugUi.hpp sets up (ADR 0018).
target_link_libraries(engine PUBLIC
    glm::glm
    imgui::imgui
)

# The project() version is the single source of truth for the engine version.
set_source_files_properties(src/core/Version.cpp PROPERTIES COMPILE_DEFINITIONS
    "LPE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR};LPE_VERSION_MINOR=${PROJECT_VERSION_MINOR};LPE_VERSION_PATCH=${PROJECT_VERSION_PATCH}"
)

lpe_set_project_warnings(engine)
