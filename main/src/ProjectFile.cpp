#include <algorithm>
#include <app/ProjectFile.h>

#include <cad/blocks.h>
#include <cad/mesh_ops.h>
#include <cad/skin.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace app {

namespace {

constexpr int kVersion = 1;
constexpr int kMaxDepth = 64;
constexpr quint32 kMaxMeshBytes = 512u * 1024u * 1024u;

QString encode(const void* data, std::size_t bytes) {
    const QByteArray raw(static_cast<const char*>(data), static_cast<qsizetype>(bytes));
    return QString::fromLatin1(qCompress(raw, 6).toBase64());
}

bool decode(const QString& text, QByteArray& out) {
    const QByteArray packed = QByteArray::fromBase64(text.toLatin1());
    if (packed.size() < 4)
        return false;
    const auto* b = reinterpret_cast<const unsigned char*>(packed.constData());
    const quint32 expected = (quint32(b[0]) << 24) | (quint32(b[1]) << 16) | (quint32(b[2]) << 8) | quint32(b[3]);
    if (expected > kMaxMeshBytes)
        return false;
    out = qUncompress(packed);
    return out.size() == static_cast<qsizetype>(expected);
}

QJsonArray valuesToJson(const std::vector<double>& values) {
    QJsonArray array;
    for (const double v : values)
        array.append(v);
    return array;
}

bool valuesFromJson(const QJsonValue& value, std::vector<double>& out) {
    if (!value.isArray())
        return false;
    out.clear();
    for (const QJsonValue item : value.toArray()) {
        if (!item.isDouble())
            return false;
        out.push_back(item.toDouble());
    }
    return true;
}


QJsonArray vec3ToJson(const std::array<double, 3>& v) {
    return QJsonArray{v[0], v[1], v[2]};
}

bool vec3FromJson(const QJsonValue& value, std::array<double, 3>& out) {
    if (!value.isArray())
        return false;
    const QJsonArray array = value.toArray();
    if (array.size() != 3)
        return false;
    for (int i = 0; i < 3; ++i) {
        if (!array.at(i).isDouble())
            return false;
        out[static_cast<std::size_t>(i)] = array.at(i).toDouble();
    }
    return true;
}

QJsonObject skinToJson(const cad::Skin& skin) {
    QJsonObject o;
    o.insert(QStringLiteral("armature"), skin.armature);
    o.insert(QStringLiteral("sharpness"), skin.sharpness);
    if (!skin.overrides.empty()) {
        o.insert(QStringLiteral("vertexCount"), skin.vertexCount);
        QJsonArray overrides;
        for (const cad::SkinVertex& v : skin.overrides) {
            QJsonArray weights;
            for (const cad::Influence& i : v.weights)
                weights.append(QJsonArray{i.bone, static_cast<double>(i.weight)});
            overrides.append(QJsonObject{{QStringLiteral("vertex"), v.vertex}, {QStringLiteral("weights"), weights}});
        }
        o.insert(QStringLiteral("overrides"), overrides);
    }
    return o;
}

bool skinFromJson(const QJsonValue& value, cad::Skin& skin, QString* error) {
    const auto fail = [&](const QString& message) {
        if (error)
            *error = QStringLiteral("skin tidak valid: ") + message;
        return false;
    };
    if (!value.isObject())
        return fail(QStringLiteral("bukan objek"));
    const QJsonObject o = value.toObject();
    skin = cad::Skin{};
    skin.armature = std::max(0, o.value(QStringLiteral("armature")).toInt(0));
    skin.sharpness = o.value(QStringLiteral("sharpness")).toDouble(3.0);
    if (!std::isfinite(skin.sharpness))
        return fail(QStringLiteral("sharpness bukan angka"));
    skin.sharpness = std::clamp(skin.sharpness, cad::kMinSharpness, cad::kMaxSharpness);
    if (!o.contains(QStringLiteral("overrides")))
        return true;
    const double count = o.value(QStringLiteral("vertexCount")).toDouble(-1.0);
    if (!(count >= 0.0 && count <= 1e8) || !o.value(QStringLiteral("overrides")).isArray())
        return fail(QStringLiteral("override cacat"));
    skin.vertexCount = static_cast<int>(count);
    int last = -1;
    for (const QJsonValue item : o.value(QStringLiteral("overrides")).toArray()) {
        if (!item.isObject() || !item.toObject().value(QStringLiteral("weights")).isArray())
            return fail(QStringLiteral("override cacat"));
        const QJsonObject v = item.toObject();
        const double vertex = v.value(QStringLiteral("vertex")).toDouble(-1.0);
        if (!(vertex > last && vertex < skin.vertexCount))
            return fail(QStringLiteral("indeks vertex override tidak berurutan atau di luar rentang"));
        last = static_cast<int>(vertex);
        cad::SkinVertex entry;
        entry.vertex = last;
        const QJsonArray weights = v.value(QStringLiteral("weights")).toArray();
        if (weights.size() > cad::kMaxInfluences)
            return fail(QStringLiteral("terlalu banyak bobot pada satu vertex"));
        for (const QJsonValue w : weights) {
            const QJsonArray pair = w.toArray();
            if (pair.size() != 2 || !pair.at(0).isDouble() || !pair.at(1).isDouble())
                return fail(QStringLiteral("bobot cacat"));
            const double weight = pair.at(1).toDouble();
            if (!(weight >= 0.0 && weight <= 1.0))
                return fail(QStringLiteral("bobot di luar 0..1"));
            entry.weights.push_back({std::max(0, pair.at(0).toInt(0)), static_cast<float>(weight)});
        }
        skin.overrides.push_back(std::move(entry));
    }
    return true;
}

QJsonObject animationToJson(const cad::Animation& animation) {
    QJsonObject root;
    QJsonArray armatures;
    for (const cad::Armature& armature : animation.armatures)
        armatures.append(QJsonObject{{QStringLiteral("id"), armature.id},
                                     {QStringLiteral("name"), QString::fromStdString(armature.name)}});
    root.insert(QStringLiteral("armatures"), armatures);
    root.insert(QStringLiteral("fps"), animation.fps);
    root.insert(QStringLiteral("frames"), animation.frames);
    root.insert(QStringLiteral("loop"), animation.loop);
    QJsonArray bones;
    for (const cad::Bone& bone : animation.bones) {
        QJsonObject b;
        b.insert(QStringLiteral("id"), bone.id);
        b.insert(QStringLiteral("name"), QString::fromStdString(bone.name));
        b.insert(QStringLiteral("parent"), bone.parent);
        b.insert(QStringLiteral("armature"), bone.armature);
        b.insert(QStringLiteral("restPosition"), vec3ToJson(bone.restPosition));
        b.insert(QStringLiteral("restRotation"), vec3ToJson(bone.restRotation));
        b.insert(QStringLiteral("length"), bone.length);
        QJsonArray keys;
        for (const cad::Keyframe& key : bone.keys) {
            QJsonObject k;
            k.insert(QStringLiteral("frame"), key.frame);
            k.insert(QStringLiteral("position"), vec3ToJson(key.pose.position));
            k.insert(QStringLiteral("rotation"), vec3ToJson(key.pose.rotation));
            k.insert(QStringLiteral("scale"), vec3ToJson(key.pose.scale));
            k.insert(QStringLiteral("interpolation"), static_cast<int>(key.interpolation));
            keys.append(k);
        }
        b.insert(QStringLiteral("keys"), keys);
        bones.append(b);
    }
    root.insert(QStringLiteral("bones"), bones);
    return root;
}

bool animationFromJson(const QJsonValue& value, cad::Animation& out, QString* error) {
    const auto fail = [&](const QString& message) {
        if (error)
            *error = QStringLiteral("animasi tidak valid: ") + message;
        return false;
    };
    if (!value.isObject())
        return fail(QStringLiteral("bukan objek"));
    const QJsonObject root = value.toObject();
    cad::Animation result;
    if (!root.value(QStringLiteral("fps")).isDouble() || !root.value(QStringLiteral("frames")).isDouble() ||
        !root.value(QStringLiteral("bones")).isArray())
        return fail(QStringLiteral("fps, frames, atau bones tidak ada"));
    result.fps = root.value(QStringLiteral("fps")).toDouble();
    result.frames = root.value(QStringLiteral("frames")).toInt(0);
    result.loop = root.value(QStringLiteral("loop")).toBool(true);
    if (root.contains(QStringLiteral("armatures"))) {
        if (!root.value(QStringLiteral("armatures")).isArray())
            return fail(QStringLiteral("armatures bukan array"));
        for (const QJsonValue item : root.value(QStringLiteral("armatures")).toArray()) {
            if (!item.isObject())
                return fail(QStringLiteral("armature bukan objek"));
            cad::Armature armature;
            armature.id = item.toObject().value(QStringLiteral("id")).toInt(0);
            armature.name = item.toObject().value(QStringLiteral("name")).toString().toStdString();
            result.armatures.push_back(std::move(armature));
        }
    }
    for (const QJsonValue item : root.value(QStringLiteral("bones")).toArray()) {
        if (!item.isObject())
            return fail(QStringLiteral("bone bukan objek"));
        const QJsonObject b = item.toObject();
        cad::Bone bone;
        bone.id = b.value(QStringLiteral("id")).toInt(0);
        bone.name = b.value(QStringLiteral("name")).toString().toStdString();
        bone.parent = b.value(QStringLiteral("parent")).toInt(0);
        bone.armature = b.value(QStringLiteral("armature")).toInt(0);
        if (!vec3FromJson(b.value(QStringLiteral("restPosition")), bone.restPosition) ||
            !vec3FromJson(b.value(QStringLiteral("restRotation")), bone.restRotation) ||
            !b.value(QStringLiteral("length")).isDouble() || !b.value(QStringLiteral("keys")).isArray())
            return fail(QStringLiteral("bone cacat"));
        bone.length = b.value(QStringLiteral("length")).toDouble();
        for (const QJsonValue keyValue : b.value(QStringLiteral("keys")).toArray()) {
            if (!keyValue.isObject())
                return fail(QStringLiteral("kunci bukan objek"));
            const QJsonObject k = keyValue.toObject();
            cad::Keyframe key;
            if (!k.value(QStringLiteral("frame")).isDouble() ||
                !vec3FromJson(k.value(QStringLiteral("position")), key.pose.position) ||
                !vec3FromJson(k.value(QStringLiteral("rotation")), key.pose.rotation) ||
                !vec3FromJson(k.value(QStringLiteral("scale")), key.pose.scale))
                return fail(QStringLiteral("kunci cacat"));
            key.frame = k.value(QStringLiteral("frame")).toDouble();
            key.interpolation = static_cast<cad::Interpolation>(k.value(QStringLiteral("interpolation")).toInt(0));
            bone.keys.push_back(key);
        }
        result.bones.push_back(std::move(bone));
    }
    cad::normalizeArmatures(result);
    const std::string problem = cad::validateAnimation(result);
    if (!problem.empty())
        return fail(QString::fromStdString(problem));
    out = std::move(result);
    return true;
}

QJsonObject stageToJson(const cad::Stage& stage) {
    QJsonObject root;
    root.insert(QStringLiteral("activeCamera"), stage.activeCamera);
    root.insert(QStringLiteral("ambientColor"), vec3ToJson(stage.ambientColor));
    root.insert(QStringLiteral("ambient"), stage.ambient);
    QJsonArray cameras;
    for (const cad::CameraObject& c : stage.cameras) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), c.id);
        o.insert(QStringLiteral("name"), QString::fromStdString(c.name));
        o.insert(QStringLiteral("position"), vec3ToJson(c.position));
        o.insert(QStringLiteral("rotation"), vec3ToJson(c.rotation));
        o.insert(QStringLiteral("aim"), c.aim);
        o.insert(QStringLiteral("target"), vec3ToJson(c.target));
        o.insert(QStringLiteral("fov"), c.fov);
        o.insert(QStringLiteral("near"), c.nearClip);
        o.insert(QStringLiteral("far"), c.farClip);
        o.insert(QStringLiteral("width"), c.width);
        o.insert(QStringLiteral("height"), c.height);
        if (c.bone != 0)
            o.insert(QStringLiteral("bone"), c.bone);
        cameras.append(o);
    }
    root.insert(QStringLiteral("cameras"), cameras);
    QJsonArray lights;
    for (const cad::Light& l : stage.lights) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), l.id);
        o.insert(QStringLiteral("name"), QString::fromStdString(l.name));
        o.insert(QStringLiteral("type"), static_cast<int>(l.type));
        o.insert(QStringLiteral("position"), vec3ToJson(l.position));
        o.insert(QStringLiteral("rotation"), vec3ToJson(l.rotation));
        o.insert(QStringLiteral("aim"), l.aim);
        o.insert(QStringLiteral("target"), vec3ToJson(l.target));
        o.insert(QStringLiteral("color"), vec3ToJson(l.color));
        o.insert(QStringLiteral("intensity"), l.intensity);
        o.insert(QStringLiteral("range"), l.range);
        o.insert(QStringLiteral("spotAngle"), l.spotAngle);
        o.insert(QStringLiteral("spotBlend"), l.spotBlend);
        o.insert(QStringLiteral("enabled"), l.enabled);
        if (l.bone != 0)
            o.insert(QStringLiteral("bone"), l.bone);
        lights.append(o);
    }
    root.insert(QStringLiteral("lights"), lights);
    return root;
}

