#pragma once

#include <cad/animation.h>
#include <cad/geometry_api.h>

#include <array>
#include <cstddef>
#include <vector>

namespace cad {

constexpr int kMaxInfluences = 4;
constexpr double kMinSharpness = 0.5;
constexpr double kMaxSharpness = 16.0;

using VertexInfluences = std::vector<Influence>;

// True bila override manual `skin` masih berlaku untuk mesh ini (jumlah vertex sama).
bool skinOverridesApply(const Mesh& mesh, const Skin& skin);

// Bobot tiap vertex (maks `kMaxInfluences` bone, jumlah 1). Dasar: kebalikan jarak ke bone armature (pose istirahat,
// posisi dunia = transform · posisi mesh) pangkat `sharpness`; vertex dengan override manual memakai bobot itu.
// Kosong bila armature tidak punya bone.
std::vector<VertexInfluences> computeInfluences(const Mesh& mesh, const float transform[16], const Animation& animation,
                                                const Skin& skin);

// Tanda yang berubah bila hasil `computeInfluences` bisa berubah (bone istirahat, pengaturan skin, override).
std::size_t influenceSignature(const Animation& animation, const Skin& skin, std::size_t vertexCount);

// Bobot baru: bone `bone` diset ke `weight` (0..1), bone lain diskalakan agar jumlah tetap 1.
VertexInfluences assignInfluence(const VertexInfluences& current, int bone, double weight);

// Posisi mesh (ruang lokal part) setelah vertex ditarik bone: dunia' = Σ bobot · delta[bone] · dunia istirahat.
// `deltas` sejajar `animation.bones` (lihat `boneDeltas`).
std::vector<float> skinPositions(const Mesh& mesh, const float transform[16], const std::vector<VertexInfluences>& influences,
                                 const Animation& animation, const std::vector<std::array<double, 16>>& deltas);

// Menyetel override vertex (menggantikan yang ada) dan `vertexCount`; bobot kosong menghapus override vertex itu.
void setSkinOverride(Skin& skin, int vertexCount, int vertex, const VertexInfluences& weights);

}  // namespace cad
