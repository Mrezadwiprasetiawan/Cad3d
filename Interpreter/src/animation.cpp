#include <cad/animation.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cad {

namespace {

using Mat = std::array<double, 16>;

constexpr double kEpsilon = 1e-9;

Mat identity() {
    Mat m{};
    m[0] = m[5] = m[10] = m[15] = 1.0;
    return m;
}

Mat multiply(const Mat& a, const Mat& b) {
    Mat r{};
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row) {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k)
                sum += a[static_cast<std::size_t>(k * 4 + row)] * b[static_cast<std::size_t>(col * 4 + k)];
            r[static_cast<std::size_t>(col * 4 + row)] = sum;
        }
    return r;
}

Mat translation(const std::array<double, 3>& t) {
    Mat m = identity();
    m[12] = t[0];
    m[13] = t[1];
    m[14] = t[2];
    return m;
}

Mat scaling(const std::array<double, 3>& s) {
    Mat m = identity();
    m[0] = s[0];
    m[5] = s[1];
    m[10] = s[2];
    return m;
}

double radians(double degrees) {
    return degrees * std::numbers::pi / 180.0;
}

Mat rotation(const std::array<double, 3>& degrees) {
    const double cx = std::cos(radians(degrees[0])), sx = std::sin(radians(degrees[0]));
    const double cy = std::cos(radians(degrees[1])), sy = std::sin(radians(degrees[1]));
    const double cz = std::cos(radians(degrees[2])), sz = std::sin(radians(degrees[2]));
    Mat rx = identity(), ry = identity(), rz = identity();
    rx[5] = cx;
    rx[6] = sx;
    rx[9] = -sx;
    rx[10] = cx;
    ry[0] = cy;
    ry[2] = -sy;
    ry[8] = sy;
    ry[10] = cy;
    rz[0] = cz;
    rz[1] = sz;
    rz[4] = -sz;
    rz[5] = cz;
    return multiply(rz, multiply(ry, rx));
}

std::array<double, 3> transformPoint(const Mat& m, double x, double y, double z) {
    return {m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13],
            m[2] * x + m[6] * y + m[10] * z + m[14]};
}

double ease(double t, Interpolation mode) {
    switch (mode) {
    case Interpolation::Constant:
        return 0.0;
    case Interpolation::Smooth:
        return t * t * (3.0 - 2.0 * t);
    case Interpolation::Linear:
        break;
    }
    return t;
}

std::array<double, 3> mix(const std::array<double, 3>& a, const std::array<double, 3>& b, double t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

bool finite(const std::array<double, 3>& v) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

bool within(const std::array<double, 3>& v, double limit) {
    return finite(v) && std::abs(v[0]) <= limit && std::abs(v[1]) <= limit && std::abs(v[2]) <= limit;
}

}  // namespace

bool isDefaultAnimation(const Animation& animation) {
    const Animation base;
    return animation.bones.empty() && animation.armatures.empty() && animation.fps == base.fps && animation.frames == base.frames &&
           animation.loop == base.loop;
}

Bone* findBone(Animation& animation, int id) {
    for (Bone& bone : animation.bones)
        if (bone.id == id)
            return &bone;
    return nullptr;
}

const Bone* findBone(const Animation& animation, int id) {
    for (const Bone& bone : animation.bones)
        if (bone.id == id)
            return &bone;
    return nullptr;
}

int boneIndex(const Animation& animation, int id) {
    for (std::size_t i = 0; i < animation.bones.size(); ++i)
        if (animation.bones[i].id == id)
            return static_cast<int>(i);
    return -1;
}

bool isDescendant(const Animation& animation, int ancestor, int id) {
    int current = id;
    for (std::size_t guard = 0; guard <= animation.bones.size(); ++guard) {
        const Bone* bone = findBone(animation, current);
        if (!bone || bone->parent == 0)
            return false;
        if (bone->parent == ancestor)
            return true;
        current = bone->parent;
    }
    return false;
}

Armature* findArmature(Animation& animation, int id) {
    for (Armature& armature : animation.armatures)
        if (armature.id == id)
            return &armature;
    return nullptr;
}

