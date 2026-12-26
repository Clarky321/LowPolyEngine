#include "WorldViewport.hpp"

#include "engine/core/Log.hpp"
#include "engine/geometry/Primitives.hpp"
#include "engine/world/Sky.hpp"
#include "engine/world/WorldView.hpp"
#include "engine/worldgen/Archipelago.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <exception>
#include <string>
#include <utility>
#include <vector>

namespace editor {

namespace {

// World units per second before the wheel changes it, as in island-preview.
constexpr float kMoveSpeed = 30.0F;

} // namespace

engine::core::Result<std::unique_ptr<WorldViewport>>
WorldViewport::create(engine::render::Renderer& renderer, Rid viewport,
                      const engine::worldgen::WorldGenSettings& settings, EditorDocument* document)
{
    if (Rwidget_is_valid(viewport) == R_FALSE) {
        return engine::core::Error{"the viewport widget does not exist"};
    }
    std::unique_ptr<WorldViewport> result(new WorldViewport(renderer, viewport));
    result->requestedWorldSettings_ = settings;
    if (auto error = result->replaceWorld(settings)) {
        result->release();
        return *error;
    }
    auto sky = renderer.createMesh(engine::world::buildSkyDome(engine::world::floatingWorldSky()));
    if (!sky) {
        result->release();
        return sky.error();
    }
    result->sky_ = sky.value();
    if (document != nullptr) {
        std::array<engine::math::Vec4, 6> colors;
        colors.fill({1.0F, 0.72F, 0.14F, 1.0F});
        auto highlight =
            renderer.createMesh(engine::geometry::makeBox(engine::math::Vec3{0.5F}, colors));
        if (!highlight) {
            result->release();
            return highlight.error();
        }
        result->highlight_ = highlight.value();
    }
    result->light_ = engine::world::archipelagoSunlight();
    // A mesh that cannot be shown is reported, not an error: the rest of the
    // scene and the world are still shown.
    result->document_ = document;
    result->followDocument();

    Rviewport_set_draw_callback(viewport, &WorldViewport::onDraw, result.get());
    result->input_.attach(viewport, &WorldViewport::onClick, result.get());
    if (document != nullptr) {
        const engine::world::SceneView& scene = result->scene_;
        engine::core::logInfo("editor",
                              "viewport: scene '{}', mesh entities drawn: {} of {}, meshes "
                              "uploaded: {}",
                              document->scene().name(), scene.drawnCount(), scene.draws().size(),
                              scene.meshCount());
    }
    engine::core::logInfo("editor", "in the viewport: hold the right mouse button to look "
                                    "around, W/A/S/D to fly, E and Q up and down, Shift faster, "
                                    "the mouse wheel to change speed");
    return result;
}

WorldViewport::WorldViewport(engine::render::Renderer& renderer, Rid viewport)
    : renderer_(&renderer), viewport_(viewport),
      controller_(engine::camera::FreeFlySettings{.moveSpeed = kMoveSpeed})
{
}

// The editor calls release() in Application::stop, while Raven and the
// renderer still exist; nothing of either is touched here.
WorldViewport::~WorldViewport() = default;

void WorldViewport::update(const engine::core::FrameTime& time)
{
    seconds_ = time.elapsedSeconds;
    controller_.update(camera_, input_.take(), static_cast<float>(time.deltaSeconds));
    if (document_ != nullptr && document_->worldSettings() != requestedWorldSettings_) {
        requestedWorldSettings_ = document_->worldSettings();
        worldProblem_.clear();
        if (auto error = replaceWorld(requestedWorldSettings_)) {
            worldProblem_ = "Showing the previous world. " + error->message;
            engine::core::logError("editor", "{}", worldProblem_);
        }
    }
    followDocument();
}

std::optional<engine::core::Error>
WorldViewport::replaceWorld(const engine::worldgen::WorldGenSettings& settings)
{
    const auto started = std::chrono::steady_clock::now();
    auto generated = engine::worldgen::generateArchipelago(settings);
    const double milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
            .count();
    if (!generated) {
        return engine::core::Error{"World generation failed: " + generated.error().message};
    }
    const auto& archipelago = generated.value();
    if (!archipelago.layout.warning.empty()) {
        engine::core::logWarning("editor", "archipelago: {}", archipelago.layout.warning);
    }
    if (!archipelago.clouds.warning.empty()) {
        engine::core::logWarning("editor", "clouds: {}", archipelago.clouds.warning);
    }
    engine::world::WorldScene replacement;
    if (auto error = replacement.upload(*renderer_, archipelago, settings)) {
        return error;
    }
    world_.release(*renderer_);
    world_ = std::move(replacement);
    if (worldUpdates_ == 0) {
        camera_ = engine::world::overviewCamera(archipelago);
    }
    ++worldUpdates_;
    engine::core::logInfo("editor",
                          "viewport: archipelago of seed {}, {} of {} islands, {} triangles, {} "
                          "clouds, generated in {:.1f} ms",
                          settings.seed, archipelago.islands.size(),
                          archipelago.layout.requestedCount, archipelago.triangleCount(),
                          archipelago.clouds.clusters.size(), milliseconds);
    return std::nullopt;
}

void WorldViewport::followDocument()
{
    if (document_ == nullptr || renderer_ == nullptr ||
        (sceneRead_ && sceneVersion_ == document_->version())) {
        return;
    }
    const std::vector<std::string> problems =
        scene_.update(*renderer_, document_->scene(), document_->assets(), light_);
    pickMeshes_.clear();
    for (const engine::world::MeshDraw& draw : scene_.draws()) {
        const auto* asset = scene_.drawableMesh(draw.mesh);
        if (asset != nullptr && asset->mesh) {
            pickMeshes_.push_back({draw.entity, draw.model, &*asset->mesh, asset->bounds});
        }
    }
    for (const std::string& problem : problems) {
        engine::core::logWarning("editor", "viewport: {}; its entities are not drawn", problem);
    }
    sceneVersion_ = document_->version();
    sceneRead_ = true;
    ++sceneUpdates_;
}

void WorldViewport::release() noexcept
{
    input_.detach();
    if (viewport_ != R_INVALID_ID && Rwidget_is_valid(viewport_) != R_FALSE) {
        Rviewport_set_draw_callback(viewport_, nullptr, nullptr);
    }
    viewport_ = R_INVALID_ID;
    if (renderer_ != nullptr) {
        pickMeshes_.clear();
        scene_.release(*renderer_);
        sceneRead_ = false;
        world_.release(*renderer_);
        renderer_->destroyMesh(sky_);
        sky_ = {};
        renderer_->destroyMesh(highlight_);
        highlight_ = {};
        renderer_ = nullptr;
    }
}

void WorldViewport::onDraw(const RViewportDrawInfo* info, void* user)
{
    if (info == nullptr || user == nullptr) {
        return;
    }
    // Called from inside Raven's frame: nothing may escape.
    try {
        static_cast<WorldViewport*>(user)->draw(*info);
    } catch (const std::exception& error) {
        engine::core::logError("editor", "viewport: {}", error.what());
    } catch (...) {
        engine::core::logError("editor", "viewport: unknown exception while drawing");
    }
}

void WorldViewport::onClick(const REvent& event, void* user) noexcept
{
    auto& viewport = *static_cast<WorldViewport*>(user);
    if (viewport.document_ == nullptr) {
        return;
    }
    try {
        const auto ray =
            viewportRay(viewport.drawnView_, {event.x, event.y}, Rwindow_get_scale(event.window));
        if (!ray) {
            return;
        }
        const auto hit = pickEntity(*ray, viewport.pickMeshes_);
        auto& document = *viewport.document_;
        // An earlier event may have deleted what was under the pointer in the
        // presented frame. Never put a deleted ID back into the selection.
        document.selection().select(document.scene().contains(hit) ? hit
                                                                   : engine::scene::EntityId{});
    } catch (const std::exception& error) {
        engine::core::logError("editor", "viewport selection: {}", error.what());
    } catch (...) {
        engine::core::logError("editor", "viewport: unknown exception while selecting");
    }
}

void WorldViewport::draw(const RViewportDrawInfo& info)
{
    if (renderer_ == nullptr || info.width <= 0 || info.height <= 0) {
        return;
    }
    ++drawnFrames_;
    lastDrawnSize_ = {info.width, info.height};
    engine::render::Renderer& renderer = *renderer_;
    const engine::math::Mat4 view = engine::camera::viewMatrix(camera_);
    const engine::math::Mat4 projection = engine::camera::projectionMatrix(
        camera_, engine::camera::aspectRatio(info.width, info.height));
    drawnView_ = {{info.x, info.y, info.width, info.height},
                  {info.clip_x, info.clip_y, info.clip_width, info.clip_height},
                  projection * view};

    // As island-preview draws it: the sky first, behind everything (no depth
    // test, no depth writes), then the islands and clouds, then the water,
    // blended, roughly back to front.
    renderer.setView({
        .view = engine::world::skyView(view),
        .projection = projection,
        .depth = engine::render::DepthMode::Off,
    });
    renderer.drawMesh(sky_);
    renderer.setView({.view = view, .projection = projection});
    renderer.setLight(light_);
    world_.drawOpaque(renderer, seconds_);
    // The scene's entities in the scene's light, before the translucent water.
    scene_.draw(renderer);
    drawSelection();
    world_.drawWater(renderer, view, projection, camera_.position);
}

void WorldViewport::drawSelection() const
{
    if (document_ == nullptr || document_->selection().empty()) {
        return;
    }
    for (const PickMesh& target : pickMeshes_) {
        if (!document_->selection().contains(target.entity)) {
            continue;
        }
        using engine::math::Vec3;
        const Vec3 modelScale{glm::length(Vec3(target.model[0])),
                              glm::length(Vec3(target.model[1])),
                              glm::length(Vec3(target.model[2]))};
        const Vec3 extent = target.bounds.max - target.bounds.min;
        const float thickness = glm::length(modelScale * extent) * 0.018F;
        if (!std::isfinite(thickness) || thickness <= 0.0F) {
            continue;
        }
        // One solid box per edge, offset outward to leave the mesh behind it
        // intact. Convert thickness back to local axes for non-uniform scale.
        const Vec3 width = thickness / modelScale;
        const Vec3 low = target.bounds.min - width;
        const Vec3 high = target.bounds.max + width;
        for (glm::length_t axis = 0; axis < 3; ++axis) {
            const glm::length_t firstSide = (axis + 1) % 3;
            const glm::length_t secondSide = (axis + 2) % 3;
            Vec3 size = width;
            size[axis] += high[axis] - low[axis];
            for (int edge = 0; edge < 4; ++edge) {
                Vec3 center = low + (high - low) * 0.5F;
                center[firstSide] = (edge & 1) != 0 ? high[firstSide] : low[firstSide];
                center[secondSide] = (edge & 2) != 0 ? high[secondSide] : low[secondSide];
                const auto bar = glm::scale(glm::translate(target.model, center), size);
                renderer_->drawMesh(highlight_, bar);
            }
        }
    }
}

} // namespace editor
