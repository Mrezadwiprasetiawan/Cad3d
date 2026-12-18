#include <cad/stage.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

namespace cad {

namespace {

using Mat = std::array<double, 16>;
using Vec = std::array<double, 3>;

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

double radians(double degrees) {
    return degrees * std::numbers::pi / 180.0;
}

Vec cross(const Vec& a, const Vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

double length(const Vec& v) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

Vec normalized(const Vec& v) {
    const double l = length(v);
    return l > 0.0 ? Vec{v[0] / l, v[1] / l, v[2] / l} : Vec{0.0, 0.0, 0.0};
}

Mat fromAxes(const Vec& x, const Vec& y, const Vec& z, const Vec& t) {
    Mat m = identity();
    for (std::size_t i = 0; i < 3; ++i) {
        m[i] = x[i];
        m[4 + i] = y[i];
        m[8 + i] = z[i];
        m[12 + i] = t[i];
    }
    return m;
}

Mat eulerMatrix(const Vec& degrees, const Vec& position) {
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
    Mat m = multiply(rz, multiply(ry, rx));
    m[12] = position[0];
    m[13] = position[1];
    m[14] = position[2];
    return m;
}

bool finite(const Vec& v) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

int nextId(const Stage& stage) {
    int id = 0;
    for (const CameraObject& c : stage.cameras)
        id = std::max(id, c.id);
    for (const Light& l : stage.lights)
        id = std::max(id, l.id);
    return id + 1;
}

}  // namespace

bool isDefaultStage(const Stage& stage) {
    const Stage fresh;
    return stage.cameras.empty() && stage.lights.empty() && stage.activeCamera == 0 &&
           stage.ambientColor == fresh.ambientColor && stage.ambient == fresh.ambient;
}

CameraObject* findCamera(Stage& stage, int id) {
    for (CameraObject& c : stage.cameras)
        if (c.id == id)
            return &c;
    return nullptr;
}

const CameraObject* findCamera(const Stage& stage, int id) {
    for (const CameraObject& c : stage.cameras)
        if (c.id == id)
            return &c;
    return nullptr;
}

Light* findLight(Stage& stage, int id) {
    for (Light& l : stage.lights)
        if (l.id == id)
            return &l;
    return nullptr;
}

const Light* findLight(const Stage& stage, int id) {
    for (const Light& l : stage.lights)
        if (l.id == id)
            return &l;
    return nullptr;
}

int addCamera(Stage& stage) {
    if (static_cast<int>(stage.cameras.size()) >= kMaxCameras)
        return 0;
    CameraObject camera;
    camera.id = nextId(stage);
    stage.cameras.push_back(camera);
    if (stage.activeCamera == 0)
        stage.activeCamera = camera.id;
    return camera.id;
}

int addLight(Stage& stage, LightType type) {
    if (static_cast<int>(stage.lights.size()) >= kMaxLights)
        return 0;
    Light light;
    light.id = nextId(stage);
    light.type = type;
    if (type == LightType::Directional)
        light.position = {0.0, 0.0, 60.0};
    stage.lights.push_back(light);
    return light.id;
}

bool removeCamera(Stage& stage, int id) {
    const auto it = std::find_if(stage.cameras.begin(), stage.cameras.end(),
                                 [id](const CameraObject& c) { return c.id == id; });
    if (it == stage.cameras.end())
        return false;
    stage.cameras.erase(it);
    if (stage.activeCamera == id)
        stage.activeCamera = stage.cameras.empty() ? 0 : stage.cameras.front().id;
    return true;
}

bool removeLight(Stage& stage, int id) {
    const auto it = std::find_if(stage.lights.begin(), stage.lights.end(), [id](const Light& l) { return l.id == id; });
    if (it == stage.lights.end())
        return false;
    stage.lights.erase(it);
    return true;
}

bool dropMissingStageBones(Stage& stage, const Animation& animation) {
    bool changed = false;
    for (CameraObject& c : stage.cameras)
        if (c.bone != 0 && !findBone(animation, c.bone)) {
            c.bone = 0;
            changed = true;
        }
    for (Light& l : stage.lights)
        if (l.bone != 0 && !findBone(animation, l.bone)) {
            l.bone = 0;
            changed = true;
        }
    return changed;
}

std::array<double, 16> objectMatrix(const std::array<double, 3>& position, const std::array<double, 3>& rotation,
                                    bool aim, const std::array<double, 3>& target) {
    if (aim) {
        const Vec forward = normalized({target[0] - position[0], target[1] - position[1], target[2] - position[2]});
        if (length(forward) > 0.0) {
            Vec up{0.0, 0.0, 1.0};
            if (std::abs(forward[2]) > 0.9999)
                up = {0.0, 1.0, 0.0};
            const Vec right = normalized(cross(forward, up));
            const Vec cameraUp = cross(right, forward);
            return fromAxes(right, cameraUp, {-forward[0], -forward[1], -forward[2]}, position);
        }
    }
    return eulerMatrix(rotation, position);
}

namespace {

Vec eulerFromMatrix(const Mat& m) {
    const double sy = std::clamp(-m[2], -1.0, 1.0);
    const double y = std::asin(sy);
    double x, z;
    if (std::abs(sy) < 0.999999) {
        x = std::atan2(m[6], m[10]);
        z = std::atan2(m[1], m[0]);
    } else {
        x = 0.0;
        z = std::atan2(-m[4], m[5]);
    }
    const double deg = 180.0 / std::numbers::pi;
    return {x * deg, y * deg, z * deg};
}

}  // namespace

void orbitPlacement(std::array<double, 3>& position, std::array<double, 3>& rotation, bool aim,
                    std::array<double, 3>& target, double yaw, double pitch) {
    Vec pivot = target;
    if (!aim) {
        const Mat m = eulerMatrix(rotation, position);
        const double distance = std::max(length({position[0] - target[0], position[1] - target[1], position[2] - target[2]}), 1.0);
        pivot = {position[0] - m[8] * distance, position[1] - m[9] * distance, position[2] - m[10] * distance};
    }
    const Vec offset{position[0] - pivot[0], position[1] - pivot[1], position[2] - pivot[2]};
    const double radius = length(offset);
    if (radius < 1e-9)
        return;
    constexpr double kMaxElevation = 89.0 * std::numbers::pi / 180.0;
    const double azimuth = std::atan2(offset[1], offset[0]) + yaw;
    const double elevation = std::clamp(std::asin(std::clamp(offset[2] / radius, -1.0, 1.0)) + pitch, -kMaxElevation, kMaxElevation);
    position = {pivot[0] + radius * std::cos(elevation) * std::cos(azimuth),
                pivot[1] + radius * std::cos(elevation) * std::sin(azimuth), pivot[2] + radius * std::sin(elevation)};
    if (!aim)
        rotation = eulerFromMatrix(objectMatrix(position, rotation, true, pivot));
}

void panPlacement(std::array<double, 3>& position, const std::array<double, 3>& rotation, bool aim,
                  std::array<double, 3>& target, double right, double up) {
    const Mat m = objectMatrix(position, rotation, aim, target);
    for (std::size_t i = 0; i < 3; ++i) {
        const double d = m[i] * right + m[4 + i] * up;
        position[i] += d;
        if (aim)
            target[i] += d;
    }
}

void dollyPlacement(std::array<double, 3>& position, const std::array<double, 3>& rotation, bool aim,
                    const std::array<double, 3>& target, double factor) {
    if (aim) {
        for (std::size_t i = 0; i < 3; ++i)
            position[i] = target[i] + (position[i] - target[i]) * factor;
        return;
    }
    const Mat m = eulerMatrix(rotation, position);
    const double distance = std::max(length({position[0] - target[0], position[1] - target[1], position[2] - target[2]}), 1.0);
    for (std::size_t i = 0; i < 3; ++i)
        position[i] += -m[8 + i] * distance * (1.0 - factor);
}

StagePose evaluateStage(const Stage& stage, const Animation& animation, double frame) {
    StagePose pose;
    const std::vector<Mat> deltas = animation.bones.empty() ? std::vector<Mat>{} : boneDeltas(animation, frame);
    const auto follow = [&](const Mat& base, int bone) {
        if (bone == 0)
            return base;
        const int index = boneIndex(animation, bone);
        if (index < 0 || static_cast<std::size_t>(index) >= deltas.size())
            return base;
        return multiply(deltas[static_cast<std::size_t>(index)], base);
    };

    for (const CameraObject& c : stage.cameras) {
        CameraPose p;
        p.id = c.id;
        p.world = follow(objectMatrix(c.position, c.rotation, c.aim, c.target), c.bone);
        p.fov = c.fov;
        p.nearClip = c.nearClip;
        p.farClip = c.farClip;
        p.aspect = c.height > 0 ? static_cast<double>(c.width) / c.height : 16.0 / 9.0;
        pose.cameras.push_back(p);
    }
    for (const Light& l : stage.lights) {
        if (!l.enabled)
            continue;
        const Mat world = follow(objectMatrix(l.position, l.rotation, l.aim, l.target), l.bone);
        LightPose p;
        p.id = l.id;
        p.type = l.type;
        p.position = {world[12], world[13], world[14]};
        p.direction = normalized({-world[8], -world[9], -world[10]});
        p.color = l.color;
        p.intensity = l.intensity;
        p.range = l.range;
        p.spotAngle = l.spotAngle;
        p.spotBlend = l.spotBlend;
        pose.lights.push_back(p);
    }
    for (std::size_t i = 0; i < 3; ++i)
        pose.ambient[i] = stage.ambientColor[i] * stage.ambient;
    return pose;
}

std::string validateStage(const Stage& stage, const Animation& animation) {
    if (static_cast<int>(stage.cameras.size()) > kMaxCameras)
        return "jumlah kamera melebihi batas";
    if (static_cast<int>(stage.lights.size()) > kMaxLights)
        return "jumlah cahaya melebihi batas";
    std::set<int> ids;
    const auto checkId = [&](int id) { return id > 0 && ids.insert(id).second; };
    const auto checkBone = [&](int bone) { return bone == 0 || findBone(animation, bone) != nullptr; };

    for (const CameraObject& c : stage.cameras) {
        if (!checkId(c.id))
            return "id kamera tidak valid atau ganda";
        if (!finite(c.position) || !finite(c.rotation) || !finite(c.target))
            return "nilai kamera bukan angka berhingga";
        if (!(c.fov > 0.0 && c.fov < 180.0))
            return "fov kamera harus di antara 0 dan 180";
        if (!(c.nearClip > 0.0 && c.farClip > c.nearClip && std::isfinite(c.farClip)))
            return "jarak dekat/jauh kamera tidak valid";
        if (c.width < 1 || c.height < 1 || c.width > 16384 || c.height > 16384)
            return "resolusi kamera tidak valid";
        if (!checkBone(c.bone))
            return "kamera menunjuk bone yang tidak ada";
    }
    for (const Light& l : stage.lights) {
        if (!checkId(l.id))
            return "id cahaya tidak valid atau ganda";
        if (!finite(l.position) || !finite(l.rotation) || !finite(l.target) || !finite(l.color))
            return "nilai cahaya bukan angka berhingga";
        if (l.color[0] < 0.0 || l.color[1] < 0.0 || l.color[2] < 0.0)
            return "warna cahaya tidak boleh negatif";
        if (!(l.intensity >= 0.0 && std::isfinite(l.intensity)))
            return "intensitas cahaya tidak valid";
        if (!(l.range >= 0.0 && std::isfinite(l.range)))
            return "jangkauan cahaya tidak valid";
        if (!(l.spotAngle > 0.0 && l.spotAngle <= 180.0))
            return "sudut spot harus di antara 0 dan 180";
        if (!(l.spotBlend >= 0.0 && l.spotBlend <= 1.0))
            return "blend spot harus di antara 0 dan 1";
        if (!checkBone(l.bone))
            return "cahaya menunjuk bone yang tidak ada";
    }
    if (stage.activeCamera != 0 && !findCamera(stage, stage.activeCamera))
        return "kamera aktif tidak ada";
    if (!finite(stage.ambientColor) || !(stage.ambient >= 0.0 && std::isfinite(stage.ambient)))
        return "cahaya ambient tidak valid";
    return {};
}

}  // namespace cad
