#include <array>
#include <algorithm>
#include <cad/blocks.h>
#include <cad/selection.h>
#include <cad/mesh_ops.h>
#include <cad/obj.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <numbers>
#include <set>
#include <string>
#include <utility>

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

bool near(double a, double b, double eps = 1e-3) {
    return std::fabs(a - b) <= eps * std::max(1.0, std::fabs(b));
}

cad::Document single(const std::string& type) {
    cad::Document doc;
    doc.blocks.push_back(cad::makeBlock(type));
    return doc;
}

const cad::Part& onlyPart(const cad::EvalResult& r) {
    return r.scene.parts.at(0);
}

bool indicesValid(const cad::Mesh& m) {
    if (m.positions.size() % 3 != 0 || m.indices.size() % 3 != 0 || m.indices.empty())
        return false;
    const std::size_t vertices = m.positions.size() / 3;
    for (const uint32_t i : m.indices)
        if (i >= vertices)
            return false;
    for (const float v : m.positions)
        if (!std::isfinite(v))
            return false;
    return true;
}

bool watertight(const cad::Mesh& m) {
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3)
        for (std::size_t k = 0; k < 3; ++k)
            ++edges[{m.indices[t + k], m.indices[t + (k + 1) % 3]}];
    for (const auto& [edge, count] : edges) {
        if (count != 1)
            return false;
        const auto back = edges.find({edge.second, edge.first});
        if (back == edges.end() || back->second != 1)
            return false;
    }
    return true;
}

double signedVolume(const cad::Mesh& m) {
    double volume = 0.0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const float* a = &m.positions[3 * m.indices[t]];
        const float* b = &m.positions[3 * m.indices[t + 1]];
        const float* c = &m.positions[3 * m.indices[t + 2]];
        const double cx = double(b[1]) * c[2] - double(b[2]) * c[1];
        const double cy = double(b[2]) * c[0] - double(b[0]) * c[2];
        const double cz = double(b[0]) * c[1] - double(b[1]) * c[0];
        volume += (a[0] * cx + a[1] * cy + a[2] * cz) / 6.0;
    }
    return volume;
}

bool facesUp(const cad::Mesh& m) {
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const float* a = &m.positions[3 * m.indices[t]];
        const float* b = &m.positions[3 * m.indices[t + 1]];
        const float* c = &m.positions[3 * m.indices[t + 2]];
        const double nz = double(b[0] - a[0]) * (c[1] - a[1]) - double(b[1] - a[1]) * (c[0] - a[0]);
        if (!(nz > 0.0))
            return false;
    }
    return true;
}

void testRegistry() {
    const auto& types = cad::blockTypes();
    std::set<std::string> ids;
    int basic = 0, advanced = 0, high = 0;
    for (const cad::BlockType& type : types) {
        CHECK(ids.insert(type.id).second);
        CHECK(!type.label.empty());
        CHECK(type.usesMesh == (type.builder == nullptr));
        CHECK(!type.params.empty());
        switch (type.category) {
        case cad::BlockCategory::Basic: ++basic; break;
        case cad::BlockCategory::Advanced: ++advanced; break;
        case cad::BlockCategory::High: ++high; break;
        case cad::BlockCategory::Data: break;
        }

        std::set<std::string> paramIds;
        for (const cad::ParamDesc& p : type.params) {
            CHECK(paramIds.insert(p.id).second);
            CHECK(p.min <= p.def && p.def <= p.max);
            CHECK(p.min < p.max);
            if (p.kind == cad::ParamKind::Int)
                CHECK(p.def == std::round(p.def));
        }
        for (const char* common : {"pos.x", "pos.y", "pos.z", "rot.x", "rot.y", "rot.z", "scale.x",
                                   "scale.y", "scale.z", "color.r", "color.g", "color.b"})
            CHECK(cad::paramIndex(type, common) >= 0);

        const cad::Block block = cad::makeBlock(type.id);
        CHECK(block.type == type.id);
        CHECK(block.values.size() == type.params.size());
    }
    CHECK(basic == 4);
    CHECK(advanced == 5);
    CHECK(high == 0);
    CHECK(cad::findBlockType("cube") != nullptr);
    CHECK(cad::findBlockType("tidak-ada") == nullptr);
    CHECK(cad::makeBlock("tidak-ada").type.empty());
    CHECK(!cad::categoryLabel(cad::BlockCategory::High).empty());
}

void testDefaultsBuild() {
    for (const cad::BlockType& type : cad::blockTypes()) {
        if (type.usesMesh)
            continue;
        const cad::EvalResult r = cad::build(single(type.id));
        CHECK(r.ok());
        CHECK(r.diagnostics.empty());
        CHECK(r.scene.parts.size() == 1);
        if (r.scene.parts.size() != 1)
            continue;
        const cad::Part& part = onlyPart(r);
        CHECK(indicesValid(part.mesh));
        CHECK(part.name == type.label);
        CHECK(part.block == 0);
        CHECK(near(part.color.r, 0.8, 1e-2));
    }
}

void testSolids() {
    for (const char* id : {"cube", "sphere", "cylinder", "cone", "torus"}) {
        const cad::Mesh mesh = onlyPart(cad::build(single(id))).mesh;
        CHECK(watertight(mesh));
        CHECK(signedVolume(mesh) > 0.0);
    }

    CHECK(near(signedVolume(onlyPart(cad::build(single("cube"))).mesh), 1000.0));

    const double pi = std::numbers::pi;
    const double sphere = signedVolume(onlyPart(cad::build(single("sphere"))).mesh);
    CHECK(sphere > 0.85 * (4.0 / 3.0 * pi * 125.0) && sphere < 4.0 / 3.0 * pi * 125.0);
    const double cylinder = signedVolume(onlyPart(cad::build(single("cylinder"))).mesh);
    CHECK(cylinder > 0.98 * (pi * 25.0 * 10.0) && cylinder < pi * 25.0 * 10.0);
    const double cone = signedVolume(onlyPart(cad::build(single("cone"))).mesh);
    CHECK(cone > 0.98 * (pi * 25.0 * 10.0 / 3.0) && cone < pi * 25.0 * 10.0 / 3.0);
    const double torus = signedVolume(onlyPart(cad::build(single("torus"))).mesh);
    CHECK(torus > 0.9 * (2.0 * pi * pi * 8.0 * 4.0) && torus < 2.0 * pi * pi * 8.0 * 4.0);
}

void testSolidsEdgeParameters() {
    cad::Document doc = single("sphere");
    cad::setParam(doc.blocks[0], "segments", 3);
    cad::setParam(doc.blocks[0], "rings", 2);
    cad::Mesh mesh = onlyPart(cad::build(doc)).mesh;
    CHECK(watertight(mesh) && signedVolume(mesh) > 0.0);

    doc = single("torus");
    cad::setParam(doc.blocks[0], "major_segments", 3);
    cad::setParam(doc.blocks[0], "minor_segments", 3);
    mesh = onlyPart(cad::build(doc)).mesh;
    CHECK(watertight(mesh) && signedVolume(mesh) > 0.0);

    doc = single("cylinder");
    cad::setParam(doc.blocks[0], "segments", 3);
    mesh = onlyPart(cad::build(doc)).mesh;
    CHECK(watertight(mesh) && signedVolume(mesh) > 0.0);

    doc = single("cone");
    cad::setParam(doc.blocks[0], "segments", 256);
    mesh = onlyPart(cad::build(doc)).mesh;
    CHECK(watertight(mesh) && signedVolume(mesh) > 0.0);
}

