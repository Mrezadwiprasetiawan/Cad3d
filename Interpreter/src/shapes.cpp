#include "shapes.h"

#include <cad/mesh_ops.h>

#include <cmath>
#include <numbers>

namespace cad {

namespace {

constexpr double kTwoPi = 2.0 * std::numbers::pi;

void addVertex(Mesh& m, double x, double y, double z) {
    m.positions.push_back(static_cast<float>(x));
    m.positions.push_back(static_cast<float>(y));
    m.positions.push_back(static_cast<float>(z));
}

uint32_t u32(int v) {
    return static_cast<uint32_t>(v);
}

Mesh finish(Mesh m) {
    triangulate(m);
    return m;
}

Mesh disc(double radius, int n) {
    Mesh m;
    std::vector<uint32_t> face;
    for (int i = 0; i < n; ++i) {
        const double a = kTwoPi * i / n;
        addVertex(m, radius * std::cos(a), radius * std::sin(a), 0);
        face.push_back(u32(i));
    }
    addFace(m, face.data(), face.size());
    return finish(std::move(m));
}

}  // namespace

Mesh triangleMesh(const ParamView& p) {
    Mesh m;
    addVertex(m, p.number("a.x"), p.number("a.y"), p.number("a.z"));
    addVertex(m, p.number("b.x"), p.number("b.y"), p.number("b.z"));
    addVertex(m, p.number("c.x"), p.number("c.y"), p.number("c.z"));
    addFace(m, {0, 1, 2});
    return finish(std::move(m));
}

std::string triangleWarning(const ParamView& p) {
    const double ux = p.number("b.x") - p.number("a.x");
    const double uy = p.number("b.y") - p.number("a.y");
    const double uz = p.number("b.z") - p.number("a.z");
    const double vx = p.number("c.x") - p.number("a.x");
    const double vy = p.number("c.y") - p.number("a.y");
    const double vz = p.number("c.z") - p.number("a.z");
    const double cx = uy * vz - uz * vy;
    const double cy = uz * vx - ux * vz;
    const double cz = ux * vy - uy * vx;
    if (std::sqrt(cx * cx + cy * cy + cz * cz) < 1e-9)
        return "ketiga titik segaris atau berimpit, segitiga tidak punya luas";
    return {};
}

Mesh rectangleMesh(const ParamView& p) {
    const double hx = p.number("size.x") * 0.5;
    const double hy = p.number("size.y") * 0.5;
    Mesh m;
    addVertex(m, -hx, -hy, 0);
    addVertex(m, hx, -hy, 0);
    addVertex(m, hx, hy, 0);
    addVertex(m, -hx, hy, 0);
    addFace(m, {0, 1, 2, 3});
    return finish(std::move(m));
}

Mesh polygonMesh(const ParamView& p) {
    return disc(p.number("radius"), p.integer("sides"));
}

Mesh circleMesh(const ParamView& p) {
    return disc(p.number("radius"), p.integer("segments"));
}

Mesh cubeMesh(const ParamView& p) {
    const double hx = p.number("size.x") * 0.5;
    const double hy = p.number("size.y") * 0.5;
    const double hz = p.number("size.z") * 0.5;
    Mesh m;
    addVertex(m, -hx, -hy, -hz);
    addVertex(m, hx, -hy, -hz);
    addVertex(m, hx, hy, -hz);
    addVertex(m, -hx, hy, -hz);
    addVertex(m, -hx, -hy, hz);
    addVertex(m, hx, -hy, hz);
    addVertex(m, hx, hy, hz);
    addVertex(m, -hx, hy, hz);
    addFace(m, {0, 3, 2, 1});
    addFace(m, {4, 5, 6, 7});
    addFace(m, {0, 1, 5, 4});
    addFace(m, {3, 7, 6, 2});
    addFace(m, {0, 4, 7, 3});
    addFace(m, {1, 2, 6, 5});
    return finish(std::move(m));
}

Mesh sphereMesh(const ParamView& p) {
    const double r = p.number("radius");
    const int n = p.integer("segments");
    const int rings = p.integer("rings");

    Mesh m;
    addVertex(m, 0, 0, r);
    addVertex(m, 0, 0, -r);
    for (int j = 1; j < rings; ++j) {
        const double theta = std::numbers::pi * j / rings;
        const double z = r * std::cos(theta);
        const double rho = r * std::sin(theta);
        for (int i = 0; i < n; ++i) {
            const double phi = kTwoPi * i / n;
            addVertex(m, rho * std::cos(phi), rho * std::sin(phi), z);
        }
    }

    auto ring = [n](int j, int i) { return u32(2 + (j - 1) * n + i % n); };
    for (int i = 0; i < n; ++i)
        addFace(m, {0, ring(1, i), ring(1, i + 1)});
    for (int j = 1; j < rings - 1; ++j) {
        for (int i = 0; i < n; ++i) {
            const uint32_t a = ring(j, i);
            const uint32_t b = ring(j, i + 1);
            const uint32_t c = ring(j + 1, i + 1);
            const uint32_t d = ring(j + 1, i);
            addFace(m, {a, d, c, b});
        }
    }
    for (int i = 0; i < n; ++i)
        addFace(m, {1, ring(rings - 1, i + 1), ring(rings - 1, i)});
    return finish(std::move(m));
}

Mesh cylinderMesh(const ParamView& p) {
    const double r = p.number("radius");
    const double hh = p.number("height") * 0.5;
    const int n = p.integer("segments");

    Mesh m;
    for (int i = 0; i < n; ++i) {
        const double a = kTwoPi * i / n;
        addVertex(m, r * std::cos(a), r * std::sin(a), hh);
    }
    for (int i = 0; i < n; ++i) {
        const double a = kTwoPi * i / n;
        addVertex(m, r * std::cos(a), r * std::sin(a), -hh);
    }

    std::vector<uint32_t> top, bottom;
    for (int i = 0; i < n; ++i) {
        top.push_back(u32(i));
        bottom.push_back(u32(2 * n - 1 - i));
    }
    addFace(m, top.data(), top.size());
    addFace(m, bottom.data(), bottom.size());
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        addFace(m, {u32(i), u32(n + i), u32(n + j), u32(j)});
    }
    return finish(std::move(m));
}

