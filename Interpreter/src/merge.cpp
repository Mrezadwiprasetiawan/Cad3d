#include <cad/mesh_ops.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <set>
#include <unordered_map>
#include <utility>

namespace cad {

namespace {

struct Vec {
    double x = 0, y = 0, z = 0;
};

Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec operator*(Vec a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double length(Vec a) { return std::sqrt(dot(a, a)); }

using Point2 = std::array<double, 2>;

double cross2(const Point2& a, const Point2& b) { return a[0] * b[1] - a[1] * b[0]; }
Point2 sub2(const Point2& a, const Point2& b) { return {a[0] - b[0], a[1] - b[1]}; }
double length2(const Point2& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1]); }

std::uint64_t cellKey(long long x, long long y, long long z) {
    return (static_cast<std::uint64_t>(x) * 73856093ULL) ^ (static_cast<std::uint64_t>(y) * 19349663ULL) ^
           (static_cast<std::uint64_t>(z) * 83492791ULL);
}

class PointStore {
public:
    explicit PointStore(double eps) : eps_(eps), cell_(eps * 16.0) {}

    int add(const Vec& v) {
        const int found = find(v);
        if (found >= 0)
            return found;
        const int id = static_cast<int>(points_.size());
        points_.push_back(v);
        cells_[cellKey(cellOf(v.x), cellOf(v.y), cellOf(v.z))].push_back(id);
        return id;
    }

    int find(const Vec& v) const {
        const long long cx = cellOf(v.x), cy = cellOf(v.y), cz = cellOf(v.z);
        for (long long dx = -1; dx <= 1; ++dx)
            for (long long dy = -1; dy <= 1; ++dy)
                for (long long dz = -1; dz <= 1; ++dz) {
                    const auto it = cells_.find(cellKey(cx + dx, cy + dy, cz + dz));
                    if (it == cells_.end())
                        continue;
                    for (const int id : it->second)
                        if (length(points_[static_cast<std::size_t>(id)] - v) <= eps_)
                            return id;
                }
        return -1;
    }

    const Vec& at(int id) const { return points_[static_cast<std::size_t>(id)]; }
    int size() const { return static_cast<int>(points_.size()); }
    double eps() const { return eps_; }

private:
    long long cellOf(double v) const { return static_cast<long long>(std::floor(v / cell_)); }