void testFlatShapes() {
    for (const char* id : {"rectangle", "polygon", "circle"}) {
        const cad::Mesh mesh = onlyPart(cad::build(single(id))).mesh;
        CHECK(facesUp(mesh));
        for (std::size_t i = 2; i < mesh.positions.size(); i += 3)
            CHECK(mesh.positions[i] == 0.0f);
    }
    CHECK(onlyPart(cad::build(single("rectangle"))).mesh.indices.size() == 6);

    cad::Document hex = single("polygon");
    cad::setParam(hex.blocks[0], "sides", 5);
    CHECK(onlyPart(cad::build(hex)).mesh.indices.size() == 9);

    const cad::Mesh tri = onlyPart(cad::build(single("triangle"))).mesh;
    CHECK(tri.positions.size() == 9 && tri.indices.size() == 3);
    CHECK(facesUp(tri));
}

void testBlockValues() {
    cad::Document doc = single("triangle");
    CHECK(cad::setParam(doc.blocks[0], "b.x", 7));
    CHECK(cad::setParam(doc.blocks[0], "c.z", -3));
    CHECK(!cad::setParam(doc.blocks[0], "tidak-ada", 1));
    const cad::Mesh mesh = onlyPart(cad::build(doc)).mesh;
    CHECK(mesh.positions[3] == 7.0f);
    CHECK(mesh.positions[8] == -3.0f);

    doc.blocks[0].name = "atap";
    CHECK(onlyPart(cad::build(doc)).name == "atap");
}

void testTransform() {
    cad::Document doc = single("cube");
    cad::setParam(doc.blocks[0], "pos.x", 1);
    cad::setParam(doc.blocks[0], "pos.y", 2);
    cad::setParam(doc.blocks[0], "pos.z", 3);
    cad::setParam(doc.blocks[0], "rot.z", 90);
    cad::setParam(doc.blocks[0], "scale.x", 2);
    const float* m = onlyPart(cad::build(doc)).transform;

    const double x = 1, y = 0, z = 0;
    const double tx = m[0] * x + m[4] * y + m[8] * z + m[12];
    const double ty = m[1] * x + m[5] * y + m[9] * z + m[13];
    const double tz = m[2] * x + m[6] * y + m[10] * z + m[14];
    CHECK(near(tx, 1.0));
    CHECK(near(ty, 4.0));
    CHECK(near(tz, 3.0));
    CHECK(m[3] == 0.0f && m[7] == 0.0f && m[11] == 0.0f && m[15] == 1.0f);

    doc = single("cube");
    cad::setParam(doc.blocks[0], "rot.x", 90);
    const float* r = onlyPart(cad::build(doc)).transform;
    CHECK(near(r[4] * 1 + r[5] * 0, 0.0));
    CHECK(near(r[6], 1.0));

    doc = single("cube");
    cad::setParam(doc.blocks[0], "color.r", 255);
    cad::setParam(doc.blocks[0], "color.g", 0);
    const cad::Color c = onlyPart(cad::build(doc)).color;
    CHECK(near(c.r, 1.0) && near(c.g, 0.0));
}

void testDiagnostics() {
    cad::Document doc;
    doc.blocks.push_back(cad::makeBlock("cube"));
    cad::Block unknown;
    unknown.type = "bukan-tipe";
    doc.blocks.push_back(unknown);
    cad::Block shortValues = cad::makeBlock("sphere");
    shortValues.values.pop_back();
    doc.blocks.push_back(shortValues);
    cad::Block outOfRange = cad::makeBlock("cube");
    cad::setParam(outOfRange, "scale.x", 0);
    cad::setParam(outOfRange, "scale.y", -1);
    doc.blocks.push_back(outOfRange);

    const cad::EvalResult r = cad::build(doc);
    CHECK(!r.ok());
    CHECK(r.scene.parts.size() == 1);
    CHECK(r.scene.parts[0].block == 0);
    CHECK(r.diagnostics.size() == 4);
    CHECK(r.diagnostics[0].block == 1);
    CHECK(r.diagnostics[1].block == 2);
    CHECK(r.diagnostics[2].block == 3 && r.diagnostics[3].block == 3);
    CHECK(r.diagnostics[2].message.find("Block 4") != std::string::npos);
    CHECK(r.diagnostics[2].message.find("Skala X") != std::string::npos);

    cad::Document nan = single("cube");
    nan.blocks[0].values[0] = std::nan("");
    CHECK(!cad::build(nan).ok());
}

void testWarnings() {
    cad::Document doc = single("triangle");
    cad::setParam(doc.blocks[0], "b.x", 0);
    cad::setParam(doc.blocks[0], "b.y", 0);
    cad::setParam(doc.blocks[0], "c.x", 0);
    cad::setParam(doc.blocks[0], "c.y", 0);
    cad::EvalResult r = cad::build(doc);
    CHECK(r.ok());
    CHECK(r.diagnostics.size() == 1 && r.diagnostics[0].severity == cad::Severity::Warning);
    CHECK(r.scene.parts.size() == 1);

    doc = single("torus");
    cad::setParam(doc.blocks[0], "minor", 9);
    r = cad::build(doc);
    CHECK(r.ok());
    CHECK(r.diagnostics.size() == 1 && r.diagnostics[0].severity == cad::Severity::Warning);
}

void testChildren() {
    cad::Document doc;
    cad::Block parent = cad::makeBlock("cube");
    cad::setParam(parent, "pos.x", 10);
    cad::setParam(parent, "pos.y", 2);
    cad::setParam(parent, "pos.z", 5);
    cad::Block child = cad::makeBlock("sphere");
    cad::setParam(child, "pos.x", 1);
    cad::setParam(child, "pos.y", 0);
    cad::setParam(child, "pos.z", 0);
    cad::Block grandchild = cad::makeBlock("cone");
    cad::setParam(grandchild, "pos.x", 0);
    cad::setParam(grandchild, "pos.y", 0);
    cad::setParam(grandchild, "pos.z", 3);
    child.children.push_back(grandchild);
    parent.children.push_back(child);
    doc.blocks.push_back(parent);
    doc.blocks.push_back(cad::makeBlock("torus"));

    const auto r = cad::build(doc);
    CHECK(r.ok());
    CHECK(r.scene.parts.size() == 4);
    CHECK(r.scene.parts[0].block == 0);
    CHECK(r.scene.parts[1].block == 1);
    CHECK(r.scene.parts[2].block == 2);
    CHECK(r.scene.parts[3].block == 3);
    CHECK(near(r.scene.parts[0].transform[12], 10));
    CHECK(near(r.scene.parts[1].transform[12], 11));
    CHECK(near(r.scene.parts[1].transform[13], 2));
    CHECK(near(r.scene.parts[1].transform[14], 5));
    CHECK(near(r.scene.parts[2].transform[12], 11));
    CHECK(near(r.scene.parts[2].transform[14], 8));
    CHECK(near(r.scene.parts[3].transform[12], 0));

    cad::Document bad = doc;
    cad::setParam(bad.blocks[0], "scale.x", -5);
    const auto e = cad::build(bad);
    CHECK(!e.ok());
    CHECK(e.diagnostics.size() == 1);
    CHECK(e.diagnostics[0].block == 0);
    CHECK(e.scene.parts.size() == 1);
    CHECK(e.scene.parts[0].block == 3);

    cad::Document badChild = doc;
    cad::setParam(badChild.blocks[0].children[0], "scale.x", -5);
    const auto c = cad::build(badChild);
    CHECK(!c.ok());
    CHECK(c.diagnostics[0].block == 1);
    CHECK(c.scene.parts.size() == 2);
    CHECK(c.scene.parts[1].block == 3);
}

