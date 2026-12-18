#include <app/Viewport.h>

#include <app/Language.h>
#include <app/Picking.h>

#include <ui/Theme.h>

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QToolButton>
#include <QVector2D>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace app {

namespace {

float gridStepFor(float distance) {
    return std::pow(10.0f, std::floor(std::log10(distance / 5.0f)));
}

const char* const kMeshVertex = R"(#version 330 core
layout(location = 0) in vec3 position;
uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;
out vec3 viewPosition;
void main() {
    vec4 p = view * model * vec4(position, 1.0);
    viewPosition = p.xyz;
    gl_Position = projection * p;
}
)";

const char* const kMeshFragment = R"(#version 330 core
in vec3 viewPosition;
uniform vec4 color;
uniform float alpha;
uniform int lightCount;
uniform vec3 ambient;
uniform vec4 lightPos[8];
uniform vec3 lightDir[8];
uniform vec3 lightColor[8];
uniform vec4 lightParams[8];
out vec4 fragColor;
void main() {
    vec3 n = normalize(cross(dFdx(viewPosition), dFdy(viewPosition)));
    if (lightCount < 0) {
        float key = max(dot(n, normalize(vec3(-0.35, 0.55, 0.75))), 0.0);
        float fill = max(dot(n, normalize(vec3(0.6, -0.2, 0.5))), 0.0);
        float light = min(0.30 + 0.60 * key + 0.25 * fill, 1.0);
        fragColor = vec4(color.rgb * light, alpha);
        return;
    }
    vec3 sum = ambient;
    for (int i = 0; i < lightCount; ++i) {
        float type = lightPos[i].w;
        vec3 toLight;
        float attenuation = 1.0;
        if (type > 0.5 && type < 1.5) {
            toLight = -lightDir[i];
        } else {
            vec3 d = lightPos[i].xyz - viewPosition;
            float dist = max(length(d), 1e-6);
            toLight = d / dist;
            float range = lightParams[i].x;
            if (range > 0.0) {
                float f = clamp(1.0 - (dist * dist) / (range * range), 0.0, 1.0);
                attenuation = f * f;
            }
            if (type > 1.5)
                attenuation *= smoothstep(lightParams[i].y, lightParams[i].z, dot(-toLight, lightDir[i]));
        }
        sum += lightColor[i] * max(dot(n, toLight), 0.0) * attenuation;
    }
    fragColor = vec4(color.rgb * sum, alpha);
}
)";

const char* const kGridVertex = R"(#version 330 core
uniform mat4 invViewProj;
out vec3 nearPoint;
out vec3 farPoint;
vec3 unproject(vec2 xy, float z) {
    vec4 p = invViewProj * vec4(xy, z, 1.0);
    return p.xyz / p.w;
}
void main() {
    vec2 corner = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vec2 ndc = corner * 2.0 - 1.0;
    nearPoint = unproject(ndc, -1.0);
    farPoint = unproject(ndc, 1.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)";

const char* const kGridFragment = R"(#version 330 core
in vec3 nearPoint;
in vec3 farPoint;
uniform mat4 viewProj;
uniform vec3 eye;
uniform float cameraDistance;
uniform float baseStep;
uniform float blend;
uniform vec4 minorColor;
uniform vec4 majorColor;
uniform vec4 axisXColor;
uniform vec4 axisYColor;
out vec4 fragColor;

float gridLevel(vec2 p, float spacing) {
    vec2 c = p / spacing;
    vec2 d = max(fwidth(c), vec2(1e-6));
    vec2 g = abs(fract(c - 0.5) - 0.5) / d;
    float line = 1.0 - min(min(g.x, g.y), 1.0);
    float density = max(d.x, d.y);
    return line * (1.0 - smoothstep(0.25, 0.5, density));
}

float axisLine(float c) {
    float w = max(fwidth(c), 1e-6);
    return 1.0 - clamp(abs(c) / w - 0.2, 0.0, 1.0);
}

void main() {
    float t = -nearPoint.z / (farPoint.z - nearPoint.z);
    vec3 pos = nearPoint + t * (farPoint - nearPoint);

    float levelA = gridLevel(pos.xy, baseStep);
    float levelB = gridLevel(pos.xy, baseStep * 10.0);
    float levelC = gridLevel(pos.xy, baseStep * 100.0);
    float lineX = axisLine(pos.y);
    float lineY = axisLine(pos.x);

    if (!(t > 0.0))
        discard;

    vec4 clip = viewProj * vec4(pos, 1.0);
    float depth = clip.z / clip.w;
    if (depth > 1.0 || depth < -1.0)
        discard;
    gl_FragDepth = depth * 0.5 + 0.5;

    float dist = length(pos.xy - eye.xy);
    float fade = 1.0 - smoothstep(cameraDistance * 4.0, cameraDistance * 24.0, dist);

    vec4 acc = vec4(0.0);
    vec4 layers[5];
    layers[0] = vec4(minorColor.rgb, levelA * (1.0 - blend));
    layers[1] = vec4(mix(majorColor.rgb, minorColor.rgb, blend), levelB);
    layers[2] = vec4(majorColor.rgb, levelC * blend);
    layers[3] = vec4(axisXColor.rgb, lineX);
    layers[4] = vec4(axisYColor.rgb, lineY);
    for (int i = 0; i < 5; ++i) {
        float a = layers[i].a * fade;
        acc.rgb = layers[i].rgb * a + acc.rgb * (1.0 - a);
        acc.a = a + acc.a * (1.0 - a);
    }
    if (acc.a < 0.004)
        discard;
    fragColor = vec4(acc.rgb / acc.a, acc.a);
}
)";

const char* const kLineVertex = R"(#version 330 core
layout(location = 0) in vec3 position;
uniform mat4 mvp;
void main() {
    gl_Position = mvp * vec4(position, 1.0);
}
)";

const char* const kLineFragment = R"(#version 330 core
uniform vec4 color;
out vec4 fragColor;
void main() {
    fragColor = color;
}
)";

const char* const kBillboardVertex = R"(#version 330 core
uniform vec2 center;
uniform vec2 viewport;
uniform float radius;
out vec2 corner;
void main() {
    vec2 c = vec2((gl_VertexID & 1) == 0 ? -1.0 : 1.0, (gl_VertexID & 2) == 0 ? -1.0 : 1.0);
    corner = c;
    gl_Position = vec4(center + c * radius * 2.0 / viewport, 0.0, 1.0);
}
)";

const char* const kBillboardFragment = R"(#version 330 core
in vec2 corner;
uniform vec3 color;
uniform vec3 ring;
uniform float rays;
out vec4 fragColor;
void main() {
    float d = length(corner);
    if (d > 1.0)
        discard;
    float angle = atan(corner.y, corner.x);
    float glow = exp(-d * d * 7.0) * 0.55;
    float core = 1.0 - smoothstep(0.17, 0.23, d);
    float edge = 1.0 - smoothstep(0.0, 0.05, abs(d - 0.34));
    float spokes = rays * pow(abs(cos(angle * 4.0)), 24.0) * smoothstep(0.30, 0.42, d) * (1.0 - smoothstep(0.42, 0.96, d));
    float outline = 1.0 - smoothstep(0.0, 0.035, abs(d - 0.255));
    vec3 rgb = color * (glow + core + spokes * 0.9);
    float alpha = clamp(glow + core + spokes * 0.8, 0.0, 1.0);
    rgb = mix(rgb, ring, max(edge * 0.9, outline * 0.8));
    alpha = max(alpha, max(edge * 0.9, outline * 0.8));
    fragColor = vec4(rgb / max(alpha, 1e-4), alpha) ;
}
)";