const Armature* findArmature(const Animation& animation, int id) {
    for (const Armature& armature : animation.armatures)
        if (armature.id == id)
            return &armature;
    return nullptr;
}

namespace {

int createArmature(Animation& animation) {
    if (static_cast<int>(animation.armatures.size()) >= kMaxArmatures)
        return 0;
    int id = 1;
    for (const Armature& armature : animation.armatures)
        id = std::max(id, armature.id + 1);
    animation.armatures.push_back({id, "Armature " + std::to_string(id)});
    return id;
}

}  // namespace

int addBone(Animation& animation, int parent, int armature) {
    if (static_cast<int>(animation.bones.size()) >= kMaxBones)
        return 0;
    const Bone* parentBone = parent != 0 ? findBone(animation, parent) : nullptr;
    if (parent != 0 && !parentBone)
        return 0;
    int owner = parentBone ? parentBone->armature : armature;
    if (owner != 0 && !findArmature(animation, owner))
        return 0;
    if (owner == 0) {
        owner = animation.armatures.empty() ? createArmature(animation) : animation.armatures.front().id;
        if (owner == 0)
            return 0;
    }
    int id = 1;
    for (const Bone& bone : animation.bones)
        id = std::max(id, bone.id + 1);
    Bone bone;
    bone.id = id;
    bone.name = "Bone " + std::to_string(id);
    bone.parent = parent;
    bone.armature = owner;
    if (parentBone) {
        bone.length = parentBone->length;
        bone.restPosition = {0.0, 0.0, parentBone->length};
    }
    animation.bones.push_back(std::move(bone));
    return id;
}

int addArmature(Animation& animation) {
    if (static_cast<int>(animation.bones.size()) >= kMaxBones)
        return 0;
    const int id = createArmature(animation);
    if (id == 0)
        return 0;
    addBone(animation, 0, id);
    return id;
}

bool removeArmature(Animation& animation, int id) {
    if (!findArmature(animation, id))
        return false;
    std::erase_if(animation.bones, [&](const Bone& bone) { return bone.armature == id; });
    std::erase_if(animation.armatures, [&](const Armature& armature) { return armature.id == id; });
    return true;
}

bool normalizeArmatures(Animation& animation) {
    bool changed = false;
    int fallback = animation.armatures.empty() ? 0 : animation.armatures.front().id;
    for (Bone& bone : animation.bones) {
        if (bone.armature != 0 || bone.parent != 0)
            continue;
        if (fallback == 0)
            fallback = createArmature(animation);
        bone.armature = fallback;
        changed = true;
    }
    for (std::size_t pass = 0; pass <= animation.bones.size(); ++pass) {
        bool progressed = false;
        for (Bone& bone : animation.bones) {
            if (bone.armature != 0 || bone.parent == 0)
                continue;
            const Bone* parent = findBone(animation, bone.parent);
            if (parent && parent->armature != 0) {
                bone.armature = parent->armature;
                progressed = changed = true;
            }
        }
        if (!progressed)
            break;
    }
    return changed;
}

bool removeBone(Animation& animation, int id) {
    if (!findBone(animation, id))
        return false;
    std::vector<int> doomed{id};
    for (const Bone& bone : animation.bones)
        if (isDescendant(animation, id, bone.id))
            doomed.push_back(bone.id);
    std::erase_if(animation.bones, [&](const Bone& bone) {
        return std::find(doomed.begin(), doomed.end(), bone.id) != doomed.end();
    });
    return true;
}

bool setBoneParent(Animation& animation, int id, int parent) {
    Bone* bone = findBone(animation, id);
    if (!bone)
        return false;
    if (parent != 0 && (!findBone(animation, parent) || parent == id || isDescendant(animation, id, parent)))
        return false;
    bone->parent = parent;
    if (parent != 0) {
        const int owner = findBone(animation, parent)->armature;
        bone->armature = owner;
        for (Bone& other : animation.bones)
            if (isDescendant(animation, id, other.id))
                other.armature = owner;
    }
    return true;
}

