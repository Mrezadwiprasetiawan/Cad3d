#pragma once

#include <cad/blocks.h>

namespace cad {

Mesh triangleMesh(const ParamView& p);
Mesh rectangleMesh(const ParamView& p);
Mesh polygonMesh(const ParamView& p);
Mesh circleMesh(const ParamView& p);
Mesh cubeMesh(const ParamView& p);
Mesh sphereMesh(const ParamView& p);
Mesh cylinderMesh(const ParamView& p);
Mesh coneMesh(const ParamView& p);
Mesh torusMesh(const ParamView& p);

std::string triangleWarning(const ParamView& p);
std::string torusWarning(const ParamView& p);

}  // namespace cad