    double eps_;
    double cell_;
    std::vector<Vec> points_;
    std::unordered_map<std::uint64_t, std::vector<int>> cells_;
};

struct TriGeom {
    Vec p[3];
    Vec n;
    Vec lo, hi;
    bool ok = false;
};

TriGeom makeGeom(const PointStore& store, const int v[3]) {
    TriGeom g;
    for (int k = 0; k < 3; ++k)
        g.p[k] = store.at(v[k]);
    const Vec c = cross(g.p[1] - g.p[0], g.p[2] - g.p[0]);
    const double l = length(c);
    g.ok = l > 1e-24;
    g.n = g.ok ? c * (1.0 / l) : Vec{};
    g.lo = g.hi = g.p[0];
    for (int k = 1; k < 3; ++k) {
        g.lo = {std::min(g.lo.x, g.p[k].x), std::min(g.lo.y, g.p[k].y), std::min(g.lo.z, g.p[k].z)};
        g.hi = {std::max(g.hi.x, g.p[k].x), std::max(g.hi.y, g.p[k].y), std::max(g.hi.z, g.p[k].z)};
    }
    return g;
}

struct Tri {
    int v[3];
    int face;
};

struct Side {
    std::vector<std::vector<int>> faces;
    std::vector<int> faceTriStart;
    std::vector<Tri> tris;
    std::vector<TriGeom> geoms;
    Vec lo, hi;
    bool closed = false;
};

bool closedRings(const std::vector<std::vector<int>>& rings) {
    if (rings.empty())
        return false;
    std::map<std::pair<int, int>, int> directed;
    for (const auto& ring : rings)
        for (std::size_t k = 0; k < ring.size(); ++k)
            ++directed[{ring[k], ring[(k + 1) % ring.size()]}];
    for (const auto& [edge, count] : directed) {
        if (count != 1)
            return false;
        const auto reverse = directed.find({edge.second, edge.first});
        if (reverse == directed.end() || reverse->second != 1)
            return false;
    }
    return true;
}

std::string buildSide(Mesh mesh, PointStore& store, Side& side) {
    ensureFaces(mesh);
    const std::size_t vertexCount = mesh.positions.size() / 3;
    std::vector<int> id(vertexCount);
    for (std::size_t i = 0; i < vertexCount; ++i)
        id[i] = store.add({mesh.positions[i * 3], mesh.positions[i * 3 + 1], mesh.positions[i * 3 + 2]});

    Mesh clean;
    clean.positions = mesh.positions;
    std::size_t cursor = 0;
    for (const uint32_t n : mesh.faceSizes) {
        if (cursor + n > mesh.faceIndices.size())
            return "data wajah mesh tidak valid";
        std::vector<uint32_t> ring;
        for (uint32_t k = 0; k < n; ++k) {
            const uint32_t v = mesh.faceIndices[cursor + k];
            if (v >= vertexCount)
                return "indeks titik mesh di luar jangkauan";
            if (!ring.empty() && id[ring.back()] == id[v])
                continue;
            ring.push_back(v);
        }
        cursor += n;
        while (ring.size() > 1 && id[ring.front()] == id[ring.back()])
            ring.pop_back();
        if (ring.size() < 3)
            continue;
        addFace(clean, ring.data(), ring.size());
    }
    triangulate(clean);

    std::size_t expected = 0;
    for (const uint32_t n : clean.faceSizes)
        expected += n - 2;
    if (clean.indices.size() != expected * 3)
        return "triangulasi mesh tidak konsisten";

    std::size_t at = 0;
    for (std::size_t f = 0; f < clean.faceSizes.size(); ++f) {
        const uint32_t n = clean.faceSizes[f];
        std::vector<int> ring;
        for (uint32_t k = 0; k < n; ++k)
            ring.push_back(id[clean.faceIndices[at + k]]);
        at += n;
        side.faces.push_back(std::move(ring));
    }
    std::size_t tri = 0;
    for (std::size_t f = 0; f < clean.faceSizes.size(); ++f) {
        side.faceTriStart.push_back(static_cast<int>(side.tris.size()));
        for (uint32_t k = 0; k + 2 < clean.faceSizes[f]; ++k, ++tri) {
            Tri t;
            for (int c = 0; c < 3; ++c)
                t.v[c] = id[clean.indices[tri * 3 + static_cast<std::size_t>(c)]];
            t.face = static_cast<int>(f);
            side.tris.push_back(t);
        }
    }
    side.faceTriStart.push_back(static_cast<int>(side.tris.size()));

    side.closed = closedRings(side.faces);
    return {};
}

void finishSide(const PointStore& store, Side& side) {
    side.geoms.clear();
    bool first = true;
    for (const Tri& t : side.tris) {
        side.geoms.push_back(makeGeom(store, t.v));
        const TriGeom& g = side.geoms.back();
        if (first) {
            side.lo = g.lo;
            side.hi = g.hi;
            first = false;
        } else {
            side.lo = {std::min(side.lo.x, g.lo.x), std::min(side.lo.y, g.lo.y), std::min(side.lo.z, g.lo.z)};
            side.hi = {std::max(side.hi.x, g.hi.x), std::max(side.hi.y, g.hi.y), std::max(side.hi.z, g.hi.z)};
        }
    }
}

struct Seg {
    int a, b;
};

bool clipToTriangle(const Vec& s0, const Vec& s1, const TriGeom& tri, double eps, double& t0, double& t1) {
    for (int k = 0; k < 3; ++k) {
        const Vec a = tri.p[k], b = tri.p[(k + 1) % 3];
        const Vec m = cross(tri.n, b - a);
        const double ml = length(m);
        if (ml < 1e-18)
            continue;
        const double f0 = dot(m, s0 - a) / ml, f1 = dot(m, s1 - a) / ml;
        if (f0 < -eps && f1 < -eps)
            return false;
        if (f0 < -eps) {
            if (f1 <= 0)
                return false;
            t0 = std::max(t0, f0 / (f0 - f1));
        } else if (f1 < -eps) {
            if (f0 <= 0)
                return false;
            t1 = std::min(t1, f0 / (f0 - f1));
        }
    }
    return t0 < t1;
}

bool within(const double (&d)[3], double eps) {
    return std::fabs(d[0]) <= eps && std::fabs(d[1]) <= eps && std::fabs(d[2]) <= eps;
}

void clipEdgesInto(PointStore& store, const TriGeom& edgesOf, const TriGeom& clipBy, std::vector<Seg>& out) {
    const double eps = store.eps();
    for (int k = 0; k < 3; ++k) {
        const Vec s0 = edgesOf.p[k], s1 = edgesOf.p[(k + 1) % 3];
        double t0 = 0, t1 = 1;
        if (!clipToTriangle(s0, s1, clipBy, eps, t0, t1))
            continue;
        const Vec a = s0 + (s1 - s0) * t0, b = s0 + (s1 - s0) * t1;
        if (length(b - a) <= eps)
            continue;
        const int ia = store.add(a), ib = store.add(b);
        if (ia != ib)
            out.push_back({ia, ib});
    }
}

void intersectPair(PointStore& store, const TriGeom& t, const TriGeom& u, std::vector<Seg>& segT,
                   std::vector<Seg>& segU) {
    const double eps = store.eps();
    double dT[3], dU[3];
    for (int k = 0; k < 3; ++k) {
        dT[k] = dot(u.n, t.p[k] - u.p[0]);
        dU[k] = dot(t.n, u.p[k] - t.p[0]);
    }
    const bool tFlat = within(dT, eps), uFlat = within(dU, eps);
    if (tFlat || uFlat) {
        if (tFlat && uFlat) {
            clipEdgesInto(store, u, t, segT);
            clipEdgesInto(store, t, u, segU);
        }
        return;
    }
    if ((dT[0] > eps && dT[1] > eps && dT[2] > eps) || (dT[0] < -eps && dT[1] < -eps && dT[2] < -eps))
        return;
    if ((dU[0] > eps && dU[1] > eps && dU[2] > eps) || (dU[0] < -eps && dU[1] < -eps && dU[2] < -eps))
        return;

    Vec points[6];
    int count = 0;
    for (int k = 0; k < 3; ++k)
        if (std::fabs(dT[k]) <= eps)
            points[count++] = t.p[k];
    for (int k = 0; k < 3; ++k) {
        const int j = (k + 1) % 3;
        if ((dT[k] > eps && dT[j] < -eps) || (dT[k] < -eps && dT[j] > eps))
            points[count++] = t.p[k] + (t.p[j] - t.p[k]) * (dT[k] / (dT[k] - dT[j]));
    }
    if (count < 2)
        return;
    int bi = 0, bj = 1;
    double best = -1;
    for (int i = 0; i < count; ++i)
        for (int j = i + 1; j < count; ++j) {
            const double d = length(points[i] - points[j]);
            if (d > best) {
                best = d;
                bi = i;
                bj = j;
            }
        }
    const Vec s0 = points[bi], s1 = points[bj];
    double t0 = 0, t1 = 1;
    if (!clipToTriangle(s0, s1, u, eps, t0, t1))
        return;
    const Vec a = s0 + (s1 - s0) * t0, b = s0 + (s1 - s0) * t1;
    if (length(b - a) <= eps)
        return;
    const int ia = store.add(a), ib = store.add(b);
    if (ia == ib)
        return;
    segT.push_back({ia, ib});
    segU.push_back({ia, ib});
}

double segmentDistance2(const Point2& p, const Point2& q, const Point2& r, const Point2& s) {
    const Point2 d1 = sub2(q, p), d2 = sub2(s, r);
    const double denom = cross2(d1, d2);
    if (std::fabs(denom) > 1e-18) {
        const double t = cross2(sub2(r, p), d2) / denom;
        const double w = cross2(sub2(r, p), d1) / denom;
        if (t >= 0 && t <= 1 && w >= 0 && w <= 1)
            return 0;
    }
    const auto pointSegment = [](const Point2& x, const Point2& a, const Point2& b) {
        const Point2 ab = sub2(b, a);
        const double l2 = ab[0] * ab[0] + ab[1] * ab[1];
        double t = l2 > 0 ? ((x[0] - a[0]) * ab[0] + (x[1] - a[1]) * ab[1]) / l2 : 0;
        t = std::clamp(t, 0.0, 1.0);
        return length2({x[0] - (a[0] + ab[0] * t), x[1] - (a[1] + ab[1] * t)});
    };
    return std::min({pointSegment(p, r, s), pointSegment(q, r, s), pointSegment(r, p, q), pointSegment(s, p, q)});
}

struct Planar {
    std::vector<int> ids;
    std::vector<Point2> xy;
    std::set<std::pair<int, int>> edges;
};

std::vector<std::vector<int>> splitTriangle(PointStore& store, const int tri[3], const std::vector<Seg>& segs) {
    const double eps = store.eps();
    const Vec p0 = store.at(tri[0]), p1 = store.at(tri[1]), p2 = store.at(tri[2]);
    Vec n = cross(p1 - p0, p2 - p0);
    const double nl = length(n);
    if (nl < 1e-24)
        return {{tri[0], tri[1], tri[2]}};
    n = n * (1.0 / nl);
    const Vec u = (p1 - p0) * (1.0 / length(p1 - p0));
    const Vec v = cross(n, u);

    Planar g;
    std::map<int, int> local;
    const auto node = [&](int id) {
        const auto it = local.find(id);
        if (it != local.end())
            return it->second;
        const Vec d = store.at(id) - p0;
        const int index = static_cast<int>(g.ids.size());
        local[id] = index;
        g.ids.push_back(id);
        g.xy.push_back({dot(d, u), dot(d, v)});
        return index;
    };

    std::vector<std::pair<int, int>> original;
    for (int k = 0; k < 3; ++k)
        original.emplace_back(node(tri[k]), node(tri[(k + 1) % 3]));
    for (const Seg& s : segs) {
        const int a = node(s.a), b = node(s.b);
        if (a != b)
            original.emplace_back(a, b);
    }

    for (std::size_t i = 0; i < original.size(); ++i)
        for (std::size_t j = i + 1; j < original.size(); ++j) {
            const Point2 a = g.xy[static_cast<std::size_t>(original[i].first)];
            const Point2 b = g.xy[static_cast<std::size_t>(original[i].second)];
            const Point2 c = g.xy[static_cast<std::size_t>(original[j].first)];
            const Point2 d = g.xy[static_cast<std::size_t>(original[j].second)];
            const Point2 r = sub2(b, a), s = sub2(d, c);
            const double lr = length2(r), ls = length2(s);
            const double denom = cross2(r, s);
            if (lr < 1e-18 || ls < 1e-18 || std::fabs(denom) <= 1e-12 * lr * ls)
                continue;
            const double t = cross2(sub2(c, a), s) / denom;
            const double w = cross2(sub2(c, a), r) / denom;
            const double dr = eps / lr, ds = eps / ls;
            if (t > dr && t < 1 - dr && w > ds && w < 1 - ds) {
                const Vec pa = store.at(g.ids[static_cast<std::size_t>(original[i].first)]);
                const Vec pb = store.at(g.ids[static_cast<std::size_t>(original[i].second)]);
                node(store.add(pa + (pb - pa) * t));
            }
        }

    const std::size_t nodeCount = g.ids.size();
    const auto addEdge = [&](int a, int b) {
        if (a != b)
            g.edges.insert({std::min(a, b), std::max(a, b)});
    };
    for (const auto& [a, b] : original) {
        const Point2 A = g.xy[static_cast<std::size_t>(a)], B = g.xy[static_cast<std::size_t>(b)];
        const Point2 r = sub2(B, A);
        const double len = length2(r);
        if (len < 1e-18)
            continue;
        std::vector<std::pair<double, int>> mid;
        for (std::size_t k = 0; k < nodeCount; ++k) {
            if (static_cast<int>(k) == a || static_cast<int>(k) == b)
                continue;
            const Point2 q = sub2(g.xy[k], A);
            const double t = (q[0] * r[0] + q[1] * r[1]) / (len * len);
            if (t * len <= eps || (1 - t) * len <= eps)
                continue;
            if (std::fabs(cross2(q, r)) / len <= eps)
                mid.emplace_back(t, static_cast<int>(k));
        }
        std::sort(mid.begin(), mid.end());
        int previous = a;
        for (const auto& [t, k] : mid) {
            (void)t;
            addEdge(previous, k);
            previous = k;
        }
        addEdge(previous, b);
    }

    for (bool removed = true; removed;) {
        removed = false;
        std::vector<int> degree(nodeCount, 0);
        for (const auto& [a, b] : g.edges) {
            ++degree[static_cast<std::size_t>(a)];
            ++degree[static_cast<std::size_t>(b)];
        }
        for (auto it = g.edges.begin(); it != g.edges.end();) {
            if (degree[static_cast<std::size_t>(it->first)] == 1 || degree[static_cast<std::size_t>(it->second)] == 1) {
                it = g.edges.erase(it);
                removed = true;
            } else {
                ++it;
            }
        }
    }

    const auto components = [&] {
        std::vector<int> parent(nodeCount);
        for (std::size_t i = 0; i < nodeCount; ++i)
            parent[i] = static_cast<int>(i);
        const auto root = [&](int x) {
            while (parent[static_cast<std::size_t>(x)] != x)
                x = parent[static_cast<std::size_t>(x)] = parent[static_cast<std::size_t>(parent[static_cast<std::size_t>(x)])];
            return x;
        };
        for (const auto& [a, b] : g.edges)
            parent[static_cast<std::size_t>(root(a))] = root(b);
        std::vector<int> result(nodeCount);
        for (std::size_t i = 0; i < nodeCount; ++i)
            result[i] = root(static_cast<int>(i));
        return result;
    };

    const auto clear = [&](int a, int b) {
        const Point2 P = g.xy[static_cast<std::size_t>(a)], Q = g.xy[static_cast<std::size_t>(b)];
        for (const auto& [x, y] : g.edges) {
            if (x == a || x == b || y == a || y == b)
                continue;
            if (segmentDistance2(P, Q, g.xy[static_cast<std::size_t>(x)], g.xy[static_cast<std::size_t>(y)]) <= eps)
                return false;
        }
        for (std::size_t k = 0; k < nodeCount; ++k) {
            if (static_cast<int>(k) == a || static_cast<int>(k) == b)
                continue;
            if (segmentDistance2(P, Q, g.xy[k], g.xy[k]) <= eps)
                return false;
        }
        return true;
    };

    for (int guard = 0; guard < 64; ++guard) {
        const std::vector<int> comp = components();
        std::set<int> used;
        for (const auto& [a, b] : g.edges) {
            used.insert(a);
            used.insert(b);
        }
        const int mainRoot = comp[0];
        std::set<int> loops;
        for (const int k : used)
            if (comp[static_cast<std::size_t>(k)] != mainRoot)
                loops.insert(comp[static_cast<std::size_t>(k)]);
        if (loops.empty())
            break;
        const int target = *loops.begin();
        std::vector<int> inside, outside;
        for (const int k : used)
            (comp[static_cast<std::size_t>(k)] == target ? inside : outside).push_back(k);

        struct Pair {
            double d;
            int c, m;
        };
        std::vector<Pair> pairs;
        for (const int c : inside)
            for (const int m : outside)
                pairs.push_back({length2(sub2(g.xy[static_cast<std::size_t>(c)], g.xy[static_cast<std::size_t>(m)])), c, m});
        std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.d < b.d; });

