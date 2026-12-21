cmake_minimum_required(VERSION 3.21)
project(onyzos-installer-qml LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Widgets)
qt_standard_project_setup(REQUIRES 6.5)
include(GNUInstallDirs)

# The installer pages are loaded by Calamares, one QML engine per page. This
# module is what they share (see installer.h).
qt_add_qml_module(onyzosinstaller
    URI OnyzOS.Installer
    VERSION 1.0
    PLUGIN_TARGET onyzosinstaller
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/OnyzOS/Installer
    SOURCES
        installer.h installer.cpp
)

# Widgets for the licence's save dialog: Calamares is a widgets application,
# so its file dialog is already loaded.
target_link_libraries(onyzosinstaller PRIVATE Qt6::Gui Qt6::Widgets)

set(ONYZOS_QML_DIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml/OnyzOS/Installer")
install(TARGETS onyzosinstaller LIBRARY DESTINATION ${ONYZOS_QML_DIR})
install(FILES ${CMAKE_BINARY_DIR}/OnyzOS/Installer/qmldir DESTINATION ${ONYZOS_QML_DIR})
