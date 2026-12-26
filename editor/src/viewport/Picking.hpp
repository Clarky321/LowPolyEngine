#pragma once

#include "engine/core/Math.hpp"
#include "engine/geometry/MeshData.hpp"
#include "engine/scene/EntityId.hpp"

#include <glm/vec3.hpp>

#include <optional>
#include <span>

namespace editor {

// Window framebuffer pixels with the origin at the top left.
struct ViewportRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct PickView {
    ViewportRect viewport;
    ViewportRect clip;
    engine::math::Mat4 viewProjection{1.0F};
};

// The part of the ray between the near and far planes. The parameter along
// displacement ranges from zero to one in every mesh's local space.
struct PickRay {
    glm::dvec3 nearPoint{0.0};
    glm::dvec3 displacement{0.0};
};

struct PickMesh {
    engine::scene::EntityId entity;
    engine::math::Mat4 model{1.0F};
    const engine::geometry::MeshData* mesh = nullptr;
    engine::geometry::Bounds bounds;
};

// Ray through the center of the pixel under a logical window position.
[[nodiscard]] std::optional<PickRay> viewportRay(const PickView& view,
                                                 engine::math::Vec2 logicalPosition, float scale);

// Meshes use validated triangle data, and affine model matrices. The nearest
// front face within the ray's extent wins. Equal hits keep draw order.
[[nodiscard]] engine::scene::EntityId pickEntity(const PickRay& ray,
                                                 std::span<const PickMesh> meshes);

} // namespace editor
