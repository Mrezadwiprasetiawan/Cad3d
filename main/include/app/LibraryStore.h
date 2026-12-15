#pragma once

#include <QString>

#include <cad/geometry_api.h>

#include <vector>

namespace app {

// Pustaka mesh milik pengguna (bukan milik proyek): satu berkas di folder data aplikasi.
class LibraryStore {
public:
    static QString path();
    // Path kosong = kembali ke lokasi bawaan (QStandardPaths::AppDataLocation).
    static void setPath(const QString& path);

    // Berkas belum ada = pustaka kosong dan berhasil. Berkas rusak dipindah ke "<path>.rusak" supaya tidak tertimpa.
    static bool load(std::vector<cad::LibraryMesh>& library, QString* error);
    static bool save(const std::vector<cad::LibraryMesh>& library, QString* error);
};

}  // namespace app
