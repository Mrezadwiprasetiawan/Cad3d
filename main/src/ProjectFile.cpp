#include <app/ProjectFile.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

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

QJsonObject blockToJson(const cad::Block& block) {
    QJsonObject object;
    object.insert(QStringLiteral("type"), QString::fromStdString(block.type));
    object.insert(QStringLiteral("name"), QString::fromStdString(block.name));
    if (block.collapsed)
        object.insert(QStringLiteral("collapsed"), true);
    object.insert(QStringLiteral("values"), valuesToJson(block.values));

    if (!block.modifiers.empty()) {
        QJsonArray modifiers;
        for (const cad::Modifier& modifier : block.modifiers) {
            QJsonObject m;
            m.insert(QStringLiteral("type"), QString::fromStdString(modifier.type));
            m.insert(QStringLiteral("values"), valuesToJson(modifier.values));
            modifiers.append(m);
        }
        object.insert(QStringLiteral("modifiers"), modifiers);
    }

    if (block.mesh) {
        QJsonObject mesh;
        mesh.insert(QStringLiteral("positions"),
                    encode(block.mesh->positions.data(), block.mesh->positions.size() * sizeof(float)));
        mesh.insert(QStringLiteral("indices"),
                    encode(block.mesh->indices.data(), block.mesh->indices.size() * sizeof(uint32_t)));
        object.insert(QStringLiteral("mesh"), mesh);
    }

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
    if (!valuesFromJson(object.value(QStringLiteral("values")), block.values))
        return fail(QStringLiteral("nilai block '%1' tidak valid").arg(QString::fromStdString(block.type)));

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
            block.modifiers.push_back(std::move(modifier));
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

}  // namespace

QByteArray serializeProject(const cad::Document& document) {
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("cad3d"));
    root.insert(QStringLiteral("version"), kVersion);
    QJsonArray blocks;
    for (const cad::Block& block : document.blocks)
        blocks.append(blockToJson(block));
    root.insert(QStringLiteral("blocks"), blocks);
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

}  // namespace app