        int firstInside = -1;
        for (const Pair& p : pairs) {
            if (clear(p.c, p.m)) {
                addEdge(p.c, p.m);
                firstInside = p.c;
                break;
            }
        }
        if (firstInside < 0) {
            for (auto it = g.edges.begin(); it != g.edges.end();)
                it = comp[static_cast<std::size_t>(it->first)] == target ? g.edges.erase(it) : std::next(it);
            continue;
        }
        for (const Pair& p : pairs) {
            if (p.c == firstInside)
                continue;
            if (clear(p.c, p.m)) {
                addEdge(p.c, p.m);
                break;
            }
        }
    }

    std::vector<std::vector<int>> adjacency(nodeCount);
    for (const auto& [a, b] : g.edges) {
        adjacency[static_cast<std::size_t>(a)].push_back(b);
        adjacency[static_cast<std::size_t>(b)].push_back(a);
    }
    for (std::size_t k = 0; k < nodeCount; ++k) {
        const Point2 origin = g.xy[k];
        std::sort(adjacency[k].begin(), adjacency[k].end(), [&](int a, int b) {
            const Point2 da = sub2(g.xy[static_cast<std::size_t>(a)], origin);
            const Point2 db = sub2(g.xy[static_cast<std::size_t>(b)], origin);
            return std::atan2(da[1], da[0]) < std::atan2(db[1], db[0]);
        });
    }

    std::set<std::pair<int, int>> visited;
    std::vector<std::vector<int>> pieces;
    for (const auto& [ea, eb] : g.edges) {
        for (const auto& start : {std::pair{ea, eb}, std::pair{eb, ea}}) {
            if (visited.count(start))
                continue;
            std::vector<int> cycle;
            auto current = start;
            std::size_t steps = 0;
            do {
                visited.insert(current);
                cycle.push_back(current.first);
                const auto& around = adjacency[static_cast<std::size_t>(current.second)];
                const auto at = std::find(around.begin(), around.end(), current.first);
                const std::size_t index = static_cast<std::size_t>(at - around.begin());
                const int next = around[(index + around.size() - 1) % around.size()];
                current = {current.second, next};
            } while (current != start && ++steps < g.edges.size() * 2 + 4);
            if (current != start)
                continue;
            double area = 0;
            for (std::size_t k = 0; k < cycle.size(); ++k)
                area += cross2(g.xy[static_cast<std::size_t>(cycle[k])],
                               g.xy[static_cast<std::size_t>(cycle[(k + 1) % cycle.size()])]);
            if (area * 0.5 <= eps * eps * 1e-4 || cycle.size() < 3)
                continue;
            std::vector<int> ring;
            for (const int k : cycle)
                ring.push_back(g.ids[static_cast<std::size_t>(k)]);
            pieces.push_back(std::move(ring));
        }
    }
    if (pieces.empty())
        pieces.push_back({tri[0], tri[1], tri[2]});
    return pieces;
}

