#pragma once

#include <QObject>

namespace app {

// Panjang riwayat undo/redo: tersimpan di QSettings dan berlaku langsung. 0 = riwayat dimatikan.
class HistorySettings : public QObject {
    Q_OBJECT

public:
    static constexpr int kMaxLength = 1000;
    static constexpr int kDefaultLength = 100;

    static HistorySettings& instance();

    int length() const { return length_; }
    void setLength(int length);

signals:
    void changed();

private:
    HistorySettings();

    int length_ = kDefaultLength;
};

}  // namespace app
