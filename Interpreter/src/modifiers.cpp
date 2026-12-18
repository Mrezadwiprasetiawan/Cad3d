#include <cad/blocks.h>
#include <cad/mesh_ops.h>
#include <cad/selection.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace cad {

namespace {

constexpr double kRange = 1e6;

void addTriple(std::vector<ParamDesc>& out, const std::string& row, const std::string& group,
               const std::string& prefix, const double (&defaults)[3]) {
    const char* const ids[3] = {"x", "y", "z"};
    const char* const labels[3] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; ++i)
        out.push_back({prefix + "." + ids[i], labels[i], row, group, ParamKind::Float, defaults[i], -kRange, kRange});
}

void mirrorApply(Mesh& mesh, const ParamView& v) {
    double n[3] = {v.number("n.x"), v.number("n.y"), v.number("n.z")};
    const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    for (double& c : n)
        c /= length;
    const double origin[3] = {v.number("p.x"), v.number("p.y"), v.number("p.z")};

    const std::size_t vertexCount = mesh.positions.size() / 3;
    const bool hasNormals = !mesh.normals.empty() && mesh.normals.size() == mesh.positions.size();

    mesh.positions.reserve(mesh.positions.size() * 2);
    for (std::size_t i = 0; i < vertexCount; ++i) {
        const double p[3] = {mesh.positions[i * 3], mesh.positions[i * 3 + 1], mesh.positions[i * 3 + 2]};
        const double d = (p[0] - origin[0]) * n[0] + (p[1] - origin[1]) * n[1] + (p[2] - origin[2]) * n[2];
        for (int k = 0; k < 3; ++k)
            mesh.positions.push_back(static_cast<float>(p[k] - 2.0 * d * n[k]));
    }

    if (hasNormals) {
        mesh.normals.reserve(mesh.normals.size() * 2);
        for (std::size_t i = 0; i < vertexCount; ++i) {
            const double q[3] = {mesh.normals[i * 3], mesh.normals[i * 3 + 1], mesh.normals[i * 3 + 2]};
            const double d = q[0] * n[0] + q[1] * n[1] + q[2] * n[2];
            for (int k = 0; k < 3; ++k)
                mesh.normals.push_back(static_cast<float>(q[k] - 2.0 * d * n[k]));
        }
    }

    ensureFaces(mesh);
    const auto offset = static_cast<uint32_t>(vertexCount);
    const std::size_t looseCount = mesh.looseEdges.size();
    for (std::size_t i = 0; i < looseCount; ++i)
        mesh.looseEdges.push_back(mesh.looseEdges[i] + offset);
    const std::size_t faceCount = mesh.faceSizes.size();
    const std::size_t cornerCount = mesh.faceIndices.size();
    mesh.faceSizes.reserve(faceCount * 2);
    mesh.faceIndices.reserve(cornerCount * 2);
    std::size_t cursor = 0;
    for (std::size_t f = 0; f < faceCount; ++f) {
        const std::size_t n = mesh.faceSizes[f];
        mesh.faceSizes.push_back(static_cast<uint32_t>(n));
        for (std::size_t i = 0; i < n; ++i)
            mesh.faceIndices.push_back(mesh.faceIndices[cursor + n - 1 - i] + offset);
        cursor += n;
    }
    triangulate(mesh);
}

void subdivisionApply(Mesh& mesh, const ParamView& v) {
    SubdivisionOptions options;
    options.levels = v.integer("level");
    options.simple = v.integer("type") == 1;
    options.keepCorners = v.integer("boundary") == 1;
    options.limit = v.integer("limit") == 1;
    subdivide(mesh, options);
}

std::string moveApply(Mesh& mesh, const ParamView& v, const Selection& selection) {
    const std::vector<uint32_t> verts = selectionVertices(mesh, selection);
    const double offset[3] = {v.number("d.x"), v.number("d.y"), v.number("d.z")};
    for (const uint32_t vertex : verts)
        for (uint32_t k = 0; k < 3; ++k)
            mesh.positions[vertex * 3 + k] += static_cast<float>(offset[k]);
    mesh.normals.clear();
    triangulate(mesh);
    return {};
}

std::string extrudeFace(Mesh& mesh, int faceIndex, double distance) {
    std::size_t begin = 0;
    for (int f = 0; f < faceIndex; ++f)
        begin += mesh.faceSizes[static_cast<std::size_t>(f)];
    const std::size_t size = mesh.faceSizes[static_cast<std::size_t>(faceIndex)];

    const std::vector<uint32_t> ring(mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(begin),
                                     mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(begin + size));
    double n[3] = {0, 0, 0};
    for (std::size_t i = 0; i < size; ++i) {
        const uint32_t a = ring[i], b = ring[(i + 1) % size];
        const double p[3] = {mesh.positions[a * 3], mesh.positions[a * 3 + 1], mesh.positions[a * 3 + 2]};
        const double q[3] = {mesh.positions[b * 3], mesh.positions[b * 3 + 1], mesh.positions[b * 3 + 2]};
        n[0] += (p[1] - q[1]) * (p[2] + q[2]);
        n[1] += (p[2] - q[2]) * (p[0] + q[0]);
        n[2] += (p[0] - q[0]) * (p[1] + q[1]);
    }
    const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (length < 1e-12)
        return "wajah " + std::to_string(faceIndex + 1) + " tidak punya arah normal (luas nol)";

    const auto base = static_cast<uint32_t>(mesh.positions.size() / 3);
    for (const uint32_t vertex : ring)
        for (uint32_t k = 0; k < 3; ++k)
            mesh.positions.push_back(mesh.positions[vertex * 3 + k] + static_cast<float>(n[k] / length * distance));

    for (std::size_t i = 0; i < size; ++i) {
        const uint32_t a = ring[i], b = ring[(i + 1) % size];
        addFace(mesh, {a, b, base + static_cast<uint32_t>((i + 1) % size), base + static_cast<uint32_t>(i)});
        mesh.faceIndices[begin + i] = base + static_cast<uint32_t>(i);
    }
    return {};
}