void testLocalSpace() {
    cad::Document doc;
    cad::Block parent = cad::makeBlock("cube");
    cad::setParam(parent, "pos.x", 3);
    cad::setParam(parent, "pos.y", 0);
    cad::setParam(parent, "pos.z", 0);
    cad::setParam(parent, "rot.z", 90);
    cad::setParam(parent, "scale.x", 2);
    cad::setParam(parent, "scale.y", 2);
    cad::setParam(parent, "scale.z", 2);
    cad::Block child = cad::makeBlock("sphere");
    cad::setParam(child, "pos.x", 10);
    cad::setParam(child, "pos.y", 0);
    cad::setParam(child, "pos.z", 0);
    parent.children.push_back(child);
    doc.blocks.push_back(parent);

    const auto r = cad::build(doc);
    CHECK(r.ok());
    CHECK(r.scene.parts.size() == 2);
    const float* m = r.scene.parts[1].transform;
    CHECK(near(m[12], 3));
    CHECK(near(m[13], 20));
    CHECK(near(m[14], 0));
    CHECK(near(m[0], 0) && near(m[1], 2));
}

void testMirror() {
    cad::Block cube = cad::makeBlock("cube");
    cube.modifiers.push_back(cad::makeModifier("mirror"));
    CHECK(cube.modifiers[0].type == "mirror");
    CHECK(cube.modifiers[0].values.size() == 6);
    cube.modifiers[0].values[3] = 10;

    cad::Document doc;
    doc.blocks.push_back(cube);
    auto r = cad::build(doc);
    CHECK(r.ok());
    CHECK(r.scene.parts.size() == 1);
    const cad::Mesh& m = r.scene.parts[0].mesh;
    CHECK(indicesValid(m));
    CHECK(m.positions.size() / 3 == 16);
    CHECK(m.indices.size() / 3 == 24);
    CHECK(watertight(m));
    CHECK(near(signedVolume(m), 2000.0));
    float minX = 1e9f, maxX = -1e9f;
    for (std::size_t i = 0; i < m.positions.size(); i += 3) {
        minX = std::min(minX, m.positions[i]);
        maxX = std::max(maxX, m.positions[i]);
    }
    CHECK(near(minX, -5.0) && near(maxX, 25.0));

    doc.blocks[0].modifiers[0].values = {1, 1, 0, 0, 0, 0};
    r = cad::build(doc);
    CHECK(r.ok());
    const cad::Mesh& d = r.scene.parts[0].mesh;
    CHECK(near(d.positions[24], -d.positions[1]));
    CHECK(near(d.positions[25], -d.positions[0]));

    cad::Block twice = cad::makeBlock("cube");
    twice.modifiers.push_back(cad::makeModifier("mirror"));
    twice.modifiers.push_back(cad::makeModifier("mirror"));
    twice.modifiers[0].values[3] = 10;
    twice.modifiers[1].values = {0, 1, 0, 0, 10, 0};
    cad::Document two;
    two.blocks.push_back(twice);
    r = cad::build(two);
    CHECK(r.ok());
    CHECK(r.scene.parts[0].mesh.positions.size() / 3 == 32);
    CHECK(watertight(r.scene.parts[0].mesh));
    CHECK(near(signedVolume(r.scene.parts[0].mesh), 4000.0));

    cad::Document bad;
    bad.blocks.push_back(cube);
    bad.blocks[0].modifiers[0].values = {0, 0, 0, 0, 0, 0};
    r = cad::build(bad);
    CHECK(!r.ok());
    CHECK(r.scene.parts.empty());
    CHECK(r.diagnostics[0].block == 0);

    bad.blocks[0].modifiers[0].values = {1, 0, 0, 1e9, 0, 0};
    CHECK(!cad::build(bad).ok());
    bad.blocks[0].modifiers[0].values = {1, 0};
    CHECK(!cad::build(bad).ok());
    bad.blocks[0].modifiers[0].type = "tidak-ada";
    CHECK(!cad::build(bad).ok());
    CHECK(cad::makeModifier("tidak-ada").type.empty());
}

void testObj() {
    cad::Document doc;
    cad::Block cube = cad::makeBlock("cube");
    cad::setParam(cube, "pos.x", 20);
    cad::setParam(cube, "scale.x", 2);
    cube.name = "kotak satu";
    doc.blocks.push_back(cube);
    doc.blocks.push_back(cad::makeBlock("sphere"));
    const auto built = cad::build(doc);
    CHECK(built.ok());

    std::string obj, mtl;
    cad::writeObj(built.scene, obj, mtl, "x.mtl");
    CHECK(obj.find("mtllib x.mtl") != std::string::npos);
    CHECK(obj.find("o kotak_satu") != std::string::npos);
    CHECK(obj.find("o Bola") != std::string::npos);
    CHECK(mtl.find("newmtl m1") != std::string::npos && mtl.find("Kd 0.8 0.8 0.8") != std::string::npos);

    cad::ObjImport imported;
    std::string error;
    CHECK(cad::parseObj(obj, imported, error));
    CHECK(imported.objects.size() == 2);
    CHECK(imported.objects[0].name == "kotak_satu");
    const cad::Mesh& box = imported.objects[0].mesh;
    CHECK(indicesValid(box));
    CHECK(watertight(box));
    CHECK(near(signedVolume(box), 2000.0));
    float minX = 1e9f, maxX = -1e9f;
    for (std::size_t i = 0; i < box.positions.size(); i += 3) {
        minX = std::min(minX, box.positions[i]);
        maxX = std::max(maxX, box.positions[i]);
    }
    CHECK(near(minX, 10) && near(maxX, 30));
    CHECK(imported.objects[1].mesh.indices.size() == built.scene.parts[1].mesh.indices.size());

    const std::string quads =
        "# contoh\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvn 0 0 1\nf 1/1/1 2/1/1 3/1/1 4/1/1\n"
        "f -4//1 -3//1 -2//1\n";
    CHECK(cad::parseObj(quads, imported, error));
    CHECK(imported.objects.size() == 1);
    CHECK(imported.objects[0].mesh.indices.size() == 9);
    CHECK(imported.objects[0].mesh.positions.size() == 12);

    const std::string crlf = "v 0 0 0\r\nv 1 0 0\r\nv 0 1 0\r\nf 1 2 3\r\n";
    CHECK(cad::parseObj(crlf, imported, error));

    CHECK(!cad::parseObj("v 0 0 0\nv 1 0 0\nf 1 2 9\n", imported, error));
    CHECK(error.find("baris 3") != std::string::npos);
    CHECK(!cad::parseObj("v 0 0\n", imported, error));
    CHECK(!cad::parseObj("v 0 0 nan\n", imported, error));
    CHECK(!cad::parseObj("v 0 0 0\nv 1 0 0\nf 1 2\n", imported, error));
    CHECK(!cad::parseObj("v 0 0 0\nv 1 0 0\nf 0 1 2\n", imported, error));
    CHECK(!cad::parseObj("# kosong\n", imported, error));

    cad::Block block = cad::makeBlock("mesh");
    CHECK(block.type == "mesh");
    cad::Document meshDoc;
    meshDoc.blocks.push_back(block);
    CHECK(!cad::build(meshDoc).ok());
    meshDoc.blocks[0].mesh = std::make_shared<const cad::Mesh>(box);
    cad::setParam(meshDoc.blocks[0], "pos.z", 3);
    const auto fromMesh = cad::build(meshDoc);
    CHECK(fromMesh.ok());
    CHECK(fromMesh.scene.parts.size() == 1);
    CHECK(fromMesh.scene.parts[0].mesh.indices.size() == box.indices.size());
    CHECK(near(fromMesh.scene.parts[0].transform[14], 3));
}