const char* const kEdgeVertex = R"(#version 330 core
layout(location = 0) in vec3 endA;
layout(location = 1) in vec3 endB;
uniform mat4 mvp;
uniform vec2 viewport;
uniform float width;
uniform float bias;
out vec2 local;
flat out float segmentLength;
void main() {
    vec4 pa = mvp * vec4(endA, 1.0);
    vec4 pb = mvp * vec4(endB, 1.0);
    const float eps = 1e-4;
    local = vec2(0.0);
    segmentLength = 0.0;
    if (pa.w < eps && pb.w < eps) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    if (pa.w < eps)
        pa = mix(pa, pb, (eps - pa.w) / (pb.w - pa.w));
    else if (pb.w < eps)
        pb = mix(pb, pa, (eps - pb.w) / (pa.w - pb.w));
    vec2 sa = pa.xy / pa.w * viewport * 0.5;
    vec2 sb = pb.xy / pb.w * viewport * 0.5;
    vec2 d = sb - sa;
    float len = length(d);
    vec2 dir = len > 1e-6 ? d / len : vec2(1.0, 0.0);
    vec2 normal = vec2(-dir.y, dir.x);
    bool atEnd = (gl_VertexID & 1) != 0;
    float side = (gl_VertexID & 2) != 0 ? 1.0 : -1.0;
    float reach = width * 0.5 + 1.0;
    vec4 p = atEnd ? pb : pa;
    float along = atEnd ? reach : -reach;
    vec2 offset = normal * side * reach + dir * along;
    gl_Position = vec4(p.xy + offset * 2.0 / viewport * p.w, p.z - bias * p.w, p.w);
    local = vec2((atEnd ? len : 0.0) + along, side * reach);
    segmentLength = len;
}
)";

const char* const kEdgeFragment = R"(#version 330 core
uniform vec4 color;
uniform float width;
in vec2 local;
flat in float segmentLength;
out vec4 fragColor;
void main() {
    float dx = max(max(-local.x, 0.0), local.x - segmentLength);
    float dist = length(vec2(dx, local.y));
    float a = clamp(width * 0.5 + 0.5 - dist, 0.0, 1.0);
    if (a <= 0.0)
        discard;
    fragColor = vec4(color.rgb, color.a * a);
}
)";

const char* const kPointVertex = R"(#version 330 core
layout(location = 0) in vec3 position;
uniform mat4 mvp;
uniform float size;
uniform float bias;
void main() {
    vec4 p = mvp * vec4(position, 1.0);
    p.z -= bias * p.w;
    gl_Position = p;
    gl_PointSize = size + 2.0;
}
)";

const char* const kPointFragment = R"(#version 330 core
uniform vec4 color;
uniform float size;
out vec4 fragColor;
void main() {
    float r = length(gl_PointCoord * 2.0 - 1.0) * (size * 0.5 + 1.0);
    float a = clamp(size * 0.5 + 0.5 - r, 0.0, 1.0);
    if (a <= 0.0)
        discard;
    fragColor = vec4(color.rgb, color.a * a);
}
)";

QVector4D toVector(const QColor& c) {
    return QVector4D(c.redF(), c.greenF(), c.blueF(), c.alphaF());
}

QMatrix4x4 columnMajor(const float* values) {
    QMatrix4x4 m;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            m(r, c) = values[c * 4 + r];
    return m;
}

std::vector<float> edgeSegments(const cad::Mesh& mesh) {
    std::set<std::pair<uint32_t, uint32_t>> seen;
    std::vector<float> out;
    const size_t vertexCount = mesh.positions.size() / 3;
    auto add = [&](uint32_t a, uint32_t b) {
        if (a == b || a >= vertexCount || b >= vertexCount)
            return;
        if (!seen.insert({std::min(a, b), std::max(a, b)}).second)
            return;
        for (uint32_t v : {a, b})
            for (size_t k = 0; k < 3; ++k)
                out.push_back(mesh.positions[v * 3 + k]);
    };
    size_t offset = 0;
    for (uint32_t size : mesh.faceSizes) {
        if (offset + size > mesh.faceIndices.size())
            break;
        for (uint32_t i = 0; i < size; ++i)
            add(mesh.faceIndices[offset + i], mesh.faceIndices[offset + (i + 1) % size]);
        offset += size;
    }
    if (mesh.faceSizes.empty())
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
            for (size_t k = 0; k < 3; ++k)
                add(mesh.indices[i + k], mesh.indices[i + (k + 1) % 3]);
    return out;
}

}  // namespace

struct Viewport::GpuPart {
    std::unique_ptr<QOpenGLVertexArrayObject> vao;
    QOpenGLBuffer vertices{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer indices{QOpenGLBuffer::IndexBuffer};
    GLsizei indexCount = 0;
    GLsizei vertexCount = 0;
    std::unique_ptr<QOpenGLVertexArrayObject> edgeVao;
    QOpenGLBuffer edgeBuffer{QOpenGLBuffer::VertexBuffer};
    GLsizei edgeCount = 0;
    std::unique_ptr<QOpenGLVertexArrayObject> looseVao;
    GLsizei looseCount = 0;
    QMatrix4x4 model;
    std::size_t sceneIndex = 0;
    QVector4D color;

    void destroy() {
        if (vao)
            vao->destroy();
        if (vertices.isCreated())
            vertices.destroy();
        if (indices.isCreated())
            indices.destroy();
        if (edgeVao)
            edgeVao->destroy();
        if (looseVao)
            looseVao->destroy();
        if (edgeBuffer.isCreated())
            edgeBuffer.destroy();
    }
};

class Viewport::Overlay : public QWidget {
public:
    explicit Overlay(Viewport* owner) : QWidget(owner), owner_(owner) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_TranslucentBackground);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        owner_->paintOverlay(painter);
    }

private:
    Viewport* owner_;
};

Viewport::Viewport(QWidget* parent) : QOpenGLWidget(parent) {
    setMinimumSize(200, 200);
    overlay_ = new Overlay(this);
    overlay_->setGeometry(rect());
    overlay_->raise();

    toolBar_ = new QWidget(this);
    toolBar_->setObjectName(QStringLiteral("areaToolBar"));
    auto* layout = new QHBoxLayout(toolBar_);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    auto* group = new QButtonGroup(toolBar_);
    const char* names[] = {"toolClick", "toolBox", "toolLasso"};
    for (int i = 0; i < 3; ++i) {
        toolButtons_[i] = new QToolButton(toolBar_);
        toolButtons_[i]->setObjectName(QString::fromLatin1(names[i]));
        toolButtons_[i]->setCheckable(true);
        toolButtons_[i]->setCursor(Qt::PointingHandCursor);
        group->addButton(toolButtons_[i], i);
        layout->addWidget(toolButtons_[i]);
        connect(toolButtons_[i], &QToolButton::clicked, this, [this, i] { setAreaTool(static_cast<AreaTool>(i)); });
    }
    toolButtons_[0]->setChecked(true);
    toolBar_->hide();

    exitCamera_ = new QToolButton(this);
    exitCamera_->setObjectName(QStringLiteral("exitCameraView"));
    exitCamera_->setCursor(Qt::PointingHandCursor);
    exitCamera_->hide();
    connect(exitCamera_, &QToolButton::clicked, this, &Viewport::exitCameraViewRequested);

    retranslate();
    connect(&Language::instance(), &Language::changed, this, &Viewport::retranslate);
}

void Viewport::retranslate() {
    toolButtons_[0]->setText(translate("viewport.tool.click"));
    toolButtons_[0]->setToolTip(translate("viewport.tool.click.tooltip"));
    toolButtons_[1]->setText(translate("viewport.tool.box"));
    toolButtons_[1]->setToolTip(translate("viewport.tool.box.tooltip"));
    toolButtons_[2]->setText(translate("viewport.tool.lasso"));
    toolButtons_[2]->setToolTip(translate("viewport.tool.lasso.tooltip"));
    exitCamera_->setText(translate("viewport.exitCamera"));
    exitCamera_->setToolTip(translate("viewport.exitCamera.tooltip"));
    toolBar_->adjustSize();
    exitCamera_->adjustSize();
}

void Viewport::updateBars() {
    const bool through = viewingThroughCamera();
    toolBar_->setVisible(pickMode_ && !through);
    exitCamera_->setVisible(through);
    toolBar_->move(8, 8);
    exitCamera_->move(8, 8);
    toolBar_->raise();
    exitCamera_->raise();
}

void Viewport::setAreaTool(AreaTool tool) {
    areaTool_ = tool;
    toolButtons_[static_cast<int>(tool)]->setChecked(true);
    selecting_ = false;
    update();
}

void Viewport::resizeEvent(QResizeEvent* event) {
    QOpenGLWidget::resizeEvent(event);
    overlay_->setGeometry(rect());
}

Viewport::~Viewport() {
    if (!isValid())
        return;
    makeCurrent();
    releaseParts();
    if (axisVao_)
        axisVao_->destroy();
    if (emptyVao_)
        emptyVao_->destroy();
    if (axisBuffer_.isCreated())
        axisBuffer_.destroy();
    doneCurrent();
}

