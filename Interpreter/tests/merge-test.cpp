#include <cad/blocks.h>
#include <cad/mesh_ops.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <utility>

namespace {

int failures = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

bool near(double a, double b, double eps = 2e-3) {
    return std::fabs(a - b) <= eps * std::max(1.0, std::fabs(b));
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
    return !edges.empty();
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

cad::Block shape(const char* type, double x, double y, double z, double rotZ = 0, double scale = 1) {
    cad::Block block = cad::makeBlock(type);
    cad::setParam(block, "pos.x", x);
    cad::setParam(block, "pos.y", y);
    cad::setParam(block, "pos.z", z);
    cad::setParam(block, "rot.z", rotZ);
    for (const char* axis : {"scale.x", "scale.y", "scale.z"})
        cad::setParam(block, axis, scale);
    return block;
}

cad::Mesh worldMesh(const cad::Block& block) {
    cad::Document doc;
    doc.blocks.push_back(block);
    const cad::EvalResult result = cad::build(doc);
    return cad::bakeTransform(result.scene.parts.at(0).mesh, result.scene.parts.at(0).transform);
}

struct Merged {
    cad::Mesh mesh;
    std::string problem;
    cad::MergeReport report;
};

Merged merge(const cad::Block& a, const cad::Block& b, bool force = false) {
    Merged m;
    m.mesh = worldMesh(a);
    m.problem = cad::mergeMeshes(m.mesh, worldMesh(b), {force}, &m.report);
    return m;
}

void expectSolid(const Merged& m, double volume) {
    CHECK(m.problem.empty());
    CHECK(!m.report.concatenated);
    CHECK(watertight(m.mesh));
    CHECK(cad::isClosedMesh(m.mesh));
    CHECK(near(signedVolume(m.mesh), volume));
}

void testClosed() {
    CHECK(cad::isClosedMesh(worldMesh(shape("cube", 0, 0, 0))));
    CHECK(cad::isClosedMesh(worldMesh(shape("sphere", 0, 0, 0))));
    CHECK(cad::isClosedMesh(worldMesh(shape("cylinder", 0, 0, 0))));
    CHECK(!cad::isClosedMesh(worldMesh(shape("rectangle", 0, 0, 0))));
    CHECK(!cad::isClosedMesh(worldMesh(shape("circle", 0, 0, 0))));
}

void testCubes() {
    const cad::Block a = shape("cube", 0, 0, 0);
    expectSolid(merge(a, shape("cube", 5, 5, 5)), 1875.0);
    expectSolid(merge(a, shape("cube", 0, 0, 10)), 2000.0);
    expectSolid(merge(a, shape("cube", 5, 0, 0)), 1500.0);
    expectSolid(merge(a, shape("cube", 5, 5, 0)), 1750.0);
    expectSolid(merge(a, shape("cube", 0, 0, 0, 0, 0.5)), 1000.0);
    expectSolid(merge(a, shape("cube", 0, 0, 0)), 1000.0);
    expectSolid(merge(a, shape("cube", 30, 0, 0)), 2000.0);
    expectSolid(merge(shape("cube", 0, 0, 0, 0, 0.5), a), 1000.0);
}

void testRotated() {
    const cad::Block a = shape("cube", 0, 0, 0);
    expectSolid(merge(a, shape("cube", 0, 0, 0, 45)), 2000.0 - 10.0 * 200.0 * std::tan(std::acos(-1.0) / 8.0));
}

void testSphere() {
    const cad::Mesh sphere = worldMesh(shape("sphere", 0, 0, 0));
    const cad::Mesh cube = worldMesh(shape("cube", 6, 0, 0));
    cad::Mesh result = sphere;
    CHECK(cad::mergeMeshes(result, cube).empty());
    CHECK(watertight(result));
    CHECK(cad::isClosedMesh(result));
    const double sum = signedVolume(sphere) + signedVolume(cube);
    const double volume = signedVolume(result);
    CHECK(volume < sum && volume > std::max(signedVolume(sphere), signedVolume(cube)));
    CHECK(result.faceSizes.size() > 6);
}

void testOpen() {
    const cad::Block a = shape("cube", 0, 0, 0);
    const cad::Block plate = shape("rectangle", 0, 0, 0, 0, 1);
    const Merged plain = merge(a, plate);
    CHECK(plain.problem.empty());
    CHECK(plain.report.concatenated);
    CHECK(plain.mesh.positions.size() / 3 == 8 + 4);

    const Merged forced = merge(a, plate, true);
    CHECK(forced.problem.empty());
    CHECK(!forced.report.concatenated);
    CHECK(!forced.mesh.indices.empty());
}

void testBuild() {
    cad::Document doc;
    cad::Block a = shape("cube", 20, 0, 0, 30);
    a.id = 1;
    cad::Block b = shape("cube", 20 + (5 * std::cos(std::acos(-1.0) / 6) - 5 * std::sin(std::acos(-1.0) / 6)),
                         5 * std::sin(std::acos(-1.0) / 6) + 5 * std::cos(std::acos(-1.0) / 6), 5, 30);
    b.id = 2;
    a.merges.push_back({2, false});
    doc.blocks.push_back(a);
    doc.blocks.push_back(b);
    cad::EvalResult result = cad::build(doc);
    CHECK(result.ok());
    CHECK(result.scene.parts.size() == 1);
    if (!result.scene.parts.empty()) {
        CHECK(result.scene.parts[0].block == 0);
        CHECK(watertight(result.scene.parts[0].mesh));
        CHECK(near(signedVolume(result.scene.parts[0].mesh), 1875.0));
    }

    cad::Document chain;
    cad::Block c = shape("cube", 0, 0, 0);
    c.id = 1;
    cad::Block d = shape("cube", 5, 5, 5);
    d.id = 2;
    cad::Block e = shape("cube", 10, 10, 10);
    e.id = 3;
    c.merges.push_back({2, false});
    d.merges.push_back({3, false});
    chain.blocks = {c, d, e};
    result = cad::build(chain);
    CHECK(result.ok());
    CHECK(result.scene.parts.size() == 1);
    if (!result.scene.parts.empty())
        CHECK(near(signedVolume(result.scene.parts[0].mesh), 1000.0 + 875.0 + 875.0));

    cad::Document cycle;
    cad::Block f = shape("cube", 0, 0, 0);
    f.id = 1;
    cad::Block g = shape("cube", 5, 0, 0);
    g.id = 2;
    f.merges.push_back({2, false});
    g.merges.push_back({1, false});
    cycle.blocks = {f, g};
    result = cad::build(cycle);
    CHECK(!result.ok());

    cad::Document missing;
    cad::Block h = shape("cube", 0, 0, 0);
    h.id = 1;
    h.merges.push_back({9, false});
    h.merges.push_back({1, false});
    missing.blocks = {h};
    result = cad::build(missing);
    CHECK(!result.ok());
    CHECK(result.scene.parts.size() == 1);
}

}  // namespace

int main() {
    testClosed();
    testCubes();
    testRotated();
    testSphere();
    testOpen();
    testBuild();
    if (failures == 0)
        std::puts("merge-test: ok");
    return failures == 0 ? 0 : 1;
}
