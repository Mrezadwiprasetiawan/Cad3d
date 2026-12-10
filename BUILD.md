# Cara build CAD3D

Kebutuhan umum: CMake 3.21+, kompilator C++20 (GCC 11+, Clang 14+, MSVC 2022), Qt 6.4+ (Widgets, OpenGL, OpenGLWidgets), Ninja (disarankan).

Ada dua mode build. Debug adalah bawaan (untuk development). Release memakai `-O3 -funroll-loops -DNDEBUG` dan LTO bila didukung kompilator.

## Preset per platform

`CMakePresets.json` menyediakan konfigurasi siap pakai untuk tiap platform (generator, kompilator, mode build). Preset hanya muncul di platform yang cocok. Beri tahu lokasi Qt lewat variabel lingkungan `QT_ROOT` bila Qt tidak di jalur sistem (mis. `C:\Qt\6.x.x\msvc2019_64`, `~/Qt/6.x.x/gcc_64`, `$(brew --prefix qt)`).

| Platform | Configure | Build | Tes |
|---|---|---|---|
| Linux | `cmake --preset linux-debug` / `linux-release` | `cmake --build --preset linux-release` | `ctest --preset linux-release` |
| Windows MSVC | `cmake --preset windows-msvc` | `cmake --build --preset windows-msvc-release` | `ctest --preset windows-msvc-release` |
| Windows MinGW | `cmake --preset windows-mingw-release` | `cmake --build --preset windows-mingw-release` | `ctest --preset windows-mingw-release` |
| macOS | `cmake --preset macos-release` | `cmake --build --preset macos-release` | `ctest --preset macos-release` |

Daftar: `cmake --list-presets`. Hasil build ada di `build/<nama-preset>`. Paket: `cd build/<nama-preset> && cpack` (untuk MSVC: `cpack -C Release`). Perintah manual per platform ada di bawah.

## Linux

Debian/Ubuntu:

```
sudo apt install build-essential cmake ninja-build qt6-base-dev libgl1-mesa-dev
```

Fedora: `sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel mesa-libGL-devel`
Arch: `sudo pacman -S base-devel cmake ninja qt6-base`

Build dan uji:

```
cmake -S . -B build -G Ninja                              # Debug
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
build/main/cad3d
```

Release dan paket (TGZ dan DEB):

```
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-rel
cd build-rel && cpack
sudo apt install ./cad3d_*.deb                            # memasang paket DEB
```

Pasang tanpa paket: `cmake --install build-rel --prefix ~/.local`.

## Windows

Pasang Visual Studio 2022 (beban kerja "Desktop development with C++"), CMake, Ninja, dan Qt 6 (installer resmi, komponen MSVC 2019/2022 64-bit). Buka "x64 Native Tools Command Prompt for VS 2022", lalu:

```
set CMAKE_PREFIX_PATH=C:\Qt\6.x.x\msvc2019_64
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
cd build && cpack
```

Hasilnya ZIP (dan installer NSIS bila `makensis` ada di PATH) berisi `cad3d.exe`, folder `lang`, serta DLL dan plugin Qt yang disalin `windeployqt`. Untuk menjalankan langsung dari folder build, tambahkan `C:\Qt\6.x.x\msvc2019_64\bin` ke PATH.

MinGW: sama, dengan `CMAKE_PREFIX_PATH` ke `mingw_64`, dan `-G Ninja` dari prompt yang memuat g++ MinGW milik Qt.

Catatan: tes memakai `QT_QPA_PLATFORM=offscreen`; di Windows jalankan `set QT_QPA_PLATFORM=offscreen` sebelum `ctest --test-dir build --output-on-failure`. Jalur Windows belum diuji di mesin nyata.

## macOS

```
xcode-select --install
brew install cmake ninja qt
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build-rel
cd build-rel && cpack
```

Hasilnya bundle `Cad3D.app` (Qt disertakan oleh `macdeployqt`) dalam berkas DMG. Untuk uji: `QT_QPA_PLATFORM=offscreen ctest --test-dir build-rel --output-on-failure`. Jalur macOS belum diuji di mesin nyata, dan bundle belum ditandatangani/notarisasi.

## Opsi berguna

| Opsi | Fungsi |
|---|---|
| `-DCMAKE_BUILD_TYPE=Debug\|Release` | Mode build (bawaan Debug) |
| `-DCMAKE_PREFIX_PATH=<folder Qt>` | Lokasi Qt bila tidak di jalur sistem |
| `-DCPACK_GENERATOR=TGZ` | Batasi jenis paket (atau `cpack -G <nama>`) |
| `--prefix <folder>` pada `cmake --install` | Lokasi pemasangan |

## Folder bahasa

Aplikasi mencari data bahasa di `lang` di samping executable, lalu `../share/cad3d/lang`, lalu `../Resources/lang`. Variabel lingkungan `CAD3D_LANG_DIR` menimpa semuanya.
