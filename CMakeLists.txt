cmake_minimum_required(VERSION 3.21)
project(Fine VERSION 0.1.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.7)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_executable(fine src/main.cpp)

qt_add_qml_module(fine
    URI Fine
    VERSION 1.0
    SOURCES
        src/filemodel.h src/filemodel.cpp
        src/places.h src/places.cpp
        src/fileoperations.h src/fileoperations.cpp
        src/devices.h src/devices.cpp
        src/windowblur.h src/windowblur.cpp
        src/preferences.h src/preferences.cpp
        src/draghelper.h src/draghelper.cpp
        src/apps.h src/apps.cpp
        src/iconprovider.h src/iconprovider.cpp
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/Sidebar.qml
        qml/ToolbarButton.qml
        qml/FileView.qml
        qml/ResizeHandles.qml
        qml/FolderIcon.qml
        qml/FileIcon.qml
        qml/PillButton.qml
        qml/NameDialog.qml
        qml/ConfirmDialog.qml
        qml/PlacePicker.qml
        qml/AppPicker.qml
        qml/ConflictDialog.qml
        qml/BackgroundArea.qml
        qml/FineSlider.qml
        qml/FineMenu.qml
        qml/FineMenuItem.qml
        qml/FineMenuSeparator.qml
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

# Desfoque do fundo (KDE). FINE_BLUR: AUTO = usa se encontrar, ON = exige, OFF = desliga
set(FINE_BLUR AUTO CACHE STRING "Desfoque do fundo via KWindowSystem: AUTO, ON ou OFF")
if(NOT FINE_BLUR STREQUAL "OFF")
    if(FINE_BLUR STREQUAL "ON")
        find_package(KF6WindowSystem REQUIRED)
    else()
        find_package(KF6WindowSystem QUIET)
    endif()
    if(KF6WindowSystem_FOUND)
        target_link_libraries(fine PRIVATE KF6::WindowSystem)
        target_compile_definitions(fine PRIVATE HAVE_KWINDOWSYSTEM)
        message(STATUS "Fine: desfoque de fundo ATIVADO (KF6WindowSystem)")
    else()
        message(STATUS "Fine: KF6WindowSystem não encontrado, desfoque de fundo DESLIGADO")
    endif()
endif()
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
