#pragma once

#include <cad/geometry_api.h>

#include <cstddef>
#include <initializer_list>

namespace cad {

void addFace(Mesh& mesh, std::initializer_list<uint32_t> vertices);
void addFace(Mesh& mesh, const uint32_t* vertices, std::size_t count);

void triangulate(Mesh& mesh);
void ensureFaces(Mesh& mesh);

struct SubdivisionOptions {
    int levels = 1;
    bool simple = false;
    bool keepCorners = false;
    bool limit = false;
};

Mesh bakeTransform(const Mesh& mesh, const float transform[16]);

void subdivide(Mesh& mesh, const SubdivisionOptions& options);

}  // namespace cad
