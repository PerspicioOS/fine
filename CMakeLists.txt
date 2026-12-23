cmake_minimum_required(VERSION 3.21)
project(Fine VERSION 0.1.6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus LinguistTools)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.7)

qt_add_executable(fine src/main.cpp)

qt_add_qml_module(fine
    URI Fine
    VERSION 1.0
    SOURCES
        src/filemodel.h src/filemodel.cpp
        src/places.h src/places.cpp
        src/fileoperations.h src/fileoperations.cpp
        src/devices.h src/devices.cpp
        src/preferences.h src/preferences.cpp
        src/draghelper.h src/draghelper.cpp
        src/apps.h src/apps.cpp
        src/iconprovider.h src/iconprovider.cpp
        src/terminallauncher.h src/terminallauncher.cpp
    QML_FILES
        qml/Main.qml
        qml/PlacesSidebar.qml
        qml/FileView.qml
        qml/FolderIcon.qml
        qml/FileIcon.qml
        qml/PlacePicker.qml
        qml/AppPicker.qml
        qml/ConflictDialog.qml
        qml/BackgroundArea.qml
)

qt_add_resources(fine templates
    PREFIX "/templates"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/data/templates"
    FILES
        data/templates/blank.odt
        data/templates/blank.ods
        data/templates/blank.odp
        data/templates/blank.docx
        data/templates/blank.xlsx
)

target_link_libraries(fine PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)

target_include_directories(fine PRIVATE src)

# A aparência (tema, janela Liquid Glass, desfoque do KWin, menus, diálogos, botões) vem do
# módulo QML Perspicio.UI (pacote qml6-module-perspicio-ui), instalado no sistema.
# Aqui ficam só as partes específicas do gerenciador de arquivos.

# Traduções (o idioma-fonte do código é o português do Brasil)
qt_add_translations(fine
    TS_FILES i18n/fine_en.ts
    RESOURCE_PREFIX /i18n
)

target_compile_definitions(fine PRIVATE FINE_VERSION="${PROJECT_VERSION}")

# ---------- Instalação ----------
install(TARGETS fine RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/fine.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/icons/fine.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(size 48 64 128 256)
    if(EXISTS ${CMAKE_SOURCE_DIR}/data/icons/fine-${size}.png)
        install(FILES data/icons/fine-${size}.png
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
                RENAME fine.png)
    endif()
endforeach()