void Viewport::setScene(const cad::Scene& scene) {
    scene_ = scene;
    sceneDirty_ = true;
    restTransforms_.clear();
    for (const cad::Part& part : scene_.parts) {
        std::array<float, 16> rest;
        std::copy(std::begin(part.transform), std::end(part.transform), rest.begin());
        restTransforms_.push_back(rest);
    }

    const float inf = std::numeric_limits<float>::infinity();
    QVector3D lo(inf, inf, inf);
    QVector3D hi(-inf, -inf, -inf);
    hasBounds_ = false;
    for (const cad::Part& part : scene_.parts) {
        const std::vector<float>& p = part.mesh.positions;
        if (p.size() < 3 || p.size() % 3 != 0 || part.mesh.empty())
            continue;
        const QMatrix4x4 model = columnMajor(part.transform);
        for (size_t i = 0; i + 2 < p.size(); i += 3) {
            const QVector3D v = model.map(QVector3D(p[i], p[i + 1], p[i + 2]));
            lo = QVector3D(std::min(lo.x(), v.x()), std::min(lo.y(), v.y()), std::min(lo.z(), v.z()));
            hi = QVector3D(std::max(hi.x(), v.x()), std::max(hi.y(), v.y()), std::max(hi.z(), v.z()));
            hasBounds_ = true;
        }
    }
    if (hasBounds_) {
        boundsMin_ = lo;
        boundsMax_ = hi;
        if (!framed_) {
            framed_ = true;
            framePending_ = true;
        }
    }
    update();
    applyBoneTransforms();
}

void Viewport::frameScene() {
    QVector3D low = boundsMin_;
    QVector3D high = boundsMax_;
    bool any = hasBounds_;
    if (gizmos_) {
        const auto include = [&](const std::array<double, 3>& p) {
            const QVector3D v(static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2]));
            if (!any) {
                low = high = v;
                any = true;
                return;
            }
            low = QVector3D(std::min(low.x(), v.x()), std::min(low.y(), v.y()), std::min(low.z(), v.z()));
            high = QVector3D(std::max(high.x(), v.x()), std::max(high.y(), v.y()), std::max(high.z(), v.z()));
        };
        for (const cad::CameraPose& c : stage_.cameras)
            include({c.world[12], c.world[13], c.world[14]});
        for (const cad::LightPose& l : stage_.lights)
            include(l.position);
    }
    if (!any)
        return;
    camera_.frame(low, high, aspect());
    emit cameraChanged();
    update();
}

float Viewport::aspect() const {
    return height() > 0 ? static_cast<float>(width()) / static_cast<float>(height()) : 1.0f;
}

bool Viewport::event(QEvent* event) {
    if (event->type() == ui::Theme::changedEventType())
        update();
    return QOpenGLWidget::event(event);
}

void Viewport::initializeGL() {
    if (!gl_.initializeOpenGLFunctions()) {
        qWarning("Viewport: OpenGL 3.3 core tidak tersedia");
        glFailed_ = true;
        return;
    }

    bool ok = meshProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, kMeshVertex);
    ok = meshProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, kMeshFragment) && ok;
    ok = meshProgram_.link() && ok;
    ok = lineProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, kLineVertex) && ok;
    ok = lineProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, kLineFragment) && ok;
    ok = lineProgram_.link() && ok;
    ok = edgeProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, kEdgeVertex) && ok;
    ok = edgeProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, kEdgeFragment) && ok;
    ok = edgeProgram_.link() && ok;
    ok = pointProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, kPointVertex) && ok;
    ok = pointProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, kPointFragment) && ok;
    ok = pointProgram_.link() && ok;
    ok = gridProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, kGridVertex) && ok;
    ok = gridProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, kGridFragment) && ok;
    ok = gridProgram_.link() && ok;
    ok = billboardProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, kBillboardVertex) && ok;
    ok = billboardProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, kBillboardFragment) && ok;
    ok = billboardProgram_.link() && ok;
    if (!ok) {
        qWarning("Viewport: shader gagal: %s %s %s %s %s", qPrintable(meshProgram_.log()),
                 qPrintable(lineProgram_.log()), qPrintable(gridProgram_.log()),
                 qPrintable(edgeProgram_.log()), qPrintable(pointProgram_.log()));
        glFailed_ = true;
        return;
    }

    emptyVao_ = std::make_unique<QOpenGLVertexArrayObject>();
    emptyVao_->create();

    axisVao_ = std::make_unique<QOpenGLVertexArrayObject>();
    axisVao_->create();
    axisVao_->bind();
    axisBuffer_.create();
    axisBuffer_.bind();
    const float axis[6] = {0, 0, 0, 0, 0, 1};
    axisBuffer_.allocate(axis, sizeof(axis));
    gl_.glEnableVertexAttribArray(0);
    gl_.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    axisVao_->release();
    axisBuffer_.release();

    gizmoVao_ = std::make_unique<QOpenGLVertexArrayObject>();
    gizmoVao_->create();
    gizmoVao_->bind();
    gizmoBuffer_.create();
    gizmoBuffer_.bind();
    gl_.glEnableVertexAttribArray(0);
    gl_.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    gizmoVao_->release();
    gizmoBuffer_.release();
}

void Viewport::releaseParts() {
    for (auto& part : parts_)
        part->destroy();
    parts_.clear();
}

void Viewport::uploadScene() {
    sceneDirty_ = false;
    releaseParts();

    for (const cad::Part& part : scene_.parts) {
        const cad::Mesh& mesh = part.mesh;
        if (mesh.positions.size() < 9 || mesh.positions.size() % 3 != 0)
            continue;
        if (mesh.indices.empty() || mesh.indices.size() % 3 != 0)
            continue;
        const size_t vertexCount = mesh.positions.size() / 3;
        if (std::any_of(mesh.indices.begin(), mesh.indices.end(),
                        [vertexCount](uint32_t i) { return i >= vertexCount; }))
            continue;

        auto gpu = std::make_unique<GpuPart>();
        gpu->vao = std::make_unique<QOpenGLVertexArrayObject>();
        gpu->vao->create();
        gpu->vao->bind();

        gpu->vertices.create();
        gpu->vertices.bind();
        gpu->vertices.allocate(mesh.positions.data(),
                               static_cast<int>(mesh.positions.size() * sizeof(float)));
        gpu->indices.create();
        gpu->indices.bind();
        gpu->indices.allocate(mesh.indices.data(),
                              static_cast<int>(mesh.indices.size() * sizeof(uint32_t)));
        gl_.glEnableVertexAttribArray(0);
        gl_.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);

        gpu->vao->release();
        gpu->vertices.release();
        gpu->indices.release();

        gpu->vertexCount = static_cast<GLsizei>(vertexCount);
        std::vector<float> segments = edgeSegments(mesh);
        gpu->edgeCount = static_cast<GLsizei>(segments.size() / 6);
        for (std::size_t i = 0; i + 1 < mesh.looseEdges.size(); i += 2) {
            const uint32_t a = mesh.looseEdges[i], b = mesh.looseEdges[i + 1];
            if (a == b || a >= vertexCount || b >= vertexCount)
                continue;
            for (const uint32_t v : {a, b})
                for (std::size_t k = 0; k < 3; ++k)
                    segments.push_back(mesh.positions[v * 3 + k]);
            ++gpu->looseCount;
        }
        if (!segments.empty()) {
            gpu->edgeBuffer.create();
            gpu->edgeBuffer.bind();
            gpu->edgeBuffer.allocate(segments.data(), static_cast<int>(segments.size() * sizeof(float)));
            const auto attach = [&](QOpenGLVertexArrayObject& vao, std::size_t firstInstance) {
                vao.create();
                vao.bind();
                gpu->edgeBuffer.bind();
                for (GLuint slot = 0; slot < 2; ++slot) {
                    gl_.glEnableVertexAttribArray(slot);
                    gl_.glVertexAttribPointer(
                        slot, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                        reinterpret_cast<const void*>((firstInstance * 6 + slot * 3) * sizeof(float)));
                    gl_.glVertexAttribDivisor(slot, 1);
                }
                vao.release();
            };
            if (gpu->edgeCount > 0) {
                gpu->edgeVao = std::make_unique<QOpenGLVertexArrayObject>();
                attach(*gpu->edgeVao, 0);
            }
            if (gpu->looseCount > 0) {
                gpu->looseVao = std::make_unique<QOpenGLVertexArrayObject>();
                attach(*gpu->looseVao, static_cast<std::size_t>(gpu->edgeCount));
            }
            gpu->edgeBuffer.release();
        }

        gpu->indexCount = static_cast<GLsizei>(mesh.indices.size());
        gpu->model = columnMajor(part.transform);
        gpu->sceneIndex = static_cast<std::size_t>(&part - scene_.parts.data());
        gpu->color = QVector4D(part.color.r, part.color.g, part.color.b, part.color.a);
        parts_.push_back(std::move(gpu));
    }
}