bool stageFromJson(const QJsonValue& value, const cad::Animation& animation, cad::Stage& out, QString* error) {
    const auto fail = [&](const QString& message) {
        if (error)
            *error = QStringLiteral("scene tidak valid: ") + message;
        return false;
    };
    if (!value.isObject())
        return fail(QStringLiteral("bukan objek"));
    const QJsonObject root = value.toObject();
    cad::Stage result;
    bool ok = true;
    const auto number = [&](const QJsonObject& o, const char* key, double& target) {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined())
            return;
        if (!v.isDouble())
            ok = false;
        else
            target = v.toDouble();
    };
    const auto integer = [&](const QJsonObject& o, const char* key, int& target) {
        double d = target;
        number(o, key, d);
        target = static_cast<int>(std::clamp(d, -1e9, 1e9));
    };
    const auto vec = [&](const QJsonObject& o, const char* key, std::array<double, 3>& target) {
        const QJsonValue v = o.value(QLatin1String(key));
        if (!v.isUndefined() && !vec3FromJson(v, target))
            ok = false;
    };
    const auto flag = [&](const QJsonObject& o, const char* key, bool& target) {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined())
            return;
        if (!v.isBool())
            ok = false;
        else
            target = v.toBool();
    };

    integer(root, "activeCamera", result.activeCamera);
    vec(root, "ambientColor", result.ambientColor);
    number(root, "ambient", result.ambient);
    if (!root.value(QStringLiteral("cameras")).isArray() || !root.value(QStringLiteral("lights")).isArray())
        return fail(QStringLiteral("cameras atau lights tidak ada"));
    for (const QJsonValue item : root.value(QStringLiteral("cameras")).toArray()) {
        if (!item.isObject())
            return fail(QStringLiteral("kamera bukan objek"));
        const QJsonObject o = item.toObject();
        cad::CameraObject c;
        integer(o, "id", c.id);
        c.name = o.value(QStringLiteral("name")).toString().toStdString();
        vec(o, "position", c.position);
        vec(o, "rotation", c.rotation);
        flag(o, "aim", c.aim);
        vec(o, "target", c.target);
        number(o, "fov", c.fov);
        number(o, "near", c.nearClip);
        number(o, "far", c.farClip);
        integer(o, "width", c.width);
        integer(o, "height", c.height);
        integer(o, "bone", c.bone);
        result.cameras.push_back(std::move(c));
    }
    for (const QJsonValue item : root.value(QStringLiteral("lights")).toArray()) {
        if (!item.isObject())
            return fail(QStringLiteral("cahaya bukan objek"));
        const QJsonObject o = item.toObject();
        cad::Light l;
        integer(o, "id", l.id);
        l.name = o.value(QStringLiteral("name")).toString().toStdString();
        int type = static_cast<int>(l.type);
        integer(o, "type", type);
        if (type < 0 || type > 2)
            return fail(QStringLiteral("jenis cahaya tidak dikenal"));
        l.type = static_cast<cad::LightType>(type);
        vec(o, "position", l.position);
        vec(o, "rotation", l.rotation);
        flag(o, "aim", l.aim);
        vec(o, "target", l.target);
        vec(o, "color", l.color);
        number(o, "intensity", l.intensity);
        number(o, "range", l.range);
        number(o, "spotAngle", l.spotAngle);
        number(o, "spotBlend", l.spotBlend);
        flag(o, "enabled", l.enabled);
        integer(o, "bone", l.bone);
        result.lights.push_back(std::move(l));
    }
    if (!ok)
        return fail(QStringLiteral("tipe nilai salah"));
    const std::string problem = cad::validateStage(result, animation);
    if (!problem.empty())
        return fail(QString::fromStdString(problem));
    out = std::move(result);
    return true;
}