Mesh coneMesh(const ParamView& p) {
    const double r = p.number("radius");
    const double hh = p.number("height") * 0.5;
    const int n = p.integer("segments");

    Mesh m;
    for (int i = 0; i < n; ++i) {
        const double a = kTwoPi * i / n;
        addVertex(m, r * std::cos(a), r * std::sin(a), -hh);
    }
    const uint32_t apex = u32(n);
    addVertex(m, 0, 0, hh);

    std::vector<uint32_t> base;
    for (int i = 0; i < n; ++i)
        base.push_back(u32(n - 1 - i));
    addFace(m, base.data(), base.size());
    for (int i = 0; i < n; ++i)
        addFace(m, {apex, u32(i), u32((i + 1) % n)});
    return finish(std::move(m));
}

Mesh torusMesh(const ParamView& p) {
    const double major = p.number("major");
    const double minor = p.number("minor");
    const int nu = p.integer("major_segments");
    const int nv = p.integer("minor_segments");

    Mesh m;
    for (int i = 0; i < nu; ++i) {
        const double phi = kTwoPi * i / nu;
        for (int j = 0; j < nv; ++j) {
            const double theta = kTwoPi * j / nv;
            const double rho = major + minor * std::cos(theta);
            addVertex(m, rho * std::cos(phi), rho * std::sin(phi), minor * std::sin(theta));
        }
    }

    auto at = [nu, nv](int i, int j) { return u32((i % nu) * nv + j % nv); };
    for (int i = 0; i < nu; ++i) {
        for (int j = 0; j < nv; ++j) {
            const uint32_t p00 = at(i, j), p10 = at(i + 1, j), p11 = at(i + 1, j + 1), p01 = at(i, j + 1);
            addFace(m, {p00, p10, p11, p01});
        }
    }
    return finish(std::move(m));
}

std::string torusWarning(const ParamView& p) {
    if (p.number("minor") >= p.number("major"))
        return "radius tabung torus tidak lebih kecil dari radius utama, torus menembus dirinya sendiri";
    return {};
}

}  // namespace cad
