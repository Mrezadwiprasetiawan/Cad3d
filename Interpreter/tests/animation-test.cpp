#include <cad/animation.h>

#include <cmath>
#include <cstdio>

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

void testBones() {
    cad::Animation a;
    CHECK(cad::isDefaultAnimation(a));
    const int root = cad::addBone(a, 0);
    const int child = cad::addBone(a, root);
    const int grand = cad::addBone(a, child);
    CHECK(root == 1 && child == 2 && grand == 3);
    CHECK(!cad::isDefaultAnimation(a));
    CHECK(cad::addBone(a, 99) == 0);
    CHECK(cad::findBone(a, child)->restPosition[2] == a.bones[0].length);
    CHECK(cad::isDescendant(a, root, grand));
    CHECK(!cad::isDescendant(a, grand, root));
    CHECK(!cad::setBoneParent(a, root, grand));
    CHECK(!cad::setBoneParent(a, root, root));
    CHECK(cad::setBoneParent(a, grand, root));
    CHECK(cad::findBone(a, grand)->parent == root);
    CHECK(cad::validateAnimation(a).empty());
    CHECK(cad::removeBone(a, child));
    CHECK(a.bones.size() == 2);
    CHECK(cad::removeBone(a, root));
    CHECK(a.bones.empty());
    CHECK(!cad::removeBone(a, root));
}

void testSampling() {
    cad::Bone b;
    CHECK(cad::sampleBone(b, 5).scale[0] == 1.0);
    cad::Keyframe k0;
    k0.frame = 0;
    cad::Keyframe k1;
    k1.frame = 10;
    k1.pose.position = {10, 0, 0};
    k1.pose.rotation = {0, 0, 90};
    cad::Keyframe k2;
    k2.frame = 20;
    k2.pose.position = {10, 20, 0};
    cad::setKey(b, k2);
    cad::setKey(b, k0);
    cad::setKey(b, k1);
    CHECK(b.keys.size() == 3 && b.keys[0].frame == 0 && b.keys[1].frame == 10 && b.keys[2].frame == 20);
    CHECK(near(cad::sampleBone(b, 5).position[0], 5.0));
    CHECK(near(cad::sampleBone(b, 5).rotation[2], 45.0));
    CHECK(near(cad::sampleBone(b, -3).position[0], 0.0));
    CHECK(near(cad::sampleBone(b, 99).position[1], 20.0));
    CHECK(near(cad::sampleBone(b, 15).position[1], 10.0));
    b.keys[0].interpolation = cad::Interpolation::Constant;
    CHECK(near(cad::sampleBone(b, 5).position[0], 0.0));
    b.keys[0].interpolation = cad::Interpolation::Smooth;
    CHECK(near(cad::sampleBone(b, 2.5).position[0], 10.0 * (0.25 * 0.25 * (3 - 0.5))));
    cad::Keyframe replaced = k1;
    replaced.pose.position = {1, 1, 1};
    cad::setKey(b, replaced);
    CHECK(b.keys.size() == 3 && b.keys[1].pose.position[0] == 1.0);
    CHECK(cad::findKey(b, 10) != nullptr && cad::findKey(b, 11) == nullptr);
    CHECK(cad::removeKey(b, 10) && !cad::removeKey(b, 10) && b.keys.size() == 2);
}

void testPose() {
    cad::Animation a;
    const int root = cad::addBone(a, 0);
    const int child = cad::addBone(a, root);
    a.bones[0].length = 10;
    a.bones[1].restPosition = {0, 0, 10};
    a.bones[1].length = 5;
    auto pose = cad::evaluatePose(a, 0);
    CHECK(pose.size() == 2 && pose[0].parent == -1 && pose[1].parent == 0);
    CHECK(near(pose[0].tail[2], 10) && near(pose[1].head[2], 10) && near(pose[1].tail[2], 15));

    cad::Keyframe key;
    key.frame = 0;
    key.pose.rotation = {90, 0, 0};
    cad::setKey(*cad::findBone(a, root), key);
    pose = cad::evaluatePose(a, 3);
    CHECK(near(pose[0].tail[1], -10) && near(pose[0].tail[2], 0, 1e-9));
    CHECK(near(pose[1].head[1], -10) && near(pose[1].tail[1], -15));

    cad::Keyframe move;
    move.frame = 0;
    move.pose.position = {3, 0, 0};
    cad::setKey(*cad::findBone(a, child), move);
    pose = cad::evaluatePose(a, 0);
    CHECK(near(pose[1].head[0], 3));
    (void)child;
}