QJsonObject meshToJson(const cad::Mesh& source) {
    QJsonObject mesh;
    mesh.insert(QStringLiteral("positions"), encode(source.positions.data(), source.positions.size() * sizeof(float)));
    mesh.insert(QStringLiteral("indices"), encode(source.indices.data(), source.indices.size() * sizeof(uint32_t)));
    if (!source.faceSizes.empty()) {
        mesh.insert(QStringLiteral("faceSizes"),
                    encode(source.faceSizes.data(), source.faceSizes.size() * sizeof(uint32_t)));
        mesh.insert(QStringLiteral("faceIndices"),
                    encode(source.faceIndices.data(), source.faceIndices.size() * sizeof(uint32_t)));
    }
    if (!source.looseEdges.empty())
        mesh.insert(QStringLiteral("looseEdges"),
                    encode(source.looseEdges.data(), source.looseEdges.size() * sizeof(uint32_t)));
    return mesh;
}

QJsonObject blockToJson(const cad::Block& block) {
    QJsonObject object;
    object.insert(QStringLiteral("type"), QString::fromStdString(block.type));
    object.insert(QStringLiteral("name"), QString::fromStdString(block.name));
    if (block.id > 0)
        object.insert(QStringLiteral("id"), block.id);
    if (!block.merges.empty()) {
        QJsonArray merges;
        for (const cad::MergeRef& ref : block.merges) {
            QJsonObject m;
            m.insert(QStringLiteral("target"), ref.target);
            if (ref.removeHidden)
                m.insert(QStringLiteral("removeHidden"), true);
            if (ref.mode != 0)
                m.insert(QStringLiteral("mode"), ref.mode);
            merges.append(m);
        }
        object.insert(QStringLiteral("merge"), merges);
    }
    if (block.bone != 0)
        object.insert(QStringLiteral("bone"), block.bone);
    if (block.skin.armature != 0)
        object.insert(QStringLiteral("skin"), skinToJson(block.skin));
    if (block.collapsed)
        object.insert(QStringLiteral("collapsed"), true);
    object.insert(QStringLiteral("values"), valuesToJson(block.values));

    if (!block.modifiers.empty()) {
        QJsonArray modifiers;
        for (const cad::Modifier& modifier : block.modifiers) {
            QJsonObject m;
            m.insert(QStringLiteral("type"), QString::fromStdString(modifier.type));
            m.insert(QStringLiteral("values"), valuesToJson(modifier.values));
            const cad::ModifierType* modifierType = cad::findModifierType(modifier.type);
            if (modifierType && modifierType->usesSelection) {
                m.insert(QStringLiteral("kind"), static_cast<int>(modifier.selection.kind));
                QJsonArray elements;
                for (const int element : modifier.selection.indices)
                    elements.append(element);
                m.insert(QStringLiteral("elements"), elements);
            }
            modifiers.append(m);
        }
        object.insert(QStringLiteral("modifiers"), modifiers);
    }

    if (block.mesh)
        object.insert(QStringLiteral("mesh"), meshToJson(*block.mesh));

    if (!block.children.empty()) {
        QJsonArray children;
        for (const cad::Block& child : block.children)
            children.append(blockToJson(child));
        object.insert(QStringLiteral("children"), children);
    }
    return object;
}