BonePose sampleBone(const Bone& bone, double frame) {
    const std::vector<Keyframe>& keys = bone.keys;
    if (keys.empty())
        return {};
    if (frame <= keys.front().frame)
        return keys.front().pose;
    if (frame >= keys.back().frame)
        return keys.back().pose;
    std::size_t next = 1;
    while (next < keys.size() && keys[next].frame <= frame)
        ++next;
    const Keyframe& a = keys[next - 1];
    const Keyframe& b = keys[next];
    const double span = b.frame - a.frame;
    const double t = span > kEpsilon ? ease((frame - a.frame) / span, a.interpolation) : 0.0;
    BonePose out;
    out.position = mix(a.pose.position, b.pose.position, t);
    out.rotation = mix(a.pose.rotation, b.pose.rotation, t);
    out.scale = mix(a.pose.scale, b.pose.scale, t);
    return out;
}

const Keyframe* findKey(const Bone& bone, double frame) {
    for (const Keyframe& key : bone.keys)
        if (std::abs(key.frame - frame) < kEpsilon)
            return &key;
    return nullptr;
}

void setKey(Bone& bone, const Keyframe& key) {
    for (Keyframe& existing : bone.keys)
        if (std::abs(existing.frame - key.frame) < kEpsilon) {
            existing = key;
            existing.frame = key.frame;
            return;
        }
    const auto at = std::lower_bound(bone.keys.begin(), bone.keys.end(), key,
                                     [](const Keyframe& a, const Keyframe& b) { return a.frame < b.frame; });
    bone.keys.insert(at, key);
}

bool removeKey(Bone& bone, double frame) {
    const auto at = std::find_if(bone.keys.begin(), bone.keys.end(),
                                 [&](const Keyframe& key) { return std::abs(key.frame - frame) < kEpsilon; });
    if (at == bone.keys.end())
        return false;
    bone.keys.erase(at);
    return true;
}

namespace {

std::vector<PoseBone> evaluate(const Animation& animation, double frame, bool rest);

}  // namespace

std::vector<PoseBone> evaluatePose(const Animation& animation, double frame) {
    return evaluate(animation, frame, false);
}

std::vector<PoseBone> evaluateRestPose(const Animation& animation) {
    return evaluate(animation, 0.0, true);
}

namespace {

std::vector<PoseBone> evaluate(const Animation& animation, double frame, bool restOnly) {
    const std::size_t count = animation.bones.size();
    std::vector<PoseBone> result(count);
    std::vector<int> state(count, 0);  // 0 belum, 1 sedang dihitung, 2 selesai

    const auto compute = [&](auto&& self, std::size_t index) -> void {
        if (state[index] == 2)
            return;
        state[index] = 1;
        const Bone& bone = animation.bones[index];
        Mat parentWorld = identity();
        int parentIndex = bone.parent != 0 ? boneIndex(animation, bone.parent) : -1;
        if (parentIndex >= 0 && state[static_cast<std::size_t>(parentIndex)] == 1)
            parentIndex = -1;
        if (parentIndex >= 0) {
            self(self, static_cast<std::size_t>(parentIndex));
            parentWorld = result[static_cast<std::size_t>(parentIndex)].world;
        }
        const BonePose pose = restOnly ? BonePose{} : sampleBone(bone, frame);
        const Mat rest = multiply(translation(bone.restPosition), rotation(bone.restRotation));
        const Mat local = multiply(translation(pose.position), multiply(rotation(pose.rotation), scaling(pose.scale)));
        PoseBone& out = result[index];
        out.parent = parentIndex;
        out.world = multiply(parentWorld, multiply(rest, local));
        out.head = transformPoint(out.world, 0.0, 0.0, 0.0);
        out.tail = transformPoint(out.world, 0.0, 0.0, bone.length);
        state[index] = 2;
    };
    for (std::size_t i = 0; i < count; ++i)
        compute(compute, i);
    return result;
}

bool invert(const Mat& m, Mat& out) {
    Mat inv;
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] +
             m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] -
             m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] +
             m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] -
              m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] -
             m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] +
             m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] -
             m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] +
              m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] +
             m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] -
             m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] +
              m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] -
              m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] -
             m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] +
             m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] -
              m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] +
              m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    const double det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (!std::isfinite(det) || std::abs(det) < 1e-12)
        return false;
    for (double& v : inv)
        v /= det;
    out = inv;
    return true;
}

}  // namespace

