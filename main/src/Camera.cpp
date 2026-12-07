#include <app/Camera.h>

#include <QtMath>

#include <algorithm>
#include <cmath>

namespace app {

namespace {

constexpr float kOrbitSpeed = 0.008f;
constexpr float kZoomBase = 0.88f;
constexpr float kMinDistance = 1e-3f;
constexpr float kMaxDistance = 1e6f;
constexpr float kMaxPitch = qDegreesToRadians(89.0f);
constexpr float kDefaultDistance = 40.0f;
constexpr float kDefaultYaw = qDegreesToRadians(-50.0f);
constexpr float kDefaultPitch = qDegreesToRadians(30.0f);
constexpr float kDefaultFov = 45.0f;

}  // namespace

Camera::Camera() {
    reset();
}

void Camera::reset() {
    target_ = QVector3D(0, 0, 0);
    distance_ = kDefaultDistance;
    yaw_ = kDefaultYaw;
    pitch_ = kDefaultPitch;
    fovY_ = kDefaultFov;
}

void Camera::frame(const QVector3D& min, const QVector3D& max, float aspect) {
    float radius = 0.5f * (max - min).length();
    if (radius < 1e-6f)
        radius = 1.0f;

    float halfFov = qDegreesToRadians(fovY_ * 0.5f);
    if (aspect > 0.0f && aspect < 1.0f)
        halfFov = std::atan(std::tan(halfFov) * aspect);

    target_ = (min + max) * 0.5f;
    distance_ = std::clamp(radius / std::sin(halfFov) * 1.5f, kMinDistance, kMaxDistance);
}

void Camera::orbit(float dx, float dy) {
    yaw_ -= dx * kOrbitSpeed;
    pitch_ = std::clamp(pitch_ + dy * kOrbitSpeed, -kMaxPitch, kMaxPitch);
}

void Camera::pan(float dx, float dy, float viewportHeight) {
    if (viewportHeight <= 0.0f)
        return;
    const float perPixel = 2.0f * distance_ * std::tan(qDegreesToRadians(fovY_ * 0.5f)) / viewportHeight;
    const QVector3D right(-std::sin(yaw_), std::cos(yaw_), 0.0f);
    const QVector3D up(-std::sin(pitch_) * std::cos(yaw_), -std::sin(pitch_) * std::sin(yaw_),
                       std::cos(pitch_));
    target_ += (up * dy - right * dx) * perPixel;
}

void Camera::zoom(float steps) {
    distance_ = std::clamp(distance_ * std::pow(kZoomBase, steps), kMinDistance, kMaxDistance);
}

QVector3D Camera::eye() const {
    const float cp = std::cos(pitch_);
    return target_ + distance_ * QVector3D(cp * std::cos(yaw_), cp * std::sin(yaw_), std::sin(pitch_));
}

QMatrix4x4 Camera::view() const {
    QMatrix4x4 m;
    m.lookAt(eye(), target_, QVector3D(0, 0, 1));
    return m;
}

QMatrix4x4 Camera::projection(float aspect) const {
    QMatrix4x4 m;
    m.perspective(fovY_, aspect > 0.0f ? aspect : 1.0f, distance_ * 0.01f, distance_ * 200.0f);
    return m;
}

}  // namespace app