void Viewport::drawGrid(const QMatrix4x4& view, const QMatrix4x4& projection, const QVector3D& eye, float distance) {
    const ui::Theme& theme = ui::Theme::current();
    const float exponent = std::log10(distance / 5.0f);
    const float base = std::pow(10.0f, std::floor(exponent));
    const float blend = exponent - std::floor(exponent);
    const QMatrix4x4 viewProj = projection * view;

    gridProgram_.bind();
    gridProgram_.setUniformValue("invViewProj", viewProj.inverted());
    gridProgram_.setUniformValue("viewProj", viewProj);
    gridProgram_.setUniformValue("eye", eye);
    gridProgram_.setUniformValue("cameraDistance", distance);
    gridProgram_.setUniformValue("baseStep", base);
    gridProgram_.setUniformValue("blend", blend);
    gridProgram_.setUniformValue("minorColor", toVector(theme.gridMinor));
    gridProgram_.setUniformValue("majorColor", toVector(theme.gridMajor));
    gridProgram_.setUniformValue("axisXColor", toVector(theme.axisX));
    gridProgram_.setUniformValue("axisYColor", toVector(theme.axisY));

    gl_.glEnable(GL_BLEND);
    gl_.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl_.glDepthMask(GL_FALSE);
    emptyVao_->bind();
    gl_.glDrawArrays(GL_TRIANGLES, 0, 3);
    emptyVao_->release();
    gl_.glDepthMask(GL_TRUE);
    gridProgram_.release();

    QMatrix4x4 axisModel;
    axisModel.scale(1.0f, 1.0f, 20.0f * base);
    lineProgram_.bind();
    lineProgram_.setUniformValue("mvp", viewProj * axisModel);
    lineProgram_.setUniformValue("color", toVector(theme.axisZ));
    axisVao_->bind();
    gl_.glDrawArrays(GL_LINES, 0, 2);
    axisVao_->release();
    lineProgram_.release();
    gl_.glDisable(GL_BLEND);
}

const cad::CameraPose* Viewport::activeCameraPose() const {
    for (const cad::CameraPose& c : stage_.cameras)
        if (c.id == activeCamera_)
            return &c;
    return nullptr;
}

bool Viewport::viewingThroughCamera() const {
    return options_.throughCamera && activeCameraPose() != nullptr;
}

QRectF Viewport::cameraFrame() const {
    const cad::CameraPose* camera = activeCameraPose();
    if (!camera || width() <= 0 || height() <= 0)
        return QRectF(rect());
    constexpr double kMargin = 0.92;
    const double aspect = camera->aspect > 0.0 ? camera->aspect : 1.0;
    const double frameWidth = std::min<double>(width(), height() * aspect) * kMargin;
    const double frameHeight = frameWidth / aspect;
    return QRectF((width() - frameWidth) * 0.5, (height() - frameHeight) * 0.5, frameWidth, frameHeight);
}

QMatrix4x4 Viewport::currentView() const {
    if (viewingThroughCamera()) {
        std::array<float, 16> f;
        const cad::CameraPose* camera = activeCameraPose();
        for (std::size_t i = 0; i < 16; ++i)
            f[i] = static_cast<float>(camera->world[i]);
        return columnMajor(f.data()).inverted();
    }
    return camera_.view();
}

QMatrix4x4 Viewport::currentProjection() const {
    if (viewingThroughCamera()) {
        const cad::CameraPose* camera = activeCameraPose();
        const QRectF frame = cameraFrame();
        const double halfTan = std::tan(qDegreesToRadians(camera->fov) * 0.5) * height() / std::max(frame.height(), 1.0);
        const double fov = qRadiansToDegrees(2.0 * std::atan(halfTan));
        QMatrix4x4 m;
        m.perspective(static_cast<float>(fov), aspect(), static_cast<float>(camera->nearClip),
                      static_cast<float>(camera->farClip));
        return m;
    }
    return camera_.projection(aspect());
}

void Viewport::setStage(cad::StagePose pose, int activeCamera, int selectedObject, bool gizmos) {
    stage_ = std::move(pose);
    activeCamera_ = activeCamera;
    selectedObject_ = selectedObject;
    gizmos_ = gizmos;
    updateBars();
    update();
}

void Viewport::setSceneLighting(bool on) {
    if (sceneLighting_ == on)
        return;
    sceneLighting_ = on;
    update();
}

void Viewport::setLightUniforms(const QMatrix4x4& view) {
    if (!sceneLighting_) {
        meshProgram_.setUniformValue("lightCount", -1);
        return;
    }
    QVector4D positions[cad::kMaxLights];
    QVector3D directions[cad::kMaxLights];
    QVector3D colors[cad::kMaxLights];
    QVector4D params[cad::kMaxLights];
    int count = 0;
    for (const cad::LightPose& light : stage_.lights) {
        if (count >= cad::kMaxLights)
            break;
        const QVector3D position = view.map(QVector3D(static_cast<float>(light.position[0]),
                                                       static_cast<float>(light.position[1]),
                                                       static_cast<float>(light.position[2])));
        QVector3D direction = view.mapVector(QVector3D(static_cast<float>(light.direction[0]),
                                                       static_cast<float>(light.direction[1]),
                                                       static_cast<float>(light.direction[2])));
        direction.normalize();
        const float half = static_cast<float>(qDegreesToRadians(light.spotAngle * 0.5));
        const float outer = std::cos(half);
        const float inner = std::max(std::cos(half * static_cast<float>(1.0 - light.spotBlend)), outer + 1e-4f);
        positions[count] = QVector4D(position, static_cast<float>(static_cast<int>(light.type)));
        directions[count] = direction;
        colors[count] = QVector3D(static_cast<float>(light.color[0] * light.intensity),
                                  static_cast<float>(light.color[1] * light.intensity),
                                  static_cast<float>(light.color[2] * light.intensity));
        params[count] = QVector4D(static_cast<float>(light.range), outer, inner, 0.0f);
        ++count;
    }
    meshProgram_.setUniformValue("lightCount", count);
    meshProgram_.setUniformValue("ambient", QVector3D(static_cast<float>(stage_.ambient[0]),
                                                      static_cast<float>(stage_.ambient[1]),
                                                      static_cast<float>(stage_.ambient[2])));
    if (count > 0) {
        meshProgram_.setUniformValueArray("lightPos", positions, count);
        meshProgram_.setUniformValueArray("lightDir", directions, count);
        meshProgram_.setUniformValueArray("lightColor", colors, count);
        meshProgram_.setUniformValueArray("lightParams", params, count);
    }
}

