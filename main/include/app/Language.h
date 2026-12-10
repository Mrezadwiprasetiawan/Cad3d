#pragma once

#include <lang/registry.h>
#include <lang/translator.h>

#include <QObject>
#include <QString>

#include <initializer_list>
#include <memory>

namespace app {

class Language : public QObject {
    Q_OBJECT

public:
    struct Prepared {
        lang::Registry registry;
        std::shared_ptr<const lang::Catalog> primary;
        std::shared_ptr<const lang::Catalog> fallback;
        QString id;
        QString error;
    };

    static Language& instance();
    static QString baseId();
    static QString directory();
    static QString savedId();
    static Prepared prepare(const QString& directory, const QString& wantedId);

    void install(Prepared prepared);
    void select(const QString& id);

    const lang::Registry& registry() const { return registry_; }
    const lang::Translator& translator() const { return translator_; }
    QString currentId() const { return currentId_; }
    QString error() const { return error_; }
    bool isLoading() const { return loading_; }

signals:
    void changed();
    void loadingChanged(bool loading);

private:
    Language() = default;

    lang::Registry registry_;
    lang::Translator translator_;
    QString currentId_;
    QString error_;
    bool loading_ = false;
    int generation_ = 0;
};

QString translate(const char* key);
QString translateOr(const QString& key, const QString& fallback);
QString translate(const char* key, std::initializer_list<QString> arguments);

}  // namespace app