bool meshFromJson(const QJsonObject& object, cad::Mesh& mesh) {
    QByteArray positions, indices;
    if (!decode(object.value(QStringLiteral("positions")).toString(), positions) ||
        !decode(object.value(QStringLiteral("indices")).toString(), indices))
        return false;
    if (positions.size() % static_cast<qsizetype>(3 * sizeof(float)) != 0 ||
        indices.size() % static_cast<qsizetype>(3 * sizeof(uint32_t)) != 0)
        return false;

    mesh.positions.resize(static_cast<std::size_t>(positions.size()) / sizeof(float));
    mesh.indices.resize(static_cast<std::size_t>(indices.size()) / sizeof(uint32_t));
    if (!positions.isEmpty())
        std::memcpy(mesh.positions.data(), positions.constData(), static_cast<std::size_t>(positions.size()));
    if (!indices.isEmpty())
        std::memcpy(mesh.indices.data(), indices.constData(), static_cast<std::size_t>(indices.size()));

    const std::size_t vertexCount = mesh.positions.size() / 3;
    for (const uint32_t index : mesh.indices)
        if (index >= vertexCount)
            return false;

    if (object.contains(QStringLiteral("faceSizes"))) {
        QByteArray sizes, corners;
        if (!decode(object.value(QStringLiteral("faceSizes")).toString(), sizes) ||
            !decode(object.value(QStringLiteral("faceIndices")).toString(), corners) ||
            sizes.size() % static_cast<qsizetype>(sizeof(uint32_t)) != 0 ||
            corners.size() % static_cast<qsizetype>(sizeof(uint32_t)) != 0)
            return false;
        mesh.faceSizes.resize(static_cast<std::size_t>(sizes.size()) / sizeof(uint32_t));
        mesh.faceIndices.resize(static_cast<std::size_t>(corners.size()) / sizeof(uint32_t));
        if (!sizes.isEmpty())
            std::memcpy(mesh.faceSizes.data(), sizes.constData(), static_cast<std::size_t>(sizes.size()));
        if (!corners.isEmpty())
            std::memcpy(mesh.faceIndices.data(), corners.constData(), static_cast<std::size_t>(corners.size()));
        std::size_t total = 0;
        for (const uint32_t n : mesh.faceSizes)
            total += n;
        if (total != mesh.faceIndices.size())
            return false;
        for (const uint32_t index : mesh.faceIndices)
            if (index >= vertexCount)
                return false;
        cad::triangulate(mesh);
    }

    if (object.contains(QStringLiteral("looseEdges"))) {
        QByteArray loose;
        if (!decode(object.value(QStringLiteral("looseEdges")).toString(), loose) ||
            loose.size() % static_cast<qsizetype>(2 * sizeof(uint32_t)) != 0)
            return false;
        mesh.looseEdges.resize(static_cast<std::size_t>(loose.size()) / sizeof(uint32_t));
        if (!loose.isEmpty())
            std::memcpy(mesh.looseEdges.data(), loose.constData(), static_cast<std::size_t>(loose.size()));
        for (const uint32_t index : mesh.looseEdges)
            if (index >= vertexCount)
                return false;
    }
    return true;
}

