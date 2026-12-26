#include "viewport/Picking.hpp"

#include "engine/camera/Camera.hpp"
#include "engine/core/Uuid.hpp"

#include <glm/ext/matrix_transform.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <limits>
#include <vector>

namespace {

namespace math = engine::math;
using engine::geometry::MeshData;
using engine::scene::EntityId;

const MeshData kFace{.positions = {{0, 0, 0}, {2, 0, 0}, {0, 2, 0}},
                     .colors = std::vector<math::Vec4>(3, math::Vec4{1.0F}),
                     .normals = {},
                     .uvs = {},
                     .indices = {0, 1, 2}};

const EntityId kFirst{engine::core::UuidGenerator{1}.next()};
const EntityId kSecond{engine::core::UuidGenerator{2}.next()};

editor::PickMesh triangle(EntityId entity, const math::Mat4& model = math::Mat4{1.0F})
{
    return {entity, model, &kFace, {{0, 0, 0}, {2, 2, 0}}};
}

editor::PickRay downZ(double x, double y)
{
    return {{x, y, 4.0}, {0.0, 0.0, -8.0}};
}

math::Mat4 alongZ(float z)
{
    return glm::translate(math::Mat4{1.0F}, {0, 0, z});
}

} // namespace

TEST_CASE("Viewport pixels map to the drawn camera at display scales 100, 150 and 200 percent",
          "[editor][picking]")
{
    for (const float scale : {1.0F, 1.5F, 2.0F}) {
        CAPTURE(scale);
        const editor::ViewportRect rect{159, 93, 601, 301};
        const engine::camera::Camera camera{.position = {2, 3, 5},
                                            .verticalFovRadians = 1.57079633F,
                                            .nearPlane = 0.5F,
                                            .farPlane = 80.0F};
        const editor::PickView view{
            rect, rect,
            engine::camera::projectionMatrix(camera, engine::camera::aspectRatio(601, 301)) *
                engine::camera::viewMatrix(camera)};
        const auto center = editor::viewportRay(view, {459.0F / scale, 243.0F / scale}, scale);
        REQUIRE(center);
        CHECK(center->nearPoint.x == Catch::Approx(2));
        CHECK(center->nearPoint.y == Catch::Approx(3));
        CHECK(center->nearPoint.z == Catch::Approx(4.5));
        CHECK(center->displacement.x == Catch::Approx(0).margin(1.0e-5));
        CHECK(center->displacement.y == Catch::Approx(0).margin(1.0e-5));
        CHECK(center->displacement.z == Catch::Approx(-79.5).margin(0.002));
        const auto upperRight = editor::viewportRay(view, {609.0F / scale, 168.0F / scale}, scale);
        REQUIRE(upperRight);
        CHECK(upperRight->nearPoint.x == Catch::Approx(2.0 + 150.0 / 301.0));
        CHECK(upperRight->nearPoint.y == Catch::Approx(3.0 + 75.0 / 301.0));
        CHECK_FALSE(editor::viewportRay(view, {760.0F / scale, 243.0F / scale}, scale));
        CHECK_FALSE(editor::viewportRay(view, {459.0F / scale, 92.0F / scale}, scale));
    }
}

TEST_CASE("The pick ray requires both the viewport and its visible clip", "[editor][picking]")
{
    const editor::PickView view{{100, 120, 300, 240}, {125, 120, 275, 200}, math::Mat4{1.0F}};
    CHECK_FALSE(editor::viewportRay(view, {124, 120}, 1.0F));
    CHECK_FALSE(editor::viewportRay(view, {150, 320}, 1.0F));
    CHECK(editor::viewportRay(view, {125, 120}, 1.0F));
    CHECK(editor::viewportRay(view, {399, 319}, 1.0F));
    CHECK_FALSE(editor::viewportRay(view, {180, 125}, 0.0F));
    CHECK_FALSE(editor::viewportRay(view, {180, 125}, std::numeric_limits<float>::infinity()));
    CHECK_FALSE(editor::viewportRay({}, {0, 0}, 1.0F));
    const editor::PickView singular{view.viewport, view.clip, math::Mat4{0.0F}};
    CHECK_FALSE(editor::viewportRay(singular, {180, 125}, 1.0F));
}

