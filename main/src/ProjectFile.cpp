#include <algorithm>
#include <app/ProjectFile.h>

#include <cad/blocks.h>
#include <cad/mesh_ops.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <array>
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

QJsonObject animationToJson(const cad::Animation& animation) {
    QJsonObject root;
    root.insert(QStringLiteral("fps"), animation.fps);
    root.insert(QStringLiteral("frames"), animation.frames);
    root.insert(QStringLiteral("loop"), animation.loop);
    QJsonArray bones;
    for (const cad::Bone& bone : animation.bones) {
        QJsonObject b;
        b.insert(QStringLiteral("id"), bone.id);
        b.insert(QStringLiteral("name"), QString::fromStdString(bone.name));
        b.insert(QStringLiteral("parent"), bone.parent);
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
    for (const QJsonValue item : root.value(QStringLiteral("bones")).toArray()) {
        if (!item.isObject())
            return fail(QStringLiteral("bone bukan objek"));
        const QJsonObject b = item.toObject();
        cad::Bone bone;
        bone.id = b.value(QStringLiteral("id")).toInt(0);
        bone.name = b.value(QStringLiteral("name")).toString().toStdString();
        bone.parent = b.value(QStringLiteral("parent")).toInt(0);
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
    const std::string problem = cad::validateAnimation(result);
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
