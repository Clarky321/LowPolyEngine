#include "Picking.hpp"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace editor {

namespace {

bool contains(const ViewportRect& rect, glm::dvec2 pixel)
{
    const glm::dvec2 local = pixel - glm::dvec2{rect.x, rect.y};
    return local.x >= 0.0 && local.y >= 0.0 && local.x < rect.width && local.y < rect.height;
}

bool finite(glm::dvec3 point)
{
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

bool intersectsBounds(const PickRay& ray, const engine::geometry::Bounds& bounds, double end)
{
    const glm::dvec3 low(bounds.min);
    const glm::dvec3 high(bounds.max);
    double start = 0.0;
    for (glm::length_t axis = 0; axis < 3; ++axis) {
        const double origin = ray.nearPoint[axis];
        const double direction = ray.displacement[axis];
        if (direction == 0.0) {
            if (origin < low[axis] || origin > high[axis]) {
                return false;
            }
            continue;
        }
        const double toMin = (low[axis] - origin) / direction;
        const double toMax = (high[axis] - origin) / direction;
        start = std::max(start, std::min(toMin, toMax));
        end = std::min(end, std::max(toMin, toMax));
        if (start > end) {
            return false;
        }
    }
    return true;
}

// Möller–Trumbore with the renderer's front-face winding, also for mirrored
// model matrices.
std::optional<double> frontHit(const PickRay& ray, glm::dvec3 first, glm::dvec3 second,
                               glm::dvec3 third, double winding)
{
    const glm::dvec3 edge = second - first;
    const glm::dvec3 otherEdge = third - first;
    const glm::dvec3 across = glm::cross(ray.displacement, otherEdge);
    const double determinant = glm::dot(edge, across);
    if (determinant * winding <= 0.0) {
        return std::nullopt;
    }
    const glm::dvec3 fromFirst = ray.nearPoint - first;
    const double u = glm::dot(fromFirst, across) / determinant;
    const glm::dvec3 normal = glm::cross(fromFirst, edge);
    const double v = glm::dot(ray.displacement, normal) / determinant;
    if (u < 0.0 || v < 0.0 || u + v > 1.0) {
        return std::nullopt;
    }
    return glm::dot(otherEdge, normal) / determinant;
}

} // namespace

std::optional<PickRay> viewportRay(const PickView& view, engine::math::Vec2 logicalPosition,
                                   float scale)
{
    if (!std::isfinite(scale) || scale <= 0.0F) {
        return std::nullopt;
    }
    // The host gives Raven integer framebuffer positions. Raven divides by
    // scale for events, so round the multiplication back to those pixels.
    const glm::dvec2 pixel = glm::round(glm::dvec2(logicalPosition) * static_cast<double>(scale));
    if (!contains(view.viewport, pixel) || !contains(view.clip, pixel)) {
        return std::nullopt;
    }
    const glm::dvec2 local = pixel + 0.5 - glm::dvec2{view.viewport.x, view.viewport.y};
    const glm::dvec2 uv = local / glm::dvec2{view.viewport.width, view.viewport.height};
    const glm::dvec2 clip = glm::dvec2{2.0, -2.0} * uv + glm::dvec2{-1.0, 1.0};
    const glm::dmat4 inverse = glm::inverse(glm::dmat4(view.viewProjection));
    const glm::dvec4 start = inverse * glm::dvec4{clip, -1.0, 1.0};
    const glm::dvec4 end = inverse * glm::dvec4{clip, 1.0, 1.0};
    const glm::dvec3 origin = glm::dvec3(start) / start.w;
    const glm::dvec3 farPoint = glm::dvec3(end) / end.w;
    if (!finite(origin) || !finite(farPoint)) {
        return std::nullopt;
    }
    return PickRay{origin, farPoint - origin};
}

engine::scene::EntityId pickEntity(const PickRay& ray, std::span<const PickMesh> meshes)
{
    engine::scene::EntityId hit;
    double closest = 1.0;
    for (const PickMesh& target : meshes) {
        if (target.mesh == nullptr) {
            continue;
        }
        const glm::dmat4 model(target.model);
        const double determinant = glm::determinant(model);
        if (!std::isfinite(determinant) || determinant == 0.0) {
            continue;
        }
        const glm::dmat4 inverse = glm::inverse(model);
        const PickRay local{glm::dvec3(inverse * glm::dvec4(ray.nearPoint, 1.0)),
                            glm::dvec3(inverse * glm::dvec4(ray.displacement, 0.0))};
        if (!intersectsBounds(local, target.bounds, closest)) {
            continue;
        }
        const double winding = determinant > 0.0 ? 1.0 : -1.0;
        const auto& mesh = *target.mesh;
        for (std::size_t corner = 0; corner < mesh.indices.size(); corner += 3) {
            const auto distance = frontHit(local, mesh.positions[mesh.indices[corner]],
                                           mesh.positions[mesh.indices[corner + 1]],
                                           mesh.positions[mesh.indices[corner + 2]], winding);
            if (distance && *distance >= 0.0 && *distance < closest) {
                closest = *distance;
                hit = target.entity;
            }
        }
    }
    return hit;
}

} // namespace editor
