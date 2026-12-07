#include <cad/blocks.h>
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
    CHECK(onlyPart(cad::build(hex)).mesh.indices.size() == 15);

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
    cad::setParam(outOfRange, "size.x", 0);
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
    CHECK(r.diagnostics[2].message.find("Ukuran X") != std::string::npos);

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
    bad.blocks[0].values[0] = -5;
    const auto e = cad::build(bad);
    CHECK(!e.ok());
    CHECK(e.diagnostics.size() == 1);
    CHECK(e.diagnostics[0].block == 0);
    CHECK(e.scene.parts.size() == 1);
    CHECK(e.scene.parts[0].block == 3);

    cad::Document badChild = doc;
    badChild.blocks[0].children[0].values[0] = -5;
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

int main() {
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
    testObj();
    testEmptyAndCancel();
    if (failures == 0)
        std::puts("interpreter-test: ok");
    return failures == 0 ? 0 : 1;
}
