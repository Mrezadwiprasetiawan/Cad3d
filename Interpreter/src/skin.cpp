#include <cad/skin.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <unordered_map>

namespace cad {

namespace {

using Mat = std::array<double, 16>;

double segmentDistance(const std::array<double, 3>& p, const std::array<double, 3>& a, const std::array<double, 3>& b) {
    const double abx = b[0] - a[0], aby = b[1] - a[1], abz = b[2] - a[2];
    const double length2 = abx * abx + aby * aby + abz * abz;
    double t = 0.0;
    if (length2 > 1e-18)
        t = std::clamp(((p[0] - a[0]) * abx + (p[1] - a[1]) * aby + (p[2] - a[2]) * abz) / length2, 0.0, 1.0);
    const double dx = p[0] - (a[0] + abx * t), dy = p[1] - (a[1] + aby * t), dz = p[2] - (a[2] + abz * t);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

std::array<double, 3> worldPoint(const float* t, const float* p) {
    return {t[0] * p[0] + t[4] * p[1] + t[8] * p[2] + t[12], t[1] * p[0] + t[5] * p[1] + t[9] * p[2] + t[13],
            t[2] * p[0] + t[6] * p[1] + t[10] * p[2] + t[14]};
}

void normalize(VertexInfluences& list) {
    std::sort(list.begin(), list.end(), [](const Influence& a, const Influence& b) { return a.weight > b.weight; });
    if (list.size() > static_cast<std::size_t>(kMaxInfluences))
        list.resize(kMaxInfluences);
    std::erase_if(list, [](const Influence& i) { return !(i.weight > 1e-4f); });
    float sum = 0.0f;
    for (const Influence& i : list)
        sum += i.weight;
    if (sum <= 0.0f) {
        list.clear();
        return;
    }
    for (Influence& i : list)
        i.weight /= sum;
}

}  // namespace

bool skinOverridesApply(const Mesh& mesh, const Skin& skin) {
    return !skin.overrides.empty() && skin.vertexCount == static_cast<int>(mesh.positions.size() / 3);
}

std::vector<VertexInfluences> computeInfluences(const Mesh& mesh, const float transform[16], const Animation& animation,
                                                const Skin& skin) {
    const std::size_t count = mesh.positions.size() / 3;
    std::vector<VertexInfluences> result(count);
    const std::vector<PoseBone> rest = evaluateRestPose(animation);
    struct Segment {
        int id;
        std::array<double, 3> head, tail;
    };
    std::vector<Segment> segments;
    for (std::size_t i = 0; i < animation.bones.size() && i < rest.size(); ++i)
        if (animation.bones[i].armature == skin.armature)
            segments.push_back({animation.bones[i].id, rest[i].head, rest[i].tail});
    if (segments.empty())
        return {};

    const double sharpness = std::clamp(skin.sharpness, kMinSharpness, kMaxSharpness);
    for (std::size_t v = 0; v < count; ++v) {
        const std::array<double, 3> point = worldPoint(transform, mesh.positions.data() + v * 3);
        VertexInfluences& list = result[v];
        double nearest = 1e300;
        for (const Segment& s : segments)
            nearest = std::min(nearest, segmentDistance(point, s.head, s.tail));
        const double floor = std::max(nearest, 1e-6);
        for (const Segment& s : segments) {
            const double d = std::max(segmentDistance(point, s.head, s.tail), 1e-6);
            list.push_back({s.id, static_cast<float>(std::pow(floor / d, sharpness))});
        }
        normalize(list);
    }

    if (skinOverridesApply(mesh, skin)) {
        for (const SkinVertex& o : skin.overrides) {
            if (o.vertex < 0 || static_cast<std::size_t>(o.vertex) >= count)
                continue;
            VertexInfluences list;
            for (const Influence& i : o.weights)
                if (std::any_of(segments.begin(), segments.end(), [&](const Segment& s) { return s.id == i.bone; }))
                    list.push_back(i);
            normalize(list);
            if (!list.empty())
                result[static_cast<std::size_t>(o.vertex)] = std::move(list);
        }
    }
    return result;
}

std::size_t influenceSignature(const Animation& animation, const Skin& skin, std::size_t vertexCount) {
    std::size_t seed = 0x9e3779b97f4a7c15ULL;
    const auto mix = [&](double value) {
        seed ^= std::hash<double>{}(value) + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
    };
    mix(skin.armature);
    mix(skin.sharpness);
    mix(static_cast<double>(vertexCount));
    mix(skin.vertexCount);
    for (const Bone& bone : animation.bones) {
        if (bone.armature != skin.armature)
            continue;
        mix(bone.id);
        mix(bone.parent);
        mix(bone.length);
        for (double v : bone.restPosition)
            mix(v);
        for (double v : bone.restRotation)
            mix(v);
    }
    for (const SkinVertex& o : skin.overrides) {
        mix(o.vertex);
        for (const Influence& i : o.weights) {
            mix(i.bone);
            mix(i.weight);
        }
    }
    return seed;
}

VertexInfluences assignInfluence(const VertexInfluences& current, int bone, double weight) {
    weight = std::clamp(weight, 0.0, 1.0);
    VertexInfluences out;
    float others = 0.0f;
    for (const Influence& i : current)
        if (i.bone != bone)
            others += i.weight;
    for (const Influence& i : current) {
        if (i.bone == bone)
            continue;
        const float share = others > 1e-6f ? i.weight / others : 0.0f;
        out.push_back({i.bone, static_cast<float>((1.0 - weight) * share)});
    }
    out.push_back({bone, static_cast<float>(weight)});
    normalize(out);
    return out;
}

std::vector<float> skinPositions(const Mesh& mesh, const float transform[16], const std::vector<VertexInfluences>& influences,
                                 const Animation& animation, const std::vector<std::array<double, 16>>& deltas) {
    std::vector<float> out = mesh.positions;
    const std::size_t count = mesh.positions.size() / 3;
    if (influences.size() != count)
        return out;
    Mat model{};
    for (std::size_t i = 0; i < 16; ++i)
        model[i] = transform[i];
    Mat inverse;
    if (!invertMatrix(model, inverse))
        return out;
    std::unordered_map<int, std::size_t> index;
    for (std::size_t i = 0; i < animation.bones.size(); ++i)
        index[animation.bones[i].id] = i;

    for (std::size_t v = 0; v < count; ++v) {
        const VertexInfluences& list = influences[v];
        if (list.empty())
            continue;
        const std::array<double, 3> world = worldPoint(transform, mesh.positions.data() + v * 3);
        double x = 0, y = 0, z = 0, total = 0;
        for (const Influence& i : list) {
            const auto it = index.find(i.bone);
            if (it == index.end() || it->second >= deltas.size())
                continue;
            const Mat& d = deltas[it->second];
            x += i.weight * (d[0] * world[0] + d[4] * world[1] + d[8] * world[2] + d[12]);
            y += i.weight * (d[1] * world[0] + d[5] * world[1] + d[9] * world[2] + d[13]);
            z += i.weight * (d[2] * world[0] + d[6] * world[1] + d[10] * world[2] + d[14]);
            total += i.weight;
        }
        if (total <= 1e-6)
            continue;
        x /= total;
        y /= total;
        z /= total;
        out[v * 3] = static_cast<float>(inverse[0] * x + inverse[4] * y + inverse[8] * z + inverse[12]);
        out[v * 3 + 1] = static_cast<float>(inverse[1] * x + inverse[5] * y + inverse[9] * z + inverse[13]);
        out[v * 3 + 2] = static_cast<float>(inverse[2] * x + inverse[6] * y + inverse[10] * z + inverse[14]);
    }
    return out;
}

void setSkinOverride(Skin& skin, int vertexCount, int vertex, const VertexInfluences& weights) {
    if (skin.vertexCount != vertexCount) {
        skin.overrides.clear();
        skin.vertexCount = vertexCount;
    }
    const auto at = std::lower_bound(skin.overrides.begin(), skin.overrides.end(), vertex,
                                     [](const SkinVertex& o, int v) { return o.vertex < v; });
    const bool exists = at != skin.overrides.end() && at->vertex == vertex;
    if (weights.empty()) {
        if (exists)
            skin.overrides.erase(at);
        return;
    }
    if (exists)
        at->weights = weights;
    else
        skin.overrides.insert(at, SkinVertex{vertex, weights});
}

}  // namespace cad