void testValidate() {
    cad::Animation a;
    cad::addBone(a, 0);
    cad::addBone(a, 1);
    CHECK(cad::validateAnimation(a).empty());
    cad::Animation b = a;
    b.bones[1].parent = 9;
    CHECK(!cad::validateAnimation(b).empty());
    b = a;
    b.bones[0].parent = 2;
    CHECK(!cad::validateAnimation(b).empty());
    b = a;
    b.bones[1].id = 1;
    CHECK(!cad::validateAnimation(b).empty());
    b = a;
    b.fps = 0;
    CHECK(!cad::validateAnimation(b).empty());
    b = a;
    b.frames = 0;
    CHECK(!cad::validateAnimation(b).empty());
    b = a;
    b.bones[0].length = std::nan("");
    CHECK(!cad::validateAnimation(b).empty());
    b = a;
    cad::Keyframe k;
    k.frame = 5;
    b.bones[0].keys = {k, k};
    CHECK(!cad::validateAnimation(b).empty());
    b = a;
    b.bones[0].parent = 1;
    CHECK(!cad::validateAnimation(b).empty());
    // pose tetap terhitung walau ada siklus (tidak menggantung)
    cad::Animation cyc = a;
    cyc.bones[0].parent = 2;
    CHECK(cad::evaluatePose(cyc, 0).size() == 2);
}

void apply(const std::array<double, 16>& m, double x, double y, double z, double out[3]) {
    out[0] = m[0] * x + m[4] * y + m[8] * z + m[12];
    out[1] = m[1] * x + m[5] * y + m[9] * z + m[13];
    out[2] = m[2] * x + m[6] * y + m[10] * z + m[14];
}

void testDeltas() {
    cad::Animation a;
    cad::addBone(a, 0);
    a.bones[0].restPosition = {5, 0, 0};
    auto deltas = cad::boneDeltas(a, 0);
    CHECK(deltas.size() == 1);
    double p[3];
    apply(deltas[0], 5, 0, 10, p);
    CHECK(near(p[0], 5) && near(p[1], 0) && near(p[2], 10));

    cad::Keyframe key;
    key.frame = 0;
    key.pose.rotation = {90, 0, 0};
    cad::setKey(a.bones[0], key);
    deltas = cad::boneDeltas(a, 0);
    apply(deltas[0], 5, 0, 10, p);
    CHECK(near(p[0], 5) && near(p[1], -10) && near(p[2], 0));
    apply(deltas[0], 5, 0, 0, p);
    CHECK(near(p[0], 5) && near(p[1], 0) && near(p[2], 0));

    const int child = cad::addBone(a, 1);
    (void)child;
    deltas = cad::boneDeltas(a, 0);
    CHECK(deltas.size() == 2);
    apply(deltas[1], 5, 0, 10, p);
    CHECK(near(p[0], 5) && near(p[1], -10) && near(p[2], 0));

    cad::Animation scaled;
    cad::addBone(scaled, 0);
    cad::Keyframe flat;
    flat.pose.scale = {0, 1, 1};
    cad::setKey(scaled.bones[0], flat);
    CHECK(cad::boneDeltas(scaled, 0).size() == 1);
}

}  // namespace

int main() {
    testBones();
    testSampling();
    testPose();
    testValidate();
    testDeltas();
    if (failures == 0)
        std::puts("animation-test: OK");
    return failures == 0 ? 0 : 1;
}
