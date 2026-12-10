#pragma once

#include <cad/geometry_api.h>

#include <string>
#include <string_view>
#include <vector>

namespace cad {

struct ObjObject {
    std::string name;
    Mesh mesh;
};

struct ObjImport {
    std::vector<ObjObject> objects;
};

bool parseObj(std::string_view text, ObjImport& out, std::string& error);

void writeObj(const Scene& scene, std::string& obj, std::string& mtl, const std::string& mtlName,
              bool keepPolygons = true);

}  // namespace cad
