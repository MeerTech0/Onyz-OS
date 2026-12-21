cmake_minimum_required(VERSION 3.25)
project(onyzos-installs VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus)
find_package(PackageKitQt6 REQUIRED)
find_package(AppStreamQt REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(onyzos-installs
    src/main.cpp
    src/service.cpp src/service.h
    src/relay.cpp src/relay.h
    src/aptwatch.cpp src/aptwatch.h
    src/pkwatch.cpp src/pkwatch.h
    src/appinfo.cpp src/appinfo.h
    src/procinfo.cpp src/procinfo.h
    src/text.cpp src/text.h
    src/types.cpp src/types.h)
target_link_libraries(onyzos-installs PRIVATE Qt6::Core Qt6::DBus PK::packagekitqt6 AppStreamQt)

qt_add_executable(onyzos-installs-report src/report.cpp src/types.cpp src/types.h)
target_link_libraries(onyzos-installs-report PRIVATE Qt6::Core Qt6::DBus)

set(LIBEXEC ${CMAKE_INSTALL_PREFIX}/libexec/onyzos)
install(TARGETS onyzos-installs RUNTIME DESTINATION ${LIBEXEC})
install(TARGETS onyzos-installs-report RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS data/installs-apt-hook DESTINATION ${LIBEXEC})
install(FILES data/apt.conf data/dpkg.cfg DESTINATION ${CMAKE_INSTALL_DATADIR}/onyzos-installs)
install(FILES data/onyzos-installs.service data/onyzos-installs-download.path
        DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/system)
install(FILES data/packagekit-onyzos-installs.conf
        DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/system/packagekit.service.d RENAME onyzos-installs.conf)
install(FILES data/org.onyzos.Installs.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system-services)
install(FILES data/org.onyzos.Installs.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d)

# Translations: i18n/<package>_<lang>.ts, compiled to .qm and loaded by the
# service for the PC's language.
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
file(GLOB TS_FILES ${CMAKE_CURRENT_SOURCE_DIR}/i18n/*.ts)
set(QM_FILES)
foreach(ts ${TS_FILES})
    get_filename_component(name ${ts} NAME_WE)
    set(qm ${CMAKE_CURRENT_BINARY_DIR}/i18n/${name}.qm)
    add_custom_command(OUTPUT ${qm}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/i18n
        COMMAND Qt6::lrelease -silent ${ts} -qm ${qm}
        DEPENDS ${ts} VERBATIM)
    list(APPEND QM_FILES ${qm})
endforeach()
add_custom_target(translations ALL DEPENDS ${QM_FILES})
install(FILES ${QM_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/onyzos/translations)
