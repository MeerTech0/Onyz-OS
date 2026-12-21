cmake_minimum_required(VERSION 3.25)
project(onyzos-office VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets DBus Qml Quick QuickControls2)
qt_standard_project_setup(REQUIRES 6.8)

# The start screen: onyzos-office, run as onyzos-write, onyzos-tables or
# onyzos-slides
# (src/main.cpp), which hands any file straight to LibreOffice.
set(OFFICE_DATA ${CMAKE_INSTALL_FULL_DATADIR}/onyzos-office)
qt_add_executable(onyzos-office src/main.cpp)
target_compile_definitions(onyzos-office PRIVATE
    ONYZOS_OFFICE_VERSION="${PROJECT_VERSION}"
    ONYZOS_OFFICE_DATA="${OFFICE_DATA}"
    QT_NO_KEYWORDS)

file(GLOB QML_SOURCES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
foreach(file ${QML_SOURCES})
    get_filename_component(name ${file} NAME)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()

qt_add_qml_module(onyzos-office
    URI OnyzOS.Office
    QML_FILES ${QML_SOURCES}
    RESOURCES data/org.onyzos.write.svg data/org.onyzos.tables.svg data/org.onyzos.slides.svg
    SOURCES src/office.cpp src/office.h
)
target_include_directories(onyzos-office PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(onyzos-office PRIVATE Qt6::Widgets Qt6::Gui Qt6::DBus Qt6::Qml Qt6::Quick Qt6::QuickControls2)

install(TARGETS onyzos-office RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
foreach(link onyzos-write onyzos-tables onyzos-slides)
    install(CODE "execute_process(COMMAND ${CMAKE_COMMAND} -E create_symlink onyzos-office \$ENV{DESTDIR}${CMAKE_INSTALL_FULL_BINDIR}/${link})")
endforeach()
install(FILES data/org.onyzos.write.svg data/org.onyzos.tables.svg data/org.onyzos.slides.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# Templates with their card pictures, and the blank document each app
# starts from (templates/make-templates.py makes them all).
install(DIRECTORY templates/write templates/tables templates/slides templates/default
    DESTINATION ${OFFICE_DATA}/templates
    FILES_MATCHING PATTERN "*.ott" PATTERN "*.ots" PATTERN "*.otp" PATTERN "*.png")

set(LO ${CMAKE_INSTALL_PREFIX}/lib/libreoffice)

# The bundled configuration layer: LibreOffice reads every .xcd in
# share/registry, ordered by each file's dependencies.
# onyzos.xcd names only LibreOffice's core. What needs Writer, Calc or Impress
# is in a file of its own, which debian/rules puts in that app's package:
# LibreOffice does not start if a layer names a part that is not installed.
install(FILES lo/registry/onyzos.xcd lo/registry/onyzos-write.xcd lo/registry/onyzos-tables.xcd lo/registry/onyzos-slides.xcd
    DESTINATION ${LO}/share/registry)
# The Onyz OS ribbons sit beside LibreOffice's own under new names, so
# LibreOffice updates never overwrite them.
install(FILES lo/ui/swriter/notebookbar_onyzos.ui DESTINATION ${LO}/share/config/soffice.cfg/modules/swriter/ui)
install(FILES lo/ui/scalc/notebookbar_onyzos.ui DESTINATION ${LO}/share/config/soffice.cfg/modules/scalc/ui)
install(FILES lo/ui/simpress/notebookbar_onyzos.ui DESTINATION ${LO}/share/config/soffice.cfg/modules/simpress/ui)
# The File button's menu, which the ribbon names in its onyzos-file-menu
# property, and the trimmed right-click menus. Those keep LibreOffice's
# names, as LibreOffice asks for each by name, so the package diverts
# LibreOffice's copies (debian/preinst, debian/postrm).
set(WRITER_MENUS onyzosfile text table graphic draw)
set(TABLES_MENUS onyzosfile cell graphic draw)
set(SLIDES_MENUS onyzosfile drawtext table graphic draw)
foreach(app swriter:WRITER_MENUS scalc:TABLES_MENUS simpress:SLIDES_MENUS)
    string(REPLACE ":" ";" pair ${app})
    list(GET pair 0 module)
    list(GET pair 1 menus)
    foreach(menu ${${menus}})
        install(FILES lo/popupmenu/${module}/${menu}.xml
            DESTINATION ${LO}/share/config/soffice.cfg/modules/${module}/popupmenu)
    endforeach()
endforeach()
# The Print dialog laid out as on the WritePrint board. LibreOffice reads it
# only from this path, which libreoffice-uiconfig-common owns, so the
# package diverts LibreOffice's copy (debian/preinst, debian/postrm).
install(FILES lo/ui/vcl/printdialog.ui DESTINATION ${LO}/share/config/soffice.cfg/vcl/ui)

# The Onyz OS icon themes, built from the line icons in lo/icons. LibreOffice
# finds icon themes as images_*.zip in share/config; onyzos.xcd selects one.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB ICON_SOURCES CONFIGURE_DEPENDS lo/icons/svg/*.svg lo/icons/lucide/*.svg)
set(ICON_THEMES
    ${CMAKE_CURRENT_BINARY_DIR}/icons/images_onyzos_svg.zip
    ${CMAKE_CURRENT_BINARY_DIR}/icons/images_onyzos_dark_svg.zip)
add_custom_command(OUTPUT ${ICON_THEMES}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen-icons.py ${CMAKE_CURRENT_BINARY_DIR}/icons
    DEPENDS tools/gen-icons.py lo/icons/icons.txt ${ICON_SOURCES}
    VERBATIM)
add_custom_target(icon-themes ALL DEPENDS ${ICON_THEMES})
install(FILES ${ICON_THEMES} DESTINATION ${LO}/share/config)

# Unpacked bundled extensions in share/extensions are registered at start.
# This one carries the Basic library that sets the window titles, and in
# registry/ the commands' short UK names for the ribbons: LibreOffice reads
# an extension's settings after its language packs, whose own names would
# otherwise win. tools/gen-ribbons.py --label-files regenerates them.
install(DIRECTORY lo/extension/onyzos-office DESTINATION ${LO}/share/extensions)

# Launchers under LibreOffice's own ids, so its windows, recent files and
# file types all find Write, Tables and Slides. onyzos-app-names copies them into
# /usr/share/onyzos/applications, ahead of the stock ones.
install(FILES launchers/libreoffice-writer.desktop launchers/libreoffice-calc.desktop launchers/libreoffice-impress.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/onyzos/launchers)
install(FILES data/org.onyzos.write.metainfo.xml data/org.onyzos.tables.metainfo.xml data/org.onyzos.slides.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES environment.d/70-onyzos-office.conf DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/environment.d)
# Stand-ins for Aptos, Segoe UI, Consolas and Calibri Light, linked into
# /etc/fonts/conf.d by debian/onyzos-office.links.
install(FILES fontconfig/30-onyzos-office-aliases.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/fontconfig/conf.avail)

# Translations: i18n/<package>_<lang>.ts, compiled to .qm and loaded by
# OnyzOS.UI for the language chosen in Settings.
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

# The ribbons' tab and group names, File and Find a command come from the
# same .ts files (context Ribbon) as gettext catalogues in LibreOffice's
# own resource folders, where the .ui files' "onyzosoffice" domain finds
# them. LibreOffice names its folders pt-BR and zh-CN.
set(MO_FILES)
foreach(ts ${TS_FILES})
    get_filename_component(name ${ts} NAME_WE)
    string(REPLACE "onyzos-office_" "" lang ${name})
    string(REPLACE "_" "-" lolang ${lang})
    set(mo ${CMAKE_CURRENT_BINARY_DIR}/lo-mo/${lolang}/onyzosoffice.mo)
    add_custom_command(OUTPUT ${mo}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/ts2mo.py ${ts} Ribbon ${mo}
        DEPENDS tools/ts2mo.py ${ts} VERBATIM)
    list(APPEND MO_FILES ${mo})
    install(FILES ${mo} DESTINATION ${LO}/program/resource/${lolang}/LC_MESSAGES)
endforeach()
add_custom_target(ribbon-translations ALL DEPENDS ${MO_FILES})
