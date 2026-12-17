cmake_minimum_required(VERSION 3.21)
project(Fine VERSION 0.1.0 LANGUAGES CXX)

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
        qml/FineMenu.qml
        qml/FineMenuItem.qml
        qml/FineMenuSeparator.qml
)

target_link_libraries(fine PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)

target_include_directories(fine PRIVATE src)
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