void testEmptyAndCancel() {
    const cad::EvalResult empty = cad::build(cad::Document{});
    CHECK(empty.ok() && empty.scene.parts.empty());

    cad::Document doc = single("cube");
    doc.blocks.push_back(cad::makeBlock("sphere"));
    std::atomic<bool> cancel{true};
    cad::EvalOptions options;
    options.cancel = &cancel;
    CHECK(cad::build(doc, options).scene.parts.empty());
}

}  // namespace

cad::Mesh withSubdivision(const char* id, int level, int type = 0, int boundary = 0, int limit = 0) {
    cad::Block block = cad::makeBlock(id);
    block.modifiers.push_back(cad::makeModifier("subdivision"));
    block.modifiers[0].values = {static_cast<double>(level), static_cast<double>(type), static_cast<double>(boundary),
                                 static_cast<double>(limit)};
    cad::Document doc;
    doc.blocks.push_back(block);
    auto r = cad::build(doc);
    CHECK(r.ok());
    return onlyPart(r).mesh;
}

void testFaces() {
    const cad::Mesh cube = onlyPart(cad::build(single("cube"))).mesh;
    CHECK(cube.positions.size() / 3 == 8);
    CHECK(cube.faceSizes.size() == 6);
    for (const uint32_t n : cube.faceSizes)
        CHECK(n == 4);
    CHECK(cube.faceIndices.size() == 24 && cube.indices.size() == 36);

    const cad::Mesh sphere = onlyPart(cad::build(single("sphere"))).mesh;
    CHECK(!sphere.faceSizes.empty());
    CHECK(watertight(sphere));

    cad::Mesh quad;
    for (const float c : {0.f, 0.f, 0.f, 4.f, 0.f, 0.f, 4.f, 1.f, 0.f, 0.f, 1.f, 0.f})
        quad.positions.push_back(c);
    cad::addFace(quad, {0, 1, 2, 3});
    cad::triangulate(quad);
    CHECK(quad.indices.size() == 6);

    cad::Mesh concave;
    for (const float c : {0.f, 0.f, 0.f, 4.f, 0.f, 0.f, 4.f, 4.f, 0.f, 2.f, 1.f, 0.f, 0.f, 4.f, 0.f})
        concave.positions.push_back(c);
    cad::addFace(concave, {0, 1, 2, 3, 4});
    cad::triangulate(concave);
    CHECK(concave.indices.size() == 9);
    double area = 0.0;
    for (std::size_t t = 0; t < 9; t += 3) {
        const float* p0 = &concave.positions[concave.indices[t] * 3];
        const float* p1 = &concave.positions[concave.indices[t + 1] * 3];
        const float* p2 = &concave.positions[concave.indices[t + 2] * 3];
        area += 0.5 * ((p1[0] - p0[0]) * (p2[1] - p0[1]) - (p2[0] - p0[0]) * (p1[1] - p0[1]));
    }
    CHECK(std::abs(area - 10.0) < 1e-5);
}

void testObjPolygons() {
    cad::ObjImport imported;
    std::string error;
    CHECK(cad::parseObj("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n", imported, error));
    CHECK(imported.objects.size() == 1);
    const cad::Mesh& m = imported.objects[0].mesh;
    CHECK(m.faceSizes.size() == 1 && m.faceSizes[0] == 4 && m.indices.size() == 6);

    cad::Scene scene;
    cad::Part part;
    part.mesh = onlyPart(cad::build(single("cube"))).mesh;
    scene.parts.push_back(part);
    std::string obj, mtl;
    cad::writeObj(scene, obj, mtl, "a.mtl");
    std::size_t quads = 0, pos = 0;
    while ((pos = obj.find("\nf ", pos)) != std::string::npos) {
        const std::size_t end = obj.find('\n', pos + 1);
        std::size_t spaces = 0;
        for (std::size_t i = pos + 1; i < end; ++i)
            spaces += obj[i] == ' ';
        quads += spaces == 4;
        pos = end;
    }
    CHECK(quads == 6);
    cad::writeObj(scene, obj, mtl, "a.mtl", false);
    CHECK(obj.find("\nf 1 4 3\n") != std::string::npos || obj.find("\nf ") != std::string::npos);
}

