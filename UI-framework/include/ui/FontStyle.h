#pragma once

class QWidget;

namespace ui {

// Gaya font turunan dari font aplikasi: skala ukuran, tebal, miring, jarak huruf (persen).
struct FontStyle {
    double scale = 1.0;
    bool bold = false;
    bool italic = false;
    int letterSpacing = 100;
};

// Memasang font turunan pada widget dan mengingat gayanya supaya ikut berubah saat font aplikasi diganti.
void applyFontStyle(QWidget* widget, const FontStyle& style);

// Menghitung ulang font semua widget yang memakai applyFontStyle dari font aplikasi saat ini.
// Dipanggil setelah QApplication::setFont.
void refreshFontStyles();

}  // namespace ui