Vec areaVector(const PointStore& store, const std::vector<int>& ring) {
    const Vec origin = store.at(ring[0]);
    Vec sum;
    for (std::size_t k = 1; k + 1 < ring.size(); ++k)
        sum = sum + cross(store.at(ring[k]) - origin, store.at(ring[k + 1]) - origin);
    return sum;
}

bool interiorPoint(const PointStore& store, const std::vector<int>& ring, Vec& out) {
    const Vec normal = areaVector(store, ring);
    const double nl = length(normal);
    if (nl < 1e-24)
        return false;
    const Vec nu = normal * (1.0 / nl);
    const std::size_t m = ring.size();
    double best = 0;
    bool found = false;
    for (std::size_t i = 0; i < m; ++i) {
        const Vec a = store.at(ring[(i + m - 1) % m]), b = store.at(ring[i]), c = store.at(ring[(i + 1) % m]);
        const double twiceArea = dot(cross(b - a, c - b), nu);
        if (twiceArea <= best)
            continue;
        bool blocked = false;
        for (std::size_t k = 0; k < m && !blocked; ++k) {
            if (k == i || k == (i + m - 1) % m || k == (i + 1) % m)
                continue;
            const Vec q = store.at(ring[k]);
            blocked = dot(cross(b - a, q - a), nu) > 0 && dot(cross(c - b, q - b), nu) > 0 &&
                      dot(cross(a - c, q - c), nu) > 0;
        }
        if (blocked)
            continue;
        best = twiceArea;
        out = (a + b + c) * (1.0 / 3.0);
        found = true;
    }
    if (!found) {
        Vec sum;
        for (const int id : ring)
            sum = sum + store.at(id);
        out = sum * (1.0 / static_cast<double>(m));
    }
    return true;
}