void testSubdivision() {
    const cad::Mesh one = withSubdivision("cube", 1);
    CHECK(one.positions.size() / 3 == 26);
    CHECK(one.faceSizes.size() == 24);
    CHECK(indicesValid(one) && watertight(one));
    const cad::Mesh two = withSubdivision("cube", 2);
    CHECK(two.positions.size() / 3 == 98 && two.faceSizes.size() == 96);
    CHECK(watertight(two));

    const double base = signedVolume(onlyPart(cad::build(single("cube"))).mesh);
    const double smooth = signedVolume(one);
    CHECK(smooth > 0.0 && smooth < base);

    const cad::Mesh rect = withSubdivision("rectangle", 1);
    CHECK(rect.positions.size() / 3 == 9 && rect.faceSizes.size() == 4);
    float maxX = 0.f;
    for (std::size_t i = 0; i < rect.positions.size(); i += 3)
        maxX = std::max(maxX, std::abs(rect.positions[i]));
    CHECK(maxX > 0.f && maxX <= 5.0f);

    double sum[3] = {0, 0, 0};
    for (std::size_t i = 0; i < one.positions.size(); i += 3)
        for (int k = 0; k < 3; ++k)
            sum[k] += one.positions[i + k];
    for (const double c : sum)
        CHECK(std::abs(c) < 1e-3);

    const cad::Mesh simple = withSubdivision("cube", 1, 1);
    CHECK(simple.positions.size() / 3 == 26 && simple.faceSizes.size() == 24);
    for (std::size_t i = 0; i < simple.positions.size(); ++i)
        CHECK(std::abs(simple.positions[i]) <= 5.0f + 1e-5f);
    CHECK(std::abs(signedVolume(simple) - 1000.0) < 1e-2);

    const cad::Mesh corners = withSubdivision("rectangle", 1, 0, 1);
    CHECK(std::abs(corners.positions[0] + 5.0f) < 1e-5f && std::abs(rect.positions[0] + 3.75f) < 1e-5f);

    const cad::Mesh limit = withSubdivision("cube", 1, 0, 0, 1);
    CHECK(limit.positions.size() == one.positions.size() && watertight(limit));
    CHECK(signedVolume(limit) > 0.0 && signedVolume(limit) < signedVolume(one));

    const cad::Mesh tri = withSubdivision("triangle", 2);
    CHECK(!tri.indices.empty() && indicesValid(tri));
}

cad::Modifier selectionModifier(const char* id, cad::SelectionKind kind, std::vector<int> indices,
                                std::vector<double> values) {
    cad::Modifier modifier = cad::makeModifier(id);
    modifier.selection = {kind, std::move(indices)};
    for (std::size_t i = 0; i < values.size(); ++i)
        modifier.values[i] = values[i];
    return modifier;
}

cad::EvalResult buildCube(std::vector<cad::Modifier> modifiers) {
    cad::Block block = cad::makeBlock("cube");
    block.modifiers = std::move(modifiers);
    cad::Document doc;
    doc.blocks.push_back(block);
    return cad::build(doc);
}

void testSelection() {
    using cad::SelectionKind;
    const cad::Modifier defaults = cad::makeModifier("move");
    CHECK(defaults.selection.kind == SelectionKind::Vertex && defaults.selection.indices.empty());
    CHECK(cad::makeModifier("extrude").selection.kind == SelectionKind::Face);
    CHECK(cad::makeModifier("mirror").selection.indices.empty());

    const auto vertex = buildCube({selectionModifier("move", SelectionKind::Vertex, {6}, {0.0, 0.0, 2.0})});
    CHECK(vertex.ok());
    const cad::Mesh& peak = vertex.scene.parts[0].mesh;
    CHECK(peak.positions.size() / 3 == 8 && watertight(peak));
    CHECK(std::abs(peak.positions[6 * 3 + 2] - 7.0f) < 1e-5f);
    CHECK(vertex.selections.size() == 1 && vertex.selections[0].modifier == 0 && vertex.selections[0].count == 8);
    CHECK(vertex.selections[0].texts.size() == 1 && vertex.selections[0].texts[0].find("Titik 7 / 8") == 0);
    CHECK(vertex.selections[0].texts[0].find("7)") != std::string::npos);
    CHECK(vertex.scene.parts[0].highlights.size() == 1 && vertex.scene.parts[0].highlights[0].positions.size() == 3 &&
          std::abs(vertex.scene.parts[0].highlights[0].positions[2] - 7.0f) < 1e-5f);

    const auto several = buildCube({selectionModifier("move", SelectionKind::Vertex, {4, 5, 6, 7}, {0.0, 0.0, 4.0})});
    CHECK(several.ok() && several.scene.parts[0].highlights.size() == 4);
    CHECK(std::abs(signedVolume(several.scene.parts[0].mesh) - 1400.0) < 1e-2);
    const auto face = buildCube({selectionModifier("move", SelectionKind::Face, {1}, {0.0, 0.0, 4.0})});
    CHECK(face.ok() && std::abs(signedVolume(face.scene.parts[0].mesh) - 1400.0) < 1e-2);
    const auto edge = buildCube({selectionModifier("move", SelectionKind::Edge, {0, 1}, {0.0, 0.0, 1.0})});
    CHECK(edge.ok() && edge.selections[0].count == 12 && edge.scene.parts[0].highlights.size() == 2);

    const auto up = buildCube({selectionModifier("extrude", SelectionKind::Face, {1}, {5.0})});
    CHECK(up.ok());
    const cad::Mesh& tall = up.scene.parts[0].mesh;
    CHECK(tall.positions.size() / 3 == 12 && tall.faceSizes.size() == 10);
    CHECK(watertight(tall) && std::abs(signedVolume(tall) - 1500.0) < 1e-2);
    CHECK(up.selections[0].count == 6 && up.selections[0].texts[0].find("Wajah 2 / 10") == 0);
    CHECK(up.scene.parts[0].highlights.size() == 1 && up.scene.parts[0].highlights[0].positions.size() == 18 &&
          std::abs(up.scene.parts[0].highlights[0].positions[2] - 10.0f) < 1e-5f);

    const auto twoFaces = buildCube({selectionModifier("extrude", SelectionKind::Face, {1, 0}, {3.0})});
    CHECK(twoFaces.ok() && watertight(twoFaces.scene.parts[0].mesh) &&
          std::abs(signedVolume(twoFaces.scene.parts[0].mesh) - 1600.0) < 1e-2);
    const auto down = buildCube({selectionModifier("extrude", SelectionKind::Face, {1}, {-3.0})});
    CHECK(down.ok() && watertight(down.scene.parts[0].mesh) &&
          std::abs(signedVolume(down.scene.parts[0].mesh) - 700.0) < 1e-2);

    CHECK(!buildCube({selectionModifier("extrude", SelectionKind::Face, {1}, {0.0})}).ok());
    CHECK(!buildCube({selectionModifier("extrude", SelectionKind::Vertex, {0}, {1.0})}).ok());
    CHECK(!buildCube({selectionModifier("extrude", SelectionKind::Face, {9}, {1.0})}).ok());
    CHECK(!buildCube({selectionModifier("move", SelectionKind::Vertex, {1, 99}, {1.0, 0.0, 0.0})}).ok());
    CHECK(!buildCube({selectionModifier("move", SelectionKind::Vertex, {-1}, {1.0, 0.0, 0.0})}).ok());

    const auto empty = buildCube({selectionModifier("move", SelectionKind::Vertex, {}, {1.0, 0.0, 0.0})});
    CHECK(empty.ok() && !empty.diagnostics.empty() && empty.scene.parts[0].mesh.positions[0] == -5.0f);

    cad::Modifier mirror = cad::makeModifier("mirror");
    mirror.values = {1, 0, 0, 8, 0, 0};
    const auto chained = buildCube({selectionModifier("extrude", SelectionKind::Face, {1}, {5.0}),
                                    selectionModifier("move", SelectionKind::Face, {1}, {0.0, 0.0, 4.0}), mirror});
    CHECK(chained.ok() && chained.scene.parts[0].mesh.positions.size() / 3 == 24);
    CHECK(std::abs(signedVolume(chained.scene.parts[0].mesh) - 3800.0) < 1e-1);
    CHECK(chained.selections.size() == 2 && chained.selections[1].modifier == 1);

    const auto after = buildCube({mirror, selectionModifier("extrude", SelectionKind::Face, {1}, {5.0})});
    CHECK(after.ok() && std::abs(signedVolume(after.scene.parts[0].mesh) - 2500.0) < 1e-1);
}