std::string extrudeApply(Mesh& mesh, const ParamView& v, const Selection& selection) {
    const double distance = v.number("distance");
    if (distance == 0.0)
        return "jarak tidak boleh nol";
    std::vector<int> faces = selection.indices;
    std::sort(faces.begin(), faces.end());
    faces.erase(std::unique(faces.begin(), faces.end()), faces.end());
    for (const int face : faces) {
        const std::string problem = extrudeFace(mesh, face, distance);
        if (!problem.empty())
            return problem;
    }
    mesh.normals.clear();
    triangulate(mesh);
    return {};
}

std::string mergeVerticesApply(Mesh& mesh, const ParamView& v, const Selection& selection) {
    std::vector<uint32_t> verts = selectionVertices(mesh, selection);
    if (verts.size() < 2)
        return "pilih minimal dua titik berbeda untuk digabung";
    ensureFaces(mesh);

    const std::size_t vertexCount = mesh.positions.size() / 3;
    const int mode = v.integer("mode");
    double target[3] = {0, 0, 0};
    if (mode == 0) {
        for (const uint32_t vertex : verts)
            for (uint32_t k = 0; k < 3; ++k)
                target[k] += mesh.positions[vertex * 3 + k];
        for (double& c : target)
            c /= static_cast<double>(verts.size());
    } else {
        const uint32_t source = static_cast<uint32_t>(
            mode == 1 ? selection.indices.front() : selection.indices.back());
        for (uint32_t k = 0; k < 3; ++k)
            target[k] = mesh.positions[source * 3 + k];
    }

    const uint32_t keeper = *std::min_element(verts.begin(), verts.end());
    std::vector<uint32_t> remap(vertexCount);
    for (std::size_t i = 0; i < vertexCount; ++i)
        remap[i] = static_cast<uint32_t>(i);
    for (const uint32_t vertex : verts)
        remap[vertex] = keeper;
    for (uint32_t k = 0; k < 3; ++k)
        mesh.positions[keeper * 3 + k] = static_cast<float>(target[k]);

    std::vector<uint32_t> sizes, corners;
    std::size_t cursor = 0;
    for (const uint32_t size : mesh.faceSizes) {
        std::vector<uint32_t> ring;
        for (uint32_t i = 0; i < size; ++i) {
            const uint32_t vertex = remap[mesh.faceIndices[cursor + i]];
            if (ring.empty() || ring.back() != vertex)
                ring.push_back(vertex);
        }
        while (ring.size() > 1 && ring.front() == ring.back())
            ring.pop_back();
        cursor += size;
        if (ring.size() < 3)
            continue;
        sizes.push_back(static_cast<uint32_t>(ring.size()));
        corners.insert(corners.end(), ring.begin(), ring.end());
    }
    if (sizes.empty())
        return "penggabungan titik menghapus semua wajah";

    std::vector<bool> removed(vertexCount, false);
    for (const uint32_t vertex : verts)
        if (vertex != keeper)
            removed[vertex] = true;
    std::vector<uint32_t> renumber(vertexCount, 0);
    std::vector<float> positions;
    uint32_t next = 0;
    for (std::size_t i = 0; i < vertexCount; ++i) {
        if (removed[i])
            continue;
        renumber[i] = next++;
        positions.insert(positions.end(), mesh.positions.begin() + static_cast<std::ptrdiff_t>(i * 3),
                         mesh.positions.begin() + static_cast<std::ptrdiff_t>(i * 3 + 3));
    }
    for (uint32_t& corner : corners)
        corner = renumber[corner];
    std::vector<uint32_t> looseKept;
    for (std::size_t e = 0; e + 1 < mesh.looseEdges.size(); e += 2) {
        const uint32_t a = renumber[remap[mesh.looseEdges[e]]], b = renumber[remap[mesh.looseEdges[e + 1]]];
        if (a != b) {
            looseKept.push_back(a);
            looseKept.push_back(b);
        }
    }
    mesh.looseEdges = std::move(looseKept);

    mesh.positions = std::move(positions);
    mesh.faceSizes = std::move(sizes);
    mesh.faceIndices = std::move(corners);
    mesh.normals.clear();
    triangulate(mesh);
    return {};
}

using Rings = std::vector<std::vector<uint32_t>>;

Rings toRings(const Mesh& mesh) {
    Rings rings;
    std::size_t cursor = 0;
    for (const uint32_t size : mesh.faceSizes) {
        rings.emplace_back(mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(cursor),
                           mesh.faceIndices.begin() + static_cast<std::ptrdiff_t>(cursor + size));
        cursor += size;
    }
    return rings;
}

