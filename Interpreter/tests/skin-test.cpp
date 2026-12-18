#include <cad/animation.h>
#include <cad/blocks.h>
#include <cad/geometry_api.h>
#include <cad/skin.h>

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

bool near(double a, double b, double eps = 1e-4) {
    return std::fabs(a - b) <= eps;
}

bool same(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::fabs(a[i] - b[i]) > 1e-4f)
            return false;
    return true;
}

const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

cad::Mesh strip() {
    cad::Mesh mesh;
    for (int i = 0; i <= 10; ++i) {
        mesh.positions.insert(mesh.positions.end(), {1.0f, 0.0f, static_cast<float>(i)});
    }
    return mesh;
}

void testArmatures() {
    cad::Animation a;
    const int first = cad::addArmature(a);
    const int second = cad::addArmature(a);
    CHECK(first == 1 && second == 2 && a.bones.size() == 2);
    CHECK(a.bones[0].armature == 1 && a.bones[1].armature == 2);
    const int child = cad::addBone(a, a.bones[1].id);
    CHECK(cad::findBone(a, child)->armature == 2);
    CHECK(cad::validateAnimation(a).empty());
    CHECK(cad::setBoneParent(a, child, a.bones[0].id));
    CHECK(cad::findBone(a, child)->armature == 1);
    CHECK(cad::removeArmature(a, 1));
    CHECK(a.bones.size() == 1 && a.armatures.size() == 1);

    cad::Animation legacy;
    legacy.bones.push_back({});
    legacy.bones[0].id = 1;
    legacy.bones.push_back({});
    legacy.bones[1].id = 2;
    legacy.bones[1].parent = 1;
    CHECK(!cad::validateAnimation(legacy).empty());
    CHECK(cad::normalizeArmatures(legacy));
    CHECK(cad::validateAnimation(legacy).empty());
    CHECK(legacy.bones[1].armature == legacy.bones[0].armature);
}

void testWeights() {
    cad::Animation a;
    const int armature = cad::addArmature(a);
    cad::Bone& lower = a.bones[0];
    lower.length = 5.0;
    const int upperId = cad::addBone(a, lower.id);
    cad::Bone* upper = cad::findBone(a, upperId);
    upper->length = 5.0;
    const int lowerId = a.bones[0].id;

    cad::Skin skin;
    skin.armature = armature;
    const cad::Mesh mesh = strip();
    const auto weights = cad::computeInfluences(mesh, kIdentity, a, skin);
    CHECK(weights.size() == 11);
    const auto weightOf = [&](std::size_t v, int bone) {
        for (const cad::Influence& i : weights[v])
            if (i.bone == bone)
                return static_cast<double>(i.weight);
        return 0.0;
    };
    CHECK(weightOf(0, lowerId) > 0.99);
    CHECK(weightOf(10, upperId) > 0.99);
    CHECK(near(weightOf(5, lowerId), 0.5, 0.01) && near(weightOf(5, upperId), 0.5, 0.01));
    CHECK(weightOf(3, lowerId) > weightOf(3, upperId));

    cad::Skin soft = skin;
    soft.sharpness = 1.0;
    const auto softer = cad::computeInfluences(mesh, kIdentity, a, soft);
    double mix = 0.0;
    for (const cad::Influence& i : softer[2])
        if (i.bone == upperId)
            mix = i.weight;
    CHECK(mix > 0.0 && mix > weightOf(2, upperId));

    const auto changed = cad::assignInfluence(weights[0], upperId, 0.25);
    float sum = 0;
    for (const cad::Influence& i : changed)
        sum += i.weight;
    CHECK(near(sum, 1.0));
    bool found = false;
    for (const cad::Influence& i : changed)
        if (i.bone == upperId) {
            found = true;
            CHECK(near(i.weight, 0.25));
        }
    CHECK(found);

    cad::setSkinOverride(skin, 11, 0, cad::assignInfluence(weights[0], upperId, 1.0));
    const auto overridden = cad::computeInfluences(mesh, kIdentity, a, skin);
    double w = 0;
    for (const cad::Influence& i : overridden[0])
        if (i.bone == upperId)
            w = i.weight;
    CHECK(near(w, 1.0));
    CHECK(overridden[1] == weights[1]);

    cad::Skin stale = skin;
    stale.vertexCount = 99;
    const auto ignored = cad::computeInfluences(mesh, kIdentity, a, stale);
    CHECK(ignored[0] == weights[0]);

    cad::setSkinOverride(skin, 11, 0, {});
    CHECK(skin.overrides.empty());
    CHECK(cad::influenceSignature(a, skin, 11) == cad::influenceSignature(a, skin, 11));
    cad::Skin other = skin;
    other.sharpness = 5.0;
    CHECK(cad::influenceSignature(a, skin, 11) != cad::influenceSignature(a, other, 11));
}

void testDeform() {
    cad::Animation a;
    const int armature = cad::addArmature(a);
    a.bones[0].length = 5.0;
    const int upperId = cad::addBone(a, a.bones[0].id);
    cad::findBone(a, upperId)->length = 5.0;
    cad::Keyframe key;
    key.frame = 10;
    key.pose.rotation = {0, 90, 0};
    cad::setKey(*cad::findBone(a, upperId), key);
    cad::Keyframe zero;
    zero.frame = 0;
    cad::setKey(*cad::findBone(a, upperId), zero);

    cad::Skin skin;
    skin.armature = armature;
    const cad::Mesh mesh = strip();
    const auto influences = cad::computeInfluences(mesh, kIdentity, a, skin);

    auto deformed = cad::skinPositions(mesh, kIdentity, influences, a, cad::boneDeltas(a, 0));
    CHECK(same(deformed, mesh.positions));

    deformed = cad::skinPositions(mesh, kIdentity, influences, a, cad::boneDeltas(a, 10));
    CHECK(near(deformed[0], 1.0, 0.2) && near(deformed[2], 0, 0.2));
    CHECK(deformed[10 * 3 + 0] > 4.0 && deformed[10 * 3 + 2] < 5.0 && deformed[10 * 3 + 2] > 3.5);
    CHECK(deformed[8 * 3 + 0] > 2.0);
    CHECK(near(deformed[2 * 3 + 0], 1.0, 0.5));

    float moved[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const auto stillRest = cad::skinPositions(mesh, moved, cad::computeInfluences(mesh, moved, a, skin), a, cad::boneDeltas(a, 0));
    CHECK(same(stillRest, mesh.positions));

    cad::Document doc;
    doc.blocks.push_back(cad::makeBlock("cube"));
    doc.blocks[0].skin.armature = armature;
    doc.blocks[0].bone = upperId;
    doc.animation = a;
    CHECK(cad::dropMissingBones(doc));
    CHECK(doc.blocks[0].bone == 0 && doc.blocks[0].skin.armature == armature);
    doc.animation.armatures.clear();
    doc.animation.bones.clear();
    CHECK(cad::dropMissingBones(doc));
    CHECK(doc.blocks[0].skin.armature == 0);
}

}  // namespace

int main() {
    testArmatures();
    testWeights();
    testDeform();
    if (failures == 0)
        std::puts("ok");
    return failures == 0 ? 0 : 1;
}