bool blockFromJson(const QJsonValue& value, int depth, cad::Block& block, QString* error) {
    const auto fail = [&](const QString& message) {
        if (error)
            *error = message;
        return false;
    };
    if (depth > kMaxDepth)
        return fail(QStringLiteral("susunan block terlalu dalam"));
    if (!value.isObject())
        return fail(QStringLiteral("entri block tidak valid"));
    const QJsonObject object = value.toObject();

    if (!object.value(QStringLiteral("type")).isString())
        return fail(QStringLiteral("block tanpa tipe"));
    block.type = object.value(QStringLiteral("type")).toString().toStdString();
    block.name = object.value(QStringLiteral("name")).toString().toStdString();
    block.collapsed = object.value(QStringLiteral("collapsed")).toBool(false);
    block.bone = std::max(0, object.value(QStringLiteral("bone")).toInt(0));
    if (object.contains(QStringLiteral("skin")) && !skinFromJson(object.value(QStringLiteral("skin")), block.skin, error))
        return false;
    if (!valuesFromJson(object.value(QStringLiteral("values")), block.values))
        return fail(QStringLiteral("nilai block '%1' tidak valid").arg(QString::fromStdString(block.type)));
    if (const cad::BlockType* type = cad::findBlockType(block.type))
        for (std::size_t p = block.values.size(); p < type->params.size(); ++p)
            block.values.push_back(type->params[p].def);

    if (object.contains(QStringLiteral("modifiers"))) {
        const QJsonValue modifiers = object.value(QStringLiteral("modifiers"));
        if (!modifiers.isArray())
            return fail(QStringLiteral("daftar modifier tidak valid"));
        for (const QJsonValue item : modifiers.toArray()) {
            cad::Modifier modifier;
            if (!item.isObject() || !item.toObject().value(QStringLiteral("type")).isString() ||
                !valuesFromJson(item.toObject().value(QStringLiteral("values")), modifier.values))
                return fail(QStringLiteral("modifier tidak valid"));
            modifier.type = item.toObject().value(QStringLiteral("type")).toString().toStdString();
            if (const cad::ModifierType* modifierType = cad::findModifierType(modifier.type);
                modifierType && modifierType->usesSelection) {
                modifier.selection = cad::makeModifier(modifier.type).selection;
                const QJsonObject m = item.toObject();
                if (m.contains(QStringLiteral("kind"))) {
                    const int kind = m.value(QStringLiteral("kind")).toInt(-1);
                    if (kind < 0 || kind > 2 || !m.value(QStringLiteral("elements")).isArray())
                        return fail(QStringLiteral("seleksi modifier tidak valid"));
                    modifier.selection.kind = static_cast<cad::SelectionKind>(kind);
                    modifier.selection.indices.clear();
                    for (const QJsonValue element : m.value(QStringLiteral("elements")).toArray())
                        modifier.selection.indices.push_back(element.toInt(0));
                }
            }
            block.modifiers.push_back(std::move(modifier));
        }
    }

    block.id = object.value(QStringLiteral("id")).toInt(0);
    if (object.contains(QStringLiteral("merge"))) {
        const QJsonValue merges = object.value(QStringLiteral("merge"));
        if (!merges.isArray())
            return fail(QStringLiteral("daftar merge tidak valid"));
        for (const QJsonValue item : merges.toArray()) {
            if (!item.isObject())
                return fail(QStringLiteral("entri merge tidak valid"));
            const QJsonObject m = item.toObject();
            block.merges.push_back({m.value(QStringLiteral("target")).toInt(0),
                                    m.value(QStringLiteral("removeHidden")).toBool(false),
                                    std::clamp(m.value(QStringLiteral("mode")).toInt(0), 0, 2)});
        }
    }

    if (object.contains(QStringLiteral("mesh"))) {
        auto mesh = std::make_shared<cad::Mesh>();
        if (!object.value(QStringLiteral("mesh")).isObject() ||
            !meshFromJson(object.value(QStringLiteral("mesh")).toObject(), *mesh))
            return fail(QStringLiteral("data mesh rusak"));
        block.mesh = std::move(mesh);
    }

    if (object.contains(QStringLiteral("children"))) {
        const QJsonValue children = object.value(QStringLiteral("children"));
        if (!children.isArray())
            return fail(QStringLiteral("daftar anak tidak valid"));
        for (const QJsonValue item : children.toArray()) {
            cad::Block child;
            if (!blockFromJson(item, depth + 1, child, error))
                return false;
            block.children.push_back(std::move(child));
        }
    }
    return true;
}

