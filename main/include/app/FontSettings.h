#pragma once

#include <QFont>
#include <QHash>
#include <QObject>
#include <QString>

namespace app {

// Font aplikasi: berkas font kustom dan ukuran kustom, tersimpan di QSettings dan berlaku langsung.
class FontSettings : public QObject {
    Q_OBJECT

public:
    static constexpr double kMinSize = 6.0;
    static constexpr double kMaxSize = 48.0;

    static FontSettings& instance();

    // Mencatat font bawaan aplikasi dan memasang pengaturan tersimpan. Dipanggil sekali setelah QApplication dibuat.
    void initialize();

    const QString& path() const { return path_; }
    // 0 bila memakai ukuran bawaan.
    double customSize() const { return size_; }
    double defaultSize() const { return defaultFont_.pointSizeF(); }
    double effectiveSize() const { return size_ > 0.0 ? size_ : defaultSize(); }
    QString family() const { return family_; }
    // true bila berkas font tersimpan tidak bisa dimuat (font bawaan dipakai).
    bool loadFailed() const { return loadFailed_; }

    // Mengembalikan false (dan tidak mengubah apa pun) bila berkas tidak bisa dimuat. Path kosong = font bawaan.
    bool setPath(const QString& path);
    // 0 = ukuran bawaan; selain itu dibatasi ke [kMinSize, kMaxSize].
    void setSize(double pointSize);
    void reset();

signals:
    void changed();

private:
    FontSettings() = default;
    bool loadFamily(const QString& path, QString& family);
    void apply();
    void save() const;

    QFont defaultFont_;
    QString path_;
    double size_ = 0.0;
    QString family_;
    bool loadFailed_ = false;
    QHash<QString, QString> families_;
    bool initialized_ = false;
};

}  // namespace app
