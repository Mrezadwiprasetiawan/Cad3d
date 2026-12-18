#pragma once

#include <array>
#include <string>
#include <vector>

namespace cad {

enum class Interpolation { Linear = 0, Constant = 1, Smooth = 2 };

// Transform bone relatif terhadap pose istirahatnya. Rotasi dalam derajat, urutan Rz·Ry·Rx (sama dengan block).
struct BonePose {
    std::array<double, 3> position{0.0, 0.0, 0.0};
    std::array<double, 3> rotation{0.0, 0.0, 0.0};
    std::array<double, 3> scale{1.0, 1.0, 1.0};
};

// Satu kunci: pose lengkap bone pada `frame`. `interpolation` berlaku dari kunci ini ke kunci berikutnya.
struct Keyframe {
    double frame = 0.0;
    BonePose pose;
    Interpolation interpolation = Interpolation::Linear;
};

// Wadah bone. Semua bone satu pohon (akar dan turunannya) milik satu armature.
struct Armature {
    int id = 0;
    std::string name;
};

// Bone memanjang sepanjang sumbu Z lokalnya, dari kepala (titik asal lokal) ke ekor (0, 0, length).
// `restPosition` dan `restRotation` adalah pose istirahat relatif terhadap bone induk (ruang lokal induk, di
// kepala induk). Pose animasi dipasang di atasnya: dunia = dunia induk · istirahat · pose.
struct Bone {
    int id = 0;
    std::string name;
    int parent = 0;  // id bone induk, 0 = akar
    int armature = 0;  // id armature pemilik; sama dengan milik induk
    std::array<double, 3> restPosition{0.0, 0.0, 0.0};
    std::array<double, 3> restRotation{0.0, 0.0, 0.0};
    double length = 10.0;
    std::vector<Keyframe> keys;  // terurut menurut frame, frame unik
};

// Satu klip animasi untuk satu rangka. Waktu dalam frame; rentang 0..frames. Antara dua kunci pose diinterpolasi
// per komponen (rotasi sebagai sudut Euler); sebelum kunci pertama dan sesudah kunci terakhir pose ditahan.
struct Animation {
    std::vector<Armature> armatures;
    std::vector<Bone> bones;
    double fps = 24.0;
    int frames = 60;
    bool loop = true;
};

struct PoseBone {
    int parent = -1;  // indeks di hasil yang sama, -1 = akar
    std::array<double, 3> head{};
    std::array<double, 3> tail{};
    std::array<double, 16> world{};  // column-major
};

constexpr int kMaxBones = 1024;
constexpr int kMaxArmatures = 32;

bool isDefaultAnimation(const Animation& animation);

Bone* findBone(Animation& animation, int id);
const Bone* findBone(const Animation& animation, int id);
int boneIndex(const Animation& animation, int id);
bool isDescendant(const Animation& animation, int ancestor, int id);

Armature* findArmature(Animation& animation, int id);
const Armature* findArmature(const Animation& animation, int id);

// Menambah armature baru beserta satu bone akar. Mengembalikan id armature, 0 bila sudah penuh.
int addArmature(Animation& animation);
// Menghapus armature beserta semua bone-nya.
bool removeArmature(Animation& animation, int id);
// Mengisi `armature` pada bone lama (tanpa armature): akar masuk armature pertama (dibuat bila belum ada), anak ikut
// akarnya. True bila ada yang diubah.
bool normalizeArmatures(Animation& animation);

// Menambah bone di bawah `parent` (0 = akar di `armature`, 0 = armature pertama, dibuat bila belum ada); bone anak
// default menempel di ekor induknya dan memakai armature induknya. Mengembalikan id baru, 0 bila induk/armature tidak
// ada atau jumlah bone sudah penuh.
int addBone(Animation& animation, int parent, int armature = 0);
// Menghapus bone beserta semua turunannya.
bool removeBone(Animation& animation, int id);
// Memindah induk tanpa mengubah nilai istirahat lokalnya (turunannya ikut ke armature induk baru). Gagal bila induk
// baru tidak ada atau turunan dirinya.
bool setBoneParent(Animation& animation, int id, int parent);

BonePose sampleBone(const Bone& bone, double frame);
const Keyframe* findKey(const Bone& bone, double frame);
void setKey(Bone& bone, const Keyframe& key);
bool removeKey(Bone& bone, double frame);

// Satu `PoseBone` per bone, urutannya sama dengan `animation.bones`.
std::vector<PoseBone> evaluatePose(const Animation& animation, double frame);
// Sama, tetapi semua kunci diabaikan (pose istirahat).
std::vector<PoseBone> evaluateRestPose(const Animation& animation);
// Invers matriks column-major; false bila singular.
bool invertMatrix(const std::array<double, 16>& m, std::array<double, 16>& out);

// Matriks column-major per bone (sejajar `animation.bones`) yang memindahkan titik dunia dari pose istirahat ke pose
// pada `frame`: dunia(frame) · inverse(dunia istirahat). Dipakai block yang terikat ke bone; identitas tanpa kunci.
std::vector<std::array<double, 16>> boneDeltas(const Animation& animation, double frame);

// Kosong bila valid; selain itu pesan galat pertama.
std::string validateAnimation(const Animation& animation);

}  // namespace cad