void testBoneBinding() {
    cad::Document doc;
    cad::Block parent = cad::makeBlock("cube");
    parent.bone = 3;
    cad::Block child = cad::makeBlock("sphere");
    cad::Block bound = cad::makeBlock("cone");
    bound.bone = 7;
    child.children.push_back(bound);
    parent.children.push_back(child);
    doc.blocks.push_back(parent);
    doc.blocks.push_back(cad::makeBlock("cube"));
    const cad::EvalResult result = cad::build(doc);
    CHECK(result.scene.parts.size() == 4);
    if (result.scene.parts.size() == 4) {
        CHECK(result.scene.parts[0].bone == 3);
        CHECK(result.scene.parts[1].bone == 3);
        CHECK(result.scene.parts[2].bone == 7);
        CHECK(result.scene.parts[3].bone == 0);
    }
}

void testBake() {
    cad::Document doc;
    cad::Block cube = cad::makeBlock("cube");
    cad::setParam(cube, "pos.x", 10);
    cad::setParam(cube, "scale.x", 2);
    doc.blocks.push_back(cube);
    const cad::EvalResult result = cad::build(doc);
    CHECK(result.ok() && result.scene.parts.size() == 1);
    const cad::Part& part = result.scene.parts[0];
    const cad::Mesh baked = cad::bakeTransform(part.mesh, part.transform);
    float minX = 1e9f, maxX = -1e9f;
    for (std::size_t v = 0; v < baked.positions.size(); v += 3) {
        minX = std::min(minX, baked.positions[v]);
        maxX = std::max(maxX, baked.positions[v]);
    }
    CHECK(std::abs(minX - 0.0f) < 1e-3f && std::abs(maxX - 20.0f) < 1e-3f);
    CHECK(signedVolume(baked) > 0 && std::abs(signedVolume(baked) - 2000.0) < 1.0);
    CHECK(baked.faceSizes.size() == 6);

    const float mirrored[16] = {-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const cad::Mesh flipped = cad::bakeTransform(part.mesh, mirrored);
    CHECK(signedVolume(flipped) > 0);

    cad::Document reuse;
    cad::Block block = cad::makeBlock("mesh");
    block.mesh = std::make_shared<const cad::Mesh>(baked);
    reuse.blocks.push_back(block);
    const cad::EvalResult again = cad::build(reuse);
    CHECK(again.ok() && std::abs(signedVolume(again.scene.parts[0].mesh) - 2000.0) < 1.0);
}

std::array<double, 3> worldBoundsCenter(const cad::Part& part) {
    std::array<double, 3> lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30};
    const auto& m = part.transform;
    for (std::size_t v = 0; v < part.mesh.positions.size() / 3; ++v) {
        const double x = part.mesh.positions[v * 3], y = part.mesh.positions[v * 3 + 1],
                     z = part.mesh.positions[v * 3 + 2];
        const double w[3] = {m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13],
                             m[2] * x + m[6] * y + m[10] * z + m[14]};
        for (int k = 0; k < 3; ++k) {
            lo[static_cast<std::size_t>(k)] = std::min(lo[static_cast<std::size_t>(k)], w[k]);
            hi[static_cast<std::size_t>(k)] = std::max(hi[static_cast<std::size_t>(k)], w[k]);
        }
    }
    return {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2};
}

void testPivotKeepsMesh() {
    cad::Block cone = cad::makeBlock("cone");
    cad::setParam(cone, "pos.x", 10);
    cad::setParam(cone, "pos.y", -3);
    cad::setParam(cone, "pos.z", 2);
    cad::setParam(cone, "rot.z", 35);
    cad::setParam(cone, "rot.x", 20);
    cad::setParam(cone, "scale.x", 2);
    cad::setParam(cone, "scale.y", 0.5);
    cad::setParam(cone, "scale.z", 3);
    const cad::BlockType* type = cad::findBlockType("cone");
    auto center = [&](const cad::Block& block) {
        cad::Document doc;
        doc.blocks.push_back(block);
        const cad::EvalResult result = cad::build(doc);
        CHECK(result.ok() && result.scene.parts.size() == 1);
        return worldBoundsCenter(result.scene.parts[0]);
    };
    const auto start = center(cone);
    const auto close = [&](const std::array<double, 3>& a, const std::array<double, 3>& b) {
        return std::abs(a[0] - b[0]) < 1e-4 && std::abs(a[1] - b[1]) < 1e-4 && std::abs(a[2] - b[2]) < 1e-4;
    };
    const int pivot = cad::paramIndex(*type, "pivot");
    const int pos = cad::paramIndex(*type, "pos.x");

    CHECK(cad::setValueKeepingMesh(cone, pivot, 2));
    CHECK(close(center(cone), start));
    CHECK(cad::setValueKeepingMesh(cone, pivot, 1));
    CHECK(close(center(cone), start));
    const double posAfterBounds = cone.values[static_cast<std::size_t>(pos)];
    CHECK(!cad::setValueKeepingMesh(cone, pivot, 1));
    CHECK(cone.values[static_cast<std::size_t>(pos)] == posAfterBounds);

    CHECK(!cad::setValueKeepingMesh(cone, pivot, 3));
    CHECK(close(center(cone), start));
    CHECK(cad::setValueKeepingMesh(cone, cad::paramIndex(*type, "pivotAt.x"), 0.75));
    CHECK(close(center(cone), start));
    CHECK(cad::setValueKeepingMesh(cone, cad::paramIndex(*type, "pivotAt.z"), -1.5));
    CHECK(close(center(cone), start));
    CHECK(cad::setValueKeepingMesh(cone, pivot, 0));
    CHECK(close(center(cone), start));

    const double scaleBefore = cone.values[static_cast<std::size_t>(cad::paramIndex(*type, "scale.x"))];
    CHECK(!cad::setValueKeepingMesh(cone, cad::paramIndex(*type, "scale.x"), 4));
    CHECK(cone.values[static_cast<std::size_t>(cad::paramIndex(*type, "scale.x"))] == 4 && scaleBefore == 2);
    CHECK(!cad::setValueKeepingMesh(cone, 999, 1));
}

