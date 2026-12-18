#include <cad/geometry_api.h>
#include <cad/stage.h>

#include <cmath>
#include <cstdio>
#include <numbers>

namespace {

int failures = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

bool near(double a, double b, double eps = 1e-9) {
    return std::fabs(a - b) <= eps;
}

void testObjects() {
    cad::Stage s;
    CHECK(cad::isDefaultStage(s));
    const int cam = cad::addCamera(s);
    const int light = cad::addLight(s, cad::LightType::Spot);
    CHECK(cam == 1 && light == 2);
    CHECK(s.activeCamera == cam);
    const int cam2 = cad::addCamera(s);
    CHECK(cam2 == 3 && s.activeCamera == cam);
    CHECK(!cad::isDefaultStage(s));
    CHECK(cad::findLight(s, light)->type == cad::LightType::Spot);
    CHECK(cad::validateStage(s, {}).empty());
    CHECK(cad::removeCamera(s, cam));
    CHECK(s.activeCamera == cam2);
    CHECK(cad::removeCamera(s, cam2));
    CHECK(s.activeCamera == 0);
    CHECK(!cad::removeCamera(s, 99));
    CHECK(cad::removeLight(s, light));
    CHECK(cad::isDefaultStage(s));

    for (int i = 0; i < cad::kMaxLights; ++i)
        CHECK(cad::addLight(s, cad::LightType::Point) != 0);
    CHECK(cad::addLight(s, cad::LightType::Point) == 0);
    for (int i = 0; i < cad::kMaxCameras; ++i)
        CHECK(cad::addCamera(s) != 0);
    CHECK(cad::addCamera(s) == 0);
}

void testAim() {
    // Kamera di (0,-10,0) menatap titik asal: arah pandang +Y, atas = +Z.
    const auto m = cad::objectMatrix({0, -10, 0}, {0, 0, 0}, true, {0, 0, 0});
    CHECK(near(-m[8], 0) && near(-m[9], 1) && near(-m[10], 0));
    CHECK(near(m[4], 0) && near(m[5], 0) && near(m[6], 1));
    CHECK(near(m[0], 1) && near(m[1], 0) && near(m[2], 0));
    CHECK(near(m[13], -10));

    // Menatap lurus ke bawah tidak merusak basis.
    const auto down = cad::objectMatrix({0, 0, 5}, {0, 0, 0}, true, {0, 0, 0});
    CHECK(near(-down[10], -1));
    CHECK(near(down[0] * down[0] + down[1] * down[1] + down[2] * down[2], 1.0));

    // Tanpa aim: Rx(90) membuat -Z menjadi +Y.
    const auto rx = cad::objectMatrix({0, 0, 0}, {90, 0, 0}, false, {});
    CHECK(near(-rx[8], 0) && near(-rx[9], 1, 1e-9) && near(-rx[10], 0, 1e-9));

    // Posisi = target jatuh kembali ke rotasi.
    const auto same = cad::objectMatrix({1, 1, 1}, {0, 0, 0}, true, {1, 1, 1});
    CHECK(near(same[10], 1));
}

void testPose() {
    cad::Stage s;
    cad::addLight(s, cad::LightType::Directional);
    cad::addLight(s, cad::LightType::Point);
    s.lights[0].aim = false;
    s.lights[0].rotation = {0, 0, 0};
    s.lights[1].enabled = false;
    s.ambient = 0.5;
    s.ambientColor = {1, 0.5, 0};
    const cad::StagePose pose = cad::evaluateStage(s, {}, 0);
    CHECK(pose.lights.size() == 1);
    CHECK(near(pose.lights[0].direction[2], -1));
    CHECK(near(pose.ambient[0], 0.5) && near(pose.ambient[1], 0.25) && near(pose.ambient[2], 0));
}

void testBoneFollow() {
    cad::Document d;
    const int bone = cad::addBone(d.animation, 0);
    cad::Bone* b = cad::findBone(d.animation, bone);
    cad::Keyframe a;
    a.frame = 0;
    cad::Keyframe c;
    c.frame = 10;
    c.pose.position = {0, 0, 7};
    cad::setKey(*b, a);
    cad::setKey(*b, c);

    const int cam = cad::addCamera(d.stage);
    d.stage.cameras[0].bone = bone;
    d.stage.cameras[0].aim = false;
    d.stage.cameras[0].position = {1, 2, 3};
    const cad::StagePose atStart = cad::evaluateStage(d.stage, d.animation, 0);
    const cad::StagePose atEnd = cad::evaluateStage(d.stage, d.animation, 10);
    CHECK(atStart.cameras[0].id == cam);
    CHECK(near(atStart.cameras[0].world[14], 3));
    CHECK(near(atEnd.cameras[0].world[14], 10));
    CHECK(near(atEnd.cameras[0].world[12], 1));

    CHECK(cad::validateStage(d.stage, d.animation).empty());
    cad::removeBone(d.animation, bone);
    CHECK(!cad::validateStage(d.stage, d.animation).empty());
    CHECK(cad::dropMissingStageBones(d.stage, d.animation));
    CHECK(d.stage.cameras[0].bone == 0);
    CHECK(cad::validateStage(d.stage, d.animation).empty());
}

void testValidate() {
    cad::Stage s;
    cad::addCamera(s);
    cad::addLight(s, cad::LightType::Spot);
    s.cameras[0].fov = 0;
    CHECK(!cad::validateStage(s, {}).empty());
    s.cameras[0].fov = 45;
    s.cameras[0].nearClip = 5;
    s.cameras[0].farClip = 1;
    CHECK(!cad::validateStage(s, {}).empty());
    s.cameras[0].farClip = 100;
    s.lights[0].spotBlend = 2;
    CHECK(!cad::validateStage(s, {}).empty());
    s.lights[0].spotBlend = 0.5;
    s.lights[0].color = {-1, 0, 0};
    CHECK(!cad::validateStage(s, {}).empty());
    s.lights[0].color = {1, 1, 1};
    s.lights[0].position[0] = std::nan("");
    CHECK(!cad::validateStage(s, {}).empty());
    s.lights[0].position[0] = 0;
    s.activeCamera = 42;
    CHECK(!cad::validateStage(s, {}).empty());
    s.activeCamera = s.cameras[0].id;
    CHECK(cad::validateStage(s, {}).empty());
}

void testNavigate() {
    std::array<double, 3> position{10, 0, 0}, rotation{0, 0, 0}, target{0, 0, 0};
    cad::orbitPlacement(position, rotation, true, target, std::numbers::pi / 2, 0.0);
    CHECK(near(position[0], 0) && near(position[1], 10) && near(position[2], 0));
    cad::orbitPlacement(position, rotation, true, target, 0.0, 10.0);
    CHECK(position[2] < 10.0 && position[2] > 9.9);
    cad::dollyPlacement(position, rotation, true, target, 0.5);
    CHECK(near(std::hypot(position[0], position[1], position[2]), 5.0));
    const auto before = position;
    cad::panPlacement(position, rotation, true, target, 1.0, 0.0);
    CHECK(near(std::hypot(position[0] - before[0], position[1] - before[1], position[2] - before[2]), 1.0));
    CHECK(near(target[0], position[0] - before[0]));

    std::array<double, 3> p2{10, 0, 0}, r2{0, 0, 90}, t2{0, 0, 0};
    const auto m0 = cad::objectMatrix(p2, r2, false, t2);
    cad::orbitPlacement(p2, r2, false, t2, 0.3, 0.1);
    const auto m1 = cad::objectMatrix(p2, r2, false, t2);
    const double radius0 = 10.0;
    const std::array<double, 3> pivot{p2[0] - m1[8] * radius0, p2[1] - m1[9] * radius0, p2[2] - m1[10] * radius0};
    const std::array<double, 3> pivot0{10 - m0[8] * radius0, 0 - m0[9] * radius0, 0 - m0[10] * radius0};
    CHECK(near(pivot[0], pivot0[0]) && near(pivot[1], pivot0[1]) && near(pivot[2], pivot0[2]));
}

}  // namespace

int main() {
    testNavigate();
    testObjects();
    testAim();
    testPose();
    testBoneFollow();
    testValidate();
    if (failures == 0)
        std::puts("ok");
    return failures == 0 ? 0 : 1;
}