TEST_CASE("Picking checks triangles, faces and the camera's depth range", "[editor][picking]")
{
    auto targets = std::array{triangle(kFirst)};
    CHECK(editor::pickEntity(downZ(0.5, 0.5), targets) == kFirst);
    CHECK(editor::pickEntity(downZ(1.0, 1.0), targets) == kFirst);
    CHECK(
        editor::pickEntity(downZ(1.5, 1.5), targets).isNull()); // In the box but off the triangle.
    CHECK(editor::pickEntity(downZ(-0.5, 0.5), targets).isNull()); // Parallel to a missed slab.
    const editor::PickRay backFace{{0.5, 0.5, -4.0}, {0.0, 0.0, 8.0}};
    CHECK(editor::pickEntity(backFace, targets).isNull());
    const editor::PickRay coplanar{{0.5, 0.5, 0.0}, {2.0, 0.0, 0.0}};
    CHECK(editor::pickEntity(coplanar, targets).isNull());
    targets.front().model = alongZ(4.1F);
    CHECK(editor::pickEntity(downZ(0.5, 0.5), targets).isNull());
    targets.front().model = alongZ(-4.1F);
    CHECK(editor::pickEntity(downZ(0.5, 0.5), targets).isNull());
    targets.front().model = alongZ(4.0F);
    CHECK(editor::pickEntity(downZ(0.5, 0.5), targets) == kFirst);
}

TEST_CASE("The nearest drawn triangle wins across rotated and non-uniformly scaled meshes",
          "[editor][picking]")
{
    const math::Mat4 rotated = glm::rotate(alongZ(-2.0F), 0.61F, math::Vec3{1, 0, 0});
    const auto farMesh = triangle(kFirst, glm::scale(rotated, {1, 1, 0.01F}));
    auto closeMesh = triangle(kSecond, glm::scale(alongZ(1.0F), {2, 0.75F, 50}));
    CHECK(editor::pickEntity(downZ(0.3, 0.4), std::array{farMesh, closeMesh}) == kSecond);
    CHECK(editor::pickEntity(downZ(0.3, 0.4), std::array{closeMesh, farMesh}) == kSecond);
    CHECK(editor::pickEntity(downZ(0.3, 0.4), std::array{farMesh}) == kFirst);
    closeMesh.mesh = nullptr;
    CHECK(editor::pickEntity(downZ(0.3, 0.4), std::array{closeMesh, farMesh}) == kFirst);
    CHECK(editor::pickEntity(downZ(0.3, 0.4), std::array{closeMesh}).isNull());
    const auto tied = triangle(kSecond, farMesh.model);
    CHECK(editor::pickEntity(downZ(0.3, 0.4), std::array{farMesh, tied}) == kFirst);
}

TEST_CASE("Mirrored meshes keep the rendered winding and singular transforms are skipped",
          "[editor][picking]")
{
    const auto mirroredFacingAway = triangle(kFirst, glm::scale(alongZ(0), {-1, 1, 1}));
    CHECK(editor::pickEntity(downZ(-0.5, 0.5), std::array{mirroredFacingAway}).isNull());
    const auto mirroredFacingCamera = triangle(kFirst, glm::scale(alongZ(0), {1, 1, -1}));
    CHECK(editor::pickEntity(downZ(0.5, 0.5), std::array{mirroredFacingCamera}) == kFirst);
    const auto singular = triangle(kFirst, glm::scale(alongZ(0), {0, 1, 1}));
    CHECK(editor::pickEntity(downZ(0, 0.5), std::array{singular}).isNull());
}
