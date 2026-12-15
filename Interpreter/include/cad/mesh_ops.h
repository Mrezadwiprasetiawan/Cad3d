#pragma once

#include <cad/geometry_api.h>

#include <array>
#include <cstddef>
#include <initializer_list>
#include <string>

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

enum class MergeMode { Union = 0, Subtract = 1, SubtractReverse = 2 };

struct MergeOptions {
    bool removeHidden = false;
    MergeMode mode = MergeMode::Union;
};

struct MergeReport {
    bool concatenated = false;
};

bool isClosedMesh(const Mesh& mesh);

// Pusat kotak batas (titik tengah min/max tiap sumbu) dan pusat massa (pusat volume untuk
// mesh tertutup; pusat luas permukaan untuk mesh terbuka). Mesh kosong memberi (0, 0, 0).
std::array<double, 3> boundsCenter(const Mesh& mesh);
std::array<double, 3> massCenter(const Mesh& mesh);
std::string mergeMeshes(Mesh& target, const Mesh& other, const MergeOptions& options = {},
                        MergeReport* report = nullptr);

void subdivide(Mesh& mesh, const SubdivisionOptions& options);

}  // namespace cad
