#pragma once

#include <cad/geometry_api.h>

#include <array>
#include <string>
#include <vector>

namespace cad {

std::vector<std::array<uint32_t, 2>> uniqueEdges(const Mesh& mesh);
int elementCount(const Mesh& mesh, SelectionKind kind);
std::vector<uint32_t> elementVertices(const Mesh& mesh, SelectionKind kind, int index);
std::vector<uint32_t> selectionVertices(const Mesh& mesh, const Selection& selection);
bool selectionInRange(const Mesh& mesh, const Selection& selection);
ElementInfo describeElementData(const Mesh& mesh, SelectionKind kind, int index);
std::string describeElement(const Mesh& mesh, SelectionKind kind, int index);
Highlight makeHighlight(const Mesh& mesh, SelectionKind kind, int index);
std::string_view selectionKindLabel(SelectionKind kind);

}  // namespace cad