void Viewport::paintGL() {
    const ui::Theme& theme = ui::Theme::current();
    const QColor bg = theme.viewportBackground;

    if (glFailed_) {
        glClearColor(bg.redF(), bg.greenF(), bg.blueF(), 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }

    if (framePending_) {
        framePending_ = false;
        camera_.frame(boundsMin_, boundsMax_, aspect());
    }
    if (sceneDirty_)
        uploadScene();

    gl_.glClearColor(bg.redF(), bg.greenF(), bg.blueF(), 1.0f);
    gl_.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl_.glEnable(GL_DEPTH_TEST);
    gl_.glDepthFunc(GL_LEQUAL);

    const QMatrix4x4 view = currentView();
    const QMatrix4x4 projection = currentProjection();
    viewProjection_ = projection * view;

    meshProgram_.bind();
    setLightUniforms(view);
    meshProgram_.setUniformValue("view", view);
    meshProgram_.setUniformValue("projection", projection);
    meshProgram_.setUniformValue("alpha", options_.xray ? 0.28f : 1.0f);
    if (options_.xray) {
        gl_.glEnable(GL_BLEND);
        gl_.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl_.glDepthMask(GL_FALSE);
    } else {
        gl_.glEnable(GL_POLYGON_OFFSET_FILL);
        gl_.glPolygonOffset(1.0f, 1.0f);
    }
    for (const auto& part : parts_) {
        meshProgram_.setUniformValue("model", part->model);
        meshProgram_.setUniformValue("color", part->color);
        part->vao->bind();
        gl_.glDrawElements(GL_TRIANGLES, part->indexCount, GL_UNSIGNED_INT, nullptr);
        part->vao->release();
    }
    gl_.glDisable(GL_POLYGON_OFFSET_FILL);
    meshProgram_.release();

    if (options_.xray) {
        lineProgram_.bind();
        gl_.glDisable(GL_DEPTH_TEST);
        gl_.glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        for (const auto& part : parts_) {
            lineProgram_.setUniformValue("mvp", projection * view * part->model);
            lineProgram_.setUniformValue(
                "color", QVector4D(std::min(part->color.x() * 0.5f + 0.5f, 1.0f),
                                   std::min(part->color.y() * 0.5f + 0.5f, 1.0f),
                                   std::min(part->color.z() * 0.5f + 0.5f, 1.0f), 0.85f));
            part->vao->bind();
            gl_.glDrawElements(GL_TRIANGLES, part->indexCount, GL_UNSIGNED_INT, nullptr);
            part->vao->release();
        }
        gl_.glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        gl_.glEnable(GL_DEPTH_TEST);
        gl_.glDepthMask(GL_TRUE);
        lineProgram_.release();
    }

    bool anyLoose = false;
    for (const auto& part : parts_)
        anyLoose = anyLoose || part->looseVao;
    if (options_.edges || options_.vertices || anyLoose) {
        const float dpr = static_cast<float>(devicePixelRatioF());
        const QVector2D pixels(width() * dpr, height() * dpr);
        const QVector4D black(0.0f, 0.0f, 0.0f, 1.0f);
        if (options_.xray)
            gl_.glDisable(GL_DEPTH_TEST);
        gl_.glEnable(GL_BLEND);
        gl_.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        if (options_.edges || anyLoose) {
            edgeProgram_.bind();
            edgeProgram_.setUniformValue("viewport", pixels);
            edgeProgram_.setUniformValue("width", 2.5f * dpr);
            edgeProgram_.setUniformValue("bias", 0.0003f);
            edgeProgram_.setUniformValue("color", black);
            for (const auto& part : parts_) {
                edgeProgram_.setUniformValue("mvp", projection * view * part->model);
                if (options_.edges && part->edgeVao) {
                    part->edgeVao->bind();
                    gl_.glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, part->edgeCount);
                    part->edgeVao->release();
                }
                if (part->looseVao) {
                    part->looseVao->bind();
                    gl_.glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, part->looseCount);
                    part->looseVao->release();
                }
            }
            edgeProgram_.release();
        }
        if (options_.vertices) {
            gl_.glEnable(GL_PROGRAM_POINT_SIZE);
            pointProgram_.bind();
            pointProgram_.setUniformValue("size", 7.0f * dpr);
            pointProgram_.setUniformValue("bias", 0.0012f);
            pointProgram_.setUniformValue("color", black);
            for (const auto& part : parts_) {
                pointProgram_.setUniformValue("mvp", projection * view * part->model);
                part->vao->bind();
                gl_.glDrawArrays(GL_POINTS, 0, part->vertexCount);
                part->vao->release();
            }
            pointProgram_.release();
            gl_.glDisable(GL_PROGRAM_POINT_SIZE);
        }
        gl_.glDisable(GL_BLEND);
        gl_.glEnable(GL_DEPTH_TEST);
    }

    if (viewingThroughCamera()) {
        const cad::CameraPose* active = activeCameraPose();
        const QVector3D eye(static_cast<float>(active->world[12]), static_cast<float>(active->world[13]),
                            static_cast<float>(active->world[14]));
        drawGrid(view, projection, eye, std::max(eye.length(), 1.0f));
    } else {
        drawGrid(view, projection, camera_.eye(), camera_.distance());
    }

    if (gizmos_ && !viewingThroughCamera())
        drawLightGizmos(view, projection);

    overlay_->update();
}

void Viewport::setOptions(const ViewportOptions& options) {
    if (options == options_)
        return;
    options_ = options;
    updateBars();
    update();
}

void Viewport::drawSelections(QPainter& painter) {
    const QColor color = ui::Theme::current().selection;
    QColor fill = color;
    fill.setAlphaF(0.45);

    auto project = [this](const QMatrix4x4& model, const std::vector<float>& p, std::size_t i, QPointF& out) {
        const QVector4D clip = viewProjection_ * model * QVector4D(p[i], p[i + 1], p[i + 2], 1.0f);
        if (clip.w() <= 1e-6f)
            return false;
        out = QPointF((clip.x() / clip.w() * 0.5 + 0.5) * width(), (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * height());
        return true;
    };

    for (const cad::Part& part : scene_.parts) {
        if (part.block != focusBlock_)
            continue;
        const QMatrix4x4 model = columnMajor(part.transform);
        for (const cad::Highlight& h : part.highlights) {
            if (h.modifier != focusModifier_)
                continue;
            const std::vector<float>& p = h.positions;
            QPointF a, b, c;
            if (h.kind == cad::SelectionKind::Face) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(fill);
                for (std::size_t i = 0; i + 8 < p.size(); i += 9)
                    if (project(model, p, i, a) && project(model, p, i + 3, b) && project(model, p, i + 6, c)) {
                        const QPointF triangle[3] = {a, b, c};
                        painter.drawPolygon(triangle, 3);
                    }
            } else if (h.kind == cad::SelectionKind::Edge) {
                painter.setPen(QPen(color, 3.0, Qt::SolidLine, Qt::RoundCap));
                if (p.size() >= 6 && project(model, p, 0, a) && project(model, p, 3, b))
                    painter.drawLine(a, b);
            } else {
                painter.setPen(QPen(Qt::white, 1.5));
                painter.setBrush(color);
                if (p.size() >= 3 && project(model, p, 0, a))
                    painter.drawEllipse(a, 6.0, 6.0);
            }
        }
    }
}

