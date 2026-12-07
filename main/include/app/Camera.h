#pragma once

#include <QMatrix4x4>
#include <QVector3D>

namespace app {

class Camera {
public:
    Camera();

    void reset();
    void frame(const QVector3D& min, const QVector3D& max, float aspect);

    void orbit(float dx, float dy);
    void pan(float dx, float dy, float viewportHeight);
    void zoom(float steps);

    QVector3D eye() const;
    QVector3D target() const { return target_; }
    float distance() const { return distance_; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float fovY() const { return fovY_; }

    QMatrix4x4 view() const;
    QMatrix4x4 projection(float aspect) const;

private:
    QVector3D target_;
    float distance_;
    float yaw_;
    float pitch_;
    float fovY_;
};

}  // namespace app