void testPivot() {
    auto build1 = [](const cad::Block& block) {
        cad::Document doc;
        doc.blocks.push_back(block);
        return cad::build(doc);
    };
    cad::Block cone = cad::makeBlock("cone");
    cad::setParam(cone, "pos.x", 10);
    cad::setParam(cone, "pos.y", 0);
    cad::setParam(cone, "pos.z", 0);
    auto result = build1(cone);
    CHECK(result.ok());

    cad::setParam(cone, "pivot", 1);
    result = build1(cone);
    CHECK(result.ok());
    const auto centered = worldBoundsCenter(result.scene.parts[0]);
    CHECK(std::abs(centered[0] - 10) < 1e-4 && std::abs(centered[1]) < 1e-4 && std::abs(centered[2]) < 1e-4);

    cad::setParam(cone, "scale.x", 3);
    cad::setParam(cone, "scale.z", 3);
    result = build1(cone);
    const auto scaled = worldBoundsCenter(result.scene.parts[0]);
    CHECK(std::abs(scaled[0] - 10) < 1e-4 && std::abs(scaled[2]) < 1e-4);

    cad::setParam(cone, "pivot", 2);
    result = build1(cone);
    const auto mass = worldBoundsCenter(result.scene.parts[0]);
    CHECK(mass[2] > 1e-3);

    cad::Block cube = cad::makeBlock("cube");
    cad::setParam(cube, "pos.z", 0);
    cad::setParam(cube, "pivot", 3);
    cad::setParam(cube, "pivotAt.x", 5);
    result = build1(cube);
    const auto manual = worldBoundsCenter(result.scene.parts[0]);
    CHECK(std::abs(manual[0] + 5) < 1e-4);
    CHECK(std::abs(result.scene.parts[0].pivot[0] - 5) < 1e-6);

    cad::Block baked = cone;
    cad::setParam(baked, "pivot", 2);
    cad::setParam(baked, "pos.x", 0);
    baked.modifiers = {cad::makeModifier("subdivision")};
    result = build1(baked);
    CHECK(result.ok());
    float before[16];
    std::copy(result.scene.parts[0].transform, result.scene.parts[0].transform + 16, before);
    CHECK(cad::applyModifiers(baked, 1).empty());
    result = build1(baked);
    CHECK(result.ok());
    bool same = true;
    for (int k = 0; k < 16; ++k)
        same = same && std::abs(before[k] - result.scene.parts[0].transform[k]) < 1e-4;
    CHECK(same);
}

void testApplyModifiers() {
    cad::Block cube = cad::makeBlock("cube");
    cube.name = "Dasar";
    cube.values[static_cast<std::size_t>(cad::paramIndex(*cad::findBlockType("cube"), "pos.x"))] = 7.0;
    cube.modifiers = {selectionModifier("extrude", cad::SelectionKind::Face, {1}, {5.0}),
                      selectionModifier("move", cad::SelectionKind::Face, {1}, {0.0, 0.0, 4.0})};
    cad::Block applied = cube;
    CHECK(cad::applyModifiers(applied, 1).empty());
    CHECK(applied.type == "mesh" && applied.mesh && applied.modifiers.size() == 1 && applied.name == "Dasar");
    CHECK(applied.values.size() == cad::findBlockType("mesh")->params.size());
    CHECK(applied.values[static_cast<std::size_t>(cad::paramIndex(*cad::findBlockType("mesh"), "pos.x"))] == 7.0);
    CHECK(std::abs(signedVolume(*applied.mesh) - 1500.0) < 1e-1);

    cad::Document before;
    before.blocks.push_back(cube);
    cad::Document after;
    after.blocks.push_back(applied);
    const auto fullBefore = cad::build(before);
    const auto partial = cad::build(after);
    CHECK(fullBefore.ok() && partial.ok());
    CHECK(std::abs(signedVolume(partial.scene.parts[0].mesh) - signedVolume(fullBefore.scene.parts[0].mesh)) < 1e-1);
    CHECK(std::abs(partial.scene.parts[0].transform[12] - fullBefore.scene.parts[0].transform[12]) < 1e-4f);

    cad::Block both = cube;
    CHECK(cad::applyModifiers(both, 2).empty() && both.modifiers.empty());
    cad::Document bothDoc;
    bothDoc.blocks.push_back(both);
    const auto bothResult = cad::build(bothDoc);
    CHECK(bothResult.ok() &&
          std::abs(signedVolume(bothResult.scene.parts[0].mesh) - signedVolume(fullBefore.scene.parts[0].mesh)) < 1e-1);

    cad::Block bad = cube;
    bad.modifiers[0].selection.indices = {99};
    const cad::Block keep = bad;
    CHECK(!cad::applyModifiers(bad, 1).empty());
    CHECK(bad.type == "cube" && bad.modifiers.size() == keep.modifiers.size());
    CHECK(!cad::applyModifiers(bad, 0).empty() && !cad::applyModifiers(bad, 9).empty());
}

void testMergeVertices() {
    cad::Document doc;
    cad::Block cube = cad::makeBlock("cube");
    cube.modifiers = {selectionModifier("merge_vertices", cad::SelectionKind::Vertex, {0, 1}, {0.0})};
    doc.blocks.push_back(cube);
    auto result = cad::build(doc);
    CHECK(result.ok() && result.scene.parts.size() == 1);
    const cad::Mesh& merged = result.scene.parts[0].mesh;
    CHECK(merged.positions.size() == 7 * 3);
    CHECK(merged.faceSizes.size() == 6);
    cad::Document plain;
    plain.blocks.push_back(cad::makeBlock("cube"));
    const double full = signedVolume(cad::build(plain).scene.parts[0].mesh);
    CHECK(signedVolume(merged) > 0.0 && signedVolume(merged) < full);

    doc.blocks[0].modifiers[0].selection.indices = {0, 0};
    result = cad::build(doc);
    CHECK(result.ok() && result.scene.parts[0].mesh.positions.size() == 8 * 3);
    CHECK(result.scene.parts[0].highlights.size() == 2 && result.selections.size() == 1 &&
          result.selections[0].texts.size() == 2);
    bool warned = false;
    for (const auto& d : result.diagnostics)
        warned = warned || d.severity == cad::Severity::Warning;
    CHECK(warned);
    doc.blocks[0].modifiers[0].selection.indices = {0};
    result = cad::build(doc);
    CHECK(result.ok() && result.scene.parts[0].highlights.size() == 1);
    doc.blocks[0].modifiers[0].selection.indices = {0, 1, 2, 3};
    doc.blocks[0].modifiers[0].values = {1.0};
    result = cad::build(doc);
    CHECK(result.ok() && result.scene.parts[0].mesh.positions.size() == 5 * 3);
}