QJsonArray libraryToJson(const std::vector<cad::LibraryMesh>& library) {
    QJsonArray array;
    for (const cad::LibraryMesh& entry : library) {
        if (!entry.mesh)
            continue;
        QJsonObject item;
        item.insert(QStringLiteral("name"), QString::fromStdString(entry.name));
        item.insert(QStringLiteral("mesh"), meshToJson(*entry.mesh));
        array.append(item);
    }
    return array;
}

bool libraryFromJson(const QJsonArray& array, std::vector<cad::LibraryMesh>& library) {
    for (const QJsonValue item : array) {
        const QJsonObject object = item.toObject();
        auto mesh = std::make_shared<cad::Mesh>();
        if (!item.isObject() || !object.value(QStringLiteral("mesh")).isObject() ||
            !meshFromJson(object.value(QStringLiteral("mesh")).toObject(), *mesh))
            return false;
        library.push_back({object.value(QStringLiteral("name")).toString().toStdString(), std::move(mesh)});
    }
    return true;
}

}  // namespace

QByteArray serializeProject(const cad::Document& document) {
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("cad3d"));
    root.insert(QStringLiteral("version"), kVersion);
    QJsonArray blocks;
    for (const cad::Block& block : document.blocks)
        blocks.append(blockToJson(block));
    root.insert(QStringLiteral("blocks"), blocks);
    if (!cad::isDefaultAnimation(document.animation))
        root.insert(QStringLiteral("animation"), animationToJson(document.animation));
    if (!cad::isDefaultStage(document.stage))
        root.insert(QStringLiteral("stage"), stageToJson(document.stage));
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool parseProject(const QByteArray& data, cad::Document& document, QString* error) {
    const auto fail = [&](const QString& message) {
        if (error)
            *error = message;
        return false;
    };

    QJsonParseError parseError;
    const QJsonDocument json = QJsonDocument::fromJson(data, &parseError);
    if (json.isNull() || !json.isObject())
        return fail(QStringLiteral("bukan berkas proyek CAD3D yang valid"));
    const QJsonObject root = json.object();
    if (root.value(QStringLiteral("format")).toString() != QStringLiteral("cad3d"))
        return fail(QStringLiteral("bukan berkas proyek CAD3D"));
    if (root.value(QStringLiteral("version")).toInt(0) < 1 || root.value(QStringLiteral("version")).toInt(0) > kVersion)
        return fail(QStringLiteral("versi berkas tidak didukung"));
    if (!root.value(QStringLiteral("blocks")).isArray())
        return fail(QStringLiteral("daftar block tidak ada"));

    cad::Document result;
    for (const QJsonValue item : root.value(QStringLiteral("blocks")).toArray()) {
        cad::Block block;
        if (!blockFromJson(item, 0, block, error))
            return false;
        result.blocks.push_back(std::move(block));
    }
    cad::ensureBlockIds(result);
    if (root.contains(QStringLiteral("library"))) {
        if (!root.value(QStringLiteral("library")).isArray() ||
            !libraryFromJson(root.value(QStringLiteral("library")).toArray(), result.library))
            return fail(QStringLiteral("pustaka mesh tidak valid"));
    }
    if (root.contains(QStringLiteral("animation")) &&
        !animationFromJson(root.value(QStringLiteral("animation")), result.animation, error))
        return false;
    cad::dropMissingBones(result);
    if (root.contains(QStringLiteral("stage")) &&
        !stageFromJson(root.value(QStringLiteral("stage")), result.animation, result.stage, error))
        return false;
    document = std::move(result);
    return true;
}