bool invertMatrix(const std::array<double, 16>& m, std::array<double, 16>& out) {
    return invert(m, out);
}

std::vector<std::array<double, 16>> boneDeltas(const Animation& animation, double frame) {
    const std::vector<PoseBone> posed = evaluate(animation, frame, false);
    const std::vector<PoseBone> rest = evaluate(animation, frame, true);
    std::vector<std::array<double, 16>> deltas(animation.bones.size(), identity());
    for (std::size_t i = 0; i < deltas.size(); ++i) {
        Mat inverse;
        if (invert(rest[i].world, inverse))
            deltas[i] = multiply(posed[i].world, inverse);
    }
    return deltas;
}

std::string validateAnimation(const Animation& animation) {
    if (!(animation.fps > 0.0 && animation.fps <= 240.0))
        return "fps harus antara 0 dan 240";
    if (animation.frames < 1 || animation.frames > 100000)
        return "jumlah frame harus antara 1 dan 100000";
    if (static_cast<int>(animation.bones.size()) > kMaxBones)
        return "terlalu banyak bone";
    if (static_cast<int>(animation.armatures.size()) > kMaxArmatures)
        return "terlalu banyak armature";
    for (std::size_t i = 0; i < animation.armatures.size(); ++i) {
        if (animation.armatures[i].id <= 0)
            return "armature: id harus positif";
        for (std::size_t j = 0; j < i; ++j)
            if (animation.armatures[j].id == animation.armatures[i].id)
                return "armature " + std::to_string(animation.armatures[i].id) + ": id ganda";
    }
    for (std::size_t i = 0; i < animation.bones.size(); ++i) {
        const Bone& bone = animation.bones[i];
        const std::string where = "bone " + std::to_string(bone.id) + ": ";
        if (!findArmature(animation, bone.armature))
            return where + "armature tidak ada";
        if (bone.parent != 0) {
            const Bone* parent = findBone(animation, bone.parent);
            if (parent && parent->armature != bone.armature)
                return where + "armature berbeda dari induknya";
        }
        if (bone.id <= 0)
            return where + "id harus positif";
        for (std::size_t j = 0; j < i; ++j)
            if (animation.bones[j].id == bone.id)
                return where + "id ganda";
        if (bone.parent != 0 && bone.parent == bone.id)
            return where + "induk adalah dirinya sendiri";
        if (bone.parent != 0 && !findBone(animation, bone.parent))
            return where + "induk tidak ada";
        if (!within(bone.restPosition, 1e6) || !within(bone.restRotation, 3600.0))
            return where + "pose istirahat di luar rentang";
        if (!(bone.length > 0.0 && bone.length <= 1e6))
            return where + "panjang harus antara 0 dan 1e6";
        double last = -1.0;
        for (const Keyframe& key : bone.keys) {
            if (!std::isfinite(key.frame) || key.frame < 0.0 || key.frame > 1e6)
                return where + "frame kunci di luar rentang";
            if (key.frame <= last)
                return where + "kunci harus berurutan dengan frame unik";
            last = key.frame;
            if (!within(key.pose.position, 1e6) || !within(key.pose.rotation, 3600.0) || !within(key.pose.scale, 1e6))
                return where + "pose kunci di luar rentang";
            const int mode = static_cast<int>(key.interpolation);
            if (mode < 0 || mode > 2)
                return where + "interpolasi tidak dikenal";
        }
    }
    for (const Bone& bone : animation.bones)
        if (isDescendant(animation, bone.id, bone.id))
            return "bone " + std::to_string(bone.id) + ": rantai induk berputar";
    return {};
}

}  // namespace cad
