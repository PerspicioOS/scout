cmake_minimum_required(VERSION 3.21)
project(Scout VERSION 0.4.0 LANGUAGES C CXX
        DESCRIPTION "Universal search for Perspicio OS")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(SCOUT_BUILD_TESTS "Compilar os testes automáticos" ON)
set(SCOUT_BALOO AUTO CACHE STRING "Integração com o índice do Baloo: ON, OFF ou AUTO")
set_property(CACHE SCOUT_BALOO PROPERTY STRINGS AUTO ON OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui DBus Qml Quick QuickControls2)
foreach(framework GlobalAccel KIO Service WindowSystem)
    find_package(KF6${framework} 6.6 REQUIRED)
endforeach()
include(GNUInstallDirs)
qt_standard_project_setup(REQUIRES 6.8)
# Só bibliotecas do sistema: o programa instalado não leva RUNPATH
set(CMAKE_SKIP_INSTALL_RPATH ON)
set(SCOUT_PLUGIN_DIR ${CMAKE_INSTALL_FULL_LIBDIR}/scout)

# ---------- Mecanismo de busca e provedores (sem interface) ----------
add_library(scoutsearch STATIC
    src/search/text.h src/search/text.cpp
    src/search/filters.h src/search/filters.cpp
    src/search/searchprovider.h
    src/search/searchengine.h src/search/searchengine.cpp
    src/providers/configvalue.h src/providers/configvalue.cpp
    src/providers/integrations.h src/providers/integrations.cpp
    src/providers/opener.h src/providers/opener.cpp
    src/providers/applicationsprovider.h src/providers/applicationsprovider.cpp
    src/providers/numbers.h src/providers/numbers.cpp
    src/providers/calculation.h src/providers/calculation.cpp
    src/providers/calculatorprovider.h src/providers/calculatorprovider.cpp
    src/providers/unitconversion.h src/providers/unitconversion.cpp
    src/providers/unitsprovider.h src/providers/unitsprovider.cpp
    src/providers/settingsprovider.h src/providers/settingsprovider.cpp
    src/providers/filetypes.h src/providers/filetypes.cpp
    src/providers/filebackend.h
    src/providers/fileaccess.h src/providers/fileaccess.cpp
    src/providers/mounttable.h src/providers/mounttable.cpp
    src/providers/pathrules.h src/providers/pathrules.cpp
    src/providers/localindex.h src/providers/localindex.cpp
    src/providers/filesprovider.h src/providers/filesprovider.cpp
    src/providers/excerptreader.h
    src/providers/contentprovider.h src/providers/contentprovider.cpp
    src/providers/recentfiles.h src/providers/recentfiles.cpp
    src/providers/recentprovider.h src/providers/recentprovider.cpp
    src/providers/filtersprovider.h src/providers/filtersprovider.cpp
    src/providers/placesprovider.h src/providers/placesprovider.cpp
    src/providers/processtable.h src/providers/processtable.cpp
    src/providers/processprovider.h src/providers/processprovider.cpp
    src/windows/windowsource.h
    src/providers/windowprovider.h src/providers/windowprovider.cpp
    src/providers/storebackend.h
    src/providers/storeprovider.h src/providers/storeprovider.cpp
)
target_include_directories(scoutsearch PUBLIC src)
target_compile_definitions(scoutsearch PRIVATE SCOUT_PLUGIN_DIR="${SCOUT_PLUGIN_DIR}")
target_compile_options(scoutsearch PRIVATE -Wall -Wextra)
target_link_libraries(scoutsearch PUBLIC Qt6::Core Qt6::Gui KF6::KIOGui KF6::Service)

# ---------- Janelas abertas: código gerado dos protocolos do KDE (plasma-wayland-protocols) ----------
find_package(PlasmaWaylandProtocols 1.16 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
set(SCOUT_PROTOCOLS)
foreach(protocol plasma-window-management:plasma-window-management org-kde-plasma-virtual-desktop:plasma-virtual-desktop)
    string(REPLACE ":" ";" names ${protocol})
    list(GET names 0 xml)
    list(GET names 1 name)
    set(source ${PLASMA_WAYLAND_PROTOCOLS_DIR}/${xml}.xml)
    set(output ${CMAKE_CURRENT_BINARY_DIR}/protocols/${name})
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/protocols)
    add_custom_command(OUTPUT ${output}-client-protocol.h ${output}-protocol.c
        COMMAND ${WAYLAND_SCANNER} client-header ${source} ${output}-client-protocol.h
        COMMAND ${WAYLAND_SCANNER} private-code ${source} ${output}-protocol.c
        DEPENDS ${source} VERBATIM)
    list(APPEND SCOUT_PROTOCOLS ${output}-client-protocol.h ${output}-protocol.c)
endforeach()
add_library(scoutwindows STATIC src/windows/kwinwindows.h src/windows/kwinwindows.cpp ${SCOUT_PROTOCOLS})
target_include_directories(scoutwindows PUBLIC src PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/protocols)
target_compile_options(scoutwindows PRIVATE -Wall -Wextra)
target_link_libraries(scoutwindows PUBLIC scoutsearch PRIVATE PkgConfig::WAYLAND_CLIENT)

# ---------- Interface (módulo QML interno, usado pelo programa e pelos testes) ----------
qt_add_library(scoutui STATIC)
qt_add_qml_module(scoutui
    URI Scout
    VERSION 1.0
    DEPENDENCIES QtQuick
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Scout
    NO_IMPORT_SCAN
    SOURCES
        src/search/resultsmodel.h src/search/resultsmodel.cpp
        src/app/iconprovider.h src/app/iconprovider.cpp
        src/app/installation.h src/app/installation.cpp
        src/app/scout.h src/app/scout.cpp
        src/app/windowshadow.h src/app/windowshadow.cpp
    QML_FILES
        qml/Main.qml
        qml/ClickCatcher.qml
        qml/ResultRow.qml
)
target_include_directories(scoutui PUBLIC src src/app src/search)
target_compile_options(scoutui PRIVATE -Wall -Wextra)
target_link_libraries(scoutui PUBLIC
    scoutsearch scoutwindows Qt6::DBus Qt6::Qml Qt6::Quick Qt6::QuickControls2 KF6::GlobalAccel KF6::WindowSystem)

