# Instalasi dan pemaketan lintas platform (CPack).
#
# Tata letak hasil instal:
#   Linux    bin/cad3d, share/cad3d/lang/*.lang, share/applications/cad3d.desktop
#   Windows  cad3d.exe, lang/*.lang, DLL Qt dan plugin (windeployqt)
#   macOS    Cad3D.app (Contents/MacOS, Contents/Resources/lang, kerangka Qt lewat macdeployqt)
#
# Paket: Linux TGZ + DEB, Windows ZIP (+ NSIS bila ada), macOS DragNDrop.
# Ganti dengan -DCPACK_GENERATOR="TGZ" atau cpack -G <generator>.

include_guard(GLOBAL)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core)
include(GNUInstallDirs)

if(APPLE)
    set_target_properties(cad3d PROPERTIES
        MACOSX_BUNDLE ON
        OUTPUT_NAME Cad3D
        MACOSX_BUNDLE_BUNDLE_NAME "CAD3D"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.cad3d.Cad3D"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
    set(cad_bin_dir ".")
    set(cad_lang_dir "Cad3D.app/Contents/Resources/lang")
    set(cad_runtime_destination ".")
elseif(WIN32)
    set_target_properties(cad3d PROPERTIES WIN32_EXECUTABLE ON)
    set(cad_bin_dir ".")
    set(cad_lang_dir "lang")
    set(cad_runtime_destination ".")
else()
    set(cad_bin_dir "${CMAKE_INSTALL_BINDIR}")
    set(cad_lang_dir "${CMAKE_INSTALL_DATADIR}/cad3d/lang")
    set(cad_runtime_destination "${CMAKE_INSTALL_BINDIR}")
endif()

if(APPLE)
    install(TARGETS cad3d BUNDLE DESTINATION .)
else()
    install(TARGETS cad3d RUNTIME DESTINATION "${cad_runtime_destination}")
endif()

install(DIRECTORY "${LANGUAGE_DATA_DIR}/" DESTINATION "${cad_lang_dir}" FILES_MATCHING PATTERN "*.lang")

if(UNIX AND NOT APPLE)
    set(cad_desktop_file "${CMAKE_CURRENT_BINARY_DIR}/cad3d.desktop")
    file(WRITE "${cad_desktop_file}"
"[Desktop Entry]
Type=Application
Name=CAD3D
Comment=Pemodel 3D berbasis kode dan angka
Exec=cad3d
Terminal=false
Categories=Graphics;3DGraphics;Qt;
")
    install(FILES "${cad_desktop_file}" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
endif()

# Menyertakan Qt: hanya di Windows dan macOS. Di Linux paket bergantung pada Qt sistem.
if(WIN32 OR APPLE)
    qt_generate_deploy_app_script(
        TARGET cad3d
        OUTPUT_SCRIPT cad_deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR)
    install(SCRIPT "${cad_deploy_script}")
endif()

set(CPACK_PACKAGE_NAME "cad3d")
set(CPACK_PACKAGE_VENDOR "CAD3D")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Pemodel 3D berbasis kode dan angka dengan pratinjau langsung")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "CAD3D")
set(CPACK_PACKAGE_EXECUTABLES "cad3d" "CAD3D")
set(CPACK_PACKAGE_FILE_NAME "cad3d-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_STRIP_FILES ON)

if(NOT CPACK_GENERATOR)
    if(WIN32)
        set(CPACK_GENERATOR ZIP)
        find_program(cad_makensis makensis)
        if(cad_makensis)
            list(APPEND CPACK_GENERATOR NSIS)
        endif()
    elseif(APPLE)
        set(CPACK_GENERATOR DragNDrop)
    else()
        set(CPACK_GENERATOR TGZ)
        find_program(cad_dpkg dpkg-shlibdeps)
        if(cad_dpkg)
            list(APPEND CPACK_GENERATOR DEB)
        endif()
    endif()
endif()

set(CPACK_DEBIAN_PACKAGE_SECTION "graphics")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "CAD3D")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)

include(CPack)
