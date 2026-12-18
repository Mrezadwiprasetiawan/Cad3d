#include <app/Picking.h>

#include <cad/geometry_api.h>
#include <cad/blocks.h>
#include <cad/mesh_ops.h>
#include <cad/selection.h>

#include <QMatrix4x4>

#include <algorithm>
#include <cstdio>

namespace {

int failures = 0;

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                              \
        }                                                                            \
    } while (0)

QMatrix4x4 viewFrom(const QVector3D& eye) {
    QMatrix4x4 view;
    view.lookAt(eye, QVector3D(0, 0, 0), QVector3D(0, 0, 1));
    QMatrix4x4 projection;
    projection.perspective(45.0f, 1.0f, 0.1f, 1000.0f);
    return projection * view;
}

QPointF screenOf(const QMatrix4x4& viewProjection, const QVector3D& world, const QSizeF& size) {
    const QVector3D ndc = viewProjection.map(world);
    return QPointF((ndc.x() * 0.5 + 0.5) * size.width(), (1.0 - (ndc.y() * 0.5 + 0.5)) * size.height());
}

}  // namespace

int main() {
    cad::Document doc;
    doc.blocks.push_back(cad::makeBlock("cube"));
    cad::Mesh mesh = cad::build(doc).scene.parts[0].mesh;
    cad::ensureFaces(mesh);

    const QSizeF size(400, 400);
    const QMatrix4x4 model;
    const QMatrix4x4 vp = viewFrom(QVector3D(30, 0, 0));

    const int face = app::pickElement(mesh, cad::SelectionKind::Face, model, vp, size, QPointF(200, 200));
    CHECK(face >= 0);
    cad::ElementInfo info = cad::describeElementData(mesh, cad::SelectionKind::Face, face);
    CHECK(info.valid && info.normal[0] > 0.9);

    CHECK(app::pickElement(mesh, cad::SelectionKind::Face, model, vp, size, QPointF(2, 2)) == -1);

    const QVector3D corner(5, 5, 5);
    const QPointF cornerPixel = screenOf(vp, corner, size);
    const int vertex = app::pickElement(mesh, cad::SelectionKind::Vertex, model, vp, size, cornerPixel + QPointF(2, 1));
    CHECK(vertex >= 0);
    info = cad::describeElementData(mesh, cad::SelectionKind::Vertex, vertex);
    CHECK(info.valid && info.center[0] == 5 && info.center[1] == 5 && info.center[2] == 5);
    CHECK(app::pickElement(mesh, cad::SelectionKind::Vertex, model, vp, size, QPointF(200, 200)) == -1);

    const QPointF middle = screenOf(vp, QVector3D(5, 5, 0), size);
    const int edge = app::pickElement(mesh, cad::SelectionKind::Edge, model, vp, size, middle + QPointF(1, 0));
    CHECK(edge >= 0);
    info = cad::describeElementData(mesh, cad::SelectionKind::Edge, edge);
    CHECK(info.valid && info.center[0] == 5 && info.center[1] == 5 && info.center[2] == 0);

    QMatrix4x4 moved;
    moved.translate(0, 0, 3);
    const int movedFace = app::pickElement(mesh, cad::SelectionKind::Face, moved, vp, size,
                                           screenOf(vp, QVector3D(5, 0, 3), size));
    CHECK(movedFace == face);

    {
        std::vector<cad::PoseBone> bones(2);
        bones[0].head = {0, 0, 0};
        bones[0].tail = {0, 0, 10};
        bones[1].head = {0, 5, 0};
        bones[1].tail = {0, 5, 10};
        const QPointF a = screenOf(vp, QVector3D(0, 0, 5), size);
        const QPointF b = screenOf(vp, QVector3D(0, 5, 5), size);
        CHECK(app::pickBone(bones, vp, size, a) == 0);
        CHECK(app::pickBone(bones, vp, size, b) == 1);
        CHECK(app::pickBone(bones, vp, size, QPointF(5, 5)) == -1);
        CHECK(app::pickBone({}, vp, size, a) == -1);
    }

    {
        cad::Scene scene;
        cad::Part part;
        part.mesh = mesh;
        scene.parts.push_back(part);
        const app::DepthMap depth(scene, vp, size);
        const QPolygonF everything(QRectF(0, 0, 400, 400));
        const auto count = [&](cad::SelectionKind kind, const QPolygonF& region, bool occlude) {
            return app::pickElementsInRegion(mesh, kind, model, vp, size, region, occlude ? &depth : nullptr);
        };
        CHECK(count(cad::SelectionKind::Vertex, everything, false).size() == 8);
        CHECK(count(cad::SelectionKind::Vertex, everything, true).size() == 4);
        CHECK(count(cad::SelectionKind::Face, everything, false).size() == mesh.faceSizes.size());
        const auto faces = count(cad::SelectionKind::Face, everything, true);
        CHECK(!faces.empty() && faces.size() < mesh.faceSizes.size());
        CHECK(std::find(faces.begin(), faces.end(), face) != faces.end());
        CHECK(!count(cad::SelectionKind::Edge, everything, true).empty());
        CHECK(count(cad::SelectionKind::Edge, everything, false).size() > count(cad::SelectionKind::Edge, everything, true).size());

        QPolygonF corner;
        const QPointF c = screenOf(vp, QVector3D(5, 5, 5), size);
        corner << c + QPointF(-6, -6) << c + QPointF(6, -6) << c + QPointF(6, 6) << c + QPointF(-6, 6);
        CHECK(count(cad::SelectionKind::Vertex, corner, true).size() == 1);
        CHECK(count(cad::SelectionKind::Vertex, QPolygonF(QRectF(0, 0, 5, 5)), false).empty());
        CHECK(count(cad::SelectionKind::Vertex, QPolygonF(), false).empty());
    }

    return failures == 0 ? 0 : 1;
}