enum class Where { Outside, Inside, Same, Opposite };

Where classify(const Vec& q, const Vec& normal, const Side& other, double eps) {
    if (q.x < other.lo.x - eps || q.y < other.lo.y - eps || q.z < other.lo.z - eps || q.x > other.hi.x + eps ||
        q.y > other.hi.y + eps || q.z > other.hi.z + eps)
        return Where::Outside;

    double solid = 0;
    for (const TriGeom& t : other.geoms) {
        if (!t.ok)
            continue;
        if (q.x >= t.lo.x - eps && q.y >= t.lo.y - eps && q.z >= t.lo.z - eps && q.x <= t.hi.x + eps &&
            q.y <= t.hi.y + eps && q.z <= t.hi.z + eps && std::fabs(dot(t.n, q - t.p[0])) <= eps) {
            bool inside = true;
            for (int k = 0; k < 3 && inside; ++k) {
                const Vec a = t.p[k], b = t.p[(k + 1) % 3];
                const Vec m = cross(t.n, b - a);
                const double ml = length(m);
                if (ml > 1e-18 && dot(m, q - a) / ml < -eps)
                    inside = false;
            }
            if (inside)
                return dot(t.n, normal) > 0 ? Where::Same : Where::Opposite;
        }
        const Vec a = t.p[0] - q, b = t.p[1] - q, c = t.p[2] - q;
        const double la = length(a), lb = length(b), lc = length(c);
        const double numerator = dot(a, cross(b, c));
        const double denominator = la * lb * lc + dot(a, b) * lc + dot(a, c) * lb + dot(b, c) * la;
        solid += 2.0 * std::atan2(numerator, denominator);
    }
    return solid / (4.0 * std::numbers::pi) > 0.5 ? Where::Inside : Where::Outside;
}

