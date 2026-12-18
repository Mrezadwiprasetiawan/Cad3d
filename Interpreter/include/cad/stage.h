#pragma once

#include <cad/animation.h>

#include <array>
#include <string>
#include <vector>

namespace cad {

enum class LightType { Point = 0, Directional = 1, Spot = 2 };

// Kamera dan cahaya memandang ke arah -Z lokal dengan +Y sebagai atas (seperti Blender). Dengan `aim` aktif arah
// pandang dihitung dari `position` ke `target` (sumbu Z dunia sebagai atas, rotasi diabaikan); tanpa `aim`, `rotation`
// (derajat, Rz·Ry·Rx seperti block) dipakai. `bone` (0 = tidak ikut) membuat objek mengikuti bone secara kaku.
struct CameraObject {
    int id = 0;
    std::string name;
    std::array<double, 3> position{40.0, -40.0, 30.0};
    std::array<double, 3> rotation{0.0, 0.0, 0.0};
    bool aim = true;
    std::array<double, 3> target{0.0, 0.0, 0.0};
    double fov = 45.0;  // derajat, vertikal
    double nearClip = 0.1;
    double farClip = 1000.0;
    int width = 1920;
    int height = 1080;
    int bone = 0;
};

struct Light {
    int id = 0;
    std::string name;
    LightType type = LightType::Point;
    std::array<double, 3> position{30.0, -30.0, 50.0};
    std::array<double, 3> rotation{0.0, 0.0, 0.0};
    bool aim = true;
    std::array<double, 3> target{0.0, 0.0, 0.0};
    std::array<double, 3> color{1.0, 1.0, 1.0};
    double intensity = 1.0;
    double range = 0.0;       // jangkauan titik/spot; 0 = tanpa batas
    double spotAngle = 45.0;  // derajat, lebar kerucut penuh (Spot)
    double spotBlend = 0.2;   // 0..1, bagian tepi kerucut yang meredup
    bool enabled = true;
    int bone = 0;
};

struct Stage {
    std::vector<CameraObject> cameras;
    std::vector<Light> lights;
    int activeCamera = 0;  // id kamera untuk "lihat lewat kamera", 0 = belum ada
    std::array<double, 3> ambientColor{1.0, 1.0, 1.0};
    double ambient = 0.3;
};

constexpr int kMaxCameras = 16;
constexpr int kMaxLights = 8;

bool isDefaultStage(const Stage& stage);

CameraObject* findCamera(Stage& stage, int id);
const CameraObject* findCamera(const Stage& stage, int id);
Light* findLight(Stage& stage, int id);
const Light* findLight(const Stage& stage, int id);

// Id baru (unik di antara kamera dan cahaya), 0 bila jumlah sudah penuh. Kamera pertama menjadi aktif.
int addCamera(Stage& stage);
int addLight(Stage& stage, LightType type);
bool removeCamera(Stage& stage, int id);
bool removeLight(Stage& stage, int id);

// Mengosongkan `bone` objek yang menunjuk bone yang tidak ada. True bila ada yang diubah.
bool dropMissingStageBones(Stage& stage, const Animation& animation);

// Matriks dunia column-major objek (tanpa bone): translasi `position`, arah -Z ke `target` bila `aim`.
std::array<double, 16> objectMatrix(const std::array<double, 3>& position, const std::array<double, 3>& rotation,
                                    bool aim, const std::array<double, 3>& target);

// Navigasi objek (kamera/cahaya) ala kamera orbit editor, dalam ruang lokal objek (sebelum pengikutan bone).
// orbit: `yaw` memutar azimut dan `pitch` elevasi (radian) di sekeliling target (tanpa `aim`: titik sejauh jarak ke
// target di depan objek; rotasi ikut berubah). pan: geser sepanjang sumbu kanan/atas objek (satuan dunia), target ikut
// bila `aim`. dolly: kalikan jarak ke target dengan `factor` (<1 mendekat); tanpa `aim` objek maju/mundur sepanjang arah pandang.
void orbitPlacement(std::array<double, 3>& position, std::array<double, 3>& rotation, bool aim,
                    std::array<double, 3>& target, double yaw, double pitch);
void panPlacement(std::array<double, 3>& position, const std::array<double, 3>& rotation, bool aim,
                  std::array<double, 3>& target, double right, double up);
void dollyPlacement(std::array<double, 3>& position, const std::array<double, 3>& rotation, bool aim,
                    const std::array<double, 3>& target, double factor);

struct CameraPose {
    int id = 0;
    std::array<double, 16> world{};  // column-major, kamera memandang -Z
    double fov = 45.0;
    double nearClip = 0.1;
    double farClip = 1000.0;
    double aspect = 16.0 / 9.0;
};

struct LightPose {
    int id = 0;
    LightType type = LightType::Point;
    std::array<double, 3> position{};
    std::array<double, 3> direction{0.0, 0.0, -1.0};  // satuan, arah cahaya merambat
    std::array<double, 3> color{1.0, 1.0, 1.0};
    double intensity = 1.0;
    double range = 0.0;
    double spotAngle = 45.0;
    double spotBlend = 0.2;
};

struct StagePose {
    std::vector<CameraPose> cameras;
    std::vector<LightPose> lights;  // hanya yang aktif
    std::array<double, 3> ambient{0.3, 0.3, 0.3};  // warna dikali intensitas
};

// Posisi semua objek pada `frame`, dengan pengikutan bone.
StagePose evaluateStage(const Stage& stage, const Animation& animation, double frame);

// Kosong bila valid; selain itu pesan galat pertama.
std::string validateStage(const Stage& stage, const Animation& animation);

}  // namespace cad