void fromRings(Mesh& mesh, const Rings& rings) {
    const std::size_t vertexCount = mesh.positions.size() / 3;
    std::vector<uint32_t> renumber(vertexCount, 0);
    std::vector<bool> used(vertexCount, false);
    for (const auto& ring : rings)
        for (const uint32_t vertex : ring)
            used[vertex] = true;
    for (const uint32_t vertex : mesh.looseEdges)
        used[vertex] = true;
    std::vector<float> positions;
    uint32_t next = 0;
    for (std::size_t i = 0; i < vertexCount; ++i) {
        if (!used[i])
            continue;
        renumber[i] = next++;
        positions.insert(positions.end(), mesh.positions.begin() + static_cast<std::ptrdiff_t>(i * 3),
                         mesh.positions.begin() + static_cast<std::ptrdiff_t>(i * 3 + 3));
    }
    mesh.faceSizes.clear();
    mesh.faceIndices.clear();
    for (const auto& ring : rings) {
        mesh.faceSizes.push_back(static_cast<uint32_t>(ring.size()));
        for (const uint32_t vertex : ring)
            mesh.faceIndices.push_back(renumber[vertex]);
    }
    for (uint32_t& vertex : mesh.looseEdges)
        vertex = renumber[vertex];
    mesh.positions = std::move(positions);
    mesh.normals.clear();
    triangulate(mesh);
}

struct Vec {
    double x = 0, y = 0, z = 0;
};

Vec vertexAt(const Mesh& mesh, uint32_t i) {
    return {mesh.positions[i * 3], mesh.positions[i * 3 + 1], mesh.positions[i * 3 + 2]};
}

