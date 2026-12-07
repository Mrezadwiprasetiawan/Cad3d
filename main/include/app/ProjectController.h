#pragma once

#include <QObject>
#include <QString>

namespace app {

class GeometryView;

class ProjectController : public QObject {
    Q_OBJECT

public:
    explicit ProjectController(GeometryView* view, QObject* parent = nullptr);

    const QString& path() const { return path_; }
    bool hasPath() const { return !path_.isEmpty(); }
    bool isDirty() const { return dirty_; }
    QString displayName() const;

    void newProject();
    bool open(const QString& path, QString* error);
    bool save(QString* error);
    bool saveAs(const QString& path, QString* error);
    bool importObj(const QString& path, QString* error, int* count = nullptr);
    bool exportObj(const QString& path, QString* error);

signals:
    void stateChanged();

private:
    void setState(const QString& path, bool dirty);

    GeometryView* view_;
    QString path_;
    bool dirty_ = false;
};

}  // namespace app