void Viewport::drawOrigins(QPainter& painter) {
    const ui::Theme& theme = ui::Theme::current();
    const QColor colors[3] = {theme.axisX, theme.axisY, theme.axisZ};
    constexpr double kLength = 34.0;

    auto project = [this](const QVector3D& world, QPointF& out) {
        const QVector4D clip = viewProjection_ * QVector4D(world, 1.0f);
        if (clip.w() <= 1e-6f)
            return false;
        out = QPointF((clip.x() / clip.w() * 0.5 + 0.5) * width(), (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * height());
        return true;
    };

    for (const cad::Part& part : scene_.parts) {
        const QMatrix4x4 model = columnMajor(part.transform);
        const QVector3D origin = (model * QVector4D(part.pivot[0], part.pivot[1], part.pivot[2], 1.0f)).toVector3D();
        QPointF center;
        if (!project(origin, center))
            continue;
        const bool focused = part.block == focusBlock_;
        const double scale = focused ? 1.0 : 0.65;
        for (int axis = 0; axis < 3; ++axis) {
            QVector3D direction = model.column(axis).toVector3D();
            if (direction.lengthSquared() < 1e-12f)
                continue;
            direction.normalize();
            QPointF tip;
            // Panjang tetap di layar: arah diambil dari titik sedikit di sepanjang sumbu.
            if (!project(origin + direction * 0.01f, tip))
                continue;
            QPointF delta = tip - center;
            const double length = std::hypot(delta.x(), delta.y());
            if (length < 1e-9)
                continue;
            delta *= kLength * scale / length;
            painter.setPen(QPen(colors[axis], focused ? 2.5 : 2.0, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(center, center + delta);
        }
        painter.setPen(QPen(Qt::black, 1.5));
        painter.setBrush(Qt::white);
        painter.drawEllipse(center, 4.0, 4.0);
    }
}

void Viewport::setBoneTransforms(std::map<int, std::array<double, 16>> transforms) {
    boneDeltas_.clear();
    for (const auto& [id, values] : transforms) {
        std::array<float, 16> f;
        for (std::size_t k = 0; k < 16; ++k)
            f[k] = static_cast<float>(values[k]);
        boneDeltas_[id] = columnMajor(f.data());
    }
    applyBoneTransforms();
}

void Viewport::applyBoneTransforms() {
    for (std::size_t i = 0; i < scene_.parts.size() && i < restTransforms_.size(); ++i) {
        cad::Part& part = scene_.parts[i];
        QMatrix4x4 model = columnMajor(restTransforms_[i].data());
        if (part.bone != 0) {
            const auto it = boneDeltas_.find(part.bone);
            if (it != boneDeltas_.end())
                model = it->second * model;
        }
        std::copy(model.constData(), model.constData() + 16, std::begin(part.transform));
    }
    for (auto& gpu : parts_)
        if (gpu->sceneIndex < scene_.parts.size())
            gpu->model = columnMajor(scene_.parts[gpu->sceneIndex].transform);
    update();
}

void Viewport::setPose(std::vector<cad::PoseBone> bones, int selected) {
    bones_ = std::move(bones);
    selectedBone_ = selected;
    update();
}

void Viewport::drawBones(QPainter& painter) {
    if (bones_.empty())
        return;
    const ui::Theme& theme = ui::Theme::current();
    const auto project = [this](const std::array<double, 3>& p, QPointF& out) {
        const QVector4D clip = viewProjection_ * QVector4D(static_cast<float>(p[0]), static_cast<float>(p[1]),
                                                           static_cast<float>(p[2]), 1.0f);
        if (clip.w() <= 1e-6f)
            return false;
        out = QPointF((clip.x() / clip.w() * 0.5 + 0.5) * width(),
                      (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * height());
        return true;
    };
    painter.setRenderHint(QPainter::Antialiasing, true);
    for (int pass = 0; pass < 2; ++pass) {
        for (std::size_t i = 0; i < bones_.size(); ++i) {
            const bool selected = static_cast<int>(i) == selectedBone_;
            if (selected != (pass == 1))
                continue;
            QPointF head, tail;
            if (!project(bones_[i].head, head) || !project(bones_[i].tail, tail))
                continue;
            const QPointF delta = tail - head;
            const double length = std::hypot(delta.x(), delta.y());
            QColor fill = selected ? theme.selection : theme.accent;
            fill.setAlpha(selected ? 170 : 120);
            painter.setPen(QPen(selected ? theme.selection : theme.accent.lighter(130), selected ? 2.0 : 1.2));
            painter.setBrush(fill);
            if (length > 1.0) {
                const QPointF normal(-delta.y() / length, delta.x() / length);
                const double width = std::clamp(length * 0.12, 3.0, 12.0);
                const QPointF waist = head + delta * 0.15;
                const QPolygonF shape{head, waist + normal * width, tail, waist - normal * width};
                painter.drawPolygon(shape);
            }
            painter.setBrush(selected ? Qt::white : theme.surface);
            painter.drawEllipse(head, selected ? 4.5 : 3.5, selected ? 4.5 : 3.5);
        }
    }
}

void Viewport::drawCameraFrame(QPainter& painter) {
    const cad::CameraPose* camera = activeCameraPose();
    if (!camera)
        return;
    const ui::Theme& theme = ui::Theme::current();
    const QRectF frame = cameraFrame();
    QColor shade = theme.viewportBackground;
    shade.setAlpha(150);
    painter.setPen(Qt::NoPen);
    painter.setBrush(shade);
    painter.drawRect(QRectF(0, 0, width(), frame.top()));
    painter.drawRect(QRectF(0, frame.bottom(), width(), height() - frame.bottom()));
    painter.drawRect(QRectF(0, frame.top(), frame.left(), frame.height()));
    painter.drawRect(QRectF(frame.right(), frame.top(), width() - frame.right(), frame.height()));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(theme.text, 1.5));
    painter.drawRect(frame);
    painter.setPen(theme.textMuted);
    painter.drawText(frame.topLeft() + QPointF(6, 16),
                     QStringLiteral("FOV %1\u00B0  %2").arg(camera->fov, 0, 'g', 4).arg(QString::number(camera->aspect, 'f', 2)));
}

void Viewport::drawStageGizmos(QPainter& painter) {
    const ui::Theme& theme = ui::Theme::current();
    const QVector3D eye = camera_.eye();
    const auto project = [this](const QVector3D& world, QPointF& out) {
        const QVector4D clip = viewProjection_ * QVector4D(world, 1.0f);
        if (clip.w() <= 1e-6f)
            return false;
        out = QPointF((clip.x() / clip.w() * 0.5 + 0.5) * width(), (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * height());
        return true;
    };
    const auto segment = [&](const QVector3D& a, const QVector3D& b) {
        QPointF pa, pb;
        if (project(a, pa) && project(b, pb))
            painter.drawLine(pa, pb);
    };

    painter.setBrush(Qt::NoBrush);
    for (const cad::CameraPose& camera : stage_.cameras) {
        std::array<float, 16> f;
        for (std::size_t i = 0; i < 16; ++i)
            f[i] = static_cast<float>(camera.world[i]);
        const QMatrix4x4 world = columnMajor(f.data());
        const QVector3D origin = world.map(QVector3D(0, 0, 0));
        const float size = std::max((origin - eye).length() * 0.12f, 1e-3f);
        const float halfHeight = std::min(static_cast<float>(std::tan(qDegreesToRadians(camera.fov) * 0.5)), 1.5f) * size;
        const float halfWidth = halfHeight * static_cast<float>(camera.aspect);
        const QVector3D corners[4] = {world.map(QVector3D(-halfWidth, -halfHeight, -size)),
                                      world.map(QVector3D(halfWidth, -halfHeight, -size)),
                                      world.map(QVector3D(halfWidth, halfHeight, -size)),
                                      world.map(QVector3D(-halfWidth, halfHeight, -size))};
        const bool selected = camera.id == selectedObject_;
        const bool active = camera.id == activeCamera_;
        QColor color = selected ? theme.selection : theme.text;
        painter.setPen(QPen(color, selected ? 2.2 : 1.4));
        for (int i = 0; i < 4; ++i) {
            segment(origin, corners[i]);
            segment(corners[i], corners[(i + 1) % 4]);
        }
        const QVector3D apexTop = world.map(QVector3D(0, halfHeight * 1.5f, -size));
        segment(corners[2], apexTop);
        segment(corners[3], apexTop);
        QPointF at;
        if (project(origin, at)) {
            painter.setPen(QPen(Qt::black, 1.5));
            painter.setBrush(active ? color : theme.surface);
            painter.drawEllipse(at, 4.5, 4.5);
            painter.setBrush(Qt::NoBrush);
        }
    }

}

void Viewport::drawLightGizmos(const QMatrix4x4& view, const QMatrix4x4& projection) {
    if (stage_.lights.empty())
        return;
    const ui::Theme& theme = ui::Theme::current();
    const QVector3D eye = camera_.eye();
    const float dpr = static_cast<float>(devicePixelRatioF());
    const QVector2D pixels(width() * dpr, height() * dpr);
    const QMatrix4x4 mvp = projection * view;
    const auto vec = [](const std::array<double, 3>& v) {
        return QVector3D(static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2]));
    };
    const auto rgb = [](const QColor& c) { return QVector3D(c.redF(), c.greenF(), c.blueF()); };

    struct Body {
        std::vector<float> triangles;
        std::vector<float> lines;
        QVector4D fill;
        QVector4D stroke;
    };
    std::vector<Body> bodies;
    struct Mark {
        QVector4D clip;
        QVector3D color;
        QVector3D ring;
        float radius;
        float rays;
    };
    std::vector<Mark> marks;

    for (const cad::LightPose& light : stage_.lights) {
        const QVector3D position = vec(light.position);
        const QVector3D direction = vec(light.direction).normalized();
        const float size = std::max((position - eye).length() * 0.14f, 1e-3f);
        const bool selected = light.id == selectedObject_;
        const QVector3D color(static_cast<float>(std::clamp(light.color[0], 0.0, 1.0)),
                              static_cast<float>(std::clamp(light.color[1], 0.0, 1.0)),
                              static_cast<float>(std::clamp(light.color[2], 0.0, 1.0)));
        const QVector3D ring = selected ? rgb(theme.selection) : rgb(theme.text);
        const QVector3D stroke = selected ? rgb(theme.selection) : color * 0.5f + QVector3D(0.5f, 0.5f, 0.5f);

        QVector3D side = QVector3D::crossProduct(direction, QVector3D(0, 0, 1));
        if (side.lengthSquared() < 1e-6f)
            side = QVector3D::crossProduct(direction, QVector3D(0, 1, 0));
        side.normalize();
        const QVector3D up = QVector3D::crossProduct(side, direction).normalized();

        const auto push = [](std::vector<float>& out, const QVector3D& p) {
            out.push_back(p.x());
            out.push_back(p.y());
            out.push_back(p.z());
        };

        Mark mark{mvp * QVector4D(position, 1.0f), color, ring, 11.0f, 0.0f};
        if (light.type == cad::LightType::Spot) {
            Body body;
            body.fill = QVector4D(color, selected ? 0.34f : 0.2f);
            body.stroke = QVector4D(stroke, 1.0f);
            const float radius = size * static_cast<float>(std::tan(qDegreesToRadians(std::min(light.spotAngle, 160.0)) * 0.5));
            const QVector3D center = position + direction * size;
            constexpr int kSegments = 32;
            QVector3D previous;
            for (int i = 0; i <= kSegments; ++i) {
                const float angle = static_cast<float>(i) * 2.0f * static_cast<float>(M_PI) / kSegments;
                const QVector3D point = center + (side * std::cos(angle) + up * std::sin(angle)) * radius;
                if (i > 0) {
                    push(body.triangles, position);
                    push(body.triangles, previous);
                    push(body.triangles, point);
                    push(body.lines, previous);
                    push(body.lines, point);
                }
                if (i < kSegments && i % 4 == 0) {
                    push(body.lines, position);
                    push(body.lines, point);
                }
                previous = point;
            }
            push(body.lines, position);
            push(body.lines, center);
            bodies.push_back(std::move(body));
            mark.radius = 9.0f;
        } else if (light.type == cad::LightType::Directional) {
            Body body;
            body.fill = QVector4D(color, selected ? 0.55f : 0.4f);
            body.stroke = QVector4D(stroke, 1.0f);
            const float length = size * 1.5f;
            const float head = size * 0.36f;
            const float headRadius = size * 0.13f;
            for (int k = 0; k < 3; ++k) {
                const float a = static_cast<float>(k) * 2.0944f;
                const QVector3D offset = (side * std::cos(a) + up * std::sin(a)) * size * 0.28f;
                const QVector3D start = position + offset;
                const QVector3D tip = start + direction * length;
                const QVector3D base = tip - direction * head;
                push(body.lines, start);
                push(body.lines, base);
                QVector3D previous;
                constexpr int kSides = 10;
                for (int i = 0; i <= kSides; ++i) {
                    const float t = static_cast<float>(i) * 2.0f * static_cast<float>(M_PI) / kSides;
                    const QVector3D point = base + (side * std::cos(t) + up * std::sin(t)) * headRadius;
                    if (i > 0) {
                        push(body.triangles, tip);
                        push(body.triangles, previous);
                        push(body.triangles, point);
                        push(body.lines, previous);
                        push(body.lines, point);
                    }
                    previous = point;
                }
            }
            bodies.push_back(std::move(body));
            mark.radius = 9.0f;
        } else {
            mark.radius = 26.0f;
            mark.rays = 1.0f;
        }
        marks.push_back(mark);
    }

    gl_.glEnable(GL_BLEND);
    gl_.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl_.glDepthMask(GL_FALSE);
    gl_.glEnable(GL_DEPTH_TEST);
    lineProgram_.bind();
    lineProgram_.setUniformValue("mvp", mvp);
    gizmoVao_->bind();
    gizmoBuffer_.bind();
    const auto draw = [&](const std::vector<float>& data, GLenum mode, const QVector4D& color) {
        if (data.empty())
            return;
        gizmoBuffer_.allocate(data.data(), static_cast<int>(data.size() * sizeof(float)));
        lineProgram_.setUniformValue("color", color);
        gl_.glDrawArrays(mode, 0, static_cast<GLsizei>(data.size() / 3));
    };
    for (const Body& body : bodies) {
        draw(body.triangles, GL_TRIANGLES, body.fill);
        draw(body.lines, GL_LINES, body.stroke);
    }
    gizmoBuffer_.release();
    gizmoVao_->release();
    lineProgram_.release();

    gl_.glDisable(GL_DEPTH_TEST);
    billboardProgram_.bind();
    billboardProgram_.setUniformValue("viewport", pixels);
    emptyVao_->bind();
    for (const Mark& mark : marks) {
        if (mark.clip.w() <= 1e-6f)
            continue;
        billboardProgram_.setUniformValue("center", QVector2D(mark.clip.x() / mark.clip.w(), mark.clip.y() / mark.clip.w()));
        billboardProgram_.setUniformValue("radius", mark.radius * dpr);
        billboardProgram_.setUniformValue("color", mark.color);
        billboardProgram_.setUniformValue("ring", mark.ring);
        billboardProgram_.setUniformValue("rays", mark.rays);
        gl_.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    emptyVao_->release();
    billboardProgram_.release();

    gl_.glEnable(GL_DEPTH_TEST);
    gl_.glDepthMask(GL_TRUE);
    gl_.glDisable(GL_BLEND);
}

void Viewport::paintOverlay(QPainter& painter) {
    drawSelections(painter);
    drawWeights(painter);
    drawAreaSelection(painter);
    drawBones(painter);
    if (options_.origin)
        drawOrigins(painter);
    if (gizmos_ && !viewingThroughCamera())
        drawStageGizmos(painter);
    if (viewingThroughCamera())
        drawCameraFrame(painter);
    if (options_.axisIndicator)
        drawAxisIndicator(painter);
    if (options_.cameraScale && !viewingThroughCamera())
        drawCameraScale(painter);
}

void Viewport::drawAxisIndicator(QPainter& painter) {
    const ui::Theme& theme = ui::Theme::current();
    const QMatrix4x4 view = currentView();
    const QPointF center(width() - 52.0, 52.0);
    const double radius = 32.0;

    struct Axis {
        QVector3D dir;
        QColor color;
        QString label;
        QPointF tip;
        float depth;
    };
    std::array<Axis, 3> axes{{{{1, 0, 0}, theme.axisX, QStringLiteral("X"), {}, 0},
                              {{0, 1, 0}, theme.axisY, QStringLiteral("Y"), {}, 0},
                              {{0, 0, 1}, theme.axisZ, QStringLiteral("Z"), {}, 0}}};
    for (Axis& axis : axes) {
        const QVector3D v = view.mapVector(axis.dir);
        axis.tip = center + QPointF(v.x(), -v.y()) * radius;
        axis.depth = v.z();
    }
    std::sort(axes.begin(), axes.end(), [](const Axis& a, const Axis& b) { return a.depth < b.depth; });

    QColor disc = theme.surface;
    disc.setAlpha(110);
    painter.setPen(Qt::NoPen);
    painter.setBrush(disc);
    painter.drawEllipse(center, radius + 14.0, radius + 14.0);

    QFont font = painter.font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 0.85);
    painter.setFont(font);
    for (const Axis& axis : axes) {
        painter.setPen(QPen(axis.color, 2.0, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(center, axis.tip);
        painter.setPen(Qt::NoPen);
        painter.setBrush(axis.color);
        painter.drawEllipse(axis.tip, 8.0, 8.0);
        painter.setPen(theme.viewportBackground);
        painter.drawText(QRectF(axis.tip.x() - 8, axis.tip.y() - 8, 16, 16), Qt::AlignCenter, axis.label);
    }
}

void Viewport::drawCameraScale(QPainter& painter) {
    const ui::Theme& theme = ui::Theme::current();
    const double worldHeight = 2.0 * camera_.distance() * std::tan(qDegreesToRadians(camera_.fovY()) * 0.5);
    const double pixelsPerUnit = height() / worldHeight;

    const double base = std::pow(10.0, std::floor(std::log10(120.0 / pixelsPerUnit)));
    double length = base;
    for (const double factor : {2.0, 5.0, 10.0})
        if (base * factor * pixelsPerUnit <= 140.0)
            length = base * factor;
    const double barPixels = length * pixelsPerUnit;

    const double x = 14.0;
    const double y = height() - 38.0;
    painter.setPen(QPen(theme.text, 2.0));
    painter.drawLine(QPointF(x, y), QPointF(x + barPixels, y));
    painter.drawLine(QPointF(x, y - 5), QPointF(x, y + 5));
    painter.drawLine(QPointF(x + barPixels, y - 5), QPointF(x + barPixels, y + 5));

    painter.setPen(theme.text);
    painter.drawText(QPointF(x, y - 9), QString::number(length, 'g', 6));
    painter.setPen(theme.textMuted);
    painter.drawText(QPointF(x, y + 20),
                     translate("viewport.distance", {QString::number(camera_.distance(), 'g', 5), QString::number(gridStepFor(camera_.distance()), 'g', 5)}));
}

int Viewport::stageObjectAt(const QPointF& pixel) const {
    std::vector<StagePoint> points;
    for (const cad::CameraPose& c : stage_.cameras)
        points.push_back({c.id, {c.world[12], c.world[13], c.world[14]}});
    for (const cad::LightPose& l : stage_.lights)
        points.push_back({l.id, l.position});
    return pickStageObject(points, currentProjection() * currentView(), QSizeF(size()), pixel);
}

QPolygonF Viewport::areaRegion() const {
    QPolygonF polygon;
    if (areaPoints_.empty())
        return polygon;
    if (areaTool_ == AreaTool::Box) {
        const QRectF box = QRectF(areaPoints_.front(), areaPoints_.back()).normalized();
        polygon << box.topLeft() << box.topRight() << box.bottomRight() << box.bottomLeft();
    } else {
        for (const QPointF& p : areaPoints_)
            polygon << p;
    }
    return polygon;
}

void Viewport::mousePressEvent(QMouseEvent* event) {
    lastPos_ = event->position();
    pressPos_ = lastPos_;
    dragged_ = false;
    selecting_ = false;
    dragObject_ = 0;
    if (event->button() == Qt::LeftButton && !viewingThroughCamera() && !(event->modifiers() & Qt::ShiftModifier)) {
        if (pickMode_ && areaTool_ != AreaTool::Click && !(event->modifiers() & Qt::AltModifier)) {
            selecting_ = true;
            areaPoints_.assign(1, lastPos_);
        } else if (gizmos_) {
            dragObject_ = stageObjectAt(lastPos_);
        }
    }
    event->accept();
}

void Viewport::mouseReleaseEvent(QMouseEvent* event) {
    const QPointF travel = event->position() - pressPos_;
    if (selecting_ && dragged_) {
        selecting_ = false;
        const QPolygonF region = areaRegion();
        areaPoints_.clear();
        update();
        emit areaSelected(region, event->modifiers() & Qt::ControlModifier);
        event->accept();
        return;
    }
    selecting_ = false;
    dragObject_ = 0;
    if (event->button() == Qt::LeftButton && !dragged_ && !(event->modifiers() & Qt::ShiftModifier) &&
        !viewingThroughCamera() && std::abs(travel.x()) + std::abs(travel.y()) < 4.0)
        emit clicked(event->position());
    event->accept();
}

void Viewport::setHighlightFocus(int block, int modifier) {
    if (focusBlock_ == block && focusModifier_ == modifier)
        return;
    focusBlock_ = block;
    focusModifier_ = modifier;
    update();
}

void Viewport::setPickMode(bool on) {
    pickMode_ = on;
    selecting_ = false;
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
    updateBars();
}

void Viewport::setWeightOverlay(int part, std::vector<float> weights, std::vector<int> selected) {
    weightPart_ = part;
    weightValues_ = std::move(weights);
    weightSelected_ = std::move(selected);
    update();
}

void Viewport::drawWeights(QPainter& painter) {
    if (weightPart_ < 0 || weightPart_ >= static_cast<int>(scene_.parts.size()) || viewingThroughCamera())
        return;
    const cad::Part& part = scene_.parts[static_cast<std::size_t>(weightPart_)];
    const std::vector<float>& p = part.mesh.positions;
    const std::size_t count = p.size() / 3;
    const QMatrix4x4 mvp = currentProjection() * currentView() * columnMajor(part.transform);
    const QSizeF extent(size());
    const auto project = [&](std::size_t v, QPointF& out) {
        const QVector4D clip = mvp * QVector4D(p[v * 3], p[v * 3 + 1], p[v * 3 + 2], 1.0f);
        if (clip.w() <= 1e-4f)
            return false;
        out = QPointF((clip.x() / clip.w() * 0.5 + 0.5) * extent.width(),
                      (1.0 - (clip.y() / clip.w() * 0.5 + 0.5)) * extent.height());
        return true;
    };
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (weightValues_.size() == count && count <= 30000) {
        painter.setPen(Qt::NoPen);
        for (std::size_t v = 0; v < count; ++v) {
            const float w = weightValues_[v];
            if (w < 0.0f)
                continue;
            QPointF at;
            if (!project(v, at))
                continue;
            painter.setBrush(QColor::fromHsvF(static_cast<double>((1.0f - std::clamp(w, 0.0f, 1.0f)) * 0.66f), 1.0, 1.0, 0.85));
            painter.drawEllipse(at, 3.0, 3.0);
        }
    }
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(ui::Theme::current().selection, 2.0));
    for (int v : weightSelected_) {
        QPointF at;
        if (v >= 0 && static_cast<std::size_t>(v) < count && project(static_cast<std::size_t>(v), at))
            painter.drawEllipse(at, 5.5, 5.5);
    }
    painter.restore();
}

void Viewport::drawAreaSelection(QPainter& painter) {
    if (!selecting_ || !dragged_ || areaPoints_.size() < 2)
        return;
    painter.save();
    const QColor color = ui::Theme::current().selection;
    QColor fill = color;
    fill.setAlphaF(0.18);
    painter.setBrush(fill);
    QPen pen(color, 1.5, Qt::DashLine);
    painter.setPen(pen);
    painter.drawPolygon(areaRegion());
    painter.restore();
}

void Viewport::mouseMoveEvent(QMouseEvent* event) {
    const QPointF delta = event->position() - lastPos_;
    lastPos_ = event->position();
    const QPointF travel = event->position() - pressPos_;
    const bool wasDragged = dragged_;
    if (std::abs(travel.x()) + std::abs(travel.y()) >= 4.0)
        dragged_ = true;

    const bool panning = (event->buttons() & (Qt::RightButton | Qt::MiddleButton)) ||
                         ((event->buttons() & Qt::LeftButton) && (event->modifiers() & Qt::ShiftModifier));

    if (viewingThroughCamera()) {
        if (panning)
            emit cameraViewNavigated(Navigation::Pan, delta.x(), delta.y());
        else if (event->buttons() & Qt::LeftButton)
            emit cameraViewNavigated(Navigation::Orbit, delta.x(), delta.y());
        return;
    }

    if (selecting_) {
        if (dragged_) {
            if (areaTool_ == AreaTool::Box) {
                areaPoints_.resize(1);
                areaPoints_.push_back(event->position());
            } else {
                const QPointF last = areaPoints_.back();
                if (std::hypot(event->position().x() - last.x(), event->position().y() - last.y()) >= 3.0)
                    areaPoints_.push_back(event->position());
            }
            update();
        }
        return;
    }

    if (dragObject_ != 0 && (event->buttons() & Qt::LeftButton)) {
        if (!dragged_)
            return;
        const QPointF step = wasDragged ? delta : travel;
        const QMatrix4x4 view = currentView();
        const cad::StagePose& pose = stage_;
        QVector3D position;
        bool found = false;
        for (const cad::CameraPose& c : pose.cameras)
            if (c.id == dragObject_) {
                position = QVector3D(static_cast<float>(c.world[12]), static_cast<float>(c.world[13]), static_cast<float>(c.world[14]));
                found = true;
            }
        for (const cad::LightPose& l : pose.lights)
            if (l.id == dragObject_) {
                position = QVector3D(static_cast<float>(l.position[0]), static_cast<float>(l.position[1]), static_cast<float>(l.position[2]));
                found = true;
            }
        if (!found)
            return;
        const float depth = (currentProjection() * view * QVector4D(position, 1.0f)).w();
        const float perPixel = 2.0f * depth * std::tan(qDegreesToRadians(camera_.fovY() * 0.5f)) / std::max(1, height());
        const QVector3D right(view(0, 0), view(0, 1), view(0, 2));
        const QVector3D up(view(1, 0), view(1, 1), view(1, 2));
        emit stageObjectDragged(dragObject_, (right * static_cast<float>(step.x()) - up * static_cast<float>(step.y())) * perPixel);
        return;
    }

    if (panning)
        camera_.pan(static_cast<float>(delta.x()), static_cast<float>(delta.y()),
                    static_cast<float>(height()));
    else if (event->buttons() & Qt::LeftButton)
        camera_.orbit(static_cast<float>(delta.x()), static_cast<float>(delta.y()));
    else
        return;

    emit cameraChanged();
    update();
}

void Viewport::wheelEvent(QWheelEvent* event) {
    if (viewingThroughCamera()) {
        emit cameraViewNavigated(Navigation::Zoom, static_cast<double>(event->angleDelta().y()) / 120.0, 0.0);
        event->accept();
        return;
    }
    camera_.zoom(static_cast<float>(event->angleDelta().y()) / 120.0f);
    emit cameraChanged();
    update();
    event->accept();
}

void Viewport::mouseDoubleClickEvent(QMouseEvent* event) {
    if (!viewingThroughCamera())
        frameScene();
    event->accept();
}

}  // namespace app