# ---------- Programa ----------
# A aparência vem do módulo Perspicio.UI (qml6-module-perspicio-ui) e a superfície da barra, do
# org.kde.layershell (qml6-module-org-kde-layershell), ambos instalados no sistema.
# MANUAL_FINALIZATION: a etapa final do Qt só procuraria plugins QML para embutir.
qt_add_executable(scout MANUAL_FINALIZATION src/main.cpp)
target_compile_definitions(scout PRIVATE SCOUT_VERSION="${PROJECT_VERSION}")
target_compile_options(scout PRIVATE -Wall -Wextra)
target_link_libraries(scout PRIVATE scoutui scoutuiplugin)
target_compile_definitions(scout PRIVATE SCOUT_PLUGIN_DIR="${SCOUT_PLUGIN_DIR}")

# ---------- Leitores de ícones: uma pasta de plugins que o Qt consulta primeiro ----------
# SVG é um atalho para o leitor do sistema; PNG repassa ao que o Qt já traz. Sem eles, o primeiro ícone faz o Qt
# carregar todos os codecs de imagem instalados (veja main.cpp).
add_library(scout-png MODULE src/png/pngplugin.cpp)
set_target_properties(scout-png PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qt/imageformats)
target_compile_options(scout-png PRIVATE -Wall -Wextra)
target_link_libraries(scout-png PRIVATE Qt6::Gui)
set(SCOUT_SVG_READER ${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/imageformats/libqsvg.so)
file(RELATIVE_PATH SCOUT_SVG_LINK ${SCOUT_PLUGIN_DIR}/qt/imageformats ${SCOUT_SVG_READER})
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/qt/imageformats ${CMAKE_BINARY_DIR}/install)
file(CREATE_LINK ${SCOUT_SVG_READER} ${CMAKE_BINARY_DIR}/qt/imageformats/libqsvg.so SYMBOLIC)
file(CREATE_LINK ${SCOUT_SVG_LINK} ${CMAKE_BINARY_DIR}/install/libqsvg.so SYMBOLIC)
install(TARGETS scout-png LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/scout/qt/imageformats)
install(FILES ${CMAKE_BINARY_DIR}/install/libqsvg.so DESTINATION ${CMAKE_INSTALL_LIBDIR}/scout/qt/imageformats)

# ---------- Índice do Baloo: plugin carregado só na primeira pesquisa de arquivos ----------
set(SCOUT_HAS_BALOO OFF)
if(NOT SCOUT_BALOO STREQUAL "OFF")
    if(SCOUT_BALOO STREQUAL "ON")
        find_package(KF6Baloo 6.6 REQUIRED)
    else()
        find_package(KF6Baloo 6.6 QUIET)
    endif()
    set(SCOUT_HAS_BALOO ${KF6Baloo_FOUND})
endif()
if(SCOUT_HAS_BALOO)
    add_library(scout-baloo MODULE src/baloo/baloobackend.cpp)
    set_target_properties(scout-baloo PROPERTIES PREFIX "")
    target_include_directories(scout-baloo PRIVATE src)
    target_compile_options(scout-baloo PRIVATE -Wall -Wextra)
    target_link_libraries(scout-baloo PRIVATE Qt6::Core Qt6::DBus KF6::Baloo)
    install(TARGETS scout-baloo LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/scout)
    message(STATUS "Scout: integração com o Baloo ATIVADA")
else()
    message(STATUS "Scout: sem o Baloo (libkf6baloo-dev); a busca de arquivos lê a pasta pessoal")
endif()

# ---------- Trechos dos documentos: plugin carregado só na primeira pesquisa com @conteudo ----------
find_package(KF6Archive 6.6 REQUIRED)
add_library(scout-content MODULE src/content/contentreader.cpp src/content/linefinder.h src/content/linefinder.cpp
            src/search/text.h src/search/text.cpp)
set_target_properties(scout-content PROPERTIES PREFIX "")
target_include_directories(scout-content PRIVATE src)
target_compile_options(scout-content PRIVATE -Wall -Wextra)
target_link_libraries(scout-content PRIVATE Qt6::Core KF6::Archive)
install(TARGETS scout-content LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/scout)

# ---------- Catálogo da PStore: plugin carregado só na primeira pesquisa com @loja ----------
find_package(SQLite3 3.40 REQUIRED)
add_library(scout-store MODULE src/store/storecatalog.cpp)
set_target_properties(scout-store PROPERTIES PREFIX "")
target_include_directories(scout-store PRIVATE src)
target_compile_options(scout-store PRIVATE -Wall -Wextra)
target_link_libraries(scout-store PRIVATE Qt6::Core SQLite::SQLite3)
install(TARGETS scout-store LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/scout)

# ---------- Instalação ----------
install(TARGETS scout RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/scout.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/scout-autostart.desktop DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/xdg/autostart
        RENAME scout.desktop)
configure_file(data/org.perspicioos.Scout.service.in org.perspicioos.Scout.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.perspicioos.Scout.service
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(FILES data/org.perspicioos.Scout.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/interfaces)
install(FILES data/org.perspicioos.scout.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES docs/scout.conf.example DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/scout)
install(FILES docs/scout.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES assets/icons/scout.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# ---------- Testes ----------
if(SCOUT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