void testRemoveConnect() {
    auto run = [](const char* type, cad::SelectionKind kind, std::vector<int> indices) {
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cube.modifiers = {selectionModifier(type, kind, std::move(indices), {})};
        doc.blocks.push_back(cube);
        return cad::build(doc);
    };
    auto result = run("remove", cad::SelectionKind::Face, {0});
    CHECK(result.ok() && result.scene.parts[0].mesh.faceSizes.size() == 5);
    result = run("remove", cad::SelectionKind::Vertex, {0});
    CHECK(result.ok() && result.scene.parts[0].mesh.faceSizes.size() == 3 &&
          result.scene.parts[0].mesh.positions.size() == 7 * 3);
    result = run("remove", cad::SelectionKind::Edge, {0});
    CHECK(result.ok() && result.scene.parts[0].mesh.faceSizes.size() == 4);

    result = run("connect", cad::SelectionKind::Vertex, {4, 6});
    CHECK(result.ok() && result.scene.parts[0].mesh.faceSizes.size() == 7);
    result = run("connect", cad::SelectionKind::Vertex, {4, 5});
    CHECK(!result.ok());
    result = run("connect", cad::SelectionKind::Vertex, {0, 6});
    CHECK(result.ok() && result.scene.parts[0].mesh.looseEdges == std::vector<uint32_t>({0, 6}) &&
          result.scene.parts[0].mesh.faceSizes.size() == 6);
    CHECK(cad::uniqueEdges(result.scene.parts[0].mesh).size() == 13);
    result = run("connect", cad::SelectionKind::Vertex, {0, 6, 0});
    CHECK(!result.ok());

    {
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cube.modifiers = {selectionModifier("connect", cad::SelectionKind::Vertex, {0, 6}, {}),
                          selectionModifier("create_face", cad::SelectionKind::Vertex, {0, 6, 5}, {0.0})};
        doc.blocks.push_back(cube);
        auto built = cad::build(doc);
        CHECK(built.ok() && built.scene.parts[0].mesh.faceSizes.size() == 7 &&
              built.scene.parts[0].mesh.looseEdges.empty());
        doc.blocks[0].modifiers[1] = selectionModifier("remove", cad::SelectionKind::Edge, {12}, {});
        built = cad::build(doc);
        CHECK(built.ok() && built.scene.parts[0].mesh.looseEdges.empty() &&
              built.scene.parts[0].mesh.faceSizes.size() == 6);
        doc.blocks[0].modifiers[1] = selectionModifier("remove", cad::SelectionKind::Vertex, {0}, {});
        built = cad::build(doc);
        CHECK(built.ok() && built.scene.parts[0].mesh.looseEdges.empty());
        cad::Block baked = cube;
        baked.modifiers.pop_back();
        CHECK(cad::applyModifiers(baked, 1).empty() && baked.type == "mesh" &&
              baked.mesh->looseEdges == std::vector<uint32_t>({0, 6}));
    }
}

void testReduce() {
    auto run = [](double sides, double angle) {
        cad::Modifier sub = cad::makeModifier("subdivision");
        sub.values[0] = 2;
        sub.values[1] = 1;
        cad::Modifier reduce = cad::makeModifier("reduce");
        reduce.values[0] = angle;
        reduce.values[1] = sides;
        return buildCube({sub, reduce});
    };
    const auto plain = buildCube({});
    const double volume = signedVolume(plain.scene.parts[0].mesh);
    auto result = run(4, 1);
    CHECK(result.ok());
    const cad::Mesh& cube = result.scene.parts[0].mesh;
    CHECK(cube.faceSizes.size() == 6 && cube.positions.size() == 24 && indicesValid(cube));
    CHECK(std::abs(signedVolume(cube) - volume) < 1e-3 * std::abs(volume) && watertight(cube));

    result = run(3, 1);
    CHECK(result.ok() && result.scene.parts[0].mesh.faceSizes.size() == 96);

    cad::Block cylinder = cad::makeBlock("cylinder");
    const auto before = cad::build([&] {
        cad::Document d;
        d.blocks.push_back(cylinder);
        return d;
    }());
    cylinder.modifiers = {cad::makeModifier("reduce")};
    cad::Document doc;
    doc.blocks.push_back(cylinder);
    const auto after = cad::build(doc);
    CHECK(after.ok() && indicesValid(after.scene.parts[0].mesh) && watertight(after.scene.parts[0].mesh));
    CHECK(std::abs(signedVolume(after.scene.parts[0].mesh) - signedVolume(before.scene.parts[0].mesh)) <
          1e-4 * std::abs(signedVolume(before.scene.parts[0].mesh)));
}

void testCreateFace() {
    auto run = [](std::vector<int> indices, double flip) {
        cad::Document doc;
        cad::Block cube = cad::makeBlock("cube");
        cube.modifiers = {selectionModifier("create_face", cad::SelectionKind::Vertex, std::move(indices), {flip})};
        doc.blocks.push_back(cube);
        return cad::build(doc);
    };
    auto result = run({0, 4, 6}, 0.0);
    CHECK(result.ok() && result.scene.parts[0].mesh.faceSizes.size() == 7 &&
          result.scene.parts[0].mesh.faceSizes.back() == 3);
    result = run({0, 4, 6, 2}, 1.0);
    CHECK(result.ok() && result.scene.parts[0].mesh.faceSizes.size() == 7 &&
          result.scene.parts[0].mesh.faceSizes.back() == 4);
    result = run({0, 4}, 0.0);
    CHECK(result.ok() && result.scene.parts[0].mesh.faceSizes.size() == 6);
    result = run({0, 4, 6, 4}, 0.0);
    CHECK(!result.ok());
}

void testLooseEdgesCarried() {
    cad::Block cube = cad::makeBlock("cube");
    cad::Modifier connect = cad::makeModifier("connect");
    connect.selection.kind = cad::SelectionKind::Vertex;
    connect.selection.indices = {0, 6};
    cube.modifiers.push_back(connect);
    CHECK(cad::applyModifiers(cube, 1).empty());

    cad::Document doc;
    doc.blocks.push_back(cube);
    doc.blocks[0].modifiers.push_back(cad::makeModifier("subdivision"));
    auto result = cad::build(doc);
    CHECK(result.ok() && result.scene.parts[0].mesh.looseEdges.size() == 4);
    for (const uint32_t index : result.scene.parts[0].mesh.looseEdges)
        CHECK(index < result.scene.parts[0].mesh.positions.size() / 3);

    doc.blocks[0].modifiers = {cad::makeModifier("mirror")};
    doc.blocks[0].modifiers[0].values = {1, 0, 0, 20, 0, 0};
    result = cad::build(doc);
    CHECK(result.ok() && result.scene.parts[0].mesh.looseEdges.size() == 4 &&
          result.scene.parts[0].mesh.looseEdges[2] == 8 + cube.mesh->looseEdges[0]);

    std::string obj, mtl;
    cad::writeObj(result.scene, obj, mtl, "", true);
    CHECK(obj.find("\nl ") != std::string::npos);
    cad::ObjImport imported;
    std::string error;
    CHECK(cad::parseObj(obj, imported, error) && imported.objects.size() == 1 &&
          imported.objects[0].mesh.looseEdges.size() == 4);
}

int main() {
    testLooseEdgesCarried();
    testCreateFace();
    testReduce();
    testPivot();
    testRemoveConnect();
    testMergeVertices();
    testApplyModifiers();
    testPivotKeepsMesh();
    testBoneBinding();
    testBake();
    testRegistry();
    testDefaultsBuild();
    testSolids();
    testSolidsEdgeParameters();
    testFlatShapes();
    testBlockValues();
    testTransform();
    testDiagnostics();
    testWarnings();
    testChildren();
    testLocalSpace();
    testMirror();
    testFaces();
    testSubdivision();
    testObjPolygons();
    testSelection();
    testObj();
    testEmptyAndCancel();
    if (failures == 0)
        std::puts("interpreter-test: ok");
    return failures == 0 ? 0 : 1;
}
