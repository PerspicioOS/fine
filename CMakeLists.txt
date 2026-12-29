cmake_minimum_required(VERSION 3.21)
project(Fine VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus LinguistTools)
find_package(PNG REQUIRED) # already a QtGui runtime dependency on Debian
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.7)

qt_add_executable(fine src/main.cpp)

qt_add_qml_module(fine
    URI Fine
    VERSION 1.0
    SOURCES
        src/filemodel.h src/filemodel.cpp
        src/tabmanager.h src/tabmanager.cpp
        src/directoryreader.h src/directoryreader.cpp
        src/places.h src/places.cpp
        src/fileoperations.h src/fileoperations.cpp
        src/safefiles.h src/safefiles.cpp
        src/safetyerrors.h src/safetyerrors.cpp
        src/trashstore.h src/trashstore.cpp
        src/devices.h src/devices.cpp
        src/preferences.h src/preferences.cpp
        src/draghelper.h src/draghelper.cpp
        src/apps.h src/apps.cpp
        src/iconprovider.h src/iconprovider.cpp
        src/thumbnails.h src/thumbnails.cpp src/pngthumbnail.h src/pngthumbnail.cpp
        src/fileproperties.h src/fileproperties.cpp
        src/terminallauncher.h src/terminallauncher.cpp
    QML_FILES
        qml/Main.qml
        qml/PlacesSidebar.qml
        qml/FileView.qml
        qml/FolderIcon.qml
        qml/FileIcon.qml
        qml/AppPicker.qml
        qml/ConflictDialog.qml
        qml/BackgroundArea.qml
        qml/LocationBar.qml
        qml/TabStrip.qml
        qml/SpecialFileDialog.qml
        qml/PropertiesDialog.qml
        qml/StatusBar.qml
)

qt_add_resources(fine fine_icon PREFIX "/fine" BASE data/icons FILES data/icons/fine.svg)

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
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus PNG::PNG)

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
install(FILES data/org.perspicioos.fine.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/icons/fine.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(size 48 64 128 256)
    if(EXISTS ${CMAKE_SOURCE_DIR}/data/icons/fine-${size}.png)
        install(FILES data/icons/fine-${size}.png
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
                RENAME fine.png)
    endif()
endforeach()

# Test support is development-only; no additional runtime dependency.
include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(fine_safety_tests
        tests/tst_safety.cpp
        src/safefiles.cpp src/trashstore.cpp src/safetyerrors.cpp
        src/fileoperations.cpp src/fileoperations.h
        src/apps.cpp src/apps.h
    )
    target_include_directories(fine_safety_tests PRIVATE src)
    # Test the real English catalog generated for the application.
    add_dependencies(fine_safety_tests fine)
    target_compile_definitions(fine_safety_tests PRIVATE FINE_EN_QM="${CMAKE_CURRENT_BINARY_DIR}/fine_en.qm" FINE_ISOLATED_TESTS=1)
    target_link_libraries(fine_safety_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Test)
    add_test(NAME fine.safety COMMAND fine_safety_tests)
    set_tests_properties(fine.safety PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 90)
endif()

if(BUILD_TESTING)
    qt_add_executable(fine_devices_tests tests/tst_devices.cpp src/devices.cpp src/devices.h)
    target_include_directories(fine_devices_tests PRIVATE src)
    target_link_libraries(fine_devices_tests PRIVATE Qt6::Core Qt6::Qml Qt6::DBus Qt6::Test)
    add_test(NAME fine.devices COMMAND fine_devices_tests)
    set_tests_properties(fine.devices PROPERTIES TIMEOUT 60)
endif()

if(BUILD_TESTING)
    set(FINE_MODEL_TEST_SOURCES
        src/filemodel.cpp src/filemodel.h src/directoryreader.cpp src/directoryreader.h
        src/tabmanager.cpp src/tabmanager.h src/places.cpp src/places.h
        src/fileoperations.cpp src/fileoperations.h src/safefiles.cpp src/trashstore.cpp
        src/safetyerrors.cpp src/apps.cpp src/apps.h src/iconprovider.cpp src/iconprovider.h)
    qt_add_executable(fine_model_tests tests/tst_model.cpp ${FINE_MODEL_TEST_SOURCES})
    qt_add_executable(fine_view_tests tests/tst_view.cpp src/draghelper.cpp src/draghelper.h
        src/devices.cpp src/devices.h src/preferences.cpp src/preferences.h
        src/terminallauncher.cpp src/terminallauncher.h
        src/thumbnails.cpp src/thumbnails.h src/pngthumbnail.cpp src/pngthumbnail.h src/fileproperties.cpp src/fileproperties.h ${FINE_MODEL_TEST_SOURCES})
    target_link_libraries(fine_view_tests PRIVATE Qt6::DBus Qt6::QuickControls2 PNG::PNG)
    qt_add_resources(fine_view_tests test_icon PREFIX "/fine" BASE data/icons FILES data/icons/fine.svg)
    foreach(target fine_model_tests fine_view_tests)
        target_include_directories(${target} PRIVATE src)
        target_compile_definitions(${target} PRIVATE FINE_ISOLATED_TESTS=1)
        target_link_libraries(${target} PRIVATE Qt6::Core Qt6::Gui Qt6::Quick Qt6::Qml Qt6::Test)
    endforeach()
    target_compile_definitions(fine_view_tests PRIVATE FINE_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml")
    add_test(NAME fine.model COMMAND fine_model_tests)
    add_test(NAME fine.view COMMAND fine_view_tests)
    set_tests_properties(fine.model fine.view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 120)
endif()


if(BUILD_TESTING)
    qt_add_executable(fine_refinement_tests
        tests/tst_refinement.cpp src/fileproperties.cpp src/fileproperties.h
        src/thumbnails.cpp src/thumbnails.h src/pngthumbnail.cpp src/pngthumbnail.h)
    target_include_directories(fine_refinement_tests PRIVATE src)
    target_link_libraries(fine_refinement_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test PNG::PNG)
    add_test(NAME fine.refinement COMMAND fine_refinement_tests)
    set_tests_properties(fine.refinement PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 120)
endif()