struct Piece {
    std::vector<int> ring;
    int owner;
};

void repairJunctions(const PointStore& store, std::vector<std::vector<int>>& rings) {
    const double eps = store.eps();
    std::vector<int> used;
    std::vector<char> flag(static_cast<std::size_t>(store.size()), 0);
    for (const auto& ring : rings)
        for (const int id : ring)
            if (!flag[static_cast<std::size_t>(id)]) {
                flag[static_cast<std::size_t>(id)] = 1;
                used.push_back(id);
            }
    if (used.empty())
        return;
    Vec lo = store.at(used[0]), hi = lo;
    for (const int id : used) {
        const Vec p = store.at(id);
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    const double diagonal = length(hi - lo);
    const double cell =
        std::max(eps * 16.0, diagonal / std::max(4.0, std::cbrt(static_cast<double>(used.size())) * 1.5));
    const auto cellOf = [&](double v) { return static_cast<long long>(std::floor(v / cell)); };
    std::unordered_map<std::uint64_t, std::vector<int>> grid;
    for (const int id : used) {
        const Vec p = store.at(id);
        grid[cellKey(cellOf(p.x), cellOf(p.y), cellOf(p.z))].push_back(id);
    }

    for (auto& ring : rings) {
        std::vector<int> result;
        for (std::size_t k = 0; k < ring.size(); ++k) {
            const int a = ring[k], b = ring[(k + 1) % ring.size()];
            result.push_back(a);
            const Vec pa = store.at(a), pb = store.at(b);
            const Vec ab = pb - pa;
            const double len = length(ab);
            if (len <= eps * 2)
                continue;
            const long long x0 = cellOf(std::min(pa.x, pb.x) - eps), x1 = cellOf(std::max(pa.x, pb.x) + eps);
            const long long y0 = cellOf(std::min(pa.y, pb.y) - eps), y1 = cellOf(std::max(pa.y, pb.y) + eps);
            const long long z0 = cellOf(std::min(pa.z, pb.z) - eps), z1 = cellOf(std::max(pa.z, pb.z) + eps);
            if ((x1 - x0 + 1) * (y1 - y0 + 1) * (z1 - z0 + 1) > 20000)
                continue;
            std::vector<std::pair<double, int>> inserts;
            for (long long x = x0; x <= x1; ++x)
                for (long long y = y0; y <= y1; ++y)
                    for (long long z = z0; z <= z1; ++z) {
                        const auto it = grid.find(cellKey(x, y, z));
                        if (it == grid.end())
                            continue;
                        for (const int id : it->second) {
                            if (id == a || id == b)
                                continue;
                            const Vec q = store.at(id) - pa;
                            const double t = dot(q, ab) / (len * len);
                            if (t * len <= eps || (1 - t) * len <= eps)
                                continue;
                            if (length(cross(q, ab)) / len <= eps)
                                inserts.emplace_back(t, id);
                        }
                    }
            std::sort(inserts.begin(), inserts.end());
            for (const auto& [t, id] : inserts) {
                (void)t;
                if (result.back() != id)
                    result.push_back(id);
            }
        }
        ring = std::move(result);
    }
}

std::string concatenate(Mesh& target, const Mesh& other) {
    Mesh extra = other;
    ensureFaces(target);
    ensureFaces(extra);
    const auto offset = static_cast<uint32_t>(target.positions.size() / 3);
    target.positions.insert(target.positions.end(), extra.positions.begin(), extra.positions.end());
    target.faceSizes.insert(target.faceSizes.end(), extra.faceSizes.begin(), extra.faceSizes.end());
    for (const uint32_t index : extra.faceIndices)
        target.faceIndices.push_back(index + offset);
    target.normals.clear();
    triangulate(target);
    return {};
}

}  // namespace