bool saveProject(const QString& path, const cad::Document& document, QString* error) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("tidak dapat menulis: %1").arg(file.errorString());
        return false;
    }
    file.write(serializeProject(document));
    if (!file.commit()) {
        if (error)
            *error = QStringLiteral("gagal menyimpan: %1").arg(file.errorString());
        return false;
    }
    return true;
}

bool loadProject(const QString& path, cad::Document& document, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("tidak dapat membuka: %1").arg(file.errorString());
        return false;
    }
    return parseProject(file.readAll(), document, error);
}

QByteArray serializeLibrary(const std::vector<cad::LibraryMesh>& library) {
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("cad3d-library"));
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("meshes"), libraryToJson(library));
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool parseLibrary(const QByteArray& data, std::vector<cad::LibraryMesh>& library, QString* error) {
    const auto fail = [&](const QString& message) {
        if (error)
            *error = message;
        return false;
    };
    const QJsonDocument json = QJsonDocument::fromJson(data);
    if (json.isNull() || !json.isObject())
        return fail(QStringLiteral("bukan berkas pustaka CAD3D yang valid"));
    const QJsonObject root = json.object();
    if (root.value(QStringLiteral("format")).toString() != QStringLiteral("cad3d-library"))
        return fail(QStringLiteral("bukan berkas pustaka CAD3D"));
    if (root.value(QStringLiteral("version")).toInt(0) != 1)
        return fail(QStringLiteral("versi berkas pustaka tidak didukung"));
    if (!root.value(QStringLiteral("meshes")).isArray())
        return fail(QStringLiteral("daftar mesh tidak ada"));
    std::vector<cad::LibraryMesh> result;
    if (!libraryFromJson(root.value(QStringLiteral("meshes")).toArray(), result))
        return fail(QStringLiteral("mesh pustaka tidak valid"));
    library = std::move(result);
    return true;
}

}  // namespace app
