#include "shapes.h"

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

void addTriangle(Mesh& m, uint32_t a, uint32_t b, uint32_t c) {
    m.indices.push_back(a);
    m.indices.push_back(b);
    m.indices.push_back(c);
}

uint32_t u32(int v) {
    return static_cast<uint32_t>(v);
}

Mesh disc(double radius, int n) {
    Mesh m;
    addVertex(m, 0, 0, 0);
    for (int i = 0; i < n; ++i) {
        const double a = kTwoPi * i / n;
        addVertex(m, radius * std::cos(a), radius * std::sin(a), 0);
    }
    for (int i = 0; i < n; ++i)
        addTriangle(m, 0, u32(1 + i), u32(1 + (i + 1) % n));
    return m;
}

}  // namespace

Mesh triangleMesh(const ParamView& p) {
    Mesh m;
    addVertex(m, p.number("a.x"), p.number("a.y"), p.number("a.z"));
    addVertex(m, p.number("b.x"), p.number("b.y"), p.number("b.z"));
    addVertex(m, p.number("c.x"), p.number("c.y"), p.number("c.z"));
    addTriangle(m, 0, 1, 2);
    return m;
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
    addTriangle(m, 0, 1, 2);
    addTriangle(m, 0, 2, 3);
    return m;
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
    m.indices = {
        0, 3, 2,  0, 2, 1,
        4, 5, 6,  4, 6, 7,
        0, 1, 5,  0, 5, 4,
        3, 7, 6,  3, 6, 2,
        0, 4, 7,  0, 7, 3,
        1, 2, 6,  1, 6, 5,
    };
    return m;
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
        addTriangle(m, 0, ring(1, i), ring(1, i + 1));
    for (int j = 1; j < rings - 1; ++j) {
        for (int i = 0; i < n; ++i) {
            const uint32_t a = ring(j, i);
            const uint32_t b = ring(j, i + 1);
            const uint32_t c = ring(j + 1, i + 1);
            const uint32_t d = ring(j + 1, i);
            addTriangle(m, a, d, c);
            addTriangle(m, a, c, b);
        }
    }
    for (int i = 0; i < n; ++i)
        addTriangle(m, 1, ring(rings - 1, i + 1), ring(rings - 1, i));
    return m;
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
    const uint32_t topCenter = u32(2 * n);
    const uint32_t bottomCenter = u32(2 * n + 1);
    addVertex(m, 0, 0, hh);
    addVertex(m, 0, 0, -hh);

    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        const uint32_t a = u32(i), b = u32(j), c = u32(n + j), d = u32(n + i);
        addTriangle(m, a, d, c);
        addTriangle(m, a, c, b);
        addTriangle(m, topCenter, a, b);
        addTriangle(m, bottomCenter, c, d);
    }
    return m;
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
    const uint32_t baseCenter = u32(n + 1);
    addVertex(m, 0, 0, hh);
    addVertex(m, 0, 0, -hh);

    for (int i = 0; i < n; ++i) {
        const uint32_t a = u32(i), b = u32((i + 1) % n);
        addTriangle(m, apex, a, b);
        addTriangle(m, baseCenter, b, a);
    }
    return m;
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
            addTriangle(m, p00, p10, p11);
            addTriangle(m, p00, p11, p01);
        }
    }
    return m;
}

std::string torusWarning(const ParamView& p) {
    if (p.number("minor") >= p.number("major"))
        return "radius tabung torus tidak lebih kecil dari radius utama, torus menembus dirinya sendiri";
    return {};
}

}  // namespace cad