bool isClosedMesh(const Mesh& mesh) {
    if (mesh.positions.empty())
        return false;
    Vec lo{mesh.positions[0], mesh.positions[1], mesh.positions[2]}, hi = lo;
    for (std::size_t i = 0; i + 2 < mesh.positions.size(); i += 3) {
        const Vec p{mesh.positions[i], mesh.positions[i + 1], mesh.positions[i + 2]};
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    PointStore store(std::max(length(hi - lo), 1e-9) * 1e-6);
    Side side;
    if (!buildSide(mesh, store, side).empty())
        return false;
    return side.closed;
}

std::string mergeMeshes(Mesh& target, const Mesh& other, const MergeOptions& options, MergeReport* report) {
    constexpr std::size_t kMaxTriangles = 400000;
    if (report)
        *report = {};
    if (other.positions.empty() || other.indices.empty())
        return {};
    if (target.positions.empty() || target.indices.empty()) {
        target = other;
        ensureFaces(target);
        target.normals.clear();
        return {};
    }
    target.looseEdges.clear();

    Vec lo{target.positions[0], target.positions[1], target.positions[2]}, hi = lo;
    for (const Mesh* m : {static_cast<const Mesh*>(&target), &other})
        for (std::size_t i = 0; i + 2 < m->positions.size(); i += 3) {
            const Vec p{m->positions[i], m->positions[i + 1], m->positions[i + 2]};
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
    const double diagonal = std::max(length(hi - lo), 1e-9);
    const double eps = diagonal * 1e-6;

    PointStore store(eps);
    Side a, b;
    std::string problem = buildSide(target, store, a);
    if (problem.empty())
        problem = buildSide(other, store, b);
    if (!problem.empty())
        return problem;
    if (a.tris.size() + b.tris.size() > kMaxTriangles)
        return "mesh terlalu besar untuk digabung";

    const bool subtracting = options.mode != MergeMode::Union;
    const bool solids = a.closed && b.closed;
    if (!solids && !options.removeHidden && !subtracting) {
        if (report)
            report->concatenated = true;
        return concatenate(target, other);
    }

    finishSide(store, a);
    finishSide(store, b);

    std::vector<std::vector<Seg>> segA(a.tris.size()), segB(b.tris.size());
    {
        double extent = 0;
        for (const TriGeom& g : b.geoms)
            extent += std::max({g.hi.x - g.lo.x, g.hi.y - g.lo.y, g.hi.z - g.lo.z});
        extent /= std::max<std::size_t>(1, b.geoms.size());
        const double cell = std::max(extent * 2.0, diagonal / 32.0);
        const auto cellOf = [&](double v) { return static_cast<long long>(std::floor(v / cell)); };
        std::unordered_map<std::uint64_t, std::vector<int>> grid;
        for (std::size_t j = 0; j < b.geoms.size(); ++j) {
            const TriGeom& g = b.geoms[j];
            if (!g.ok)
                continue;
            for (long long x = cellOf(g.lo.x - eps); x <= cellOf(g.hi.x + eps); ++x)
                for (long long y = cellOf(g.lo.y - eps); y <= cellOf(g.hi.y + eps); ++y)
                    for (long long z = cellOf(g.lo.z - eps); z <= cellOf(g.hi.z + eps); ++z)
                        grid[cellKey(x, y, z)].push_back(static_cast<int>(j));
        }
        std::vector<int> stamp(b.geoms.size(), -1);
        for (std::size_t i = 0; i < a.geoms.size(); ++i) {
            const TriGeom& g = a.geoms[i];
            if (!g.ok)
                continue;
            for (long long x = cellOf(g.lo.x - eps); x <= cellOf(g.hi.x + eps); ++x)
                for (long long y = cellOf(g.lo.y - eps); y <= cellOf(g.hi.y + eps); ++y)
                    for (long long z = cellOf(g.lo.z - eps); z <= cellOf(g.hi.z + eps); ++z) {
                        const auto it = grid.find(cellKey(x, y, z));
                        if (it == grid.end())
                            continue;
                        for (const int j : it->second) {
                            if (stamp[static_cast<std::size_t>(j)] == static_cast<int>(i))
                                continue;
                            stamp[static_cast<std::size_t>(j)] = static_cast<int>(i);
                            const TriGeom& h = b.geoms[static_cast<std::size_t>(j)];
                            if (g.lo.x > h.hi.x + eps || g.hi.x < h.lo.x - eps || g.lo.y > h.hi.y + eps ||
                                g.hi.y < h.lo.y - eps || g.lo.z > h.hi.z + eps || g.hi.z < h.lo.z - eps)
                                continue;
                            intersectPair(store, g, h, segA[i], segB[static_cast<std::size_t>(j)]);
                        }
                    }
        }
    }

    std::vector<Piece> pieces;
    const auto emitSide = [&](const Side& side, const std::vector<std::vector<Seg>>& segs, int owner) {
        for (std::size_t f = 0; f < side.faces.size(); ++f) {
            bool touched = false;
            for (int t = side.faceTriStart[f]; t < side.faceTriStart[f + 1]; ++t)
                touched = touched || !segs[static_cast<std::size_t>(t)].empty();
            if (!touched) {
                pieces.push_back({side.faces[f], owner});
                continue;
            }
            for (int t = side.faceTriStart[f]; t < side.faceTriStart[f + 1]; ++t) {
                const Tri& tri = side.tris[static_cast<std::size_t>(t)];
                const auto& list = segs[static_cast<std::size_t>(t)];
                if (list.empty()) {
                    pieces.push_back({{tri.v[0], tri.v[1], tri.v[2]}, owner});
                    continue;
                }
                for (auto& ring : splitTriangle(store, tri.v, list))
                    pieces.push_back({std::move(ring), owner});
            }
        }
    };
    emitSide(a, segA, 0);
    emitSide(b, segB, 1);

    std::vector<std::vector<int>> kept;
    for (const Piece& piece : pieces) {
        Vec q;
        if (!interiorPoint(store, piece.ring, q))
            continue;
        const Vec normal = areaVector(store, piece.ring);
        const Where where = classify(q, normal, piece.owner == 0 ? b : a, eps);
        if (!subtracting) {
            if (where == Where::Outside || (piece.owner == 0 && where == Where::Same))
                kept.push_back(piece.ring);
            continue;
        }
        const int subject = options.mode == MergeMode::Subtract ? 0 : 1;
        if (piece.owner == subject) {
            if (solids ? (where == Where::Outside || where == Where::Opposite) : where == Where::Outside)
                kept.push_back(piece.ring);
        } else if (solids && where == Where::Inside) {
            kept.emplace_back(piece.ring.rbegin(), piece.ring.rend());
        }
    }

    repairJunctions(store, kept);

    Mesh result;
    std::map<int, uint32_t> remap;
    for (auto& ring : kept) {
        std::vector<int> clean;
        for (const int id : ring)
            if (clean.empty() || clean.back() != id)
                clean.push_back(id);
        while (clean.size() > 1 && clean.front() == clean.back())
            clean.pop_back();
        if (clean.size() < 3)
            continue;
        std::vector<uint32_t> indices;
        for (const int id : clean) {
            auto it = remap.find(id);
            if (it == remap.end()) {
                it = remap.emplace(id, static_cast<uint32_t>(result.positions.size() / 3)).first;
                const Vec p = store.at(id);
                result.positions.push_back(static_cast<float>(p.x));
                result.positions.push_back(static_cast<float>(p.y));
                result.positions.push_back(static_cast<float>(p.z));
            }
            indices.push_back(it->second);
        }
        addFace(result, indices.data(), indices.size());
    }
    triangulate(result);
    target = std::move(result);
    return {};
}

}  // namespace cad
