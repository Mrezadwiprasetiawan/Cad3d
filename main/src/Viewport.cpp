#include <app/Viewport.h>

#include <app/Language.h>

#include <ui/Theme.h>

#include <QMouseEvent>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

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
out vec4 fragColor;
void main() {
    vec3 n = normalize(cross(dFdx(viewPosition), dFdy(viewPosition)));
    float key = max(dot(n, normalize(vec3(-0.35, 0.55, 0.75))), 0.0);
    float fill = max(dot(n, normalize(vec3(0.6, -0.2, 0.5))), 0.0);
    float light = min(0.30 + 0.60 * key + 0.25 * fill, 1.0);
    fragColor = vec4(color.rgb * light, alpha);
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

}  // namespace

struct Viewport::GpuPart {
    std::unique_ptr<QOpenGLVertexArrayObject> vao;
    QOpenGLBuffer vertices{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer indices{QOpenGLBuffer::IndexBuffer};
    GLsizei indexCount = 0;
    QMatrix4x4 model;
    QVector4D color;

    void destroy() {
        if (vao)
            vao->destroy();
        if (vertices.isCreated())
            vertices.destroy();
        if (indices.isCreated())
            indices.destroy();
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
}

void Viewport::frameScene() {
    if (!hasBounds_)
        return;
    camera_.frame(boundsMin_, boundsMax_, aspect());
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
    ok = gridProgram_.addShaderFromSourceCode(QOpenGLShader::Vertex, kGridVertex) && ok;
    ok = gridProgram_.addShaderFromSourceCode(QOpenGLShader::Fragment, kGridFragment) && ok;
    ok = gridProgram_.link() && ok;
    if (!ok) {
        qWarning("Viewport: shader gagal: %s %s %s", qPrintable(meshProgram_.log()),
                 qPrintable(lineProgram_.log()), qPrintable(gridProgram_.log()));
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

        gpu->indexCount = static_cast<GLsizei>(mesh.indices.size());
        gpu->model = columnMajor(part.transform);
        gpu->color = QVector4D(part.color.r, part.color.g, part.color.b, part.color.a);
        parts_.push_back(std::move(gpu));
    }
}

void Viewport::drawGrid(const QMatrix4x4& view, const QMatrix4x4& projection) {
    const ui::Theme& theme = ui::Theme::current();
    const float distance = camera_.distance();
    const float exponent = std::log10(distance / 5.0f);
    const float base = std::pow(10.0f, std::floor(exponent));
    const float blend = exponent - std::floor(exponent);
    const QMatrix4x4 viewProj = projection * view;

    gridProgram_.bind();
    gridProgram_.setUniformValue("invViewProj", viewProj.inverted());
    gridProgram_.setUniformValue("viewProj", viewProj);
    gridProgram_.setUniformValue("eye", camera_.eye());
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

    const QMatrix4x4 view = camera_.view();
    const QMatrix4x4 projection = camera_.projection(aspect());
    viewProjection_ = projection * view;

    meshProgram_.bind();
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

    drawGrid(view, projection);

    overlay_->update();
}

void Viewport::setOptions(const ViewportOptions& options) {
    if (options == options_)
        return;
    options_ = options;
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

void Viewport::paintOverlay(QPainter& painter) {
    drawSelections(painter);
    if (options_.axisIndicator)
        drawAxisIndicator(painter);
    if (options_.cameraScale)
        drawCameraScale(painter);
}

void Viewport::drawAxisIndicator(QPainter& painter) {
    const ui::Theme& theme = ui::Theme::current();
    const QMatrix4x4 view = camera_.view();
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

void Viewport::mousePressEvent(QMouseEvent* event) {
    lastPos_ = event->position();
    pressPos_ = lastPos_;
    dragged_ = false;
    event->accept();
}

void Viewport::mouseReleaseEvent(QMouseEvent* event) {
    const QPointF travel = event->position() - pressPos_;
    if (event->button() == Qt::LeftButton && !dragged_ && !(event->modifiers() & Qt::ShiftModifier) &&
        std::abs(travel.x()) + std::abs(travel.y()) < 4.0)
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
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
}

void Viewport::mouseMoveEvent(QMouseEvent* event) {
    const QPointF delta = event->position() - lastPos_;
    lastPos_ = event->position();
    const QPointF travel = event->position() - pressPos_;
    if (std::abs(travel.x()) + std::abs(travel.y()) >= 4.0)
        dragged_ = true;

    const bool panning = (event->buttons() & (Qt::RightButton | Qt::MiddleButton)) ||
                         ((event->buttons() & Qt::LeftButton) && (event->modifiers() & Qt::ShiftModifier));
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
    camera_.zoom(static_cast<float>(event->angleDelta().y()) / 120.0f);
    emit cameraChanged();
    update();
    event->accept();
}

void Viewport::mouseDoubleClickEvent(QMouseEvent* event) {
    frameScene();
    event->accept();
}

}  // namespace app