Vec minus(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double dotOf(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec crossOf(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double lengthOf(Vec a) { return std::sqrt(dotOf(a, a)); }

Vec ringNormal(const Mesh& mesh, const std::vector<uint32_t>& ring) {
    Vec n;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Vec a = vertexAt(mesh, ring[i]);
        const Vec b = vertexAt(mesh, ring[(i + 1) % ring.size()]);
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    const double len = lengthOf(n);
    if (len < 1e-18)
        return {};
    return {n.x / len, n.y / len, n.z / len};
}

bool straightAt(const Mesh& mesh, uint32_t before, uint32_t at, uint32_t after, double sinTolerance) {
    const Vec a = minus(vertexAt(mesh, at), vertexAt(mesh, before));
    const Vec b = minus(vertexAt(mesh, after), vertexAt(mesh, at));
    const double la = lengthOf(a);
    const double lb = lengthOf(b);
    if (la < 1e-12 || lb < 1e-12)
        return false;
    return dotOf(a, b) > 0 && lengthOf(crossOf(a, b)) <= sinTolerance * la * lb;
}

struct ReduceRegion {
    std::vector<std::size_t> faces;
    std::vector<uint32_t> outline;
    bool fixed = false;
};

void reduceApply(Mesh& mesh, const ParamView& v) {
    ensureFaces(mesh);
    if (mesh.faceSizes.empty())
        return;
    const double pi = 3.14159265358979323846;
    const double tolerance = std::clamp(v.number("angle"), 0.0, 45.0) * pi / 180.0;
    const double cosTolerance = std::cos(tolerance);
    const double sinTolerance = std::sin(tolerance) + 1e-9;
    const std::size_t maxSides = static_cast<std::size_t>(std::clamp(v.integer("maxSides"), 3, 64));

    const Rings rings = toRings(mesh);
    const std::size_t faceCount = rings.size();
    const std::size_t vertexCount = mesh.positions.size() / 3;

    std::vector<Vec> normals(faceCount);
    for (std::size_t f = 0; f < faceCount; ++f)
        normals[f] = ringNormal(mesh, rings[f]);

    const auto key = [vertexCount](uint32_t a, uint32_t b) { return static_cast<uint64_t>(a) * vertexCount + b; };
    std::unordered_map<uint64_t, long> owner;
    for (std::size_t f = 0; f < faceCount; ++f)
        for (std::size_t i = 0; i < rings[f].size(); ++i) {
            const uint64_t k = key(rings[f][i], rings[f][(i + 1) % rings[f].size()]);
            owner[k] = owner.count(k) ? -2 : static_cast<long>(f);
        }
    const auto neighbour = [&](uint32_t a, uint32_t b) -> long {
        const auto forward = owner.find(key(a, b));
        const auto back = owner.find(key(b, a));
        if (forward == owner.end() || back == owner.end() || forward->second < 0 || back->second < 0)
            return -1;
        return back->second;
    };

    std::vector<long> regionOf(faceCount, -1);
    std::vector<ReduceRegion> regions;
    for (std::size_t seed = 0; seed < faceCount; ++seed) {
        if (regionOf[seed] >= 0)
            continue;
        const long id = static_cast<long>(regions.size());
        regions.emplace_back();
        ReduceRegion& region = regions.back();
        const bool flat = lengthOf(normals[seed]) > 0.5;
        std::vector<std::size_t> stack{seed};
        regionOf[seed] = id;
        while (!stack.empty()) {
            const std::size_t f = stack.back();
            stack.pop_back();
            region.faces.push_back(f);
            if (!flat)
                continue;
            for (std::size_t i = 0; i < rings[f].size(); ++i) {
                const long g = neighbour(rings[f][i], rings[f][(i + 1) % rings[f].size()]);
                if (g < 0 || regionOf[static_cast<std::size_t>(g)] >= 0)
                    continue;
                if (dotOf(normals[seed], normals[static_cast<std::size_t>(g)]) < cosTolerance)
                    continue;
                regionOf[static_cast<std::size_t>(g)] = id;
                stack.push_back(static_cast<std::size_t>(g));
            }
        }
        std::sort(region.faces.begin(), region.faces.end());
    }

    for (ReduceRegion& region : regions) {
        if (region.faces.size() == 1) {
            region.outline = rings[region.faces[0]];
            continue;
        }
        std::unordered_map<uint32_t, std::vector<uint32_t>> next;
        std::size_t boundary = 0;
        for (const std::size_t f : region.faces)
            for (std::size_t i = 0; i < rings[f].size(); ++i) {
                const uint32_t a = rings[f][i];
                const uint32_t b = rings[f][(i + 1) % rings[f].size()];
                const long g = neighbour(a, b);
                if (g >= 0 && regionOf[static_cast<std::size_t>(g)] == regionOf[f])
                    continue;
                next[a].push_back(b);
                ++boundary;
            }
        bool simple = boundary >= 3;
        for (const auto& entry : next)
            simple = simple && entry.second.size() == 1;
        if (simple) {
            const uint32_t start = next.begin()->first;
            uint32_t at = start;
            do {
                region.outline.push_back(at);
                at = next[at][0];
            } while (at != start && region.outline.size() <= boundary && next.count(at));
            simple = at == start && region.outline.size() == boundary;
        }
        if (!simple) {
            region.outline.clear();
            region.fixed = true;
        }
    }

    std::vector<bool> loose(vertexCount, false);
    for (const uint32_t vertex : mesh.looseEdges)
        loose[vertex] = true;

    std::vector<std::vector<uint32_t>> simplified(regions.size());
    for (bool changed = true; changed;) {
        changed = false;
        std::vector<bool> blocked = loose;
        for (const ReduceRegion& region : regions)
            if (region.fixed)
                for (const std::size_t f : region.faces)
                    for (const uint32_t vertex : rings[f])
                        blocked[vertex] = true;
        std::vector<char> removable(vertexCount, 1);
        for (std::size_t vertex = 0; vertex < vertexCount; ++vertex)
            if (blocked[vertex])
                removable[vertex] = 0;
        for (const ReduceRegion& region : regions) {
            if (region.fixed)
                continue;
            const std::size_t n = region.outline.size();
            for (std::size_t i = 0; i < n; ++i) {
                const uint32_t at = region.outline[i];
                if (!straightAt(mesh, region.outline[(i + n - 1) % n], at, region.outline[(i + 1) % n], sinTolerance))
                    removable[at] = 0;
            }
        }
        for (std::size_t r = 0; r < regions.size(); ++r) {
            ReduceRegion& region = regions[r];
            if (region.fixed)
                continue;
            simplified[r].clear();
            for (const uint32_t vertex : region.outline)
                if (!removable[vertex])
                    simplified[r].push_back(vertex);
            bool ok = simplified[r].size() >= 3 && simplified[r].size() <= maxSides;
            if (ok && region.faces.size() > 1) {
                std::unordered_set<uint32_t> kept(simplified[r].begin(), simplified[r].end());
                for (const std::size_t f : region.faces)
                    for (const uint32_t vertex : rings[f])
                        if (loose[vertex] && !kept.count(vertex))
                            ok = false;
            }
            if (!ok) {
                region.fixed = true;
                changed = true;
            }
        }
    }

    Rings result;
    for (std::size_t r = 0; r < regions.size(); ++r) {
        const ReduceRegion& region = regions[r];
        if (!region.fixed) {
            result.push_back(simplified[r]);
            continue;
        }
        if (maxSides < 4 || region.faces.size() < 2) {
            for (const std::size_t f : region.faces)
                result.push_back(rings[f]);
            continue;
        }
        struct Candidate {
            double score;
            std::size_t f, g;
            std::vector<uint32_t> quad;
        };
        std::vector<Candidate> candidates;
        for (const std::size_t f : region.faces) {
            if (rings[f].size() != 3)
                continue;
            for (std::size_t i = 0; i < 3; ++i) {
                const uint32_t a = rings[f][i];
                const uint32_t b = rings[f][(i + 1) % 3];
                const uint32_t c = rings[f][(i + 2) % 3];
                const long g = neighbour(a, b);
                if (g < 0 || static_cast<std::size_t>(g) <= f || regionOf[static_cast<std::size_t>(g)] != static_cast<long>(r) ||
                    rings[static_cast<std::size_t>(g)].size() != 3)
                    continue;
                uint32_t d = 0;
                for (const uint32_t w : rings[static_cast<std::size_t>(g)])
                    if (w != a && w != b)
                        d = w;
                const std::vector<uint32_t> quad{a, d, b, c};
                const Vec n = normals[region.faces[0]];
                bool convex = true;
                double score = 0;
                for (std::size_t k = 0; k < 4; ++k) {
                    const Vec p = vertexAt(mesh, quad[(k + 3) % 4]);
                    const Vec q = vertexAt(mesh, quad[k]);
                    const Vec s = vertexAt(mesh, quad[(k + 1) % 4]);
                    const Vec e1 = minus(q, p);
                    const Vec e2 = minus(s, q);
                    const double l = lengthOf(e1) * lengthOf(e2);
                    if (l < 1e-18 || dotOf(crossOf(e1, e2), n) <= 1e-9 * l) {
                        convex = false;
                        break;
                    }
                    score += std::abs(dotOf(e1, e2) / l);
                }
                if (convex)
                    candidates.push_back({score, f, static_cast<std::size_t>(g), quad});
            }
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](const Candidate& l, const Candidate& r) { return l.score < r.score; });
        std::unordered_set<std::size_t> used;
        for (const Candidate& c : candidates) {
            if (used.count(c.f) || used.count(c.g))
                continue;
            used.insert(c.f);
            used.insert(c.g);
            result.push_back(c.quad);
        }
        for (const std::size_t f : region.faces)
            if (!used.count(f))
                result.push_back(rings[f]);
    }
    fromRings(mesh, result);
}

std::string removeApply(Mesh& mesh, const ParamView&, const Selection& selection) {
    ensureFaces(mesh);
    Rings rings = toRings(mesh);
    std::vector<bool> drop(rings.size(), false);
    std::vector<bool> dropLoose(mesh.looseEdges.size() / 2, false);

    if (selection.kind == SelectionKind::Face) {
        for (const int face : selection.indices)
            drop[static_cast<std::size_t>(face)] = true;
    } else if (selection.kind == SelectionKind::Vertex) {
        std::vector<bool> chosen(mesh.positions.size() / 3, false);
        for (const int vertex : selection.indices)
            chosen[static_cast<std::size_t>(vertex)] = true;
        for (std::size_t f = 0; f < rings.size(); ++f)
            for (const uint32_t vertex : rings[f])
                if (chosen[vertex])
                    drop[f] = true;
        for (std::size_t e = 0; e < dropLoose.size(); ++e)
            dropLoose[e] = chosen[mesh.looseEdges[e * 2]] || chosen[mesh.looseEdges[e * 2 + 1]];
    } else {
        const auto edges = uniqueEdges(mesh);
        for (const int index : selection.indices) {
            const auto& edge = edges[static_cast<std::size_t>(index)];
            for (std::size_t f = 0; f < rings.size(); ++f)
                for (std::size_t i = 0; i < rings[f].size(); ++i) {
                    const uint32_t a = rings[f][i], b = rings[f][(i + 1) % rings[f].size()];
                    if ((a == edge[0] && b == edge[1]) || (a == edge[1] && b == edge[0]))
                        drop[f] = true;
                }
            for (std::size_t e = 0; e < dropLoose.size(); ++e) {
                const uint32_t a = mesh.looseEdges[e * 2], b = mesh.looseEdges[e * 2 + 1];
                if ((a == edge[0] && b == edge[1]) || (a == edge[1] && b == edge[0]))
                    dropLoose[e] = true;
            }
        }
    }

    Rings kept;
    for (std::size_t f = 0; f < rings.size(); ++f)
        if (!drop[f])
            kept.push_back(rings[f]);
    if (kept.empty())
        return "penghapusan membuang semua wajah";
    std::vector<uint32_t> looseKept;
    for (std::size_t e = 0; e < dropLoose.size(); ++e)
        if (!dropLoose[e])
            looseKept.insert(looseKept.end(), mesh.looseEdges.begin() + static_cast<std::ptrdiff_t>(e * 2),
                             mesh.looseEdges.begin() + static_cast<std::ptrdiff_t>(e * 2 + 2));
    mesh.looseEdges = std::move(looseKept);
    fromRings(mesh, kept);
    return {};
}

std::string connectApply(Mesh& mesh, const ParamView&, const Selection& selection) {
    std::vector<int> order;
    for (const int vertex : selection.indices)
        if (order.empty() || order.back() != vertex)
            order.push_back(vertex);
    if (order.size() < 2)
        return "pilih minimal dua titik untuk dihubungkan";
    ensureFaces(mesh);
    Rings rings = toRings(mesh);

    for (std::size_t k = 0; k + 1 < order.size(); ++k) {
        const auto a = static_cast<uint32_t>(order[k]);
        const auto b = static_cast<uint32_t>(order[k + 1]);
        bool split = false, adjacent = false;
        for (std::size_t f = 0; f < rings.size() && !split; ++f) {
            const auto& ring = rings[f];
            const auto ia = std::find(ring.begin(), ring.end(), a);
            const auto ib = std::find(ring.begin(), ring.end(), b);
            if (ia == ring.end() || ib == ring.end())
                continue;
            const std::size_t n = ring.size();
            const std::size_t i = static_cast<std::size_t>(ia - ring.begin());
            const std::size_t j = static_cast<std::size_t>(ib - ring.begin());
            if ((i + 1) % n == j || (j + 1) % n == i) {
                adjacent = true;
                continue;
            }
            std::vector<uint32_t> first, second;
            for (std::size_t m = i;; m = (m + 1) % n) {
                first.push_back(ring[m]);
                if (m == j)
                    break;
            }
            for (std::size_t m = j;; m = (m + 1) % n) {
                second.push_back(ring[m]);
                if (m == i)
                    break;
            }
            rings[f] = std::move(first);
            rings.push_back(std::move(second));
            split = true;
        }
        if (split)
            continue;
        const std::string pair = "titik " + std::to_string(order[k] + 1) + " dan " + std::to_string(order[k + 1] + 1);
        if (adjacent)
            return pair + " sudah terhubung oleh sisi";
        for (std::size_t e = 0; e + 1 < mesh.looseEdges.size(); e += 2)
            if ((mesh.looseEdges[e] == a && mesh.looseEdges[e + 1] == b) ||
                (mesh.looseEdges[e] == b && mesh.looseEdges[e + 1] == a))
                return pair + " sudah terhubung oleh sisi";
        mesh.looseEdges.push_back(a);
        mesh.looseEdges.push_back(b);
    }
    fromRings(mesh, rings);
    return {};
}

std::string createFaceApply(Mesh& mesh, const ParamView& v, const Selection& selection) {
    std::vector<uint32_t> ring;
    for (const int vertex : selection.indices) {
        const auto id = static_cast<uint32_t>(vertex);
        if (std::find(ring.begin(), ring.end(), id) != ring.end())
            return "titik " + std::to_string(vertex + 1) + " dipilih lebih dari sekali";
        ring.push_back(id);
    }
    if (ring.size() < 3)
        return "pilih minimal tiga titik berbeda untuk membuat wajah";
    ensureFaces(mesh);
    if (v.number("flip") > 0.5)
        std::reverse(ring.begin(), ring.end());
    mesh.faceSizes.push_back(static_cast<uint32_t>(ring.size()));
    mesh.faceIndices.insert(mesh.faceIndices.end(), ring.begin(), ring.end());
    std::vector<uint32_t> looseKept;
    for (std::size_t e = 0; e + 1 < mesh.looseEdges.size(); e += 2) {
        const uint32_t a = mesh.looseEdges[e], b = mesh.looseEdges[e + 1];
        bool covered = false;
        for (std::size_t i = 0; i < ring.size() && !covered; ++i) {
            const uint32_t p = ring[i], q = ring[(i + 1) % ring.size()];
            covered = (p == a && q == b) || (p == b && q == a);
        }
        if (!covered) {
            looseKept.push_back(a);
            looseKept.push_back(b);
        }
    }
    mesh.looseEdges = std::move(looseKept);
    mesh.normals.clear();
    triangulate(mesh);
    return {};
}

std::string mirrorCheck(const ParamView& v) {
    const double x = v.number("n.x"), y = v.number("n.y"), z = v.number("n.z");
    if (std::sqrt(x * x + y * y + z * z) < 1e-9)
        return "vektor normal tidak boleh nol";
    return {};
}

std::vector<ModifierType> createModifiers() {
    std::vector<ModifierType> types;

    ModifierType mirror;
    mirror.id = "mirror";
    mirror.label = "Cermin";
    const double normal[3] = {1, 0, 0};
    const double position[3] = {0, 0, 0};
    addTriple(mirror.params, "Normal", "Bidang cermin", "n", normal);
    addTriple(mirror.params, "Posisi", "Bidang cermin", "p", position);
    mirror.apply = &mirrorApply;
    mirror.checker = &mirrorCheck;
    types.push_back(std::move(mirror));


    ModifierType subdivision;
    subdivision.id = "subdivision";
    subdivision.label = "Subdivisi (perhalus)";
    subdivision.params.push_back({"level", "Level", "Level", "Subdivisi", ParamKind::Int, 1, 1, 5});
    subdivision.params.push_back({"type", "Tipe", "Tipe", "Subdivisi", ParamKind::Choice, 0, 0, 1,
                                  {"Catmull-Clark", "Simple"}});
    subdivision.params.push_back({"boundary", "Tepi", "Tepi", "Subdivisi", ParamKind::Choice, 0, 0, 1,
                                  {"Semua halus", "Jaga sudut"}});
    subdivision.params.push_back({"limit", "Limit surface", "Limit surface", "Subdivisi", ParamKind::Bool, 0, 0, 1});
    subdivision.apply = &subdivisionApply;
    types.push_back(std::move(subdivision));

    ModifierType move;
    move.id = "move";
    move.label = "Geser";
    move.usesSelection = true;
    move.defaultKind = SelectionKind::Vertex;
    const double none[3] = {0, 0, 0};
    addTriple(move.params, "Geser", "Geser", "d", none);
    move.applySelected = &moveApply;
    types.push_back(std::move(move));

    ModifierType extrude;
    extrude.id = "extrude";
    extrude.label = "Extrude";
    extrude.selectionKinds = 1u << static_cast<unsigned>(SelectionKind::Face);
    extrude.usesSelection = true;
    extrude.params.push_back({"distance", "Jarak", "Jarak", "Extrude", ParamKind::Float, 1, -kRange, kRange});
    extrude.applySelected = &extrudeApply;
    types.push_back(std::move(extrude));

    ModifierType mergeVertices;
    mergeVertices.id = "merge_vertices";
    mergeVertices.label = "Gabung titik";
    mergeVertices.selectionKinds = 1u << static_cast<unsigned>(SelectionKind::Vertex);
    mergeVertices.usesSelection = true;
    mergeVertices.defaultKind = SelectionKind::Vertex;
    mergeVertices.minSelection = 2;
    mergeVertices.reindexes = true;
    mergeVertices.params.push_back({"mode", "Posisi hasil", "Posisi hasil", "Gabung titik", ParamKind::Choice, 0, 0, 2,
                                    {"Di tengah", "Di titik pertama", "Di titik terakhir"}});
    mergeVertices.applySelected = &mergeVerticesApply;
    types.push_back(std::move(mergeVertices));

    ModifierType remove;
    remove.id = "remove";
    remove.label = "Hapus";
    remove.selectionKinds = 7u;
    remove.usesSelection = true;
    remove.defaultKind = SelectionKind::Vertex;
    remove.reindexes = true;
    remove.applySelected = &removeApply;
    types.push_back(std::move(remove));

    ModifierType connect;
    connect.id = "connect";
    connect.label = "Hubungkan";
    connect.selectionKinds = 1u << static_cast<unsigned>(SelectionKind::Vertex);
    connect.usesSelection = true;
    connect.defaultKind = SelectionKind::Vertex;
    connect.minSelection = 2;
    connect.applySelected = &connectApply;
    types.push_back(std::move(connect));

    ModifierType createFace;
    createFace.id = "create_face";
    createFace.label = "Buat wajah";
    createFace.selectionKinds = 1u << static_cast<unsigned>(SelectionKind::Vertex);
    createFace.usesSelection = true;
    createFace.defaultKind = SelectionKind::Vertex;
    createFace.minSelection = 3;
    createFace.params.push_back({"flip", "Balik arah", "Balik arah", "Buat wajah", ParamKind::Bool, 0, 0, 1});
    createFace.applySelected = &createFaceApply;
    types.push_back(std::move(createFace));

    ModifierType reduce;
    reduce.id = "reduce";
    reduce.label = "Reduksi";
    reduce.params.push_back({"angle", "Toleransi sudut", "Toleransi sudut", "Reduksi", ParamKind::Float, 1, 0, 45});
    reduce.params.push_back({"maxSides", "Sisi maksimum", "Sisi maksimum", "Reduksi", ParamKind::Int, 4, 3, 64});
    reduce.apply = &reduceApply;
    types.push_back(std::move(reduce));

    return types;
}

}  // namespace

const std::vector<ModifierType>& modifierTypes() {
    static const std::vector<ModifierType> types = createModifiers();
    return types;
}

const ModifierType* findModifierType(std::string_view id) {
    for (const ModifierType& type : modifierTypes())
        if (type.id == id)
            return &type;
    return nullptr;
}

Modifier makeModifier(std::string_view typeId) {
    Modifier modifier;
    const ModifierType* type = findModifierType(typeId);
    if (!type)
        return modifier;
    modifier.type = type->id;
    for (const ParamDesc& param : type->params)
        modifier.values.push_back(param.def);
    if (type->usesSelection) {
        modifier.selection.kind = type->defaultKind;
    }
    return modifier;
}

std::array<double, 3> blockPivot(const ParamView& view, const Mesh& base) {
    switch (static_cast<int>(std::lround(view.number("pivot")))) {
    case 1:
        return boundsCenter(base);
    case 2:
        return massCenter(base);
    case 3:
        return {view.number("pivotAt.x"), view.number("pivotAt.y"), view.number("pivotAt.z")};
    default:
        return {0, 0, 0};
    }
}

void freezePivot(Block& block, const std::array<double, 3>& pivot) {
    const BlockType* type = findBlockType(block.type);
    if (!type)
        return;
    const int mode = paramIndex(*type, "pivot");
    if (mode < 0 || static_cast<std::size_t>(mode) >= block.values.size())
        return;
    const double current = block.values[static_cast<std::size_t>(mode)];
    if (current != 1.0 && current != 2.0)
        return;
    block.values[static_cast<std::size_t>(mode)] = 3.0;
    const char* ids[3] = {"pivotAt.x", "pivotAt.y", "pivotAt.z"};
    for (int k = 0; k < 3; ++k) {
        const int index = paramIndex(*type, ids[k]);
        if (index >= 0 && static_cast<std::size_t>(index) < block.values.size())
            block.values[static_cast<std::size_t>(index)] = pivot[static_cast<std::size_t>(k)];
    }
}

namespace {

std::array<double, 3> rotateScaled(const ParamView& view, const std::array<double, 3>& d) {
    constexpr double kRadians = 3.14159265358979323846 / 180.0;
    double x = d[0] * view.number("scale.x");
    double y = d[1] * view.number("scale.y");
    double z = d[2] * view.number("scale.z");
    double c = std::cos(view.number("rot.x") * kRadians), s = std::sin(view.number("rot.x") * kRadians);
    double ny = c * y - s * z;
    double nz = s * y + c * z;
    y = ny;
    z = nz;
    c = std::cos(view.number("rot.y") * kRadians);
    s = std::sin(view.number("rot.y") * kRadians);
    double nx = c * x + s * z;
    nz = -s * x + c * z;
    x = nx;
    z = nz;
    c = std::cos(view.number("rot.z") * kRadians);
    s = std::sin(view.number("rot.z") * kRadians);
    nx = c * x - s * y;
    ny = s * x + c * y;
    return {nx, ny, z};
}

}  // namespace

bool setValueKeepingMesh(Block& block, int index, double value) {
    const BlockType* type = findBlockType(block.type);
    if (index < 0 || static_cast<std::size_t>(index) >= block.values.size())
        return false;
    const std::string& id = type && static_cast<std::size_t>(index) < type->params.size() ? type->params[static_cast<std::size_t>(index)].id : std::string();
    const bool pivotParam = id == "pivot" || id == "pivotAt.x" || id == "pivotAt.y" || id == "pivotAt.z";
    if (!type || !pivotParam || block.values.size() != type->params.size() || (type->usesMesh && !block.mesh)) {
        block.values[static_cast<std::size_t>(index)] = value;
        return false;
    }

    const Mesh base = type->usesMesh ? *block.mesh : type->builder(ParamView(type->params, block.values));
    const std::array<double, 3> before = blockPivot(ParamView(type->params, block.values), base);
    const double oldMode = block.values[static_cast<std::size_t>(paramIndex(*type, "pivot"))];
    block.values[static_cast<std::size_t>(index)] = value;
    if (id == "pivot" && std::lround(value) == 3 && std::lround(oldMode) != 3) {
        const char* ids[3] = {"pivotAt.x", "pivotAt.y", "pivotAt.z"};
        for (int k = 0; k < 3; ++k)
            block.values[static_cast<std::size_t>(paramIndex(*type, ids[k]))] = before[static_cast<std::size_t>(k)];
    }
    const ParamView view(type->params, block.values);
    const std::array<double, 3> after = blockPivot(view, base);
    const std::array<double, 3> shift = rotateScaled(view, {after[0] - before[0], after[1] - before[1], after[2] - before[2]});
    const char* posIds[3] = {"pos.x", "pos.y", "pos.z"};
    bool moved = false;
    for (int k = 0; k < 3; ++k) {
        if (shift[static_cast<std::size_t>(k)] == 0.0)
            continue;
        block.values[static_cast<std::size_t>(paramIndex(*type, posIds[k]))] += shift[static_cast<std::size_t>(k)];
        moved = true;
    }
    return moved;
}

bool replaceBlockMesh(Block& block, Mesh mesh) {
    const BlockType* type = findBlockType(block.type);
    const BlockType* meshType = findBlockType("mesh");
    if (!type || !meshType || block.values.size() != type->params.size())
        return false;
    Block applied = makeBlock("mesh");
    for (std::size_t p = 0; p < applied.values.size(); ++p) {
        const int source = paramIndex(*type, meshType->params[p].id);
        if (source >= 0)
            applied.values[p] = block.values[static_cast<std::size_t>(source)];
    }
    ensureFaces(mesh);
    block.type = applied.type;
    block.values = std::move(applied.values);
    block.mesh = std::make_shared<const Mesh>(std::move(mesh));
    return true;
}

std::string applyModifiers(Block& block, std::size_t count) {
    const BlockType* type = findBlockType(block.type);
    if (!type)
        return "tipe block tidak dikenal";
    if (count == 0 || count > block.modifiers.size())
        return "jumlah modifier tidak valid";
    if (block.values.size() != type->params.size())
        return "jumlah nilai tidak sesuai";
    if (type->usesMesh && !block.mesh)
        return "block tidak memiliki data mesh";

    Mesh mesh = type->usesMesh ? *block.mesh : type->builder(ParamView(type->params, block.values));
    const std::array<double, 3> pivot = blockPivot(ParamView(type->params, block.values), mesh);
    for (std::size_t m = 0; m < count; ++m) {
        const Modifier& modifier = block.modifiers[m];
        const ModifierType* modifierType = findModifierType(modifier.type);
        if (!modifierType)
            return "tipe modifier tidak dikenal";
        if (modifier.values.size() != modifierType->params.size())
            return modifierType->label + ": jumlah nilai tidak sesuai";
        for (std::size_t p = 0; p < modifierType->params.size(); ++p) {
            const ParamDesc& param = modifierType->params[p];
            if (!(modifier.values[p] >= param.min && modifier.values[p] <= param.max))
                return modifierType->label + ": " + param.label + " di luar rentang";
        }
        const ParamView view(modifierType->params, modifier.values);
        if (modifierType->checker) {
            const std::string problem = modifierType->checker(view);
            if (!problem.empty())
                return modifierType->label + ": " + problem;
        }
        if (!modifierType->usesSelection) {
            modifierType->apply(mesh, view);
            continue;
        }
        if (!(modifierType->selectionKinds & (1u << static_cast<unsigned>(modifier.selection.kind))))
            return modifierType->label + ": jenis seleksi tidak didukung";
        ensureFaces(mesh);
        if (modifier.selection.indices.empty())
            continue;
        if (!selectionInRange(mesh, modifier.selection))
            return modifierType->label + ": ada elemen di luar jangkauan";
        const std::string problem = modifierType->applySelected(mesh, view, modifier.selection);
        if (!problem.empty())
            return modifierType->label + ": " + problem;
    }

    replaceBlockMesh(block, std::move(mesh));
    freezePivot(block, pivot);
    block.modifiers.erase(block.modifiers.begin(), block.modifiers.begin() + static_cast<std::ptrdiff_t>(count));
    return {};
}

namespace {

bool dropMissingBones(std::vector<Block>& blocks, const Animation& animation) {
    bool changed = false;
    for (Block& block : blocks) {
        if (block.bone != 0 && !findBone(animation, block.bone)) {
            block.bone = 0;
            changed = true;
        }
        if (block.skin.armature != 0) {
            if (!findArmature(animation, block.skin.armature)) {
                block.skin = Skin{};
                changed = true;
            } else {
                const std::size_t before = block.skin.overrides.size();
                for (SkinVertex& o : block.skin.overrides)
                    std::erase_if(o.weights, [&](const Influence& i) {
                        const Bone* bone = findBone(animation, i.bone);
                        return !bone || bone->armature != block.skin.armature;
                    });
                std::erase_if(block.skin.overrides, [](const SkinVertex& o) { return o.weights.empty(); });
                changed = changed || before != block.skin.overrides.size();
            }
        }
        if (block.skin.armature != 0 && block.bone != 0) {
            block.bone = 0;
            changed = true;
        }
        changed = dropMissingBones(block.children, animation) || changed;
    }
    return changed;
}

}  // namespace

bool dropMissingBones(Document& document) {
    return dropMissingBones(document.blocks, document.animation);
}

}  // namespace cad
